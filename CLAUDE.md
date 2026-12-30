# CLAUDE.md – International Track & Field Collection

Native Rekompilierung der PS1-Spiele **International Track & Field** (1996, SLES-00333) und **International Track & Field 2000** per psxrecomp, als eine Collection für Linux, Windows und Android. Der Ablauf steht in **PLAN.md**.

## Immer gültig
- Antworten, Kommentare in Doku und Commit-Messages auf **Deutsch**. Code-Bezeichner auf Englisch.
- Eine Phase aus PLAN.md nach der anderen. Am Phasenende anhalten, berichten, auf OK warten.
- Annahmen in PLAN.md sind **nicht** geprüft. Bei Widerspruch zu psxrecomp-Code oder -Doku gilt der Code. Plan anpassen und Abweichung in `docs/NOTES.md` notieren.
- Architekturentscheidungen nicht allein treffen, sondern mit Vorschlag fragen. Ergebnis in `docs/DECISIONS.md`.
- Wenn etwas nach 3 Ansätzen nicht klappt: anhalten, Stand dokumentieren, Optionen vorschlagen.

- Jedes Spiel muss auch **allein** funktionieren (nur eine Disc vorhanden). Kein Code darf voraussetzen, dass beide Module existieren.

## Niemals
- Disc-Images (`*.bin *.cue *.iso *.chd`), BIOS-Dateien, `generated/`, `overlay_captures.json`, Builds mit Spielcode, `testdata/` committen oder hochladen.
- Spiellogik-Timing ändern, um Grafik flüssiger zu machen. Zeiten und Weiten hängen an Frames. Grafik-Verbesserungen nur in der Darstellung.
- psxrecomp-Submodule ohne Rückfrage auf einen neuen Commit heben.

## Vor jedem Commit
1. `git status`: keine Spieldaten dabei?
2. Betrifft es Runtime, Codegen oder Input: `tools/smoke_test.sh` laufen lassen.
3. Ein Thema pro Commit. Änderungen an der psxrecomp-Runtime getrennt von Projektcode.

## Wichtige Pfade
- `games/itf1996/`, `games/itf2000/`: Projekt pro Spiel (`game.toml`, `seeds/`, `mods/`, `docs/DISC.md`)
- `shared/`: Input (Multitap, Hämmern), `module_api.h`, `records/` (Bestzeiten, von Spiel und Launcher benutzt)
- `launcher/`, `setup/`, `shaders/`, `android/`
- `launcher/src/setup_*`: Setup-Assistent im Launcher und `itf-collection --setup`; `tools/itf_tools.py` prüft und lädt Werkzeuge, `tools/itf_android.py` dasselbe für die Android-APK (nur Linux)
- `tools/make_release.py`: Release-ZIP je Plattform (ohne Spieldaten, lehnt sie ab)
- `tools/build_all.py`: der **einzige** Build-Weg, auch vom Setup-Assistenten genutzt (`tools/build_all.sh` ist nur eine Hülle mit denselben Optionen)
- `docs/NOTES.md`, `docs/DECISIONS.md`: Erkenntnisse und Entscheidungen

## Umgebung
- Linux (Nobara), AMD RX 9070 XT, 32 GB RAM. Testhandy: Google Pixel (arm64).
- Referenz für Vergleiche: DuckStation bzw. Beetle PSX.
- Spieldaten liegen lokal außerhalb des Repos. Pfade werden per Parameter übergeben, nie fest im Code.
