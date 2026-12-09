"""Tests für tools/itf_tools.py (nur Standardbibliothek, keine echten Downloads)."""
import contextlib
import hashlib
import io
import json
import os
import shutil
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))
ROOT = TOOLS.parent

import itf_tools  # noqa: E402
from build_all import TOOLCHAIN_TAG, check_toolchain  # noqa: E402
from itf_tools import Download, Missing, ToolError, check, fetch_toolchain, main  # noqa: E402

LINUX_TOOLS = ("gcc", "g++", "cmake", "ninja")
PACK_FILES = ("bin/clang.exe", "bin/cmake.exe", "bin/ninja.exe", "deps/lib/cmake/SDL3/SDL3Config.cmake")
PACK_URL = ("https://github.com/RetroPortingToolKit/RetroPorting-Toolchains/releases/download/"
            "v1.0.14/cmake-clang-v1-windows-x64.zip")
PACK_SHA = "28da9742385e7ff875b3d9311e8ed89dbdc84f27b6ecba2bc0d0acc11f6d2b4d"
PACK_SIZE = 209497009


_TMP: list[Path] = []


def tmpdir() -> Path:
    _TMP.append(Path(tempfile.mkdtemp(prefix="itf-tools-test-")))
    return _TMP[-1]


def tearDownModule():
    for p in _TMP:
        shutil.rmtree(p, ignore_errors=True)


def fake_path(tmp: Path, tools=LINUX_TOOLS, zlib: bool = True, sdl3: bool = True) -> dict[str, str]:
    """Umgebung mit einem PATH, der nur Dummy-Werkzeuge enthält."""
    bindir = tmp / "bin"
    bindir.mkdir()
    for name in tools:
        (bindir / name).write_text("#!/bin/sh\nexit 0\n")
        (bindir / name).chmod(0o755)
    # pkg-config-Attrappe: kennt zlib und/oder sdl3 (letztes Argument = Paket).
    known = " ".join(n for n, on in (("zlib", zlib), ("sdl3", sdl3)) if on)
    pc = bindir / "pkg-config"
    pc.write_text("#!/bin/sh\nfor a in \"$@\"; do last=$a; done\n"
                  f"for k in {known}; do [ \"$k\" = \"$last\" ] && exit 0; done\nexit 1\n")
    pc.chmod(0o755)
    return {"PATH": str(bindir)}


def os_release(tmp: Path, text: str) -> Path:
    p = tmp / "os-release"
    p.write_text(text)
    return p


def linux_check(tmp: Path, env, release: str = "ID=fedora\n", **kw) -> list[Missing]:
    kw.setdefault("zlib_header", tmp / "kein-zlib.h")
    return check("linux", ROOT, None, env, os_release=os_release(tmp, release), **kw)


def make_pack(tmp: Path, files=PACK_FILES, prefix: str = "", name: str = "pack.zip") -> tuple[str, str, int]:
    """Baut ein Fake-Werkzeugpaket; liefert (file://-URL, sha256, größe)."""
    z = tmp / name
    with zipfile.ZipFile(z, "w") as zf:
        for f in files:
            zf.writestr(prefix + f, "inhalt " + f)
    data = z.read_bytes()
    return z.as_uri(), hashlib.sha256(data).hexdigest(), len(data)


def tree(path: Path) -> dict[str, bytes]:
    return {p.relative_to(path).as_posix(): p.read_bytes() for p in sorted(path.rglob("*")) if p.is_file()}


def run_main(argv, env=None) -> tuple[int, list[dict], str]:
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        if env is None:
            rc = main(argv)
        else:
            with mock.patch.dict(os.environ, env):
                rc = main(argv)
    return rc, [json.loads(line) for line in out.getvalue().splitlines()], err.getvalue()


@unittest.skipIf(os.name == "nt", "Dummy-Werkzeuge sind Shell-Skripte")
class LinuxCheckTest(unittest.TestCase):
    def test_everything_present(self):
        tmp = tmpdir()
        self.assertEqual(linux_check(tmp, fake_path(tmp)), [])

    def test_missing_ninja_fedora(self):
        tmp = tmpdir()
        got = linux_check(tmp, fake_path(tmp, tools=("gcc", "g++", "cmake")))
        self.assertEqual([m.id for m in got], ["ninja"])
        self.assertTrue(got[0].blocking)
        self.assertIsNone(got[0].download)
        self.assertEqual(got[0].hint, "sudo dnf install ninja-build")

    def test_nobara_counts_as_fedora(self):
        tmp = tmpdir()
        got = linux_check(tmp, fake_path(tmp, tools=("gcc", "g++", "cmake")),
                          release='ID=nobara\nID_LIKE="rhel centos fedora"\n')
        self.assertEqual(got[0].hint, "sudo dnf install ninja-build")

    def test_missing_ninja_debian_like(self):
        tmp = tmpdir()
        got = linux_check(tmp, fake_path(tmp, tools=("gcc", "g++", "cmake")),
                          release='ID=linuxmint\nID_LIKE="ubuntu debian"\n')
        self.assertEqual(got[0].hint, "sudo apt install ninja-build")

    def test_arch_hint(self):
        tmp = tmpdir()
        got = linux_check(tmp, fake_path(tmp, tools=("gcc", "g++", "cmake")), release="ID=arch\n")
        self.assertEqual(got[0].hint, "sudo pacman -S ninja")

    def test_unknown_distro_gets_general_sentence(self):
        tmp = tmpdir()
        for release in ("ID=void\n", None):
            env = fake_path(tmpdir(), tools=("gcc", "g++", "cmake"))
            path = os_release(tmp, release) if release else tmp / "fehlt"
            got = check("linux", ROOT, None, env, os_release=path, zlib_header=tmp / "x.h")
            self.assertNotIn("sudo", got[0].hint)
            self.assertIn("ninja", got[0].hint)

    def test_all_missing_shares_one_command(self):
        tmp = tmpdir()
        got = linux_check(tmp, fake_path(tmp, tools=(), zlib=False), python_version=(3, 10, 4))
        self.assertEqual([m.id for m in got if m.blocking], ["gcc", "g++", "cmake", "ninja", "python3", "zlib"])
        hint = "sudo dnf install gcc gcc-c++ cmake ninja-build python3 zlib-ng-compat-devel"
        self.assertEqual({m.hint for m in got if m.blocking}, {hint})

    def test_apt_and_pacman_package_names(self):
        for release, hint in (("ID=ubuntu\n", "sudo apt install build-essential cmake ninja-build python3 zlib1g-dev"),
                              ("ID=cachyos\nID_LIKE=arch\n", "sudo pacman -S base-devel cmake ninja python zlib")):
            tmp = tmpdir()
            got = linux_check(tmp, fake_path(tmp, tools=(), zlib=False), release=release,
                              python_version=(3, 10, 4))
            self.assertEqual(got[0].hint, hint)

    def test_python_version(self):
        tmp = tmpdir()
        env = fake_path(tmp)
        self.assertEqual(linux_check(tmp, env, python_version=(3, 11, 0)), [])
        got = linux_check(tmp, env, python_version=(3, 10, 12))
        self.assertEqual([(m.id, m.blocking) for m in got], [("python3", True)])
        self.assertIn("3.10.12", got[0].name)

    def test_zlib_header_is_fallback(self):
        tmp = tmpdir()
        env = fake_path(tmp, zlib=False)
        self.assertEqual([m.id for m in linux_check(tmp, env)], ["zlib"])
        header = tmp / "zlib.h"
        header.write_text("")
        self.assertEqual(linux_check(tmp, env, zlib_header=header), [])

    def test_zlib_header_without_pkg_config(self):
        tmp = tmpdir()
        env = fake_path(tmp)
        (tmp / "bin/pkg-config").unlink()
        header = tmp / "zlib.h"
        header.write_text("")
        got = linux_check(tmp, env, zlib_header=header)
        self.assertEqual([m.id for m in got], ["sdl3-source"])  # ohne pkg-config ist SDL3 nicht nachweisbar

    def test_sdl3_missing_is_not_blocking(self):
        tmp = tmpdir()
        got = linux_check(tmp, fake_path(tmp, sdl3=False))
        self.assertEqual([m.id for m in got], ["sdl3-source"])
        m = got[0]
        self.assertFalse(m.blocking)
        self.assertIn("SDL3 wird beim Bauen aus der Quelle übersetzt", m.hint)
        # Daten aus dem echten Manifest, nicht fest verdrahtet.
        row = next(line.split() for line in
                   (ROOT / "psxrecomp/third_party/deps.manifest").read_text().splitlines()
                   if line.startswith("SDL3 "))
        self.assertEqual(m.download, Download(url=row[3], size=0, sha256=row[2]))
        self.assertIn(row[1], m.name)

    def test_sdl3_from_other_manifest(self):
        tmp = tmpdir()
        (tmp / "psxrecomp/third_party").mkdir(parents=True)
        (tmp / "psxrecomp/third_party/deps.manifest").write_text(
            "# kommentar\npsx_zlib z.tar.gz aa https://example.invalid/z\n"
            "SDL3 SDL3-9.9.tar.gz abc123 https://example.invalid/sdl\n")
        got = check("linux", tmp, None, fake_path(tmp, sdl3=False),
                    os_release=os_release(tmp, "ID=fedora\n"), zlib_header=tmp / "x.h")
        self.assertEqual(got[0].download, Download("https://example.invalid/sdl", 0, "abc123"))

    def test_sdl3_without_manifest(self):
        tmp = tmpdir()
        got = check("linux", tmp, None, fake_path(tmp, sdl3=False),
                    os_release=os_release(tmp, "ID=fedora\n"), zlib_header=tmp / "x.h")
        self.assertEqual([(m.id, m.blocking, m.download) for m in got], [("sdl3-source", False, None)])


class WindowsCheckTest(unittest.TestCase):
    def test_empty_toolchain_dir(self):
        tc = tmpdir()
        got = check("windows", ROOT, tc, {})
        self.assertEqual([m.id for m in got], ["toolchain"])
        self.assertTrue(got[0].blocking)
        self.assertEqual(got[0].download, Download(PACK_URL, PACK_SIZE, PACK_SHA))
        self.assertIn(TOOLCHAIN_TAG, got[0].name)

    def test_url_follows_tag(self):
        self.assertEqual(TOOLCHAIN_TAG, "v1.0.14")
        self.assertIn(f"/download/{TOOLCHAIN_TAG}/", itf_tools.toolchain_download({}).url)

    def test_complete_toolchain(self):
        tc = tmpdir()
        for f in PACK_FILES:
            (tc / f).parent.mkdir(parents=True, exist_ok=True)
            (tc / f).write_text("")
        self.assertEqual(check("windows", ROOT, tc, {}), [])

    def test_default_dir_from_env(self):
        tmp = tmpdir()
        tc = tmp / "retcomm/toolchains/cmake-clang-v1" / TOOLCHAIN_TAG
        for f in PACK_FILES:
            (tc / f).parent.mkdir(parents=True, exist_ok=True)
            (tc / f).write_text("")
        self.assertEqual(check("windows", ROOT, None, {"LOCALAPPDATA": str(tmp)}), [])
        self.assertEqual(len(check("windows", ROOT, None, {"LOCALAPPDATA": str(tmp / "leer")})), 1)

    def test_overrides(self):
        d = itf_tools.toolchain_download({"ITF_TOOLS_URL_OVERRIDE": "file:///x.zip"})
        self.assertEqual(d, Download("file:///x.zip", PACK_SIZE, PACK_SHA))
        d = itf_tools.toolchain_download({"ITF_TOOLS_URL_OVERRIDE": "file:///x.zip", "ITF_TOOLS_SHA_OVERRIDE": "ab"})
        self.assertEqual(d, Download("file:///x.zip", PACK_SIZE, "ab"))

    def test_unknown_platform(self):
        with self.assertRaises(ValueError):
            check("mac", ROOT, None, {})


class FetchTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tmpdir()
        self.dest = self.tmp / "cache" / "cmake-clang-v1" / "v1"
        self.calls: list[tuple[int, int]] = []

    def progress(self, done: int, total: int) -> None:
        self.calls.append((done, total))

    def leftovers(self) -> list[str]:
        parent = self.dest.parent
        return sorted(p.name for p in parent.iterdir() if p.name != self.dest.name) if parent.exists() else []

    def test_success(self):
        url, sha, size = make_pack(self.tmp)
        fetch_toolchain(self.dest, url, sha, size, self.progress)
        self.assertEqual(check_toolchain(self.dest), [])
        self.assertEqual((self.dest / "bin/clang.exe").read_text(), "inhalt bin/clang.exe")
        self.assertEqual(self.leftovers(), [])
        self.assertEqual(self.calls[-1], (size, size))
        self.assertEqual(self.calls, sorted(self.calls))

    def test_single_top_level_folder_is_unwrapped(self):
        url, sha, size = make_pack(self.tmp, prefix="cmake-clang-v1/")
        fetch_toolchain(self.dest, url, sha, size, self.progress)
        self.assertEqual(check_toolchain(self.dest), [])
        self.assertEqual(self.leftovers(), [])

    def test_wrong_checksum(self):
        url, _, size = make_pack(self.tmp)
        with self.assertRaises(ToolError) as cm:
            fetch_toolchain(self.dest, url, "0" * 64, size, self.progress)
        self.assertEqual(str(cm.exception), "Download beschädigt (Prüfsumme stimmt nicht)")
        self.assertFalse(self.dest.exists())
        self.assertEqual(self.leftovers(), [])

    def test_checksum_is_case_insensitive(self):
        url, sha, size = make_pack(self.tmp)
        fetch_toolchain(self.dest, url, sha.upper(), size, self.progress)
        self.assertEqual(check_toolchain(self.dest), [])

    def test_download_failure(self):
        with self.assertRaises(ToolError) as cm:
            fetch_toolchain(self.dest, (self.tmp / "gibt-es-nicht.zip").as_uri(), "0" * 64, 0, self.progress)
        self.assertTrue(str(cm.exception).startswith("Download fehlgeschlagen: "))
        self.assertFalse(self.dest.exists())
        self.assertEqual(self.leftovers(), [])

    def test_unsafe_zip_entries(self):
        for i, bad in enumerate(("../evil", "bin/../../evil", "/abs/evil", "C:/evil", "C:evil", "..\\evil",
                                 "\\\\server\\share\\evil")):
            with self.subTest(bad):
                url, sha, size = make_pack(self.tmp, files=PACK_FILES + (bad,), name=f"bad{i}.zip")
                with self.assertRaises(ToolError) as cm:
                    fetch_toolchain(self.dest, url, sha, size, self.progress)
                self.assertTrue(str(cm.exception).startswith("Werkzeugpaket unvollständig: "))
                self.assertFalse(self.dest.exists())
                self.assertEqual(self.leftovers(), [])
                self.assertEqual([p for p in self.tmp.rglob("evil")], [])

    def test_incomplete_pack(self):
        url, sha, size = make_pack(self.tmp, files=PACK_FILES[:2])
        with self.assertRaises(ToolError) as cm:
            fetch_toolchain(self.dest, url, sha, size, self.progress)
        self.assertTrue(str(cm.exception).startswith("Werkzeugpaket unvollständig: "))
        self.assertIn("bin/ninja.exe", str(cm.exception))
        self.assertFalse(self.dest.exists())
        self.assertEqual(self.leftovers(), [])

    def test_not_a_zip(self):
        junk = self.tmp / "junk.zip"
        junk.write_bytes(b"kein zip")
        with self.assertRaises(ToolError) as cm:
            fetch_toolchain(self.dest, junk.as_uri(), hashlib.sha256(b"kein zip").hexdigest(), 8, self.progress)
        self.assertTrue(str(cm.exception).startswith("Werkzeugpaket unvollständig: "))
        self.assertEqual(self.leftovers(), [])

    def test_complete_dest_is_untouched(self):
        for f in PACK_FILES:
            (self.dest / f).parent.mkdir(parents=True, exist_ok=True)
            (self.dest / f).write_text("alt " + f)
        (self.dest / "eigene.txt").write_text("bleibt")
        before = tree(self.dest)
        # Die URL existiert nicht: es darf gar nicht erst geladen werden.
        fetch_toolchain(self.dest, (self.tmp / "gibt-es-nicht.zip").as_uri(), "0" * 64, 0, self.progress)
        self.assertEqual(tree(self.dest), before)
        self.assertEqual(self.calls, [])
        self.assertEqual(self.leftovers(), [])

    def test_incomplete_dest_is_replaced(self):
        (self.dest / "bin").mkdir(parents=True)
        (self.dest / "bin/clang.exe").write_text("alt")
        (self.dest / "rest.txt").write_text("alt")
        url, sha, size = make_pack(self.tmp)
        fetch_toolchain(self.dest, url, sha, size, self.progress)
        self.assertEqual(check_toolchain(self.dest), [])
        self.assertEqual((self.dest / "bin/clang.exe").read_text(), "inhalt bin/clang.exe")
        self.assertFalse((self.dest / "rest.txt").exists())
        self.assertEqual(self.leftovers(), [])

    def test_incomplete_dest_survives_failed_download(self):
        (self.dest / "bin").mkdir(parents=True)
        (self.dest / "bin/clang.exe").write_text("alt")
        before = tree(self.dest)
        url, _, size = make_pack(self.tmp)
        with self.assertRaises(ToolError):
            fetch_toolchain(self.dest, url, "0" * 64, size, self.progress)
        self.assertEqual(tree(self.dest), before)
        self.assertEqual(self.leftovers(), [])

    def test_failed_swap_restores_old_dest(self):
        (self.dest / "bin").mkdir(parents=True)
        (self.dest / "bin/clang.exe").write_text("alt")
        before = tree(self.dest)
        url, sha, size = make_pack(self.tmp)
        real = itf_tools._rename

        def flaky(src: Path, dst: Path) -> None:
            if ".new-" in src.name:
                raise PermissionError("gesperrt")
            real(src, dst)

        with mock.patch.object(itf_tools, "_rename", flaky):
            with self.assertRaises(ToolError) as cm:
                fetch_toolchain(self.dest, url, sha, size, self.progress)
        self.assertIn("gesperrt", str(cm.exception))
        self.assertEqual(tree(self.dest), before)
        self.assertEqual(self.leftovers(), [])

    def test_interrupt_cleans_up(self):
        url, sha, size = make_pack(self.tmp)

        def interrupt(done: int, total: int) -> None:
            raise KeyboardInterrupt

        with self.assertRaises(KeyboardInterrupt):
            fetch_toolchain(self.dest, url, sha, size, interrupt)
        self.assertFalse(self.dest.exists())
        self.assertEqual(self.leftovers(), [])


class MainTest(unittest.TestCase):
    def test_check_windows_missing(self):
        rc, lines, _ = run_main(["check", "--platform", "windows", "--toolchain", str(tmpdir())])
        self.assertEqual(rc, 1)
        self.assertEqual(lines[0], {
            "event": "missing", "id": "toolchain", "name": lines[0]["name"], "blocking": True,
            "hint": lines[0]["hint"],
            "download": {"url": PACK_URL, "size": PACK_SIZE, "sha256": PACK_SHA}})
        self.assertEqual(lines[-1], {"event": "result", "code": 1, "missing": 1})
        self.assertEqual(len(lines), 2)

    def test_check_windows_complete(self):
        tc = tmpdir()
        for f in PACK_FILES:
            (tc / f).parent.mkdir(parents=True, exist_ok=True)
            (tc / f).write_text("")
        rc, lines, _ = run_main(["check", "--platform", "windows", "--toolchain", str(tc)])
        self.assertEqual((rc, lines), (0, [{"event": "result", "code": 0, "missing": 0}]))

    @unittest.skipIf(os.name == "nt", "Dummy-Werkzeuge sind Shell-Skripte")
    def test_check_linux_only_nonblocking_is_exit_0(self):
        tmp = tmpdir()
        env = fake_path(tmp, sdl3=False)
        with mock.patch.object(itf_tools, "ZLIB_HEADER", tmp / "x.h"):
            rc, lines, _ = run_main(["check", "--platform", "linux"], env=env)
        self.assertEqual(rc, 0)
        self.assertEqual([(o["event"], o.get("id")) for o in lines], [("missing", "sdl3-source"), ("result", None)])
        self.assertEqual(lines[0]["download"]["size"], 0)
        self.assertEqual(lines[-1], {"event": "result", "code": 0, "missing": 0})

    def test_default_platform(self):
        self.assertEqual(itf_tools.default_platform(), "windows" if os.name == "nt" else "linux")

    def test_usage_errors(self):
        for argv in ([], ["frobnicate"], ["check", "--platform", "mac"], ["check", "--toolchain"],
                     ["check", "--unbekannt"], ["fetch"], ["fetch", "python"], ["fetch", "toolchain", "extra"]):
            with self.subTest(argv):
                rc, lines, err = run_main(argv)
                self.assertEqual(rc, 2)
                self.assertEqual(lines[-1], {"event": "result", "code": 2})
                self.assertEqual(lines[0]["event"], "error")
                self.assertNotIn("Traceback", err)

    def test_help(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(main(["check", "--help"]), 0)
        self.assertIn("fetch toolchain", out.getvalue())
        self.assertNotIn("OVERRIDE", itf_tools.__doc__)

    def test_fetch_success(self):
        tmp = tmpdir()
        url, sha, size = make_pack(tmp)
        dest = tmp / "tc" / "v1"
        rc, lines, _ = run_main(["fetch", "toolchain", "--toolchain", str(dest)],
                                env={"ITF_TOOLS_URL_OVERRIDE": url, "ITF_TOOLS_SHA_OVERRIDE": sha})
        self.assertEqual(rc, 0)
        self.assertEqual(check_toolchain(dest), [])
        self.assertEqual(lines[-1], {"event": "result", "code": 0})
        progress = [o for o in lines[:-1]]
        self.assertTrue(progress)
        for o in progress:
            self.assertEqual(set(o), {"event", "id", "done", "total"})
            self.assertEqual((o["event"], o["id"]), ("progress", "toolchain"))
        self.assertEqual(progress[-1]["done"], size)

    def test_fetch_wrong_checksum(self):
        tmp = tmpdir()
        url, _, _ = make_pack(tmp)
        dest = tmp / "tc" / "v1"
        # Ohne SHA-Override gilt die Prüfsumme des echten Pakets.
        rc, lines, err = run_main(["fetch", "toolchain", "--toolchain", str(dest)],
                                  env={"ITF_TOOLS_URL_OVERRIDE": url})
        self.assertEqual(rc, 1)
        self.assertEqual(lines[-2], {"event": "error", "code": 1,
                                     "message": "Download beschädigt (Prüfsumme stimmt nicht)"})
        self.assertEqual(lines[-1], {"event": "result", "code": 1})
        self.assertFalse(dest.exists())
        self.assertEqual(err, "")

    def test_fetch_complete_dest_returns_at_once(self):
        tc = tmpdir()
        for f in PACK_FILES:
            (tc / f).parent.mkdir(parents=True, exist_ok=True)
            (tc / f).write_text("")
        rc, lines, _ = run_main(["fetch", "toolchain", "--toolchain", str(tc)],
                                env={"ITF_TOOLS_URL_OVERRIDE": (tc / "fehlt.zip").as_uri()})
        self.assertEqual((rc, lines), (0, [{"event": "result", "code": 0}]))

    def test_fetch_interrupt_has_no_traceback(self):
        tmp = tmpdir()
        with mock.patch.object(itf_tools, "fetch_toolchain", side_effect=KeyboardInterrupt):
            rc, lines, err = run_main(["fetch", "toolchain", "--toolchain", str(tmp / "tc")])
        self.assertEqual(rc, 1)
        self.assertEqual([o["event"] for o in lines], ["error", "result"])
        self.assertIn("abgebrochen", lines[0]["message"])
        self.assertNotIn("Traceback", err)

    def test_unexpected_error_has_no_traceback(self):
        with mock.patch.object(itf_tools, "check", side_effect=RuntimeError("bumm")):
            rc, lines, err = run_main(["check", "--platform", "linux"])
        self.assertEqual(rc, 1)
        self.assertEqual([o["event"] for o in lines], ["error", "result"])
        self.assertNotIn("Traceback", err)

    def test_non_ascii_is_not_escaped(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            main(["check", "--platform", "windows", "--toolchain", str(tmpdir() / "ö")])
        self.assertNotIn("\\u", out.getvalue())


if __name__ == "__main__":
    unittest.main()
