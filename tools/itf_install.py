#!/usr/bin/env python3
"""itf_install.py – installiert ein gebautes Spiel in einen Spielordner.

Kopiert die Spiel-EXE und ihre Laufzeitdateien aus einem Build-Ordner nach
<ziel>/ (z. B. play/games/itf1996/). Spielstände und persönliche Dateien im
Ziel (USER_PATHS) werden nie gelöscht oder überschrieben – außer disc.cfg,
wenn --disc angegeben ist; aus dem Build-Ordner werden sie auch nicht
mitgenommen. keybinds.ini kommt nur dazu, wenn sie im Ziel fehlt. Veraltete
Programmdateien dürfen bleiben.

Aufruf: tools/itf_install.py <build-ordner> <ziel> [--disc <pfad>]
Exit-Codes: 0 ok, 1 Fehler, 2 Aufruffehler.
"""
from __future__ import annotations

import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROGRAM_FILES = ("game.toml", "game_options.toml")
PROGRAM_DIRS = ("bios", "mods", "assets")
USER_PATHS = ("mc", "settings.toml", "input.ini", "disc.cfg", "mods/state.toml", "mods/texture-packs",
              "bestzeiten.txt")


def find_exe(build_dir: Path) -> Path:
    for p in sorted(build_dir.glob("International_Track*")):
        if p.is_file() and p.suffix in ("", ".exe"):
            return p
    raise FileNotFoundError(f"keine Spiel-EXE in {build_dir}")


def is_user_path(rel: Path) -> bool:
    parts = rel.as_posix()
    return any(parts == u or parts.startswith(u + "/") for u in USER_PATHS)


def copy_tree(src: Path, dest: Path, rel: Path) -> None:
    for p in sorted(src.iterdir()):
        r = rel / p.name
        if is_user_path(r):
            continue
        if p.is_dir():
            copy_tree(p, dest, r)
        else:
            (dest / r).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(p, dest / r)


def install_game(build_dir: Path, dest: Path, root: Path, disc: str | None) -> None:
    exe = find_exe(build_dir)
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(exe, dest / exe.name)
    for f in PROGRAM_FILES:
        if (build_dir / f).is_file():
            shutil.copy2(build_dir / f, dest / f)
    for d in PROGRAM_DIRS:
        if (build_dir / d).is_dir():
            copy_tree(build_dir / d, dest, Path(d))
    # Die Runtime speichert umbelegte Tasten in keybinds.ini: nur beim ersten
    # Mal die mitgelieferte Belegung hinlegen.
    if not (dest / "keybinds.ini").exists():
        shutil.copy2(root / "shared/input/keybinds.ini", dest / "keybinds.ini")
    shutil.copy2(root / "shared/graphics_presets.toml", dest / "graphics_presets.toml")
    if disc:
        (dest / "disc.cfg").write_text(disc + "\n", encoding="utf-8")


def main(argv: list[str]) -> int:
    if len(argv) not in (2, 4) or (len(argv) == 4 and argv[2] != "--disc"):
        print(__doc__, file=sys.stderr)
        return 2
    try:
        install_game(Path(argv[0]), Path(argv[1]), ROOT, argv[3] if len(argv) == 4 else None)
    except OSError as e:
        print(f"Fehler: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
