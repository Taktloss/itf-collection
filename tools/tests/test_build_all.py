"""Tests für tools/build_all.py (nur Standardbibliothek)."""
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))
ROOT = TOOLS.parent

from build_all import (  # noqa: E402
    UsageError, build_dir_name, cmake_game_args, ipo_enabled, parse_args)


class OptionsTest(unittest.TestCase):
    def test_defaults(self):
        o = parse_args(["--itf1996", "a.cue"])
        self.assertEqual((o.build_type, o.platform, o.lto, o.jobs), ("Release", "linux", True, 0))
        self.assertEqual(o.discs, {"itf1996": "a.cue"})

    def test_no_disc_is_usage_error(self):
        with self.assertRaises(UsageError):
            parse_args([])

    def test_launcher_only_needs_no_disc(self):
        self.assertTrue(parse_args(["--launcher-only"]).launcher_only)

    def test_bad_build_type(self):
        with self.assertRaises(UsageError):
            parse_args(["--itf1996", "a", "--build-type", "Fast"])

    def test_bad_platform(self):
        with self.assertRaises(UsageError):
            parse_args(["--itf1996", "a", "--platform", "mac"])

    def test_unknown_option(self):
        with self.assertRaises(UsageError):
            parse_args(["--itf1996", "a", "--fast"])

    def test_new_options(self):
        o = parse_args(["--itf2000", "b", "--install", "play", "--json-progress", "--jobs", "4",
                        "--toolchain", "tc", "--no-launcher", "--android-abi", "arm64-v8a"])
        self.assertEqual((o.install, o.json_progress, o.jobs, o.toolchain, o.no_launcher),
                         ("play", True, 4, "tc", True))
        self.assertEqual(o.android_abis, ["arm64-v8a"])

    def test_build_dir_names(self):
        self.assertEqual(build_dir_name(parse_args(["--itf1996", "a", "--build-type", "Dev"])), "build-dev")
        self.assertEqual(build_dir_name(parse_args(["--itf1996", "a", "--build-type", "Debug"])), "build-debug")
        self.assertEqual(build_dir_name(parse_args(["--itf1996", "a", "--platform", "windows"])),
                         "build-release-win64")
        self.assertEqual(build_dir_name(parse_args(["--itf1996", "a", "--platform", "android"]), "arm64-v8a"),
                         "build-release-android-arm64")
        self.assertEqual(build_dir_name(parse_args(["--itf1996", "a", "--platform", "android"]), "x86_64"),
                         "build-release-android-x86_64")

    def test_ipo(self):
        self.assertTrue(ipo_enabled(parse_args(["--itf1996", "a"])))
        self.assertFalse(ipo_enabled(parse_args(["--itf1996", "a", "--no-lto"])))
        self.assertFalse(ipo_enabled(parse_args(["--itf1996", "a", "--build-type", "Dev"])))
        self.assertFalse(ipo_enabled(parse_args(["--itf1996", "a", "--platform", "android"])))

    def test_cmake_args_linux_match_sh(self):
        a = cmake_game_args(parse_args(["--itf1996", "a"]), ROOT, "itf1996", False)
        for x in ["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DPSX_RUNTIME_IPO=ON",
                  "-DPSXRECOMP_REQUIRE_GAME_C=ON", "-DPSX_DEBUG_TOOLS=OFF",
                  "-DPSXRECOMP_FORCE_SETUP_HOST=OFF", "-DPSXRECOMP_ALLOW_NO_BIOS=OFF",
                  "-DCMAKE_C_COMPILER=gcc", "-DCMAKE_CXX_COMPILER=g++"]:
            self.assertIn(x, a)

    def test_cmake_args_dev_and_nolto(self):
        a = cmake_game_args(parse_args(["--itf1996", "a", "--build-type", "Dev"]), ROOT, "itf1996", False)
        self.assertIn("-DPSX_DEBUG_TOOLS=ON", a)
        self.assertIn("-DPSX_RUNTIME_IPO=OFF", a)
        d = cmake_game_args(parse_args(["--itf1996", "a", "--build-type", "Debug"]), ROOT, "itf1996", False)
        self.assertIn("-DCMAKE_BUILD_TYPE=Debug", d)

    def test_cmake_args_windows_cross(self):
        a = cmake_game_args(parse_args(["--itf1996", "a", "--platform", "windows"]), ROOT, "itf1996", False)
        self.assertIn(f"-DCMAKE_TOOLCHAIN_FILE={ROOT / 'tools/cmake/toolchain-mingw-w64.cmake'}", a)
        self.assertFalse(any(x.startswith("-DCMAKE_C_COMPILER") for x in a))

    def test_cmake_args_windows_native(self):
        a = cmake_game_args(parse_args(["--itf1996", "a", "--platform", "windows"]), ROOT, "itf1996", True)
        self.assertIn("-DCMAKE_CXX_FLAGS=-DFMT_CONSTEVAL=", a)
        self.assertFalse(any(x.startswith("-DCMAKE_TOOLCHAIN_FILE") for x in a))


if __name__ == "__main__":
    unittest.main()
