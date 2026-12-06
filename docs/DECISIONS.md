# DECISIONS – Entscheidungen

Format: Datum · Entscheidung · Grund. Offene Punkte stehen unten als Vorschlag, bis sie bestätigt sind.

## Getroffen

Beide Vorschläge aus Phase 0 am 2026-12-06 bestätigt.

### 2026-12-06 · Monorepo mit einem gemeinsamen psxrecomp-Submodule
- **Entscheidung:** Monorepo mit **einem** psxrecomp-Submodule im Root, Spiele unter `games/itf1996/`, `games/itf2000/`.
- **Grund:** Der Build lässt sich über die CMake-Cache-Variable `PSXRECOMP_ROOT` auf ein gemeinsames Submodule zeigen, `psxrecomp_cli.py` findet das Framework über seinen eigenen Ort. Nur das Scaffold-Skript und die Upstream-CI-Helfer erwarten `<projekt>/psxrecomp`. Das Scaffold läuft nur einmal (in ein Temp-Verzeichnis), die CI-Helfer brauchen wir nicht (eigene CI ohne Spielcode). Notlösung: Symlink pro Spiel.
- **Fallback:** zwei Einzel-Repos, falls sich in Phase 2 ein harter Pfadzwang zeigt.

### 2026-12-06 · Desktop zuerst mit separaten EXEs, Module später
- **Entscheidung:** Auf Desktop zuerst **separate EXEs** (Launcher startet `itf1996`/`itf2000` per `execv`/`CreateProcess`). Das Modulmodell (`.so`/`.dll` mit `itf_game_main`) folgt spätestens vor Android als eigener, upstream-fähiger Runtime-Commit.
- **Grund:** psxrecomp baut die Runtime direkt per `add_executable` ins Spiel (kein SHARED-Target, kein PIC, keine Visibility, `main()` in `runtime/src/main.cpp`). Separate EXEs funktionieren ohne Runtime-Eingriff und passen zum Prozess-Neustart-Modell, das ohnehin nötig ist (globaler Zustand, Beenden per `std::exit`).

## Vorschläge (offen)

### Phase 4 · PAL 50 Hz beibehalten
- **Vorschlag:** ITF 1 läuft mit 50 Hz wie die PAL-Disc. Kein 60-Hz-Modus, keine Beschleunigung der Spiellogik. Flüssigere Darstellung höchstens später als reine Bildinterpolation (Phase 8).
- **Grund:** Spieluhr und Weiten hängen an Guest-Frames (gemessen: 400 Frames = 8,01 s Spielzeit). 60 Hz würde Zeiten und Hämmer-Tempo verfälschen und verstößt gegen CLAUDE.md. psxrecomp hält 50 Hz auch auf 175-Hz-Monitoren sauber (49,998 Hz gemessen).

### Phase 4 · Grafik-Standard für ITF 1
- **Vorschlag:** Spieler-Standard so lassen: OpenGL, 4× intern, Nearest, Dithering an, PGXP aus. PGXP und bilinearer Filter nur als Option (Phase 8 / Presets).
- **Grund:** 4× schließt die Lücken in den Bahnlinien ohne Nebenwirkungen. PGXP bringt bei ITF 1 kaum sichtbaren Gewinn. Bilinear macht Zuschauer und Bahn matschig.
