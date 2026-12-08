#!/usr/bin/env bash
# capture_test.sh – reproduzierbarer, stummer Testlauf eines Spiels.
#
# Kopiert die gebaute EXE samt Laufzeitdateien in einen frischen Testordner,
# legt dort die feste Testvorlage games/<spiel>/tests/settings.toml ab (leere
# Memory Cards unter mc/) und startet den Capture-Modus der Runtime mit einem
# Eingabeskript. Eigene Spielstände und Einstellungen bleiben unberührt.
#
# Aufruf:
#   tools/capture_test.sh <spiel> <disc.cue> <eingabeskript> <ausgabeordner> [Optionen]
#
# Optionen:
#   --build <ordner>    Build-Ordner (Standard games/<spiel>/build-release)
#   --renderer <r>      opengl (Standard) | software | vulkan
#   --from N --to N --every N   aufgenommene Frames (Standard 0, 3000, 100)
#   --size WxH          Bildgröße (Standard 320x240)
#   --wav               Ton als <ausgabeordner>/audio.wav aufzeichnen
#   --settings <datei>  andere Testvorlage als games/<spiel>/tests/settings.toml
#   --mod-state <datei> diese Mod-Auswahl als mods/state.toml verwenden
#                       (Standard: leere Auswahl, alle Mods auf Vorgabe)
#   --report            Laufbericht (psx_last_run_report.json) und ggf.
#                       overlay_captures.json nach <ausgabeordner>/run/ kopieren
#   -h, --help          diese Hilfe
#
# Ergebnis: <ausgabeordner>/frame_NNNNNN.png, log.txt, ggf. audio.wav.
# Hinweis: --memcard-dir der Runtime wird bewusst NICHT verwendet. Mit
# recomp-ui kamen Skripteingaben damit nicht an (docs/NOTES.md, Phase 5).
# Exit-Codes: 0 ok, 1 Lauf fehlgeschlagen, 2 Aufruffehler.
set -euo pipefail

ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
usage() { awk 'NR>1 && /^#/{sub(/^# ?/,"");print;next} NR>1{exit}' "${BASH_SOURCE[0]}"; exit "${1:-0}"; }

[ "${1:-}" = "-h" ] || [ "${1:-}" = "--help" ] && usage 0
[ $# -ge 4 ] || usage 2
GAME=$1 DISC=$2 SCRIPT=$3 OUT=$4; shift 4
BUILD="$ROOT/games/$GAME/build-release"
RENDERER=opengl FROM=0 TO=3000 EVERY=100 SIZE=320x240 WAV=0 SETTINGS="" REPORT=0
while [ $# -gt 0 ]; do
    case "$1" in
        --build) BUILD=$2; shift 2 ;;
        --renderer) RENDERER=$2; shift 2 ;;
        --from) FROM=$2; shift 2 ;;
        --to) TO=$2; shift 2 ;;
        --every) EVERY=$2; shift 2 ;;
        --size) SIZE=$2; shift 2 ;;
        --wav) WAV=1; shift ;;
        --settings) SETTINGS=$2; shift 2 ;;
        --mod-state) MOD_STATE=$2; shift 2 ;;
        --report) REPORT=1; shift ;;
        -h|--help) usage 0 ;;
        *) echo "Unbekannte Option: $1" >&2; usage 2 ;;
    esac
done

TEMPLATE=${SETTINGS:-"$ROOT/games/$GAME/tests/settings.toml"}
EXE=$(find "$BUILD" -maxdepth 1 -type f -perm -u+x -name 'International_Track*' | head -1)
[ -n "$EXE" ] || { echo "Fehler: keine Spiel-EXE in $BUILD" >&2; exit 2; }
[ -f "$TEMPLATE" ] || { echo "Fehler: Testvorlage fehlt: $TEMPLATE" >&2; exit 2; }
[ -f "$DISC" ] || { echo "Fehler: Disc nicht gefunden: $DISC" >&2; exit 2; }
[ -f "$SCRIPT" ] || { echo "Fehler: Eingabeskript nicht gefunden: $SCRIPT" >&2; exit 2; }

INST=$(mktemp -d "${TMPDIR:-/tmp}/itf-test.XXXXXX")
trap 'rm -rf "$INST"' EXIT
# Nur Programm und Laufzeitdateien, keine Spielstände und keine Nutzereinstellungen.
for f in "$EXE" "$BUILD"/game.toml "$BUILD"/game_options.toml "$BUILD"/keybinds.ini "$BUILD"/input.ini; do
    [ -e "$f" ] && cp "$f" "$INST/"
done
for d in bios mods assets; do
    [ -d "$BUILD/$d" ] && cp -r "$BUILD/$d" "$INST/"
done
cp "$TEMPLATE" "$INST/settings.toml"
# Die Mod-Auswahl des Build-Ordners gehört nicht zum Test.
mkdir -p "$INST/mods"
if [ -n "${MOD_STATE:-}" ]; then
    cp "$MOD_STATE" "$INST/mods/state.toml"
else
    printf 'format_version = 2\n' > "$INST/mods/state.toml"
fi
mkdir -p "$INST/mc" "$OUT"

args=(--disc "$DISC" --renderer "$RENDERER" --input-script "$(realpath "$SCRIPT")"
      --capture-out "$(realpath "$OUT")" --capture-size "$SIZE"
      --capture-from "$FROM" --capture-to "$TO" --capture-every "$EVERY"
      --exit-at-frame $((TO + 10)))
[ "$WAV" -eq 1 ] && args+=(--capture-wav "$(realpath "$OUT")/audio.wav")

( cd "$INST" && SDL_AUDIODRIVER=dummy PSX_INTERNAL_RESOLUTION=${PSX_INTERNAL_RESOLUTION:-1x} \
    "./$(basename "$EXE")" "${args[@]}" ) > "$OUT/log.txt" 2>&1 || {
    echo "Fehler: Lauf fehlgeschlagen, siehe $OUT/log.txt" >&2; exit 1; }
if [ "$REPORT" -eq 1 ]; then
    mkdir -p "$OUT/run"
    for f in psx_last_run_report.json overlay_captures.json; do
        [ -e "$INST/$f" ] && cp "$INST/$f" "$OUT/run/"
    done
fi
grep "capture: done" "$OUT/log.txt"
