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
#   tools/android/device_test.sh --itf1996 <cue> | --itf2000 <cue>
#                                [--apk <datei>] [--test race100]
#                                [--renderer opengl] [--serial <adb-gerät>]
#                                [--no-install] [--env K=V ...] [--tag <name>]
#                                [--settings <settings.toml>]
#                                [--mod-state <state.toml>] [--pack <ordner>]
# --no-install: APK nicht per adb installieren (z. B. Xiaomi blockiert
#   „adb install“ ohne Mi-Konto); die App muss dann schon installiert sein.
# --env K=V: zusätzliche Umgebungsvariable für die Runtime (mehrfach möglich,
#   Werte ohne Komma). --tag: Ausgabe nach build/device-test/<spiel>-<test>-<tag>/.
# --settings: andere Testeinstellungen (Standard: tests/settings-nearest.toml,
#   Ausgabe ohne weiche Skalierung, deren Filter je GPU anders rundet).
# --mod-state: diese Mod-Auswahl für den Lauf als mods/state.toml verwenden
#   (die Auswahl auf dem Gerät wird gesichert und danach wiederhergestellt).
# --pack: Texturpaket (Ordner mit replacements/ und dumps/) für den Lauf nach
#   mods/texture-packs/device-test/ kopieren; "@PACK@" in --mod-state wird durch
#   diesen Gerätepfad ersetzt. Dumps des Laufs landen in <ausgabe>/pack-dumps/.
#   Mit --mod-state/--pack weichen die Bilder gewollt von der Referenz ab; der
#   Vergleich läuft trotzdem und zeigt den Umfang.
# --record-ref: Desktop-Referenz neu aufnehmen (sonst nur, wenn sie fehlt).
#   Sie entsteht mit tools/capture_test.sh aus games/<spiel>/build-release
#   unter testdata/<spiel>/device-<test>-<renderer>[-<settings>]/.
# Frame-Fenster wie tools/smoke_test.sh: Skriptzeile `# smoke: from=N to=N`,
#   sonst 3000–6600 (race4: 7100).
# Voraussetzung: APK mit ITF_ANDROID_DEBUGGABLE=1 gebaut (sonst kein run-as).
# Ausgabe: build/device-test/<spiel>-<test>/ (Bilder, audio.wav, logcat.txt).
# Exit-Codes: 0 innerhalb der Toleranz, 1 Abweichung/Fehler, 2 Aufruffehler.
set -euo pipefail

ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
PKG=org.itfcollection.app
APK="$ROOT/android/build/ITF-Collection.apk"
GAME="" DISC="" TEST=race100 RENDERER=opengl SERIAL="" INSTALL=1 TAG="" SETTINGS="" RECORD=0
MOD_STATE="" PACK=""
ENVS=("PSX_INTERNAL_RESOLUTION=${PSX_INTERNAL_RESOLUTION:-1x}")
while [ $# -gt 0 ]; do
    case "$1" in
        --itf1996|--itf2000) GAME=${1#--}; DISC=$2; shift 2 ;;
        --apk) APK=$2; shift 2 ;;
        --test) TEST=$2; shift 2 ;;
        --renderer) RENDERER=$2; shift 2 ;;
        --serial) SERIAL=$2; shift 2 ;;
        --no-install) INSTALL=0; shift ;;
        --env) ENVS+=("$2"); shift 2 ;;
        --tag) TAG=$2; shift 2 ;;
        --settings) SETTINGS=$2; shift 2 ;;
        --record-ref) RECORD=1; shift ;;
        --mod-state) MOD_STATE=$2; shift 2 ;;
        --pack) PACK=$2; shift 2 ;;
        *) echo "Unbekannte Option: $1" >&2; exit 2 ;;
    esac
done
[ -n "$GAME" ] && [ -f "$DISC" ] || { echo "Fehler: --itf1996 <cue> oder --itf2000 <cue> nötig" >&2; exit 2; }
[ "$INSTALL" = 0 ] || [ -f "$APK" ] || { echo "Fehler: APK fehlt: $APK" >&2; exit 2; }
SCRIPT="$ROOT/games/$GAME/tests/$TEST.txt"
[ -f "$SCRIPT" ] || { echo "Fehler: Testskript fehlt: $SCRIPT" >&2; exit 2; }
FROM=3000
case "$TEST" in race4) TO=7100 ;; *) TO=6600 ;; esac
range=$(sed -n 's/^# smoke: from=\([0-9]*\) to=\([0-9]*\).*/\1 \2/p' "$SCRIPT" | head -1)
[ -n "$range" ] && read -r FROM TO <<< "$range"
DEFAULT_SETTINGS="$ROOT/games/$GAME/tests/settings-nearest.toml"
SETTINGS=${SETTINGS:-$DEFAULT_SETTINGS}
[ -f "$SETTINGS" ] || { echo "Fehler: Einstellungen fehlen: $SETTINGS" >&2; exit 2; }
[ -z "$MOD_STATE" ] || [ -f "$MOD_STATE" ] || { echo "Fehler: Mod-Auswahl fehlt: $MOD_STATE" >&2; exit 2; }
[ -z "$PACK" ] || [ -d "$PACK/replacements" ] || { echo "Fehler: Paket ohne replacements/: $PACK" >&2; exit 2; }
REF="$ROOT/testdata/$GAME/device-$TEST-$RENDERER"
[ "$SETTINGS" -ef "$DEFAULT_SETTINGS" ] || REF+="-$(basename -- "$SETTINGS" .toml)"

# Desktop-Referenz (Bilder + Ton), gleiche Frames und Einstellungen.
if [ "$RECORD" = 1 ] || [ ! -d "$REF" ]; then
    echo "== Desktop-Referenz aufnehmen: $REF"
    rm -rf "$REF"
    SDL_AUDIODRIVER=dummy PSX_INTERNAL_RESOLUTION=1x "$ROOT/tools/capture_test.sh" "$GAME" "$DISC" \
        "$SCRIPT" "$REF" --renderer "$RENDERER" --settings "$SETTINGS" \
        --from "$FROM" --to "$TO" --every 50 --wav >/dev/null ||
        { echo "Fehler: Desktop-Referenz fehlgeschlagen" >&2; rm -rf "$REF"; exit 1; }
fi

ADB=(adb); [ -n "$SERIAL" ] && ADB+=(-s "$SERIAL")
OUT="$ROOT/build/device-test/$GAME-$TEST${TAG:+-$TAG}"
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
G=files/games/$GAME
"${ADB[@]}" shell "run-as $PKG sh -c 'rm -rf $G/disc $G/mc files/cap && mkdir -p $G/disc $G/mc files/cap && cp $TMP/*.cue $TMP/*.bin $G/disc/ && cp $TMP/settings.toml $TMP/disc.cfg $G/ && cp $TMP/script.txt files/'"
DEV_PACK=$DATA/games/$GAME/mods/texture-packs/device-test
STATE=$G/mods/state.toml
if [ -n "$MOD_STATE" ]; then
    sed "s#@PACK@#$DEV_PACK#g" "$MOD_STATE" > "$OUT/state.toml"
    "${ADB[@]}" push -q "$OUT/state.toml" "$TMP/state.toml"
    "${ADB[@]}" shell "chmod a+r $TMP/state.toml"
    # Eigene Auswahl des Geräts sichern (auch „keine Datei“ merken).
    "${ADB[@]}" shell "run-as $PKG sh -c 'mkdir -p $G/mods && rm -f $STATE.device-test-bak $STATE.device-test-none && { [ -f $STATE ] && cp $STATE $STATE.device-test-bak || touch $STATE.device-test-none; } && cp $TMP/state.toml $STATE'"
fi
if [ -n "$PACK" ]; then
    "${ADB[@]}" shell "mkdir -p $TMP/pack"
    "${ADB[@]}" push -q "$PACK/replacements" "$TMP/pack/"
    "${ADB[@]}" shell "chmod -R a+rX $TMP/pack"
    "${ADB[@]}" shell "run-as $PKG sh -c 'rm -rf $DEV_PACK && mkdir -p $DEV_PACK/dumps && cp -r $TMP/pack/replacements $DEV_PACK/'"
fi

echo "== Lauf ($TEST, $RENDERER, ${ENVS[*]})"
"${ADB[@]}" logcat -c
args="--renderer,$RENDERER,--input-script,$DATA/script.txt,--capture-out,$DATA/cap"
args+=",--capture-size,320x240,--capture-from,$FROM,--capture-to,$TO,--capture-every,50"
args+=",--exit-at-frame,$((TO + 10)),--capture-wav,$DATA/cap/audio.wav"
start=$(date +%s)
# Interne Auflösung wie tools/capture_test.sh (Referenzen sind 1×).
"${ADB[@]}" shell am start -n "$PKG/.LauncherActivity" --es autostart "$GAME" --esa args "$args" \
    --esa env "$(IFS=,; echo "${ENVS[*]}")" >/dev/null
# Warten, bis der Spielprozess auftaucht und wieder endet.
for _ in $(seq 1 30); do
    [ -n "$("${ADB[@]}" shell pidof "$PKG:$GAME" || true)" ] && break
    sleep 1
done
while [ -n "$("${ADB[@]}" shell pidof "$PKG:$GAME" || true)" ]; do
    sleep 2
    [ $(( $(date +%s) - start )) -gt 1800 ] && { echo "Fehler: Zeitüberschreitung" >&2; break; }
done
echo "== Dauer $(( $(date +%s) - start )) s"
"${ADB[@]}" logcat -d > "$OUT/logcat.txt"
grep -E "psxrecomp capture: done|Fatal signal|FATAL" "$OUT/logcat.txt" | sed 's/^.*: //' || true

echo "== Ergebnis holen"
"${ADB[@]}" shell "run-as $PKG sh -c 'cd files/cap && tar cf - .'" | tar xf - -C "$OUT"
if [ -n "$MOD_STATE" ]; then
    "${ADB[@]}" shell "run-as $PKG sh -c 'if [ -f $STATE.device-test-bak ]; then mv $STATE.device-test-bak $STATE; else rm -f $STATE; fi; rm -f $STATE.device-test-none'"
fi
if [ -n "$PACK" ]; then
    mkdir -p "$OUT/pack-dumps"
    "${ADB[@]}" shell "run-as $PKG sh -c 'cd $DEV_PACK/dumps && tar cf - .'" | tar xf - -C "$OUT/pack-dumps"
    "${ADB[@]}" shell "run-as $PKG rm -rf $DEV_PACK"
fi
n=$(find "$OUT" -name 'frame_*.png' | wc -l)
echo "== $n Bilder"
python3 -I "$ROOT/tools/android/compare_frames.py" "$REF" "$OUT"
