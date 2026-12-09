#!/usr/bin/env bash
# setup_test.sh – Setup ohne Oberfläche in einem frischen Projektbaum.
#
# Legt aus den eingecheckten Dateien (mit Submodulen) einen frischen Baum in
# einem Ordner mit Leerzeichen und '&' an, legt den gebauten Launcher dazu
# und prüft itf-collection --setup: ohne Disc Exit 2, falsche Disc Exit 3,
# Ordner mit Umlaut Exit 1 mit Hinweis (psxrecomp kann dort nicht bauen,
# docs/NOTES.md), echte Disc(s) Exit 0 mit Installation unter play/games/<id>/.
#
# Mit --from-zip <zip> kommt der frische Baum samt Launcher aus einem
# Release-ZIP (tools/make_release.py) statt aus den eingecheckten Dateien.
#
# Mit --android folgt danach itf-collection --setup-android mit dem
# vorhandenen SDK (ANDROID_HOME oder ~/Android/Sdk, keine Lizenzannahme):
# Exit 0, signierte APK unter play/android/, zweiter Lauf mit gleichem
# Zertifikat; vorher ohne eingerichtete Spiele Exit 1.
#
# Aufruf: tools/setup_test.sh --itf1996 <cue> [--itf2000 <cue>] [--dir <ordner>] [--keep] [--from-zip <zip>] [--android]
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
D1="" D2="" BASE="" KEEP=0 ZIP="" ANDROID=0
while [[ $# -gt 0 ]]; do
    case "$1" in
        --itf1996) D1="$2"; shift 2 ;;
        --itf2000) D2="$2"; shift 2 ;;
        --dir) BASE="$2"; shift 2 ;;
        --keep) KEEP=1; shift ;;
        --from-zip) ZIP="$(realpath "$2")"; shift 2 ;;
        --android) ANDROID=1; shift ;;
        *) echo "unbekannte Option $1" >&2; exit 2 ;;
    esac
done
[[ -n "$D1" ]] || { echo "Aufruf: $0 --itf1996 <cue> [--itf2000 <cue>] [--dir <ordner>] [--keep]" >&2; exit 2; }
LAUNCHER="$ROOT/launcher/build-dev/itf-collection"
[[ -n "$ZIP" || -x "$LAUNCHER" ]] || { echo "Launcher fehlt: $LAUNCHER" >&2; exit 1; }

BASE="${BASE:-$(mktemp -d)}"
FRESH="$BASE/ITF Test & Co"
rm -rf "$FRESH"
mkdir -p "$FRESH/launcher/build-dev"
[[ $KEEP == 1 ]] || trap 'rm -rf "$FRESH"' EXIT
echo "== frischer Baum: $FRESH"
if [[ -n "$ZIP" ]]; then
    rm -rf "$FRESH" "$BASE/.zip"
    unzip -q "$ZIP" -d "$BASE/.zip"
    mv "$BASE/.zip"/ITF-Collection-* "$FRESH"
    rmdir "$BASE/.zip"
    REL=itf-collection
else
    (cd "$ROOT" && git ls-files --recurse-submodules -z | tar --null --ignore-failed-read -T - -cf - 2>/dev/null) | tar -xf - -C "$FRESH"
    cp "$LAUNCHER" "$FRESH/launcher/build-dev/"
    cp -r "$ROOT/launcher/build-dev/fonts" "$FRESH/launcher/build-dev/"
    REL=launcher/build-dev/itf-collection
fi
L="$FRESH/$REL"

expect() {  # expect <exit> <beschreibung> <args...>
    local want="$1" what="$2"; shift 2
    local rc=0
    "$L" --setup "$@" > "$BASE/setup-$want.log" 2>&1 || rc=$?
    if [[ $rc != "$want" ]]; then
        echo "FEHLER: $what: Exit $rc statt $want"; tail -20 "$BASE/setup-$want.log"; exit 1
    fi
    echo "ok: $what (Exit $rc)"
}

# Startseite ohne installiertes Spiel: der Assistent (Fenster versteckt, nach 8 s beendet).
startpage() {  # startpage <erwartete Logzeile> <beschreibung> [launcher-optionen]
    local want=$1 name=$2; shift 2
    ( SDL_AUDIODRIVER=dummy timeout 8 "$L" --hidden --shot "$BASE/$name.png" "$@" ) > "$BASE/$name.log" 2>&1 || true
    set -- "$want" "$name"
    grep -q "$1" "$BASE/$2.log" || { echo "FEHLER: Startseite ($2): erwartet \"$1\""; cat "$BASE/$2.log"; exit 1; }
    echo "ok: Startseite $2"
}
startpage "Startseite: Assistent" leer
# Reihenfolge Willkommen → Werkzeuge → Discs (DECISIONS 2026-12-09): Seite 1 = Werkzeuge.
startpage "Assistent: Seite Werkzeuge" seite1 --setup-page 1 --shot-delay 3000

if [[ $ANDROID == 1 ]]; then
    rc=0; "$L" --setup-android > "$BASE/android-leer.log" 2>&1 || rc=$?
    [[ $rc == 1 ]] && grep -q "PC-Setup" "$BASE/android-leer.log" \
        || { echo "FEHLER: --setup-android ohne Spiele: Exit $rc"; cat "$BASE/android-leer.log"; exit 1; }
    echo "ok: --setup-android ohne Spiele (Exit 1)"
fi
expect 2 "ohne Disc"
mv "$FRESH" "$BASE/ITF Prüfung"
rc=0; "$BASE/ITF Prüfung/$REL" --setup --itf1996 "$D1" > "$BASE/setup-umlaut.log" 2>&1 || rc=$?
mv "$BASE/ITF Prüfung" "$FRESH"
if [[ $rc != 1 ]] || ! grep -q "Umlaute" "$BASE/setup-umlaut.log"; then
    echo "FEHLER: Ordner mit Umlaut: Exit $rc"; cat "$BASE/setup-umlaut.log"; exit 1
fi
echo "ok: Ordner mit Umlaut abgelehnt (Exit 1)"
expect 3 "ITF-2-Disc im ITF-Feld" --itf1996 "${D2:-$D1.nicht-da}"
ARGS=(--itf1996 "$D1")
[[ -n "$D2" ]] && ARGS+=(--itf2000 "$D2")
expect 0 "Setup" "${ARGS[@]}"

check_game() {  # check_game <id> <exe> <disc>
    local dir="$FRESH/play/games/$1"
    [[ -x "$dir/$2" ]] || { echo "FEHLER: $dir/$2 fehlt"; exit 1; }
    [[ "$(head -1 "$dir/disc.cfg")" == "$(realpath "$3")" ]] || { echo "FEHLER: $dir/disc.cfg"; exit 1; }
    [[ -f "$FRESH/play/setup.log" ]] || { echo "FEHLER: play/setup.log fehlt"; exit 1; }
    echo "ok: $1 installiert"
}
check_game itf1996 International_Track___Field "$D1"
[[ -n "$D2" ]] && check_game itf2000 International_Track___Field_2 "$D2"
startpage "Startseite: $(( ${#ARGS[@]} / 2 )) Spiel" installiert
startpage "Android: Seite Werkzeuge" android1 --android-page 1 --shot-delay 3000
if [[ $ANDROID == 1 ]]; then
    BT=$(ls -d "${ANDROID_HOME:-$HOME/Android/Sdk}"/build-tools/36.1.0)
    cert() { "$BT/apksigner" verify --print-certs "$FRESH/play/android/ITF-Collection.apk" 2>/dev/null \
             | grep "certificate SHA-256" | head -1; }
    for run in 1 2; do
        rc=0; "$L" --setup-android --allow-download > "$BASE/android-$run.log" 2>&1 || rc=$?
        [[ $rc == 0 ]] || { echo "FEHLER: --setup-android Lauf $run: Exit $rc"; tail -30 "$BASE/android-$run.log"; exit 1; }
        "$BT/apksigner" verify --print-certs "$FRESH/play/android/ITF-Collection.apk" 2>/dev/null \
            | grep -q "DN: CN=ITF Collection" || { echo "FEHLER: APK nicht mit dem eigenen Schlüssel signiert"; exit 1; }
        [[ $run == 1 ]] && CERT1=$(cert)
    done
    [[ "$(cert)" == "$CERT1" ]] || { echo "FEHLER: zweiter Lauf mit anderem Zertifikat"; exit 1; }
    echo "ok: --setup-android (APK signiert, Schlüssel bleibt)"
fi
echo "== Setup-Test bestanden"
