"""Tests für tools/itf_android.py (Android-Werkzeuge für das Setup)."""
import contextlib
import io
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import itf_android  # noqa: E402
from itf_android import ANDROID_PACKAGES, URL_BASE, check, jdk_version, sdk_complete, sdk_dir  # noqa: E402

SHA1 = "0123456789abcdef0123456789abcdef01234567"


def make_sdk(sdk: Path, skip: str = "") -> Path:
    for pid, marker in itf_android.MARKERS.items():
        if pid == skip:
            continue
        f = sdk / ANDROID_PACKAGES[pid].target / marker
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text("x")
    return sdk


def fake_javac(bindir: Path, version: str) -> Path:
    bindir.mkdir(parents=True, exist_ok=True)
    js = bindir / "javac"
    js.write_text(f"#!/bin/sh\necho 'javac {version}' >&2\n")
    js.chmod(0o755)
    return bindir


def make_root(tmp: Path) -> Path:
    root = tmp / "ITF Test & Co"
    m = root / "psxrecomp/third_party/deps.manifest"
    m.parent.mkdir(parents=True)
    m.write_text("SDL3 SDL3-3.4.10.tar.gz " + "a" * 64 + " https://example.invalid/SDL3-3.4.10.tar.gz\n")
    return root


class AndroidCheckTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.root = make_root(self.tmp)
        self.release = self.tmp / "os-release"
        self.release.write_text("ID=fedora\n")
        self.env = {"PATH": str(self.tmp / "leer"), "HOME": str(self.tmp / "home")}

    def tearDown(self):
        self._tmp.cleanup()

    def run_check(self):
        return check(self.root, self.env, os_release=self.release)

    def test_sdk_prefers_complete_system_sdk(self):
        sdk = make_sdk(self.tmp / "sys")
        self.env["ANDROID_HOME"] = str(sdk)
        self.assertEqual(sdk_dir(self.root, self.env), (sdk, False))
        self.assertTrue(sdk_complete(sdk))

    def test_sdk_home_default(self):
        sdk = make_sdk(self.tmp / "home/Android/Sdk")
        self.assertEqual(sdk_dir(self.root, self.env), (sdk, False))

    def test_sdk_incomplete_system_sdk_ignored(self):
        self.env["ANDROID_HOME"] = str(make_sdk(self.tmp / "sys", skip="ndk"))
        self.assertEqual(sdk_dir(self.root, self.env), (self.root / ".tools/android", True))

    def test_check_lists_missing_in_order(self):
        got = self.run_check()
        self.assertEqual([m.id for m in got], ["jdk", "android-license", "android-sdk", "sdl3-source"])
        self.assertTrue(all(m.blocking for m in got))
        self.assertEqual(got[0].hint, "sudo dnf install java-21-openjdk-devel")
        self.assertIn("862 MB", got[2].hint)
        self.assertEqual((got[2].download.url, got[2].download.size), (URL_BASE, 861905972))
        self.assertEqual(got[3].download.sha256, "a" * 64)

    def test_jdk_too_old(self):
        self.env["PATH"] = str(fake_javac(self.tmp / "bin", "11.0.2"))
        self.assertEqual(jdk_version(self.env), 11)
        got = self.run_check()
        self.assertEqual(got[0].id, "jdk")
        self.assertIn("gefunden: 11", got[0].name)

    def test_java_home_first(self):
        self.env["PATH"] = str(fake_javac(self.tmp / "bin", "11.0.2"))
        self.env["JAVA_HOME"] = str(self.tmp / "jdk")
        fake_javac(self.tmp / "jdk/bin", "21.0.5")
        self.assertEqual(jdk_version(self.env), 21)

    def test_license_vermerk_must_be_hash(self):
        lic = self.root / ".tools/android/licenses/android-sdk-license"
        lic.parent.mkdir(parents=True)
        lic.write_text("quatsch\n")
        self.assertIn("android-license", [m.id for m in self.run_check()])
        lic.write_text(SHA1 + "\n")
        self.assertNotIn("android-license", [m.id for m in self.run_check()])

    def test_complete_tree_nothing_missing(self):
        make_sdk(self.root / ".tools/android")
        lic = self.root / ".tools/android/licenses/android-sdk-license"
        lic.parent.mkdir(parents=True)
        lic.write_text(SHA1 + "\n")
        (self.root / ".tools/src/SDL3-3.4.10").mkdir(parents=True)
        (self.root / ".tools/src/SDL3-3.4.10/CMakeLists.txt").write_text("x")
        self.env["PATH"] = str(fake_javac(self.tmp / "bin", "21.0.5"))
        self.assertEqual(self.run_check(), [])
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = itf_android.main(["check"], root=self.root, env=self.env, os_release=self.release)
        self.assertEqual(code, 0)
        self.assertIn('"event": "result", "code": 0', out.getvalue())
        sdk_line = json.loads(out.getvalue().splitlines()[0])
        self.assertEqual(sdk_line, {"event": "sdk", "path": str(self.root / ".tools/android"), "own": True})

    def test_system_sdk_needs_no_license(self):
        self.env["ANDROID_HOME"] = str(make_sdk(self.tmp / "sys"))
        ids = [m.id for m in self.run_check()]
        self.assertNotIn("android-license", ids)
        self.assertNotIn("android-sdk", ids)

    def test_pins(self):
        self.assertEqual(sorted(ANDROID_PACKAGES), ["build-tools", "ndk", "platform", "platform-tools"])
        self.assertEqual(ANDROID_PACKAGES["ndk"].target, "ndk/28.2.13676358")
        self.assertEqual(sum(p.size for p in ANDROID_PACKAGES.values()), 861905972)
        for p in ANDROID_PACKAGES.values():
            self.assertRegex(p.sha256, r"^[0-9a-f]{64}$", p.file)


def write_zip(path: Path, top: str, files: dict[str, str], extra: list[tuple[str, str]] = (),
              link: tuple[str, str] | None = None) -> None:
    """ZIP wie bei Google: eine oberste Ebene, Ausführrechte, optional ein Symlink."""
    import zipfile
    path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path, "w") as z:
        for name, text in files.items():
            info = zipfile.ZipInfo(f"{top}/{name}")
            info.external_attr = 0o100755 << 16
            z.writestr(info, text)
        for name, text in extra:
            z.writestr(name, text)
        if link:
            info = zipfile.ZipInfo(f"{top}/{link[0]}")
            info.external_attr = 0o120777 << 16
            z.writestr(info, link[1])


class AndroidFetchTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.root = make_root(self.tmp)
        self.repo = self.tmp / "repo"
        for p in ANDROID_PACKAGES.values():
            files = {MARKERS_FOR[p.id]: "x", "README": "r"}
            link = ("bin/clang", "clang-19") if p.id == "ndk" else None
            if link:
                files["bin/clang-19"] = "#!/bin/sh\n"
            write_zip(self.repo / p.file, f"top-{p.id}", files, link=link)
        self.env = {"ITF_ANDROID_URL_BASE_OVERRIDE": self.repo.as_uri() + "/", "ITF_ANDROID_SHA_SKIP": "1",
                    "HOME": str(self.tmp / "home")}
        self.sdk = self.root / ".tools/android"
        self.seen: list[str] = []

    def tearDown(self):
        self._tmp.cleanup()

    def progress(self, pid, done, total):
        if not self.seen or self.seen[-1] != pid:
            self.seen.append(pid)

    def test_fetch_places_targets(self):
        itf_android.fetch_android(self.sdk, self.progress, lambda: False, env=self.env)
        self.assertTrue(sdk_complete(self.sdk))
        ndk = self.sdk / "ndk/28.2.13676358"
        self.assertTrue(os.access(ndk / "build/cmake/android.toolchain.cmake", os.X_OK))
        self.assertEqual(os.readlink(ndk / "bin/clang"), "clang-19")
        self.assertFalse((self.root / ".tools/download").exists())
        self.assertEqual(self.seen, ["platform-tools", "platform", "build-tools", "ndk"])

    def test_fetch_bad_checksum_leaves_nothing(self):
        env = dict(self.env)
        del env["ITF_ANDROID_SHA_SKIP"]
        with self.assertRaisesRegex(itf_android.ToolError, "Prüfsumme"):
            itf_android.fetch_android(self.sdk, self.progress, lambda: False, env=env)
        self.assertFalse((self.sdk / "platform-tools").exists())
        self.assertEqual(list((self.root / ".tools").rglob("*.part")), [])
        self.assertFalse((self.root / ".tools/download").exists())

    def test_fetch_interrupted_extract_not_complete(self):
        calls = []

        def cancel():
            calls.append(1)
            return len(self.seen) >= 2  # während des zweiten Pakets
        with self.assertRaisesRegex(itf_android.ToolError, "abgebrochen"):
            itf_android.fetch_android(self.sdk, self.progress, cancel, env=self.env)
        self.assertTrue((self.sdk / "platform-tools/adb").is_file())
        self.assertFalse((self.sdk / "platforms/android-36").exists())
        self.assertEqual([p for p in self.sdk.rglob("*") if p.name.endswith(".new")], [])
        self.assertFalse(sdk_complete(self.sdk))

    def test_stale_leftovers_removed(self):
        (self.sdk / "platforms/android-36.new").mkdir(parents=True)
        part = self.root / ".tools/download/x.part"
        part.parent.mkdir(parents=True)
        part.write_text("alt")
        itf_android.fetch_android(self.sdk, self.progress, lambda: False, env=self.env)
        self.assertFalse((self.sdk / "platforms/android-36.new").exists())
        self.assertFalse(part.exists())

    def test_fetch_skips_present_targets(self):
        make_sdk(self.sdk, skip="ndk")
        itf_android.fetch_android(self.sdk, self.progress, lambda: False, env=self.env)
        self.assertEqual(self.seen, ["ndk"])

    def test_fetch_sdl3_tar(self):
        import tarfile
        src = self.tmp / "sdl/SDL3-3.4.10"
        src.mkdir(parents=True)
        (src / "CMakeLists.txt").write_text("cmake")
        with tarfile.open(self.repo / "SDL3-3.4.10.tar.gz", "w:gz") as t:
            t.add(src, arcname="SDL3-3.4.10")
        got = itf_android.fetch_sdl3(self.root, lambda d, t: None, env=self.env)
        self.assertEqual(got, self.root / ".tools/src/SDL3-3.4.10")
        self.assertTrue((got / "CMakeLists.txt").is_file())

    def test_unsafe_zip_entry_rejected(self):
        p = ANDROID_PACKAGES["platform-tools"]
        write_zip(self.repo / p.file, "top", {"adb": "x"}, extra=[("../boese", "x")])
        with self.assertRaisesRegex(itf_android.ToolError, "unsicher"):
            itf_android.fetch_android(self.sdk, self.progress, lambda: False, env=self.env)
        self.assertFalse((self.root / ".tools/boese").exists())
        self.assertFalse((self.sdk / "boese").exists())

    def test_unsafe_symlink_rejected(self):
        p = ANDROID_PACKAGES["platform-tools"]
        write_zip(self.repo / p.file, "top", {"adb": "x"}, link=("lib/x", "../../../../etc/passwd"))
        with self.assertRaisesRegex(itf_android.ToolError, "unsicher"):
            itf_android.fetch_android(self.sdk, self.progress, lambda: False, env=self.env)


MARKERS_FOR = itf_android.MARKERS


FAKE_BUILD_ALL = r"""
import json, os, sys
from pathlib import Path
root = Path(sys.argv[0]).resolve().parent
(root / "fake_call.json").write_text(json.dumps({"argv": sys.argv[1:], "env": {k: v for k, v in os.environ.items()
    if k.startswith(("ANDROID", "PSX_", "ITF_ANDROID"))}}))
print(json.dumps({"event": "phase", "game": "itf1996", "phase": "generate"}), flush=True)
code = int(os.environ.get("FAKE_EXIT", "0"))
if code == 0:
    apk = Path(os.environ["FAKE_ROOT"]) / "android/build/ITF-Collection.apk"
    apk.parent.mkdir(parents=True, exist_ok=True)
    apk.write_text("neu")
print(json.dumps({"event": "result", "code": code}), flush=True)
sys.exit(code)
"""


class AndroidBuildTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.root = make_root(self.tmp)
        self.discs = {}
        for gid in ("itf1996", "itf2000"):
            disc = self.tmp / f"discs/{gid} & Co.cue"
            disc.parent.mkdir(parents=True, exist_ok=True)
            disc.write_text("cue")
            cfg = self.root / f"play/games/{gid}/disc.cfg"
            cfg.parent.mkdir(parents=True)
            cfg.write_text(f"{disc}\n")
            self.discs[gid] = disc
        fake = self.tmp / "fake/build_all.py"
        fake.parent.mkdir()
        fake.write_text(FAKE_BUILD_ALL)
        self.call = self.tmp / "fake/fake_call.json"
        sdk = make_sdk(self.tmp / "sys")
        self.env = dict(os.environ, ANDROID_HOME=str(sdk), ITF_ANDROID_BUILD_ALL_OVERRIDE=str(fake),
                        FAKE_ROOT=str(self.root), PSX_SDL3_SOURCE_DIR=str(self.tmp / "sdl"))
        self.env.pop("FAKE_EXIT", None)
        self.events = []
        self.apk = self.root / "play/android/ITF-Collection.apk"

    def tearDown(self):
        self._tmp.cleanup()

    def build(self, **kw):
        return itf_android.build_apk(self.root, 4, self.events.append, env=self.env, **kw)

    def test_setup_games_reads_disc_cfg(self):
        self.discs["itf2000"].unlink()
        self.assertEqual(itf_android.setup_games(self.root),
                         [("itf1996", self.discs["itf1996"]), ("itf2000", None)])

    def test_build_passes_discs_abi_env(self):
        self.assertEqual(self.build(), 0)
        call = json.loads(self.call.read_text())
        argv = call["argv"]
        self.assertEqual(argv[argv.index("--platform") + 1], "android")
        self.assertEqual(argv[argv.index("--android-abi") + 1], "arm64-v8a")
        self.assertEqual(argv[argv.index("--itf1996") + 1], str(self.discs["itf1996"]))
        self.assertEqual(argv[argv.index("--itf2000") + 1], str(self.discs["itf2000"]))
        for flag in ("--json-progress", "--stop-on-stdin-eof", "--jobs"):
            self.assertIn(flag, argv)
        env = call["env"]
        self.assertEqual(env["ANDROID_NDK_HOME"], str(self.tmp / "sys/ndk/28.2.13676358"))
        self.assertEqual(env["ITF_ANDROID_KEY_ALIAS"], "itf")
        self.assertEqual(env["ITF_ANDROID_KS_PASS"], "itfcollection")
        self.assertEqual(env["ITF_ANDROID_KEYSTORE"], str(self.root / "play/android/itf.keystore"))
        self.assertEqual(self.apk.read_text(), "neu")
        self.assertIn({"event": "phase", "game": "itf1996", "phase": "generate"}, self.events)
        self.assertNotIn("result", [e.get("event") for e in self.events])  # result schreibt erst itf_android

    def test_build_skips_missing_disc(self):
        self.discs["itf2000"].unlink()
        self.assertEqual(self.build(), 0)
        argv = json.loads(self.call.read_text())["argv"]
        self.assertNotIn("--itf2000", argv)
        self.assertIn({"event": "skip", "id": "itf2000", "reason": "Disc fehlt"}, self.events)

    def test_build_given_discs_replace_setup_games(self):
        """Der Launcher kennt auch Spiele außerhalb von play/games."""
        for gid in ("itf1996", "itf2000"):
            (self.root / f"play/games/{gid}/disc.cfg").unlink()
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = itf_android.main(["build", "--itf2000", str(self.discs["itf2000"])], root=self.root, env=self.env)
        self.assertEqual(code, 0, out.getvalue())
        argv = json.loads(self.call.read_text())["argv"]
        self.assertEqual(argv[argv.index("--itf2000") + 1], str(self.discs["itf2000"]))
        self.assertNotIn("--itf1996", argv)

    def test_build_given_disc_missing(self):
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(itf_android.main(["build", "--itf1996", str(self.tmp / "weg.cue")],
                                              root=self.root, env=self.env), 1)
        self.assertFalse(self.call.exists())

    def test_default_jobs_follow_free_memory(self):
        gb = 1024 * 1024
        self.assertEqual(itf_android.default_jobs(f"MemTotal: 1 kB\nMemAvailable: {6 * gb} kB\n", 16), 4)
        self.assertEqual(itf_android.default_jobs(f"MemAvailable: {60 * gb} kB\n", 16), 16)
        self.assertEqual(itf_android.default_jobs("MemAvailable: 100 kB\n", 16), 1)
        self.assertEqual(itf_android.default_jobs("", 16), 0)

    def test_sdl3_from_user_cache(self):
        cache = self.tmp / "home/.cache/itf-collection/src/SDL3-3.4.10"
        cache.mkdir(parents=True)
        env = {"HOME": str(self.tmp / "home")}
        own = self.root / ".tools/src/SDL3-3.4.10"
        self.assertEqual(itf_android.sdl3_dir(self.root, env), own)
        (cache / "CMakeLists.txt").write_text("x")
        self.assertEqual(itf_android.sdl3_dir(self.root, env), cache)
        own.mkdir(parents=True)
        (own / "CMakeLists.txt").write_text("x")
        self.assertEqual(itf_android.sdl3_dir(self.root, env), own)

    def test_build_no_disc_exit1(self):
        for d in self.discs.values():
            d.unlink()
        with self.assertRaisesRegex(itf_android.ToolError, "keine Disc"):
            self.build()
        self.assertFalse(self.call.exists())

    def test_build_failure_keeps_old_apk(self):
        self.apk.parent.mkdir(parents=True)
        self.apk.write_text("alt")
        self.env["FAKE_EXIT"] = "1"
        self.assertEqual(self.build(), 1)
        self.assertEqual(self.apk.read_text(), "alt")
        self.assertFalse(self.apk.with_name(self.apk.name + ".new").exists())

    def test_build_wrong_disc_exit3(self):
        self.apk.parent.mkdir(parents=True)
        self.apk.write_text("alt")
        self.env["FAKE_EXIT"] = "3"
        self.assertEqual(self.build(), 3)
        self.assertEqual(self.apk.read_text(), "alt")

    def test_build_skip_hash_passthrough(self):
        self.build(skip_hash=True)
        self.assertIn("--skip-hash-check", json.loads(self.call.read_text())["argv"])

    def test_build_space_check(self):
        from unittest import mock
        usage = shutil_usage(free=100_000_000)
        with mock.patch.object(itf_android.shutil, "disk_usage", return_value=usage):
            with self.assertRaisesRegex(itf_android.ToolError, "Zu wenig Platz"):
                self.build()

    def test_build_space_counts_existing_build_dirs_small(self):
        from unittest import mock
        for gid in itf_android.GAMES:
            (self.root / "games" / gid / "build-release-android-arm64").mkdir(parents=True, exist_ok=True)
        usage = shutil_usage(free=400_000_000)
        with mock.patch.object(itf_android.shutil, "disk_usage", return_value=usage):
            self.assertEqual(self.build(), 0)

    @unittest.skipUnless(itf_android.find_java_tool("keytool", os.environ), "keytool fehlt")
    def test_keystore_created_once(self):
        ks = itf_android.ensure_keystore(self.root, os.environ)
        first = ks.read_bytes()
        self.assertEqual(itf_android.ensure_keystore(self.root, os.environ), ks)
        self.assertEqual(ks.read_bytes(), first)


FAKE_ADB = """#!/bin/sh
echo "$@" >> "$(dirname "$0")/adb_calls.txt"
case "$1" in
devices) [ -n "$FAKE_ADB_DEVFAIL" ] && { echo "$FAKE_ADB_DEVFAIL" >&2; exit 1; }
    [ -n "$FAKE_ADB_DEVICES" ] && { printf "$FAKE_ADB_DEVICES"; exit 0; }
    printf 'List of devices attached\\nAAA111\\tdevice\\n\\nBBB222\\tunauthorized\\nCCC333\\toffline\\n' ;;
-s) case "$3 $4" in
    "shell getprop") [ "$5" = ro.product.marketname ] && echo "$FAKE_ADB_MARKET"; [ "$5" = ro.product.model ] && echo "Pixel 9"; exit 0 ;;
    "shell stat") echo "${FAKE_ADB_SIZE:-3}"; exit 0 ;;
    push*) [ -n "$FAKE_ADB_FAIL" ] && { echo "adb: error: $FAKE_ADB_FAIL" >&2; exit 1; }; exit 0 ;;
    esac
    [ -n "$FAKE_ADB_FAIL" ] && { echo "Performing Streamed Install"; echo "adb: failed to install x.apk: Failure [$FAKE_ADB_FAIL: Package org.itfcollection.app signatures do not match]"; exit 1; }
    echo "Performing Streamed Install"; echo "Success" ;;
esac
"""


class AndroidAdbTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.root = make_root(self.tmp)
        sdk = make_sdk(self.tmp / "sys")
        self.adb = sdk / "platform-tools/adb"
        self.adb.write_text(FAKE_ADB)
        self.adb.chmod(0o755)
        self.env = dict(os.environ, ANDROID_HOME=str(sdk), HOME=str(self.tmp / "home"))
        for k in ("FAKE_ADB_FAIL", "FAKE_ADB_DEVFAIL", "FAKE_ADB_DEVICES", "FAKE_ADB_SIZE", "FAKE_ADB_MARKET"):
            self.env.pop(k, None)
        apk = self.root / "play/android/ITF-Collection.apk"
        apk.parent.mkdir(parents=True)
        apk.write_text("apk")
        self.apk = apk

    def tearDown(self):
        self._tmp.cleanup()

    def cli(self, *argv):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
            code = itf_android.main(list(argv), root=self.root, env=self.env)
        return code, [json.loads(line) for line in out.getvalue().splitlines()]

    def test_parse_devices_states(self):
        text = "* daemon started successfully\nList of devices attached\nAAA\tdevice\n\nBBB\tunauthorized\n"
        self.assertEqual(itf_android.parse_devices(text), [("AAA", "device"), ("BBB", "unauthorized")])
        self.assertEqual(itf_android.parse_devices("List of devices attached\n\n"), [])
        text = ("List of devices attached\nDDD\tno permissions (missing udev rules? user is in the plugdev group); "
                "see [http://developer.android.com/tools/device.html]\n")
        self.assertEqual(itf_android.parse_devices(text), [("DDD", "no permissions")])

    def test_devices_no_permissions_hint(self):
        self.env["FAKE_ADB_DEVICES"] = "List of devices attached\\nDDD\\tno permissions (udev rules?)\\n"
        code, lines = self.cli("devices")
        self.assertEqual(code, 0)
        dev = [l for l in lines if l["event"] == "device"][0]
        self.assertEqual(dev["state"], "no permissions")
        self.assertIn("udev", dev["hint"])

    def test_devices_adb_failure_is_error(self):
        self.env["FAKE_ADB_DEVFAIL"] = "error: cannot connect to daemon"
        code, lines = self.cli("devices")
        self.assertEqual(code, 1)
        self.assertFalse([l for l in lines if l["event"] == "hint"])
        self.assertIn("cannot connect to daemon", [l for l in lines if l["event"] == "error"][0]["message"])

    def test_devices_cli_with_hints(self):
        code, lines = self.cli("devices")
        self.assertEqual(code, 0)
        devs = [l for l in lines if l["event"] == "device"]
        self.assertEqual([(d["serial"], d["state"]) for d in devs],
                         [("AAA111", "device"), ("BBB222", "unauthorized"), ("CCC333", "offline")])
        self.assertEqual(devs[1]["hint"], "Am Handy die USB-Debugging-Anfrage bestätigen.")
        self.assertEqual(devs[2]["hint"], "Handy neu verbinden.")

    def test_devices_have_names(self):
        devs = [l for l in self.cli("devices")[1] if l["event"] == "device"]
        self.assertEqual([d["name"] for d in devs], ["Pixel 9", "", ""])
        self.env["FAKE_ADB_MARKET"] = "Xiaomi Pad 6"
        devs = [l for l in self.cli("devices")[1] if l["event"] == "device"]
        self.assertEqual(devs[0]["name"], "Xiaomi Pad 6")

    def test_push_to_download(self):
        code, _ = self.cli("push", "--serial", "AAA111")
        self.assertEqual(code, 0)
        calls = (self.adb.parent / "adb_calls.txt").read_text().splitlines()
        self.assertIn(f"-s AAA111 push {self.apk} /sdcard/Download/ITF-Collection.apk", calls)

    def test_push_incomplete_or_failed(self):
        self.env["FAKE_ADB_SIZE"] = "2"
        code, lines = self.cli("push", "--serial", "AAA111")
        self.assertEqual(code, 1)
        self.assertIn("unvollständig", lines[0]["message"])
        self.env["FAKE_ADB_FAIL"] = "No space left on device"
        code, lines = self.cli("push", "--serial", "AAA111")
        self.assertEqual(code, 1)
        self.assertIn("No space left", lines[0]["message"])

    def test_install_ok(self):
        code, lines = self.cli("install", "--serial", "AAA111")
        self.assertEqual(code, 0)
        calls = (self.adb.parent / "adb_calls.txt").read_text().splitlines()
        self.assertEqual(calls[-1], f"-s AAA111 install -r {self.apk}")

    def test_install_incompatible_message(self):
        self.env["FAKE_ADB_FAIL"] = "INSTALL_FAILED_UPDATE_INCOMPATIBLE"
        code, lines = self.cli("install", "--serial", "AAA111")
        self.assertEqual(code, 1)
        self.assertIn("anderem Schlüssel", lines[0]["message"])
        self.assertIn("Spielstände verloren", lines[0]["message"])

    def test_install_other_failure(self):
        self.assertEqual(itf_android.install_error("adb: failed to install a.apk: Failure [INSTALL_FAILED_INSUFFICIENT_STORAGE]"),
                         "Installation fehlgeschlagen: INSTALL_FAILED_INSUFFICIENT_STORAGE")

    def test_install_restricted_points_to_copy(self):
        self.assertIn("Download kopieren", itf_android.install_error(
            "adb: failed to install a.apk: Failure [INSTALL_FAILED_USER_RESTRICTED: Install canceled by user]"))

    def test_adb_missing(self):
        self.adb.unlink()
        self.env["ANDROID_HOME"] = str(self.tmp / "nichts")
        code, lines = self.cli("devices")
        self.assertEqual(code, 1)
        self.assertIn("adb fehlt", lines[0]["message"])

    def test_install_without_apk(self):
        self.apk.unlink()
        code, lines = self.cli("install", "--serial", "AAA111")
        self.assertEqual(code, 1)
        self.assertIn("APK fehlt", lines[0]["message"])


def shutil_usage(free):
    import collections
    return collections.namedtuple("usage", "total used free")(free * 2, free, free)





FAKE_XML = """<?xml version="1.0" encoding="UTF-8"?>
<sdk:sdk-repository xmlns:sdk="http://schemas.android.com/sdk/android/repo/repository2/03">
<license id="android-sdk-preview-license" type="text">Vorschau</license>
<license id="android-sdk-license" type="text">Terms and Conditions
Abschnitt 1. Bla.</license>
</sdk:sdk-repository>
"""


class AndroidLicenseTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.root = make_root(self.tmp)
        xml = self.tmp / "repository2-3.xml"
        xml.write_text(FAKE_XML, encoding="utf-8")
        self.env = {"ITF_ANDROID_REPO_XML_OVERRIDE": xml.as_uri(), "HOME": str(self.tmp / "home"),
                    "ITF_ANDROID_URL_BASE_OVERRIDE": (self.tmp / "leer").as_uri() + "/"}
        self.sdk = self.root / ".tools/android"

    def tearDown(self):
        self._tmp.cleanup()

    def cli(self, *argv):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
            code = itf_android.main(list(argv), root=self.root, env=self.env)
        return code, [json.loads(line) for line in out.getvalue().splitlines()]

    def test_license_text_from_xml(self):
        text = itf_android.license_text(self.env)
        self.assertTrue(text.startswith("Terms and Conditions"))
        self.assertIn("Abschnitt 1.", text)
        code, lines = self.cli("license")
        self.assertEqual(code, 0)
        self.assertEqual(lines[0]["event"], "license")
        self.assertEqual(lines[0]["sha1"], itf_android.license_sha1(text))

    def test_accept_writes_vermerk(self):
        text = itf_android.license_text(self.env)
        code, _ = self.cli("accept-license", "--sha1", itf_android.license_sha1(text))
        self.assertEqual(code, 0)
        vermerk = (self.sdk / "licenses/android-sdk-license").read_text().strip()
        self.assertEqual(vermerk, itf_android.license_sha1(text))
        self.assertTrue(itf_android.license_accepted(self.sdk))

    def test_accept_rejects_other_hash(self):
        code, lines = self.cli("accept-license", "--sha1", SHA1)
        self.assertEqual(code, 1)
        self.assertIn("Lizenztext hat sich geändert", lines[0]["message"])
        self.assertFalse((self.sdk / "licenses").exists())

    def test_fetch_android_requires_license(self):
        code, lines = self.cli("fetch", "android")
        self.assertEqual(code, 1)
        self.assertIn("Lizenz", lines[0]["message"])
        self.assertFalse(self.sdk.exists())





if __name__ == "__main__":
    unittest.main()
