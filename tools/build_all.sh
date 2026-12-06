#!/usr/bin/env bash
# build_all.sh – der einzige Build-Weg der Collection (auch für den Setup-Assistenten).
#
# Erzeugt pro Spiel aus der EIGENEN Disc den Spiel-C-Code (psxrecomp generate)
# und baut ihn (psxrecomp rebuild). Spiele ohne angegebene Disc werden
# übersprungen – ein einzelnes Spiel ist ein normaler Betriebsmodus.
# Danach wird der Collection-Launcher gebaut (enthält keinen Spielcode).
#
# Aufruf:
#   tools/build_all.sh --itf1996 <cue> [--itf2000 <cue>] [Optionen]
#
# Optionen:
#   --itf1996 <cue>     Image von International Track & Field (SLES-00333)
#   --itf2000 <cue>     Image von International Track & Field 2 (SLES-02448)
#   --bios <datei>      optionales Retail-BIOS (sonst OpenBIOS)
#   --build-type <typ>  Release (Standard), Dev (optimiert + TCP-Debugserver)
#                       oder Debug (unoptimiert + Debugserver)
#   --platform <p>      linux (Standard) oder windows (Cross-Build mit
#                       MinGW-w64, braucht mingw64-gcc/-SDL3/-zlib u. a.)
#   --no-lto            Release ohne LTO (Standard: Release mit LTO)
#   --skip-generate     nur bauen (generated/ muss schon existieren)
#   --launcher-only     nur den Collection-Launcher bauen (keine Disc nötig)
#   -h, --help          diese Hilfe
#
# Compiler: $CC/$CXX, Standard gcc/g++ (windows: x86_64-w64-mingw32-*).
# Ausgabe: games/<spiel>/build-release | build-dev | build-debug,
#          launcher/build-release | build-dev | build-debug/itf-collection,
#          bei windows mit Endung -win64 (z. B. build-release-win64).
# Der generierte Spiel-C-Code ist plattformunabhängig: einmal erzeugen,
# dann mit --skip-generate für die zweite Plattform bauen.
# Exit-Codes: 0 ok, 1 Build-Fehler, 2 Aufruffehler, 3 Disc passt nicht.
set -euo pipefail

ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
CLI="$ROOT/psxrecomp/psxrecomp_cli.py"

usage() { awk 'NR>1 && /^#/{sub(/^# ?/,"");print;next} NR>1{exit}' "${BASH_SOURCE[0]}"; exit "${1:-0}"; }

declare -A DISC=()
BIOS=""
BUILD_TYPE="Release"
SKIP_GENERATE=0
LAUNCHER_ONLY=0
PLATFORM=linux
LTO=1

while [ $# -gt 0 ]; do
    case "$1" in
        --itf1996|--itf2000)
            [ $# -ge 2 ] || { echo "Fehler: $1 braucht einen Pfad" >&2; exit 2; }
            DISC[${1#--}]=$2; shift 2 ;;
        --bios) BIOS=$2; shift 2 ;;
        --build-type) BUILD_TYPE=$2; shift 2 ;;
        --skip-generate) SKIP_GENERATE=1; shift ;;
        --platform) PLATFORM=$2; shift 2 ;;
        --no-lto) LTO=0; shift ;;
        --launcher-only) LAUNCHER_ONLY=1; shift ;;
        -h|--help) usage 0 ;;
        *) echo "Unbekannte Option: $1" >&2; usage 2 ;;
    esac
done

case "$BUILD_TYPE" in
    Release) BUILD_DIR=build-release; CMAKE_TYPE=Release; DEBUG_TOOLS=OFF ;;
    Dev)     BUILD_DIR=build-dev;     CMAKE_TYPE=Release; DEBUG_TOOLS=ON ;;
    Debug)   BUILD_DIR=build-debug;   CMAKE_TYPE=Debug;   DEBUG_TOOLS=ON ;;
    *) echo "Fehler: --build-type muss Release, Dev oder Debug sein" >&2; exit 2 ;;
esac
# LTO nur für Release: ~10 % schneller, Ergebnis bitgleich (docs/NOTES.md, Phase 6).
IPO=OFF
[ "$BUILD_TYPE" = Release ] && [ "$LTO" -eq 1 ] && IPO=ON

COMPILER_ARGS=(-DCMAKE_C_COMPILER="${CC:-gcc}" -DCMAKE_CXX_COMPILER="${CXX:-g++}")
case "$PLATFORM" in
    linux) ;;
    windows)
        BUILD_DIR="$BUILD_DIR-win64"
        COMPILER_ARGS=(-DCMAKE_TOOLCHAIN_FILE="$ROOT/tools/cmake/toolchain-mingw-w64.cmake")
        command -v x86_64-w64-mingw32-gcc >/dev/null ||
            { echo "Fehler: x86_64-w64-mingw32-gcc fehlt (Paket mingw64-gcc-c++)" >&2; exit 2; } ;;
    *) echo "Fehler: --platform muss linux oder windows sein" >&2; exit 2 ;;
esac

if [ ${#DISC[@]} -eq 0 ] && [ "$LAUNCHER_ONLY" -eq 0 ]; then
    echo "Fehler: keine Disc angegeben (--itf1996 und/oder --itf2000)" >&2
    exit 2
fi

[ -f "$CLI" ] || { echo "Fehler: psxrecomp fehlt – git submodule update --init --recursive" >&2; exit 2; }
[ -f "$ROOT/recomp-ui/recomp_ui.cmake" ] || { echo "Fehler: recomp-ui fehlt – git submodule update --init --recursive" >&2; exit 2; }

build_game() {
    local game=$1 disc=$2
    local proj="$ROOT/games/$game"

    if [ ! -f "$proj/game.toml" ]; then
        echo "== $game: noch kein Projekt unter games/$game – übersprungen"
        return 0
    fi
    if [ ! -f "$disc" ]; then
        echo "Fehler: Disc für $game nicht gefunden: $disc" >&2
        return 2
    fi

    # Die psxrecomp-CLI erwartet das Framework unter <projekt>/psxrecomp.
    # Lokaler Symlink auf das gemeinsame Submodule, nicht committet.
    if [ ! -e "$proj/psxrecomp" ]; then
        ln -s ../../psxrecomp "$proj/psxrecomp"
    elif [ ! -L "$proj/psxrecomp" ]; then
        echo "Fehler: $proj/psxrecomp ist kein Symlink (Setup-Host-Kopie?). Bitte entfernen." >&2
        return 2
    fi

    echo "== $game: Codegen aus $(basename -- "$disc")"
    if [ "$SKIP_GENERATE" -eq 0 ]; then
        local gen_args=(generate --config "$proj/game.toml" --project-root "$proj"
                        --disc "$disc" --no-toolchain-download)
        [ -n "$BIOS" ] && gen_args+=(--bios "$BIOS")
        python3 "$CLI" "${gen_args[@]}"
    fi

    echo "== $game: Build ($BUILD_TYPE) nach games/$game/$BUILD_DIR"
    # Nicht `psxrecomp_cli.py rebuild`: das erzwingt Clang, und Clang >= 22
    # scheitert an der mitgelieferten fmt 9.1.0 (consteval). Gleiche Optionen,
    # Compiler wählbar über $CC/$CXX, Standard GCC (docs/NOTES.md, Phase 2).
    cmake -S "$proj" -B "$proj/$BUILD_DIR" -G Ninja \
        -DCMAKE_BUILD_TYPE="$CMAKE_TYPE" "${COMPILER_ARGS[@]}" -DPSX_RUNTIME_IPO="$IPO" \
        -DPSXRECOMP_REQUIRE_GAME_C=ON -DPSX_DEBUG_TOOLS="$DEBUG_TOOLS" \
        -DPSXRECOMP_FORCE_SETUP_HOST=OFF -DPSXRECOMP_ALLOW_NO_BIOS=OFF
    cmake --build "$proj/$BUILD_DIR" --target psx-runtime
}

build_launcher() {
    echo "== launcher: Build ($BUILD_TYPE) nach launcher/$BUILD_DIR"
    cmake -S "$ROOT/launcher" -B "$ROOT/launcher/$BUILD_DIR" -G Ninja \
        -DCMAKE_BUILD_TYPE="$CMAKE_TYPE" "${COMPILER_ARGS[@]}"
    cmake --build "$ROOT/launcher/$BUILD_DIR"
}

rc=0
if [ "$LAUNCHER_ONLY" -eq 0 ]; then
    for game in itf1996 itf2000; do
        if [ -n "${DISC[$game]:-}" ]; then
            build_game "$game" "${DISC[$game]}" || rc=$?
            [ "$rc" -eq 0 ] || { echo "== $game: fehlgeschlagen (Exit $rc)" >&2; exit "$rc"; }
        else
            echo "== $game: keine Disc angegeben – übersprungen"
        fi
    done
fi
build_launcher || { echo "== launcher: fehlgeschlagen" >&2; exit 1; }
echo "== fertig"
