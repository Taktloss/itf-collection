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

Beide Vorschläge aus Phase 4 am 2026-12-06 bestätigt.

### 2026-12-06 · PAL 50 Hz beibehalten
- **Entscheidung:** ITF 1 läuft mit 50 Hz wie die PAL-Disc. Kein 60-Hz-Modus, keine Beschleunigung der Spiellogik. Flüssigere Darstellung höchstens später als reine Bildinterpolation (Phase 8).
- **Grund:** Spieluhr und Weiten hängen an Guest-Frames (gemessen: 400 Frames = 8,01 s Spielzeit). 60 Hz würde Zeiten und Hämmer-Tempo verfälschen und verstößt gegen CLAUDE.md. psxrecomp hält 50 Hz auch auf 175-Hz-Monitoren sauber (49,998 Hz gemessen).

### 2026-12-06 · Grafik-Standard für ITF 1
- **Entscheidung:** Spieler-Standard so lassen: OpenGL, 4× intern, Nearest, Dithering an, PGXP aus. PGXP und bilinearer Filter nur als Option (Phase 8 / Presets).
- **Grund:** 4× schließt die Lücken in den Bahnlinien ohne Nebenwirkungen. PGXP bringt bei ITF 1 kaum sichtbaren Gewinn. Bilinear macht Zuschauer und Bahn matschig.

### 2026-12-06 · Launcher: recomp-ui pro Spiel + kleiner Collection-Launcher
- **Entscheidung:** `recomp-ui` kommt als zweites Root-Submodule dazu (Pin `41db92da41`, zeitgleich mit dem psxrecomp-Pin) und wird in jedes Spiel gebaut (`PSX_RECOMP_UI=ON`). Darüber sitzt ein eigener, kleiner Collection-Launcher (`launcher/`, SDL3 + Dear ImGui). Er listet die gebauten Spiele, startet die EXE als Kindprozess und zeigt nach dem Beenden wieder sein Menü.
- **Grund:** recomp-ui bringt pro Spiel Startmenü, Einstellungen, Steuerung, Disc-Prüfung, In-Game-Menü und später den Setup-Assistenten mit. Das deckt große Teile der Phasen 8 und 9 ab, ohne Doppelarbeit. Der Collection-Launcher bleibt dadurch klein, und jedes Spiel läuft weiter allein. `module_api.h` und das Modulmodell folgen erst vor Android (siehe Entscheidung „separate EXEs“).
- **Verworfen:** komplett eigener Launcher (viel Doppelung zum Ökosystem); nur recomp-ui mit dem externen Retro-Launcher als Hub (keine eigene Collection-Oberfläche, auf Android kein Ersatz).

Am 2026-12-06 vom Nutzer so gewählt (Phase 5).

### 2026-12-06 · Pulsdehnung beim Hämmern als Option, Standard aus
- **Entscheidung:** Die Runtime bekommt eine Pulsdehnung (`controller.pulse_stretch`, 0–4 Frames). Standard ist 0, also originalgetreu wie die PS1. Spieler können sie im Einstellungsmenü einschalten, für ITF passt 2.
- **Grund:** ITF liest das Pad nur jeden 2. Frame. Beim echten Tastatur-Hämmern gingen dadurch 3,6 % der Drücke verloren, mit Gamepad keine. Mit N = 2 kommt jeder Druck an (100 m: 12,13 → 11,95 s bzw. 11,67 → 11,39 s), längere Drücke bleiben bitgleich. Der Nutzer will das Original als Standard.
- **Verworfen:** Flankenzähler über SDL-Events (löst die 25-Hz-Lesung nicht); Standard an (weicht vom Original ab).

### 2026-12-06 · ITF-Pads fest digital
- **Entscheidung:** `games/itf1996/game.toml` `[controller] lock_mode = true` mit `default_mode = "digital"`. Die Modus-Auswahl entfällt, alle Plätze und der Multitap sind digital.
- **Grund:** ITF (1996) ignoriert Pads im Analogmodus vollständig (gemessen: Spieler tritt nicht bei, Spiel hängt). Die erste Antwort „wählbar lassen“ beruhte auf meiner falschen Annahme, Analog betreffe nur den Stick; nach dem Befund vom Nutzer neu entschieden.

### 2026-12-06 · Linux als Ordner und als AppImage, Windows als Ordner/ZIP
- **Entscheidung:** `tools/package.sh` baut für Linux einen Ordner und mit `--appimage` zusätzlich `dist/ITF-Collection-x86_64.AppImage`; Windows bekommt Ordner und ZIP. Der Nutzer wollte das AppImage zusätzlich zum Ordner.
- **AppImage-Aufbau:** Der fertige Ordner liegt unverändert im Image (`usr/lib/itf-collection`), dazu `libSDL3`. `tools/appimage/AppRun` legt pro Spiel einen beschreibbaren Ordner `~/.local/share/itf-collection/games/<id>/` an (abweichend: `ITF_COLLECTION_DATA_DIR`, `XDG_DATA_HOME`), kopiert die mitgelieferten Dateien hinein und setzt einen Symlink auf die EXE im Mount. Der Launcher sucht dort per `--games-dir`. Muster aus psxrecomp `tools/new_project_layout/templates/AppRun.in`.
- **Grund:** Die Runtime verankert ihre Dateien am Aufrufpfad (`argv[0]`, Symlinks werden nicht aufgelöst). Ohne Runtime-Änderung landen Einstellungen und Spielstände so im Datenordner statt im schreibgeschützten Mount.
- **Verworfen:** linuxdeploy und das Upstream-Skript `package_appimage.sh` (lädt Werkzeuge aus dem Netz, ist auf ein Spiel pro Image ausgelegt). Gebaut wird mit dem lokal vorhandenen `appimagetool`.
