#!/usr/bin/env bash
# build_apk.sh – baut das APK der Collection direkt mit den Android-SDK-
# Werkzeugen (javac, d8, aapt2, zipalign, apksigner), ohne Gradle.
#
# Wird von tools/build_all.sh --platform android aufgerufen. Gradle wurde
# verworfen, weil das Android-Gradle-Plugin samt Abhängigkeiten aus dem Netz
# geladen werden müsste; das Projekt hat außer dem Manifest keine Ressourcen
# (docs/DECISIONS.md).
#
# Aufruf:
#   tools/android/build_apk.sh --stage <ordner> --out <datei.apk>
#                              [--sdl-source <SDL3-quelle>]
#   <ordner>/jniLibs/<abi>/lib*.so   Spielbibliotheken (bereits gestrippt)
#   <ordner>/assets/games/<id>/      Spieldateien (game.toml, bios/, ...)
#
# Umgebung:
#   ANDROID_HOME        SDK (Standard ~/Android/Sdk)
#   ANDROID_BUILD_TOOLS Version (Standard: neueste installierte)
#   ITF_ANDROID_KEYSTORE, ITF_ANDROID_KEY_ALIAS
#                       eigener Schlüssel; apksigner fragt dann nach dem
#                       Passwort, außer ITF_ANDROID_KS_PASS ist gesetzt (für
#                       den Setup-Assistenten, tools/itf_android.py).
#                       Ohne: Debug-Schlüssel ~/.android/debug.keystore.
#   JAVA_HOME           JDK 17 oder neuer
#   ITF_ANDROID_DEBUGGABLE=1
#                       APK als debuggable markieren (Tests: adb run-as,
#                       Startparameter per Intent, siehe LauncherActivity)
# Exit-Codes: 0 ok, 1 Fehler, 2 Aufruffehler.
set -euo pipefail

ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
STAGE="" OUT_APK=""
SDL_SRC=${PSX_SDL3_SOURCE_DIR:-$HOME/.cache/itf-collection/src/SDL3-3.4.10}
while [ $# -gt 0 ]; do
    case "$1" in
        --stage) STAGE=$2; shift 2 ;;
        --out) OUT_APK=$2; shift 2 ;;
        --sdl-source) SDL_SRC=$2; shift 2 ;;
        *) echo "Unbekannte Option: $1" >&2; exit 2 ;;
    esac
done
[ -n "$STAGE" ] && [ -n "$OUT_APK" ] || { echo "Fehler: --stage und --out nötig" >&2; exit 2; }
[ -d "$STAGE/jniLibs" ] && [ -d "$STAGE/assets" ] || { echo "Fehler: $STAGE unvollständig" >&2; exit 1; }

SDK=${ANDROID_HOME:-$HOME/Android/Sdk}
BT_VER=${ANDROID_BUILD_TOOLS:-$(ls "$SDK/build-tools" | sort -V | tail -1)}
BT="$SDK/build-tools/$BT_VER"
JAR="$SDK/platforms/android-36/android.jar"
SDL_JAVA="$SDL_SRC/android-project/app/src/main/java"
for f in "$BT/aapt2" "$BT/d8" "$BT/zipalign" "$BT/apksigner" "$JAR"; do
    [ -e "$f" ] || { echo "Fehler: $f fehlt (Android SDK)" >&2; exit 1; }
done
[ -d "$SDL_JAVA/org/libsdl/app" ] || { echo "Fehler: SDL-Java-Quellen fehlen in $SDL_JAVA" >&2; exit 1; }
JAVAC=${JAVA_HOME:+$JAVA_HOME/bin/}javac
command -v "$JAVAC" >/dev/null || { echo "Fehler: javac fehlt (JAVA_HOME)" >&2; exit 1; }

W=$(mktemp -d "${TMPDIR:-/tmp}/itf-apk.XXXXXXXX")
trap 'rm -rf "$W"' EXIT
mkdir -p "$W/classes" "$W/dex" "$W/native"

echo "== APK: Java übersetzen"
# javac trennt @argfiles an Leerzeichen: Pfade in Anführungszeichen (Ordner wie „ITF Test & Co“).
find "$ROOT/android/java" "$SDL_JAVA" -name '*.java' | sed 's/[\\"]/\\&/g; s/.*/"&"/' > "$W/sources.txt"
"$JAVAC" --release 17 -encoding UTF-8 -nowarn -Xlint:none -cp "$JAR" \
    -d "$W/classes" @"$W/sources.txt" 2> >(grep -v "^Note:" >&2)
find "$W/classes" -name '*.class' > "$W/classes.txt"
"$BT/d8" --release --min-api 29 --lib "$JAR" --output "$W/dex" @"$W/classes.txt"

echo "== APK: Manifest und Spieldateien"
AAPT_EXTRA=()
[ "${ITF_ANDROID_DEBUGGABLE:-0}" = 1 ] && AAPT_EXTRA+=(--debug-mode)
# Ressourcen: nur das App-Icon (android/res, Quelle docs/logo).
rm -f "$W/res.zip"
"$BT/aapt2" compile --dir "$ROOT/android/res" -o "$W/res.zip"
"$BT/aapt2" link -o "$W/base.apk" --manifest "$ROOT/android/AndroidManifest.xml" \
    -I "$JAR" --min-sdk-version 29 --target-sdk-version 36 -A "$STAGE/assets" \
    "${AAPT_EXTRA[@]}" "$W/res.zip"
( cd "$W/dex" && zip -q "$W/base.apk" classes.dex )

echo "== APK: Bibliotheken (unkomprimiert, 16-KB-ausgerichtet)"
mkdir -p "$W/native/lib"
cp -r "$STAGE/jniLibs/." "$W/native/lib/"
( cd "$W/native" && zip -q -0 -r "$W/base.apk" lib )
"$BT/zipalign" -P 16 -f 4 "$W/base.apk" "$W/aligned.apk"

echo "== APK: signieren"
if [ -n "${ITF_ANDROID_KEYSTORE:-}" ]; then
    PASS_ARGS=()
    if [ -n "${ITF_ANDROID_KS_PASS:-}" ]; then
        PASS_ARGS=(--ks-pass env:ITF_ANDROID_KS_PASS --key-pass env:ITF_ANDROID_KS_PASS)
    fi
    "$BT/apksigner" sign --ks "$ITF_ANDROID_KEYSTORE" \
        --ks-key-alias "${ITF_ANDROID_KEY_ALIAS:?ITF_ANDROID_KEY_ALIAS fehlt}" "${PASS_ARGS[@]}" \
        --out "$W/signed.apk" "$W/aligned.apk"
else
    # Öffentlich bekannter Standard des Android-Debug-Schlüssels.
    "$BT/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
        --ks-pass pass:android --key-pass pass:android --out "$W/signed.apk" "$W/aligned.apk"
fi
"$BT/apksigner" verify "$W/signed.apk"
"$BT/zipalign" -c -P 16 4 "$W/signed.apk"
mkdir -p "$(dirname "$OUT_APK")"
cp "$W/signed.apk" "$OUT_APK"
echo "== APK: $OUT_APK ($(du -h "$OUT_APK" | cut -f1))"
