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
  --skip-hash-check   Disc auch ohne passende Prüfsumme verwenden (eigener Dump)
  --stop-on-stdin-eof Abbrechen, sobald stdin geschlossen wird (für den Assistenten)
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
import shutil
import stat
import subprocess
import sys
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_progress import Progress  # noqa: E402
from itf_install import install_game  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
GAMES = ("itf1996", "itf2000")
HOST_IS_WINDOWS = os.name == "nt"
# Werkzeugpaket von psxrecomp für Windows nativ (docs/superpowers/specs/
# 2026-12-09-setup-assistent-design.md). Ein Wechsel ist eine Projektänderung
# mit neuem Test.
TOOLCHAIN_TAG = "v1.0.14"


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
    stop_on_stdin_eof: bool = False
    skip_hash_check: bool = False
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
        elif a == "--stop-on-stdin-eof":
            o.stop_on_stdin_eof = True
        elif a == "--skip-hash-check":
            o.skip_hash_check = True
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
    if o.install and o.platform == "android":
        raise UsageError("Fehler: --install gibt es nicht für android (APK)")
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
    if opts.platform == "android":
        return []  # NDK-Toolchain-Datei, je ABI (android_args)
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


# ---- Werkzeugpaket (Windows nativ) -------------------------------------------

def default_toolchain_dir(env) -> Path:
    base = env.get("LOCALAPPDATA") or str(Path.home() / "AppData/Local")
    return Path(base) / "retcomm" / "toolchains" / "cmake-clang-v1" / TOOLCHAIN_TAG


def toolchain_env(pack: Path, base) -> dict[str, str]:
    """Umgebung wie env.bat des Pakets."""
    env = {k: v for k, v in base.items() if k not in ("PYTHONHOME", "PYTHONPATH")}
    old = env.get("PATH", "")
    env["PATH"] = str(pack / "bin") + (os.pathsep + old if old else "")
    env["CC"] = str(pack / "bin/clang.exe")
    env["CXX"] = str(pack / "bin/clang++.exe")
    env["AR"] = str(pack / "bin/llvm-ar.exe")
    env["RANLIB"] = str(pack / "bin/llvm-ranlib.exe")
    env["RETCOMM_TOOLCHAIN_DIR"] = str(pack)
    env["PYTHONNOUSERSITE"] = "1"
    # Abhängigkeiten liegen unter deps/ – nie ZLIB_ROOT/CMAKE_PREFIX_PATH auf
    # das Paket selbst (dessen include/math.h verdirbt libc++, laut env.bat).
    if (pack / "deps/include/zlib.h").is_file():
        env["ZLIB_ROOT"] = str(pack / "deps")
    if (pack / "deps/lib/cmake/SDL3").is_dir():
        env["SDL3_DIR"] = str(pack / "deps/lib/cmake/SDL3")
    return env


def check_toolchain(pack: Path) -> list[str]:
    need = ["bin/clang.exe", "bin/cmake.exe", "bin/ninja.exe", "deps/lib/cmake/SDL3"]
    return [n for n in need if not (pack / n).exists()]


# ---- Ablauf -----------------------------------------------------------------

class BuildError(Exception):
    """Ein Schritt ist fehlgeschlagen; code ist der Exit-Code (1, 2 oder 3)."""

    def __init__(self, message: str, code: int = 1):
        super().__init__(message)
        self.code = code


def planned_games(opts: Options) -> list[str]:
    if opts.launcher_only:
        return []
    return [g for g in GAMES if g in opts.discs]


def install_dest(opts: Options, game: str) -> Path | None:
    return Path(opts.install) / "games" / game if opts.install else None


def cli_path(root: Path) -> Path:
    # ITF_BUILD_CLI nur für Tests.
    return Path(os.environ.get("ITF_BUILD_CLI", root / "psxrecomp" / "psxrecomp_cli.py"))


def generate_cmd(opts: Options, root: Path, game: str, python: str) -> list[str]:
    proj = root / "games" / game
    cmd = [python, str(cli_path(root)), "generate", "--config", str(proj / "game.toml"),
           "--project-root", str(proj), "--disc", str(Path(opts.discs[game]).resolve()),
           "--no-toolchain-download"]
    # Absolute Pfade: die CLI löst relative Pfade gegen --project-root auf.
    if opts.bios:
        cmd += ["--bios", str(Path(opts.bios).resolve())]
    if opts.skip_hash_check:
        cmd.append("--skip-hash-check")
    return cmd


def ensure_framework_link(proj: Path, root: Path) -> None:
    """Die psxrecomp-CLI erwartet das Framework unter <projekt>/psxrecomp.

    Lokaler Link auf das gemeinsame Submodul, nicht committet: unter Linux ein
    Symlink, unter Windows eine Junction (braucht keine Adminrechte).
    """
    link = proj / "psxrecomp"
    target = root / "psxrecomp"
    if _is_link(link):
        try:
            if link.resolve() == target.resolve():
                return
        except OSError:
            pass
        # Verweis ins Leere oder auf einen alten Ort (Ordner verschoben, die
        # Junction speichert einen absoluten Pfad): neu anlegen.
        _remove_link(link)
    elif link.exists():
        raise UsageError(f"Fehler: {link} ist kein Symlink (Setup-Host-Kopie?). Bitte entfernen.")
    try:
        if HOST_IS_WINDOWS:
            import _winapi
            _winapi.CreateJunction(str(target), str(link))
        else:
            link.symlink_to(Path("..") / ".." / "psxrecomp")
    except OSError as e:
        raise BuildError(f"Fehler: Verweis {link} auf psxrecomp lässt sich nicht anlegen ({e}). "
                         "Liegt der Ordner auf einem Laufwerk ohne Verknüpfungen (FAT32/exFAT)?") from e


def _is_link(path: Path) -> bool:
    """Symlink oder Junction (auch unter Python 3.11, dort fehlt os.path.isjunction)."""
    try:
        st = os.lstat(path)
    except OSError:
        return False
    if stat.S_ISLNK(st.st_mode):
        return True
    tag = getattr(stat, "IO_REPARSE_TAG_MOUNT_POINT", None)
    return tag is not None and getattr(st, "st_reparse_tag", 0) == tag


def _remove_link(path: Path) -> None:
    try:
        path.unlink()
    except (IsADirectoryError, PermissionError):
        os.rmdir(path)  # Junction unter Windows


def echo(text: str) -> None:
    print(text, flush=True)


# Abbruch von außen (--stop-on-stdin-eof): der Lese-Thread setzt _stop und
# beendet den laufenden Kindprozess samt seiner Kinder. Signale taugen dafür
# nicht, weil sie unter Windows ein blockiertes Lesen nicht unterbrechen.
_stop = threading.Event()
_lock = threading.Lock()
_current: subprocess.Popen | None = None


def kill_tree(p: subprocess.Popen) -> None:
    """Beendet p und alle seine Kinder (eigene Prozessgruppe, siehe run)."""
    if p.poll() is not None:
        return
    if HOST_IS_WINDOWS:
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(p.pid)],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    else:
        import signal
        try:
            os.killpg(p.pid, signal.SIGTERM)
            for _ in range(50):
                if p.poll() is not None:
                    break
                time.sleep(0.1)
            os.killpg(p.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass


def stop_on_stdin_eof(stream) -> None:
    """Liest stream bis EOF (Assistent schließt die Leitung) und bricht dann ab."""
    # os.read statt des gepufferten Objekts: ein Daemon-Thread, der beim Beenden
    # im gepufferten Lesen hängt, lässt Python mit "Fatal Python error" enden.
    fd = stream.fileno()

    def watch() -> None:
        try:
            while os.read(fd, 4096):
                pass
        except (OSError, ValueError):
            pass
        _stop.set()
        with _lock:
            p = _current
        if p is not None:
            kill_tree(p)
    threading.Thread(target=watch, daemon=True).start()


def run(cmd: list[str], env: dict | None = None, on_line=None) -> int:
    """Startet ohne Shell und reicht jede Ausgabezeile an on_line weiter."""
    global _current
    on_line = on_line or (lambda line: echo(line))
    if _stop.is_set():
        raise KeyboardInterrupt
    # Eigene Prozessgruppe, damit ein Abbruch auch Ninja und Compiler erreicht.
    group = ({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if HOST_IS_WINDOWS
             else {"start_new_session": True})
    try:
        p = subprocess.Popen(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             text=True, encoding="utf-8", errors="replace", **group)
    except OSError as e:
        on_line(f"Fehler: {cmd[0]} lässt sich nicht starten ({e})")
        return 127
    with _lock:
        _current = p
    if _stop.is_set():  # Abbruch kam zwischen Prüfung und Start
        kill_tree(p)
    assert p.stdout is not None
    try:
        for line in p.stdout:
            on_line(line.rstrip("\r\n"))
        rc = p.wait()
        if _stop.is_set():
            raise KeyboardInterrupt
        return rc
    finally:
        with _lock:
            _current = None
        kill_tree(p)  # Abbruch (Ausnahme, Strg+C): nichts zurücklassen
        p.wait()


def check(rc: int, what: str, passthrough: bool = False) -> None:
    """Exit 2/3 nur beim Codegen durchreichen (Aufruffehler, Disc passt nicht)."""
    if rc != 0:
        raise BuildError(f"{what} fehlgeschlagen (Exit {rc})",
                         rc if passthrough and rc in (2, 3) else 1)


class Builder:
    def __init__(self, opts: Options, root: Path):
        self.opts = opts
        self.root = root
        self.env: dict | None = None
        self.ndk: Path | None = None
        self.p = Progress(opts.json_progress)
        self.built: list[str] = []

    def warn(self, text: str) -> None:
        """Fehlerzeile: im Klartext auf stderr wie bisher, im JSON-Modus als Log."""
        if self.p.json_mode:
            self.p.line(text)
        else:
            print(text, file=sys.stderr, flush=True)

    # -- Vorbereitung
    def prepare(self) -> None:
        o, root = self.opts, self.root
        if o.platform == "windows" and HOST_IS_WINDOWS:
            pack = Path(o.toolchain) if o.toolchain else default_toolchain_dir(os.environ)
            missing = check_toolchain(pack)
            if missing:
                raise UsageError(f"Fehler: Werkzeugpaket cmake-clang-v1 {TOOLCHAIN_TAG} unvollständig "
                                 f"unter {pack} (fehlt: {', '.join(missing)})")
            self.env = toolchain_env(pack, os.environ)
        if o.platform == "windows" and not HOST_IS_WINDOWS and shutil.which("x86_64-w64-mingw32-gcc") is None:
            raise UsageError("Fehler: x86_64-w64-mingw32-gcc fehlt (Paket mingw64-gcc-c++)")
        if o.platform == "android":
            if HOST_IS_WINDOWS:
                raise UsageError("Fehler: android geht nur unter Linux")
            sdk = Path(os.environ.get("ANDROID_HOME", Path.home() / "Android/Sdk"))
            ndk = os.environ.get("ANDROID_NDK_HOME")
            if not ndk:
                cands = sorted((sdk / "ndk").glob("*"), key=lambda p: [int(x) if x.isdigit() else x
                                                                     for x in p.name.split(".")])
                ndk = str(cands[-1]) if cands else ""
            self.ndk = Path(ndk)
            if not (self.ndk / "build/cmake/android.toolchain.cmake").is_file():
                raise UsageError("Fehler: Android-NDK nicht gefunden (ANDROID_NDK_HOME)")
            sdl = os.environ.get("PSX_SDL3_SOURCE_DIR",
                                 str(Path.home() / ".cache/itf-collection/src/SDL3-3.4.10"))
            if not (Path(sdl) / "CMakeLists.txt").is_file():
                raise UsageError(f"Fehler: SDL3-Quelle fehlt ({sdl}, Version laut "
                                 "psxrecomp/third_party/deps.manifest)")
            self.env = dict(os.environ, PSX_SDL3_SOURCE_DIR=sdl)
        if not cli_path(root).is_file():
            raise UsageError("Fehler: psxrecomp fehlt – git submodule update --init --recursive")
        if not (root / "recomp-ui/recomp_ui.cmake").is_file():
            raise UsageError("Fehler: recomp-ui fehlt – git submodule update --init --recursive")

    # -- Schritte
    def tool(self, name: str) -> str:
        path = (self.env or os.environ).get("PATH")
        return shutil.which(name, path=path) or name

    def cmake_build(self, game: str, src: Path, build: Path, args: list[str], target: str | None) -> None:
        def on_line(line: str) -> None:
            self.p.build_line(game, line)
        self.p.phase(game, "configure")
        check(run([self.tool("cmake"), "-S", str(src), "-B", str(build)] + args, self.env, on_line),
              "cmake")
        self.p.phase(game, "build")
        cmd = [self.tool("cmake"), "--build", str(build)]
        if target:
            cmd += ["--target", target]
        if self.opts.jobs:
            cmd += ["-j", str(self.opts.jobs)]
        check(run(cmd, self.env, on_line), "Build")

    def build_game(self, game: str) -> bool:
        o, root = self.opts, self.root
        proj = root / "games" / game
        if not (proj / "game.toml").is_file():
            self.p.line(f"== {game}: noch kein Projekt unter games/{game} – übersprungen")
            return False
        disc = o.discs[game]
        if not Path(disc).is_file():
            raise BuildError(f"Fehler: Disc für {game} nicht gefunden: {disc}", 2)
        ensure_framework_link(proj, root)
        self.p.line(f"== {game}: Codegen aus {Path(disc).name}")
        if not o.skip_generate:
            self.p.phase(game, "generate")
            cmd = generate_cmd(o, root, game, sys.executable)
            if o.json_progress:
                cmd.append("--json-progress")
            # Die CLI schreibt UTF-8 (unter Windows sonst cp1252).
            env = dict(self.env or os.environ, PYTHONUTF8="1")
            check(run(cmd, env, lambda line: self.p.cli_line(game, line)), "Codegen", passthrough=True)
        base = cmake_game_args(o, root, game, HOST_IS_WINDOWS)
        if o.platform == "android":
            for abi in o.android_abis:
                d = build_dir_name(o, abi)
                self.p.line(f"== {game}: Build ({o.build_type}) nach games/{game}/{d}")
                self.cmake_build(game, proj, proj / d, base + [
                    f"-DCMAKE_TOOLCHAIN_FILE={self.ndk / 'build/cmake/android.toolchain.cmake'}",
                    f"-DANDROID_ABI={abi}", "-DANDROID_PLATFORM=android-29"], "psx-runtime")
        else:
            d = build_dir_name(o)
            self.p.line(f"== {game}: Build ({o.build_type}) nach games/{game}/{d}")
            self.cmake_build(game, proj, proj / d, base, "psx-runtime")
            dest = install_dest(o, game)
            if dest is not None:
                self.p.phase(game, "install")
                self.p.line(f"== {game}: Installation nach {dest}")
                try:
                    install_game(proj / d, dest, root, str(Path(disc).resolve()))
                except OSError as e:
                    raise BuildError(f"Fehler: Installation fehlgeschlagen: {e}") from e
        return True

    def build_launcher(self) -> None:
        o = self.opts
        d = build_dir_name(o)
        self.p.line(f"== launcher: Build ({o.build_type}) nach launcher/{d}")
        args = ["-G", "Ninja", f"-DCMAKE_BUILD_TYPE={'Debug' if o.build_type == 'Debug' else 'Release'}"]
        args += compiler_args(o, self.root, HOST_IS_WINDOWS)
        self.cmake_build("launcher", self.root / "launcher", self.root / "launcher" / d, args, None)

    def build_android_apk(self) -> None:
        """Spielbibliotheken (gestrippt) und Spieldateien nach android/build/stage,
        dann das APK. Spiele ohne Build fehlen einfach."""
        o, root = self.opts, self.root
        stage = root / "android/build/stage"
        strip = self.ndk / "toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
        shutil.rmtree(stage, ignore_errors=True)
        (stage / "jniLibs").mkdir(parents=True)
        (stage / "assets/games").mkdir(parents=True)
        n = 0
        for game in GAMES:
            data = None
            for abi in o.android_abis:
                d = root / "games" / game / build_dir_name(o, abi)
                libs = sorted(d.glob("lib*.so")) if d.is_dir() else []
                if not libs:
                    continue
                (stage / "jniLibs" / abi).mkdir(parents=True, exist_ok=True)
                check(run([str(strip), "--strip-unneeded", "-o",
                           str(stage / "jniLibs" / abi / libs[0].name), str(libs[0])], None, self.p.line),
                      "strip")
                data = d
            if data is None:
                self.p.line(f"== {game}: kein Android-Build – nicht im APK")
                continue
            g = stage / "assets/games" / game
            g.mkdir(parents=True)
            # Wie tools/package.sh: keine persönlichen Dateien, keine Disc.
            for f in ("game.toml", "game_options.toml"):
                shutil.copy2(data / f, g / f)
            for sub in ("bios", "mods", "assets"):
                if (data / sub).is_dir():
                    shutil.copytree(data / sub, g / sub)
            shutil.copy2(root / "shared/input/keybinds.ini", g / "keybinds.ini")
            shutil.copy2(root / "shared/graphics_presets.toml", g / "graphics_presets.toml")
            n += 1
        if n == 0:
            raise BuildError("Fehler: kein Spiel für Android gebaut")
        self.p.phase("android", "apk")
        check(run([str(root / "tools/android/build_apk.sh"), "--stage", str(stage),
                   "--out", str(root / "android/build/ITF-Collection.apk")], None, self.p.line), "APK")

    def run_all(self) -> None:
        o = self.opts
        self.prepare()
        for game in GAMES:
            if game in planned_games(o):
                try:
                    if self.build_game(game):
                        self.built.append(game)
                except BuildError as e:
                    if str(e).startswith("Fehler"):
                        self.warn(str(e))
                    self.warn(f"== {game}: fehlgeschlagen (Exit {e.code})")
                    raise
            elif not o.launcher_only:
                self.p.line(f"== {game}: keine Disc angegeben – übersprungen")
        if o.platform == "android":
            try:
                self.build_android_apk()
            except BuildError:
                self.warn("== android: APK fehlgeschlagen")
                raise
        elif not o.no_launcher:
            try:
                self.p.phase("launcher", "launcher")
                self.build_launcher()
            except BuildError:
                self.warn("== launcher: fehlgeschlagen")
                raise
        self.p.line("== fertig")


def main(argv: list[str], root: Path = ROOT) -> int:
    if any(a in ("-h", "--help") for a in argv):
        print(__doc__)
        return 0
    json_mode = "--json-progress" in argv
    if hasattr(sys.stderr, "reconfigure"):
        sys.stderr.reconfigure(errors="replace")
    progress = Progress(json_mode)
    builder = None
    try:
        opts = parse_args(argv)
        if opts.stop_on_stdin_eof:
            stop_on_stdin_eof(sys.stdin)
        builder = Builder(opts, root)
        progress = builder.p
        builder.run_all()
    except UsageError as e:
        if json_mode:
            progress.error(str(e), 2)
        else:
            print(e, file=sys.stderr)
        code = 2
    except BuildError as e:
        progress.error(str(e), e.code)
        code = e.code
    except (Exception, KeyboardInterrupt) as e:  # noqa: BLE001 – der Assistent braucht ein result
        msg = "Fehler: abgebrochen" if isinstance(e, KeyboardInterrupt) else f"Fehler: unerwartet: {e!r}"
        if json_mode:
            progress.error(msg, 1)
        else:
            print(msg, file=sys.stderr)
        code = 1
    else:
        code = 0
    progress.result(code, builder.built if builder else [])
    return code

if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
