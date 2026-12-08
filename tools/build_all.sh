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
#   --platform <p>      linux (Standard), windows (Cross-Build mit
#                       MinGW-w64, braucht mingw64-gcc/-SDL3/-zlib u. a.)
#                       oder android (NDK, SDK, JDK 17+, SDL3-Quelle)
#   --android-abi <a>   ABIs für android, kommagetrennt
#                       (Standard arm64-v8a,x86_64; x86_64 für den Emulator)
#   --no-lto            Release ohne LTO (Standard: Release mit LTO;
#                       android vorerst immer ohne)
#   --skip-generate     nur bauen (generated/ muss schon existieren)
#   --launcher-only     nur den Collection-Launcher bauen (keine Disc nötig);
#                       android: nur das APK aus vorhandenen Builds packen
#   -h, --help          diese Hilfe
#
# Compiler: $CC/$CXX, Standard gcc/g++ (windows: x86_64-w64-mingw32-*).
# Ausgabe: games/<spiel>/build-release | build-dev | build-debug,
#          launcher/build-release | build-dev | build-debug/itf-collection,
#          bei windows mit Endung -win64 (z. B. build-release-win64),
#          bei android build-<typ>-android-<abi> und das APK
#          android/build/ITF-Collection.apk (Startseite statt launcher/).
# Android-Umgebung: ANDROID_HOME (Standard ~/Android/Sdk), ANDROID_NDK_HOME
# (Standard: neuestes NDK im SDK), PSX_SDL3_SOURCE_DIR (Standard
# ~/.cache/itf-collection/src/SDL3-3.4.10), JAVA_HOME.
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
ANDROID_ABIS=arm64-v8a,x86_64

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
        --android-abi) ANDROID_ABIS=$2; shift 2 ;;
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
    android)
        # LTO mit dem NDK-Clang über ~200 MB generierten Code ist ungetestet.
        IPO=OFF
        SDK=${ANDROID_HOME:-$HOME/Android/Sdk}
        NDK=${ANDROID_NDK_HOME:-$(ls -d "$SDK"/ndk/* 2>/dev/null | sort -V | tail -1)}
        [ -f "$NDK/build/cmake/android.toolchain.cmake" ] ||
            { echo "Fehler: Android-NDK nicht gefunden (ANDROID_NDK_HOME)" >&2; exit 2; }
        export PSX_SDL3_SOURCE_DIR=${PSX_SDL3_SOURCE_DIR:-$HOME/.cache/itf-collection/src/SDL3-3.4.10}
        [ -f "$PSX_SDL3_SOURCE_DIR/CMakeLists.txt" ] ||
            { echo "Fehler: SDL3-Quelle fehlt ($PSX_SDL3_SOURCE_DIR, Version laut psxrecomp/third_party/deps.manifest)" >&2; exit 2; }
        IFS=, read -r -a ABI_LIST <<< "$ANDROID_ABIS" ;;
    *) echo "Fehler: --platform muss linux, windows oder android sein" >&2; exit 2 ;;
esac

# Android-ABI -> Kurzname im Build-Ordner.
abi_dir() { case "$1" in arm64-v8a) echo arm64 ;; *) echo "$1" ;; esac; }

if [ "${#DISC[@]}" -eq 0 ] && [ "$LAUNCHER_ONLY" -eq 0 ]; then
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

    if [ "$PLATFORM" = android ]; then
        local abi
        for abi in "${ABI_LIST[@]}"; do
            configure_and_build "$game" "$BUILD_DIR-android-$(abi_dir "$abi")" \
                -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
                -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-29
        done
    else
        configure_and_build "$game" "$BUILD_DIR" "${COMPILER_ARGS[@]}"
    fi
}

configure_and_build() {
    local game=$1 dir=$2; shift 2
    local proj="$ROOT/games/$game"
    echo "== $game: Build ($BUILD_TYPE) nach games/$game/$dir"
    # Nicht `psxrecomp_cli.py rebuild`: das erzwingt Clang, und Clang >= 22
    # scheitert an der mitgelieferten fmt 9.1.0 (consteval). Gleiche Optionen,
    # Compiler wählbar über $CC/$CXX, Standard GCC (docs/NOTES.md, Phase 2).
    cmake -S "$proj" -B "$proj/$dir" -G Ninja \
        -DCMAKE_BUILD_TYPE="$CMAKE_TYPE" "$@" -DPSX_RUNTIME_IPO="$IPO" \
        -DPSXRECOMP_REQUIRE_GAME_C=ON -DPSX_DEBUG_TOOLS="$DEBUG_TOOLS" \
        -DPSXRECOMP_FORCE_SETUP_HOST=OFF -DPSXRECOMP_ALLOW_NO_BIOS=OFF
    cmake --build "$proj/$dir" --target psx-runtime
}

# Android: Spielbibliotheken (gestrippt) und Spieldateien nach
# android/build/stage, dann das APK. Spiele ohne Build fehlen einfach.
build_android_apk() {
    local stage="$ROOT/android/build/stage" n=0 game abi lib dir
    local strip="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
    rm -rf "$stage"
    mkdir -p "$stage/jniLibs" "$stage/assets/games"
    for game in itf1996 itf2000; do
        local data=""
        for abi in "${ABI_LIST[@]}"; do
            dir="$ROOT/games/$game/$BUILD_DIR-android-$(abi_dir "$abi")"
            lib=$(find "$dir" -maxdepth 1 -name 'lib*.so' 2>/dev/null | head -1 || true)
            [ -n "$lib" ] || continue
            mkdir -p "$stage/jniLibs/$abi"
            "$strip" --strip-unneeded -o "$stage/jniLibs/$abi/$(basename "$lib")" "$lib"
            data=$dir
        done
        [ -n "$data" ] || { echo "== $game: kein Android-Build – nicht im APK"; continue; }
        local g="$stage/assets/games/$game"
        mkdir -p "$g"
        # Wie tools/package.sh: keine persönlichen Dateien, keine Disc.
        cp "$data/game.toml" "$data/game_options.toml" "$g/"
        for d in bios mods assets; do
            [ -d "$data/$d" ] && cp -r "$data/$d" "$g/"
        done
        cp "$ROOT/shared/input/keybinds.ini" "$g/keybinds.ini"
        cp "$ROOT/shared/graphics_presets.toml" "$g/graphics_presets.toml"
        n=$((n + 1))
    done
    [ "$n" -gt 0 ] || { echo "Fehler: kein Spiel für Android gebaut" >&2; return 1; }
    "$ROOT/tools/android/build_apk.sh" --stage "$stage" --out "$ROOT/android/build/ITF-Collection.apk"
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
if [ "$PLATFORM" = android ]; then
    build_android_apk || { echo "== android: APK fehlgeschlagen" >&2; exit 1; }
else
    build_launcher || { echo "== launcher: fehlgeschlagen" >&2; exit 1; }
fi
echo "== fertig"
