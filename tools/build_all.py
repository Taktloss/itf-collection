#!/usr/bin/env python3
"""build_all.py – der einzige Build-Weg der Collection (auch für den Setup-Assistenten).

Erzeugt pro Spiel aus der EIGENEN Disc den Spiel-C-Code (psxrecomp generate)
und baut ihn. Spiele ohne angegebene Disc werden übersprungen – ein einzelnes
Spiel ist ein normaler Betriebsmodus. Danach wird der Collection-Launcher
gebaut (enthält keinen Spielcode).

Aufruf:
  tools/build_all.py --itf1996 <cue> [--itf2000 <cue>] [Optionen]
  (tools/build_all.sh ist eine Hülle mit denselben Optionen)

Optionen:
  --itf1996 <cue>     Image von International Track & Field (SLES-00333)
  --itf2000 <cue>     Image von International Track & Field 2 (SLES-02448)
  --bios <datei>      optionales Retail-BIOS (sonst OpenBIOS)
  --build-type <typ>  Release (Standard), Dev (optimiert + TCP-Debugserver)
                      oder Debug (unoptimiert + Debugserver)
  --platform <p>      linux (Standard unter Linux), windows (unter Linux:
                      Cross-Build mit MinGW-w64; unter Windows: nativ mit dem
                      psxrecomp-Werkzeugpaket, dort Standard) oder android
                      (NDK, SDK, JDK 17+, SDL3-Quelle; nur unter Linux)
  --android-abi <a>   ABIs für android, kommagetrennt
                      (Standard arm64-v8a,x86_64; x86_64 für den Emulator)
  --no-lto            Release ohne LTO (Standard: Release mit LTO;
                      android immer ohne)
  --skip-generate     nur bauen (generated/ muss schon existieren)
  --launcher-only     nur den Collection-Launcher bauen (keine Disc nötig);
                      android: nur das APK aus vorhandenen Builds packen
  --no-launcher       den Launcher nicht bauen (Setup-Assistent: er liegt
                      schon fertig im Paket)
  --install <ordner>  gebaute Spiele nach <ordner>/games/<spiel>/ installieren;
                      Spielstände und Einstellungen dort bleiben erhalten
  --jobs <n>          Anzahl paralleler Compiler (Standard: alle Kerne)
  --toolchain <dir>   Werkzeugpaket cmake-clang-v1 (nur Windows nativ;
                      Standard %LOCALAPPDATA%/retcomm/toolchains/
                      cmake-clang-v1/v1.0.14)
  --json-progress     Fortschritt als eine JSON-Zeile je Ereignis auf stdout
  -h, --help          diese Hilfe

Compiler: $CC/$CXX, Standard gcc/g++ (windows-Cross: x86_64-w64-mingw32-*,
windows nativ: Clang aus dem Werkzeugpaket).
Ausgabe: games/<spiel>/build-release | build-dev | build-debug,
         launcher/build-release | build-dev | build-debug/itf-collection,
         bei windows mit Endung -win64 (z. B. build-release-win64),
         bei android build-<typ>-android-<abi> und das APK
         android/build/ITF-Collection.apk (Startseite statt launcher/).
Android-Umgebung: ANDROID_HOME (Standard ~/Android/Sdk), ANDROID_NDK_HOME
(Standard: neuestes NDK im SDK), PSX_SDL3_SOURCE_DIR (Standard
~/.cache/itf-collection/src/SDL3-3.4.10), JAVA_HOME.
Der generierte Spiel-C-Code ist plattformunabhängig: einmal erzeugen,
dann mit --skip-generate für die zweite Plattform bauen.
Exit-Codes: 0 ok, 1 Build-Fehler, 2 Aufruffehler, 3 Disc passt nicht.
"""
from __future__ import annotations

import os
import sys
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAMES = ("itf1996", "itf2000")
HOST_IS_WINDOWS = os.name == "nt"


class UsageError(Exception):
    """Aufruffehler (Exit 2)."""


@dataclass
class Options:
    discs: dict[str, str] = field(default_factory=dict)
    bios: str = ""
    build_type: str = "Release"
    platform: str = "windows" if HOST_IS_WINDOWS else "linux"
    android_abis: list[str] = field(default_factory=lambda: ["arm64-v8a", "x86_64"])
    lto: bool = True
    skip_generate: bool = False
    launcher_only: bool = False
    install: str = ""
    json_progress: bool = False
    jobs: int = 0
    toolchain: str = ""
    no_launcher: bool = False


def parse_args(argv: list[str]) -> Options:
    o = Options()
    i = 0

    def value(name: str) -> str:
        nonlocal i
        if i + 1 >= len(argv):
            raise UsageError(f"Fehler: {name} braucht einen Wert")
        i += 1
        return argv[i]

    while i < len(argv):
        a = argv[i]
        if a in ("--itf1996", "--itf2000"):
            o.discs[a[2:]] = value(a)
        elif a == "--bios":
            o.bios = value(a)
        elif a == "--build-type":
            o.build_type = value(a)
        elif a == "--platform":
            o.platform = value(a)
        elif a == "--android-abi":
            o.android_abis = [x for x in value(a).split(",") if x]
        elif a == "--no-lto":
            o.lto = False
        elif a == "--skip-generate":
            o.skip_generate = True
        elif a == "--launcher-only":
            o.launcher_only = True
        elif a == "--no-launcher":
            o.no_launcher = True
        elif a == "--install":
            o.install = value(a)
        elif a == "--json-progress":
            o.json_progress = True
        elif a == "--jobs":
            v = value(a)
            if not v.isdigit() or int(v) < 1:
                raise UsageError("Fehler: --jobs braucht eine Zahl ab 1")
            o.jobs = int(v)
        elif a == "--toolchain":
            o.toolchain = value(a)
        else:
            raise UsageError(f"Unbekannte Option: {a}")
        i += 1

    if o.build_type not in ("Release", "Dev", "Debug"):
        raise UsageError("Fehler: --build-type muss Release, Dev oder Debug sein")
    if o.platform not in ("linux", "windows", "android"):
        raise UsageError("Fehler: --platform muss linux, windows oder android sein")
    if not o.discs and not o.launcher_only:
        raise UsageError("Fehler: keine Disc angegeben (--itf1996 und/oder --itf2000)")
    return o


def abi_dir(abi: str) -> str:
    """Android-ABI -> Kurzname im Build-Ordner."""
    return "arm64" if abi == "arm64-v8a" else abi


def build_dir_name(opts: Options, abi: str | None = None) -> str:
    name = {"Release": "build-release", "Dev": "build-dev", "Debug": "build-debug"}[opts.build_type]
    if opts.platform == "windows":
        return name + "-win64"
    if opts.platform == "android":
        return f"{name}-android-{abi_dir(abi or opts.android_abis[0])}"
    return name


def ipo_enabled(opts: Options) -> bool:
    # LTO nur für Release: ~10 % schneller, Ergebnis bitgleich (docs/NOTES.md,
    # Phase 6). Mit dem NDK-Clang über ~200 MB generierten Code ungetestet.
    return opts.build_type == "Release" and opts.lto and opts.platform != "android"


def compiler_args(opts: Options, root: Path, host_is_windows: bool) -> list[str]:
    """Compiler-Auswahl für Spiele und Launcher (ohne android)."""
    if opts.platform == "windows":
        if host_is_windows:
            return []  # Clang kommt über CC/CXX aus dem Werkzeugpaket
        return [f"-DCMAKE_TOOLCHAIN_FILE={root / 'tools/cmake/toolchain-mingw-w64.cmake'}"]
    return [f"-DCMAKE_C_COMPILER={os.environ.get('CC', 'gcc')}",
            f"-DCMAKE_CXX_COMPILER={os.environ.get('CXX', 'g++')}"]


def cmake_game_args(opts: Options, root: Path, game: str, host_is_windows: bool) -> list[str]:
    """Argumente nach `cmake -S <proj> -B <build>` für ein Spiel (linux/windows).

    Nicht `psxrecomp_cli.py rebuild`: das erzwingt Clang, und Clang >= 22
    scheitert an der mitgelieferten fmt 9.1.0 (consteval). Gleiche Optionen,
    Compiler wählbar (docs/NOTES.md, Phase 2).
    """
    debug_tools = "OFF" if opts.build_type == "Release" else "ON"
    args = ["-G", "Ninja",
            f"-DCMAKE_BUILD_TYPE={'Debug' if opts.build_type == 'Debug' else 'Release'}"]
    args += compiler_args(opts, root, host_is_windows)
    if opts.platform == "windows" and host_is_windows:
        # fmt 9.1.0 + Clang 22 (C++20): consteval abschalten (docs/NOTES.md, Phase 9).
        args.append("-DCMAKE_CXX_FLAGS=-DFMT_CONSTEVAL=")
    args += [f"-DPSX_RUNTIME_IPO={'ON' if ipo_enabled(opts) else 'OFF'}",
             "-DPSXRECOMP_REQUIRE_GAME_C=ON", f"-DPSX_DEBUG_TOOLS={debug_tools}",
             "-DPSXRECOMP_FORCE_SETUP_HOST=OFF", "-DPSXRECOMP_ALLOW_NO_BIOS=OFF"]
    return args
