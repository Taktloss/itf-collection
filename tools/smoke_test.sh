#!/usr/bin/env bash
# smoke_test.sh – Rauchtest: spielt pro Spiel ein festes Eingabeskript ab und
# vergleicht Bilder und Ton mit einer lokal gespeicherten Referenz.
#
# Pflicht vor Commits an Runtime, Codegen oder Input (CLAUDE.md).
# Die Referenz entsteht aus der eigenen Disc und liegt unter testdata/
# (gitignored, nie committen).
#
# Aufruf:
#   tools/smoke_test.sh --itf1996 <cue> [--itf2000 <cue>] [Optionen]
#
# Optionen:
#   --record           Referenz neu aufnehmen (nach gewollten Änderungen)
#   --build <typ>      release (Standard) | dev | debug
#   -h, --help         diese Hilfe
#
# Ablauf je Spiel und Testskript (games/<spiel>/tests/race100.txt, dazu
# race4.txt mit 4 Spielern am Multitap, falls vorhanden): tools/capture_test.sh,
# Frames 3000 bis 6600 (race4 bis 7100) oder laut Zeile "# smoke: from=N to=N"
# im Skript,
# Software- und OpenGL-Renderer, Bilder alle 50 Frames + WAV. Verglichen
# werden SHA-256-Summen. Spiele ohne Disc werden übersprungen.
# Exit-Codes: 0 bestanden, 1 Abweichung oder LaufFehler, 2 Aufruffehler.
set -euo pipefail

ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
usage() { awk 'NR>1 && /^#/{sub(/^# ?/,"");print;next} NR>1{exit}' "${BASH_SOURCE[0]}"; exit "${1:-0}"; }

declare -A DISC=()
RECORD=0 BUILD=release
while [ $# -gt 0 ]; do
    case "$1" in
        --itf1996|--itf2000) DISC[${1#--}]=$2; shift 2 ;;
        --record) RECORD=1; shift ;;
        --build) BUILD=$2; shift 2 ;;
        -h|--help) usage 0 ;;
        *) echo "Unbekannte Option: $1" >&2; usage 2 ;;
    esac
done
[ ${#DISC[@]} -gt 0 ] || { echo "Fehler: keine Disc angegeben" >&2; exit 2; }

WORK=$(mktemp -d "${TMPDIR:-/tmp}/itf-smoke.XXXXXX")
trap 'rm -rf "$WORK"' EXIT
rc=0

for game in itf1996 itf2000; do
    disc=${DISC[$game]:-}
    if [ -z "$disc" ]; then echo "== $game: keine Disc – übersprungen"; continue; fi
    [ -f "$ROOT/games/$game/tests/race100.txt" ] || { echo "== $game: kein Testskript – übersprungen"; continue; }
    ref_dir="$ROOT/testdata/$game"
    mkdir -p "$ref_dir"
    for test in race100 race4; do
    script="$ROOT/games/$game/tests/$test.txt"
    [ -f "$script" ] || continue
    # race100 behält den alten Referenznamen smoke-<renderer>.sha256.
    tag=$([ "$test" = race100 ] && echo smoke || echo "smoke-$test")
    # race4 läuft bis zur Ergebnistafel (Zeiten aller vier Spieler).
    to=$([ "$test" = race4 ] && echo 7100 || echo 6600)
    from=3000
    # Ein Skript kann sein Fenster selbst angeben: "# smoke: from=N to=N".
    range=$(sed -n 's/^# smoke: from=\([0-9]*\) to=\([0-9]*\).*/\1 \2/p' "$script" | head -1)
    [ -n "$range" ] && read -r from to <<< "$range"
    for renderer in software opengl; do
        out="$WORK/$game-$test-$renderer"
        echo "== $game/$test/$renderer: Lauf"
        "$ROOT/tools/capture_test.sh" "$game" "$disc" "$script" "$out" \
            --build "$ROOT/games/$game/build-$BUILD" --renderer "$renderer" \
            --from "$from" --to "$to" --every 50 --wav >/dev/null || { rc=1; continue; }
        sums="$WORK/$game-$test-$renderer.sha256"
        ( cd "$out" && sha256sum frame_*.png audio.wav ) > "$sums"
        ref="$ref_dir/$tag-$renderer.sha256"
        if [ "$RECORD" -eq 1 ]; then
            cp "$sums" "$ref"; echo "== $game/$test/$renderer: Referenz aufgenommen ($(wc -l < "$sums") Dateien)"
        elif [ ! -f "$ref" ]; then
            echo "== $game/$test/$renderer: keine Referenz – erst mit --record aufnehmen" >&2; rc=1
        elif diff -q "$ref" "$sums" >/dev/null; then
            echo "== $game/$test/$renderer: OK ($(wc -l < "$sums") Dateien gleich)"
        else
            n=$(diff "$ref" "$sums" | grep -c '^>' || true)
            first=$(diff "$ref" "$sums" | grep '^>' | head -1 | awk '{print $3}' || true)
            echo "== $game/$test/$renderer: ABWEICHUNG in $n Dateien, zuerst $first" >&2; rc=1
        fi
    done
    done
done
[ "$rc" -eq 0 ] && echo "== Rauchtest bestanden" || echo "== Rauchtest FEHLGESCHLAGEN" >&2
exit "$rc"
