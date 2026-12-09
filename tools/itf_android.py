#!/usr/bin/env python3
"""itf_android.py – Android-Werkzeuge für das Setup (nur Linux).

Prüft JDK, Android-Pakete, Lizenzvermerk und SDL3-Quelle für den Bau der
Android-APK aus dem PC-Setup (docs/superpowers/specs/2026-12-09-setup-apk-design.md).
Die vier Android-Pakete werden direkt von dl.google.com geladen (kein
sdkmanager), mit fester URL, Größe und Prüfsumme.

Aufruf:
  tools/itf_android.py check

Ausgabe: JSON-Zeilen wie tools/itf_tools.py (missing, error, result).
Exit-Codes: 0 ok, 1 es fehlt etwas bzw. Fehler, 2 Aufruffehler.
"""
from __future__ import annotations

import json
import os
import re
import shutil
import subprocess
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Mapping, TextIO

sys.path.insert(0, str(Path(__file__).resolve().parent))
from itf_tools import INSTALL, OS_RELEASE, Missing, ToolError, UsageError, package_manager, sdl3_source  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
URL_BASE = "https://dl.google.com/android/repository/"
MIN_JDK = 17
JDK_PACKAGES = {"dnf": "java-21-openjdk-devel", "apt": "openjdk-21-jdk", "pacman": "jdk21-openjdk"}


@dataclass(frozen=True)
class Package:
    id: str
    file: str
    size: int
    sha1: str
    sha256: str  # eigene Prüfsumme, ermittelt beim ersten Download (Plan Task 2)
    target: str  # Ordner relativ zur SDK-Wurzel


# Aus repository2-3.xml (2026-12-09). Reihenfolge = Ladereihenfolge (klein zuerst).
ANDROID_PACKAGES: dict[str, Package] = {p.id: p for p in (
    Package("platform-tools", "platform-tools_r37.0.3-linux.zip", 9571024,
            "e1579b288a7ae4e9bc28dedec6a154d78b3c04ed", "", "platform-tools"),
    Package("platform", "platform-36_r02.zip", 65878410,
            "2c1a80dd4d9f7d0e6dd336ec603d9b5c55a6f576", "", "platforms/android-36"),
    Package("build-tools", "build-tools_r36.1_linux.zip", 64195204,
            "936a0d6bd5ae3e2118a7567dddbc95ff67ed46e9", "", "build-tools/36.1.0"),
    Package("ndk", "android-ndk-r28c-linux.zip", 722261334,
            "a7b54a5de87fecd125a17d54f73c446199e72a64", "", "ndk/28.2.13676358"),
)}
# Datei je Ziel, an der ein vollständig entpacktes Paket erkannt wird.
MARKERS = {
    "platform-tools": "adb",
    "platform": "android.jar",
    "build-tools": "apksigner",
    "ndk": "build/cmake/android.toolchain.cmake",
}
LICENSE_ID = "android-sdk-license"
NAMES = {
    "jdk": f"Java (JDK {MIN_JDK} oder neuer)",
    "android-license": "Android-SDK-Lizenz (noch nicht angenommen)",
    "android-sdk": "Android-Werkzeuge (Plattform 36, build-tools 36.1.0, NDK r28c, platform-tools)",
}


def own_sdk(root: Path) -> Path:
    return root / ".tools" / "android"


def sdk_complete(sdk: Path) -> bool:
    return all((sdk / ANDROID_PACKAGES[pid].target / m).is_file() for pid, m in MARKERS.items())


def sdk_dir(root: Path, env: Mapping[str, str]) -> tuple[Path, bool]:
    """(SDK-Wurzel, eigenes .tools/android?). Ein System-SDK zählt nur vollständig."""
    candidates = []
    if env.get("ANDROID_HOME"):
        candidates.append(Path(env["ANDROID_HOME"]))
    if env.get("HOME"):
        candidates.append(Path(env["HOME"]) / "Android" / "Sdk")
    for c in candidates:
        if sdk_complete(c):
            return c, False
    return own_sdk(root), True


def license_accepted(sdk: Path) -> bool:
    try:
        text = (sdk / "licenses" / LICENSE_ID).read_text(encoding="utf-8")
    except OSError:
        return False
    return re.fullmatch(r"[0-9a-f]{40}", text.strip().splitlines()[0] if text.strip() else "") is not None


def jdk_version(env: Mapping[str, str]) -> int | None:
    exe = None
    if env.get("JAVA_HOME"):
        cand = Path(env["JAVA_HOME"]) / "bin" / "javac"
        exe = str(cand) if cand.is_file() else None
    exe = exe or shutil.which("javac", path=env.get("PATH", ""))
    if not exe:
        return None
    try:
        r = subprocess.run([exe, "-version"], env=dict(env), stdin=subprocess.DEVNULL, capture_output=True,
                           text=True, timeout=30)
    except (OSError, subprocess.SubprocessError):
        return None
    m = re.search(r"javac (\d+)(?:\.(\d+))?", r.stdout + r.stderr)
    if not m:
        return None
    major = int(m.group(1))
    return int(m.group(2)) if major == 1 and m.group(2) else major  # javac 1.8 → 8


def sdl3_dir(root: Path, env: Mapping[str, str]) -> Path | None:
    if env.get("PSX_SDL3_SOURCE_DIR"):
        return Path(env["PSX_SDL3_SOURCE_DIR"])
    source = sdl3_source(root)
    if source is None:
        return None
    name = source[0].removesuffix(".tar.gz").removesuffix(".zip")
    return root / ".tools" / "src" / name


def mb(n: int) -> str:
    return f"{round(n / 1e6)} MB"


def check(root: Path, env: Mapping[str, str], *, os_release: Path | None = None) -> list[Missing]:
    missing: list[Missing] = []
    manager = package_manager(os_release or OS_RELEASE)
    found = jdk_version(env)
    if found is None or found < MIN_JDK:
        name = NAMES["jdk"] + (f" (gefunden: {found})" if found is not None else "")
        hint = (f"{INSTALL[manager]} {JDK_PACKAGES[manager]}" if manager
                else f"Bitte ein JDK ab Version {MIN_JDK} mit der Paketverwaltung installieren")
        missing.append(Missing(id="jdk", name=name, blocking=True, hint=hint))
    sdk, own = sdk_dir(root, env)
    if own and not sdk_complete(sdk):
        if not license_accepted(sdk):
            missing.append(Missing(id="android-license", name=NAMES["android-license"], blocking=True,
                                   hint="Der Lizenztext wird vor dem Herunterladen angezeigt"))
        total = sum(p.size for p in ANDROID_PACKAGES.values())
        listing = ", ".join(f"{p.file} ({mb(p.size)})" for p in ANDROID_PACKAGES.values())
        missing.append(Missing(id="android-sdk", name=NAMES["android-sdk"], blocking=True,
                               hint=f"Download {mb(total)} von dl.google.com nach {sdk}: {listing}"))
    sdl = sdl3_dir(root, env)
    if sdl is None or not (sdl / "CMakeLists.txt").is_file():
        source = sdl3_source(root)
        missing.append(Missing(id="sdl3-source", name="SDL3-Quelle" + (f" ({source[0]})" if source else ""),
                               blocking=True, hint=f"Wird nach {sdl} entpackt" if sdl else "Manifest fehlt",
                               download=source[1] if source else None))
    return missing


def main(argv: list[str], root: Path = ROOT, env: Mapping[str, str] | None = None,
         os_release: Path | None = None) -> int:
    if any(a in ("-h", "--help") for a in argv):
        print(__doc__)
        return 0
    env = os.environ if env is None else env
    out: TextIO = sys.stdout

    def emit(obj: dict) -> None:
        out.write(json.dumps(obj, ensure_ascii=False) + "\n")
        out.flush()

    result: dict = {"event": "result", "code": 0}
    try:
        if not argv:
            raise UsageError("Fehler: Befehl fehlt (check)")
        if argv[0] == "check" and len(argv) == 1:
            missing = check(root, env, os_release=os_release)
            for m in missing:
                emit({"event": "missing", **asdict(m)})
            result["missing"] = len(missing)
            result["code"] = 1 if missing else 0
        else:
            raise UsageError(f"Fehler: unbekannter Aufruf: {' '.join(argv)}")
    except UsageError as e:
        print(e, file=sys.stderr)
        result = {"event": "result", "code": 2}
        emit({"event": "error", "message": str(e), "code": 2})
    except ToolError as e:
        result = {"event": "result", "code": 1}
        emit({"event": "error", "message": str(e), "code": 1})
    except (Exception, KeyboardInterrupt) as e:  # noqa: BLE001 – der Assistent braucht ein result
        msg = "Fehler: abgebrochen" if isinstance(e, KeyboardInterrupt) else f"Fehler: unerwartet: {e!r}"
        result = {"event": "result", "code": 1}
        emit({"event": "error", "message": msg, "code": 1})
    emit(result)
    return result["code"]


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
