#!/usr/bin/env python3
"""Release-ZIP je Plattform: Quellen ohne Spieldaten plus fertiger Launcher.

Inhalt: alle eingecheckten Dateien (git ls-files --recurse-submodules), dazu
an der ZIP-Wurzel der Launcher mit fonts/, unter Linux SDL3 in lib/ (RUNPATH
$ORIGIN/lib), unter Windows die MinGW-DLLs neben der EXE. Discs, generierter
Code, Builds, play/ und .tools/ werden abgelehnt (Exit 1, kein ZIP).

  tools/make_release.py --platform linux|windows [--version V] [--out dist/release]
  tools/make_release.py --copy-dlls <binärdatei> <zielordner>   (für package.sh)

Exit: 0 ok, 1 Fehler, 2 Aufruf.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parents[1]
MINGW_BIN = Path(os.environ.get("MINGW_BIN", "/usr/x86_64-w64-mingw32/sys-root/mingw/bin"))
OBJDUMP = "x86_64-w64-mingw32-objdump"

DISC_SUFFIXES = {".cue", ".bin", ".iso", ".chd"}
# Freie BIOS-Datei (MIT), gehört zu psxrecomp.
ALLOWED = {"psxrecomp/bios/openbios.bin"}
FORBIDDEN_TOP = {"testdata", "play", ".tools", "dist"}
# Eingecheckte Inhalte der Submodule (u. a. OpenBIOS-Code unter generated/)
# sind Upstream-Quellen; für sie gelten nur die Regeln zu Discs und Captures.
SUBMODULES = ("psxrecomp/", "recomp-ui/")

LIESMICH = """International Track & Field Collection

Dieses Paket enthält keinen Spielcode. Die Spiele werden auf deinem PC aus
deiner eigenen Disc gebaut; nichts wird hochgeladen.

Start: itf-collection (Windows: itf-collection.exe). Der Assistent führt
durch Werkzeuge, Disc-Auswahl und Bauen. Eine Disc reicht, das andere Spiel
lässt sich später hinzufügen.

Ordner: nur A-Z, 0-9 und Leerzeichen im Pfad (keine Umlaute). Unter Windows
einen kurzen Ordner wie C:\\Spiele\\ITF wählen, nicht "Programme".

Spielstände und Einstellungen liegen danach unter play/. Für eine neue
Version: neues Paket entpacken und im Assistenten "Alte Installation
übernehmen..." wählen.
"""


class ReleaseError(Exception):
    pass


def forbidden_entries(names: list[str]) -> list[str]:
    """Pfade (relativ zur Paketwurzel), die nicht ins Release dürfen."""
    bad = []
    for name in names:
        if name in ALLOWED:
            continue
        p = PurePosixPath(name)
        dirs = p.parts[:-1]
        ours = not name.startswith(SUBMODULES)
        if (p.parts[0] in FORBIDDEN_TOP
                or (ours and ("generated" in dirs or "testdata" in dirs or any(d.startswith("build-") for d in dirs)))
                or p.name == "overlay_captures.json" or p.suffix.lower() in DISC_SUFFIXES):
            bad.append(name)
    return bad


def tracked_files(root: Path) -> list[str]:
    out = subprocess.run(["git", "-C", str(root), "ls-files", "-z", "--recurse-submodules"],
                         check=True, capture_output=True).stdout
    names = [n for n in out.decode("utf-8").split("\0") if n]
    # Lokal gelöschte, aber eingecheckte Dateien fallen weg.
    return [n for n in names if (root / n).is_file()]


def collect_dlls(binary: Path, dest: Path, mingw_bin: Path = MINGW_BIN, objdump: str = OBJDUMP) -> list[str]:
    """Kopiert die DLLs aus der MinGW-Sysroot, die binary (rekursiv) braucht.

    Was dort nicht liegt, gehört zu Windows selbst."""
    if shutil.which(objdump) is None or not mingw_bin.is_dir():
        raise ReleaseError(f"MinGW-Sysroot fehlt ({mingw_bin}) oder {objdump} nicht gefunden")
    available = {p.name.lower(): p for p in mingw_bin.iterdir() if p.suffix.lower() == ".dll"}
    copied: list[str] = []
    queue = [binary]
    while queue:
        f = queue.pop(0)
        text = subprocess.run([objdump, "-p", str(f)], check=True, capture_output=True, text=True).stdout
        for line in text.splitlines():
            if "DLL Name:" not in line:
                continue
            dll = line.split("DLL Name:", 1)[1].strip()
            src = available.get(dll.lower())
            target = dest / dll
            if src is None or target.exists():
                continue
            shutil.copy2(src, target)
            copied.append(dll)
            queue.append(target)
    return copied


def check_runpath(binary: Path) -> None:
    text = subprocess.run(["readelf", "-d", str(binary)], check=True, capture_output=True, text=True).stdout
    if "$ORIGIN/lib" not in text:
        raise ReleaseError(f"{binary}: RUNPATH ohne $ORIGIN/lib (launcher/CMakeLists.txt)")


def sdl_library(binary: Path) -> Path:
    text = subprocess.run(["ldd", str(binary)], check=True, capture_output=True, text=True).stdout
    for line in text.splitlines():
        if "libSDL3.so" in line and "=>" in line:
            return Path(line.split("=>", 1)[1].split()[0]).resolve()
    raise ReleaseError("libSDL3 nicht gefunden (ldd)")


def add_file(z: zipfile.ZipFile, src: Path, arcname: str) -> None:
    info = zipfile.ZipInfo.from_file(src, arcname)
    info.compress_type = zipfile.ZIP_DEFLATED
    with open(src, "rb") as f:
        z.writestr(info, f.read(), compresslevel=6)


def build_release(platform: str, version: str, out: Path, root: Path, launcher_dir: Path,
                  build: bool, libs: bool) -> Path:
    exe_name = "itf-collection.exe" if platform == "windows" else "itf-collection"
    if build:
        subprocess.run(["cmake", "--build", str(launcher_dir), "--target", "itf-collection"], check=True,
                       stdout=subprocess.DEVNULL)
    launcher = launcher_dir / exe_name
    if not launcher.is_file():
        raise ReleaseError(f"Launcher fehlt: {launcher}")
    names = tracked_files(root)
    bad = forbidden_entries(names)
    if bad:
        raise ReleaseError("verbotene Datei " + ", ".join(bad[:10]) + (" ..." if len(bad) > 10 else ""))

    extra: list[tuple[Path, str]] = [(launcher, exe_name)]
    fonts = launcher_dir / "fonts"
    if fonts.is_dir():
        extra += [(f, f"fonts/{f.name}") for f in sorted(fonts.iterdir()) if f.is_file()]
    with tempfile.TemporaryDirectory() as tmp:
        staging = Path(tmp)
        if libs and platform == "linux":
            check_runpath(launcher)
            sdl = sdl_library(launcher)
            extra.append((sdl, "lib/libSDL3.so.0"))
        if libs and platform == "windows":
            for dll in collect_dlls(launcher, staging):
                extra.append((staging / dll, dll))
        (staging / "LIESMICH.txt").write_text(LIESMICH, encoding="utf-8")
        extra.append((staging / "LIESMICH.txt", "LIESMICH.txt"))
        clash = sorted(set(names) & {a for _, a in extra})
        if clash:
            raise ReleaseError("Datei doppelt (eingecheckt und Launcher): " + ", ".join(clash))

        out.mkdir(parents=True, exist_ok=True)
        top = f"ITF-Collection-{version}"
        target = out / f"{top}-{platform}-x64.zip"
        partial = target.with_name(target.name + ".part")
        try:
            with zipfile.ZipFile(partial, "w") as z:
                for n in names:
                    add_file(z, root / n, f"{top}/{n}")
                for src, arc in extra:
                    add_file(z, src, f"{top}/{arc}")
            partial.replace(target)
        finally:
            partial.unlink(missing_ok=True)
    return target


def default_version(root: Path) -> str:
    r = subprocess.run(["git", "-C", str(root), "describe", "--tags", "--always", "--dirty"],
                       capture_output=True, text=True)
    return r.stdout.strip() or "unbekannt"


def main(argv: list[str] | None = None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    if argv[:1] == ["--copy-dlls"]:
        if len(argv) != 3:
            print("Aufruf: make_release.py --copy-dlls <binärdatei> <zielordner>", file=sys.stderr)
            return 2
        try:
            collect_dlls(Path(argv[1]), Path(argv[2]))
        except ReleaseError as e:
            print(f"Fehler: {e}", file=sys.stderr)
            return 1
        return 0
    ap = argparse.ArgumentParser(description="Release-ZIP ohne Spieldaten bauen")
    ap.add_argument("--platform", required=True, choices=["linux", "windows"])
    ap.add_argument("--version")
    ap.add_argument("--out", type=Path, default=ROOT / "dist" / "release")
    # Für Tests:
    ap.add_argument("--root", type=Path, default=ROOT, help=argparse.SUPPRESS)
    ap.add_argument("--launcher-dir", type=Path, help=argparse.SUPPRESS)
    ap.add_argument("--no-build", action="store_true", help=argparse.SUPPRESS)
    ap.add_argument("--no-libs", action="store_true", help=argparse.SUPPRESS)
    try:
        opts = ap.parse_args(argv)
    except SystemExit as e:
        return 2 if e.code else 0
    launcher_dir = opts.launcher_dir or opts.root / "launcher" / (
        "build-release-win64" if opts.platform == "windows" else "build-release")
    try:
        target = build_release(opts.platform, opts.version or default_version(opts.root), opts.out, opts.root,
                               launcher_dir, not opts.no_build, not opts.no_libs)
    except (ReleaseError, subprocess.CalledProcessError, OSError) as e:
        print(f"Fehler: {e}", file=sys.stderr)
        return 1
    size = target.stat().st_size / 1e6
    print(f"== {target} ({size:.0f} MB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
