#!/usr/bin/env bash
# package.sh – stellt aus fertigen Builds einen startfertigen Ordner zusammen.
#
# Das Paket enthält Spielcode (aus der eigenen Disc erzeugt) und ist nur für
# den privaten Gebrauch. Es landet unter dist/ (gitignored) und darf nie
# committet oder hochgeladen werden (CLAUDE.md). Disc-Image, Spielstände und
# persönliche Einstellungen (disc.cfg, settings.toml, input.ini) kommen NICHT
# hinein: Beim ersten Start fragt recomp-ui nach dem Disc-Image.
#
# Aufruf:
#   tools/package.sh [--platform linux|windows] [--build-type Release|Dev]
#                    [--appimage]
#   --appimage   (nur linux) zusätzlich dist/ITF-Collection-x86_64.AppImage.
#                Braucht appimagetool (PATH, ~/.local/bin oder $APPIMAGETOOL).
#                Daten landen in ~/.local/share/itf-collection (tools/appimage/AppRun).
#
# Ausgabe: dist/<platform>/ITF-Collection/
#   itf-collection[.exe] + fonts/      Collection-Launcher
#   games/<spiel>/                     Spiel-EXE mit Laufzeitdateien
# Spiele ohne Build werden übersprungen (ein Spiel allein ist normal).
# Exit-Codes: 0 ok, 1 Fehler, 2 Aufruffehler.
set -euo pipefail

ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
usage() { awk 'NR>1 && /^#/{sub(/^# ?/,"");print;next} NR>1{exit}' "${BASH_SOURCE[0]}"; exit "${1:-0}"; }

PLATFORM=linux BUILD_TYPE=Release APPIMAGE_OUT=0
while [ $# -gt 0 ]; do
    case "$1" in
        --platform) PLATFORM=$2; shift 2 ;;
        --build-type) BUILD_TYPE=$2; shift 2 ;;
        --appimage) APPIMAGE_OUT=1; shift ;;
        -h|--help) usage 0 ;;
        *) echo "Unbekannte Option: $1" >&2; usage 2 ;;
    esac
done
case "$BUILD_TYPE" in
    Release) SUFFIX=release ;; Dev) SUFFIX=dev ;;
    *) echo "Fehler: --build-type muss Release oder Dev sein" >&2; exit 2 ;;
esac
case "$PLATFORM" in
    linux)   DIR="build-$SUFFIX";       EXE_EXT="" ;;
    windows) DIR="build-$SUFFIX-win64"; EXE_EXT=".exe" ;;
    *) echo "Fehler: --platform muss linux oder windows sein" >&2; exit 2 ;;
esac
if [ "$APPIMAGE_OUT" -eq 1 ]; then
    [ "$PLATFORM" = linux ] || { echo "Fehler: --appimage nur mit --platform linux" >&2; exit 2; }
    TOOL=${APPIMAGETOOL:-$(command -v appimagetool appimagetool-x86_64.AppImage 2>/dev/null | head -1 || true)}
    [ -n "$TOOL" ] || TOOL="$HOME/.local/bin/appimagetool-x86_64.AppImage"
    [ -x "$TOOL" ] || { echo "Fehler: appimagetool nicht gefunden (APPIMAGETOOL setzen)" >&2; exit 2; }
fi

# Windows: benötigte DLLs aus der MinGW-Sysroot einsammeln (rekursiv über die
# Importtabelle). Was dort nicht liegt, gehört zu Windows selbst.
MINGW_BIN=${MINGW_BIN:-/usr/x86_64-w64-mingw32/sys-root/mingw/bin}
copy_dlls() {  # <binärdatei> <zielordner>
    local queue=("$1") dest=$2 f dll src
    while [ ${#queue[@]} -gt 0 ]; do
        f=${queue[0]}; queue=("${queue[@]:1}")
        while read -r dll; do
            [ -e "$dest/$dll" ] && continue
            src=$(find "$MINGW_BIN" -maxdepth 1 -iname "$dll" | head -1)
            [ -n "$src" ] || continue
            cp "$src" "$dest/$dll"
            queue+=("$dest/$dll")
        done < <(x86_64-w64-mingw32-objdump -p "$f" | awk '/DLL Name:/{print $3}')
    done
}
if [ "$PLATFORM" = windows ]; then
    command -v x86_64-w64-mingw32-objdump >/dev/null && [ -d "$MINGW_BIN" ] ||
        { echo "Fehler: MinGW-Sysroot fehlt ($MINGW_BIN)" >&2; exit 1; }
fi

OUT="$ROOT/dist/$PLATFORM/ITF-Collection"
rm -rf "$OUT"
mkdir -p "$OUT/games"

# Launcher
LB="$ROOT/launcher/$DIR"
[ -f "$LB/itf-collection$EXE_EXT" ] || { echo "Fehler: Launcher fehlt in $LB (tools/build_all.sh)" >&2; exit 1; }
cp "$LB/itf-collection$EXE_EXT" "$OUT/"
cp -r "$LB/fonts" "$OUT/"
[ "$PLATFORM" = windows ] && copy_dlls "$OUT/itf-collection.exe" "$OUT"

n=0
for game in itf1996 itf2000; do
    B="$ROOT/games/$game/$DIR"
    exe=$(find "$B" -maxdepth 1 -type f -name "International_Track*$EXE_EXT" ! -name "*.json" 2>/dev/null | head -1 || true)
    [ -n "$exe" ] || { echo "== $game: kein Build in games/$game/$DIR – übersprungen"; continue; }
    G="$OUT/games/$game"
    mkdir -p "$G"
    cp "$exe" "$G/"
    # Laufzeitdateien wie im Rauchtest (tools/capture_test.sh), dazu DLLs.
    # input.ini nicht: sie trägt die Pad-GUIDs des Entwicklers, die Runtime
    # legt beim ersten Start eine Standarddatei an.
    for f in game.toml game_options.toml; do
        [ -f "$B/$f" ] && cp "$B/$f" "$G/"
    done
    for d in bios mods assets; do
        [ -d "$B/$d" ] && cp -r "$B/$d" "$G/"
    done
    [ "$PLATFORM" = windows ] && copy_dlls "$G/$(basename "$exe")" "$G"
    # Mitgelieferte Tastaturbelegung, nie die des Entwicklers.
    cp "$ROOT/shared/input/keybinds.ini" "$G/keybinds.ini"
    cp "$ROOT/shared/graphics_presets.toml" "$G/graphics_presets.toml"
    echo "== $game: $(basename "$exe")"
    n=$((n + 1))
done
[ "$n" -gt 0 ] || { echo "Fehler: kein Spiel gebaut" >&2; exit 1; }

cat > "$OUT/LIESMICH.txt" <<'TXT'
International Track & Field Collection (privater Build)

Start: itf-collection (Windows: itf-collection.exe) und ein Spiel wählen.
Jedes Spiel lässt sich auch direkt aus games/<spiel>/ starten.

Beim ersten Start fragt das Spiel nach dem Disc-Image (.cue/.bin) der
eigenen Disc. Spielstände (Memory Cards) und Einstellungen landen im
Ordner des jeweiligen Spiels.

Tastatur (2 Spieler): P1 WASD, Z/X/C/V, Start 1 · P2 Pfeile, J/L/K/I, Start Enter.
Tab = Vorspulen, Esc = Menü.

Dieser Ordner enthält aus der eigenen Disc erzeugten Spielcode und ist
nur für den privaten Gebrauch. Nicht weitergeben oder hochladen.
TXT
echo "== Paket: ${OUT#$ROOT/} ($(du -sh "$OUT" | cut -f1))"

# AppImage: der fertige Ordner unverändert unter usr/lib/itf-collection,
# dazu SDL3 (neu genug, fehlt auf vielen Distributionen). Die übrigen
# Bibliotheken (GL, freetype, harfbuzz, zlib, libcrypto) kommen vom System.
if [ "$APPIMAGE_OUT" -eq 1 ]; then
    APPDIR="$ROOT/dist/.AppDir"
    IMG="$ROOT/dist/ITF-Collection-x86_64.AppImage"
    rm -rf "$APPDIR" "$IMG"
    mkdir -p "$APPDIR/usr/lib"
    cp -a "$OUT" "$APPDIR/usr/lib/itf-collection"
    sdl=$(ldd "$OUT/itf-collection" | awk '/libSDL3\.so/{print $3}')
    [ -n "$sdl" ] || { echo "Fehler: libSDL3 nicht gefunden" >&2; exit 1; }
    cp -L "$sdl" "$APPDIR/usr/lib/"
    install -m 0755 "$ROOT/tools/appimage/AppRun" "$APPDIR/AppRun"
    install -m 0644 "$ROOT/tools/appimage/itf-collection.desktop" "$APPDIR/"
    # Vorläufiges Icon aus dem Framework, bis es ein eigenes gibt.
    install -m 0644 "$ROOT/games/itf1996/assets/psxrecomp.png" "$APPDIR/itf-collection.png"
    ln -s itf-collection.png "$APPDIR/.DirIcon"
    ARCH=x86_64 "$TOOL" --appimage-extract-and-run "$APPDIR" "$IMG" >/dev/null
    rm -rf "$APPDIR"
    echo "== AppImage: ${IMG#$ROOT/} ($(du -sh "$IMG" | cut -f1))"
fi
