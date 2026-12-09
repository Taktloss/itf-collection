#!/usr/bin/env bash
# collection_test.sh – Rauchtest der ganzen Collection über den Launcher.
#
# Legt eine frische Kopie des Linux-Pakets (dist/linux, tools/package.sh) an
# und prüft vier Konstellationen (PLAN.md, Phase 7b):
#   both     Launcher -> ITF 1 (100 m) -> Menü -> ITF 2 (100 m) -> Ende;
#            dabei kommt eine Einstellung aus ITF 1 über config/ bei ITF 2
#            an, Multitap bleibt pro Spiel (gemeinsame Einstellungen)
#   only1    nur ITF 1 installiert: Launcher zeigt trotzdem die Startseite
#            (Texturpaket-Import, docs/DECISIONS.md), das Spiel läuft allein
#   only2    nur ITF 2 installiert: ebenso, dazu ohne multitap-Zeile in der
#            Testvorlage (prüft den Standard aus game.toml)
#   add2     erst nur ITF 1 (legt Spielstände an), dann ITF 2 dazu und beide
#            spielen: die Memory Cards von ITF 1 bleiben unverändert
# Bilder werden gegen die Rauchtest-Referenzen (testdata/<spiel>/
# smoke-opengl.sha256) verglichen, nur die dort genannten Bilder.
#
# Aufruf: tools/collection_test.sh --itf1996 <cue> --itf2000 <cue> [--only <fall>]
#                                  [--games-from <ordner>]
#   --games-from  Spiele aus <ordner>/<id>/ statt aus dem Paket (z. B. die
#                 Installation des Setups unter <projekt>/play/games)
# Exit-Codes: 0 bestanden, 1 Abweichung/Fehler, 2 Aufruffehler.
set -euo pipefail

ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
PKG="$ROOT/dist/linux/ITF-Collection"
declare -A DISC=()
ONLY=""
GAMES_FROM=""
while [ $# -gt 0 ]; do
    case "$1" in
        --itf1996|--itf2000) DISC[${1#--}]=$2; shift 2 ;;
        --only) ONLY=$2; shift 2 ;;
        --games-from) GAMES_FROM=$2; shift 2 ;;
        *) echo "Unbekannte Option: $1" >&2; exit 2 ;;
    esac
done
for g in itf1996 itf2000; do
    [ -f "${DISC[$g]:-}" ] || { echo "Fehler: --$g <cue> nötig" >&2; exit 2; }
done
[ -x "$PKG/itf-collection" ] || { echo "Fehler: Paket fehlt (tools/package.sh)" >&2; exit 2; }

WORK=$(mktemp -d "${TMPDIR:-/tmp}/itf-collection-test.XXXXXX")
trap 'rm -rf "$WORK"' EXIT
rc=0

# Frische Installation mit den genannten Spielen, je mit Testvorlage,
# disc.cfg und leeren Memory Cards.
install_pkg() {
    local dir=$1; shift
    mkdir -p "$dir/games"
    cp -r "$PKG/itf-collection" "$PKG/fonts" "$dir/"
    for g in "$@"; do add_game "$dir" "$g"; done
}
add_game() {
    local dir=$1 g=$2
    cp -r "${GAMES_FROM:-$PKG/games}/$g" "$dir/games/"
    rm -rf "$dir/games/$g/mc" "$dir/games/$g/settings.toml"
    cp "$ROOT/games/$g/tests/settings.toml" "$dir/games/$g/"
    printf '%s\n' "${DISC[$g]}" > "$dir/games/$g/disc.cfg"
    mkdir -p "$dir/games/$g/mc"
    cp "$ROOT/games/$g/tests/race100.txt" "$dir/$g.txt"
}

# Launcher starten; die Spiele bekommen Eingabeskript und Capture-Ordner
# über den Platzhalter {id}.
run_launcher() {
    local dir=$1; shift
    ( cd "$dir" && SDL_AUDIODRIVER=dummy PSX_INTERNAL_RESOLUTION=1x \
        ./itf-collection --hidden "$@" -- --renderer opengl \
        --input-script "$dir/{id}.txt" --capture-out "$dir/out/{id}" \
        --capture-size 320x240 --capture-from 2600 --capture-to 8400 \
        --capture-every 50 --exit-at-frame 8410 ) > "$dir/launcher.log" 2>&1
}

# Bilder eines Spiels gegen die Rauchtest-Referenz prüfen.
check_game() {
    local case=$1 dir=$2 g=$3 bad=0 n=0
    local ref="$ROOT/testdata/$g/smoke-opengl.sha256"
    [ -f "$ref" ] || { echo "== $case/$g: keine Referenz $ref" >&2; return 1; }
    while read -r sum file; do
        [[ "$file" == frame_* ]] || continue
        n=$((n + 1))
        if [ ! -f "$dir/out/$g/$file" ] ||
           [ "$(sha256sum "$dir/out/$g/$file" | cut -d' ' -f1)" != "$sum" ]; then
            bad=$((bad + 1))
        fi
    done < "$ref"
    if [ "$bad" -eq 0 ]; then echo "== $case/$g: OK ($n Bilder gleich)"
    else echo "== $case/$g: ABWEICHUNG in $bad von $n Bildern" >&2; return 1; fi
}

want() { [ -z "$ONLY" ] || [ "$ONLY" = "$1" ]; }

if want both; then
    d="$WORK/both"; install_pkg "$d" itf1996 itf2000
    # Merkmal ohne Wirkung auf den Lauf (Taste wird nie gedrückt).
    printf '\n[hotkeys]\nfast_forward_mode = "toggle"\n' >> "$d/games/itf1996/settings.toml"
    run_launcher "$d" --autostart itf1996,itf2000 || { echo "== both: Launcher Exit $?" >&2; rc=1; }
    s1="$d/games/itf1996/settings.toml" s2="$d/games/itf2000/settings.toml"
    if grep -q 'fast_forward_mode = "toggle"' "$s2" "$d/config/settings.toml" 2>/dev/null &&
       [ "$(grep -c 'fast_forward_mode = "toggle"' "$s2")" = 1 ] &&
       grep -q '^multitap *= *true' "$s1" && grep -q '^multitap *= *false' "$s2" &&
       ! grep -q '^multitap' "$d/config/settings.toml"; then
        echo "== both: gemeinsame Einstellungen abgeglichen, Multitap pro Spiel"
    else
        echo "== both: Abgleich der Einstellungen FALSCH" >&2; rc=1
    fi
    check_game both "$d" itf1996 || rc=1
    check_game both "$d" itf2000 || rc=1
    [ "$(grep -c 'beendet (Exit-Code 0)' "$d/launcher.log")" = 2 ] ||
        { echo "== both: nicht beide Spiele sauber beendet" >&2; rc=1; }
fi
for g in itf1996 itf2000; do
    c=only1; [ "$g" = itf2000 ] && c=only2
    want "$c" || continue
    d="$WORK/$c"; install_pkg "$d" "$g"
    [ "$c" = only2 ] && sed -i '/^multitap/d' "$d/games/$g/settings.toml"
    # Ohne Autostart: Startseite statt Direktstart. Der Launcher wartet
    # dann auf eine Wahl und wird nach einigen Sekunden beendet.
    ( cd "$d" && SDL_AUDIODRIVER=dummy timeout 10 ./itf-collection --hidden ) > "$d/menu.log" 2>&1 || true
    if grep -q "Startseite: 1 Spiel" "$d/menu.log" && ! grep -q "direkter Start" "$d/menu.log"; then
        echo "== $c: Startseite mit einem Spiel"
    else
        echo "== $c: keine Startseite" >&2; rc=1
    fi
    run_launcher "$d" --autostart "$g" || { echo "== $c: Launcher Exit $?" >&2; rc=1; }
    check_game "$c" "$d" "$g" || rc=1
done
if want add2; then
    d="$WORK/add2"; install_pkg "$d" itf1996
    run_launcher "$d" --autostart itf1996 || rc=1
    before=$(cd "$d/games/itf1996" && find mc -type f -exec sha256sum {} + | sort)
    [ -n "$before" ] || { echo "== add2: ITF 1 hat keine Memory Card angelegt" >&2; rc=1; }
    add_game "$d" itf2000
    rm -rf "$d/out"
    run_launcher "$d" --autostart itf2000 || rc=1
    check_game add2 "$d" itf2000 || rc=1
    after=$(cd "$d/games/itf1996" && find mc -type f -exec sha256sum {} + | sort)
    if [ "$before" = "$after" ]; then echo "== add2: Spielstände von ITF 1 unverändert"
    else echo "== add2: Spielstände von ITF 1 GEÄNDERT" >&2; rc=1; fi
fi
[ "$rc" -eq 0 ] && echo "== Collection-Test bestanden" || echo "== Collection-Test FEHLGESCHLAGEN" >&2
exit "$rc"
