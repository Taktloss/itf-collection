"""Tests für tools/itf_install.py."""
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))
ROOT = TOOLS.parent

from itf_install import USER_PATHS, install_game  # noqa: E402


def fake_build(tmp: Path, exe: str = "International_Track___Field") -> Path:
    b = tmp / "build"
    (b / "bios").mkdir(parents=True)
    (b / "bios/OpenBIOS.bin").write_bytes(b"bios")
    (b / "mods/bundled/x").mkdir(parents=True)
    (b / "mods/bundled/x/pkg.toml").write_text("neu")
    (b / "assets").mkdir()
    (b / "assets/a.png").write_bytes(b"png")
    (b / "CMakeFiles").mkdir()
    (b / "build.ninja").write_text("")
    (b / "game.toml").write_text("[game]")
    (b / "game_options.toml").write_text("")
    (b / exe).write_bytes(b"exe")
    (b / (exe + ".execution.json")).write_text("{}")
    return b


class InstallTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())

    def test_fresh_install_layout(self):
        b = fake_build(self.tmp)
        d = self.tmp / "play/games/itf1996"
        install_game(b, d, ROOT, None)
        for f in ["International_Track___Field", "game.toml", "game_options.toml", "bios/OpenBIOS.bin",
                  "mods/bundled/x/pkg.toml", "assets/a.png", "keybinds.ini", "graphics_presets.toml"]:
            self.assertTrue((d / f).is_file(), f)
        for f in ["CMakeFiles", "build.ninja", "International_Track___Field.execution.json", "disc.cfg"]:
            self.assertFalse((d / f).exists(), f)

    def test_reinstall_keeps_user_files(self):
        b = fake_build(self.tmp)
        d = self.tmp / "play/games/itf1996"
        user = {"mc/card1.mcd": b"\x01\x02", "settings.toml": b"a=1", "input.ini": b"x",
                "disc.cfg": b"/alt.cue\n", "bestzeiten.txt": b"Bestzeiten", "mods/state.toml": b"format_version = 2\n",
                "mods/texture-packs/SLES-00333/replacements/a.png": b"tex"}
        for rel, data in user.items():
            (d / rel).parent.mkdir(parents=True, exist_ok=True)
            (d / rel).write_bytes(data)
        install_game(b, d, ROOT, None)
        for rel, data in user.items():
            self.assertEqual((d / rel).read_bytes(), data, rel)
        self.assertEqual((d / "mods/bundled/x/pkg.toml").read_text(), "neu")

    def test_reinstall_keeps_keybinds(self):
        b = fake_build(self.tmp)
        d = self.tmp / "play/games/itf1996"
        install_game(b, d, ROOT, None)
        self.assertEqual((d / "keybinds.ini").read_bytes(), (ROOT / "shared/input/keybinds.ini").read_bytes())
        (d / "keybinds.ini").write_text("eigene Belegung")
        install_game(b, d, ROOT, None)
        self.assertEqual((d / "keybinds.ini").read_text(), "eigene Belegung")

    def test_program_files_are_updated(self):
        b = fake_build(self.tmp)
        d = self.tmp / "play/games/itf1996"
        install_game(b, d, ROOT, None)
        (b / "game.toml").write_text("[game] neu")
        install_game(b, d, ROOT, None)
        self.assertEqual((d / "game.toml").read_text(), "[game] neu")

    def test_disc_cfg_written(self):
        b = fake_build(self.tmp)
        d = self.tmp / "play/games/itf1996"
        install_game(b, d, ROOT, "/x/a & b.cue")
        self.assertEqual((d / "disc.cfg").read_text(encoding="utf-8"), "/x/a & b.cue\n")

    def test_windows_exe(self):
        b = fake_build(self.tmp, "International_Track___Field.exe")
        d = self.tmp / "play/games/itf1996"
        install_game(b, d, ROOT, None)
        self.assertTrue((d / "International_Track___Field.exe").is_file())

    def test_missing_exe_fails(self):
        b = fake_build(self.tmp)
        (b / "International_Track___Field").unlink()
        with self.assertRaises(FileNotFoundError):
            install_game(b, self.tmp / "d", ROOT, None)

    def test_user_paths_constant(self):
        self.assertEqual(USER_PATHS, ("mc", "settings.toml", "input.ini", "disc.cfg",
                                      "mods/state.toml", "mods/texture-packs", "bestzeiten.txt"))


if __name__ == "__main__":
    unittest.main()
