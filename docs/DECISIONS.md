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
