# Entwurf: Setup-Assistent (Phase 9)

Stand 2026-12-09 · Phase 9 aus PLAN.md

## Ziel und Grund
Das veröffentlichte Projekt enthält keinen Spielcode. Jeder baut ITF und ITF 2
auf dem eigenen PC aus der eigenen Disc. Heute geht das nur per Kommandozeile
unter Linux (`tools/build_all.sh`), mit selbst installierten Werkzeugen. Ein
Windows-Nutzer kann gar nicht selbst bauen: Wir erzeugen die Windows-EXEs per
Cross-Compile unter Linux.

Ziel: Ein Spieler lädt **ein ZIP** herunter, startet den Launcher, gibt seine
Disc an, klickt durch und hat am Ende die laufende Collection, unter Linux
und Windows. Der vierte Teil (APK aus dem PC-Setup) bekommt einen eigenen
Entwurf, wenn die ersten drei stehen. Er gehört zu Phase 9; die Phase ist erst
mit ihm fertig.

## Fertig, wenn (PLAN.md)
Auf einem frischen Linux-PC und einem frischen Windows-PC kommt jemand nur
mit seiner Disc durch das Setup und hat am Ende die laufende Collection. Das
PC-Setup erzeugt eine funktionierende APK (Teil 4).

## Ziele
1. **`tools/build_all.py`**: einziger Build-Weg auf allen Plattformen, gleiche
   Optionen wie `build_all.sh` (das zur dünnen Hülle wird). Neu: Windows
   **nativ** mit dem Werkzeugpaket von psxrecomp, ein Installationsschritt in
   den Spielordner (siehe Aufbau), Fortschritt als JSON-Zeilen für den
   Assistenten.
2. **Assistent im Collection-Launcher** (Entscheidung 2026-12-09) und dieselbe
   Funktion ohne Oberfläche: `itf-collection --setup --itf1996 <cue>
   [--itf2000 <cue>] [--bios <datei>] [--jobs N] [--build-type …]`.
3. **Werkzeuge**: unter Windows Download und Prüfung von Paket und Python,
   unter Linux Prüfung der Systempakete mit Installationshinweis.
4. **APK aus dem PC-Setup**: eigener Entwurf später, **zunächst nur aus dem
   Linux-Setup** (Nutzer, 2026-12-09). `build_all.py --platform android` wird
   nur unter Linux portiert, wie heute.

## Nicht-Ziele (dieser Entwurf)
- Keine APK aus dem Windows-Setup (vielleicht später).
- Kein Rippen vom CD-Laufwerk (cdrdao/libcdio). Kommt höchstens später;
  Eingaben sind `.cue/.bin`, `.iso`, `.chd`, so wie psxrecomp sie annimmt.
- Kein macOS.
- Kein automatisches Update des Projekts. „Neu bauen“ nach einem neuen ZIP
  ja, Update-Kanal nein.
- Kein PGO, kein Clang unter Linux.
- Keine Änderung an psxrecomp oder recomp-ui (Submodul bleibt, wo es ist).

## Darf nicht passieren
- Spieldaten, generierter Code oder Builds landen im veröffentlichten ZIP oder
  werden irgendwohin hochgeladen.
- Ein Neu-Bauen löscht Spielstände, Einstellungen oder Texturpakete.
- Ein Spiel setzt das andere voraus (nur eine Disc ist der Normalfall).
- Spiellogik oder Timing ändern sich. Ein Build aus dem Setup muss bitgleich
  zu unserem heutigen Build laufen (Rauchtest-Referenzen).
- Der Assistent lädt etwas ohne Hinweis herunter oder führt Unbekanntes aus:
  Downloads sind fest verdrahtet (URL + SHA-256) und werden vorher angezeigt
  (Name, Quelle, Größe).

## Ansätze (gewählt: A)
- **A: Quellpaket mit fertigem Launcher.** Das ZIP enthält das Projekt samt
  Submodulen und den fertig gebauten Launcher. Gebaut wird im entpackten
  Ordner. Alles an einem Ort; entspricht dem heute getesteten Weg.
  **Gewählt (Nutzer).**
- B: Der Launcher lädt die Quellen selbst von GitHub. Kleinerer Download, aber
  Versionsabgleich, Netzpflicht, Update-Weg. Verworfen.
- Ort des Assistenten: im Collection-Launcher statt eigenem Programm oder dem
  psxrecomp-Assistenten je Spiel (Nutzer, DECISIONS 2026-12-09).
- Build-Weg: Python statt Bash, weil Windows kein Bash hat und psxrecomp
  Python ohnehin braucht (Nutzer, DECISIONS 2026-12-09).
- Windows-Werkzeuge: Paket `cmake-clang-v1` von psxrecomp statt eigener
  Sammlung aus MinGW-GCC, CMake, Ninja (Nutzer).

## Geprüft vor dem Entwurf (2026-12-09)
- Paket `cmake-clang-v1-windows-x64.zip` v1.0.14, 209 MB, SHA-256
  `28da9742385e7ff875b3d9311e8ed89dbdc84f27b6ecba2bc0d0acc11f6d2b4d`.
  Enthält llvm-mingw (Clang 22.1.8), CMake 3.31.12, Ninja, ccache, busybox,
  SDL3 und zlib unter `deps/`, `env.bat` für die Umgebung. **Kein Python**,
  obwohl `env.bat` einen Ordner `python\` erwartet.
- ITF 1 unter Wine mit diesem Paket gebaut: scheitert an fmt 9.1.0
  (`ps1_exe_parser.cpp`, `config_loader.cpp` werden von der Runtime mit C++20
  übersetzt). Mit `-DCMAKE_CXX_FLAGS=-DFMT_CONSTEVAL=` gebaut; race100 mit
  Software-Renderer **bitgleich** zur Referenz (74 Einträge, Bilder und Ton).
  Die EXE braucht nur Windows-System-DLLs (statisch gelinkt).
- `psxrecomp-game` (Recompiler) baut mit dem Paket ohne Umweg.
- Wine stürzt beim Build gelegentlich ab (Page Fault in `ninja.exe`/Compiler);
  ein zweiter Lauf geht durch. Betrifft nur Tests unter Wine.
- Das Python-CLI von psxrecomp braucht nur die Standardbibliothek, ab 3.11.

## Aufbau des ZIPs und der Installation
```
ITF-Collection-<version>/          (ZIP-Wurzel = Projektbaum ohne generated/, Builds)
  itf-collection(.exe) + fonts/    fertiger Launcher (+ DLLs unter Windows)
  psxrecomp/ recomp-ui/ games/ shared/ tools/ launcher/ …   Quellen
  play/games/<spiel>/              Installation nach dem Setup (neu)
  .tools/                          Python (Windows), Download-Zwischenablage
```
- **Gebaut** wird wie heute nach `games/<spiel>/build-release/`.
- **Installiert** (neuer Schritt in `build_all.py`, Inhalt wie
  `tools/package.sh`) wird nach `play/games/<spiel>/`: EXE, `game.toml`,
  `game_options.toml`, `bios/ mods/ assets/`, `keybinds.ini`,
  `graphics_presets.toml`. Spielstände (`mc/`), `settings.toml`, `disc.cfg`,
  `input.ini`, `mods/state.toml` und `mods/texture-packs/` bleiben beim
  Neu-Installieren erhalten.
- Der Launcher sucht Spiele zusätzlich unter `<exe-Ordner>/play/games/<id>/`.
- `disc.cfg` wird beim Setup mit dem Disc-Pfad geschrieben, damit das Spiel
  ohne Nachfrage startet.
- **Spielstände bleiben im Projektordner** (`play/`), portabel, z. B. auf einem
  USB-Stick (Nutzer, 2026-12-09). Für eine neue Version (neues ZIP in einem
  neuen Ordner) bietet der Assistent **„Alte Installation übernehmen…“**: Ordner
  der alten Version wählen, kopiert werden je Spiel `mc/`, `settings.toml`,
  `input.ini`, `disc.cfg`, `mods/state.toml`, `mods/texture-packs/` sowie
  `config/` der Collection. Die alte Installation bleibt unverändert. Wird im
  Willkommensschritt angeboten und ist später über „Spiel hinzufügen / neu
  bauen…“ erreichbar.
- Drüber-Entpacken eines neuen ZIPs in den alten Ordner ist ebenfalls erlaubt:
  `play/` ist nicht im ZIP, bleibt also unberührt; danach „Neu bauen“.

## Ablauf im Assistenten
Ohne installiertes Spiel zeigt die Startseite den Assistenten statt der
Spielkarten. Mit mindestens einem Spiel gibt es auf der Startseite
**„Spiel hinzufügen / neu bauen…“**.

Reihenfolge seit 2026-12-09 (Nutzer, DECISIONS): Willkommen → **Werkzeuge →
Discs** → Bauen → Fertig, weil die Disc-Prüfung Python braucht. Die Nummern
unten folgen dem ursprünglichen Entwurf.

1. **Willkommen.** Eigene Disc nötig, nichts wird hochgeladen. Lizenzen
   (psxrecomp: PolyForm Noncommercial, OpenBIOS: MIT, FSR: MIT, eigene) über
   „Lizenzen anzeigen“.
2. **Discs.** Je Spiel ein Feld mit Dateiauswahl (`.cue .iso .chd`), optional
   ein BIOS. Prüfung sofort per `psxrecomp_cli.py verify-disc`: grün „ITF
   (SLES-00333) erkannt“, gelb „unbekanntes Image“ mit Häkchen „trotzdem
   versuchen“ (dann `--skip-hash-check`), rot „falsches Spiel“. Ein leeres
   Feld heißt: dieses Spiel nicht bauen.
3. **Werkzeuge.**
   - Windows: Paket und Python fehlen oder passen nicht → Liste mit Name,
     Quelle, Größe und Knopf „Herunterladen (≈ 220 MB)“. Download mit
     Fortschritt, SHA-256-Prüfung, Entpacken.
   - Linux: Prüfung auf `gcc g++ cmake ninja python3 (≥3.11)` und
     zlib-Entwicklerdateien. Fehlt etwas: Befehl für dnf, apt und pacman zum
     Kopieren, Knopf „Erneut prüfen“. Kein sudo durch den Assistenten.
     *Eigene Entscheidung:* SDL3 ≥ 3.4 ist kein Muss. Fehlt es im System (Ubuntu
     LTS, Debian, Mint), baut psxrecomp es selbst aus dem Quell-Tarball laut
     `psxrecomp/third_party/deps.manifest` (URL und SHA-256 dort). Der Assistent
     zeigt diesen Download vorher an wie die Windows-Downloads. Dafür reichen
     die Entwicklerpakete, die SDL3 zum Bauen braucht (X11/Wayland, ALSA/
     Pulse); die Liste stellt der Builder zusammen.
4. **Bauen.** Startet `build_all.py --install`. Fortschrittsbalken je Spiel
   (Codegen, Kompilieren n/m, Installieren), „Details anzeigen“ mit Log,
   CPU-Kerne einstellbar (Standard: alle). Abbrechen beendet den
   Prozessbaum; ein halber Build wird beim nächsten Mal fortgesetzt.
5. **Fertig.** Startseite mit den Spielen. Unter Linux optional
   „Verknüpfung im Startmenü anlegen“ (`.desktop`), unter Windows
   „Verknüpfung auf dem Desktop“. Zwischendateien (`.tools/download/`)
   werden gelöscht; Build-Ordner bleiben für schnelles Neu-Bauen.

**Neu bauen:** Der Assistent merkt sich die Disc-Pfade (aus `disc.cfg` der
Installation) und prüft die Hashes erneut. **Spiel hinzufügen:** gleicher
Ablauf, nur das neue Feld ist leer.

**Erweitert** (eingeklappt): Build-Typ Release/Dev, Kerne.

## build_all.py
- Optionen wie `build_all.sh` heute, dazu:
  - `--install <ordner>` (Standard ohne Option: kein Installieren, wie heute)
  - `--json-progress` (eine JSON-Zeile je Ereignis auf stdout: `phase`,
    `progress` mit `done/total`, `log`, `error`, `result`; angelehnt an das
    Format von psxrecomp)
  - `--jobs N`
  - `--toolchain <ordner>` (Windows-Paket; Standard: der vom Assistenten
    geladene Ort)
- Plattformen: `linux` (GCC, System), `windows` **nativ** (Paket, Clang,
  `-DFMT_CONSTEVAL=`), `windows` als Cross-Build unter Linux (MinGW-GCC,
  wie heute), `android` (wie heute).
- Exit-Codes wie heute: 0 ok, 1 Build-Fehler, 2 Aufruffehler, 3 Disc passt nicht.
- `build_all.sh` ruft nur noch `python3 tools/build_all.py "$@"` auf.
- `tools/package.sh` nutzt den Installationsschritt mit, soweit möglich.

## Fertiger Launcher im ZIP (eigene Entscheidungen)
- **Ein ZIP je Plattform** (`ITF-Collection-<version>-linux-x64.zip`,
  `…-windows-x64.zip`). `dist/` und AppImage aus `package.sh` bleiben als
  Entwicklerweg bestehen.
- **Linux:** Der Launcher muss starten, bevor irgendetwas installiert ist. SDL3
  (und weitere nicht übliche Bibliotheken) liegen deshalb neben ihm unter
  `lib/`, Suchpfad per RPATH `$ORIGIN/lib`, wie im AppImage. glibc-Basis: Der
  Release-Launcher wird in einem Container mit älterer Basis gebaut (Ziel:
  Ubuntu 22.04 / glibc 2.35); bis dahin gilt „getestet auf Fedora/Nobara“.
- **Windows:** wie heute per MinGW, DLLs neben der EXE (`package.sh copy_dlls`).
- **Ort unter Windows:** Der Assistent prüft vor dem Bauen, ob der Ordner
  beschreibbar ist (nicht `Program Files`) und ob der Projektpfad kurz genug
  ist (Grenze legt der Builder nach Messung der längsten Build-Pfade fest,
  MAX_PATH 260). Sonst Hinweis „bitte in einen kurzen Ordner wie
  `C:\Spiele\ITF` entpacken“. Umlaute und Leerzeichen müssen gehen (testen).

## Werkzeuge unter Windows
- Paket: fest auf v1.0.14 mit obigem SHA-256 (kein `latest`). Ablage im
  gemeinsamen psxrecomp-Cache `%LOCALAPPDATA%\retcomm\toolchains\
  cmake-clang-v1\<tag>\`, damit andere psxrecomp-Spiele es mitnutzen.
- Python: Embeddable-Paket von python.org, feste Version mit SHA-256, nach
  `.tools/python/` im Projektordner (nicht in den gemeinsamen Cache, der
  gehört psxrecomp).
- Ein Wechsel der Paketversion ist eine Projektänderung mit neuem Test.
- **Ohne Oberfläche** (`--setup`): Fehlen Werkzeuge, bricht der Lauf mit
  einer Liste ab (Name, Quelle, Größe), außer mit `--allow-download`
  (eigene Entscheidung).

## Fehlerfälle
- Kein Netz / Download bricht ab: Meldung, „Erneut versuchen“, Teil-Download
  wird verworfen.
- Falsche Prüfsumme: Datei löschen, Meldung „Download beschädigt“.
- Build-Fehler: Fehlerzeile anzeigen, Log-Datei `play/setup.log` nennen, Knopf
  „Log-Ordner öffnen“.
- Zu wenig Speicher: vorher prüfen (Windows-Paket entpackt 800 MB, Build je
  Spiel ≈ X GB, vom Builder zu messen), Hinweis mit Bedarf.

## Tests
- `build_all.py`: Linux-Build beider Spiele, Rauchtest (`tools/smoke_test.sh`)
  und Collection-Test bitgleich wie heute.
- Windows nativ: unter Wine mit dem Paket, race100 bitgleich (wie oben). Auf
  echtem Windows ungeprüft, bis der Nutzer testet.
- Assistent: Logik (Zustände, Prüfungen, Parser der JSON-Zeilen) mit
  Unit-Tests; Ablauf ohne Oberfläche über `--setup` in einem frischen
  Ordner aus dem ZIP (Linux, Wine).
- ZIP-Inhalt: Prüfung, dass kein `generated/`, keine Disc, keine Builds, kein
  `overlay_captures.json` enthalten ist.

## Dem Builder überlassen
- Aufteilung von `build_all.py` in Funktionen/Module, Parser für Ninja-Fortschritt.
- Wie der Launcher den Prozess startet und liest (SDL_Process o. Ä.).
- Gestaltung der Seiten im Rahmen der heutigen Startseite.
- Wie das ZIP gebaut wird (Skript `tools/make_release.sh` o. Ä.).
