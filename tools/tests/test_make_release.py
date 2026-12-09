"""Tests für tools/make_release.py (Release-ZIP ohne Spieldaten)."""
import contextlib
import io
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import make_release  # noqa: E402
from make_release import forbidden_entries  # noqa: E402


class ForbiddenTest(unittest.TestCase):
    def test_forbidden(self):
        bad = [
            "games/itf1996/generated/a.c", "x/ITF.cue", "a.bin", "b.iso", "c.chd",
            "games/itf2000/build-release/x.o", "launcher/build-dev/itf-collection",
            "overlay_captures.json", "games/itf1996/overlay_captures.json",
            "testdata/itf1996/a", "play/games/itf1996/mc/x", ".tools/python/python.exe",
        ]
        self.assertEqual(forbidden_entries(bad), bad)

    def test_allowed(self):
        good = [
            "psxrecomp/bios/openbios.bin", "games/itf1996/game.toml", "itf-collection",
            "lib/libSDL3.so.0", "fonts/LatoLatin-Regular.ttf", "tools/build_all.py",
            # eingecheckte Upstream-Dateien der Submodule (OpenBIOS, rabbitizer, CI)
            "psxrecomp/generated/OpenBIOS_full.c",
            "psxrecomp/recompiler/lib/rabbitizer/include/generated/Abi_enum.h",
            "psxrecomp/.github/actions/build-emitters/action.yml",
        ]
        self.assertEqual(forbidden_entries(good), [])


def git(root: Path, *args: str) -> None:
    subprocess.run(["git", "-C", str(root), *args], check=True, capture_output=True)


class ZipTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = Path(self.tmp.name)
        self.root = base / "repo"
        (self.root / "tools").mkdir(parents=True)
        (self.root / "tools" / "build_all.py").write_text("print('x')\n")
        (self.root / "README.md").write_text("r\n")
        git(self.root, "init", "-q")
        git(self.root, "add", ".")
        self.commit(self.root)
        (self.root / "x.cue").write_text("ungetrackt\n")  # darf nicht ins ZIP
        self.launcher = base / "launcher"
        (self.launcher / "fonts").mkdir(parents=True)
        (self.launcher / "itf-collection").write_text("bin\n")
        (self.launcher / "itf-collection").chmod(0o755)
        (self.launcher / "fonts" / "LatoLatin-Regular.ttf").write_text("f\n")
        self.out = base / "out"

    @staticmethod
    def commit(repo: Path) -> None:
        git(repo, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", "t")

    def zip_text(self, name: str) -> str:
        with zipfile.ZipFile(self.out / "ITF-Collection-T-linux-x64.zip") as z:
            return z.read(f"ITF-Collection-T/{name}").decode()

    def tearDown(self):
        self.tmp.cleanup()

    def run_main(self, *extra: str) -> int:
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()) as err:
            code = make_release.main([
                "--platform", "linux", "--version", "T", "--out", str(self.out),
                "--root", str(self.root), "--launcher-dir", str(self.launcher), "--no-build", "--no-libs",
                *extra])
        self.stderr = err.getvalue()
        return code

    def test_zip_layout(self):
        self.assertEqual(self.run_main(), 0)
        zp = self.out / "ITF-Collection-T-linux-x64.zip"
        with zipfile.ZipFile(zp) as z:
            names = sorted(z.namelist())
            info = z.getinfo("ITF-Collection-T/itf-collection")
        self.assertEqual(names, sorted([
            "ITF-Collection-T/README.md", "ITF-Collection-T/tools/build_all.py",
            "ITF-Collection-T/itf-collection", "ITF-Collection-T/fonts/LatoLatin-Regular.ttf",
            "ITF-Collection-T/LIESMICH.txt"]))
        self.assertTrue((info.external_attr >> 16) & 0o100, "Launcher bleibt ausführbar")

    def test_content_from_commit_not_worktree(self):
        (self.root / "tools" / "build_all.py").write_text("lokal geaendert\n")
        (self.root / "README.md").unlink()
        self.assertEqual(self.run_main(), 0)
        self.assertEqual(self.zip_text("tools/build_all.py"), "print('x')\n")
        self.assertEqual(self.zip_text("README.md"), "r\n")

    def test_submodule_content_from_recorded_commit(self):
        sub = Path(self.tmp.name) / "sub"
        sub.mkdir()
        (sub / "core.c").write_text("eingetragen\n")
        git(sub, "init", "-q")
        git(sub, "add", ".")
        self.commit(sub)
        git(self.root, "-c", "protocol.file.allow=always", "submodule", "add", "-q", str(sub), "psxrecomp")
        self.commit(self.root)
        (self.root / "psxrecomp" / "core.c").write_text("vom letzten Bau\n")
        (self.root / "psxrecomp" / "neu.txt").write_text("ungetrackt\n")
        self.assertEqual(self.run_main(), 0)
        self.assertEqual(self.zip_text("psxrecomp/core.c"), "eingetragen\n")
        with zipfile.ZipFile(self.out / "ITF-Collection-T-linux-x64.zip") as z:
            self.assertNotIn("ITF-Collection-T/psxrecomp/neu.txt", z.namelist())

    def test_refuses_missing_submodule(self):
        sub = Path(self.tmp.name) / "sub"
        sub.mkdir()
        (sub / "core.c").write_text("x\n")
        git(sub, "init", "-q")
        git(sub, "add", ".")
        self.commit(sub)
        git(self.root, "-c", "protocol.file.allow=always", "submodule", "add", "-q", str(sub), "psxrecomp")
        self.commit(self.root)
        git(self.root, "submodule", "deinit", "-q", "-f", "psxrecomp")
        self.assertEqual(self.run_main(), 1)
        self.assertIn("Submodul psxrecomp", self.stderr)

    def test_refuses_forbidden(self):
        (self.root / "a.cue").write_text("disc\n")
        git(self.root, "add", "a.cue")
        self.commit(self.root)
        self.assertEqual(self.run_main(), 1)
        self.assertIn("Fehler: verbotene Datei a.cue", self.stderr)
        self.assertFalse((self.out / "ITF-Collection-T-linux-x64.zip").exists())


if __name__ == "__main__":
    unittest.main()
