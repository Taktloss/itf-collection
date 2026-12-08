#!/bin/bash
# Prüft die reine Java-Logik der App am PC (ohne Android-SDK):
# übersetzt TexturePackImport.java mit dem Test und startet ihn.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d "${TMPDIR:-/tmp}/itf-android-tests.XXXXXX")
trap 'rm -rf "$OUT"' EXIT
javac -encoding UTF-8 -d "$OUT" \
    "$ROOT/android/java/org/itfcollection/app/TexturePackImport.java" \
    "$ROOT/android/tests/TexturePackImportTest.java"
java -cp "$OUT" org.itfcollection.app.TexturePackImportTest
