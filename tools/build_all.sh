#!/usr/bin/env bash
# build_all.sh – Hülle um tools/build_all.py, den einzigen Build-Weg der
# Collection (docs/DECISIONS.md, 2026-12-09). Gleiche Optionen und Exit-Codes;
# Hilfe: tools/build_all.sh --help
exec python3 "$(dirname -- "${BASH_SOURCE[0]}")/build_all.py" "$@"
