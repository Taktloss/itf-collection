"""Tests für tools/build_all.py (nur Standardbibliothek)."""
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))
ROOT = TOOLS.parent

import os  # noqa: E402
import tempfile  # noqa: E402

from build_all import (  # noqa: E402
    UsageError, build_dir_name, cmake_game_args, ensure_framework_link, generate_cmd, install_dest,
    check_toolchain, default_toolchain_dir, toolchain_env, TOOLCHAIN_TAG, BuildError, check,
    ipo_enabled, main, parse_args, planned_games)


def main_with_fake_cli(exit_code: int) -> tuple[int, Path]:
    """main() in einem tmp-Projektbaum mit einem CLI, das sofort exit_code liefert."""
    tmp = Path(tempfile.mkdtemp())
    (tmp / "games/itf1996").mkdir(parents=True)
    (tmp / "games/itf1996/game.toml").write_text("")
    (tmp / "psxrecomp").mkdir()
    (tmp / "recomp-ui").mkdir()
    (tmp / "recomp-ui/recomp_ui.cmake").write_text("")
    cli = tmp / "fake_cli.py"
    cli.write_text(f"import sys\nopen(r'{tmp / 'called'}', 'w').write(' '.join(sys.argv[1:]))\n"
                   f"sys.exit({exit_code})\n")
    disc = tmp / "a & b.cue"
    disc.write_text("")
    os.environ["ITF_BUILD_CLI"] = str(cli)
    try:
        rc = main(["--itf1996", str(disc), "--no-launcher"], root=tmp)
    finally:
        del os.environ["ITF_BUILD_CLI"]
    return rc, tmp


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


class FlowTest(unittest.TestCase):
    def test_generate_args_keep_path(self):
        disc = "/x/International Track & Field (Europe)/ITF & Co ä.cue"
        c = generate_cmd(parse_args(["--itf1996", disc]), ROOT, "itf1996", "py")
        self.assertEqual(c[0], "py")
        self.assertEqual(c[c.index("--disc") + 1], disc)
        self.assertEqual(c[c.index("--config") + 1], str(ROOT / "games/itf1996/game.toml"))
        self.assertIn("--no-toolchain-download", c)
        self.assertNotIn("--bios", c)
        b = generate_cmd(parse_args(["--itf1996", disc, "--bios", "x.bin"]), ROOT, "itf1996", "py")
        self.assertEqual(b[b.index("--bios") + 1], str(Path("x.bin").resolve()))

    def test_generate_args_absolute(self):
        c = generate_cmd(parse_args(["--itf1996", "rel/a & b.cue", "--bios", "b/x.bin"]), ROOT, "itf1996", "py")
        self.assertEqual(c[c.index("--disc") + 1], str(Path("rel/a & b.cue").resolve()))
        self.assertEqual(c[c.index("--bios") + 1], str(Path("b/x.bin").resolve()))

    def test_skip_hash_check_reaches_codegen(self):
        c = generate_cmd(parse_args(["--itf1996", "a.cue", "--skip-hash-check"]), ROOT, "itf1996", "py")
        self.assertIn("--skip-hash-check", c)
        self.assertNotIn("--skip-hash-check", generate_cmd(parse_args(["--itf1996", "a.cue"]), ROOT, "itf1996", "py"))

    def test_check_passthrough_only_for_codegen(self):
        with self.assertRaises(BuildError) as e:
            check(2, "Build")
        self.assertEqual(e.exception.code, 1)
        with self.assertRaises(BuildError) as e:
            check(3, "Codegen", passthrough=True)
        self.assertEqual(e.exception.code, 3)

    def test_unexpected_exception_gives_result(self):
        import contextlib
        import io
        import json
        import build_all
        orig = build_all.Builder.run_all

        def boom(self):
            raise RuntimeError("kaputt")
        build_all.Builder.run_all = boom
        out = io.StringIO()
        try:
            with contextlib.redirect_stdout(out):
                rc = main(["--itf1996", "a", "--json-progress"])
        finally:
            build_all.Builder.run_all = orig
        self.assertEqual(rc, 1)
        ev = [json.loads(x) for x in out.getvalue().splitlines()]
        self.assertEqual(ev[-2]["event"], "error")
        self.assertIn("kaputt", ev[-2]["message"])
        self.assertEqual(ev[-1], {"event": "result", "code": 1, "games": []})

    def test_framework_link_dangling_is_replaced(self):
        tmp = Path(tempfile.mkdtemp())
        (tmp / "psxrecomp").mkdir()
        (tmp / "games/x").mkdir(parents=True)
        (tmp / "games/x/psxrecomp").symlink_to(tmp / "woanders")
        ensure_framework_link(tmp / "games/x", tmp)
        self.assertEqual((tmp / "games/x/psxrecomp").resolve(), (tmp / "psxrecomp").resolve())

    def test_framework_link_error_is_message(self):
        tmp = Path(tempfile.mkdtemp())
        (tmp / "psxrecomp").mkdir()
        (tmp / "games/x").mkdir(parents=True)
        os.chmod(tmp / "games/x", 0o500)
        try:
            with self.assertRaises(BuildError):
                ensure_framework_link(tmp / "games/x", tmp)
        finally:
            os.chmod(tmp / "games/x", 0o700)

    def test_only_one_disc_plans_one_game(self):
        self.assertEqual(planned_games(parse_args(["--itf2000", "b.cue"])), ["itf2000"])
        self.assertEqual(planned_games(parse_args(["--itf2000", "b", "--itf1996", "a"])),
                         ["itf1996", "itf2000"])
        self.assertEqual(planned_games(parse_args(["--launcher-only"])), [])

    def test_exit_code_from_generate(self):
        rc, tmp = main_with_fake_cli(exit_code=3)
        self.assertEqual(rc, 3)
        self.assertIn("a & b.cue", (tmp / "called").read_text())
        self.assertFalse((tmp / "games/itf1996/build-release").exists())

    def test_missing_disc_is_usage_error(self):
        rc, tmp = main_with_fake_cli(exit_code=0)
        (tmp / "a & b.cue").unlink()
        rc = main(["--itf1996", str(tmp / "a & b.cue"), "--no-launcher"], root=tmp)
        self.assertEqual(rc, 2)

    def test_install_dest(self):
        o = parse_args(["--itf1996", "a", "--install", "/x/play"])
        self.assertEqual(install_dest(o, "itf1996"), Path("/x/play/games/itf1996"))
        self.assertIsNone(install_dest(parse_args(["--itf1996", "a"]), "itf1996"))
        with self.assertRaises(UsageError):
            parse_args(["--itf1996", "a", "--install", "p", "--platform", "android"])

    def test_framework_link_created(self):
        tmp = Path(tempfile.mkdtemp())
        (tmp / "psxrecomp").mkdir()
        (tmp / "games/x").mkdir(parents=True)
        ensure_framework_link(tmp / "games/x", tmp)
        self.assertTrue((tmp / "games/x/psxrecomp").resolve() == (tmp / "psxrecomp").resolve())
        ensure_framework_link(tmp / "games/x", tmp)  # zweites Mal: nichts passiert

    def test_framework_link_rejects_real_dir(self):
        tmp = Path(tempfile.mkdtemp())
        (tmp / "games/x/psxrecomp").mkdir(parents=True)
        with self.assertRaises(UsageError):
            ensure_framework_link(tmp / "games/x", tmp)


class ToolchainTest(unittest.TestCase):
    def test_tag(self):
        self.assertEqual(TOOLCHAIN_TAG, "v1.0.14")

    def test_toolchain_env(self):
        tc = Path(tempfile.mkdtemp())
        (tc / "deps/lib/cmake/SDL3").mkdir(parents=True)
        (tc / "deps/include").mkdir(parents=True)
        (tc / "deps/include/zlib.h").write_text("")
        e = toolchain_env(tc, {"PATH": "C:/Windows", "PYTHONHOME": "x", "PYTHONPATH": "y"})
        self.assertEqual(e["PATH"], str(tc / "bin") + os.pathsep + "C:/Windows")
        self.assertEqual(e["CC"], str(tc / "bin/clang.exe"))
        self.assertEqual(e["CXX"], str(tc / "bin/clang++.exe"))
        self.assertEqual(e["AR"], str(tc / "bin/llvm-ar.exe"))
        self.assertEqual(e["RANLIB"], str(tc / "bin/llvm-ranlib.exe"))
        self.assertEqual(e["RETCOMM_TOOLCHAIN_DIR"], str(tc))
        self.assertEqual(e["ZLIB_ROOT"], str(tc / "deps"))
        self.assertEqual(e["SDL3_DIR"], str(tc / "deps/lib/cmake/SDL3"))
        self.assertNotIn("PYTHONHOME", e)
        self.assertNotIn("PYTHONPATH", e)
        self.assertEqual(e["PYTHONNOUSERSITE"], "1")

    def test_toolchain_env_without_deps(self):
        e = toolchain_env(Path("/tc"), {"PATH": ""})
        self.assertNotIn("SDL3_DIR", e)
        self.assertNotIn("ZLIB_ROOT", e)

    def test_default_toolchain_dir(self):
        self.assertEqual(default_toolchain_dir({"LOCALAPPDATA": "C:/U/AppData/Local"}),
                         Path("C:/U/AppData/Local/retcomm/toolchains/cmake-clang-v1/v1.0.14"))

    def test_check_toolchain_lists_missing(self):
        tc = Path(tempfile.mkdtemp())
        self.assertEqual(len(check_toolchain(tc)), 4)
        (tc / "bin").mkdir()
        for f in ("clang.exe", "cmake.exe", "ninja.exe"):
            (tc / "bin" / f).write_text("")
        (tc / "deps/lib/cmake/SDL3").mkdir(parents=True)
        self.assertEqual(check_toolchain(tc), [])


if __name__ == "__main__":
    unittest.main()


class StopTest(unittest.TestCase):
    def test_stdin_eof_stops_children(self):
        import json
        import signal
        import subprocess
        import sys
        import time
        tmp = Path(tempfile.mkdtemp())
        (tmp / "games/itf1996").mkdir(parents=True)
        (tmp / "games/itf1996/game.toml").write_text("")
        (tmp / "psxrecomp").mkdir()
        (tmp / "recomp-ui").mkdir()
        (tmp / "recomp-ui/recomp_ui.cmake").write_text("")
        pidfile = tmp / "grandchild.pid"
        cli = tmp / "fake_cli.py"
        cli.write_text("import subprocess, sys, time\n"
                       "c = subprocess.Popen(['sleep', '60'])\n"
                       f"open(r'{pidfile}', 'w').write(str(c.pid))\n"
                       "print('codegen laeuft', flush=True)\n"
                       "time.sleep(60)\n")
        disc = tmp / "a.cue"
        disc.write_text("")
        code = ("import sys; sys.path.insert(0, %r); import build_all; from pathlib import Path; "
                "sys.exit(build_all.main(sys.argv[1:], root=Path(%r)))" % (str(ROOT / "tools"), str(tmp)))
        env = dict(os.environ, ITF_BUILD_CLI=str(cli))
        p = subprocess.Popen([sys.executable, "-c", code, "--itf1996", str(disc), "--no-launcher",
                              "--json-progress", "--stop-on-stdin-eof"],
                             stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=env)
        try:
            deadline = time.monotonic() + 20
            while not pidfile.exists() or not pidfile.read_text():
                self.assertLess(time.monotonic(), deadline, "Fake-CLI startet nicht")
                time.sleep(0.1)
            grandchild = int(pidfile.read_text())
            start = time.monotonic()
            p.stdin.close()
            out, _ = p.communicate(timeout=15)
            self.assertLess(time.monotonic() - start, 10)
            self.assertEqual(p.returncode, 1)
            ev = [json.loads(x) for x in out.splitlines() if x.startswith("{")]
            self.assertEqual(ev[-1]["event"], "result")
            self.assertEqual(ev[-1]["code"], 1)
            self.assertIn("abgebrochen", ev[-2]["message"])
            time.sleep(0.5)
            try:
                os.waitpid(grandchild, os.WNOHANG)
            except ChildProcessError:
                pass
            with self.assertRaises(ProcessLookupError):
                os.kill(grandchild, 0)
        finally:
            if p.poll() is None:
                p.kill()
            if pidfile.exists() and pidfile.read_text():
                try:
                    os.kill(int(pidfile.read_text()), signal.SIGKILL)
                except ProcessLookupError:
                    pass

    def test_open_stdin_exit_is_clean(self):
        # Build-Fehler, während stdin noch offen ist: kein "Fatal Python error"
        # beim Beenden (Lese-Thread hängt im gepufferten stdin).
        import subprocess
        import sys
        tmp = Path(tempfile.mkdtemp())
        (tmp / "games/itf1996").mkdir(parents=True)
        (tmp / "games/itf1996/game.toml").write_text("")
        (tmp / "psxrecomp").mkdir()
        (tmp / "recomp-ui").mkdir()
        (tmp / "recomp-ui/recomp_ui.cmake").write_text("")
        cli = tmp / "fake_cli.py"
        cli.write_text("import sys\nsys.exit(1)\n")
        disc = tmp / "a.cue"
        disc.write_text("")
        code = ("import sys; sys.path.insert(0, %r); import build_all; from pathlib import Path; "
                "sys.exit(build_all.main(sys.argv[1:], root=Path(%r)))" % (str(ROOT / "tools"), str(tmp)))
        proc = subprocess.Popen([sys.executable, "-c", code, "--itf1996", str(disc), "--no-launcher",
                                 "--json-progress", "--stop-on-stdin-eof"],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                                env=dict(os.environ, ITF_BUILD_CLI=str(cli)))
        try:
            proc.wait(timeout=30)  # stdin bleibt offen
            err = proc.stderr.read()
            self.assertEqual(proc.returncode, 1, err)
            self.assertNotIn("Fatal Python error", err)
        finally:
            proc.stdin.close()
            if proc.poll() is None:
                proc.kill()
