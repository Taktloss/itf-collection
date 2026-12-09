"""Tests für tools/itf_android.py (Android-Werkzeuge für das Setup)."""
import contextlib
import io
import os
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import itf_android  # noqa: E402
from itf_android import ANDROID_PACKAGES, check, jdk_version, sdk_complete, sdk_dir  # noqa: E402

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

    def test_system_sdk_needs_no_license(self):
        self.env["ANDROID_HOME"] = str(make_sdk(self.tmp / "sys"))
        ids = [m.id for m in self.run_check()]
        self.assertNotIn("android-license", ids)
        self.assertNotIn("android-sdk", ids)

    def test_pins(self):
        self.assertEqual(sorted(ANDROID_PACKAGES), ["build-tools", "ndk", "platform", "platform-tools"])
        self.assertEqual(ANDROID_PACKAGES["ndk"].target, "ndk/28.2.13676358")
        self.assertEqual(sum(p.size for p in ANDROID_PACKAGES.values()), 861905972)


if __name__ == "__main__":
    unittest.main()
