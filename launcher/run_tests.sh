#!/usr/bin/env bash
# Baut und startet alle Launcher-Tests (ohne Oberfläche).
set -euo pipefail
B="${1:-$(dirname -- "${BASH_SOURCE[0]}")/build-dev}"
T=(launcher_menu_test launcher_game_menu_test launcher_presets_test launcher_texture_rules_test launcher_texture_import_test launcher_setup_test launcher_records_test)
cmake --build "$B" --target "${T[@]}" > "$B/run_tests_build.log" 2>&1 || { grep -E "error|Error" "$B/run_tests_build.log" | head -20; echo "FEHLER: Build"; exit 1; }
for t in "${T[@]}"; do "$B/$t" >/dev/null || { echo "FEHLER: $t"; "$B/$t"; exit 1; }; done
echo "Launcher-Tests: ${#T[@]}/${#T[@]} bestanden"
