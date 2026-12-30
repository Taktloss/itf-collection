# DECISIONS – Entscheidungen

Format: Datum · Entscheidung · Grund. Offene Punkte stehen unten als Vorschlag, bis sie bestätigt sind.

## Getroffen

Beide Vorschläge aus Phase 0 am 2026-12-06 bestätigt.

### 2026-12-30 · Bestzeiten: im Spiel mitlesen, Textdatei je Spiel
- **Entscheidung (Nutzer):** Neue Rekorde werden automatisch gemerkt und auf der Seite „Bestzeiten“ im Hauptmenü gezeigt (Phase 10, Phase 9 ist abgenommen).
- **Weg:** Das eingebaute Mod-Plugin `itf.records` liest alle 25 Bilder die Rekordtabelle im Spielspeicher, nur lesend. Verworfen: Memory Cards auslesen, denn ohne Speichern gingen Rekorde verloren.
- **Datei:** `bestzeiten.txt` neben der EXE (Android: Datenordner des Spiels), zugleich lesbar und Quelle für das Menü. Eine je Spiel, damit jedes allein funktioniert. Sie gehört dem Nutzer (`USER_PATHS`) und zieht beim Übernehmen einer alten Installation mit um.
- **Was zählt:** nur, was die Vorgabe des Spiels und den gemerkten Wert schlägt. Vorgaben (KONAMI) und Computergegner (COM1 bis COM4) nie. Eine halb geladene Tabelle wird ganz verworfen, und erst zwei gleiche Lesungen nacheinander gelten.
- **Offen:** Anzeige auf der Android-Startseite. Die Datei entsteht dort schon.

### 2026-12-29 · Seite „Android-App“ im Hauptmenü
- **Entscheidung (Nutzer):** Die APK entsteht auf einer eigenen Seite im Hauptmenü (nur Linux) statt in einem Ablauf mit drei Seiten im alten Stil. Ersetzt den Ablauf aus „Android-APK aus dem PC-Setup“ (2026-12-09); Werkzeuge, Schlüssel und Bauweg bleiben.
- **Spiele:** alle, die das Hauptmenü zeigt, mit ihrer bekannten Disc. Vorher zählten nur Spiele aus `play/games`, bei Bauten aus dem Repo blieb der Knopf grau. Der Launcher übergibt die Discs an `itf_android.py build --itf1996 … --itf2000 …`; ohne Angabe (`--setup-android`) gilt weiter `play/games`.
- **Aufs Gerät:** „In den Ordner Download kopieren“ (`adb push`, danach Größe verglichen) neben „Direkt installieren“. Grund: Xiaomi sperrt die Installation per USB; die Sperre wird nicht umgangen.
- **Während des Bauens** darf man die Seite verlassen, aber kein Spiel und keinen Assistenten starten (das Spiel blockiert das Launcher-Fenster, der Assistent baut in dieselben Ordner).
- **Kerne:** ohne `--jobs` ein Compiler je 1,5 GB freiem Speicher, höchstens einer je Kern. Grund: Am 2026-12-29 lief bei einem Bau mit allen Kernen der Speicher voll.
- **Eigenes Fenster** nur noch für Download und Google-Lizenz, weil der Text lesbar und scrollbar sein muss.

### 2026-12-29 · Spielmenü (F10) im Look des Hauptmenüs
- **Entscheidung (Nutzer):** Auch das Menü im Spiel soll nicht mehr nach dem alten psxrecomp-Menü aussehen.
- **Umsetzung:** eigener Anbieter `shared/menu/itf_game_menu.cpp` für die vorgesehene Schnittstelle `psx_menu_set_provider` (psx_menu_host.h). Er zeichnet mit demselben Code wie der Launcher (`shared/menu/menu.*`). psxrecomp und recomp-ui bleiben unverändert.
- **Verhalten:** Weiter, Einstellungen (Bild & Ton, Tasten), Neu starten, Spiel beenden (zurück ins Hauptmenü); die letzten beiden fragen nach. Nach dem Schließen bleibt das Spiel stehen, bis alle Tasten losgelassen sind. „Ruhige 3D-Grafik“ und „Fernseher“ wirken erst nach einem Neustart; anders als das alte Menü startet dieses nicht von selbst neu, damit kein Spielstand verloren geht.
- **Weggelassen:** Renderer, Render-Threads, Controller-Port und Disc neu einlegen (technisch; das alte Startfenster bleibt).
- **Android:** behält das recomp-ui-Menü mit großen Touch-Zeilen (`itf_game_menu_android.c`).

### 2026-12-29 · Eigenes Hauptmenü statt des psxrecomp-Startfensters
- **Entscheidung (Nutzer):** Der Desktop-Launcher bekommt ein eigenes Hauptmenü wie die anderen Projekte des Nutzers (MadWorld, Zack & Wiki, Bazooka Sue, Höhlenwelt-Saga), im Look des Spiels. Es ersetzt das alte Startfenster von recomp-ui; dort wird alles gesteuert.
- **Umsetzung:** Startseite und fünf Reiter (Bild & Ton, Steuerung, Tasten, Texturen, Spiele), bedienbar mit Maus, Tastatur und Gamepad. Zeichnen und Bedienung in `shared/menu/menu.*` (kennt keine Spiele), Werte in `menu_settings.*`, Aufbau in `launcher/src/main.cpp`. Spiele starten aus dem Menü mit `--no-launcher`; fehlt die Disc, erscheint das alte Fenster und fragt danach. `--autostart` ist unverändert.
- **Folge:** psxrecomp und recomp-ui bleiben unverändert. Seltenes (Memory Cards, andere Disc, weitere Mods, Online-Spiel) steht weiter im alten Fenster, erreichbar unter „Spiele“ → „Alte Einstellungen“; dort werden auch Gamepad-Tasten belegt. Die Android-Startseite sieht noch aus wie vorher.
- **Spieler 1:** Ohne Eintrag nähme ein Release-Build nur die Tastatur. Beim Start aus dem Menü wird deshalb „automatisch“ gespeichert.
- **Verworfen:** Code aus Zack & Wiki übernehmen (GPL, dieses Projekt ist MIT); das recomp-ui-Fenster umgestalten (Submodul-Änderung).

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

### 2026-12-06 · Android: eine APK, ein Prozess pro Spiel
- **Entscheidung:** Eine APK für die Collection. Eine kleine Java-Startseite listet die Spiele, jedes Spiel ist eine eigene SDL-Activity in einem eigenen Prozess (`android:process`) und lädt seine eigene Bibliothek (`lib<spiel>.so`). Spiele ohne Disc sind ausgegraut. Zunächst nur ITF 1.
- **Grund:** Entspricht den getrennten EXEs am Desktop: Die Runtime hält globalen Zustand für genau ein Spiel pro Prozess, und beide Spiele hätten kollidierende Symbole (`func_8001xxxx`). Jedes Spiel funktioniert allein.
- **Verworfen:** eine APK nur für ITF 1 ohne Startseite (die Hülle käme dann erst in Phase 7b).

### 2026-12-06 · Android: erst Software-Renderer, dann GLES-Port
- **Entscheidung:** Erster Android-Meilenstein mit dem Software-Renderer (Ausgabe über `SDL_Renderer`, 1×, originalgetreu). Danach wird der OpenGL-Renderer per `#ifdef` auf GLES 3 umgestellt, als Runtime-Änderung, der Desktop bleibt unverändert.
- **Grund:** Der Software-Renderer läuft ohne Port. Der GL-Renderer ist Desktop-GL 3.3 (23 Shader in GLSL 330, `GL_BGRA`, `glMapBuffer`, `glGetTexImage`) und läuft so nicht unter GLES.
- **Verworfen:** Vulkan als zweiter Schritt (upstream experimentell, HD-Texturen und Post-Shader nur unter OpenGL); nur Software (kein 2×/4× und keine Phase-8-Verbesserungen auf Android).

### 2026-12-06 · Android: APK ohne Gradle
- **Entscheidung:** `tools/android/build_apk.sh` baut das APK direkt mit den SDK-Werkzeugen: javac (`--release 17`), d8, aapt2, zipalign `-P 16` und apksigner. `tools/build_all.sh --platform android` ruft es auf. Signiert wird ohne Vorgabe mit dem Debug-Schlüssel, sonst mit `ITF_ANDROID_KEYSTORE` und `ITF_ANDROID_KEY_ALIAS`.
- **Grund:** Offline fehlten im Gradle-Cache Teile des Android-Gradle-Plugins (AGP 8.13.1 ohne Kotlin 2.2.0, AGP 8.11.1 nur mit POMs). Ohne Netz baut Gradle nicht. Das Projekt hat außer dem Manifest keine Ressourcen, die vier Werkzeuge reichen.
- **Verworfen:** Gradle mit Download der Plugins (Netzzugriff bei jedem frischen Build, langsamer, mehr bewegliche Teile).

### 2026-12-06 · Feste Rundung im GL-Shader, Gerätetests mit Toleranz
- **Entscheidung 1:** Der OpenGL-Renderer rundet Farben nicht geditherter Primitive selbst, und zwar Werte genau auf x,5 ab (`PSX_GL_QUANTIZE_UNDITHERED`, Standard jetzt 3, `=0` stellt die GPU-eigene Rundung wieder her). Die Referenzen des Rauchtests sind neu aufgenommen; dabei änderte sich nur Bild 4300 (783 Pixel um ±1) in allen vier Läufen.
- **Grund:** Ohne feste Rundung entschied die GPU. Die Radeon rundet meist ab, Adreno 650 und llvmpipe auf. Auf der Ergebnistafel von ITF wurde daraus eine ganze 5-Bit-Stufe auf der ganzen Fläche. Mit fester Abrundung ist die Tafel auf dem Xiaomi Pad 6 identisch zur Radeon. Abrunden liegt am nächsten an der bisherigen Referenz.
- **Entscheidung 2:** `tools/android/device_test.sh` vergleicht nicht mehr über SHA-256-Summen, sondern Bild für Bild mit Toleranz (`tools/android/compare_frames.py`): höchstens 400 abweichende Pixel je Bild, davon höchstens 32 mit mehr als ±1. Der Ton muss bitgleich sein. Der Gerätetest läuft ohne weiche Skalierung (`tests/settings-nearest.toml`) und nimmt dazu eine eigene Desktop-Referenz mit Bildern auf (`testdata/itf1996/device-<test>-<renderer>/`). Der Desktop-Rauchtest bleibt exakt.
- **Grund:** Kantenpixel und Interpolation rastert jede GPU anders (gemessen: rund 110 Pixel im ganzen Lauf, auch llvmpipe weicht von der Radeon ab). Der bilineare Ausgabefilter rundet ebenfalls je GPU anders. Ein exakter Vergleich zwischen GPUs würde nie grün.
- **Offen:** Welche Rundung die echte PS1 auf der Ergebnistafel zeigt (`(texel*col)>>7` würde die Tafel deutlich dunkler machen). Ein DuckStation-Vergleich steht aus.
- **Verworfen:** Bilinearfilter im Shader selbst rechnen (ändert die Referenz, löst die Kantenpixel nicht); Abweichungen ungeklärt hinnehmen.

### 2026-12-06 · Touch-Steuerung: einstellbares Layout, Editor auf der Startseite
- **Entscheidung:** Virtuelle Tasten für Spieler 1 als Projektcode unter `shared/input/` (eingebautes Mod-Plugin): Eingabe über `psx_mod_set_controller_source`, Zeichnen über den HUD-Hook `psx_host_set_hud_draw_cb`. Keine Änderung an der psxrecomp-Runtime. Standard-Layout: große □ unten links, große ○ unten rechts (Hämmern mit beiden Daumen), darüber × und △, kleines Steuerkreuz am linken Rand, Start oben mittig. Jede Taste ist verschiebbar, skalierbar und ausblendbar, dazu Deckkraft und Sichtbarkeit (automatisch / immer / aus). Eingestellt wird in einem Editor auf der Android-Startseite („Touch-Steuerung anpassen“); er speichert eine Layout-Datei, die das Spiel beim Start liest. Automatisch heißt: sichtbar ab der ersten Berührung, ausgeblendet, sobald Gamepad oder Tastatur benutzt werden. Im Capture-Modus wird nichts gezeichnet.
- **Grund:** Der Nutzer will die Tasten selbst platzieren können. Ein Editor in normaler Android-Oberfläche macht Ziehen und Skalieren einfach und hält das Spiel unberührt. Die Mod-API reicht für Eingabe und Overlay, die Pulsdehnung greift automatisch.
- **Verworfen:** Editor im laufenden Spiel (schöner zum Ausrichten, aber Ziehen/Skalieren im eigenen GL-Overlay deutlich aufwendiger); Touch in der Runtime selbst (größerer Eingriff ins Submodul); feste Layouts ohne Einstellung.

### 2026-12-07 · Sprungtabellen mit belegtem Delay-Slot: Erkennung in psxrecomp verallgemeinert
- **Entscheidung:** Die switch-Erkennung von psxrecomp akzeptiert zusätzlich `sltiu; beq; <Delay-Befehl>; lui; addiu; sll` (Delay-Befehl ohne Sprung, schreibt weder Index, Guard noch Basis). Geändert in `recompiler/src/function_analysis.cpp` und `tools/compile_overlays.py`, die gleichlaufen müssen; Tests in beiden. Committet auf unserem psxrecomp-Branch, im Collection-Repo getrennt als Submodul-Hebung.
- **Grund:** In den ITF-2-Modulen SBOARD, JAVELIN und LONGJUMP blieben fünf Tabellen unaufgelöst, 7 Fallziele liefen im Interpreter. Die verallgemeinerte Erkennung behebt die Ursache für alle Spiele und Module, auch für Tabellen, die im Testlauf nicht erreicht wurden.
- **Verworfen:** Die 7 Adressen als `dispatch_entries` ins AOT-Profil von ITF 2 eintragen (behandelt nur das Symptom, andere Tabellen derselben Form bleiben unerkannt).

### 2026-12-07 · ITF 2: Pad-Modus wählbar lassen
- **Entscheidung:** `games/itf2000/game.toml` bekommt kein `lock_mode`. Im Launcher bleibt die Auswahl zwischen Analog und D-Pad sichtbar. Voreinstellung bleibt `default_mode = "digital"` (von ITF 1 übernommen).
- **Grund:** ITF 2 läuft in beiden Modi. Im Analogmodus wertet es nur den linken Stick aus, und zwar als Steuerkreuz in den Menüs; kein Event liest Stick-Werte (docs/NOTES.md, „Eingabearten ITF 2“). Anders als bei ITF 1 gibt es also keinen Grund, einen Modus zu erzwingen. Der Nutzer will die Wahl den Spielern lassen.
- **Nachtrag 2026-12-07:** Die Vibration läuft auch im digitalen Modus (docs/NOTES.md, „Vibration ITF 2“). Die Voreinstellung bleibt `"digital"`.
- **Verworfen:** `lock_mode = true` mit `"analog"` (DualShock fest), `lock_mode = true` mit `"digital"` wie bei ITF 1.

### 2026-12-07 · GL-Renderer: 5 Bit in VRAM und Anzeige
- **Entscheidung:** Der OpenGL-Renderer schneidet nicht geditherte Farben auf 5 Bit ab (`PSX_GL_QUANTIZE_UNDITHERED` Standard 1 statt 3) und zeigt die 15-Bit-VRAM-Fläche nur mit ihren 5 Bit pro Kanal an (Rundung je Texel vor dem Ausgabefilter). Gilt bei eingeschaltetem Dithering; ohne Dithering bleibt Echtfarbe. Ersetzt Entscheidung 1 vom 2026-12-06 (Abrundung auf 8-Bit-Schritte).
- **Grund:** Halbtransparente Flächen mischten 8-Bit-Zwischenwerte, die jede GPU anders rundet (ITF 2 auf dem Pad: 8 Bilder außerhalb der Toleranz). Die PS1 speichert und zeigt 5 Bit; mit beidem rechnen Radeon, llvmpipe und Adreno bis auf Interpolations- und Kantenpixel gleich. Nur eins von beiden reichte nicht (gemessen).
- **Folge:** Rauchtest- und Gerätetest-Referenzen neu. Die Ergebnistafel von ITF 1 wird dunkler (Phase 6c); Vergleich mit DuckStation steht aus.
- **Verworfen:** nur Anzeige runden (1 222 statt 186 Pixel Rest), nur VRAM (Mischfaktor 128/255 hinterlässt sichtbare 8-Bit-Reste), größere Toleranz.

### 2026-12-07 · Gerätetest: bis zu 64 Pixel mit mehr als ±1 je Bild
- **Entscheidung:** `tools/android/compare_frames.py` erlaubt je Bild höchstens 64 statt 32 Pixel mit mehr als ±1 (weiter höchstens 400 abweichende Pixel insgesamt, Ton bitgleich).
- **Grund:** Nach der 5-Bit-Rundung bleiben nur Kanten- und Interpolationspixel. Beim einzoomenden „100m“ in ITF 2 sind es 58 bzw. 55 Pixel (±8) in zwei Bildern, auf Pad und llvmpipe identisch. Beheben ließe sich das nur mit eigener Ganzzahl-Interpolation im Shader.
- **Verworfen:** Primitiv weiter untersuchen (dritter Ansatz, großer Umbau für 2 Bilder).

### 2026-12-08 · Gemeinsame Einstellungen über den Launcher
- **Entscheidung:** Der Launcher gleicht die Einstellungen ab, die Runtime bleibt unverändert. Er hält eine gemeinsame Fassung in `config/` (Desktop: neben dem Launcher, beim AppImage neben den Spielordnern; Android: `files/config/`). Vor jedem Start übernimmt das Spiel daraus `input.ini`, `keybinds.ini` sowie in `settings.toml` die Abschnitte `[video]`, `[audio]`, `[hotkeys]` und `[controller]`. Nach dem Spiel wandern dieselben Teile zurück nach `config/`. Pro Spiel bleiben `multitap`, `multitap_analog`, `multitap_port`, `p1_mode` bis `p5_mode` und alle übrigen Abschnitte (Disc, BIOS, Memory Cards, `[runtime]`). Desktop: `launcher/src/shared_settings.cpp`. Android: `SharedSettings.java` mit denselben Regeln; mangels verlässlichem Prozessende holt dort der nächste Start die Änderungen aus dem zuletzt geänderten Spielordner ab.
- **Grund:** PLAN verlangt gemeinsame Controller-, Grafik- und Mash-Assist-Einstellungen (`pulse_stretch` steht unter `[controller]`). Die Runtime liest sie nur aus dem EXE-Ordner. Der Abgleich im Launcher kommt ohne Submodul-Änderung aus. ITF 2 braucht `multitap = false`, und der Pad-Modus ist pro Spiel wählbar.
- **Verworfen:** Schichtung gemeinsam/spieleigen in der Runtime (sauberer, ändert aber psxrecomp); getrennte Einstellungen.

### 2026-12-08 · Phase 8: Grafikoptionen im recomp-ui-Menü, gemeinsam, ohne Vulkan
- **Entscheidung 1 – Ort:** Die Grafikoptionen kommen ins große recomp-ui-Spielmenü, das dafür auch für Spiele mit einer Disc (ITF) freigeschaltet wird. Es bringt Grafik- und Anzeigeseiten mit Live-Umschaltung mit; FSR 1, CAS und Presets kommen als Einträge dazu. Touch im Menü muss dort neu angebunden werden. Ändert die Submodule psxrecomp bzw. recomp-ui.
- **Entscheidung 2 – Geltung:** Grafik bleibt für beide Spiele gemeinsam (`[video]` im Abgleich aus Phase 7b). Kein Überschreiben pro Spiel.
- **Entscheidung 3 – Vulkan:** Phase 8 gilt für OpenGL und GLES. Der Vulkan-Renderer hat keine Post-Effekte; er bleibt wählbar, aber ohne FSR/CAS. Das Fertig-Kriterium „Vulkan, OpenGL und GLES liefern dasselbe Bild“ gilt nur für OpenGL und GLES.
- **Grund:** Das recomp-ui-Menü erfüllt das Kriterium „ohne Neustart umschaltbar“ schon für die meisten Optionen. Zwei sehr ähnliche Spiele brauchen keine getrennten Looks. Eine Post-FX-Kette in Vulkan wäre ein großer Eingriff für einen Renderer, den die Collection nicht als Standard nutzt.
- **Verworfen:** Ersatzmenü der Runtime erweitern; Optionen nur im Collection-Launcher (nur mit Neustart); Grafik pro Spiel überschreibbar; Vulkan nachziehen oder ausblenden.

### 2026-12-08 · FSR 1 über einen neuen .pfx-Eingang `game`
- **Entscheidung:** Die Post-Shader-Kette von psxrecomp bekommt einen Eingang `game`: das gerenderte Bild in Renderauflösung (nativ × interne Auflösung), vor dem Skalieren aufs Fenster. FSR 1 läuft als `.pfx`: EASU skaliert von `game` hoch, RCAS schärft danach. Änderung in psxrecomp mit eigenem Test.
- **Grund:** EASU auf dem schon skalierten Fensterbild wirkt kaum. Der Nutzen von FSR liegt darin, intern niedrig zu rendern (Tablet) und hochwertig hochzuskalieren.
- **Verworfen:** FSR nur auf das fertige Bild (im Kern nur Schärfen); FSR weglassen.

### 2026-12-08 · FSR und Schärfen als eingebaute Presets in psxrecomp
- **Entscheidung:** FSR 1 (EASU und RCAS) und „Schärfen“ (nur RCAS) sind eingebaute Presets in psxrecomp (`postfx_chain.c`), wie Bloom und FXAA. `[video] post_shader = "builtin:fsr"` bzw. `"builtin:sharpen"` wählt sie. Im Spielmenü gibt es dafür die Zeile „Upscaling“ (Off, FSR 1, Sharpen); sie wirkt sofort. Der AMD-MIT-Hinweis steht im Quelltext.
- **Grund:** Es gibt keine Dateien zu verteilen, Android funktioniert sofort, und die Menüwerte sind feste Namen statt Pfade.
- **Verworfen:** `.pfx`-Dateien im Spielordner und im APK, auf die das Menü per Pfad verweist.

### 2026-12-08 · Grafik-Presets aus einer gemeinsamen Datei
- **Entscheidung:** Vier Presets (Original, Scharf, Handy, Retro) stehen in `shared/graphics_presets.toml`. Das ist die einzige Quelle für drei Stellen: die Menüzeile „Preset“ im Spiel (psxrecomp liest die Datei neben der EXE), die Auswahl „Grafik“ im Desktop-Launcher und die Schaltfläche „Grafik“ auf der Android-Startseite. Ein Preset schreibt nur seine `[video]`-Werte; danach lässt sich jede Zeile einzeln ändern, dann heißt es „Eigene“ bzw. „Custom“. Auf Android ist beim ersten Start „Handy“ gesetzt. Inhalte:
  - Original: 1x, PGXP aus, kein AA, Dithering wie Konsole, kein Upscaling, kein CRT.
  - Scharf: 4x, PGXP an, FXAA, Schärfen.
  - Handy: 2x, PGXP an, Schärfen, kein AA. (Zuerst FSR 1; auf dem Tablet zu langsam, siehe Eintrag unten.)
  - Retro: 1x, CRT-Filter mit Scanlines, Dithering wie Konsole.
- **Grund:** Eine Datei hält Launcher, Android und Spiel gleich. Das Menü-ABI bekommt nur die Namen (`preset_count`, `preset_label`), keine Werte.
- **Verworfen:** Presets fest im Code von psxrecomp, im Launcher und in Java (dreimal pflegen); Presets nur im Launcher.

### 2026-12-08 · Preset „Handy“ mit Schärfen statt FSR 1
- **Entscheidung:** „Handy“ nutzt `builtin:sharpen` statt `builtin:fsr`. FSR bleibt im Spielmenü wählbar.
- **Grund:** Auf dem Xiaomi Pad 6 (Adreno 650, 2880×1800) läuft ITF 2 mit 2x und FSR dauerhaft nur mit 40 fps (0,80x), der Ton reißt dadurch ab. Mit 2x und Schärfen sind es 50 fps (1,00x). Teuer ist der EASU-Pass von FSR in voller Bildschirmauflösung.
- **Verworfen:** FSR mit gedeckelter Ausgabeauflösung (psxrecomp-Änderung, Ergebnis ungewiss); „Handy“ nur mit 1x.

### 2026-12-08 · FSR 1 in Qualitätsstufen
- **Entscheidung:** psxrecomp bekommt die eingebauten Ketten `builtin:fsr_balanced` und `builtin:fsr_performance`. EASU und RCAS rechnen dort nur auf 75 % bzw. 50 % des Spielbereichs, ein Kopier-Pass streckt das Ergebnis bilinear aufs Fenster. Die Stufen stehen als weitere Werte in der Spielmenüzeile „Upscaling“: Off, FSR 1, FSR 1 Balanced, FSR 1 Performance, Sharpen.
- **Grund:** Wunsch des Nutzers, FSR einstellbarer zu machen, damit es auf dem Tablet wieder flüssig läuft (Kosten von EASU wachsen mit der Ausgabeauflösung).
- **Abweichung vom Vorschlag:** Vorgeschlagen war eine eigene Zeile „FSR-Qualität“. Als Werte in „Upscaling“ braucht es keinen neuen Menüschlüssel, keinen neuen Einstellungsschlüssel und keine Änderung an Presets oder Launcher; `post_shader` bleibt der einzige Schalter.
- **Verworfen:** Eigener Schärfe-Regler (vom Nutzer nicht gewählt).

### 2026-12-08 · Widescreen als experimentelles Mod, zuerst ITF 1
- **Entscheidung:** Widescreen kommt als Plugin `itf.widescreen` in einem vorinstallierten Mod-Paket, Kanal `experimental`, standardmäßig aus. Eingeschaltet wird es in der Mods-Liste des Launchers und wirkt ab dem nächsten Spielstart. Zuerst nur ITF 1, jedes Event wird per Aufnahme geprüft. ITF 2 folgt erst, wenn ITF 1 gut aussieht.
- **Grund:** psxrecomp lässt Widescreen nur über ein vertrauenswürdiges Plugin pro Spiel zu (`psx_mod_set_fixed_display_aspect`); die Runtime klemmt andere Wege auf 4:3. Die Rand-Anpassungen (`[widescreen.cull]`) sind pro Spiel zu prüfen.
- **Verworfen:** Beide Spiele zugleich (doppelte Prüfarbeit, bevor klar ist, ob es taugt); eigene Zeile im Spielmenü (mehr Arbeit in Runtime und recomp-ui, wirkt ohnehin erst nach Neustart).

### 2026-12-08 · Widescreen: Seitenverhältnis als Option im Mod
- **Entscheidung:** Das Widescreen-Feature bekommt die Auswahl „Seitenverhältnis“: 16:9 (Standard), 16:10 und Automatisch (folgt dem Fenster bzw. Bildschirm, höchstens 16:9). Sie steht in der Mods-Liste und gilt ab dem nächsten Spielstart.
- **Grund:** 16:10-Bildschirme (u. a. das Testtablet) sollen ohne Ränder laufen. Die Automatik deckt beliebige Fenster ab, die festen Werte bleiben für reproduzierbare Darstellung.
- **Verworfen:** nur 16:9/16:10 ohne Automatik; immer automatisch ohne Auswahl.

### 2026-12-09 · Setup-Assistent: Werkzeuge vor Discs
- **Entscheidung (Nutzer):** Reihenfolge Willkommen → Werkzeuge → Discs → Bauen → Fertig (vorher Discs vor Werkzeugen).
- **Grund:** Die Disc-Prüfung (`verify-disc`) braucht Python, das unter Windows erst der Werkzeugschritt lädt. So sieht man beim Wählen der Disc sofort „erkannt“ oder „falsches Spiel“.
- **Verworfen:** Reihenfolge behalten und ohne Python „wird nach dem Werkzeugschritt geprüft“ anzeigen (eine falsche Disc fiele erst kurz vor dem Bauen auf).
- **Folge:** Die Platzprüfung mit der Zahl der Spiele steht auf der Disc-Seite; „Neu bauen“ öffnet auf der Werkzeugseite.

### 2026-12-09 · Projektordner nur mit ASCII-Zeichen
- **Entscheidung (Nutzer, bestätigt nach der Abschlussprüfung):** Setup-Assistent und `--setup` lehnen einen Projektordner mit Umlauten oder anderen Nicht-ASCII-Zeichen ab und bitten um einen Ordner nur mit A-Z, 0-9 und Leerzeichen. Leerzeichen und `&` gehen.
- **Grund:** psxrecomp liest die Liste der erzeugten Quellen in `runtime/check_generated_sources.cmake` mit `file(STRINGS)`, das an Nicht-ASCII-Zeichen trennt; der Build bricht dann mit „Recompiled game code is MISSING“ ab (NOTES Phase 9). psxrecomp bleibt unverändert (CLAUDE.md), der Entwurf hatte „Umlaute müssen gehen“ verlangt.
- **Verworfen:** Build über einen ASCII-Link auf den Ordner (unter Windows Junction an fremdem Ort, Aufräumen, verwirrende Pfade im Log); Fix im Submodul ohne Rückfrage.
- **Folge:** Behebt psxrecomp das (`file(STRINGS … ENCODING UTF-8)`), kann die Prüfung `RootCheck::non_ascii` fallen. Disc-Pfade sind davon nicht betroffen.

### 2026-12-09 · Setup-Assistent im Collection-Launcher
- **Entscheidung (Nutzer):** Der Setup-Assistent aus Phase 9 ist Teil des Collection-Launchers. Ohne gebaute Spiele zeigt die Startseite den Assistenten, sonst gibt es „Spiel hinzufügen / neu bauen“. Für Skripte gibt es `itf-collection --setup …` ohne Oberfläche.
- **Grund:** Ein Programm statt zwei; der Launcher enthält keinen Spielcode und lässt sich veröffentlichen. Der eingebaute Assistent von psxrecomp (`ENABLE_SETUP_WIZARD`) arbeitet je Spiel, kennt die Collection nicht und baut nur mit Clang (fmt-Problem, NOTES Phase 2).
- **Verworfen:** eigenes Programm `itf-setup` (doppelter UI-Code), psxrecomp-Assistent je Spiel (kein Collection-Ablauf).

### 2026-12-09 · Build-Weg in Python
- **Entscheidung (Nutzer):** `tools/build_all.py` wird der einzige Build-Weg auf allen Plattformen. `tools/build_all.sh` bleibt als dünne Hülle mit denselben Optionen. Der Assistent ruft das Python-Skript auf.
- **Grund:** Auf einem frischen Windows-PC gibt es kein Bash; Python braucht psxrecomp für den Codegen ohnehin.
- **Verworfen:** Bash für Windows mitliefern (busybox-w32/MSYS2: weitere Abhängigkeit), Build-Schritte im Assistenten selbst (zweiter Build-Weg).
- **Folge:** CLAUDE.md nennt `tools/build_all.py` als einzigen Build-Weg, sobald es da ist.

### 2026-12-12 · Projektlizenz MIT
- **Entscheidung (Nutzer):** Der eigene Code des Repositorys (Launcher, Werkzeuge, Spielkonfiguration, Doku) steht unter MIT (`LICENSE`). Die Submodule behalten ihre Lizenzen (psxrecomp PolyForm Noncommercial 1.0.0, recomp-ui MIT).
- **Grund:** kurz und frei, passt zu recomp-ui, Dear ImGui und OpenBIOS. Die Einschränkung auf nicht-kommerzielle Nutzung der gebauten Spiele kommt ohnehin über psxrecomp.
- **Verworfen:** PolyForm Noncommercial auch für den eigenen Code (keine Open-Source-Lizenz im engeren Sinn); GPL-3.0 (verträgt sich beim Verteilen von Builds nicht sauber mit psxrecomp).

### 2026-12-09 · Android-APK aus dem PC-Setup
- **Entscheidung (Nutzer):** Die APK wird am PC gebaut (nur Linux), in einem eigenen Ablauf „Android-APK bauen...“ auf der Startseite und der Fertig-Seite des Assistenten. Der Assistent lädt die Android-Werkzeuge selbst. Aufs Handy kommt sie als Datei mit Anleitung, dazu ein Knopf „Per USB installieren“ (adb). Nur arm64-v8a, eigener Schlüssel `play/android/itf.keystore`, der bei jedem Bau bleibt (Updates ohne Neuinstallation). Teil 4 ist fertig, wenn die Setup-APK auf dem Xiaomi Pad 6 beide Spiele startet.
- **Grund:** Auf dem Handy fehlen Compiler und Leistung; alles Nötige liegt nach dem PC-Setup schon vor (Discs, Python, Build-Weg).
- **Verworfen:** Bauen auf dem Handy (spätere Phase, vorher Messtest auf dem Pixel); Werkzeuge nur prüfen und von Hand installieren lassen; nur Datei ohne USB-Knopf.

### 2026-12-09 · Android-Werkzeuge direkt statt sdkmanager
- **Entscheidung:** `tools/itf_android.py` lädt Plattform 36, build-tools 36.1.0, NDK r28c und platform-tools 37.0.3 als einzelne ZIPs von dl.google.com (862 MB) nach `.tools/android`, geprüft gegen SHA-1 aus Googles `repository2-3.xml` und eigene SHA-256. Vorher zeigt der Assistent den Text von `android-sdk-license` aus derselben Liste; angenommen wird er nur per Klick bzw. `--accept-android-license`, der Vermerk liegt in `.tools/android/licenses/`. Ein vollständiges vorhandenes SDK (`ANDROID_HOME` oder `~/Android/Sdk`) wird genutzt und nicht verändert.
- **Grund:** volle Kontrolle über Prüfsummen und Pfade, kein Download der cmdline-tools, kein Java nur für den sdkmanager (Java braucht erst der APK-Bau).
- **Verworfen:** sdkmanager (zusätzlicher Download, eigene Lizenzabfrage, Versionen nicht festgenagelt).

### 2026-12-09 · Startseite auch mit nur einem Spiel
- **Entscheidung (Nutzer):** Der Desktop-Launcher zeigt die Startseite auch, wenn nur ein Spiel installiert ist. Der Direktstart aus Phase 7b entfällt.
- **Grund:** Texturpaket-Import und Grafik-Preset liegen auf der Startseite; mit Direktstart wären sie für Spieler mit nur einer Disc nicht erreichbar. Android zeigte die Startseite schon immer.
- **Verworfen:** Direktstart behalten und den Import nur über die Ordnerauswahl im Spiel-Launcher anbieten (kein ZIP, Mod von Hand einschalten).
- **Folge:** `tools/collection_test.sh` prüft bei `only1`/`only2` die Startseite (Logzeile „Startseite: 1 Spiel“) und spielt dann per `--autostart`.

### 2026-12-08 · Texturpaket-Import auf den Startseiten
- **Entscheidung (Nutzer):** Import und Entfernen von Texturpaketen je Spiel auf der Collection-Startseite (Desktop) und der Android-Startseite, aus ZIP-Datei oder Ordner. Der Import schaltet „HD Texture Packs“ mit Ersatzbildern ein. psxrecomp und recomp-ui bleiben unverändert.
- **Umsetzung:** gleiche Regeln in C++ (`launcher/src/texture_pack_*`) und Java (`TexturePackImport.java`), je mit Test. ZIP am Desktop mit eigenem kleinem Leser und **zlib** (ohnehin Abhängigkeit der Spiel-Builds); der zuerst geplante Inflate aus `stb_image.h` lehnt gültige Deflate-Daten ab. Unter Android `java.util.zip`.
- **Verworfen:** Import im Spielmenü (Dateiauswahl in recomp-ui nötig, Änderungen an zwei Submodulen); nur Android; miniz (Download, unnötig neben zlib).
- **Nachtrag 2026-12-09:** Die Startseite erscheint am Desktop jetzt auch mit nur einem Spiel (eigene Entscheidung unten), der Import ist also immer erreichbar.

### 2026-12-08 · Bildinterpolation zurückgestellt
- **Entscheidung (Nutzer):** Keine Interpolation in Phase 8. Beide Spiele bleiben bei ihren originalen 25 fps in der 3D-Szene (50 Hz Ausgabe, jedes Bild doppelt).
- **Grund:** psxrecomp bietet nur noch die Geometrie-Interpolation mit spielspezifischem Szenen-Lieferanten (Objekte, Posen, Eckpunkte, Kamera). Für ITF müssten dafür Modell- und Kameradaten beider Spiele in allen Events zurückentwickelt werden. Die Upstream-Schnittstelle ist noch im Umbau.
- **Verworfen:** eigene Bildüberblendung (Upstream bewusst entfernt, erzeugt Geisterbilder); Spiel schneller laufen lassen (ändert Spiellogik-Timing, verboten).
- **Später möglich:** Lieferant zuerst für ein Event (100 m, ITF 2), wenn die Upstream-Schnittstelle fertig ist.

### 2026-12-08 · Texturtausch über das psxrecomp-Mod „HD Texture Packs“
- **Entscheidung:** Der Texturtausch aus PLAN.md (8.4) nutzt das vorhandene psxrecomp-Mod `psx.enhancement.hd-textures` unverändert: Ordner `mods/texture-packs/<Spiel-ID>/` mit `dumps/` und `replacements/`, DuckStation-Format, Dump-Modus inklusive. Die Collection liefert keine Ersatztexturen mit. Vom Nutzer so gewählt.
- **Grund:** Funktioniert in beiden Spielen ohne eigenen Code, auch unter GLES auf Android; Pakete im DuckStation-Format sind austauschbar.
- **Verworfen:** eigener Ordner `textures/<serial>/` mit eigener Hash-Regel (doppelte Arbeit, nicht kompatibel zu vorhandenen Paketen).

### 2026-12-08 · Neuer psxrecomp-Schlüssel `frustum_half_width_sites`
- **Entscheidung:** psxrecomp bekommt den Cull-Schlüssel `[widescreen.cull] frustum_half_width_sites` (mit `frustum_half_width`). Er weitet die halbe Bildbreite `w` eines Sichtbarkeitstests vor der Projektion (`sll` mit `log2(w)`, `lui` mit `w²`) im breiten Modus auf `w + Rand`. ITF 2 nutzt ihn im Objekttest 0x8001B360 (Kanu-Kulisse). Eigener Commit im psxrecomp-Submodul. Vom Nutzer so gewählt („Kanu-Schlüssel bauen“).
- **Grund:** Die Ebenen werden genau so breit wie das Bild. Objekte am breiten Rand erscheinen, Objekte neben der Kamera bleiben verworfen.
- **Verworfen:** `[[widescreen.cull.keep]]` (Test seitlich ganz aus): Objekte neben der Kamera ragen falsch projiziert ins Bild. Die Lücke beim Kanu offen lassen.

### 2026-12-08 · Widescreen: ein Plugin für beide Spiele
- **Entscheidung:** ITF 2 bekommt dasselbe Paket `itf.enhancement.widescreen` (eigenes Manifest mit Ziel SLES-02448). Der Plugin-Quelltext `shared/video/itf_widescreen.c` wird je Spiel mit `ITF_WS_GAME=1996` bzw. `2000` gebaut; spielspezifische Haken (bei ITF 1 der Hintergrund-Haken) stehen hinter dieser Definition.
- **Grund:** Optionen und Verhalten sollen in beiden Spielen gleich sein, ohne doppelten Code. Jedes Modul enthält nur seinen eigenen Haken, kein Spiel setzt das andere voraus.
- **Verworfen:** zwei getrennte Quelldateien; Erkennung des Spiels zur Laufzeit.

### 2026-12-08 · Neuer psxrecomp-Schlüssel `clip_width_load_sites`
- **Entscheidung:** psxrecomp bekommt den Cull-Schlüssel `[widescreen.cull] clip_width_load_sites` (mit `clip_width`). Eine geladene volle, mittig liegende Bildbreite `W` wird im breiten Modus zu `W + 2·Rand`. ITF 1 nutzt ihn an den zwei Stellen, an denen die Modellzeichner die Breite 512 für die Unterteilung der Bahn laden. Die Änderung liegt als eigener Commit im psxrecomp-Submodul.
- **Grund:** Die Unterteilung prüft `Bildmitte ± Breite/2`. `clip_edge_x_load_sites` macht aus `W` nur `W + m` und kennt nur eine Breite (256 für die Tribünen). Den Spielwert 0x800DB284 selbst zu ändern hat im Test Nebenwirkungen gezeigt (weiße Läufer).
- **Verworfen:** Spielwert per Plugin überschreiben (Nebenwirkungen, wirkt auch dort, wo 4:3 gilt); `clip_edge` umdeuten (würde andere Spiele ändern).

