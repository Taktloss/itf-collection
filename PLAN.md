# PLAN.md – International Track & Field Collection (PS1, Teil 1 + 2) nativ für Linux, Windows und Android

> Arbeitsplan für Claude Code. Ziel: die beiden Konami-PS1-Spiele per **psxrecomp** statisch rekompilieren und als native Programme für **Linux (x86_64), Windows (x86_64) und Android (arm64)** bauen.
> Grundlage ist ausschließlich die **eigene Disc bzw. das eigene Image**. Es werden keine ISOs, BIOS-Dateien oder generierter Spielcode veröffentlicht.
> Dauerhafte Regeln stehen in **CLAUDE.md**. Diese Datei beschreibt *was* gebaut wird und in welcher Reihenfolge.

---

## Anweisungen für Claude Code (zuerst lesen)

1. **Eine Phase nach der anderen.** Nicht vorgreifen. Am Ende jeder Phase anhalten, kurz berichten (was geht, was nicht, offene Fragen) und auf mein OK warten.
2. **Annahmen zuerst prüfen.** Dieser Plan wurde ohne Blick in den psxrecomp-Code geschrieben. Bevor du etwas umsetzt, das auf einer Annahme beruht (Symbolnamen nach Adressen, `game.toml`-Schlüssel, Verzeichnislayout, Netplay, Renderer-Struktur), lies die echte Doku bzw. den Code und **korrigiere den Plan**, statt dich dagegen zu stemmen. Abweichungen in `docs/NOTES.md` festhalten.
3. **Fortschritt pflegen:** Häkchen in der Tabelle unten setzen, Erkenntnisse in `docs/NOTES.md`, Entscheidungen in `docs/DECISIONS.md` (Datum, Entscheidung, Grund).
4. **Bei Unklarheit fragen** statt raten, vor allem bei allem, was die Architektur betrifft (Abschnitt „Offene Entscheidungen“).
5. **Kleine Commits**, je ein Thema, aussagekräftige Commit-Message. Runtime-Änderungen an psxrecomp getrennt halten (für mögliche Upstream-PRs).
6. **Nie** Spieldaten, BIOS, generierten Code oder `overlay_captures.json` committen. Vor jedem Commit `git status` prüfen.
7. Wenn etwas nach 3 Ansätzen nicht klappt: anhalten, Stand dokumentieren, Optionen vorschlagen.

### Fortschritt

| Phase | Inhalt | Status |
|-------|--------|--------|
| 0 | Annahmen gegen psxrecomp-Doku prüfen, Plan anpassen | [x] |
| 1 | Vorbereitung, Referenzprojekt baut | [x] (Framework statt Referenzspiel) |
| 2 | Spiel 1 bootet, ein Event spielbar | [x] (100 m) |
| 3 | Alle Overlays von Spiel 1 nativ, AOT | [x] (ITF 1 hat keine Overlays) |
| 4 | Grafik, Ton, Timing Spiel 1 | [x] (Hörprobe offen) |
| 4b | Spiel 1 als Modul + erster Launcher | [x] (EXE statt Modul, recomp-ui pro Spiel) |
| 5 | Input: Hämmern ohne Verluste, Multitap 4 Spieler (vorhanden, konfigurieren + prüfen) | [x] (Pulsdehnung als Option, Pads fest digital, DuckStation-Vergleich und 4 echte Pads offen) |
| 6a/6b | Linux + Windows | [x] (Ordner-Pakete und AppImage, Windows per MinGW, unter Wine bitgleich, echter Windows-Test offen, wartet auf OK) |
| 6c | Android | [x] (Xiaomi Pad 6: GLES 3, Touch mit Editor, Gamepad, eigener Schlüssel; Pixel 9 und Emulator-Bildfehler offen, wartet auf OK) |
| 7 | Spiel 2 | [x] (alle Events nativ, Gerätetest Pad bestanden) |
| 7b | Collection fertig | [x] (Direktstart, gemeinsame Einstellungen, Collection-Test; Ton/Gamepad beim Wechsel offen) |
| 8 | Grafikverbesserungen (FSR usw.) | [x] (Spielmenü, FSR/Schärfen, Presets, Widescreen beide Spiele, Texturtausch mit Import; Interpolation zurückgestellt) |
| 9 | Setup-Assistent | [x] (build_all.py, Assistent, Python-Download, Release-ZIP, APK aus dem PC-Setup; Xiaomi Pad geprüft, echter Windows-Test offen, wartet auf OK) |
| 10 | Sonstiges | [ ] |

### Testumgebung
- Entwicklung: Linux (Nobara), AMD RX 9070 XT (Vulkan und OpenGL über Mesa/RADV), 32 GB RAM.
- Android-Testgerät: Google Pixel (arm64).
- Referenz-Emulator für Vergleiche: DuckStation bzw. Beetle PSX (Mednafen).

---

## 0. Die beiden Spiele

| # | Titel | Region / Serial | Jahr | Reihenfolge |
|---|-------|-----------------|------|-------------|
| 1 | **International Track & Field** (JP: Hyper Olympic in Atlanta) | PAL, **SLES-00333** | 1996 | **zuerst** |
| 2 | **International Track & Field 2000** (EU: *International Track & Field 2*) | PAL, **SLES-02448** (US: SLUS-00987) | 1999 | danach |

Hinweis: „ESPN International Track & Field“ ist die PS2/Dreamcast-Version und **nicht** Teil dieses Projekts.

Warum Spiel 1 zuerst: Es ist älter und kleiner und hat vermutlich weniger Overlays. Damit ist es das bessere Lernprojekt. Alles, was dabei an Tools, Input-Code und Android-Arbeit entsteht, wird für Spiel 2 wiederverwendet.

---

## 1. Rahmenbedingungen und Annahmen

- **psxrecomp** (mstan, jetzt unter `RetroPortingToolKit/psxrecomp`) übersetzt PS1-MIPS-Code nach C und linkt ihn gegen eine PS1-Hardware-Runtime (GPU, SPU, CD-ROM, SIO, BIOS).
- Code, der zur Laufzeit von der Disc nachgeladen wird (**Overlays**), wird beim Laden erfasst und nachkompiliert (`overlay_captures.json`). Für feste Builds gibt es **AOT-Sharding** (`docs/AOT_SHARDING.md`).
- Offiziell unterstützt: **Windows, Linux, macOS**. **Android ist nicht offiziell unterstützt.** Das ist der größte Eigenanteil in diesem Projekt (siehe Phase 6).
- Renderer: OpenGL 3.3 Core (Standard, Shader `#version 330`), Vulkan (experimentell, nur mit `offer_vulkan`), Software (Referenz). Fenster und Input über SDL3 ≥ 3.4.
- **Multitap / 4 Spieler** ist vorhanden (SCPH-1070 in `runtime/src/sio.c`, genutzt von Wipeout 3), aber nur aktiv, wenn mit `PSX_MAX_PLAYERS >= 5` gebaut wird. Phase 5 konfiguriert und verifiziert ihn, statt ihn zu schreiben. Eigene Arbeit bleibt der Flankenzähler fürs Hämmern (Pad wird nur einmal pro VBlank gelatcht). **Ist:** Multitap lief ohne Codeänderung; statt Flankenzähler Pulsdehnung, weil ITF nur jeden 2. Frame liest (Phase 5, `docs/NOTES.md`).
- **Geprüft in Phase 0** (Details in `docs/NOTES.md`): Generierte Funktionen heißen `func_%08X` ohne Präfix, die Runtime besteht aus globalen `static`s und wird direkt per `add_executable` ins Spiel kompiliert. Ein Shared-Library-Build ist **nicht** vorgesehen und braucht eine Runtime-Änderung.
- Lizenz psxrecomp: **PolyForm Noncommercial 1.0.0**. Privat und nicht-kommerziell ist das in Ordnung. Nichts davon verkaufen.
- Niemals einchecken oder veröffentlichen: Disc-Images, BIOS, `generated/*.c`, `overlay_captures.json` (enthält wörtlich Spielcode).
- Entwicklungsrechner: Linux (Nobara), AMD RX 9070 XT, 32 GB RAM. Windows wird per MinGW-Cross-Build oder in einer VM/CI gebaut.

---

## 2. Ziel: eine Compilation („Track & Field Collection“)

Am Ende gibt es **ein** Programm pro Plattform (ein Linux-Paket, eine Windows-EXE samt Ordner, **eine** APK). Nach dem Start erscheint ein Auswahlmenü mit beiden Spielen. Gemeinsame Einstellungen wie Controller-Belegung, Grafik und Mash-Assist gelten für beide, Spielstände bleiben getrennt.

### Architektur-Entscheidung: zwei Spielmodule und ein Launcher
Beide Spiele lassen sich **nicht** einfach in eine Binary zusammenlinken:
- psxrecomp benennt generierte Funktionen nach ihren PS1-Adressen. Beide Spiele haben Code bei `0x8001xxxx` usw., deshalb gäbe es massenhaft Symbolkollisionen.
- Die Runtime hält globalen Zustand (RAM, VRAM, SPU, Overlay-Cache), der auf **ein** Spiel pro Prozess ausgelegt ist.

Deshalb wird **jedes Spiel als eigenes Modul gebaut** (Shared Library mit statisch eingelinkter Runtime) und ein kleiner **Launcher** lädt genau eines davon:

```
Launcher (SDL3, Auswahlmenü, Einstellungen, Disc-Import)
   ├── libitf1996  (.so / .dll)  → Einstieg: itf_game_main(config)
   └── libitf2000  (.so / .dll)  → Einstieg: itf_game_main(config)
```

- Jedes Modul exportiert nur **eine** Funktion (`itf_game_main`) plus Metadaten (Titel, Serial, erwartete Disc-Hashes). Alle anderen Symbole bleiben verborgen (`-fvisibility=hidden`, auf Windows `.def`-Datei). Dadurch gibt es keine Kollisionen.
- **Spielwechsel = Prozess-Neustart:** Wenn man aus einem Spiel „Zurück zur Auswahl“ wählt, startet der Launcher sich selbst neu. Ein Runtime-Reset im selben Prozess wäre fehleranfällig und bringt nichts.
- Desktop-Alternative mit weniger Aufwand: Launcher startet `itf1996` bzw. `itf2000` als **separate EXE** (`execv` / `CreateProcess`). Das ist ein gültiger erster Schritt, das Modulmodell ist das Ziel, weil Android es braucht.
- Ist-Stand (Phase 0): psxrecomp baut nur Executables (`runtime/runtime.cmake:1748`), `main()` steckt in `runtime/src/main.cpp`. Für das Modulmodell braucht es eine kleine Runtime-Änderung: Target-Typ SHARED/MODULE mit PIC und `-fvisibility=hidden`, `main` in eine exportierte Einstiegsfunktion umleiten (SDL3 benennt `main` auf Android ohnehin in `SDL_main` um). Als getrennter, upstream-fähiger Commit. Bis dahin auf Desktop die EXE-Variante.
- **Android:** Eine APK enthält `libitf1996.so` und `libitf2000.so`. Die Auswahl-Activity startet die `SDLActivity` mit einem Extra, und `getLibraries()` liefert passend zum gewählten Spiel die richtige `.so`. Die Spiel-Activity läuft in einem eigenen Prozess (`android:process=":game"`), damit ein Wechsel sauber neu startet.

### Was die Compilation sonst noch braucht
- **Disc-Import für beide Spiele** in einem Dialog: Image auswählen, Hash prüfen, automatisch dem richtigen Spiel zuordnen (SLES-00333 bzw. Serial von ITF 2000).

### Auch mit nur einem Spiel voll nutzbar
Wer nur eine der beiden Discs besitzt, bekommt trotzdem ein vollwertiges Programm. Ein Spiel allein ist **kein Sonderfall**, sondern ein normaler Betriebsmodus, der genauso getestet wird wie die Collection.
- **Setup:** Es reicht eine Disc. Gebaut wird nur das passende Modul, das andere wird übersprungen (kein Fehler, keine Warnung-Kaskade). Die zweite Disc lässt sich später jederzeit nachreichen. Dann wird nur das fehlende Modul gebaut.
- **Launcher:** Der Launcher erkennt beim Start, welche Module vorhanden sind.
  - Zwei Spiele → Auswahlmenü.
  - **Ein Spiel → direkt ins Spiel**, ohne Auswahlmenü. Einstellungen sind trotzdem erreichbar (Hotkey bzw. Menüpunkt im Pausenmenü). „Zurück zum Menü“ wird zu „Beenden“.
    **Ist (2026-12-09, Entscheidung des Nutzers):** Am Desktop erscheint die Startseite auch mit einem Spiel, weil dort Texturpaket-Import und Grafik-Preset liegen (docs/DECISIONS.md). Android zeigte sie schon immer.
  - Kein Modul → Hinweis und Knopf „Setup starten“.
  - Das fehlende Spiel erscheint nicht als leerer Platzhalter, sondern höchstens dezent als „Weitere Disc hinzufügen“ in den Einstellungen.
- **Name und Fenstertitel** passen sich an: bei einem Spiel dessen Titel, bei zwei „Track & Field Collection“.
- **Eigenständiger Build (optional):** `tools/build_all.sh --standalone itf1996` erzeugt eine einzelne Binary ohne Launcher-Modulsystem (Spiel statisch gelinkt). Auf Android entsprechend eine eigene APK mit eigener Paket-ID (`…itf1996`), die neben der Collection-APK installiert werden kann.
- Einstellungen und Spielstände liegen pro Spiel (`saves/<serial>/`). Kommt später das zweite Spiel dazu, bleibt alles erhalten.
- **Gemeinsame Konfiguration** `config/shared.toml` (Controller, Video, Mash-Assist) plus pro Spiel `config/<serial>.toml` für Abweichungen.
- **Getrennte Speicherorte:** `saves/<serial>/` für Memory Cards und Savestates.
- **Gemeinsames Menü-Design:** Titelbilder werden zur Laufzeit aus dem eigenen Disc-Image gerendert bzw. ausgelesen, nicht mitgeliefert.
- Optional später: **Rekord-Übersicht** über beide Spiele (Bestzeiten aus beiden Memory Cards lesen).

## 3. Repo-Struktur

Ein Monorepo für die Collection. Die Spiele sind Unterprojekte, psxrecomp ist **ein** gemeinsames Submodule (gleicher Commit für beide Spiele, das vermeidet Versionschaos).

```
itf-collection/
  psxrecomp/                # Submodule (auf festen Commit gepinnt)
  recomp-ui/                # Submodule (Setup-Wizard, ggf. als Basis für den Launcher)
  launcher/                 # Auswahlmenü, Disc-Import, Einstellungen, lädt Spielmodule
  setup/                    # Setup-Assistent + CLI: Disc angeben, prüfen, lokal rekompilieren (Phase 9)
  shaders/                  # FSR 1 (EASU/RCAS), CAS, FXAA/SMAA, CRT usw. (Phase 8)
  shared/
    input/                  #   Multitap, Flankenzähler fürs Hämmern, Mash-Assist, Touch-Layout
    module_api.h            #   Schnittstelle Launcher ↔ Spielmodul (itf_game_main, Metadaten)
  games/
    itf1996/                # Spiel 1 (SLES-00333)
      game.toml
      seeds/                #   Funktions-Seeds, manuelle Einstiegspunkte
      mods/                 #   eigene Patches (guarded, Byte-geprüft)
      docs/DISC.md          #   erwartete Hashes des eigenen Images
      docs/NOTES.md         #   Erkenntnisse: Overlays, Problemfunktionen
    itf2000/                # Spiel 2, gleiche Struktur
  android/                  # Gradle-Projekt: Auswahl-Activity + SDLActivity, SAF-Import
  cmake/                    # Toolchain-Files (mingw-w64, android-ndk), Modul-Build-Logik
  tools/smoke_test.sh
  .gitignore                # *.bin *.cue *.iso *.img *.chd *.mcd *.mcr SCPH*.BIN bios/ generated/ .cache/ prepared_disc/ saves/ analysis/ overlay_captures.json testdata/
```

Hinweis (geprüft in Phase 0): `setup_project.sh` legt das Submodule fest unter `<projekt>/psxrecomp` an und macht eigene git-Schritte. Der Build selbst ist aber umbiegbar: `PSXRECOMP_ROOT` und `RECOMP_UI_ROOT` sind CMake-Cache-Pfade, `psxrecomp_cli.py` findet das Framework über seinen eigenen Ort. Plan: Scaffold einmalig in ein Temp-Verzeichnis (`--no-github --no-build`, ohne Submodule-Übernahme), Ergebnis nach `games/itf1996/` übernehmen, `PSXRECOMP_ROOT=../../psxrecomp` setzen. Nur CI-Helfer erwarten `<root>/psxrecomp`; dafür notfalls ein Symlink `games/itfXXXX/psxrecomp -> ../../psxrecomp`. Fallback bleibt: zwei Einzel-Repos.
- Zusätzlich pro Spiel: `aot/overlays.json` (AOT-Profil, nur Hashes/Offsets/Adressen, commitbar), `symbols.toml`, `game_options.toml`, `codegen_setup.c/.h`.
- Achtung: Upstream sieht `generated/` als committet an. Wir nicht (wie alle angesehenen echten Titel, Weg laut `docs/LOCAL_CODEGEN_SDK.md`).

---

## 4. Phasen

### Phase 0 – Annahmen prüfen (vor jeder Zeile Code)
1. psxrecomp klonen und lesen: `README`, `docs/GAME_PROJECT_SETUP.md`, `docs/AOT_SHARDING.md`, `docs/NETPLAY.md`, `docs/LOCAL_CODEGEN_SDK.md`, `docs/TCP_COMMANDS.md` sowie die Renderer- und SIO-Quellen.
2. Zwei bis drei fertige Spielprojekte ansehen (z. B. MegaManX5Recomp, ein Projekt mit Netplay) und deren Struktur vergleichen. → erledigt: DragonBallGTFinalBout, Wipeout 3, MegaManX5 (siehe NOTES.md).
3. Ergebnis als `docs/NOTES.md` → Abschnitt „Ist-Stand psxrecomp“: Was stimmt am Plan, was nicht? Insbesondere:
   - Wie heißen generierte Symbole, sind Kollisionen zwischen zwei Spielen real?
   - Lässt sich die Runtime als Shared Library bauen, gibt es globalen Zustand?
   - Gibt es schon Multitap-Code, Shader-Pässe, Post-Processing-Hooks?
   - Ist der Build reiner C-Code ohne x86-Abhängigkeiten (für Android)?
4. Plan entsprechend anpassen und mir die Änderungen zeigen.

### Phase 1 – Vorbereitung (beide Spiele)
1. Eigene Discs sauber dumpen (z. B. mit `cdrdao` → `.bin/.cue`). Hashes (CRC32/SHA1) mit Redump vergleichen und in `docs/DISC.md` eintragen.
2. Beide Images in DuckStation oder Beetle PSX gegentesten: Läuft alles, auch Multitap mit 4 Spielern?
3. Optional eigenes BIOS dumpen (SCPH-xxxx). Ansonsten mit dem mitgelieferten **OpenBIOS** starten. Laut psxrecomp brauchen manche Spiele das Retail-BIOS. Das gleich am Anfang klären.
4. Repo anlegen (`git init`, `.gitignore` zuerst), psxrecomp als Submodule (`https://github.com/RetroPortingToolKit/psxrecomp.git`, auf festen Commit gepinnt, `--recurse-submodules`, die Runtime braucht die Shared-Cores unter `external/shared-cores/`). Toolchain holen (`tools/fetch_toolchain.sh --artifact linux-x64`), Abhängigkeiten (CMake ≥ 3.20, Ninja, pkg-config, SDL3 ≥ 3.4, Python 3, OpenGL) installieren. Framework bauen: Recompiler, dann `tools/regen_bios.sh --config bios/OpenBIOS.toml` (Pflicht vor dem ersten Runtime-Build), dann `psx-runtime`.
5. Eine bestehende fertige Portierung einmal komplett bauen: **DragonBallGTFinalBoutRecomp** (aktuelles Layout, klein). MegaManX5Recomp nutzt ein Altlayout und ist als Referenz ungeeignet. Wipeout 3 als zweite Referenz für Multitap und statische AOT-Overlays lesen. Braucht die jeweilige eigene Disc; ohne Disc nur das psxrecomp-Framework (BIOS-Runtime) bauen und starten.

**Fertig, wenn:** ein Referenzprojekt auf dem Linux-PC baut und läuft (bzw. ohne passende Disc: die BIOS-Runtime von psxrecomp baut und bootet OpenBIOS).

### Phase 2 – Spiel 1 scaffolden und erster Boot
1. Projekt anlegen (siehe Hinweis in Abschnitt 3):
   `sh psxrecomp/tools/new_project_layout/setup_project.sh --disc <SLES-00333.cue> --dir <temp> --players 5 --no-github --no-build --no-netplay --yes`
   (Flags vorher mit `--help` prüfen.) Ergebnis nach `games/itf1996/` übernehmen, `PSXRECOMP_ROOT` auf das gemeinsame Submodule setzen. `--players 5`, damit der Multitap überhaupt aktiv ist (`PSX_MAX_PLAYERS >= 5`).
2. `./build.sh` → erster Start.
   Gleich hier ein eigenes Skript `tools/build_all.sh` (Codegen + Build für ein angegebenes Image, alle Pfade als Parameter) anlegen. Der Setup-Assistent aus Phase 9 ruft später genau dieses Skript auf. So gibt es nur **einen** Build-Weg, und er wird ab Tag 1 getestet.
3. Typische Probleme abarbeiten, jeweils in `docs/NOTES.md` dokumentieren:
   - Funktionen, die der Recompiler nicht findet → **Seeds** ergänzen (`find_func.py` hilft).
   - Selbstmodifizierender Code oder relozierter Code → bleibt interpretiert (Dirty-RAM-Interpreter). Prüfen, ob die Performance trotzdem reicht.
   - Während der Entwicklung kompiliert die Runtime Overlays selbst (gcc bzw. gebündeltes TinyCC + Python). Das ist normal.
   - BIOS-Probleme → auf Retail-BIOS wechseln.
4. Debug-Werkzeuge nutzen: TCP-Debugkommandos (`docs/TCP_COMMANDS.md`) und Vergleich gegen das Beetle-Oracle.

**Fertig, wenn:** Titelbild → Menü → ein Event (z. B. 100 m) spielbar ist.

### Phase 3 – Overlays vollständig erfassen (Spiel 1)
**Ergebnis (2026-12-06):** ITF 1 lädt **keinen** Code nach. Der komplette Spielcode steckt in der Boot-EXE und ist statisch kompiliert, über alle 11 Events läuft kein Spielcode im Interpreter (Details in `docs/NOTES.md`). AOT ist für Spiel 1 nicht nötig. Die Schritte unten gelten damit erst wieder für Spiel 2 (ITF 2 packt seine Daten in den Container `VX161_E.BIN`, dort ist mit Overlays zu rechnen).

Ursprüngliche Annahme: Jedes Event lädt höchstwahrscheinlich eigenen Code von der Disc.
1. **Alle Events nacheinander durchspielen**, damit jedes Overlay einmal erfasst wird. Dazu alle Menüs, Optionen, Siegerehrung, Rekordtafel, Memory-Card-Dialoge und Demo/Attract-Mode.
2. Eine Checkliste der Events in `docs/NOTES.md` führen und jedes abhaken, wenn sein Overlay nativ läuft.
3. Danach **AOT-Sharding** aktivieren: Profil `aot/overlays.json` (nur Hashes/Offsets/Adressen, commitbar) mit `"static_output": "generated/overlays_static.c"`, CMake `GAME_OVERLAY_STATIC_C`. Die Pipeline (`tools/aot_overlay_pipeline.py`) zieht die Bytes bei jedem Build aus der eigenen Disc. Voraussetzung für Android, weil dort zur Laufzeit kein Compiler verfügbar ist (siehe Phase 6).
4. Prüfen mit `PSX_OVERLAY_AUTOCOMPILE_OFF=1` und dem `autocompile_status`-Check, dass kein Code-Pfad mehr kompiliert werden muss bzw. im Interpreter landet. Den Interpreter-Fallback trotzdem drin lassen (Upstream-Empfehlung).

**Fertig, wenn:** alle Events nativ laufen und der Build ohne Laufzeit-Capture auskommt.

### Phase 4 – Grafik, Ton, Timing
1. OpenGL-Renderer als Standard. Software-Renderer als Referenz für Bildvergleiche.
2. `game.toml` → `[video]`: `internal_resolution`, `supersample` (alter Name `supersampling`), `perspective_texturing`, `geometry_correction` (laut Upstream vorerst aus lassen), `dithering`, `texture_filtering` ausprobieren. Auf Glitches in Stadion, Zuschauern und HUD achten.
3. **Widescreen** (`[widescreen]`): ist laut psxrecomp Arbeit pro Spiel. HUD und 2D-Elemente müssen dabei gesondert behandelt werden. Niedrige Priorität.
4. **PAL 50 Hz:** psxrecomp richtet das Pacing nach GP1(08h) aus, eine 60-Hz-Option gibt es nicht. Die einzige Stellschraube (`psx_mod_set_native_vblank_rate`) beschleunigt die Spiellogik und ist damit laut CLAUDE.md tabu. 50 Hz bleibt, höchstens die Darstellung interpolieren (Upstream-Frame-Generation ist titelspezifisch und im Umbau).
5. SPU: Stadion-Atmosphäre, Ansagen und XA-Audio prüfen.

**Fertig, wenn:** ein kompletter Wettkampf sauber in Bild und Ton läuft.

**Ergebnis (2026-12-06, Details in `docs/NOTES.md`):** OpenGL 1× ist pixelgleich mit dem Software-Renderer, 4× ohne Glitches, Ton bitgleich und frame-synchron, Spieluhr zählt Guest-Frames (50,00 Hz). Prüfweg ist der Capture-Modus der Runtime (`--input-script`, `--capture-*`) mit `games/itf1996/tests/race100.txt`. Offen: Hörprobe durch einen Menschen, Vergleich mit DuckStation, PAL-Vorschlag in `docs/DECISIONS.md`.

### Phase 4b – Spiel 1 als Modul + erster Launcher
Früh umstellen, damit Spiel 2 von Anfang an ins richtige Gerüst passt.
**Umgesetzt (2026-12-06), abweichend vom ursprünglichen Plan** (Entscheidungen „separate EXEs“ und „Launcher“ in `docs/DECISIONS.md`):
1. ~~`module_api.h`~~ → verschoben bis vor Android. Metadaten stehen vorerst in `launcher/src/games.h`, Disc-Hashes in `games/<id>/catalog_identity.json`.
2. ~~Shared Library~~ → Spiel 1 bleibt eine EXE, jetzt **mit recomp-ui** (Root-Submodule `recomp-ui`, `ITF_WITH_RECOMP_UI=ON`): Startmenü mit Disc-Wahl, Controllern, Memory Cards, Einstellungen, In-Game-Menü.
3. Collection-Launcher `launcher/` (SDL3 + Dear ImGui aus recomp-ui): listet die Spiele, graut fehlende aus, startet die EXE als Kindprozess (`SDL_CreateProcess`, Arbeitsordner = EXE-Ordner) und zeigt nach dem Spielende wieder das Menü. Gebaut über `tools/build_all.sh` (`--launcher-only` ohne Disc).

**Fertig, wenn:** Spiel 1 läuft über den Launcher genauso wie als eigene Binary. → Nachgewiesen: Capture-Lauf direkt und über den Launcher bitgleich (Bild und Ton).

### Phase 5 – Input: Button-Mashing und 4 Spieler (in `shared/input`)
Track & Field lebt vom schnellen Tastenhämmern. Das ist die eigentliche Besonderheit dieses Projekts.
1. **Latenz minimieren:** Ist-Stand: `sample_pad_into_sio` latcht einmal pro VBlank, mit `[video] low_latency_input` (Standard an) zusätzlich direkt vor Present. Keine Puffer-Frames verwenden. Mit einer Tastatur messen: Kommt jeder Tastendruck an? Bei schnellem Hämmern dürfen keine Drücke verloren gehen, auch wenn zwei innerhalb eines Frames liegen. Dafür einen Flankenzähler bauen, der Drücke zwischen zwei Polls zählt und als abwechselnde Press/Release-Folge über die nächsten Frames ausgibt.
   Andockpunkt für den Flankenzähler: SDL-Events werden zwischen zwei Latches gezählt; Ausgabe über den Mod-Hook `psx_mod_set_pad_transform` oder direkt beim Sampling (dann als Runtime-Commit, upstream-fähig).
   **Ist (2026-12-06):** ITF liest nur jeden 2. Frame. Statt eines Event-Flankenzählers gibt es eine Pulsdehnung beim Sampling (`controller.pulse_stretch`, Standard aus = originalgetreu). Messung und Tests in `docs/NOTES.md`, Entscheidung in `docs/DECISIONS.md`.
2. **Multitap (SIO0):** ist in psxrecomp vorhanden. Mit `players`/`PSX_MAX_PLAYERS >= 5` bauen, `[controller] multitap_port = 1`, `multitap = true` setzen (Keys in `recompiler/src/config_loader.cpp:1286-1300`). Gegen DuckStation mit 4 Pads verifizieren. Fehler im Multitap-Code als Upstream-PR anbieten.
3. Controller-Zuordnung: bis zu 4 SDL-Gamepads plus Tastatur-Layouts für 2 Spieler an einer Tastatur.
4. Optional **Mash-Assist** für Barrierefreiheit (Taste halten = automatisches Hämmern mit einstellbarer Rate), klar als Option markiert und standardmäßig aus.
5. Später optional: Online-Mehrspieler per psxrecomp-Netplay (`docs/NETPLAY.md`): Rollback Standard, Delay-Modus als Option, bis 8 Plätze, ab 3 Plätzen Multitap. Qualifiziert ist bisher nur 2-Spieler-Rollback. Bei Hämmer-Spielen ist Rollback heikel, Delay-Modus vermutlich passender. Erst angehen, wenn alles andere steht.

**Fertig, wenn:** 4 Spieler mit 4 Controllern einen Wettkampf spielen können und beim Hämmern kein Tastendruck verloren geht.

### Phase 6 – Plattformen

#### 6a Linux (Hauptplattform)
- Nativer Build mit `build.sh`, Clang oder GCC, Release mit LTO.
- Verteilung privat: AppImage oder einfach Ordner mit Binary und `assets/`. Das Spiel-Image wird beim ersten Start über recomp-ui ausgewählt, nie mitgeliefert.

#### 6b Windows
- Variante A: **Cross-Compile auf Linux** mit `x86_64-w64-mingw32` (CMake-Toolchain-File in `cmake/`).
- Variante B: MSVC in einer Windows-VM oder per GitHub Actions (`windows-latest`). Dabei dürfen nur Framework und Projektcode ins CI, **kein Spielcode**. Generierter Code wird lokal erzeugt.
- Testen unter echtem Windows. Wine reicht nur als Schnelltest.

**Ergebnis 6a/6b (2026-12-06, Details in `docs/NOTES.md`):** Build und Pakete über `tools/build_all.sh` (`--platform linux|windows`, Release mit LTO) und `tools/package.sh`. Statt `build.sh` und `cmake/` liegen Skript und Toolchain-Datei unter `tools/`. Verteilt wird als Ordner unter `dist/`, für Linux zusätzlich als AppImage (`--appimage`, Daten in `~/.local/share/itf-collection`). Windows über Variante A (MinGW-w64 auf Linux). Unter Wine sind Spiel und Launcher bitgleich zur Linux-Referenz. Offen: Test auf echtem Windows.

#### 6c Android (arm64-v8a) – größte Baustelle
psxrecomp liefert C-Code, der grundsätzlich auch für ARM64 kompiliert. Was zu tun ist:
1. **Keine Laufzeit-Kompilierung:** Alle Overlays müssen per AOT im Build stecken (Phase 3). Fehlt doch eins, greift der Interpreter. Das muss auf Android einwandfrei funktionieren. Spiel 1 braucht das nicht (keine Overlays), nur die BIOS-Kernel-Stubs laufen interpretiert.
2. **Runtime-Code auf x86-Annahmen prüfen:** Ist-Stand Phase 0: wenig x86, jeweils mit Fallback (`mdec.c` hat schon NEON, macOS arm64 ist offiziell unterstützt). **Echter Blocker:** Fibers per `ucontext` (`runtime/src/psx_fiber.c`), das gibt es in Bionic auf arm64 nicht → eigener AArch64-Kontextwechsel (kleines Assembler-Stück). Startpunkt: externer Branch `exp/android-runtime-douglas` (laut `docs/ecosystem-watch.md`, arm64 SDLActivity + AArch64-Fiber-Switch, nicht gemergt).
3. **Renderer:** Der OpenGL-Renderer ist 3.3 Core mit 23 eingebetteten GLSL-330-Shadern → Port auf **OpenGL ES 3.2** (Shader-Versionen, fehlende Desktop-Features wie `glPolygonMode`, Texturformate). Alternative: der experimentelle Vulkan-Renderer (GLSL 450). Zuerst prüfen, welcher Weg weniger Arbeit macht. Achtung: HD-Texturen und `.pfx`-Post-Shader gibt es derzeit nur unter OpenGL.
4. **SDL3** unterstützt Android offiziell. Die Android-Hülle (Gradle, `SDLActivity`, NDK, CMake) kommt aus `android/` (eine APK für beide Spiele, siehe Abschnitt 2).
5. **Spieldaten-Import:** Das Disc-Image wird per Storage Access Framework ausgewählt und ins private App-Verzeichnis kopiert. BIOS ist optional, OpenBIOS wird mitgeliefert.
6. **Touch-Steuerung:** Großflächige Hämmer-Buttons (Links/Rechts abwechselnd), Multitouch, kein Swipe-Gedöns. Gamepad über Bluetooth hat Vorrang.
7. **Performance:** Auf einem Mittelklasse-Handy (Snapdragon 7xx) testen. Software-Renderer nur als Notlösung.
8. APK bauen und signieren (eigener Keystore), installieren per `adb install`.

Achtung: Android ist realistisch der Teil, der am längsten dauert. Lieber Linux und Windows erst komplett fertig machen.

**Fertig, wenn:** Spiel 1 läuft auf Linux, Windows und einem Android-Handy mit Controller und Touch.

### Phase 7 – Spiel 2 (International Track & Field 2000)
1. PAL-Serial des eigenen Images ermitteln und in `games/itf2000/docs/DISC.md` eintragen.
2. Wie Phase 2 scaffolden, direkt unter `games/itf2000/`, gleich als Modul nach `module_api.h`.
3. Overlays erfassen (Phase 3). Das Spiel hat mehr Events, darunter Gewichtheben, Radfahren und Kanu. Anders als Spiel 1 liegen fast alle Daten im Container `VX161_E.BIN`, dort zuerst nach Code suchen.
4. Neue Eingabearten prüfen: Manche Events nutzen Timing statt Hämmern, eventuell auch Analog-Sticks (DualShock-Support ist vorhanden).
5. Vibration (DualShock) auf SDL-Rumble abbilden.
   **Ist (2026-12-07):** Die psxrecomp-Runtime macht das schon (`update_controller_rumble` → `SDL_GameControllerRumble`). ITF 2 steuert die Motoren im digitalen wie im Analogmodus an. Kein eigener Code nötig. Am echten Gamepad unter Linux bestätigt, Android steht aus (docs/NOTES.md).
6. Plattform-Builds wie Phase 6, diesmal mit der fertigen Android-Hülle.

### Phase 7b – Collection fertigstellen
1. Zweiten Eintrag im Launcher, beide Spiele aus einem Menü startbar, Wechsel hin und her mehrfach testen (Speicherlecks, hängende Audio-Geräte, Controller bleiben zugeordnet).
2. Gemeinsame Einstellungen und getrennte Saves verifizieren.
3. Ein Paket pro Plattform: Linux (AppImage mit beiden `.so`), Windows (Ordner mit `launcher.exe` + zwei `.dll`), Android (eine APK, beide Libs in `jniLibs/arm64-v8a/`).
4. Rauchtest-Skript für beide Spiele: Launcher → Spiel 1 → 100 m → zurück → Spiel 2 → ein Event → beenden.

5. Alle drei Konstellationen testen: nur Spiel 1, nur Spiel 2, beide. Dazu: Spiel 2 nachträglich hinzufügen, Spielstände von Spiel 1 bleiben erhalten.

**Fertig, wenn:** eine einzige Installation pro Plattform beide Spiele enthält und man zwischen ihnen wechseln kann **und** dieselbe Installation mit nur einer Disc direkt in dieses Spiel startet. (Seit 2026-12-09: mit nur einer Disc erscheint die Startseite mit diesem einen Spiel, siehe oben.)

### Phase 8 – Grafikverbesserungen (FSR usw.)
Alles als **Optionen im Launcher** (pro Spiel überschreibbar), mit „Original“-Preset als Referenz. Umsetzung als Pipeline im Renderer:

```
PS1-Szene → [interne Auflösung ×N] → [Geometrie/Texturen] → Ausgabe-Puffer
          → [Upscaler: FSR 1 / Bilinear / Nearest / Integer] → [Sharpen] → [Post-FX] → Bildschirm
```

**Ist-Stand Phase 0:** psxrecomp hat schon interne Auflösung 1×–32× (plus dynamisch), SSAA (`supersample`), FXAA (`fxaa`/`fxaa_hq`), Bloom, CRT-Filter (`raw|crt|composite|trinitron`) und Scanlines, Texturfilter `nearest|bilinear|stable|xbr`, `dithering on|fine|off`, `texture_lod`, anisotrope Filterung, HD-Texturen dump/replace (DuckStation-Format, nur OpenGL) und benutzerdefinierte Mehrpass-Post-Shader (`[video] post_shader = "*.pfx"`, GLSL 330, nur OpenGL, siehe `docs/POST_EFFECTS.md`). **Es fehlen:** FSR 1, CAS/Schärfen, SMAA. MSAA lehnt Upstream bewusst ab. Phase 8 heißt also vor allem: vorhandene Optionen im Launcher freilegen, FSR 1 (EASU+RCAS) und CAS als `.pfx`-Pässe schreiben, Presets bauen, für GLES/Vulkan nachziehen.

**Nachtrag aus Phase 6c (Wunsch des Nutzers):** Das Spielmenü im Spiel ausbauen. Bei ITF zeigt die Runtime nur ihr kleines Ersatzmenü (Vollbild, Fenstergröße, Lautstärke, Resume; unter Android sind die ersten beiden sinnlos). Zu entscheiden: das große recomp-ui-Menü auch für Spiele mit einer Disc zulassen (Touch-Weiterleitung dort neu nötig) oder das Ersatzmenü gezielt erweitern (Grafikoptionen, Touch-Tasten an/aus, Deckkraft). Siehe `docs/NOTES.md`, Abschnitt Touch-Steuerung.

**8.1 Rendering an der Quelle** (größter Gewinn, wenig Risiko)
- Interne Auflösung (`internal_resolution`, bzw. `supersample`), Downsampling auf Fenstergröße.
- `geometry_correction` gegen das PS1-typische Wackeln der Polygone, `perspective_texturing` gegen verzerrte Texturen.
- Dithering aus / True Color (24 Bit statt 15 Bit).
- Texturfilterung: Nearest (original), Bilinear, xBR/JINC2 für 2D-Elemente wie HUD und Schrift.
- SSAA als eigene Option (vorhanden). MSAA nicht (Upstream lehnt ab).

**8.2 Upscaling**
- **AMD FSR 1** (EASU + RCAS, MIT-Lizenz): reiner Shader-Pass, braucht nur das fertige Bild. Läuft mit OpenGL, OpenGL ES und Vulkan, also auch auf Android. Das ist die Haupt-Option für schwächere Geräte: intern niedrig rendern, per FSR auf Bildschirmauflösung.
- **FSR 2/3 bzw. DLSS/XeSS: nicht vorgesehen.** Diese temporalen Verfahren brauchen Bewegungsvektoren und einen Tiefenpuffer, die die PS1 nicht liefert. Höchstens später als Experiment, wenn die Runtime das hergibt.
- Zusätzlich: Integer-Skalierung (pixelgenau) und Seitenverhältnis 4:3 / gestreckt / Widescreen.

**8.3 Nachbearbeitung**
- Schärfen (RCAS bzw. AMD CAS) separat regelbar.
- FXAA/SMAA als günstige Kantenglättung.
- Optionale CRT-/Scanline-Shader für den Retro-Look.
- Shader als austauschbare `.pfx`-Presets in `shaders/` (Format von psxrecomp, GLSL 330; für GLES/Vulkan später anpassen), damit sich später weitere ergänzen lassen.

**8.4 Weitere Verbesserungen**
- **Widescreen** pro Spiel: Kamera-FOV patchen, HUD an 4:3 verankert lassen. Bei Track & Field mit festem Stadion-Blickwinkel gut machbar, aber pro Event zu prüfen.
- **60 fps bzw. Bildinterpolation:** nur Darstellung, nie Spiellogik (Wertungen hängen an Frames, siehe Phase 4).
  **Ist (2026-12-08):** zurückgestellt. Beide Spiele zeichnen mit 25 fps; Interpolation ginge nur über einen eigenen Szenen-Lieferanten für psxrecomps Geometrie-Interpolation (docs/DECISIONS.md).
- **Textur-Austausch:** Ordner `textures/<serial>/` für eigene, hochaufgelöste Texturen (Hash der Original-Textur → PNG). Dazu ein Dump-Modus, der alle Texturen als PNG speichert.
- Kürzere Ladezeiten, sofern der Release-Build das zulässt.

**8.5 Presets**
- *Original* (1×, Nearest, Dithering an), *Scharf* (4×, Geometriekorrektur, FSR aus), *Leistung/Handy* (1–2× + FSR 1 + RCAS), *Retro* (1× + CRT-Shader).
- Auf Android automatisch *Leistung/Handy* vorschlagen.

**Ist nach Entscheidung 2026-12-08 (docs/DECISIONS.md):** Optionen im recomp-ui-Spielmenü statt im Collection-Launcher, für beide Spiele gemeinsam (kein Überschreiben pro Spiel), Vulkan ohne Post-Effekte (Kriterium gilt für OpenGL und GLES).

**Fertig, wenn:** jede Option im Launcher umschaltbar ist, ohne dass das Spiel neu gestartet werden muss (außer interne Auflösung), und Vulkan, OpenGL und GLES dasselbe Bild liefern.

### Phase 9 – Setup-Menü: selbst rekompilieren auf jedem Rechner
**Abgenommen vom Nutzer am 2026-12-30.**

Ziel: Das veröffentlichte Projekt enthält **nur** Framework, Projektcode, Seeds, Patches und Shader, also **keinen Spielcode**. Jeder baut die Spiele auf dem eigenen Rechner aus **seiner eigenen** Disc bzw. seinen eigenen Dateien. Das psxrecomp-Ökosystem macht es ähnlich: Ein Setup-Programm sammelt die lokalen Dateien ein und baut das Spiel auf dem Rechner des Nutzers.

**9.1 Ablauf im Setup-Assistenten** (Basis: `recomp-ui`, erweitert)
1. **Willkommen** → Hinweis: Eigene Disc nötig, nichts wird hochgeladen.
2. **Dateien angeben** pro Spiel: `.cue/.bin`, `.iso`, `.chd` oder direkt ein CD-Laufwerk (Rippen per `cdrdao`/libcdio). Optional ein BIOS (sonst OpenBIOS).
3. **Prüfen:** Hash gegen `DISC.md` (erwartete Redump-Hashes). Erkennt automatisch, welches Spiel und welche Region. Bei unbekanntem Image: Warnung, aber auf eigene Verantwortung fortfahren erlauben.
4. **Toolchain prüfen bzw. holen:** Compiler (GCC/Clang, auf Windows MinGW-Toolchain mitliefern oder per `fetch_toolchain` laden), CMake, Ninja. Fehlendes wird angezeigt mit Installationshinweis bzw. automatischem Download.
5. **Rekompilieren:** Codegen → Kompilieren beider Module. Fortschrittsbalken, CPU-Kerne einstellbar, Log-Fenster („Details anzeigen“).
6. **Fertig:** Launcher-Verknüpfung anlegen, Spiel starten. Temporäre Dateien aufräumen.

**9.2 Weitere Funktionen**
- **Neu bauen** (z. B. nach Update des Projekts oder neuem Patch), ohne die Disc neu angeben zu müssen. Pfade werden gemerkt, Hashes erneut geprüft.
- **Nur ein Spiel bauen**, wenn nur eine Disc vorhanden ist (Standardfall, kein Fehler). Zweite Disc später über „Spiel hinzufügen“ nachreichen.
- Auswahl „Collection“ oder „Einzelnes Spiel (Standalone)“ für den Build-Typ.
- **Release vs. Debug** wählbar, Debug mit TCP-Debugkommandos.
- **Kommandozeilen-Variante** für dasselbe (`itf-setup --disc1 … --disc2 … --out …`), damit es auch per Skript bzw. headless läuft.
- Die AOT-Overlay-Liste (welche Overlays es gibt, keine Code-Inhalte) liegt im Projekt, damit der Build ohne vorheriges Durchspielen vollständig wird. Fehlt doch eins, greift Laufzeit-Capture und Interpreter.

**9.3 Plattformen**
- **Linux und Windows:** Setup läuft direkt auf dem Zielrechner.
- **Android:** Auf dem Handy selbst zu kompilieren ist unrealistisch (kein Compiler, sehr langsam). Stattdessen kann das **PC-Setup eine Android-APK erzeugen**: Android NDK als optionale Komponente herunterladen, für arm64 bauen, APK signieren (lokaler Keystore) und auf Wunsch per `adb install` direkt aufs angeschlossene Handy übertragen. Die Disc-Daten werden beim ersten Start auf dem Handy importiert (SAF), nicht in die APK gepackt.
  **Ist (2026-12-10):** Ablauf „Android-APK bauen...“ im Launcher und `itf-collection --setup-android` (nur Linux, `tools/itf_android.py`). Die Android-Werkzeuge kommen direkt von dl.google.com statt über den sdkmanager (DECISIONS), nur arm64-v8a. Die Disc wird beim ersten Start auf dem Handy gewählt.
- Optional später: Build auf dem Handy über Termux als Experiment.

**9.4 Rechtliches / Sauberkeit**
- Nie Spieldaten, generierten Code, `overlay_captures.json` oder fertige Builds mit Spielcode veröffentlichen. Das Setup erzeugt alles nur lokal.
- Setup zeigt die Lizenzen an (psxrecomp: PolyForm Noncommercial, OpenBIOS: MIT, FSR: MIT).

**Fertig, wenn:** auf einem frischen Linux-PC und einem frischen Windows-PC jemand nur mit seiner Disc durch das Setup klickt und am Ende die laufende Collection hat, und das PC-Setup eine funktionierende APK fürs Handy erzeugt.

**Ist (2026-12-10):** Teile 1 bis 4 umgesetzt (NOTES, Phase 9). Geprüft unter Linux und Windows unter Wine, die Setup-APK auf dem Xiaomi Pad 6 (beide Spiele laufen, Nutzertest). Offen ist nur ein echtes Windows.

### Phase 10 – Sonstiges (optional)
- ~~Bestzeiten und Rekorde zusätzlich zur Memory Card in einer lesbaren Datei speichern.~~ Gebaut am 2026-12-30 (Mod-Plugin `itf.records`, Seite „Bestzeiten“).
- Online-Mehrspieler (siehe Phase 5.5).

---

## 5. Risiken

| Risiko | Auswirkung | Gegenmaßnahme |
|--------|-----------|---------------|
| Selbstmodifizierender Code oder dynamisch relozierte Overlays | bleibt interpretiert, langsamer | messen; auf PC meist unkritisch, auf Android eventuell gezielt patchen |
| Multitap nur bei `PSX_MAX_PLAYERS >= 5` aktiv, mit ITF noch ungetestet | kein 4-Spieler-Modus | mit 5 Spielern bauen, gegen DuckStation verifizieren, Fehler upstream melden |
| ITF liest das Pad nur jeden 2. Frame | kurze Drücke (< 40 ms) gehen verloren, gemessen 3,6 % auf Tastatur | Pulsdehnung als Option (Phase 5, Standard aus) |
| Bionic hat kein `ucontext` | Runtime läuft auf Android nicht | AArch64-Kontextwechsel, externen Android-Branch auswerten |
| Runtime baut nur Executables | Modulmodell braucht Runtime-Patch | erst separate EXEs, Modul-Target als upstream-fähiger Runtime-Commit |
| Frame-gebundene Wertungen bei 50→60 Hz | falsche Zeiten und Weiten | PAL-Timing beibehalten, nur Darstellung anpassen |
| Android nicht offiziell unterstützt | hoher Eigenaufwand | AOT-only, GLES- oder Vulkan-Pfad, als letzte Plattform angehen |
| OpenBIOS-Inkompatibilität | Boot-Probleme | Retail-BIOS aus eigener Konsole |
| psxrecomp ist Beta und ändert sich schnell | Brüche beim Update | Submodule auf festen Commit pinnen, Updates bewusst einspielen |
| Temporales Upscaling (FSR 2/3) braucht Tiefe und Bewegungsvektoren | nicht umsetzbar | FSR 1 + hohe interne Auflösung als Ersatz |
| Setup auf fremden Rechnern: fehlende Compiler, andere Distros | Build schlägt fehl | Toolchain mitliefern bzw. herunterladen, klare Fehlermeldungen, Log exportieren |
| Unterschiedliche Disc-Dumps (andere Hashes) | falscher Code oder Absturz | Hash-Prüfung, nur Redump-kompatible Images offiziell unterstützen |
| Symbolkollisionen beider Spiele (bestätigt: `func_%08X`, `psx_game_*`, alle Runtime-Globals) | Link-Fehler oder falscher Code wird aufgerufen | jedes Spiel als eigenes Modul (`-fvisibility=hidden`, `RTLD_LOCAL`), nur `itf_game_main` exportieren, oder separate EXEs |
| Runtime-Zustand beim Spielwechsel | Abstürze, Grafikreste | Wechsel immer per Prozess-Neustart |
| psxrecomp-Layout erwartet ein Spiel pro Repo | Monorepo schwer aufzusetzen | Fallback: zwei Einzel-Repos, Collection bindet nur die Build-Targets ein |

---

## 6. Arbeitsweise mit Claude Code

- Pro Phase einen eigenen Branch und eine kurze Notiz in `docs/NOTES.md`: was funktioniert, was nicht, welche Funktion wo liegt.
- Vor jedem psxrecomp-Update: Build und kurzer Rauchtest (Boot → Menü → 100 m) als Skript `tools/smoke_test.sh`.
- Änderungen an der psxrecomp-Runtime (z. B. Multitap, ARM64-Fixes) als saubere, kleine Commits halten, damit sie als PR upstream gehen können.
- **Nie** Spieldaten, generierten Code oder Overlay-Captures committen. `.gitignore` gleich in Phase 2 anlegen und mit `git status` prüfen.

---

## 7. Teststrategie
Das Spiel hängt an Frame-genauem Input. Deshalb wird von Anfang an reproduzierbar getestet und nicht nur „sieht gut aus“:

- **Input-Aufzeichnung und -Wiedergabe:** Eingaben pro Frame in eine Datei schreiben (`replays/*.itfrec`) und deterministisch abspielen. Damit lässt sich jeder Fehler nachstellen und jede Änderung gegen alte Läufe prüfen.
- **Ergebnis-Vergleich:** Dieselbe Eingabe-Aufzeichnung in DuckStation/Beetle und im Recomp abspielen. Zeiten und Weiten im Ergebnis-Bildschirm müssen **identisch** sein. Das ist der wichtigste Test für Timing und Input.
- **Bildvergleich:** Screenshots an festen Frames (Software-Renderer, 1×) gegen den Referenz-Emulator vergleichen. Kleine Abweichungen tolerieren, große Unterschiede melden.
- **Rauchtest** `tools/smoke_test.sh`: Läuft in den Konstellationen „nur Spiel 1“, „nur Spiel 2“ und „beide“. Bootet jedes vorhandene Spiel, spielt ein Replay ab, prüft auf Absturz bzw. Interpreter-Fallback. Läuft vor jedem Commit, der Runtime oder Generierung betrifft.
- **Hämmer-Test:** Synthetischer Input mit 15–20 Drücken pro Sekunde, auch mehrere Drücke pro Frame. Gezählte Drücke im Spiel = gesendete Drücke.
- **CI ohne Spieldaten:** Im öffentlichen CI nur Launcher, Setup, Shader und Runtime-Unit-Tests bauen. Alles mit Spielcode läuft ausschließlich lokal.
- Replays und Referenz-Screenshots enthalten keine Spieldaten im engeren Sinn, trotzdem nicht öffentlich einchecken (Screenshots zeigen Spielgrafik). Ablage lokal in `testdata/` (in `.gitignore`).

## 8. Offene Entscheidungen
Nicht eigenmächtig entscheiden, sondern mit Vorschlag nachfragen und in `docs/DECISIONS.md` festhalten:

| Frage | Optionen | Wann |
|-------|----------|------|
| Monorepo oder Einzel-Repos | Monorepo (Ziel) / zwei Repos + Collection | Phase 0/2 – Vorschlag liegt vor |
| Erster Desktop-Weg | separate EXEs / gleich Module (Runtime-Patch) | entschieden: separate EXEs |
| Launcher-UI | recomp-ui erweitern / eigenes SDL3+Dear-ImGui-Menü | entschieden: beides (siehe DECISIONS.md) |
| Android-Renderer | OpenGL ES 3.2 / Vulkan | Phase 6c |
| Windows-Build | MinGW-Cross von Linux / MSVC in VM bzw. CI | Phase 6b |
| PAL-Timing | 50 Hz beibehalten / 60-Hz-Option | Phase 4 |
| Toolchain im Setup | mitliefern / beim Setup herunterladen | Phase 9 |

## 9. Nächster konkreter Schritt
**Phase 0:** erledigt (2026-12-06), Ergebnis in `docs/NOTES.md`. Wartet auf OK.
**Danach Phase 1:** Repo + `.gitignore` anlegen, psxrecomp-Submodule pinnen, Framework bauen, DragonBallGTFinalBout als Referenz (falls Disc vorhanden, sonst BIOS-Runtime), Disc-Hashes beider Images in `DISC.md`.
