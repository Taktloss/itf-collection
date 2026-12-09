#!/usr/bin/env python3
"""itf_tools.py – prüft die Build-Werkzeuge für den Setup-Assistenten.

Sagt, welche Werkzeuge zum Bauen fehlen, und lädt unter Windows das
Werkzeugpaket cmake-clang-v1 von psxrecomp herunter. Installiert unter Linux
nichts selbst (kein sudo), sondern nennt den Befehl zum Kopieren.

Aufruf:
  tools/itf_tools.py check [--platform linux|windows] [--toolchain <dir>]
  tools/itf_tools.py fetch toolchain [--toolchain <dir>]

Optionen:
  --platform <p>     linux oder windows (Standard: das laufende System)
  --toolchain <dir>  Ordner des Werkzeugpakets (nur Windows; Standard
                     %LOCALAPPDATA%/retcomm/toolchains/cmake-clang-v1/<tag>)
  -h, --help         diese Hilfe

Ausgabe: je Ereignis genau ein JSON-Objekt pro Zeile auf stdout (UTF-8):
  {"event":"missing","id":…,"name":…,"blocking":true|false,"hint":…,
   "download":null|{"url":…,"size":<bytes, 0 = unbekannt>,"sha256":…}}
  {"event":"progress","id":"toolchain","done":<bytes>,"total":<bytes>}
  {"event":"error","message":…,"code":c}
  {"event":"result","code":c[,"missing":<anzahl blockierender>]}
Die result-Zeile ist immer die letzte.

check, linux:   gcc, g++, cmake, ninja, Python ≥ 3.11, zlib-Entwicklerdateien
                (blockierend) und SDL3 ≥ 3.4 (nicht blockierend: fehlt es,
                übersetzt der Build es aus der Quelle laut
                psxrecomp/third_party/deps.manifest).
check, windows: das Werkzeugpaket (blockierend, mit Download-Angaben).
fetch:          lädt das Paket, prüft SHA-256, entpackt neben das Ziel und
                setzt es erst nach bestandener Prüfung ein. Ein vollständiges
                Paket am Ziel wird nie angefasst.
Exit-Codes: 0 ok (nichts Blockierendes fehlt), 1 es fehlt etwas bzw. Fehler,
2 Aufruffehler.
"""
from __future__ import annotations

import hashlib
import http.client
import json
import os
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from dataclasses import asdict, dataclass
from pathlib import Path, PurePosixPath
from typing import Callable, Mapping, TextIO

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_all import TOOLCHAIN_TAG, check_toolchain, default_toolchain_dir  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
PLATFORMS = ("linux", "windows")
OS_RELEASE = Path("/etc/os-release")
ZLIB_HEADER = Path("/usr/include/zlib.h")
MIN_PYTHON = (3, 11)
MIN_SDL3 = "3.4"
DEPS_MANIFEST = "psxrecomp/third_party/deps.manifest"

TOOLCHAIN_URL = ("https://github.com/RetroPortingToolKit/RetroPorting-Toolchains/releases/download/"
                 "{tag}/cmake-clang-v1-windows-x64.zip")
# Größe und SHA-256 je Paketversion. Ein Wechsel von build_all.TOOLCHAIN_TAG
# braucht hier einen neuen Eintrag (Projektänderung mit neuem Test).
TOOLCHAIN_PACKS = {
    "v1.0.14": (209497009, "28da9742385e7ff875b3d9311e8ed89dbdc84f27b6ecba2bc0d0acc11f6d2b4d"),
}

PROGRESS_INTERVAL = 0.1  # Sekunden zwischen zwei Fortschrittsmeldungen
CHUNK = 256 * 1024
TIMEOUT = 60  # Sekunden ohne Daten, bis der Download als abgebrochen gilt

# Paketnamen je Paketverwaltung; gcc und g++ kommen aus demselben Paket.
PACKAGES = {
    "gcc": {"dnf": "gcc", "apt": "build-essential", "pacman": "base-devel"},
    "g++": {"dnf": "gcc-c++", "apt": "build-essential", "pacman": "base-devel"},
    "cmake": {"dnf": "cmake", "apt": "cmake", "pacman": "cmake"},
    "ninja": {"dnf": "ninja-build", "apt": "ninja-build", "pacman": "ninja"},
    "python3": {"dnf": "python3", "apt": "python3", "pacman": "python"},
    "zlib": {"dnf": "zlib-ng-compat-devel", "apt": "zlib1g-dev", "pacman": "zlib"},
}
INSTALL = {"dnf": "sudo dnf install", "apt": "sudo apt install", "pacman": "sudo pacman -S"}
# ID bzw. ID_LIKE aus /etc/os-release → Paketverwaltung.
DISTROS = {
    "fedora": "dnf", "nobara": "dnf", "rhel": "dnf", "centos": "dnf",
    "debian": "apt", "ubuntu": "apt", "linuxmint": "apt", "mint": "apt",
    "arch": "pacman",
}
GENERIC = {"python3": "python3 (ab 3.11)", "zlib": "zlib (Entwicklerdateien)"}
NAMES = {
    "gcc": "GCC (C-Compiler)",
    "g++": "G++ (C++-Compiler)",
    "cmake": "CMake",
    "ninja": "Ninja",
    "zlib": "zlib-Entwicklerdateien",
}


class ToolError(Exception):
    """Fehler mit deutscher Meldung für den Assistenten."""


class UsageError(Exception):
    """Aufruffehler (Exit-Code 2)."""


@dataclass(frozen=True)
class Download:
    url: str
    size: int  # Bytes; 0 = unbekannt
    sha256: str


@dataclass(frozen=True)
class Missing:
    id: str
    name: str
    blocking: bool
    hint: str
    download: Download | None = None


def default_platform() -> str:
    return "windows" if os.name == "nt" else "linux"


# ---- Linux ------------------------------------------------------------------

def package_manager(os_release: Path) -> str | None:
    """dnf, apt oder pacman laut ID/ID_LIKE; None bei unbekannter Distribution."""
    fields: dict[str, str] = {}
    try:
        text = os_release.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return None
    for line in text.splitlines():
        key, sep, value = line.partition("=")
        if sep:
            fields[key.strip()] = value.strip().strip("\"'")
    for name in [fields.get("ID", ""), *fields.get("ID_LIKE", "").split()]:
        if name.lower() in DISTROS:
            return DISTROS[name.lower()]
    return None


def install_hint(ids: list[str], manager: str | None) -> str:
    """Ein kopierbarer Befehl für alles Fehlende, sonst ein allgemeiner Satz."""
    if manager is None:
        return ("Bitte mit der Paketverwaltung der Distribution installieren: "
                + ", ".join(GENERIC.get(i, i) for i in ids))
    packages = list(dict.fromkeys(PACKAGES[i][manager] for i in ids))
    return f"{INSTALL[manager]} {' '.join(packages)}"


def pkg_config(args: list[str], env: Mapping[str, str]) -> bool:
    exe = shutil.which("pkg-config", path=env.get("PATH", ""))
    if not exe:
        return False
    try:
        return subprocess.run([exe, *args], env=dict(env), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                              stderr=subprocess.DEVNULL, timeout=20).returncode == 0
    except (OSError, subprocess.SubprocessError):
        return False


def sdl3_source(root: Path) -> tuple[str, Download] | None:
    """Zeile SDL3 aus dem Manifest von psxrecomp: (Dateiname, Download)."""
    try:
        text = (root / DEPS_MANIFEST).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return None
    for line in text.splitlines():
        cols = line.split()
        if len(cols) >= 4 and cols[0] == "SDL3":
            return cols[1], Download(url=cols[3], size=0, sha256=cols[2])
    return None


def check_linux(root: Path, env: Mapping[str, str], os_release: Path, zlib_header: Path,
                python_version: tuple[int, ...]) -> list[Missing]:
    path = env.get("PATH", "")
    names = dict(NAMES)
    ids = [tool for tool in ("gcc", "g++", "cmake", "ninja") if not shutil.which(tool, path=path)]
    if tuple(python_version[:2]) < MIN_PYTHON:
        ids.append("python3")
        found = ".".join(str(n) for n in python_version[:3])
        names["python3"] = f"Python ≥ {MIN_PYTHON[0]}.{MIN_PYTHON[1]} (gefunden: {found})"
    if not pkg_config(["--exists", "zlib"], env) and not zlib_header.is_file():
        ids.append("zlib")
    hint = install_hint(ids, package_manager(os_release)) if ids else ""
    missing = [Missing(id=i, name=names[i], blocking=True, hint=hint) for i in ids]

    if not pkg_config([f"--atleast-version={MIN_SDL3}", "sdl3"], env):
        source = sdl3_source(root)
        name = f"SDL3 ≥ {MIN_SDL3}" + (f" (Quelle {source[0]})" if source else "")
        missing.append(Missing(id="sdl3-source", name=name, blocking=False,
                               hint="SDL3 wird beim Bauen aus der Quelle übersetzt",
                               download=source[1] if source else None))
    return missing


# ---- Windows ----------------------------------------------------------------

def toolchain_download(env: Mapping[str, str]) -> Download:
    size, sha256 = TOOLCHAIN_PACKS[TOOLCHAIN_TAG]
    url = TOOLCHAIN_URL.format(tag=TOOLCHAIN_TAG)
    # Nur für Tests: anderes Paket unterschieben.
    if env.get("ITF_TOOLS_URL_OVERRIDE"):
        url = env["ITF_TOOLS_URL_OVERRIDE"]
        sha256 = env.get("ITF_TOOLS_SHA_OVERRIDE") or sha256
    return Download(url=url, size=size, sha256=sha256)


def check_windows(toolchain: Path | None, env: Mapping[str, str]) -> list[Missing]:
    pack = toolchain or default_toolchain_dir(env)
    if not check_toolchain(pack):
        return []
    return [Missing(id="toolchain", name=f"Werkzeugpaket cmake-clang-v1 {TOOLCHAIN_TAG}", blocking=True,
                    hint=f"Wird heruntergeladen und nach {pack} entpackt",
                    download=toolchain_download(env))]


def check(platform: str, root: Path, toolchain: Path | None, env: Mapping[str, str], *,
          os_release: Path | None = None, zlib_header: Path | None = None,
          python_version: tuple[int, ...] | None = None) -> list[Missing]:
    """Fehlende Werkzeuge. Die Schlüsselwort-Parameter sind für Tests injizierbar."""
    if platform == "linux":
        return check_linux(root, env, os_release or OS_RELEASE, zlib_header or ZLIB_HEADER,
                           tuple(python_version or sys.version_info[:3]))
    if platform == "windows":
        return check_windows(toolchain, env)
    raise ValueError(f"unbekannte Plattform: {platform}")


# ---- Download des Werkzeugpakets --------------------------------------------

def _rename(src: Path, dst: Path) -> None:
    """Umbenennen; unter Windows mit Geduld, falls ein Virenscanner den Ordner gerade liest."""
    tries = 5 if os.name == "nt" else 1
    for attempt in range(tries):
        try:
            os.rename(src, dst)
            return
        except PermissionError:
            if attempt == tries - 1:
                raise
            time.sleep(0.5)


def _remove(path: Path) -> None:
    try:
        if path.is_dir() and not path.is_symlink():
            shutil.rmtree(path, ignore_errors=True)
        else:
            path.unlink()
    except OSError:
        pass


def _download(url: str, part: Path, size: int, progress: Callable[[int, int], None]) -> str:
    """Lädt url nach part und liefert die SHA-256-Prüfsumme."""
    digest = hashlib.sha256()
    try:
        with urllib.request.urlopen(url, timeout=TIMEOUT) as response, open(part, "wb") as out:
            try:
                total = int(response.headers.get("Content-Length") or 0)
            except ValueError:
                total = 0
            total = total if total > 0 else size
            done = 0
            last = 0.0
            while True:
                chunk = response.read(CHUNK)
                if not chunk:
                    break
                out.write(chunk)
                digest.update(chunk)
                done += len(chunk)
                now = time.monotonic()
                if now - last >= PROGRESS_INTERVAL:
                    last = now
                    progress(done, max(total, done))
        progress(done, done)
    except (OSError, ValueError, http.client.HTTPException) as e:
        # ValueError: unbrauchbare URL; URLError/HTTPError/Timeout sind OSError.
        reason = getattr(e, "reason", None) or e
        raise ToolError(f"Download fehlgeschlagen: {reason}") from e
    return digest.hexdigest()


def _unsafe_entry(name: str) -> bool:
    """Absoluter Pfad, Laufwerksangabe oder '..' – auch mit Backslash."""
    norm = name.replace("\\", "/")
    return norm.startswith("/") or ":" in norm or ".." in norm.split("/")


def _extract(archive: Path, target: Path) -> Path:
    """Entpackt nach target und liefert den Paketordner (target oder sein einziger Unterordner)."""
    try:
        with zipfile.ZipFile(archive) as zf:
            for info in zf.infolist():
                if _unsafe_entry(info.filename):
                    raise ToolError(f"Werkzeugpaket unvollständig: unsicherer Pfad im Archiv ({info.filename})")
            target.mkdir(parents=True)
            zf.extractall(target)
    except (zipfile.BadZipFile, zipfile.LargeZipFile, OSError, EOFError, RuntimeError, NotImplementedError) as e:
        raise ToolError(f"Werkzeugpaket unvollständig: Entpacken fehlgeschlagen ({e})") from e
    lacking = check_toolchain(target)
    if lacking:
        # Manche Pakete haben einen einzelnen Ordner als oberste Ebene.
        entries = list(target.iterdir())
        if len(entries) == 1 and entries[0].is_dir() and not check_toolchain(entries[0]):
            return entries[0]
        raise ToolError("Werkzeugpaket unvollständig: es fehlt " + ", ".join(lacking))
    return target


def _swap_in(pack: Path, dest: Path, old: Path) -> None:
    """Setzt pack als dest ein. Ein vorhandenes dest wandert solange nach old."""
    had_old = dest.exists() or dest.is_symlink()
    try:
        if had_old:
            _remove(old)
            _rename(dest, old)
        try:
            _rename(pack, dest)
        except BaseException:
            if had_old and not dest.exists():
                _rename(old, dest)
            raise
    except OSError as e:
        raise ToolError(f"Werkzeugpaket konnte nicht eingesetzt werden: {e}") from e
    if had_old:
        _remove(old)


def fetch_toolchain(dest: Path, url: str, sha256: str, size: int,
                    progress: Callable[[int, int], None]) -> None:
    """Lädt das Werkzeugpaket und setzt es geprüft als dest ein.

    Ein vollständiges dest bleibt unberührt. Wirft ToolError mit deutscher
    Meldung; Download-Reste werden in jedem Fall entfernt.
    """
    dest = Path(os.path.abspath(dest))
    if dest.is_dir() and not check_toolchain(dest):
        return
    download_dir = dest.parent / ".download"
    filename = PurePosixPath(urllib.parse.urlsplit(url).path).name or "werkzeugpaket.zip"
    archive = download_dir / filename
    part = download_dir / (filename + ".part")
    new = dest.with_name(f"{dest.name}.new-{os.getpid()}")
    old = dest.with_name(f"{dest.name}.old-{os.getpid()}")
    try:
        try:
            download_dir.mkdir(parents=True, exist_ok=True)
        except OSError as e:
            raise ToolError(f"Download fehlgeschlagen: {e}") from e
        if _download(url, part, size, progress).lower() != sha256.lower():
            raise ToolError("Download beschädigt (Prüfsumme stimmt nicht)")
        try:
            os.replace(part, archive)
        except OSError as e:
            raise ToolError(f"Download fehlgeschlagen: {e}") from e
        _remove(new)
        pack = _extract(archive, new)
        _swap_in(pack, dest, old)
    finally:
        for leftover in (part, archive, new):
            if leftover.exists() or leftover.is_symlink():
                _remove(leftover)
        try:
            download_dir.rmdir()  # nur wenn leer
        except OSError:
            pass


# ---- Kommandozeile ----------------------------------------------------------

@dataclass
class Options:
    command: str
    platform: str
    toolchain: Path | None = None


def parse_args(argv: list[str]) -> Options:
    if not argv:
        raise UsageError("Fehler: Befehl fehlt (check oder fetch toolchain)")
    command, rest = argv[0], argv[1:]
    if command not in ("check", "fetch"):
        raise UsageError(f"Fehler: unbekannter Befehl: {command}")
    if command == "fetch":
        if not rest or rest[0] != "toolchain":
            raise UsageError("Fehler: fetch kennt nur: toolchain")
        rest = rest[1:]
    opts = Options(command=command, platform=default_platform())
    i = 0
    while i < len(rest):
        arg = rest[i]
        if arg not in ("--platform", "--toolchain") or (arg == "--platform" and command != "check"):
            raise UsageError(f"Fehler: unbekannte Option: {arg}")
        if i + 1 >= len(rest):
            raise UsageError(f"Fehler: {arg} braucht einen Wert")
        value = rest[i + 1]
        if arg == "--platform":
            if value not in PLATFORMS:
                raise UsageError(f"Fehler: --platform muss linux oder windows sein, nicht: {value}")
            opts.platform = value
        else:
            opts.toolchain = Path(value)
        i += 2
    return opts


def main(argv: list[str], root: Path = ROOT) -> int:
    if any(a in ("-h", "--help") for a in argv):
        print(__doc__)
        return 0
    out: TextIO = sys.stdout
    # Windows: umgeleitete Ausgabe ist cp1252; JSON-Zeilen sind immer UTF-8.
    if hasattr(out, "reconfigure"):
        out.reconfigure(encoding="utf-8", errors="replace")
    if hasattr(sys.stderr, "reconfigure"):
        sys.stderr.reconfigure(errors="replace")

    def emit(obj: dict) -> None:
        out.write(json.dumps(obj, ensure_ascii=False) + "\n")
        out.flush()

    result: dict = {"event": "result", "code": 0}
    env = os.environ
    try:
        opts = parse_args(argv)
        if opts.command == "check":
            missing = check(opts.platform, root, opts.toolchain, env)
            for m in missing:
                emit({"event": "missing", **asdict(m)})
            result["missing"] = sum(1 for m in missing if m.blocking)
            result["code"] = 1 if result["missing"] else 0
        else:
            dest = opts.toolchain or default_toolchain_dir(env)
            pack = toolchain_download(env)
            fetch_toolchain(dest, pack.url, pack.sha256, pack.size,
                            lambda done, total: emit({"event": "progress", "id": "toolchain",
                                                      "done": done, "total": total}))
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
