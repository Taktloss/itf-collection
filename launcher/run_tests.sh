#!/usr/bin/env bash
# Baut und startet alle Launcher-Tests (ohne Oberfläche).
set -euo pipefail
B="${1:-$(dirname -- "${BASH_SOURCE[0]}")/build-dev}"
T=(launcher_presets_test launcher_texture_rules_test launcher_texture_import_test launcher_setup_test)
cmake --build "$B" --target "${T[@]}" >/dev/null
for t in "${T[@]}"; do "$B/$t" >/dev/null || { echo "FEHLER: $t"; "$B/$t"; exit 1; }; done
echo "Launcher-Tests: ${#T[@]}/${#T[@]} bestanden"
