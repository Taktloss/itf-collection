#!/usr/bin/env bash
# device_test.sh – Capture-Test der Android-Version auf Emulator oder Gerät.
#
# Wie tools/smoke_test.sh, nur über adb: installiert das (debuggable) APK,
# legt Disc, Testeinstellungen und Eingabeskript per `run-as` in den
# App-Ordner, startet das Spiel über die Startseite mit Capture-Parametern,
# wartet auf das Prozessende, holt Bilder und Ton und vergleicht sie mit
# Desktop-Referenzbildern unter testdata/ – mit Toleranz, weil GPUs Kanten und
# Rundungen nicht bitgleich rastern (tools/android/compare_frames.py,
# docs/DECISIONS.md). Der Ton muss bitgleich sein.
#
# Aufruf:
#   tools/android/device_test.sh --itf1996 <cue> [--apk <datei>] [--test race100]
#                                [--renderer opengl] [--serial <adb-gerät>]
#                                [--no-install] [--env K=V ...] [--tag <name>]
#                                [--settings <settings.toml>]
# --no-install: APK nicht per adb installieren (z. B. Xiaomi blockiert
#   „adb install“ ohne Mi-Konto); die App muss dann schon installiert sein.
# --env K=V: zusätzliche Umgebungsvariable für die Runtime (mehrfach möglich,
#   Werte ohne Komma). --tag: Ausgabe nach build/device-test/<test>-<tag>/.
# --settings: andere Testeinstellungen (Standard: tests/settings-nearest.toml,
#   Ausgabe ohne weiche Skalierung, deren Filter je GPU anders rundet).
# --record-ref: Desktop-Referenz neu aufnehmen (sonst nur, wenn sie fehlt).
#   Sie entsteht mit tools/capture_test.sh aus games/itf1996/build-release
#   unter testdata/itf1996/device-<test>-<renderer>[-<settings>]/.
# Voraussetzung: APK mit ITF_ANDROID_DEBUGGABLE=1 gebaut (sonst kein run-as).
# Ausgabe: build/device-test/<test>/ (Bilder, audio.wav, logcat.txt).
# Exit-Codes: 0 innerhalb der Toleranz, 1 Abweichung/Fehler, 2 Aufruffehler.
set -euo pipefail

ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
PKG=org.itfcollection.app
APK="$ROOT/android/build/ITF-Collection.apk"
DISC="" TEST=race100 RENDERER=opengl SERIAL="" INSTALL=1 TAG="" SETTINGS="" RECORD=0
ENVS=("PSX_INTERNAL_RESOLUTION=${PSX_INTERNAL_RESOLUTION:-1x}")
while [ $# -gt 0 ]; do
    case "$1" in
        --itf1996) DISC=$2; shift 2 ;;
        --apk) APK=$2; shift 2 ;;
        --test) TEST=$2; shift 2 ;;
        --renderer) RENDERER=$2; shift 2 ;;
        --serial) SERIAL=$2; shift 2 ;;
        --no-install) INSTALL=0; shift ;;
        --env) ENVS+=("$2"); shift 2 ;;
        --tag) TAG=$2; shift 2 ;;
        --settings) SETTINGS=$2; shift 2 ;;
        --record-ref) RECORD=1; shift ;;
        *) echo "Unbekannte Option: $1" >&2; exit 2 ;;
    esac
done
[ -f "$DISC" ] || { echo "Fehler: --itf1996 <cue> nötig" >&2; exit 2; }
[ "$INSTALL" = 0 ] || [ -f "$APK" ] || { echo "Fehler: APK fehlt: $APK" >&2; exit 2; }
SCRIPT="$ROOT/games/itf1996/tests/$TEST.txt"
[ -f "$SCRIPT" ] || { echo "Fehler: Testskript fehlt: $SCRIPT" >&2; exit 2; }
case "$TEST" in race4) TO=7100 ;; *) TO=6600 ;; esac
DEFAULT_SETTINGS="$ROOT/games/itf1996/tests/settings-nearest.toml"
SETTINGS=${SETTINGS:-$DEFAULT_SETTINGS}
[ -f "$SETTINGS" ] || { echo "Fehler: Einstellungen fehlen: $SETTINGS" >&2; exit 2; }
REF="$ROOT/testdata/itf1996/device-$TEST-$RENDERER"
[ "$SETTINGS" -ef "$DEFAULT_SETTINGS" ] || REF+="-$(basename -- "$SETTINGS" .toml)"

# Desktop-Referenz (Bilder + Ton), gleiche Frames und Einstellungen.
if [ "$RECORD" = 1 ] || [ ! -d "$REF" ]; then
    echo "== Desktop-Referenz aufnehmen: $REF"
    rm -rf "$REF"
    SDL_AUDIODRIVER=dummy PSX_INTERNAL_RESOLUTION=1x "$ROOT/tools/capture_test.sh" itf1996 "$DISC" \
        "$SCRIPT" "$REF" --renderer "$RENDERER" --settings "$SETTINGS" \
        --from 3000 --to "$TO" --every 50 --wav >/dev/null ||
        { echo "Fehler: Desktop-Referenz fehlgeschlagen" >&2; rm -rf "$REF"; exit 1; }
fi

ADB=(adb); [ -n "$SERIAL" ] && ADB+=(-s "$SERIAL")
OUT="$ROOT/build/device-test/$TEST${TAG:+-$TAG}"
rm -rf "$OUT"; mkdir -p "$OUT"
DATA=/data/user/0/$PKG/files
TMP=/data/local/tmp/itf-test

echo "== Gerät: $("${ADB[@]}" shell getprop ro.product.model) (Android $("${ADB[@]}" shell getprop ro.build.version.release), $("${ADB[@]}" shell getprop ro.product.cpu.abi))"
if [ "$INSTALL" = 1 ]; then
    echo "== APK installieren"
    "${ADB[@]}" install -r "$APK" >/dev/null
fi
"${ADB[@]}" shell am force-stop "$PKG"
"${ADB[@]}" shell run-as "$PKG" true 2>/dev/null ||
    { echo "Fehler: APK ist nicht debuggable (ITF_ANDROID_DEBUGGABLE=1)" >&2; exit 2; }

echo "== Disc und Testdateien übertragen"
disc_dir=$(dirname -- "$DISC")
"${ADB[@]}" shell "rm -rf $TMP && mkdir -p $TMP"
# .cue und alle darin genannten Dateien
mapfile -t files < <(sed -n 's/^[[:space:]]*FILE[[:space:]]*"\([^"]*\)".*/\1/Ip' "$DISC")
"${ADB[@]}" push -q "$DISC" "$TMP/"
for f in "${files[@]}"; do "${ADB[@]}" push -q "$disc_dir/$(basename -- "$f")" "$TMP/"; done
"${ADB[@]}" push -q "$SCRIPT" "$TMP/script.txt"
"${ADB[@]}" push -q "$SETTINGS" "$TMP/settings.toml"
printf 'disc/%s\n' "$(basename -- "$DISC")" > "$OUT/disc.cfg"
"${ADB[@]}" push -q "$OUT/disc.cfg" "$TMP/disc.cfg"
"${ADB[@]}" shell "chmod -R a+rX $TMP"
G=files/games/itf1996
"${ADB[@]}" shell "run-as $PKG sh -c 'rm -rf $G/disc $G/mc files/cap && mkdir -p $G/disc $G/mc files/cap && cp $TMP/*.cue $TMP/*.bin $G/disc/ && cp $TMP/settings.toml $TMP/disc.cfg $G/ && cp $TMP/script.txt files/'"

echo "== Lauf ($TEST, $RENDERER, ${ENVS[*]})"
"${ADB[@]}" logcat -c
args="--renderer,$RENDERER,--input-script,$DATA/script.txt,--capture-out,$DATA/cap"
args+=",--capture-size,320x240,--capture-from,3000,--capture-to,$TO,--capture-every,50"
args+=",--exit-at-frame,$((TO + 10)),--capture-wav,$DATA/cap/audio.wav"
start=$(date +%s)
# Interne Auflösung wie tools/capture_test.sh (Referenzen sind 1×).
"${ADB[@]}" shell am start -n "$PKG/.LauncherActivity" --es autostart itf1996 --esa args "$args" \
    --esa env "$(IFS=,; echo "${ENVS[*]}")" >/dev/null
# Warten, bis der Spielprozess auftaucht und wieder endet.
for _ in $(seq 1 30); do
    [ -n "$("${ADB[@]}" shell pidof "$PKG:itf1996" || true)" ] && break
    sleep 1
done
while [ -n "$("${ADB[@]}" shell pidof "$PKG:itf1996" || true)" ]; do
    sleep 2
    [ $(( $(date +%s) - start )) -gt 1800 ] && { echo "Fehler: Zeitüberschreitung" >&2; break; }
done
echo "== Dauer $(( $(date +%s) - start )) s"
"${ADB[@]}" logcat -d > "$OUT/logcat.txt"
grep -E "psxrecomp capture: done|Fatal signal|FATAL" "$OUT/logcat.txt" | sed 's/^.*: //' || true

echo "== Ergebnis holen"
"${ADB[@]}" shell "run-as $PKG sh -c 'cd files/cap && tar cf - .'" | tar xf - -C "$OUT"
n=$(find "$OUT" -name 'frame_*.png' | wc -l)
echo "== $n Bilder"
python3 -I "$ROOT/tools/android/compare_frames.py" "$REF" "$OUT"
