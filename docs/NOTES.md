# NOTES – Erkenntnisse

## Ist-Stand psxrecomp (Phase 0, 2026-12-06)

Geprüfter Stand: `RetroPortingToolKit/psxrecomp` @ `1a7366d` (2026-12-05), Shallow-Clone ohne Submodules.
Angesehene Spielprojekte: DragonBallGTFinalBoutRecomp (mstan), Wipeout-3-Special-Edition-Recomp (RetroPortingToolKit), MegaManX5Recomp (mstan, Altlayout).

### Kurzfazit: Was am Plan stimmt, was nicht

| Annahme im Plan | Ist-Stand | Folge |
|---|---|---|
| Funktionen heißen nach PS1-Adresse, Kollisionen zwischen zwei Spielen | **Stimmt.** `func_%08X` ohne Präfix (`recompiler/src/code_generator.cpp:237`), dazu feste Namen `psx_game_*`, `psx_overlay_static_*`. Nur BIOS-Code bekommt ein Präfix. Keine Option für Spiel-Präfixe. | Zwei Spiele in einer Binary geht nicht. Getrennte Module mit `-fvisibility=hidden` + `RTLD_LOCAL` bzw. getrennte EXEs. |
| Runtime hat globalen Zustand für ein Spiel | **Stimmt.** RAM, VRAM, SPU-RAM, Fiber-Scheduler, Overlay-Loader sind dateiweite `static`s, kein Kontext-Struct, kein vollständiger Teardown. Beenden per `std::exit(0)`. | Spielwechsel = Prozess-Neustart bleibt richtig. |
| Runtime lässt sich als Shared Library bauen | **Nein, nicht vorgesehen.** `psxrecomp_add_runtime_target` macht `add_executable(...)` mit allen Runtime-Quellen (`runtime/runtime.cmake:1748`). Kein SHARED/MODULE, kein PIC, keine Visibility. `main()` in `runtime/src/main.cpp:19450` (Datei > 24k Zeilen). | Modul-Build braucht eine Runtime-Änderung (CMake-Target + umbenannter Einstieg). Upstream-fähig halten. Auf Desktop zuerst Variante „separate EXE“. |
| Multitap fehlt in psxrecomp | **Falsch.** SCPH-1070 ist in `runtime/src/sio.c` emuliert (0x42-Bulk-Antwort, ein oder zwei Taps). Wipeout 3 nutzt es mit 4 Spielern. **Aber:** aktiv nur bei Build mit `PSX_MAX_PLAYERS >= 5` (`sio.c:220`). Keys: `game.toml [controller] multitap_port`, `multitap`, `multitap_analog`; `settings.toml [controller] multitap`. | Phase 5 implementiert keinen Multitap, sondern konfiguriert und verifiziert ihn gegen DuckStation. |
| Hämmern: Drücke gehen nicht verloren | **Offen.** Pad-Zustand wird einmal pro VBlank gelatcht (`sample_pad_into_sio`, mit `low_latency_input` zusätzlich kurz vor Present). Kein Flankenzähler. Ein Druck kürzer als ein Frame kann verloren gehen. Kein Turbo/Autofire. | Flankenzähler bleibt Eigenarbeit. Andockpunkt: Mod-Hook `psx_mod_set_pad_transform` (`runtime/src/mod_pad_transform.c:17`) oder direkt beim Sampling. |
| Renderer OpenGL / Vulkan (exp.) / Software | **Stimmt.** OpenGL 3.3 Core, alle GL-Shader `#version 330`. Vulkan-Shader `#version 450`, Vulkan nur mit `offer_vulkan`. | GLES-Port für Android ist echte Arbeit. |
| `[video] geometry_correction`, `perspective_texturing`, `supersampling` | Erste zwei existieren genau so (PGXP). `supersampling` ist Legacy, aktuell heißt es `supersample`. `docs/ENHANCEMENTS.md:705`: `geometry_correction` bleibt vorerst aus. | Plan korrigiert. |
| FSR, CAS, FXAA, CRT müssen selbst gebaut werden | **Teilweise schon da:** interne Auflösung 1×–32×, SSAA, FXAA (`fxaa`/`fxaa_hq`), Bloom, CRT-/Scanline-Filter, Texturfilter `nearest|bilinear|stable|xbr`, Dithering `on|fine|off`, HD-Texturen dump/replace (DuckStation-Format, nur GL), Widescreen-Hacks. **Fehlt:** FSR, CAS/Schärfen, SMAA, MSAA (bewusst abgelehnt). | Phase 8 schrumpft. FSR 1 und CAS als `.pfx`-Post-Shader (`[video] post_shader`, nur OpenGL, Mehrpass-GLSL-330). |
| 60-Hz-Option für PAL | **Gibt es nicht.** Pacing folgt GP1(08h). Nur Mod-API `psx_mod_set_native_vblank_rate`, und die beschleunigt die Spiellogik. | Bestätigt die CLAUDE.md-Regel: 50 Hz lassen. |
| Android nicht unterstützt | **Stimmt.** Kein `__ANDROID__`, keine NDK-Toolchain. Es gibt einen externen Experimentier-Branch `exp/android-runtime-douglas` (arm64 SDLActivity, AArch64-Fiber-Switch), nicht gemergt, ohne Geräteergebnis (`docs/ecosystem-watch.md:257-282`). | Branch in Phase 6c als Ausgangspunkt ansehen. |
| Reiner C-Code ohne x86-Abhängigkeiten | **Fast.** x86-Code nur mit Fallbacks (`mdec.c` SSE2/NEON/Skalar, `host_fp_environment.c`, `render_thread.c`). macOS Apple Silicon ist offizielle Plattform, arm64 kompiliert also. **Blocker Android:** Fibers per `ucontext` (`makecontext`/`swapcontext`, `runtime/src/psx_fiber.c`), das hat Bionic auf arm64 nicht. | Eigener AArch64-Kontextwechsel nötig (siehe externen Branch). |
| Overlays per Capture + AOT | **Stimmt.** Laufzeit-Kompilierung startet gcc oder gebündeltes TinyCC als Prozess und lädt per `dlopen` (`overlay_loader.c`), braucht Python (`tools/compile_overlays.py`). AOT-Profil `aot/overlays.json` enthält nur Hashes/Offsets/Adressen, **kein Code**, ist commitbar. Mit `"static_output": "generated/overlays_static.c"` werden Overlays fest eingelinkt. Prüfung: `PSX_OVERLAY_AUTOCOMPILE_OFF=1`. Fallback: Dirty-RAM-Interpreter (`dirty_ram_interp.c`, immer gelinkt). | Für Android: statische Overlays + Interpreter, kein Compiler zur Laufzeit. |
| Netplay | Rollback (GGPO-artig) Standard, Delay als Option, bis 8 Plätze, ab 3 Plätzen Multitap erzwungen. 2-Spieler-Rollback ist qualifiziert, N-Spieler noch nicht. Hängt an Submodules `lib/recomp-net`, `lib/retcomm-rbengine`. | Bleibt optional/spät. |
| BIOS | OpenBIOS (MIT) gebündelt und Standard, HLE-Bootskip an. SCPH-1001 als Backend gelinkt, Retail nur nötig bei nachgewiesener Inkompatibilität (`[runtime] openbios = false`). | Wie geplant. |
| Plattformen / Abhängigkeiten | Windows (MSVC/MinGW), macOS, Linux. CMake ≥ 3.20, Ninja, pkg-config, SDL3 ≥ 3.4 (sonst 3.4.10 automatisch geladen), Python 3, OpenGL, zlib/libchdr (geladen), C++20 für Recompiler. `tools/fetch_toolchain.sh --artifact linux-x64`. Vor dem ersten Runtime-Build muss das BIOS-Backend erzeugt werden (`tools/regen_bios.sh --config bios/OpenBIOS.toml`). | Phase 1 entsprechend. |

### Projekt-Setup (`tools/new_project_layout/setup_project.sh`)
- Echte Flags u. a.: `--name --disc (Pflicht) --dir --boot-exe --players --bios --yes --generate/--no-generate --enable-build/--no-build --create-github/--no-github --enable-/--no-recomp-ui|netplay|wizard|ci --psxrecomp-ref`.
- Erzeugt `CMakeLists.txt`, `game.toml`, `game_options.toml`, `codegen_setup.c/.h`, `.gitignore`, `symbols.toml`, `seeds/`, `mods/preloaded/packages/`, `assets/`, `launcher_assets/`, `scripts/`, führt `probe_disc.py` aus (Identität, Disc-Digests, `seeds/ghidra_funcs.txt`), macht `git submodule add … psxrecomp` **im Projekt-Root**, einen Initial-Commit und optional `gh repo create`.
- `game.toml`-Abschnitte: `[game]` (name, id, players, exe, disc, load_address, entry_pc, text_size, stack_base), `[recompiler]` (seeds, out_dir, strict), `[prepare_disc]` (known_sizes/md5/sha1), `[runtime]` (overlay_cache, openbios), `[video]`, `[controller]`, `[widescreen]`, `[netplay]`.
- **Monorepo:** nirgends dokumentiert. Aber `PSXRECOMP_ROOT` und `RECOMP_UI_ROOT` sind CMake-CACHE-Pfade, `psxrecomp_cli.py` findet das Framework über die eigene Lage. Nur CI-Helfer und das Scaffold-Skript nehmen fest `<root>/psxrecomp` an. Umgehbar per Symlink `games/itfXXXX/psxrecomp -> ../../psxrecomp` oder eigenes `tools/build_all.sh`. Scaffold daher in ein Temp-Verzeichnis laufen lassen und Ergebnis übernehmen (ohne dessen git-Schritte).
- **`generated/`:** Upstream-Template und `tools/ci/check_generated.sh` sehen `generated/` als committet an. Echte Titel (alle drei angesehenen) ignorieren es trotzdem. `docs/LOCAL_CODEGEN_SDK.md` beschreibt genau unseren Weg („Setup-Host“: EXE ohne Spielcode, Spieler generiert lokal). Unsere Regel bleibt.
- Upstream-`.gitignore`-Template ignoriert zusätzlich `/bios/ /isos/ /disc/ /prepared_disc/ /saves/ /.cache/` (`.cache/` enthält Disc-Bytes vom AOT!), `*.img *.mcd *.mcr SCPH*.BIN`, `/analysis/`, Root-`/*.json` außer `catalog_identity.json`, `disc_probe.json`, `.recomp.json`. Übernehmen.
- Referenz für Phase 1: **DragonBallGTFinalBoutRecomp** (aktuelles Layout, klein). Für Multitap, statische AOT-Overlays und CI: **Wipeout-3-Special-Edition-Recomp**. MegaManX5Recomp ist Altlayout, nicht kopieren.

### Lokale Disc-Images
- `~/dumps/International Track & Field (Europe)/…bin` (286 106 688 Byte) + `.cue`
- `~/dumps/International Track & Field 2 (Europe)/…bin` (549 450 720 Byte) + `.cue`
- Hashes und Serial von Teil 2 folgen in Phase 1.

## Phase 1 – Vorbereitung (2026-12-06)

### Umgebung
- CMake 4.3.0, Ninja 1.13.2, pkg-config 2.5.1, Python 3.14.8, GCC 16.2.1, Clang 22.1.8, SDL3 3.4.18 (System), Vulkan-Header vorhanden. `fetch_toolchain.sh` war nicht nötig.
- DuckStation als Flatpak (`org.duckstation.DuckStation`) installiert. Eigene BIOS-Dumps liegen dort (u. a. SCPH1001, SCPH-5502 PAL). Multitap ist in DuckStation derzeit **aus** (`MultitapMode = Disabled`).

### Discs
- Beide Images stimmen mit Redump überein (Details in `games/*/docs/DISC.md`). ITF 2 hat die Serial **SLES-02448**.
- ITF 2 packt fast alle Daten in einen Container `VX161_E.BIN` (31,6 MB). Overlays liegen dort vermutlich als Offsets, nicht als Dateien → für das AOT-Profil relevant.

### Framework-Build (psxrecomp 1a7366d)
- Ablauf wie im README: `cmake -S recompiler -B recompiler/build …`, `tools/regen_bios.sh --config bios/OpenBIOS.toml`, `cmake -S runtime -B runtime/build -DPSX_RECOMP_UI=OFF … --target psx-runtime`. Build-Ordner liegen im Submodule und sind dort ignoriert, das Submodule bleibt sauber.
- Läuft ohne Fehler durch. 59 Warnungen, praktisch alle `-Wdeprecated-declarations` (`fs::u8path`) mit GCC 16.
- Das Runtime-Target `psx-runtime` erzeugt `runtime/build/PSXRecomp`. Es kennt kein `--help` und startet dann einfach.
- CLI-Flags laut `main.cpp`: `--bios --disc --game --headless --headless-opengl --hidden-window --debug-port --renderer --replay --replay-fast --replay-verdict --memcard-dir --launcher/--no-launcher --game-mode --window-title --net-*`.
- `PSXRecomp --headless` bootet OpenBIOS (LLE, echtes Intro, Software-Renderer), läuft 3872 Frames und endet sauber mit `bios phase: end=exit_no_game_entry` (ohne Disc erwartet). Im Fenstermodus lief es 2 Minuten ohne Absturz.
- `--debug-port 4370` öffnete im BIOS-Only-Build keinen Port. In Phase 2 klären, ob der Debug-Server nur in Spiel- bzw. Debug-Builds aktiv ist.

### Referenzprojekt
- DragonBallGTFinalBoutRecomp braucht die eigene Disc des Spiels. Die liegt nicht vor. Daher gilt der Fallback aus PLAN.md: Framework + BIOS-Runtime bauen und starten. Das echte Spielprojekt-Gerüst wird erstmals in Phase 2 mit ITF selbst getestet.

### Offen für den Nutzer
- ITF 1 und 2 in DuckStation mit Multitap und 4 Pads gegentesten (Phase-1-Schritt 2). Dazu in DuckStation „Multitap“ auf Port 1 stellen.

## Phase 2 – ITF 1 scaffolden und erster Boot (2026-12-06)

### Scaffold
- `setup_project.sh --disc … --dir <temp> --name "International Track & Field" --players 5 --yes --no-recomp-ui --no-netplay --no-wizard --no-ci --no-fetch-boxart --no-generate --no-build --no-github --no-stage-disc --region PAL --publisher Konami --year 1996`
- `--psxrecomp-ref` nimmt nur Branch-Namen, keine Commit-Hashes.
- Probe: Einstieg `0x80013154`, Ladeadresse `0x80010000`, `text_size 0xA1800`, 1179 JAL-Seeds aus der Boot-EXE.
- Übernommen nach `games/itf1996/`: `CMakeLists.txt` (PSXRECOMP_ROOT → `../../psxrecomp`), `game.toml` (**ohne** `disc =`), `game_options.toml`, `symbols.toml`, `psx_symbols.h`, `catalog_identity.json`, `.recomp.json`, `seeds/`, `mods/`, `assets/`, `tools/sync_symbols.py`.
- Nicht übernommen: `disc_probe.json` (enthält absoluten Disc-Pfad), `disc/` (Boot-EXE = Spielcode), `packaging/`, `scripts/`, README, CI.

### Abweichungen vom Upstream-Weg (Workarounds)
1. **CLI erwartet `<projekt>/psxrecomp`.** Ohne den Ordner legt `ensure_framework` eine „Setup-Host“-Kopie an und findet dann den Recompiler nicht. Lösung: lokaler Symlink `games/itf1996/psxrecomp -> ../../psxrecomp`, den `tools/build_all.sh` anlegt. Ist ignoriert, nicht committet (Windows-tauglich, Symlink entsteht erst beim Build).
2. **`psxrecomp_cli.py rebuild` erzwingt Clang.** Clang 22.1.8 scheitert an der mitgelieferten fmt 9.1.0 (`call to consteval function … is not a constant expression`). GCC 16 baut dieselben Dateien problemlos. `build_all.sh` ruft deshalb `cmake` direkt mit `gcc`/`g++` und den Optionen von `rebuild` auf (`$CC`/`$CXX` überschreibbar). Upstream-Kandidat: fmt anheben oder `FMT_CONSTEVAL` für Clang ≥ 22 abschalten.
3. **`generate` kopiert das komplette Image** (286 MB) nach `games/itf1996/disc/` („Normalizing disc image“). Ignoriert, kostet aber Platz. Im Setup-Assistenten berücksichtigen.

### Codegen und Build
- `generate`: 162 Shards, 5,82 Mio. Zeilen C, 2552 Dispatch-Einträge, 209 MB in `generated/`. 60 „reserved opcode“-Warnungen (Daten als Code, unkritisch).
- Build (GCC, Release, ccache): 37 s Wandzeit, 7,6 min CPU, Binary 19 MB (`International_Track___Field`).
- Release hat **keinen** TCP-Debugserver (`PSX_DEBUG_TOOLS=OFF`). Dafür `--build-type Dev` (Release-Optimierung + Debugserver) → `build-dev/`.

### Erster Boot (OpenBIOS, HLE-Bootskip)
- `bios phase: end=game_entry frame=151`, PAL erkannt, Pacing 50 Hz.
- Läuft: Konami-Logo, Intro-FMV (MDEC/STR), Titelmenü (START/PRACTICE/OPTION), Highscore- und Weltrekordtafel, Demo-Rennen (Attract-Mode), Spielerauswahl mit **4 Plätzen** (Multitap wird erkannt), Namens- und Ländereingabe, Event-Auswahl, 100 m Sprint komplett (Start, Fehlstart-Regel, Lauf, Ziel, Replay, Ergebnistafel, Gesamtpunkte, Disqualifikation, Continue, Game Over → Logo).
- **Hämmern wirkt:** ohne Eingabe 19,30 s (Grundtempo 6,00 m/s), mit Quadrat/Kreis im Wechsel (je 2 Frames, ≈ 12,5 Drücke/s) ab Rennmitte 10,85 s und Sieg. Bei Druck vor dem Startschuss meldet das Spiel „Using trick?“ bzw. Fehlstart, zweiter Fehlstart = Disqualifikation.
- Der Startschuss kommt mit variabler Verzögerung nach „SET“. `tools/pad_driver.py waitgo` erkennt ihn an der Tempoanzeige der CPU-Läufer.
- Keine Abstürze, keine sichtbaren Grafikfehler im Software- und OpenGL-Pfad.

### Debug-Werkzeuge
- Debugserver (`--debug-port 4370`): **ein Kommando pro TCP-Verbindung**, danach schließt der Server. `tools/pad_driver.py` berücksichtigt das.
- `--headless` läuft ungebremst (für Timing-Tests ungeeignet), `--hidden-window` mit echten 50 Hz.
- Ton beim automatischen Testen aus: `SDL_AUDIODRIVER=dummy`.
- `pause`/`step` sind upstream entfernt. Eingaben: `press` (invertierte PS1-Maske, `frames`), `pad_status`.

### Overlays (Ausblick Phase 3)
- Während des ganzen Testlaufs wurde **kein** `overlay_captures.json` geschrieben, `autocompile_status` meldet `gate: disabled`. Log: „tcc tier active but no bundled toolchain … (overlay gaps -> interpreter)“. Ob ITF 1 Code nachlädt und ob der aktuell interpretiert läuft, ist die erste Frage von Phase 3.

## Phase 3 – Overlays von ITF 1 (2026-12-06)

### Ergebnis: ITF 1 hat keine Overlays
- **Disc:** Außer der Boot-EXE `SLES_003.33` (663 552 Byte, Text `0x80010000–0x800B1800`) liegt kein ausführbarer Code auf der Disc. Alle Dateien sind Daten: `TIM/` (Texturen), `TMD/` (Modelle), `MAT/` (Animationen), `VAB/` + `SEQ/` (Sound), `STR/` (Videos), `BIN/REPLAY*.DAT` (Demo-Daten), `DUMMY/` (Füllung). Die Lücken zwischen den Dateien (Sektoren 348–999, 6488–10000) sind leer, es gibt also keine unbenannten Rohsektor-Daten.
- **Laufzeit:** Komplettsitzung mit `PSX_OVERLAY_AUTOCOMPILE_OFF=1`, 84 249 Frames: alle 11 Events, Practice, Wettkampf, Optionen, Memory Card speichern, Attract-Mode. Laufbericht `psx_last_run_report.json`:
  - Spielcode im Interpreter: 0 Adressen (`text` 0, `overlay` 0)
  - `loader_miss.above_kernel`: alles 0
  - `unknown_dispatch_tail` 0, `segment_misses` 0
  - `text_guard`: `native_blocked 0`, `diverged_pages 0` (kein selbstmodifizierender Code)
  - kein `overlay_captures.json`
- **Interpretiert** laufen nur zwei Kernel-RAM-Routinen, die OpenBIOS beim Start in den RAM kopiert (`0x27B4`, `0x281C`, aufgerufen aus dem Spiel bei `0x8007D0E8` und aus dem BIOS-ROM). Das ist BIOS-Sache und von psxrecomp so vorgesehen (Regel „install-at-runtime RAM is interpreted“). ≈ 2 Mio. Instruktionen in 84k Frames, vernachlässigbar. Der Interpreter ist reines C, läuft also auch auf Android.
- **Folge:** Für ITF 1 braucht es **kein** AOT-Profil (`aot/overlays.json`) und keinen Compiler zur Laufzeit, auch nicht auf Android. Der Build aus `tools/build_all.sh` ist schon vollständig.

### Event-Checkliste (nativ, Practice-Modus)
| Event | angespielt | Beobachtung |
|---|---|---|
| 100m Sprint | [x] | Wettkampf + Practice, Hämmern wirkt |
| Long Jump | [x] | Anlauf, Absprung, Foul |
| Shot Put | [x] | Kraft, Winkel, Wurf |
| 100m Free Style | [x] | Startsprung, Fehlstart „RESTART“, Schwimmen |
| 110m Hurdle | [x] | Start „GO!!“, Lauf |
| High Jump | [x] | Höhenwahl, Anlauf, Sprung, Foul |
| Hammer | [x] | Drehung, Wurf, Foul |
| Triple Jump | [x] | Anlauf, Sprung |
| Javelin | [x] | Wurf 49,74 m / 51,28 m |
| Pole Vault | [x] | Höhenwahl, Anlauf, Sprung |
| Discus | [x] | Wurf, Foul |
| Optionen | [x] | Tastenbelegung für 4 Spieler, Schwierigkeit, Sound |
| Memory Card | [x] | Speichern auf Karte 1 (`saves/card1.mcd`, Eintrag `BESLES-00333…`) |
| Siegerehrung / Gesamtsieg | [ ] | nicht erreicht (dafür müsste man sich in allen Events qualifizieren). Risiko gering, weil sämtlicher Code in der statisch kompilierten EXE liegt. |

### Für Phase 5 aufgefallen
- Standard-Tasten (Optionen → KEY, pro Spieler 1P–4P einstellbar): RUN1 □, RUN2 ○, JUMP1 ×, JUMP2 △.
- Das Spiel zeigt **„Using trick?“**, wenn gehämmert wird, bevor das Event es erlaubt (z. B. bei „On your mark“). Bei maschinell gleichmäßigem Hämmern erschien es auch beim Diskus. Vermutlich eine eingebaute Turbo-Controller-Erkennung. Für Flankenzähler und Mash-Assist genau prüfen, was das Spiel als „Trick“ wertet.
- Practice-Pause-Menü: CONTINUE / EVENT SELECT / EXIT PRACTICE. Speichert sich `memcard_dir = "saves"` relativ zum Projekt (`games/itf1996/saves/`, ignoriert).

### Werkzeug
- `tools/pad_driver.py tosel`: zurück zur Practice-Event-Auswahl über das Pause-Menü, geprüft per Screenshot (Infobox + dunkler Kopfbereich). Die Erkennung nur über die blaue Box war zu schwach (Hochsprung-Matte).
- `waitgo` ist unzuverlässig, wenn es vor „SET“ startet (Tempoanzeige flackert bei Druck). Für Phase 5 durch RAM-Abfrage des Rennzustands ersetzen.

## Phase 4 – Grafik, Ton, Timing von ITF 1 (2026-12-06)

### Werkzeug: deterministischer Capture-Modus der Runtime
psxrecomp hat einen unbeaufsichtigten Aufnahmemodus (`runtime/src/psx_capture.c`). Er ist für alle Vergleiche besser als der TCP-Debugserver:
```
International_Track___Field --disc <cue> --renderer opengl|software \
  --input-script games/itf1996/tests/race100.txt \
  --capture-out <ordner> --capture-size 1280x960 \
  --capture-from 2400 --capture-to 5300 --capture-every 50 \
  --capture-wav <ordner>/audio.wav --exit-at-frame 5310
```
- Eingaben kommen nur aus dem Skript (`<frame> TASTE[+TASTE]` bzw. `-` zum Loslassen). Echte Controller, Ton-Ausgabe und Pacing sind aus. Ein 100-m-Lauf (5300 Frames) braucht ≈ 16 s.
- Ergebnis ist frame-genau reproduzierbar, auch die WAV-Datei (bitgleich über mehrere Läufe).
- Die WAV-Datei beginnt bei `--capture-from`, nicht bei Frame 0.
- **Nicht zwei Instanzen gleichzeitig starten:** Die zweite bricht mit „cannot publish state“ ab (gemeinsame Zustandsdatei neben der EXE).
- **Achtung beim Debugserver:** Ein angeschlossener echter Controller wird automatisch übernommen und mischt sich in die per TCP eingespielten Drücke. Dadurch liefen frühere Vergleichsläufe auseinander. Für reproduzierbare Tests den Capture-Modus nehmen.
- Gute Basis für `tools/smoke_test.sh` (Phase 5): Skript abspielen, Bilder/WAV gegen Referenz-Hashes prüfen.

### Video-Optionen (Umgebungsvariablen haben Vorrang vor `settings.toml`)
- `PSX_INTERNAL_RESOLUTION` nimmt Preset-Namen (`1x` … `32x`, `native`, `1080p`, `display`, `auto`). **Eine bloße Zahl gilt als Zeilenzahl**: `4` ergibt 1×, nicht 4×.
- Spieler-Standard (`settings.toml`): 4×, Nearest, Dithering an, Supersampling 4× mit Antialiasing. Dynamische Auflösung (3×–6×) ist im OpenGL-Renderer aktiv.
- PGXP (`PSX_GEOMETRY_CORRECTION`, `PSX_PERSPECTIVE_TEXTURING`), `PSX_DITHERING`, `PSX_TEXTURE_FILTER` (0 nearest, 1 bilinear).

### Bildvergleich (Turnier-100 m + Weitsprung, Practice Diskus + Stabhochsprung)
| Konfiguration | Ergebnis |
|---|---|
| A Software 1× (Referenz) | – |
| B OpenGL 1× nearest | **pixelgleich mit A** in allen 59 (100 m) bzw. 347 Bildern (100 m + Weitsprung, Frames 5400–40000) |
| C OpenGL 4× nearest | sauber; Bahnlinien bei 1× lückenhaft (dünne Polygone, wie auf PS1), bei 4× geschlossen |
| D wie C + PGXP | kaum Unterschied (max. 2,9 % der Pixel), Modelle minimal ruhiger |
| E wie C, Dithering aus, bilinear | Zuschauer und Bahntextur verwaschen, wirkt schlechter |
| F Spieler-Standard | identisch mit C |

- Keine Renderfehler in Stadion, Zuschauern, Netz (Diskus), Stab und Latte (Stabhochsprung) oder HUD gefunden.
- Bewusste Effekte des Spiels, keine Fehler (in Software-Referenz identisch): halbtransparente HUD-Kästen, leere dunkle Videowand, „tropfender“ Schatten im Ergebnistext.
- Noch nicht gegen DuckStation verglichen; der Software-Renderer von psxrecomp dient als Referenz.
- Nicht in dieser Phase angesehen (nur in Phase 3 bei 4× gespielt): Kugel, Hammer, Speer, Dreisprung, Hochsprung, Hürden, Schwimmen. Blind-Skript über das Pausemenü scheitert: **im Practice-Pausemenü bestätigt × nicht**, die Wahl „EVENT SELECT“ bleibt stehen (erklärt auch die Wiederholungen von `pad_driver.py tosel`).

### Timing
- Fenster (`--hidden-window`): 1500 Frames in 30,00 s = **49,998 Hz**. Die Runtime schaltet beim Boot kurz auf NTSC (59,94) und dann auf PAL (50,00) und hält 50 Hz auch auf einem 175-Hz-Monitor.
- Spieluhr gegen Guest-Frames (Capture, jedes Frame): Frame 4100 → 0,93 s, Frame 4500 → 8,94 s, also 8,01 s für 400 Frames (Soll 8,00). Das Spiel rendert mit **25 Bildern/s**, die Anzeige springt in 0,04er-Schritten. Die Zeit hängt an Frames, nicht an der Wanduhr: Bei Rucklern auf dem Host stimmt die Wertung trotzdem.
- Hämmern per Skript (□/○ alle 3 Frames) ergab im Turnier **9,17 s**. Dort keine „Using trick?“-Meldung.

### Ton
- Die SPU läuft im Guest-Takt (768 Zyklen je Sample). Gemessen: genau 882 Samples je Frame (44 100 / 50), über 34 600 Frames ohne Abweichung. Bild und Ton bleiben synchron.
- Software- und OpenGL-Lauf liefern bitgleiches Audio. Kein Clipping (Spitze 32 766).
- Nur ein Stillabschnitt ≥ 1 s in 692 s (2,4 s beim Laden).
- Steile Sample-Sprünge häufen sich im 12-s-Raster der Musik, in lauten Passagen und an Frame-Grenzen: Notenanschläge des VBlank-getakteten Sequenzers, keine Knackser.
- **Offen:** Hören durch einen Menschen (Ansagen, Stadion-Atmosphäre, Musik) und Vergleich mit DuckStation.

## Phase 4b – recomp-ui und Collection-Launcher (2026-12-06)

### recomp-ui
- Root-Submodule `recomp-ui`, Pin `41db92d` (zeitgleich mit dem psxrecomp-Pin). Eingebunden in `games/itf1996/CMakeLists.txt` über `RECOMP_UI_ROOT` (zeigt auf `../../recomp-ui`, weil die Runtime sonst nur `<projekt>/recomp-ui` sucht). Schalter `ITF_WITH_RECOMP_UI` (Standard an), damit sich zum Vergleich auch ohne Startmenü bauen lässt.
- Ohne `--disc` öffnet das Spiel das recomp-ui-Startmenü; mit `--disc` (und im Capture-Modus) bootet es direkt wie bisher.
- Skriptbar und unsichtbar für Tests: `LNG_TEST_HIDDEN=1 LNG_SCRIPT="wait:20;shot:a.png;view:settings;shot:b.png;quit"` (Befehle in `recomp-ui/src/common/launcher_debug.h`).
- Auffällig: Das Startmenü zeigt 5 Spieler-Tabs, weil wir für den Multitap mit `MAX_PLAYERS 5` bauen. ITF unterstützt 4. Für Phase 5 vormerken.
- Setup-Assistent (`PSX_SETUP_WIZARD`) und Netplay bleiben aus.

### Collection-Launcher (`launcher/`)
- SDL3 + Dear ImGui (vendored in recomp-ui) + Lato-Schriften aus recomp-ui (OFL, `NOTICE.md` wird mitkopiert). Kein Spielcode, darf öffentlich gebaut werden.
- Sucht pro Spiel die EXE in `<launcher>/games/<id>/` (späteres Paket-Layout) und in `--games-root` (Standard `<launcher>/../../games`, also `games/<id>/build-release`, dann `build-dev`). Fehlt ein Spiel, wird es ausgegraut („nicht gebaut“), das andere bleibt spielbar.
- Start per `SDL_CreateProcessWithProperties` mit Arbeitsordner = EXE-Ordner (das Spiel erwartet `game.toml`, BIOS und Saves daneben). Das Menüfenster ist solange versteckt; nach dem Spielende (auch Exit-Code ≠ 0) erscheint es wieder. „Zurück zum Menü“ = im Spiel beenden.
- Testschalter: `--hidden`, `--shot <png>`, `--autostart <id>`, `--quit-after-game`, `-- <args>` (an das Spiel durchgereicht).
- Nachweis: Capture-Lauf (3000 Frames, frische Memory Card) direkt gestartet und über den Launcher gestartet sind bitgleich in Bild und WAV. Zyklus Launcher → recomp-ui-Startmenü → Beenden → Launcher geprüft (Exit-Code 0).
- Nicht geprüft: Windows-Start (`SDL_CreateProcess` ist plattformübergreifend, Test in Phase 6b), Gamepad-Bedienung des Launchers am echten Gerät, Rückweg über das In-Game-Menü von Hand.

### Offener Punkt: Eingabeskripte hängen vom Memory-Card-Stand ab
- Der Boot-Ablauf (u. a. ob START das Intro-Video überspringt) hängt vom Inhalt von `saves/card*.mcd` ab. Seit recomp-ui gibt es zusätzlich `card2.mcd`, und `card1.mcd` hatte inzwischen weitere Einträge. Dadurch passt `games/itf1996/tests/race100.txt` nicht mehr.
- Mit `--memcard-dir <leerer Ordner>` sind Läufe desselben Builds wieder bitgleich. Mit frischer Karte ignorierte der Titel aber START-Drücke an den naheliegenden Stellen (drei Ansätze, dann abgebrochen).
- Für den Rauchtest in Phase 5: entweder eine feste Referenz-Speicherkarte als Testdatei (selbst erzeugt, nicht aus dem Spiel kopiert, nicht committet) oder Eingaben per RAM-Zustand statt fester Frames (Debugserver + Watchpoints).

## Phase 5 – Input (2026-12-06)

### Wie ITF das Pad liest
- Die Runtime tastet das Pad einmal pro VBlank ab (`sample_pad_into_sio`), mit `low_latency_input` zusätzlich direkt vor Present. ITF 1 wertet davon nur **jeden 2. Frame** aus (25 Hz). Gemessen mit Eingabeskripten (□/○ im Wechsel), 100 m im Turnier:

  | Muster | Zeit |
  |---|---|
  | je 2 Frames | 6,72 s |
  | je 3 Frames | 8,44 s |
  | je 4 Frames | 10,31 s |
  | je 1 Frame, ohne Pause | 17,58 s |
  | 1 Frame an, 2 Frames Pause | 14,60 s |
  | 1 Frame an, 1 Frame Pause | 19,30 s (wie ohne Hämmern) |

- Drücke kürzer als 40 ms können also zwischen zwei Lesungen fallen.

### Echte Verluste (`tools/mash_meter`, Nutzer hämmert je 10 s)
- Tastatur: 14,3 Drücke/s, Haltedauer Median 46 ms, 35 % kürzer als 40 ms → **3,6 %** der Drücke gehen bei 25 Hz verloren (bei 50 Hz wären es 0,5 %).
- Gamepad (8BitDo Ultimate 2): 7,3 Drücke/s, Median 56 ms → 0 % Verlust.
- Abweichung vom Plan: Der geplante Flankenzähler über SDL-Events ist nicht nötig. Das Problem ist die 25-Hz-Lesung des Spiels, nicht die 50-Hz-Abtastung der Runtime. Lösung ist die Pulsdehnung beim Abtasten.

### Pulsdehnung (Runtime-Option, Standard aus)
- `runtime/src/pad_pulse_stretch.c`, Einstellung `controller.pulse_stretch` in `settings.toml` (0–4 Frames, 0 = aus = originalgetreu), im Einstellungsmenü unter „General“. Umgebungsvariable `PSX_PAD_PULSE_STRETCH` hat Vorrang (für Tests).
- Jeder Druck dauert mindestens N Frames, danach mindestens N Frames losgelassen. Drücke in dieser Zeit werden gemerkt (höchstens 3) und nachgeliefert. Halten bleibt Halten. Drücke ohne Wartezeit kommen ohne Verzögerung an. Flanken werden bei jeder Abtastung erkannt, also auch bei der zweiten Abtastung vor Present.
- Greift für alle lokalen Ports inkl. Multitap und für eingespielte Eingaben (Skript, Debugserver). Nicht in Netplay und nicht bei Replays. Ändert keine Spiellogik und kein Timing, nur das gelieferte Pad-Wort.
- Für ITF sinnvoll ist N = 2 (passend zur 25-Hz-Lesung).

### Tests der Pulsdehnung
- Unit-Test `pad_pulse_stretch_test` (ctest): Pulslänge, Pausen, Warteschlange, Halten, getrennte Tasten und Spieler, mehrfache Abtastung im selben Frame.
- Rauchtest ohne Option und mit `PSX_PAD_PULSE_STRETCH=2`: beide bitgleich zur Referenz (74 Dateien, Bild und Ton). Drücke ab 2–3 Frames Länge bleiben also unverändert, auch die Menü-Navigation.
- Einstellung über `settings.toml` liefert dasselbe Ergebnis wie die Umgebungsvariable.
- 100 m im Turnier, Zeiten von der Ergebnistafel:

  | Eingabe | aus | N=1 | N=2 | N=3 | N=4 |
  |---|---|---|---|---|---|
  | □/○ 1 an, 1 Pause | 19,30 | 19,30 | 6,72 | 8,44 | 10,29 |
  | □/○ 1 an, 2 Pause | 14,60 | | 8,44 | | |
  | □/○ je 2 Frames | 6,72 | | 6,72 (bitgleich) | | |
  | □/○ je 3 Frames | 8,44 | | 8,44 (bitgleich) | | |
  | □/○ je 1 Frame, ohne Pause | 17,58 | | 17,58 (bitgleich) | | |
  | echtes Tastatur-Hämmern, Phase 0 ms | 12,13 | 12,13 | 11,95 | 11,95 | |
  | echtes Tastatur-Hämmern, Phase 10 ms | 11,67 | | 11,39 | | |
  | echtes Gamepad-Hämmern | 16,15 | | 16,15 (bitgleich) | | |

  „Echtes Hämmern“ = die `mash_meter`-Aufnahme des Nutzers, im 50-Hz-Raster als Eingabeskript nachgespielt.
- Grenze: Bei unmenschlich schnellem Wechsel (□ und ○ je 1 Frame ohne Pause) überlappen die gedehnten Pulse. Das Spiel sieht dann beide Tasten gleichzeitig und wertet das nicht als Wechsel. Das Ergebnis bleibt gleich wie ohne Option, schlechter wird es nicht.
- Nicht geprüft: Disziplinen mit Halten (Weitsprung-Winkel u. a.) im Spiel. Halten ist laut Unit-Test unverändert, nur ein erneuter Druck derselben Taste kurz nach dem Loslassen kommt bis zu N Frames später.

### Multitap mit 4 Spielern
- Konfiguration war schon vollständig: `game.toml` `players = 5` (Build mit `PSX_MAX_PLAYERS = 5`), `settings.toml` `[controller] multitap = true`. Die Runtime schaltet den Multitap (SCPH-1070, Port 1, Plätze A–D = Spieler 1–4) ein, sobald das Spiel läuft. Auf den Multitap-Plätzen sind die Pads digital, solange `multitap_analog` aus ist.
- Abweichung vom Plan: `multitap_port` muss nicht gesetzt werden (Standard ist Port 1).
- Capture-Skripte konnten bisher nur P1 und P2 steuern. Runtime-Erweiterung: `N:` mit N = 1–8 (`psx_capture_input_player`), Plätze ab 3 werden direkt gesetzt, mit Pulsdehnung wie die übrigen. Ungültige Spielernummern brechen jetzt mit Fehler ab statt still auf P1 zu fallen.
- ITF 1: Weitere Spieler treten im PLAYER SELECT mit **START** am eigenen Pad bei (× reicht nicht), Name per START übernehmen, Land per ×.
- Test `games/itf1996/tests/race4.txt`: 4 Spieler, 100 m, P1/P2/P3 hämmern im 2er/3er/4er-Takt, P4 gar nicht. Ergebnis 6,72 / 8,44 / 10,29 / 19,30 s, genau wie die Einzelmessungen. Jedes Pad steuert also seinen eigenen Läufer. Mit Pulsdehnung 2 und 1-Frame-Tippern auf P4: P4 6,72 s, die anderen unverändert.
- `race4` ist jetzt zweites Szenario im Rauchtest (bis Frame 7100, inkl. Ergebnistafel). `race100` ist zwischen altem und neuem Runtime-Stand bitgleich.
- Nicht geprüft: Vergleich mit DuckStation und echte 4 Gamepads. Das folgt mit der Controller-Zuordnung von Hand.

### Controller-Zuordnung
- Gamepads: Gerät `auto` (bzw. „gamepad“) pro Spieler im Steuerungsmenü von recomp-ui bzw. `settings.toml` `pN_device`. `open_player` gibt jedem Platz ein eigenes Pad, das ein anderer Platz noch nicht belegt hat. Eine feste Zuordnung geht per GUID.
- Fund: Die Runtime wertet `keybinds.ini` für **jeden** Spieler aus, auch wenn er ein Gamepad hat (`pad_sources_for`: `keybinds` immer an, so gewollt für Maus-plus-Pad). Die Upstream-Standardbelegung ist für alle 5 Spieler gleich. Wer an der Tastatur hämmert, hämmert also für alle Spieler mit, die ein Gerät haben.
- Lösung im Projekt (ohne Runtime-Änderung): `shared/input/keybinds.ini` mit zwei getrennten Hälften, Spieler 3–5 ohne Tasten. Der Build legt sie nur neben die EXE, wenn dort noch keine `keybinds.ini` liegt (`tools/cmake/copy_if_missing.cmake`).
  - P1 links: WASD, □ Z, ○ X, × C, △ V, Start 1, Select Q (L1 E, L2 T, R1 R, R2 G)
  - P2 rechts: Pfeile, △ I, □ J, × K, ○ L, Start Enter, Select Rechts-Shift (L1 U, L2 7, R1 O, R2 9)
- Abweichung von der abgestimmten Belegung: P2 sollte □ M, ○ Komma, × Punkt, △ L bekommen. In `keybinds.ini` trennt ein Komma aber die Zweitbelegung („X, Mouse1“), die Komma-Taste lässt sich nicht speichern (Upstream-Kandidat). Darum das Rauten-Muster I/J/K/L.
- Test gegen den Runtime-Parser (`psx_keybinds.c`): 28 Tasten belegt, keine Taste löst zwei Spieler aus, Spieler 3–5 reagieren auf keine Taste. Speichern und Neuladen ändert nichts.
- Handtest des Nutzers: „Tastatur funktioniert nicht wirklich, Gamepad auch nicht“. Drei Ursachen:
  1. **Tastenkürzel der Runtime:** Tab = Vorspulen (halten), F = Leistungsanzeige (`host_keymap.c`). P1 hatte Start auf Tab und L2 auf F, im Log sah man 1,6- bis 2-fache Geschwindigkeit. Neu: Start 1, L2 T. Weitere Kürzel: F3, F5–F10, Ziffernblock +/-, Strg/Alt-Kombinationen; keine davon ist belegt (geprüft).
  2. **ITF ignoriert Pads im Analogmodus** (ID 0x73, wie bei anderen Titeln von vor dem DualShock). Der Nutzer hatte P1 und P2 auf „analog“ und `multitap_analog = true`. Im race4-Lauf mit diesen Einstellungen tritt P1 nicht bei, das Spiel hängt in der Disziplinauswahl. Lösung: `game.toml` `[controller] lock_mode = true` (mit `default_mode = "digital"`). Die Runtime erzwingt dann für alle Plätze und den Multitap digital. Derselbe Lauf ist damit bitgleich zur digitalen Referenz.
  3. **recomp-ui füllt leere Spieler auf:** `psx_kb_promote_empty_players` (recomp-ui `consoles/psx/psx_binds.c`) gibt jedem Spieler ganz ohne Tasten beim Laden die Standardbelegung, und beim nächsten Speichern steht sie in der Datei. Nach dem Handtest hatten Spieler 3–5 wieder Z/S/X/A. Lösung im Projekt: Spieler 3–5 bekommen nur L3 = F13 (auf normalen Tastaturen nicht vorhanden). Upstream-Kandidaten: ausdrücklich leere Abschnitte respektieren; recomp-ui behauptet in `common/keybinds.c`, der Host lese die Tastatur nur für Tastatur-Plätze, psxrecomp tut das aber nicht.
- Die Datei des Nutzers nach dem Handtest liegt als `keybinds.ini.nutzer` im Build-Ordner (P1 Start hatte er selbst auf Linke Strg gelegt).
- Tastatur-Ghosting: Viele Tastaturen erkennen nicht beliebig viele gleichzeitige Tasten. Bei 2 Spielern, die gleichzeitig hämmern, kann das Drücke kosten. Das hängt an der Hardware und ist von Hand zu prüfen.
- Zweiter Handtest des Nutzers (P1 Tastatur, P2 8BitDo Ultimate 2): funktioniert. Durchgehend 50 fps, `keybinds.ini` danach unverändert (Spieler 3–5 nicht aufgefüllt).

### Offen nach Phase 5
- Vergleich des Multitaps mit DuckStation und ein Test mit 4 echten Gamepads (nur 1 Pad vorhanden).
- Optionaler Mash-Assist aus dem Plan (Taste halten = automatisch hämmern) ist nicht gebaut; die Pulsdehnung deckt das Verlustproblem ab.
- Upstream-Kandidaten: Komma-Taste in `keybinds.ini` nicht speicherbar; recomp-ui füllt leere Spieler auf; Tastatur wirkt für alle Spieler (psxrecomp) entgegen dem Kommentar in recomp-ui; Pulsdehnung und Capture für 8 Spieler als PR.
- Die zwei Runtime-Commits im psxrecomp-Submodule (`itf/pad-pulse-stretch`) sind nur lokal; vor Phase 6b in einen Fork pushen oder upstream anbieten.

## Phase 6 – Linux und Windows (2026-12-06)

### Build
- `tools/build_all.sh` baut Release jetzt mit LTO (`-DPSX_RUNTIME_IPO=ON`, upstream als experimentell markiert). `--no-lto` schaltet es ab. Gemessen: race100 bei 4× in 16,7 statt 18,5 s (rund 10 % schneller), Build rund 27 s. Rauchtest (race100 und race4, Software und OpenGL) bitgleich zur Referenz.
- Neue Option `--platform windows`: Cross-Build mit MinGW-w64 nach `build-<typ>-win64`. Toolchain-Datei `tools/cmake/toolchain-mingw-w64.cmake` bindet die von psxrecomp ein und ergänzt die Fedora-Sysroot (`/usr/x86_64-w64-mingw32/sys-root/mingw`), sonst findet CMake `mingw64-SDL3` nicht.
- Pakete für den Cross-Build (Fedora): `mingw64-gcc-c++ mingw64-SDL3 mingw64-zlib mingw64-openssl mingw64-freetype mingw64-harfbuzz`, zum Testen `wine`. zlib ist Pflicht (recomp-persistence-core), OpenSSL, Freetype und Harfbuzz sucht CMake nur optional, sie werden aber gefunden und genutzt.
- Der generierte Spiel-C-Code ist plattformunabhängig: einmal erzeugen, dann mit `--skip-generate` für Windows bauen. Windows-Build von ITF rund 55 s.
- Importe der Windows-EXEs: Spiel nur `SDL3.dll` und `zlib1.dll` (Rest Windows-Systembibliotheken), Launcher `SDL3.dll` und die GCC-Laufzeit (`libstdc++-6`, `libgcc_s_seh-1`, `libwinpthread-1`).

### Pakete (`tools/package.sh`)
- Aufruf `tools/package.sh --platform linux|windows`. Ausgabe `dist/<plattform>/ITF-Collection/` (gitignored): Launcher mit `fonts/`, darunter `games/<spiel>/` mit EXE, `game.toml`, `game_options.toml`, `bios/` (nur OpenBIOS mit Lizenz), `mods/`, `assets/` und der mitgelieferten `keybinds.ini` aus `shared/input`, dazu `LIESMICH.txt`.
- Windows: DLLs werden rekursiv über die Importtabelle (`objdump -p`) aus der MinGW-Sysroot eingesammelt; was dort nicht liegt, gehört zu Windows.
- Bewusst **nicht** im Paket: `disc.cfg`, `bios.cfg`, `settings.toml`, `input.ini` (trug die GUID des eigenen 8BitDo-Pads), Spielstände, `overlay_captures.json`, Laufzeit-Caches. `input.ini` legt die Runtime beim ersten Start selbst an.
- Größe: Linux 24 MB, Windows 79 MB (ZIP 27 MB). Die Windows-EXE ist größer, weil statisch gelinkte Bibliotheken und Symbole mit drin sind.
- `overlay_toolchain/` (TinyCC für Laufzeit-Kompilierung) liegt nicht bei. ITF 1 hat keine Overlays, Lücken liefen ohnehin im Interpreter. Für ITF 2 neu prüfen.

### Tests
- Linux-Paket: Launcher aus einer Kopie von `dist/linux` mit `--autostart itf1996 --quit-after-game -- <capture-args>`, race100 mit Software-Renderer: bitgleich zur Referenz. Erststart ohne `disc.cfg`/`settings.toml`: startet ohne Absturz und wartet auf die Disc (Dialog selbst nicht angesehen).
- Windows unter Wine (Wine 11.21 Staging, Software-Renderer, Spiel-EXE direkt): race100 **bitgleich** zur Linux-Referenz (Bilder und Ton), 28 s. Über den Windows-Launcher mit OpenGL: ebenfalls bitgleich. Ein MinGW-Build rechnet also exakt wie der Linux-Build.
- Disc-Pfade unter Wine als `Z:\...` übergeben.
- Nicht geprüft: echtes Windows (Nutzer, mit `dist/ITF-Collection-windows.zip`), Gamepads und Tastatur unter Windows, Vollbild und Fensterwechsel.

### AppImage (Nachtrag auf Wunsch des Nutzers)
- `tools/package.sh --appimage` baut `dist/ITF-Collection-x86_64.AppImage` (11 MB) mit `appimagetool` (PATH, `~/.local/bin` oder `$APPIMAGETOOL`). Aufbau und Datenordner: Entscheidung in `docs/DECISIONS.md`.
- Mitgeliefert wird nur `libSDL3` (3.4, auf vielen Distributionen noch nicht da); GL, freetype, harfbuzz, zlib und libcrypto kommen vom System. Icon vorläufig `psxrecomp.png` aus dem Framework.
- Test mit `ITF_COLLECTION_DATA_DIR` im Scratchpad: race100 über Launcher im AppImage **bitgleich** zur Referenz. Alle geschriebenen Dateien (settings, input.ini, mc/, Berichte) landen im Datenordner. Zweiter Start: eigene `keybinds.ini` bleibt, der EXE-Symlink zeigt auf den neuen Mount. Erststart mit leerem Datenordner: legt ihn an, Spiel wartet auf die Disc.
- Fund dabei, im Launcher behoben: Während ein Spiel lief, verwarf der Launcher alle Events, auch `SDL_EVENT_QUIT`. Nach SIGTERM (oder Abmelden) blieb er deshalb stehen und startete im Test das Spiel sogar ein zweites Mal (vermutlich über die Gamepad-Navigation von ImGui, ein 8BitDo war verbunden). Jetzt beendet er sich nach dem Spiel.

### Offen nach Phase 6
- Test auf echtem Windows durch den Nutzer, AppImage einmal von Hand über den Dateimanager starten.
- Variante B aus dem Plan (MSVC/GitHub Actions) nicht gebaut; der MinGW-Cross-Build reicht. Für CI müssten die lokalen Runtime-Commits (`itf/pad-pulse-stretch`) erst in einen Fork oder upstream.
- Eigenes Icon für Launcher und AppImage.

## Phase 6c – Android (2026-12-06 bis 2026-12-07)

### Abweichungen vom Plan
- **minSdk 29 statt 24:** `dma.c` der Runtime nutzt `timespec_get`, das Bionic erst ab API 29 hat. Android 10 ist ohnehin die Untergrenze für brauchbare Leistung.
- **Kein Gradle:** siehe `docs/DECISIONS.md`.
- **Bionic hat kein `swapcontext`.** Die Runtime nutzt Fibers für den Hauptthread. Neu ist ein Assembler-Backend in `runtime/src/psx_fiber.c` (AArch64 und x86-64 SysV), aktiv unter Android oder mit `PSX_FIBER_ASM`. Test `runtime/tests/test_psx_fiber.c` (Ping-Pong, Rekursion Tiefe 200, FP-Register, 100000 Wechsel): grün am Host mit ucontext und asm, Android arm64 unter qemu, Android x86_64, jeweils -O0 und -O2.

### Build
- NDK 28.2.13676358 und build-tools 36.1.0 unter `~/Android/Sdk`, JDK `temurin-17` (`JAVA_HOME`; `java-21-openjdk` ist hier unvollständig).
- `tools/build_all.sh --platform android [--android-abi arm64-v8a,x86_64]`. Build-Ordner `build-<typ>-android-<abi>`. Die Spielbibliothek ist eine Shared Library (`runtime.cmake`: unter Android `add_library SHARED`, dazu `android` und `log`), stripped rund 29 MB pro ABI, 16-KB-ausgerichtet.
- SDL3 3.4.10 wird statisch gelinkt, Quelle aus `~/.cache/itf-collection/src/SDL3-3.4.10` (Tarball geprüft, `PSX_SDL3_SOURCE_DIR`).
- **Achtung:** Beim ersten Konfigurieren hat CMake libwebp (feste Version wie unter Linux) selbst von GitHub geladen. Für reproduzierbare Builds sollte auch das aus einem lokalen Cache kommen.
- Runtime-Anpassungen für GLES-Link: `glClearDepth` → `glClearDepthf`, `glGetTexImage` im Stereo-Dump durch FBO-Readback ersetzt. recomp-ui: GLESv3/EGL statt OpenGL, SDL3-Name für den internen Speicherpfad.
- **Release-Signatur:** eigener Schlüssel `~/.config/itf-collection/release.keystore` (Alias `itf`, RSA 4096, außerhalb des Repos, `*.keystore`/`*.jks` stehen in `.gitignore`). Bauen mit `ITF_ANDROID_KEYSTORE=… ITF_ANDROID_KEY_ALIAS=itf tools/build_all.sh … --platform android`; `apksigner` fragt das Kennwort im Terminal ab. Zertifikat SHA-256 `f94cb60a06ab36fb77659e823fd18d366e1f1b9ed43c17d64e6d8eb07b604ac5`. Ohne die Variablen wird mit dem Debug-Schlüssel signiert; beide Signaturen sind nicht update-kompatibel (vorher deinstallieren). Erste Release-APK (arm64 und x86_64, 57 MB): 2026-12-06.
- `ITF_ANDROID_DEBUGGABLE=1` baut ein debuggable APK: `adb run-as` und Startparameter per Intent (`--es autostart itf1996 --esa args a,b`).

### Laufzeit
- Datenordner pro Spiel: `files/games/<id>/`. Java setzt `PSX_ANDROID_DATA_DIR`, die Runtime verankert dort `game.toml`, BIOS, Einstellungen und Spielstände. Mitgelieferte Dateien kommen aus den APK-Assets (Regeln wie beim AppImage). Die Disc wählt der Spieler auf der Startseite (SAF), sie wird nach `disc/` kopiert, `disc.cfg` zeigt darauf.
- stdout und stderr der Runtime gehen per Pipe ins logcat (Tag `psxrecomp`).
- Die Spiel-Activity erzwingt Querformat und Vollbild (SDL würde wegen des skalierbaren Fensters Hochformat zulassen). Seit dem GLES-Port startet sie mit dem Renderer aus den Einstellungen (Standard OpenGL, 4×).
- Debug-Builds nehmen per Intent zusätzlich Umgebungsvariablen an (`--esa env K=V`). Bei `--capture-size` bekommt die Surface eine feste Puffergröße, damit die Bilder wie am Desktop 320×240 groß sind.
- Emulator (Pixel 6, Android 17, x86_64, 16-KB-Seiten): Startseite, Spielstart im eigenen Prozess, Konami-Logo und Intro laufen.

### Befund: Capture erzwingt OpenGL
- Sobald Capture-Optionen gesetzt sind (`--input-script`, `--capture-*`), stellt die Runtime den Presenter fest auf OpenGL (`main.cpp`, `psx_capture_requested`), egal welches `--renderer` übergeben wird. Unter Android scheitert das am fehlenden Desktop-GL.
- Folge auch am Desktop: `smoke-software.sha256` und `smoke-opengl.sha256` sind **identisch**. Der Rauchtest prüft den Software-Renderer bisher nicht, sondern zweimal OpenGL. Die Aussagen „Software bitgleich“ in Phase 6 meinen also den OpenGL-Pfad.
- `tools/android/device_test.sh` (Capture über adb, Vergleich mit der Desktop-Referenz) läuft seit dem GLES-Port.

### GLES-3-Port des OpenGL-Renderers
- Ein Codepfad, zur Laufzeit gewählt: Unter Android immer GLES 3.0+, am Desktop mit `PSX_GL_ES=1`. So lässt sich der GLES-Pfad mit Mesa direkt gegen die Desktop-Referenzen testen.
- Angepasst in `gpu_gl_renderer.c`:
  - Shader-Vorspann `#version 300 es` mit Präzisionsangaben.
  - Readback in den ES-Pflichtformaten, umgepackt für BGRA, RGB und R16UI.
  - BGRA-Uploads werden auf der CPU getauscht.
  - sRGB-Schalter, `glMapBuffer`, Zeitstempel-Abfragen und `glClearDepth` haben ES-Ersatz oder sind abgeschaltet.
- Zwei Erweiterungen sind optional:
  - **`GL_EXT_blend_func_extended`** (Dual-Source-Blending): ohne sie zeichnet der Renderer texturierte Batches im LLE-Tier, also mehr Pässe mit denselben Pixeln.
  - **`GL_NV_shader_noperspective_interpolation`**: ohne sie wird perspektivisch interpoliert. Das ist gleich, solange w = 1, also überall außer bei PGXP-Perspektiv-Vertices.
  - Testschalter: `PSX_GL_NO_DUAL_SOURCE=1`, `PSX_GL_NO_NOPERSPECTIVE=1`.
- Tests am Desktop (Mesa 26.2, RX 9070 XT, GLES 3.2), race100 und race4, Bilder und Ton:
  - GLES mit beiden Erweiterungen: **bitgleich** zur OpenGL-Referenz.
  - GLES ohne beide Erweiterungen: **bitgleich**.
  - Bei 4× sind beide GLES-Varianten bitgleich zu Desktop-GL 4×.
  - Der Desktop-Rauchtest ist unverändert.
- Fund unterwegs: Wurde der zweite Shader-Ausgang ohne Dual-Source zu einer normalen Variablen, entstanden unter Mesa-ES Streifen in halbtransparenten Flächen (25 Bilder). Als echter zweiter Ausgang (`layout(location=1)`, ohne Zeichenpuffer dahinter) ist es bitgleich. Die Ursache ist nicht geklärt.
- **Emulator (offen):**
  - Der GL-Übersetzer des Emulators bietet nur GLES 3.1 ohne beide Erweiterungen.
  - race100 läuft dort komplett durch (53 s). Der Ton ist bitgleich.
  - 25 Bilder weichen ab, dieselben Bilder wie beim Mesa-Fund oben: Die halbtransparenten Wolken sind grau statt weiß.
  - Unter Mesa ist derselbe Codepfad bitgleich. Fehler im Übersetzer oder undefiniertes Verhalten bei uns ist offen.
  - Der Gegencheck mit SwiftShader scheiterte, weil der Emulator abstürzte.
- **Xiaomi Pad 6 (Adreno 650, Treiber V@0502.0, Android 14):**
  - Der Treiber meldet `GL_NV_shader_noperspective_interpolation`, lehnt `noperspective` im Shader aber ab („Reserved word“). Folge war der Software-Rückfall. Jetzt prüft ein Testcompile beim Start, ob der Qualifier wirklich geht; sonst gilt die Erweiterung als fehlend.
  - Damit: GLES mit Dual-Source, ohne noperspective. race100 läuft durch, Ton bitgleich, die Wolken sind weiß (der Emulator-Fehler tritt nicht auf).
  - 68 von 73 Bildern weichen ab, sichtbar ist nichts: meist ±1–2 von 255 in einzelnen Pixeln, im Ergebnisbild bis ±9 auf der halbtransparenten Fläche, einzelne Kantenpixel bis 126. Laufzeit und Punkte gleich (8,44 s, 1519 Punkte).
  - **Ursachen der Abweichung (untersucht, race100, 73 Bilder):**
    - Dual-Source-Blending ist es nicht: Der Lauf mit `PSX_GL_NO_DUAL_SOURCE=1` ist bitgleich zum Lauf mit Dual-Source.
    - **1. Ausgabefilter.** Das Capture liest das Fenster nach dem Present-Quad. Mit „weicher Skalierung“ (Standard) tastet das Quad die Anzeigefläche mit `GL_LINEAR` ab, und wegen des Halb-Texel-Einzugs (`present_target_quad`) liegt fast jeder Abtastpunkt zwischen zwei Texeln. Die Filtergewichte rechnet jede GPU anders. Das sind die verstreuten ±1–2 im ganzen Bild. Beleg: Mit `[video] antialiasing = false` (`games/itf1996/tests/settings-nearest.toml`, Ausgabe mit `GL_NEAREST`) weichen statt 68 nur noch 38 Bilder ab, außerhalb der Ergebnistafel zusammen 1715 Pixel statt rund 10 000 pro Bild.
    - **2. Farbwerte genau auf der Rundungsgrenze.** `psx_dither` gibt die Farbe nicht geditherter Primitive (Sprites mit Farbmodulation, Polygone ohne Dither-Bit) ungerundet zurück. Textur × Farbe ist `k*col/16` in 8-Bit-Schritten, also oft genau x,5. Radeon/Mesa rundet das meist ab, Adreno 650 und llvmpipe auf. Ein 8-Bit-Schritt allein ist unsichtbar (1603 Pixel mit ±1). Die Ergebnistafel begrenzt die Farbe aber mit sättigendem Addieren und anschließendem Abziehen; dort wird daraus ein ganzer 5-Bit-Schritt (56 statt 64) auf der ganzen Tafel: 106 021 Pixel in den vier Bildern 6450–6600. Mit dem bilinearen Filter sind das die „±9“. Beleg am Desktop: Neuer Schalter `PSX_GL_QUANTIZE_UNDITHERED` rundet im Shader fest (zunächst Standard aus, inzwischen Standard `=3`, siehe unten). Mit `=2` (x,5 auf) zeigt die Radeon dieselbe Tafel wie das Pad (33 725 Pixel in Bild 6500), mit `=3` (x,5 ab) zeigt llvmpipe die Tafel der Radeon (noch 5 Pixel in den vier Bildern). `=1` schneidet auf 5 Bit ab wie die PS1 (`(texel*col)>>7`); dann wird die Tafel deutlich dunkler (Rot/Grün 0 statt 56) und weicht vom Software-Renderer ab, der mit 5-Bit-Modulation rechnet. Was die echte PS1 zeigt, ist offen (DuckStation-Vergleich der Ergebnistafel steht aus).
    - **3. Kanten und Dither-Schwellen.** 112 Pixel in 34 Bildern, einzeln oder in kleinen Gruppen, Abweichung 8/16 (ein bis zwei 5-Bit-Stufen in Gouraud-Flächen) oder groß (anderes Primitiv gewinnt den Kantenpixel, bis 224). Rasterisierung und Interpolation der Varyings sind zwischen GPUs nicht bitgenau festgelegt; llvmpipe weicht hier ebenfalls von der Radeon ab. Nicht behebbar, ohne Interpolation und Abdeckung selbst im Shader zu rechnen.
    - Die Desktop-Referenz ist damit an die Radeon gebunden, nicht GPU-unabhängig. Bitgleichheit Pad ↔ Referenz ist mit den jetzigen Summen nicht erreichbar. Auf 5-Bit-Ebene (Werte >> 3, Ausgabe `GL_NEAREST`) stimmen Radeon und Software-Renderer in allen 73 Bildern überein; das Pad weicht dort nur in der Ergebnistafel und in den Kantenpixeln ab.
    - Gegenlauf auf dem Pad mit `GL_NEAREST` und `PSX_GL_QUANTIZE_UNDITHERED=3` (Tag `nearest-q3`), verglichen mit der Radeon unter denselben Einstellungen: Die Ergebnistafel (Bilder 6450–6600) ist **identisch**. Übrig bleiben 32 Bilder mit zusammen 1103 Pixeln, davon 991 mit ±1 (fast alle in der oberen Anzeige, y 11–46) und rund 110 Kanten- bzw. Dither-Pixel aus Punkt 3 (bis 224). Die Erklärung ist damit bestätigt.
    - Entschieden (docs/DECISIONS.md): Abrundung (`=3`) ist Standard, Rauchtest-Referenzen neu (nur Bild 4300 änderte sich). Der Gerätetest vergleicht mit Toleranz gegen eigene Desktop-Referenzbilder ohne weiche Skalierung.
    - Nebenbei behoben: `tools/smoke_test.sh` brach bei einer Abweichung ohne Meldung ab (`diff` in einer Pipe unter `pipefail`).
    - Werkzeuge dazu: `tools/capture_test.sh` und `tools/android/device_test.sh` kennen jetzt `--settings <datei>`; `device_test.sh` außerdem `--env K=V`, `--tag` und `--record-ref`.
  - Xiaomi blockiert `adb install` (INSTALL_FAILED_USER_RESTRICTED). Deshalb hat `tools/android/device_test.sh` jetzt `--no-install`; die APK wird dann am Gerät von Hand installiert.
  - Im Testlauf zeigt das Pad die 320×240-Fläche (`setFixedSize`) als kleinen schwarzen Block links oben. Das betrifft nur den Testmodus.

### Leistung (Xiaomi Pad 6)
- OpenGL ES, 4× interne Auflösung: im Mittel etwa 20 % Reserve pro Frame. Einzelne Ruckler (Ausreißer einzelner Frames) sind nicht gemessen.
- Capture läuft ohne Bremse: race100 dauert bei 1× 78 s, bei 4× 110 s; in Echtzeit wären es etwa 132 s.

### Touch-Steuerung
- Eingebautes Mod-Plugin `itf.touch` (`shared/input/touch/itf_touch.c`, Paket `games/itf1996/mods/preloaded/packages/itf.input.touch/`). Keine Runtime-Änderung, Entscheidung in `docs/DECISIONS.md`.
- Eingabe: `psx_mod_set_controller_source(0, …)`, active-low, die Runtime verknüpft per AND mit Tastatur und Gamepad. Drücke werden bis zum nächsten Frame gemerkt, damit kurzes Tippen nicht verloren geht; danach greift die Pulsdehnung wie beim Gamepad.
- Touch-Ereignisse kommen über `SDL_AddEventWatch`, unter Android im Java-Thread. Deshalb Finger-Tabelle mit Spinlock und gemerkte Drücke als Atomics.
- Die Menütaste schickt F10 (`SDL_PushEvent`), damit öffnet recomp-ui das Spielmenü. Solange das Menü die Eingabe hält, meldet die Touch-Quelle keine Tasten.
- Zeichnen im HUD-Hook auf dem GL-Thread, eigener kleiner Shader (`#version 300 es` oder `330`), Formen als SDF. Der GL-Zustand wird gesichert und wiederhergestellt.
- Aktiv nur unter Android oder mit `ITF_TOUCH=1`, nie im Capture-Modus. Der Rauchtest ist deshalb unverändert.
- Layout-Datei `files/touch_layout.ini` (Pfad per `ITF_TOUCH_LAYOUT`), geschrieben vom Editor `TouchEditorActivity`. Standardwerte stehen doppelt (`k_default` in C, `DEFAULTS` in `TouchLayout.java`) und müssen gleich bleiben.
- Test auf dem Pad (2026-12-06): Plugin aktiv laut logcat, keine Shader-Fehler, Hämmern, Menütaste und Editor funktionieren laut Nutzer.
- **Spielmenü per Touch:** Das Menü mit Display/Audio/Game ist bei ITF das Ersatzmenü der Runtime (`psx_runtime_menu.c`, Software-Bild 640×480, über das ganze Fenster gestreckt). recomp-ui übernimmt das Menü absichtlich nur bei Spielen mit mehreren Discs (`p_attach`, `default_selection`). Das Ersatzmenü bekam bisher nur Tasten und Gamepad. Neu in der Runtime: `psx_runtime_menu_pointer()` reicht Finger und linke Maustaste an `recomp_runtime_ui_handle_pointer` weiter. Unter Android nutzt das Menü die Touch-Ansicht (größere Zeilen, −/+, Leiste mit Zurück/Hoch/Runter/Schließen). Bei offenem Menü zeichnet das Touch-Plugin nichts und löst nichts aus. Auf dem Pad getestet (2026-12-06).
- Bisher nur ITF 1996. ITF 2 bekommt dasselbe Paket, sobald das Modul existiert.

### Abschluss Phase 6c
- Release-APK mit eigenem Schlüssel auf dem Xiaomi Pad 6 neu installiert: Spiel, Touch-Steuerung, Touch im Spielmenü und Bluetooth-Gamepad laufen (Nutzertest 2026-12-07).
- Gerätetest race100 auf dem Pad besteht mit Toleranz, Ton bitgleich. Desktop-GLES bitgleich zu den Referenzen.

### Offen nach Phase 6c
- Pixel 9 (Tensor G4, Mali) nicht getestet. Grenzfall im Gerätetest: Bild 5700 lag auf dem Pad bei 28 von 32 erlaubten großen Abweichungen.
- Emulator: halbtransparente Wolken grau statt weiß (GL-Übersetzer ohne Erweiterungen), Ursache offen.
- Einzelne Ruckler (Frame-Ausreißer) auf dem Pad nicht gemessen, nur der Mittelwert.
- `adb install` auf Xiaomi gesperrt; Installation von Hand aus dem Download-Ordner.
- libwebp kommt beim ersten Konfigurieren noch aus dem Netz (siehe Build).
- Spielmenü ausbauen: nach Phase 8 verschoben (PLAN.md).
- ITF 2 bekommt das Touch-Paket, sobald das Modul existiert (Phase 7).

## Phase 7 – Spiel 2: International Track & Field 2 (2026-12-07, in Arbeit)

### Scaffold
- Disc SLES-02448 (Redump-gleich, siehe `games/itf2000/docs/DISC.md`). `setup_project.sh` mit denselben Optionen wie bei Spiel 1 (`--year 2000`), Probe: Einstieg `0x80010008`, `text_size 0xA1000`, 989 JAL-Seeds.
- Übernommen nach `games/itf2000/` wie bei Spiel 1. `CMakeLists.txt` ist die von ITF 1 (recomp-ui, Tastaturbelegung, Touch-Plugin) mit Name, Titel und Serial von ITF 2. Touch-Paket mit Ziel SLES-02448. Kein `lock_mode`: ITF 2 nutzt eventuell Analog-Sticks (prüfen).
- `generate`: 132 Shards, 4,8 Mio. Zeilen C, 2377 Dispatch-Einträge, 176 MB. Erster Boot ohne Eingabe: Speicherkarten-Prüfung, Konami/KCET-Logos, Titel (ARCADE/CHALLENGE/OPTION), Bestenlisten, Ranglisten, 3D-Demorennen, Schleife. Keine Fehler.

### Overlays: Event-Module aus VX161_E.BIN
- `VX161_E.BIN` (LBA 1000, 31,6 MB) ist ein Verbund von 565 Dateien ohne eigenes Verzeichnis. Die Dateitabelle liegt in der Boot-EXE ab `0x8007ED0C`, 24 Byte je Eintrag: LBA, Name (12 Byte), Typ, Größe. Die STR-Videos liegen auf festen LBAs (30000, 50000, …).
- Programmmodule (Wort 0 = Kennung, danach Code): Typ `0x2000` `100M`, `1KMTT`, `CANOE`, `ENDING`, `HAMMER`, `JAVELIN`, `LONGJUMP`, `OPTION`, `POLE`, `SBOARD`, `SWIMMING`, `VAULT`, `WLIFT` sowie Typ `0x1F00` `T_HOSOE`, `T_KAKITI`, `T_OJIMA`, `T_SIGURA`. `REPLAY*.BIN` und `VSSVER.SCC` sind Daten.
- Geladen wird unkomprimiert an die Heap-Basis `0x800B0EA8`. Der Startcode nullt das BSS `0x8008F980–0x800B0EA8` und legt dort den Heap an (Wort `0x800759AC`). Eingesprungen wird über die Modus-Sprungtabelle `0x80078D60` (`0x800B0EAC`, `0x800B0F54`, `0x800B1118`, `0x800B2A40`, `0x800B2BE0`, `0x800B2F98`, `0x800B34A4`). Belegt durch Overlay-Aufzeichnungen im Demorennen (100M, HAMMER, WLIFT: RAM = Container-Bytes).
- **Overlay-Grenze:** Die Module beginnen 0x158 Byte unter dem EXE-Textende `0x800B1000`. Standardmäßig galt ihr Anfang (auch der Einstieg `0x800B0EAC`) deshalb als EXE-Text und lief im Interpreter. `game.toml`: `overlay_region_floor = "0xB0000"` (darunter liegt nur BSS).
- **AOT:** `games/itf2000/aot/overlays.json`, 17 Images `fixed_address_extents` aus `VX161_E.BIN` mit SHA-256, 120 Prüfwörter aus der EXE (Dateitabelle, Heap-Basis, Startcode, Sprungtabelle), `static_output`. CMake: `GAME_OVERLAY_STATIC_C`. `generate` baut den Shard bei jedem Build aus der eigenen Disc: 17 Rezepte, alle Paare gültig, alle Wächter passen, 37 359 Varianten in 21 Dateien (`generated/`, nicht committet).
- **Ergebnis Demolauf** (`PSX_OVERLAY_AUTOCOMPILE_OFF=1`, ca. 19 700 Frames): Overlay-Bereich 0 interpretierte Adressen (vorher 320), Interpreter gesamt 0,9 Mio. statt 53 Mio. Instruktionen.
- Weiter interpretiert: OpenBIOS-Kernel-RAM (`0x281C`, `0x357C`, `0xDFAC–0xDFD4`), wie bei Spiel 1 vorgesehen. Außerdem 6 Blöcke bei `0x8005444C`: eine Psy-Q-Routine, die sich beim ersten Aufruf selbst umschreibt (Text-Wächter greift, korrekt).
- Werkzeug: `tools/capture_test.sh --report` kopiert Laufbericht und Overlay-Aufzeichnungen nach `<ausgabe>/run/`.

### Eingabe: Multitap
- Mit `multitap = true` (Testvorlage von ITF 1) reagiert ITF 2 im Titelmenü nur aufs Steuerkreuz, nicht auf START, Kreuz oder Kreis. Die Pad-Daten kommen an (gehaltener Zustand `0x8008FB14`), aber die Auslöse-Bits (`0x8008FB10`) werden nur für Spieler gebildet, deren Eintrag (`0x800A7F34 + n·0x170`, Wort 0) Bit `0x100` trägt. Das setzt die Pad-Auswertung ab `0x8003BEF0` nicht, solange der Multitap steckt. Ohne Multitap ist das Bit gesetzt und alles läuft.
- Offen: Auf echter Hardware unterstützt ITF 2 den Multitap (4 Spieler). Die Multitap-Emulation der Runtime gegen Beetle prüfen, bevor ITF 2 mit Multitap ausgeliefert wird. Bis dahin ITF 2 ohne Multitap testen.

### Event-Durchlauf (Dev-Build, `PSX_OVERLAY_AUTOCOMPILE_OFF=1`, ohne Multitap, 175 000 Frames)
Angespielt über Debug-Server und Skript (Arcade, P1, je Event bis zum Ausscheiden): 100 m, Weitsprung, Stabhochsprung, Hammer, Speer, Gewichtheben, Turmspringen, 50 m Freistil, Pferdsprung, 1 km Zeitfahren, Bahnsprint (folgte nach Qualifikation im Zeitfahren), Kanu, dazu OPTION mit Untermenüs und CHALLENGE (dieselben Event-Module). Alle Module laden und laufen, keine Abstürze, keine Bildfehler auf den Screenshots.
Nicht erreicht: `ENDING` (Arcade ganz durchspielen) und `T_HOSOE`/`T_KAKITI`/`T_OJIMA`/`T_SIGURA` (Zugang unbekannt). Sie sind AOT-übersetzt, aber nicht im Lauf geprüft.

Laufbericht: Interpreter gesamt 3,7 Mio. Instruktionen, davon fast alles OpenBIOS-Kernel-RAM (wie vorgesehen) und 6 Blöcke der selbstmodifizierenden Psy-Q-Routine. **Overlay: 8 Adressen, 3 310 Aufrufe im Interpreter**:
- `0x800B0EAC` (1×, Moduleinstieg beim allerersten Laden, bevor die Einheit gültig ist)
- SBOARD `0x800B81EC`, `0x800C4944`, `0x800C4A24`, `0x800C4F5C`, `0x800C509C`; JAVELIN `0x800B8F1C`; LONGJUMP `0x800B94B4`

Die sieben Modul-Adressen sind Ziele von switch-Sprungtabellen in fünf Tabellen (SBOARD `0x800D2120`, `0x800D24B0`, `0x800D24C8`; JAVELIN `0x800C0864`; LONGJUMP `0x800C03D0`). Alle haben dieselbe Form: `sltiu; beqz; <unabhängiger Befehl im Delay-Slot, z. B. move $22,$7 oder sw $ra>; lui; addiu; sll; addu; lw; nop; jr`. Die Tabellenerkennung kannte nur `sltiu; beq; nop; sll` und `sltiu; beq; lui(Delay-Slot); addiu; sll`. Dadurch blieb die ganze Tabelle unaufgelöst, `jr` wurde zum dynamischen Sprung, und die nicht anderweitig gefundenen Fälle liefen im Interpreter.

**Behoben in psxrecomp (Erkennung verallgemeinert, nicht per Profil-Eintrag):** Die Form mit belegtem Delay-Slot wird akzeptiert, wenn der Befehl dort kein Sprung ist und weder Index, Guard noch Basisregister schreibt (er läuft auf beiden Pfaden). Geändert in beiden Erkennungen, die gleichlaufen müssen: `recompiler/src/function_analysis.cpp` (`resolve_exact_bounded_jump_table`, erzeugt den Code) und `tools/compile_overlays.py` (`_find_jump_table_targets`, Walk und Klassifikation). Tests: `reachable_discovery_test` (C++, Form plus 4 Ablehnungsfälle) und `tools/tests/test_overlay_jump_table_delay_slot.py` (neu, in CTest). Wichtig: Nur die Python-Seite zu ändern reicht nicht. Die Fälle stehen dann zwar im Walk, aber der C++-Recompiler erzeugt weiter einen dynamischen Sprung.

**Ergebnis nach Neubau** (SBOARD, Speer, Weitsprung erneut angespielt, 33 400 Frames): Overlay im Interpreter **1 Adresse, 1 Aufruf** (vorher 8 / 3 310). Übrig ist nur `0x800B0EAC`: der allererste Moduleinstieg, bevor die Einheit gültig ist. Vorbestehender Fehlschlag ohne Bezug zur Änderung: `test_overlay_no_split_guard.py::test_root_policy_is_part_of_the_cache_namespace` schlägt auch auf dem alten Stand fehl.

### Rauchtest ITF 2
- `games/itf2000/tests/race100.txt`: Arcade-100m mit P1 (ohne Multitap). Titel → START → Land START → Name X, START → 100m X → Konfiguration START (Frame 3350, die Seite erscheint bei 3300). Startschuss bei Frame 5950, ab 5960 900 Frames O/□ im 3-Frame-Takt. Der Lauf zeigt Rennen, Replay, Ergebnis, Punkte und neuen Rekord.
- `tools/smoke_test.sh` liest das Frame-Fenster jetzt aus der Skriptzeile `# smoke: from=N to=N` (ITF 2: 2600–8400). Ohne diese Zeile bleibt es bei 3000–6600 (race4: 7100), ITF 1 ist unverändert.
- Referenz aufgenommen (Release-Build, Software und OpenGL, je 118 Dateien: Bilder alle 50 Frames plus WAV), danach zweimal bestanden.
- Beobachtung: Dev- und Release-Build liefern bei gleichem Skript nicht dieselben Bilder pro Frame (das Intro liegt im Release etwas verschoben). Jeder Build für sich ist deterministisch. Die Referenz gilt nur für Release, wie bei ITF 1. Ursache noch nicht untersucht.

### Eingabearten ITF 2
Erfasst über die CONFIGURATION-Seite vor jedem Event (Arcade, P1; Spiel für jedes Event frisch gestartet). Jede Aktion hat zwei gleichwertige Tasten. ○/□ entspricht RUN1/RUN2, △/× entspricht JUMP1/JUMP2 aus OPTION → KEY.

| Event | Belegung |
|---|---|
| 100 m | RUN ○□ (hämmern), FINISH △× |
| Weitsprung | RUN ○□, JUMP △×, LANDING △× |
| Stabhochsprung | RUN ○□, JUMP △×, RELEASE △× |
| Hammerwurf | TURN ○□, THROW △× |
| Speerwurf | RUN ○□, THROW △× |
| Gewichtheben | CLEAN ○□, TIMING △×, JERK ○□ |
| Turmspringen (SPRINGBOARD) | TAKE OFF △×, FLIGHT ○□, ENTRY △× |
| 50 m Freistil | SWIM ○□, FINISH △× |
| Pferdsprung | JUMP ○×, COMMAND ○× / △□ (Tastenpaare) |
| 1 km Zeitfahren | PEDAL ○□, FINISH △× |
| Bahnsprint (Rad) | PEDAL ○□, UP △, DOWN ×, FINISH △× |
| Kanu | PADDLE ○□, FINISH △× |

- Neu gegenüber ITF 1 sind reine Timing-Aktionen (TIMING beim Gewichtheben, FLIGHT/ENTRY beim Turmspringen, COMMAND beim Pferdsprung) und Einzeltasten mit Richtung (Bahnsprint UP/DOWN). Kein Event nutzt das Steuerkreuz.
- **Analog-Stick:** Die Pad-Auswertung (`0x8003C17C`) nimmt bei Analog-IDs (außer 0x53) die Bytes LX/LY in den Spieler-Eintrag (+0x2C/+0x2D) und macht daraus Steuerkreuz-Bits, erst bei starkem Ausschlag (< 0x1A bzw. ≥ 0xE7, etwa 80 %). Der rechte Stick wird nicht ausgewertet. Kein Event-Modul liest die Stick-Bytes direkt (Scan aller Module nach Lesezugriffen auf +0x2C/+0x2D und die absoluten Adressen; die Treffer bei `0x7F60` sind Sinustabellen). Laufzeittest: Stick nach unten bewegt den Cursor im OPTION-Menü um einen Eintrag.
- Folgerung: Analogmodus bringt im Spiel nichts außer Menünavigation per Stick. Er stört aber auch nicht, anders als bei ITF 1 (ITF 1 ignoriert Pads im Analogmodus). Jede Konfigurationsseite und OPTION haben einen Punkt VIBRATION, ITF 2 nutzt also den DualShock-Motor.
- Werkzeug: Stick-Achsen lassen sich per Debug-Server setzen (`set_input` mit `pad_type` 1 und `lx`/`ly`/`rx`/`ry`).

### Vibration ITF 2
- Kein eigener Code nötig. Die psxrecomp-Runtime liest jede VBlank die DualShock-Motoren aus dem SIO-Protokoll (`sio_get_pad_rumble`, Motorzuordnung per Befehl 0x4D) und gibt sie über die Haptik-Schicht an `SDL_GameControllerRumble` weiter: großer Motor → tiefe Frequenz (0–255 auf 0–65535), kleiner Motor → hohe Frequenz voll an/aus. Mit `PSX_RUMBLE_TRACE=1` steht jede Änderung im Log.
- Messung mit `race100.txt` (Dev-Build, Frames bis 8400) und Trace: ITF 2 schaltet für P1 abwechselnd den großen Motor (255) und den kleinen Motor (1), je 29-mal. Im digitalen und im Analogmodus ist die Folge identisch. Die Runtime meldet sich auch im digitalen Modus als DualShock mit Konfigurationsmodus, deshalb läuft Rumble dort auch. Die Voreinstellung `default_mode = "digital"` kann also bleiben.
- Abschalten geht im Spiel selbst (OPTION → VIBRATION, pro Spieler, und auf jeder CONFIGURATION-Seite). Eine eigene Runtime-Einstellung dafür gibt es nicht.
- Am echten Gamepad bestätigt (Nutzertest, Release-Build, Linux, 8BitDo Ultimate 2 Wireless, SDL 3.4.18): Das Pad vibriert im 100-m-Lauf, SDL nimmt die Befehle ohne Fehler an.
- Nicht geprüft: Android.

### Plattform-Builds (Windows, Android)
- **Windows:** Der LTO-Link von ITF 2 brach mit MinGW (GCC 16.2.1) ab: `lto1: error: two or more sections for .gnu.lto_psx_ov_static_ranges_02413.4840`. Ursache ist die Overlay-Verteilerdatei `generated/overlays_static.c` mit rund 37 000 statischen Tabellen in einer Übersetzungseinheit (`-Wa,-mbig-obj` ist schon gesetzt und hilft nicht). Lösung in `games/itf2000/CMakeLists.txt`: unter MinGW nur diese Datei mit `-fno-lto`, alles andere bleibt LTO. Linux und Android sind nicht betroffen (Android baut ohnehin ohne LTO). Build rund 50 s.
- Windows unter Wine (Software-Renderer, EXE direkt, race100 Frames 2600–8400): **bitgleich** zur Linux-Referenz, 117 Bilder plus Ton, 27 s. ITF 1 neu gebaut (die Windows-EXE war von vor dem GLES-Port): ebenfalls bitgleich.
- ITF 1 neu erzeugt, um zu prüfen, ob die Sprungtabellen-Änderung dort etwas ändert: `generated/` ist Datei für Datei identisch.
- **Android:** `android/build/ITF-Collection.apk` (169 MB) mit beiden Spielen für arm64 und x86_64. Debug-APK nur arm64: 85 MB.
- `tools/android/device_test.sh` kann jetzt `--itf2000`. Das Frame-Fenster kommt wie beim Rauchtest aus der Skriptzeile `# smoke: from=N to=N`. Neu `games/itf2000/tests/settings-nearest.toml`.
- Gerätetest ITF 2 auf dem Xiaomi Pad 6 (Android 14, OpenGL ES, interne Auflösung 1×): Lauf vollständig, 117 Bilder, 102 s. **Ton bitgleich**, die Spiellogik rechnet also exakt wie am Desktop. 19 Bilder weichen ab, 8 davon (Frames 2600–2950, Event-Auswahl) liegen über der Toleranz (400 Pixel je Bild). Die Abweichungen sitzen nur in halbtransparenten Ebenen (durchscheinender Hintergrundtext „SELECT EVENT“, eingezoomtes „100m“), fast alle um ±1, rund 1 000 Pixel je Bild. Die übrigen 11 Bilder haben 1–5 Kantenpixel. Vermutlich rundet die Adreno-GPU beim Mischen halbtransparenter Flächen anders als die Radeon, ähnlich dem Fall der nicht geditherten Farben aus Phase 6c. Noch nicht untersucht.
- **Ursache der Abweichung bei Halbtransparenz (untersucht am Desktop, llvmpipe zeigt dieselben 8 Bilder wie das Pad):**
  1. Nicht geditherte Primitive tragen mit `PSX_GL_QUANTIZE_UNDITHERED=3` (Standard aus Phase 6c) 8-Bit-Werte in die VRAM-Fläche. Die PS1 speichert nur 5 Bit. Beim Mischen B/2+F/2 mit ungerader 8-Bit-Summe liegt das Ergebnis genau auf x,5, und jede GPU rundet anders. Mit `=1` (5 Bit wie die PS1) sind die Bilder 2600–2800 zwischen Radeon und llvmpipe bis auf Kantenpixel gleich.
  2. `apply_psx_blend` mischt mit dem Faktor 128/255 statt 0,5. Das hält das Ergebnis auf 5-Bit-Ebene richtig (Kommentar im Code), erzeugt aber 8-Bit-Zwischenwerte nahe x,5. Die Anzeige zeigt diese 8-Bit-Werte ungerundet. In den Bildern 2850–2950 (grüne Überblendung, „100m“) bleiben deshalb auch mit `=1` rund 900 Pixel mit ±1.
  - Ohne Dual-Source (`PSX_GL_NO_DUAL_SOURCE=1`) ist das Ergebnis gleich, der Dual-Source-Pfad ist nicht die Ursache.
- **Behoben (Entscheidung „5 Bit in VRAM und Anzeige“, docs/DECISIONS.md):** In `psxrecomp/runtime/src/gpu_gl_renderer.c`:
  1. `PSX_GL_QUANTIZE_UNDITHERED` steht standardmäßig auf 1 (5 Bit wie die PS1, vorher 3). Die VRAM-Fläche enthält damit nur noch k·8.
  2. Der Present-Shader schneidet bei der 15-Bit-VRAM-Anzeige jeden Quelltexel auf 5 Bit, **bevor** gefiltert wird (nearest und bilinear dann im Shader, bikubisch und Flächen-Mittelung über dieselben Abgriffe). Nur mit Dithering an, nur wenn der GL-Renderer selbst rastert (`gr_backend() == GR_BACKEND_OPENGL`). Ohne Dithering bleibt die volle Farbtiefe (Echtfarbe als Verbesserung). 24-Bit-Videos, Halte-Bild und Stereo unberührt. Abschalten zur Diagnose: `PSX_GL_PRESENT_5BIT=0`.
  - Radeon gegen llvmpipe (Frames 2600–3000): vorher 7 046 abweichende Pixel, nur Anzeige-Rundung 1 222, beides **186**.
  - Xiaomi Pad 6: ITF 2 **173 statt 9 280 Pixel**, Ton bitgleich. Übrig sind Kantenpixel und das einzoomende „100m“ (Bilder 2850/2900 mit 58/55 Pixeln ±8, knapp über der Grenze von 32). Dort entscheidet die Gleitkomma-Interpolation der GPU über eine 5-Bit-Stufe, gleiche Klasse wie die Kantenpixel. Tablet und llvmpipe zeigen exakt dieselben Pixel. ITF 1 auf dem Pad: 98 Pixel, alles in der Toleranz (vorher rund 1 100).
  - Rauchtest-Referenzen beider Spiele neu aufgenommen (die Anzeige ist jetzt 5 Bit), danach bestanden. Gerätetest-Referenzen ebenso neu.
  - Hinweis: Der Rauchtest-Lauf „software“ ist wegen des Capture-Modus OpenGL (siehe „Befund: Capture erzwingt OpenGL“). Der echte Software-Renderer ist von der Änderung nicht betroffen.
  - Gerätetest-Toleranz auf 64 Pixel mit mehr als ±1 je Bild angehoben (docs/DECISIONS.md). Danach ITF 2 auf dem Pad: **bestanden** (0 Bilder außerhalb). `device_test.sh` schreibt jetzt nach `build/device-test/<spiel>-<test>/`, vorher überschrieben sich die Spiele gegenseitig.
  - Mit der neuen Runtime neu gebaut: Windows beide Spiele (ITF 2 unter Wine bitgleich zur neuen Referenz), Release-APK mit beiden Spielen (169 MB).

## Phase 7b – Collection fertigstellen (2026-12-08, in Arbeit)

### Launcher
- Launcher und Paketskript kannten ITF 2 schon (`launcher/src/games.h`, `tools/package.sh`). Jedes Spiel läuft als eigener Prozess; ein Wechsel ist Spiel beenden → Menü → anderes Spiel. Speicher, Audio-Gerät und Controller-Zustand eines Spiels enden mit seinem Prozess.
- Neu: Ist nur ein Spiel installiert, startet der Launcher es ohne Menü direkt, und mit dem Spiel endet die Collection (PLAN „Ein Spiel → direkt ins Spiel“).
- Neu für Tests: `--autostart itf1996,itf2000` startet die Spiele nacheinander, dazwischen zeigt der Launcher kurz sein Menü. In den Argumenten nach `--` wird `{id}` durch die Spiel-ID ersetzt.
- Sechs Wechsel hintereinander (ITF 1 → ITF 2 → …, je bis Frame 4010): alle mit Exit-Code 0, 59 s.

### Pakete
- `tools/package.sh` mit beiden Spielen: Linux-Ordner 62 MB, AppImage 22 MB, Windows-Ordner 139 MB (ZIP 47 MB, von Hand gepackt). Android: ein APK mit beiden Spielen (169 MB, arm64 und x86_64), siehe Phase 7.

### Collection-Test (`tools/collection_test.sh`)
Frische Kopie des Linux-Pakets, Spiele mit Testvorlage, disc.cfg und leeren Memory Cards. Vergleich mit den Rauchtest-Referenzen (nur die dort genannten Bilder):
- `both`: Launcher → ITF 1 (100 m) → Menü → ITF 2 (100 m): beide bitgleich (73 und 117 Bilder).
- `only1` / `only2`: nur ein Spiel installiert, Direktstart, bitgleich.
- `add2`: erst nur ITF 1 (legt Memory Cards an), dann ITF 2 dazu und gespielt: ITF 2 bitgleich, Memory Cards von ITF 1 unverändert.
- Alle vier bestanden.

### Abweichung: Android-Startseite
- Unter Android bleibt die Startseite auch mit nur einem Spiel stehen. Dort werden Disc gewählt und die Touch-Steuerung eingestellt; ein Direktstart würde beides verstecken. Fehlende Spiele zeigt sie als „nicht in dieser Installation“.

### Gemeinsame Einstellungen
- Die Runtime verankert `settings.toml`, `input.ini` und `keybinds.ini` fest am Ordner der Spiel-EXE. Abweichung von PLAN (`config/shared.toml` plus `config/<serial>.toml`): Die Runtime liest keine geschichtete Konfiguration. Deshalb gleicht der Launcher ab (docs/DECISIONS.md, 2026-12-08): `config/settings.toml`, `config/input.ini` und `config/keybinds.ini` gehen vor dem Start ins Spiel und danach zurück. Gemeinsam sind `[video]`, `[audio]`, `[hotkeys]` und `[controller]`; pro Spiel bleiben Multitap und Pad-Modus.
- Collection-Test `both`: Ein Merkmal in ITF 1 (`[hotkeys] fast_forward_mode`) kommt über `config/` bei ITF 2 an. ITF 1 behält `multitap = true`, ITF 2 `multitap = false`, `config/` enthält kein `multitap`. Alle vier Fälle bestehen weiter bitgleich.
- Android: `SharedSettings.java` mit denselben Regeln (Ausgabe für Beispieldateien gleich wie C++). Auf dem Xiaomi Pad geprüft (Debug-APK, per `run-as`): Eine Einstellung in ITF 1 kam beim Start von ITF 2 an, eine Änderung in ITF 2 beim nächsten Start von ITF 1. ITF 1 behielt `multitap = true` und `p1_mode = "digital"`, `files/config/` enthält beides nicht.
- Gefunden: `multitap = false` für ITF 2 steht nur in der Testvorlage (`games/itf2000/tests/settings.toml`), nicht in `games/itf2000/game.toml`. Ohne eigene Einstellung startet ITF 2 mit Multitap (Runtime-Standard), dann geht START im Titelmenü nicht (siehe „Eingabe: Multitap“). Behoben: `games/itf2000/game.toml` hat jetzt `[controller] multitap = false` (Runtime: `multitap_default`; eine eigene settings.toml geht vor). Der Collection-Test `only2` löscht dafür die `multitap`-Zeile aus der Testvorlage. Er besteht, und mit der alten game.toml weichen 115 von 117 Bildern ab. ITF 2 ist damit bis zur Prüfung der Multitap-Emulation ein 2-Spieler-Spiel. Die game.toml wird nur bei einem Build in die Build-Ordner kopiert; für die vorhandenen Builds (Linux, Windows, Android) habe ich sie von Hand kopiert. Das APK auf dem Tablet hat noch die alte.
- Nicht geprüft: echter Ton beim Wechsel (Tests laufen stumm), Controller-Zuordnung über einen Wechsel hinweg (braucht Gamepad).

## Phase 8 – Grafikverbesserungen (2026-12-08 bis 2026-12-09, abgenommen)

### Spielmenü
- recomp-ui nimmt das große Spielmenü von sich aus nur bei Spielen mit mehreren Discs (`p_attach`: `default_selection`). `shared/menu/itf_game_menu_android.c` (bis 2026-12-29 `itf_game_menu.c`, seitdem nur noch Android; am Desktop `itf_game_menu.cpp`) meldet den recomp-ui-Anbieter beim Programmstart selbst an (`psx_menu_set_provider`), dann gilt die Sperre nicht. Keine Änderung an recomp-ui.
- Danach standen interne Auflösung, PGXP, CRT-Filter, Scanlines, Glättung und Texturfilter auf „Unavailable“. Ursache in psxrecomp (auch upstream): Diese Optionen sind keine Mods mehr, sondern Spielereinstellungen (`settings.toml`, `host_enhancements.h`; die alten Pakete stehen in `mod_runtime.cpp` als `kFormerSettingMods`). Die Menüzeilen der Runtime (`ovl_look_*` in `main.cpp`) suchten sie aber weiter im Mod-Katalog.
- Behoben auf unserem psxrecomp-Zweig: Die acht Grafikzeilen lesen und schreiben die Spielereinstellungen und speichern sie wie der Launcher. Live: Glättung, Texturfilter, Scanlines, Antialiasing, Dithering, interne Auflösung (über `psx_video_apply_live`). Nach dem Schnellneustart: CRT-Filter, PGXP (Geometriekorrektur und perspektivische Texturen zusammen, wie die alte Migration). Werte für den Zeichen-Thread legt der Haupt-Thread in Atomics ab. Test `test_menu_launcher_callbacks.py` angepasst.
- Vom Nutzer am Desktop geprüft (ITF 1): alle Zeilen verfügbar, Umschalten wirkt, 5x live, CRT nach Neustart. Rauchtest unverändert grün.
- Zwei psxrecomp-Tests (`test_menu_exit_teardown.py`, `test_netplay_rb_session_reset.py`) laufen hier nicht: Ihre Hilfsprogramme übersetzen mit den lokalen Compilern nicht. Sie betreffen nicht geänderte Dateien.
- Touch im recomp-ui-Menü: Der Anbieter verarbeitete nur Tastatur und Gamepad. Seit ITF das recomp-ui-Menü statt des Ersatzmenüs nutzt, ging Touch deshalb nicht mehr. Jetzt reicht `psx_menu_provider_imgui.cpp` Finger und linke Maustaste als Touch-Maus an ImGui weiter: Tippen löst beim Loslassen aus, Ziehen scrollt und löst nichts aus. Unter Android ist die Touch-Ansicht an (`RECOMP_RUNTIME_UI_PRESENTATION_TOUCH_FRIENDLY`). Vom Nutzer auf dem Tablet geprüft (2026-12-08).

### Phase 8 – Eingang `game` und FSR geprüft
- Der .pfx-Eingang `game` (Spielbild in Renderauflösung) hat in psxrecomp einen eigenen GL-Test `gl_pfx_game_input_test` (`runtime/tests/test_gl_pfx_game.c`). Ergebnis: 49 Prüfungen ohne Fehler, auf dem Aufrufer- und dem Render-Thread.
  - Bei Skalierung 2 hat `game` 640×480, und eine Kopie davon ist bytegleich mit dem Normalbild.
  - Nach einem Live-Wechsel auf Skalierung 1 hat `game` 320×240, das Fenster bleibt 640×480.
  - `shaders/fsr.pfx` lädt beide Pässe und glättet die Treppenkanten bei 1x im 640×480-Fenster sichtbar, ohne Unschärfe.
- Ältere Fehler der GL-Testgerüste in psxrecomp sind behoben. Alle 21 GL-, Vulkan- und Post-Effekt-Tests bestehen jetzt.
  - Die Testskripte `run_gl_*.py` kennen jetzt den Include-Pfad `recomp-presentation-core/include`.
  - `frame_gen.c` ist in `run_gl_render_thread.py` bedingt eingebunden, weil Upstream die Bildgenerierung entfernt hat.
  - Gemeinsame schwache Testdoubles stehen in `tests/gl_fixture_runtime_doubles.c` (Capture, Breitbild, Latenzring, Zyklen, Zusatz-Slot).
  - Die Fixture-Tests laufen auch mit dem geteilten System-SDL3; bisher verlangten sie das statische.
  - `gl_dithering_test`: Seit unserem Commit d7638fcb („5 Bit in VRAM und Anzeige“) wird bei gelöschtem Dither-Bit auf 5 Bit gekürzt, statt dem Modus „aus“ zu gleichen. Die Erwartung prüft jetzt genau das.
  - `gl_hd_texture_pack_test`: Die Prüfungen von Smooth motion sind entfernt, weil die Bildgenerierung zurückgebaut ist.
  - `vk_depth24_authority_test`: Es fehlten zwei Variablen für die Backdrop-Streckung.
  - `disasm_test` bindet den MIPS-Decoder-Core an.
- Vom Nutzer so entschieden (2026-12-08): Die übrigen Upstream-Fehler der psxrecomp-Suite bleiben offen. Ein Gegenlauf ohne unsere Änderungen zeigt, dass keiner davon von uns kommt. Die Suite lief auf diesem Linux-Rechner mit 491 Tests:
  - Nicht gebaut (21 Ziele): `depth24_present_hold_exec_test`, `gpu_textured_dot_nw_shift_exec_test`, `isc_store_test`, `memory_cd_register_mirror_test`, `missing_sbi_report_test`, `netplay_snap_ring_test`, `pgxp_untracked_store_test`, `pgxp_write_owned_store_test`, `psx_guest_cycle_scale_gate_test`, `psx_ram_runtime_map_test`, `render_pass_abort_test`, `render_pass_freeze_test`, `render_pass_ot_test`, `restore_edge_irq_replay_test`, `same_thread_rfe_k0_mode0..3`, `uncharged_span_test`, `ws_local_view_margin_test`, `ws_shared_split_ui_exec_test`. Ursachen: fehlende Includes (`recomp_image`, `recomp_mod/sha256.h`, `render_pass_replay.hpp`), `timespec_get` ohne C11-Modus und fehlende Symbole beim Linken.
  - Fehlgeschlagen (36): `break_guest_vector_interp_test`, `build_manifest_test`, `codegen_host_handover_launcher_test`, `debug_input_route_test`, `display_history_test`, `display_ring_capture_test`, `execution_profile_test`, `gpu_gp0_history_guard_test`, `gpu_native_submission_test`, `gpu_render_pass_provenance_test`, `interp_mod_entry_guards_test`, `launch_disc_path_test`, `linux_tcc_bundle_smoke_test`, `menu_exit_teardown_test`, `mod_netplay_missing_plugin_test`, `mod_netplay_missing_renderer_test`, `mod_netplay_option_renderer_missing_test`, `mod_netplay_profile_options_test`, `mod_runtime_cache_test`, `mod_runtime_test`, `netplay_input_hist_test`, `observation_time_policy_test`, `overlay_compile_arch_test`, `overlay_compiler_path_test`, `perf_campaign_test`, `persisted_settings_paths_test`, `present_skip_cadence_guard_test`, `raw_ram_writers_test`, `resident_preparation_whole_job`, `rewind_toggle_combo_test`, `savestate_status_protocol_test`, `segment_miss_wiring_test`, `sio_jogcon_protocol_test`, `sio_negcon_protocol_multitap_test`, `sio_negcon_protocol_test`, `spu_block_audio`.
- Der Capture-Modus nimmt das Bild vor Post-FX auf und taugt nicht zum Prüfen von Shadern.

### Phase 8 – FSR im Spielmenü
- Die neue Menüzeile „Upscaling“ ist `PSX_MENU_SESSION_POST_SHADER = 15` (`PSX_MENU_HOST_HAS_POST_SHADER_ROW`), in psxrecomp und recomp-ui. Sie speichert `video.post_shader` als `""`, `"builtin:fsr"` oder `"builtin:sharpen"` und lädt die Kette sofort neu. Eine eigene `.pfx`-Datei zeigt die Zeile als „Off“.
- Fehler aus unserem Commit 5d3eb871 behoben: `ovl_look_row` rechnete den Tabellenindex als `setting - 6`. Weil der Wert 13 unbelegt ist, lag Dithering (14) hinter dem Tabellenende. Die Tabelle ordnet jetzt jede Zeile ausdrücklich ihrer Einstellung zu.
- GL und GLES liefern dasselbe Bild. Der Test `gl_pfx_game_input_test` startet sich selbst ein zweites Mal mit einem OpenGL-ES-3.0-Kontext (Mesa liefert ES 3.2). Normalbild, FSR und Schärfen sind dort pixelgleich zu OpenGL 4.6.
- Im echten Spiel (ITF 1, 1x, `PSX_POST_SHADER=builtin:fsr`) meldet das Log „post shader 'builtin:fsr' (2 passes)“.

### Phase 8 – Grafik-Presets
- psxrecomp: `graphics_presets.h/.cpp` liest die Datei (toml11, alles oder nichts; ohne Datei keine Zeile). Menüzeile `PSX_MENU_SESSION_PRESET = 16` (`PSX_MENU_HOST_HAS_PRESETS`), dazu am Ende von `PsxMenuHost` `preset_count` und `preset_label`. Ein Preset setzt die Look-Zeilen wie von Hand; Werte ohne eigene Zeile gehen direkt in die Einstellungen. Ändert es eine Zeile, die erst nach Neustart wirkt, zeigt das Menü das an. Im Netplay ist die Zeile gesperrt.
- Die Datei wird beim ersten Sitzungsstart geladen (Log „graphics presets: 4“), nicht schon im Disc-Auswahlbildschirm.
- Fehler aus unserem Commit 5d3eb871 behoben: `mh_session_enabled` sperrte alle Zeilen, sobald der Grafikkatalog fehlte, auch Fenstergröße, Lautstärke, Port, Disc wechseln und Neustart. Jetzt gilt die Sperre nur für die Grafikzeilen.
- Launcher (`launcher/src/graphics_presets.cpp`) und Android (`GraphicsPresets.java`) haben je einen kleinen Leser nur für dieses Dateiformat, ohne toml11. Sie schreiben in die gemeinsame `settings.toml`; gibt es sie noch nicht, werden die gemeinsamen Teile der `settings.toml` eines Spiels zur Grundlage. Test: `launcher_presets_test` gegen die echte Datei.
- Verteilt wird die Datei von den CMakeLists beider Spiele (neben die EXE), von `tools/package.sh` und von `tools/build_all.sh` (APK-Assets).

### Phase 8 – Tonaussetzer auf dem Tablet
- Meldung des Nutzers: Ton stockt auf dem Pad 6 mit Preset „Handy“ (2x + FSR 1). Androids Mixer zählte etwa alle 15 s einen Unterlauf.
- Gemessen mit `PSX_FPS_TELEMETRY=1` (Testbau, im Release-APK nicht gesetzt): 2x + FSR dauerhaft 39–40 fps (0,80x), 2x + Schärfen 50 fps (1,00x), ebenso 1x ohne Nachbearbeitung. Das Spiel lief also langsamer als Echtzeit; es entstand zu wenig Ton. Der Tonpfad ist nicht schuld: Ein größerer AAudio-Puffer (2048 statt 882 Samples) änderte nichts und wurde wieder entfernt.
- Folge: „Handy“ nutzt Schärfen (DECISIONS). Unter Android rechnet ein Thread Spiel und Grafik (`SDLThread` ~70–80 % eines Kerns); Last auf der GPU bremst dort direkt das Spiel.
- Nebenbefunde: Der Tonstrom läuft mit 44,1 kHz, das Gerät mit 48 kHz (Mixerweg statt Low-Latency). Der SDL3-Teil von psxrecomp reicht die angeforderte Puffergröße nicht an SDL weiter (`psx_sdl_audio.cpp`); am Desktop ohne Folgen, weil SDLs Vorgabe gleich ist. Das Panel kann 50 Hz, die Runtime taktet auf 144 Hz mit Wanduhr.
- FSR-Stufen (DECISIONS): `fsr_balanced` (0,75) und `fsr_performance` (0,5). GL- und GLES-Bild stimmen überein (`gl_pfx_game_input_test`). Die Bildrate auf dem Pad 6 ist noch nicht gemessen.
- Bestehende Baufehler im psxrecomp-Runtime-Ordner, unabhängig von Phase 8: 15 Testziele bauen nicht (u. a. fehlende Header `render_pass_replay.hpp`, `recomp_mod/sha256.h`); `menu_exit_teardown_test` und `menu_launcher_callbacks_test` scheitern an `host_overlay.c` (`readlink`, `sigprocmask` ohne Deklaration). Mit und ohne die FSR-Änderung gleich.

### Phase 8 – Widescreen ITF 1 (Zwischenstand)
- Aufbau: Plugin `itf.widescreen` (`shared/video/itf_widescreen.c`) im Paket `itf.enhancement.widescreen` (Format 6, Kanal `experimental`, aus). Das Feld `channel` je Feature braucht `format_version = 6`, sonst ignoriert die Runtime das Manifest. Testläufe schalten es mit `tools/capture_test.sh --mod-state games/itf1996/tests/mods_widescreen.toml` ein (neue Option; ohne sie startet der Test mit leerer Mod-Auswahl statt der des Build-Ordners).
- Ohne weiteres zeigte psxrecomp auch das Rennen nur 4:3 mit Rändern: ITF hat keine Sprite-Tags, die Szenenerkennung hielt alles für 2D. `[widescreen] gte_game_mode = true` behebt das. Rennen und Stadion sind breit, Titel, Eventauswahl, Hilfetext und Ergebnis bleiben 4:3.
- `auto_screen_x` allein fand nichts, weil ITF auch 256 breit prüft. `psxrecomp-analyze --scan-widescreen` liefert `screen_w_imms`/`screen_h_imms`; damit werden 18 Vergleiche geweitet (`psx_ws_cull_slti`).
- **Offen:** An den neuen Rändern fehlen große Bahn- und Tribünenflächen (schwarze Keile). Ohne Wirkung blieben: `psx_mod_set_native_wide_projection_correction(1)`, PGXP an, die geweiteten Vergleiche. Ursache noch unbekannt: entweder verwirft der Spielcode diese Polygone an einer weiteren Stelle, oder die GPU verwirft sie wegen zu großer Ausdehnung.
- 4:3 bleibt unverändert (Rauchtest bestanden), die 100-m-Zeit im 16:9-Lauf ist gleich (8,44 s).
- **Messung der Löcher (Dev-Build, Debug-Server `ws_census`, `wtrace`):**
  - ITF zeigt 512 Pixel breit, Koordinaten um die Mitte (−256…+256); 16:9 legt je Seite 85 dazu (`x_margin` 85).
  - Die GPU verwirft nichts: kein Polygon ist 1024 oder breiter. Die Bahnkacheln rechts enden bei xmax ≈ 400, obwohl das Bild bis 341 reicht. Sie werden gar nicht abgeschickt.
  - Geschrieben werden die Bahnpakete (RAM 0x000C5000–0x000C7000) vom 3D-Zeichner 0x80077098; aufgerufen per Funktionszeiger aus 0x8006FF10 (Rücksprung 0x8007062C). Ein zweiter Zeichner gleicher Bauart liegt bei 0x8007A40C.
  - Beide Zeichner verwerfen ein Polygon nach `RTPT`, wenn das GTE-FLAG Bit 31 zeigt (`cfc2 $v0,$31` + `bltz`, 36 Stellen). Versuch: diese Sprünge im breiten Modus per `branch_keep_sites` aufheben. Ergebnis: es kommen deutlich mehr übersättigte Polygone an (8 → ~25 je Bild), am rechten Rand aber kein zusätzliches, das Bild bleibt gleich. Wieder entfernt.
  - Zwischenschluss damals: Die Auswahl passiert vor dem Zeichner.
- **Weitersuche (Schreibspur auf 0x800BA090, die der Modellzeichner 0x8006FF10 vor jedem Aufruf beschreibt; `ra` zeigt den Aufrufer):**
  - Je Bild etwa 46 Modelle aus 0x80055E90 (8 zufällig gesetzte Deko-Objekte, ohne Prüfung), 0x80055478 (11+4), 0x8005606C, 0x80055AD4 und 0x80030634 (je ein festes Objekt, ohne Prüfung). Der Modellzeichner selbst zeichnet jedes Modell ganz.
  - 0x80055478 wählt Stadionteile in zwei Stufen aus: zuerst Bitmasken einer vorberechneten Sichtbarkeitstabelle je Kameraposition (0x800970B4; kein Bit → Sprung 0x80055564 zum Verwerfen), dann ein Kugeltest im Bildraum (Mittelpunkt ± Radius gegen ± Halbbreite, `lh $a2, 0($s5)` bei 0x800556BC lädt 256).
  - **Übernommen:** `clip_edge_x_load_sites = ["0x800556BC"]`, `clip_edge_width = 256`. Die Tribüne oben links ist danach vollständig.
  - **Verworfen:** Masken umgehen (`branch_keep_sites` 0x80055564): Dann erscheinen Anlagen anderer Disziplinen (Sprunggrube, Matte) im Innenraum. Die Masken legen also auch fest, was zur Szene gehört.
  - **Verworfen:** FLAG-Sprünge aufheben, zusammen mit `precise_nclip`, `nclip_exact_sites` (24 `blez` nach NCLIP in beiden Zeichnern, im Plugin gebunden), Projektionskorrektur und PGXP. Links kommen dann übersättigte Bahnkacheln an (xmin −1024), rechts keine einzige; das Bild bleibt gleich.
  - **Offen:** die Bahnlöcher rechts. Die Bahn kommt nicht aus 0x80055478 (dessen Eingriffe ändern dort nichts). Rechts wird sie noch an einer unbekannten Stelle im Zeichner oder davor verworfen. `screen_w_imms` und `projection_correction` haben keine sichtbare Wirkung gezeigt; die Bildbreiten stehen noch in game.toml, die Projektionskorrektur ist wieder entfernt.
- **Ursache der Bahnlöcher gefunden (2026-12-08):**
  - Die Bahn kommt nicht aus 0x80077098, sondern aus der Unterteilung 0x80079F84 (rekursiv, Blätter 0x80079EF8/0x8007A40C, Ecken vorab in den Scratchpad gerechnet).
  - Sie verwirft ein Teilviereck, wenn alle vier Ecken rechts von `OFX + B/2` liegen (0x8007A008), links von `OFX − B/2` (0x8007A03C), dazu oben/unten mit `OFY ± H/2` und nahe Z.
  - `B` und `H` legt der Modellzeichner vor jedem Modell in den Scratchpad (`0x1F800004/8`). Er lädt sie aus 0x800DB284/0x800DB288 (512/240): `lw` bei 0x8006FFC0 und im zweiten Modellzeichner bei 0x800707B0. Die Werte schreibt 0x8006FB34/0x8006FB48; gelesen werden sie auch an anderen Stellen (u. a. 0x800724E4 für die Bildmitte).
  - Beleg: Im Dev-Build per `write_ram` 0x800DB284 = 682 (512 + 2·85) gesetzt. Die Bahn rechts und die Wiese links sind danach fast geschlossen. Nebenwirkung: zwei Läufer wurden weiß. Den Spielwert selbst zu ändern scheidet also aus; geweitet werden darf nur das Laden in den Modellzeichnern.
  - `clip_edge_x_load_sites` passt nicht: Es macht aus `W` nur `W + m` und kennt nur eine Breite (256 für die Tribünen). Hier wird die volle, mittig liegende Breite gebraucht: `B → B + 2m`.
- **Behoben (2026-12-08):**
  - Neuer psxrecomp-Schlüssel `[widescreen.cull] clip_width_load_sites` mit `clip_width`: Eine geladene volle Breite `W` wird im breiten Modus zu `W + 2·Rand`, andere Werte bleiben, bei 4:3 keine Wirkung. Umgesetzt in Codegen, Runtime (`gpu.c`), Dirty-RAM-Interpreter und Overlay-Vorspann, mit Tests und Doku (`docs/WIDESCREEN.md`, `docs/config_schema.md`).
  - ITF 1: `clip_width_load_sites = ["0x8006FFC0", "0x800707B0"]`, `clip_width = 512`. Die Bahn rechts und die Wiese links sind geschlossen.
  - **Senkrechte schwarze Bänder** (Bild 5400/5500 rechts, 5700 unten): keine verworfene Geometrie. Unter jede Rennszene legt das Spiel eine flache Bodenfläche (GP0 0x28) von genau −256…+256. Sie wird jedes Bild bei 0x80054720 (`jal 0x8006EA4C`) eingehängt, Paket 0x80104C54 bzw. +0x18. Das Plugin `itf.widescreen` markiert sie dort per Instruktions-Haken (`[recompiler] mod_instruction_sites = ["0x80054720"]`) mit `gpu_ws_tag_background_prim`; psxrecomp zieht sie im breiten Bild über die volle Breite.
  - Ergebnis 100 m: alle Rennbilder bis zum Rand gefüllt, Zeit unverändert 8,44 s. 4:3-Rauchtest bestanden (ITF 1 und ITF 2, Software und OpenGL).
  - `tools/build_all.sh` schreibt `psxrecomp/overlay_toolchain/` bei jedem Bau neu (Hunderte geänderte Dateien im Submodul). Das gehört nicht in Commits.
  - psxrecomp-Tests: 26 schlagen fehl, unabhängig von dieser Änderung (u. a. `mod_function_replacement_codegen_test`, `mod_immediate_codegen_test` auch ohne sie gegengeprüft). Die betroffenen Tests (`ws_cull_edge_*`, Overlay-Shim, Overlay-Callbacks, Fehler-Exit) laufen.
- **Offen:**
  - Das Event-Menü zeigt im breiten Modus rechts und links Lücken im Kachelmuster. Es zählt wegen der 3D-Figuren als Spielszene. Unverändert gegenüber vorher.
  - Oben rechts im Startbild (Bild 5100) bleibt neben der äußeren Bahn ein kleines schwarzes Dreieck.
- **Alle Events in 16:9 (2026-12-08):** Aufnahmen im Practice-Modus (Titel → PRACTICE, Event-Auswahl ab etwa Bild 3850, je Event einmal RECHTS; Reihenfolge 100 m, Diskus, Stabhochsprung, Speer, Dreisprung, Hammer, Hochsprung, 110 m Hürden, 100 m Freistil, Kugel, Weitsprung). Eingabe: ab Bild 4800 Hämmern mit gelegentlichem X; bei Hürden und Schwimmen erst nach dem Startschuss (Hürden: Schuss bei etwa Bild 5690), sonst nur Fehlstarts. Alle 200 bzw. 50–150 Bilder ein Bild, Randstreifen (je 107 Pixel bei 854 Breite) automatisch auf Schwarz geprüft und Übersichten angesehen.
  - Ergebnis: In keinem Event fehlen in den Spielszenen Flächen an den Rändern. Ergebnis- und Infobildschirme bleiben wie gewollt 4:3.
  - Bekannt bleibt nur die Event-Auswahl (Lücken im Kachelmuster, siehe oben). Die Stichproben können kurze Kameraeinstellungen verpassen.
- **16:10 und Automatik (2026-12-08):** Option `aspect` am Feature `widescreen` (`16:9` Standard, `16:10`, `auto`). Das Plugin liest sie mit `psx_mod_option_value` und setzt `psx_mod_set_fixed_display_aspect`; bei `auto` zusätzlich `psx_mod_set_adaptive_display_aspect(16, 9)` (Fenster zwischen 4:3 und 16:9). Gespeichert wird die Wahl in `mods/state.toml` unter `[feature.values]`.
  - 100 m in 16:10 (768×480, `tests/mods_widescreen_1610.toml`): Ränder sauber, Zeit gleich. Automatik bei 768×480 ergibt pixelgleich dasselbe Bild wie 16:10 fest. 16:9 unverändert.
  - Nicht geprüft: die Anzeige der Auswahl in der Mods-Liste des Spiel-Launchers (nur per Hand bedienbar).


### Phase 8 – Widescreen ITF 2 (2026-12-08)
- **Umsetzung:** Dasselbe Mod-Paket `itf.enhancement.widescreen` (Ziel SLES-02448) mit Option `aspect` (16:9, 16:10, Automatisch). Das Plugin `shared/video/itf_widescreen.c` wird je Spiel mit `ITF_WS_GAME=1996|2000` gebaut; den Hintergrund-Haken 0x80054720 gibt es nur für ITF 1. ITF 2 braucht in `game.toml` nur `[widescreen] gte_game_mode = true`, keine Cull-Anpassungen.
- **Navigation Challenge-Modus** (Testskripte nur im Scratchpad): Titel DOWN (1700) → CHALLENGE START (1760) → Land START (1960) → Name X (2160), START (2360) → Event-Auswahl ab etwa Bild 2650. Die Liste ist ringförmig: 100 m, Weitsprung, Stabhochsprung, Hammer, Speer, Gewichtheben, Kunstspringen, 50 m Freistil, Pferdsprung, 1 km Zeitfahren, Sprint (Rad), Kanu. Je Event n-mal DOWN ab 2920, X bei 3200, Konfiguration START bei 3700, 3D-Szene ab etwa Bild 3850.
- **Ergebnis 16:9, alle 12 Events** (Bilder 3100–8200 alle 150): Randstreifen auf reines Schwarz (Löschfarbe) geprüft. Die Prüfung „fast schwarz“ schlägt in dunklen Hallen (Gewichtheben, Pferdsprung) und Schatten fälschlich an. In keiner Spielszene fehlt etwas, außer beim Kanu.
- **Kanu, offen:** Etwa ab Bild 6550 endet die Uferkulisse (Wald, Startsteg) rechts rund 50 Pixel vor dem Bildrand; dahinter Himmel und Wasserfarbe.
  - Ursache: Objekt-Sichtbarkeitstest 0x8001B360 (EXE, gilt für alle Events), aufgerufen aus der Objektschleife 0x8001B0AC. Seitliche Frustum-Ebenen mit fest eingebauter halber Breite 256: `|H·x ∓ 256·z|` (`sll 8` bei 0x8001B3CC) gegen `r·√(H² + 256²)` (`lui 1` bei 0x8001B398). Ist ein Objekt verworfen, setzt die Schleife Bit 31 im Objektwort; gelesen wird das Bit nur dort (jedes Bild neu gelöscht).
  - Verworfen: die Himmelskuppel im Kanu-Overlay (0x800B4B4C, Tabelle 0x800C64B0) verbreitert, ohne Wirkung; sie ist es nicht.
  - Verworfen: `[[widescreen.cull.keep]]` für beide `slt` (0x8001B3DC rechts, 0x8001B3EC links, Wort 0x0045102A). Die Kulisse ist dann vollständig und die Zeiten gleich, aber Objekte seitlich neben der Kamera werden mitgezeichnet und ragen falsch projiziert ins Bild (Sprint: blaues Band, Zeitfahren: dunkles Band, Hammer: helles Rechteck). Zurückgenommen.
  - Sauber ginge es nur mit einer geweiteten Ebene (256 → 256 + Rand an beiden Stellen). Dafür hat psxrecomp keinen Schlüssel.
- **Kanu behoben (2026-12-08):** Neuer psxrecomp-Schlüssel `[widescreen.cull] frustum_half_width_sites` mit `frustum_half_width`. An einer gelisteten Stelle wird im breiten Modus `sll rd, rt, log2(w)` zu `rt · (w + Rand)` und `lui rt, w²>>16` zu `(w + Rand)²`; bei 4:3 bitgleich. Umgesetzt in Codegen, Runtime, Dirty-RAM-Interpreter und Overlay-Vorspann, mit Tests und Doku.
  - ITF 2: `frustum_half_width_sites = ["0x8001B398", "0x8001B3CC"]`, `frustum_half_width = 256`.
  - Ergebnis, alle 12 Events in 16:9 gegen den Stand davor: Der 4:3-Bereich in der Mitte ist in jedem Bild gleich, Zeiten unverändert. Unterschiede nur in den Randstreifen, dort kommen Objekte hinzu: die Uferkulisse beim Kanu, Tribünenteile beim Sprint und Zeitfahren, Kulisse beim Stabhochsprung, Kunstspringen und Schwimmen. Keine falsch projizierten Objekte wie mit `cull.keep`.
  - Kanu in 16:10 sauber. ITF 1 (nutzt den Schlüssel nicht) bildgleich zu vorher. Rauchtest beider Spiele bestanden.
- **16:10:** 100 m, Hammer, Kanu in 768×480 sauber, Log „itf_widescreen: 16:10 aktiv“.
- **ITF 1 nach dem Umbau** (`ITF_WS_GAME=1996`): Bilder 5100/6000 der 100 m ohne schwarze Ränder, Hintergrund-Haken wirkt weiter.

### Phase 8 – Texturtausch (2026-12-08)
- **Abweichung vom Plan:** Kein eigener Ordner `textures/<serial>/`. psxrecomp bringt das Mod `psx.enhancement.hd-textures` (Plugin `psx.hd-textures`, für alle Spiele, standardmäßig aus) schon mit, und es steckt in beiden Builds. Ordner: `mods/texture-packs/<Spiel-ID>/` mit `dumps/` und `replacements/`, Format wie DuckStation (XXH3-Kennung der Originaltextur und Palette im Dateinamen). Ersatzbilder zeigt nur OpenGL/GLES; Vulkan und Software dumpen nur. Anleitung für Spieler: `docs/TEXTUREN.md`.
- **Dump (Linux):** 100 m mit `Dump textures` → ITF 1: 42 PNGs, ITF 2: 116 PNGs (Trikots, Gesichter, Bahn, Tribünen, Logos, Schrift). Geschrieben wird erst beim Beenden.
- **Austausch (Linux, OpenGL):** Bahntextur `texupload-P4-BC70C13DA1BFF285-…-256x176-P0-15` in 4-facher Größe mit gelben Linien abgelegt. Sie erscheint im Rennen, Tempoanzeigen gleich.
- **Austausch (Android, GLES, Xiaomi Pad 6):** derselbe Test über `tools/android/device_test.sh --mod-state … --pack …` (neu: Mod-Auswahl und Paket für einen Lauf; die Auswahl auf dem Gerät wird gesichert und wiederhergestellt, das Paket danach gelöscht). Paket geladen, Ersatztextur sichtbar wie am Desktop, Ton bitgleich zur Desktop-Referenz.
- **Offen:** Auf Android kommt ein Spieler nicht an den Paketordner (privater App-Bereich). Ein Import über die Startseite (z. B. ZIP per Dateiauswahl) wäre eine eigene Aufgabe. Ein echtes DuckStation-Paket für ITF wurde nicht getestet (keins zur Hand). Die Mods-Liste im Spiel-Launcher wurde nicht per Hand bedient.
- Dumps sind Spielgrafik und kommen nie ins Repo; sie liegen in den Build-Ordnern bzw. im Scratchpad.

### Phase 8 – 60 fps / Bildinterpolation (Prüfung)
- **Ist-Bildrate gemessen** (`tools/capture_test.sh --every 1`, 100 aufeinanderfolgende Bilder, 3D-Szene vor dem 100-m-Start): ITF 1 (Bild 5000–5100) und ITF 2 (Bild 4400–4500) zeigen streng abwechselnd ein neues und ein wiederholtes Bild. Beide Spiele zeichnen also mit **25 fps** bei 50 Hz Ausgabe. Das passt zur Eingabe, die ITF 1 auch nur jedes 2. Bild auswertet (Phase 5).
- **psxrecomp-Stand (Submodul 7063f752):** Die alte Bildinterpolation (Überblendung, Bildverdopplung, Reprojektion) ist entfernt; ihre Schalter sind wirkungslos (`docs/FRAME_RATE.md`). Der Ersatz ist eine **Geometrie-Interpolation** (`docs/FRAME_GENERATION.md`, `runtime/include/presentation_scene.h`): Ein spielspezifischer Szenen-Lieferant meldet je Bild Objekte mit fester Identität, Pose, lokalen Eckpunkten, Texturen und die Kamera; die Runtime zeichnet daraus Zwischenbilder, ohne Spielcode auszuführen. Upstream als „in progress“ markiert, bisher nur ein Lieferant für ein anderes Spiel (nicht im Repo), Bildschirmraten-Modus nur OpenGL mit Render-Thread.
- **Folge für ITF:** Ohne eigenen Szenen-Lieferanten gibt es keine Interpolation. Ein Lieferant hieße: Modell-, Objekt- und Kameradaten beider Spiele für alle Events (Overlays) zurückentwickeln, plus Umgang mit HUD und Ersatztexturen. Das Spiellogik-Timing bliebe unberührt.

### Phase 8 – Texturpaket-Import (2026-12-08)
- Entwurf und Plan: `docs/superpowers/specs/2026-12-08-texturpaket-import-design.md`, `docs/superpowers/plans/2026-12-08-texturpaket-import.md`.
- **stb-Inflate untauglich:** `stbi_zlib_decode_noheader_buffer` meldet bei gültigen Strömen „bad huffman code“ (41 von 120 zlib-Strömen mit dünn besetzten Daten, wie Texturen mit viel Transparenz; ein mit `zip` gepacktes Testpaket scheiterte). Deshalb zlib (`inflateInit2(-15)`); Test `import_zip_zlib_deflate`.
- **Tests:** `launcher_texture_rules_test`, `launcher_texture_import_test` (Linux, und als Windows-.exe unter Wine), `android/tests/run_tests.sh` (Java am PC).
- **Linux:** Testpaket (Bahntextur) als ZIP in eine Kopie von `games/itf1996/build-release` importiert, dann 100 m: 7 von 7 Bildern bitgleich zum früheren Lauf mit Ersatztextur. Die Runtime liest das Paket aus dem Standardordner `mods/texture-packs/SLES-00333`.
- **Android (Pad 6):** Import des ZIP über die Startseite durch den Nutzer; `device_test.sh` ohne `--mod-state`: Ersatzbahn sichtbar, Ton bitgleich.
- **Nicht geprüft:** Systemdialoge am Desktop (der Import lief über dieselbe Funktion ohne Dialog), Ordnerauswahl und Entfernen auf dem Gerät, echtes Windows.
- Am Desktop mit nur einem installierten Spiel gab es zunächst keine Startseite (Direktstart, Phase 7b). Seit 2026-12-09 erscheint sie immer (DECISIONS).
- Nebenbefund 2026-12-09: Nach einem Systemupdate (SDL3 0.4.18 → 0.4.20) brach der Bau in `launcher/build-dev` ab, weil der Cache noch auf die alte `.so` zeigte. Neu konfigurieren (`cmake -S launcher -B launcher/build-dev`) behebt es.

## Phase 9 – Setup-Assistent (2026-12-09 bis 2026-12-10)

Entwurf: `docs/superpowers/specs/2026-12-09-setup-assistent-design.md`, Entscheidungen in DECISIONS (Setup im Launcher, Build-Weg in Python, Quellpaket).

### Windows-Werkzeugpaket von psxrecomp
- `cmake-clang-v1-windows-x64.zip` v1.0.14 (GitHub RetroPortingToolKit/RetroPorting-Toolchains), 209 MB, SHA-256 `28da9742385e7ff875b3d9311e8ed89dbdc84f27b6ecba2bc0d0acc11f6d2b4d`, entpackt ~800 MB. Inhalt: llvm-mingw mit Clang 22.1.8, CMake 3.31.12, Ninja, ccache, busybox, SDL3 und zlib unter `deps/`, `env.bat`. **Kein Python**, obwohl `env.bat` `python\` erwartet.
- Die EXE ist statisch gelinkt, sie braucht nur Windows-System-DLLs.
- **fmt 9.1.0 + Clang 22:** Die Runtime übersetzt `ps1_exe_parser.cpp` und `config_loader.cpp` aus dem Recompiler mit C++20; dort scheitert `consteval`. `-DCMAKE_CXX_FLAGS=-DFMT_CONSTEVAL=` reicht (fmt fragt `#ifndef FMT_CONSTEVAL` ab), kein Eingriff ins Submodul. Der Recompiler selbst (`psxrecomp-game`, C++17) baut ohne Umweg.
- Embeddable-Python von python.org: `python-3.13.11-embed-amd64.zip`, 10,9 MB, SHA-256 `1ec066fb61ba5e8c73e29e048cd07c26850f74585e3a116005135b31b8004890`. Das CLI von psxrecomp braucht nur die Standardbibliothek (ab 3.11).

### Teil 1: tools/build_all.py
- Python-Port von `build_all.sh` (das nur noch eine Hülle ist), dazu `--install`, `--json-progress`, `--jobs`, `--toolchain`, `--no-launcher`. Tests: `python3 -m unittest discover -s tools/tests`.
- `tools/itf_install.py`: gemeinsamer Installationsschritt für `build_all.py --install` und `package.sh`. Seitdem kommt die Mod-Auswahl (`mods/state.toml`) des Build-Ordners nicht mehr ins Paket.
- Windows: Programme startet Python mit dem PATH des Elternprozesses, nicht dem übergebenen `env` – deshalb wird `cmake` über den PATH des Pakets aufgelöst. Umgeleitete Ausgabe ist dort cp1252: ohne `errors="replace"` brach `build_all.py` an einer Zeile des Codegens ab (Test `test_cp1252_stream_does_not_crash`). Der Codegen läuft mit `PYTHONUTF8=1`.
- Der Framework-Link `games/<spiel>/psxrecomp` ist unter Windows eine Junction (`_winapi.CreateJunction`, ohne Adminrechte). Unter Wine sieht ein Linux-Symlink wie ein normaler Ordner aus, und Wine legt die Junction auf Linux-Seite als leeren Ordner `psxrecomp?` ab.
- **Geprüft:**
  - Linux: Build beider Spiele über die Hülle, Rauchtest und Collection-Test bestanden.
  - Windows nativ unter Wine (Wine 11.21, Embeddable-Python 3.13.11): Recompiler, Codegen, Build und `--install` von ITF 1 mit dem Paket. race100 mit Software-Renderer **bitgleich** (74 Einträge, Bilder und Ton).
  - Der vom Windows-Recompiler erzeugte Code baut unter Linux bitgleich (Rauchtest nach `--skip-generate`).
- Wine stürzt beim Build gelegentlich ab (Page Fault in `ninja.exe`, Compiler oder `windres`); ein neuer Lauf geht durch. Nur unter Wine beobachtet.
  - Android: `build_all.py --launcher-only --platform android` packt das APK aus den vorhandenen Builds (beide Spiele, arm64 und x86_64, 169 MB). Den NDK-Build der Spiele selbst habe ich über `build_all.py` nicht neu laufen lassen.
- Ungeprüft: echtes Windows, Pfade mit Umlauten unter Windows.

### Teil 2: Setup-Assistent im Launcher
- Der Launcher baut nicht selbst. Er startet drei Python-Programme als Kindprozesse (`SDL_Process`, eigener Lese-Thread, `launcher/src/setup_process.*`) und liest ihre JSON-Zeilen: `tools/itf_tools.py` (Werkzeuge prüfen, Windows-Paket laden), `psxrecomp_cli.py verify-disc` und `tools/build_all.py --install <projekt>/play --no-launcher`. Ohne Oberfläche dasselbe mit `itf-collection --setup` (Exit-Codes wie `build_all.py`).
- **Disc-Einstufung:** verify-disc gegen das gewählte Spiel; passt es nicht, gegen das andere. Passt es dort, heißt es „Falsches Spiel“, sonst „Unbekanntes Image“ mit „Trotzdem versuchen“ (`--skip-hash-check` für den ganzen Build).
- **Abbrechen:** `build_all.py --stop-on-stdin-eof`; der Launcher schließt stdin, `build_all` beendet den laufenden Schritt samt Kindern (eigene Prozessgruppe, unter Windows `taskkill /T`). Ein Signal reicht dafür nicht, weil es unter Windows ein blockiertes Lesen nicht unterbricht. Der stdin-Wächter liest mit `os.read`: ein Daemon-Thread im gepufferten stdin ließ Python sonst beim Beenden mit „Fatal Python error“ (Exit −6) abstürzen.
- **Umlaute im Projektpfad gehen nicht:** psxrecomp liest die Liste der erzeugten Quellen mit `file(STRINGS)` (`runtime/check_generated_sources.cmake`), das an Nicht-ASCII-Zeichen trennt; der Build meldet dann „Recompiled game code is MISSING“. Der Assistent lehnt solche Ordner ab (DECISIONS 2026-12-09). Leerzeichen und `&` im Projektpfad gehen (Setup-Test in „ITF Test & Co“), Disc-Pfade dürfen alles.
- **Gemessen:** längster Build-Pfad = 2 × Projektpfad + 82 Zeichen (CMake legt absolute Quellpfade unter `CMakeFiles/` ab) → unter Windows höchstens 80 Zeichen Projektpfad. Platz je Spiel: ITF 0,35 GB, ITF 2 0,55 GB (`generated/` + `build-release/`); der Assistent verlangt 1 GiB je Spiel, dazu 1,2 GiB für das Windows-Paket.
- **Embeddable-Python:** Die mitgelieferte `python313._pth` schaltet den isolierten Modus ein; dann fehlt der Skriptordner in `sys.path` und `prepare_disc.py` findet `disc_companion` nicht. Teil 3 muss die `._pth` beim Einrichten entfernen. (In Teil 1 fiel das nicht auf, weil die Disc dort schon vorbereitet war.)
- Die Schrift des Launchers (LatoLatin, ImGui-Standardbereich) hat nur Latin-1: Gedankenstrich und Auslassungszeichen erscheinen als „?“.
- Unter Wayland kommen synthetische Klicks (xdotool) nicht im Fenster an. Für Tests öffnet `--setup-page <n>` eine Seite samt ihrer Arbeit (Disc-Felder aus `disc.cfg`), `--shot-delay <ms>` macht das Bildschirmfoto später.
- **Geprüft (Linux):** `tools/setup_test.sh` (frischer Baum aus den eingecheckten Dateien: Startseite zeigt ohne Spiel den Assistenten, ohne Disc Exit 2, Umlaut-Ordner Exit 1, ITF-2-Disc im ITF-Feld Exit 3, beide Spiele gebaut und installiert, danach Startseite mit 2 Spielen). Collection-Test `both` mit den Spielen aus dem Setup: ITF 73/73, ITF 2 117/117 Bilder gleich. Über die Oberfläche: alle fünf Seiten, Abbruch mitten im Kompilieren (Launcher nach 2 s weg, kein Ninja/Compiler übrig, Log „abgebrochen“), Neustart setzt fort bis „Fertig“.
- **Geprüft (Windows unter Wine 11.21):** frischer Baum, Embeddable-Python unter `.tools/python` (ohne `._pth`), `itf-collection.exe --setup --itf1996 Z:\… --allow-download` mit dem Paket als `file://`-Quelle: Paket geladen und entpackt, Disc erkannt, ITF 1 gebaut und nach `play/games` installiert (Exit 0). race100 der installierten EXE mit Software-Renderer **bitgleich** zur Linux-Referenz (74 Einträge, Bilder und Ton). Startseite des Windows-Launchers: ITF „bereit“, ITF 2 „nicht gebaut“. `launcher_setup_test.exe` besteht alle Prüfungen.
- Ungeprüft per Klick: Dateidialoge, „Alte Installation übernehmen…“ und Verknüpfungen (nur Unit-Tests).
- **Nach der Abschlussprüfung:** `.chd`-Abbilder prüft der Assistent nicht vorab („wird beim Bauen geprüft“), weil `verify-disc` dafür libchdr baut und womöglich ein Werkzeugpaket ohne Hinweis lädt; der Codegen prüft die Prüfsumme beim Bauen. Scheitert `verify-disc` selbst (Exit ≠ 0/3), heißt es „Prüfung fehlgeschlagen“ ohne „Trotzdem versuchen“. Unter Windows starten die Kindprozesse mit `CREATE_NO_WINDOW` (SDL-Option „background“, die den Exit-Code auf 0 setzt; der echte kommt über ein eigenes Prozess-Handle), sonst öffnete jeder ein Konsolenfenster. `--setup` hängt sich an die Konsole des Aufrufers; cmd wartet nur mit `start /wait`.
- Ungeprüft: echtes Windows (Desktop-Verknüpfung, Dateidialoge, Pfadlänge in der Praxis).

### Teil 3: Python für Windows, Release-ZIP
- **Python** holt der Launcher selbst (C++, Python kann sich nicht selbst laden): Embeddable 3.13.11 von python.org per WinHTTP nach `.tools/download/`, Prüfung mit eigener SHA-256, Entpacken mit dem ZIP-Leser des Texturimports nach `.tools/python/` ohne `python313._pth`. Ein altes `.tools/python` wird erst ersetzt, wenn das neue vollständig ist. python.org nennt für die Datei nur MD5 (`31d45523…`); die lokale Datei passte, ihre SHA-256 ist fest verdrahtet. Unter Windows gilt nur noch dieses Python, keins aus dem PATH. Tests: `ITF_PYTHON_URL_OVERRIDE` (auch `file://`).
- **Seitenreihenfolge** Willkommen → Werkzeuge → Discs → Bauen → Fertig (DECISIONS), weil `verify-disc` Python braucht. Die Platzprüfung mit der Zahl der Spiele steht auf der Disc-Seite.
- **Release-ZIP** (`tools/make_release.py --platform linux|windows`): Dateien aus HEAD, in Submodulen (rekursiv) aus dem eingetragenen Commit, gelesen aus den Git-Objekten statt vom Arbeitsbaum – der Bau schreibt `psxrecomp/overlay_toolchain/` neu, sonst landete der Stand des letzten lokalen Baus im Paket (Befund der Abschlussprüfung). Fehlt ein Submodul, bricht es ab. Dazu der Launcher an der Wurzel. Linux 49 MB mit `lib/libSDL3.so.0` (RUNPATH `$ORIGIN/lib`, im Launcher gesetzt), Windows 59 MB mit fünf MinGW-DLLs (u. a. `zlib1.dll` für den Texturimport). Abgelehnt werden Discs, Captures, `play/`, `.tools/`, `testdata/`, `generated/` und `build-*` unserer Spiele; psxrecomp checkt selbst Code unter `generated/` ein (OpenBIOS, rabbitizer), der geht mit. Der Linux-Launcher ist auf Nobara gebaut, also „getestet auf Fedora/Nobara“; ältere glibc erst mit einem Container-Build.
- **Geprüft (Linux):** `tools/setup_test.sh --from-zip` mit beiden Discs bestanden, `ldd` findet SDL3 in `lib/`; Collection-Test `both` mit den so installierten Spielen bitgleich (73/73, 117/117).
- **Geprüft (Windows unter Wine 11.21):** Windows-ZIP frisch entpackt, ohne `.tools` und ohne Paket-Cache: `itf-collection.exe --setup --itf1996 Z:\… --allow-download` lädt Python und Werkzeugpaket (beide per `file://`), erkennt die Disc, baut und installiert ITF im ersten Lauf (Exit 0). race100 der installierten EXE mit Software-Renderer **bitgleich** (74 Einträge, ohne MinGW-DLL-Pfad: die native Spiel-EXE ist statisch gelinkt). Startseite: ITF „bereit“, ITF 2 „nicht gebaut“.
- Ungeprüft: echter HTTPS-Download von python.org (Tests laden per `file://`), Python-Download per Klick in der Oberfläche (nur als Bild geprüft; der Ablauf ist derselbe wie bei `--setup`), echtes Windows.

### Teil 4: Android-APK aus dem PC-Setup (nur Linux)
- Entwurf `docs/superpowers/specs/2026-12-09-setup-apk-design.md`, Entscheidungen in DECISIONS (APK aus dem PC-Setup, Android-Werkzeuge direkt).
- **`tools/itf_android.py`** (JSON-Zeilen wie `itf_tools.py`): `check` (JDK ab 17, Lizenz, Android-Pakete, SDL3-Quelle; meldet das verwendete SDK), `license` / `accept-license --sha1`, `fetch android|sdl3`, `build [--jobs N] [--skip-hash-check]`, `devices`, `install --serial S`. Im Launcher der Ablauf „Android-APK bauen...“ (Startseite und Fertig-Seite, `launcher/src/setup_android.*`), ohne Oberfläche `itf-collection --setup-android [--allow-download] [--accept-android-license]`.
- **Pakete** direkt von dl.google.com nach `.tools/android`: platform-tools 37.0.3 (die 37.0.4 ist nur im dev-Kanal), Plattform 36 r02, build-tools 36.1.0, NDK r28c; zusammen 862 MB, entpackt 2,5 GB. Geprüft gegen SHA-1 aus `repository2-3.xml` und eigene SHA-256 (Download 2026-12-10). Entpackt wird über `<ziel>.new` und Umbenennen, Symlinks nur innerhalb des Pakets, Dateirechte aus dem ZIP. Ein vollständiges SDK unter `ANDROID_HOME` oder `~/Android/Sdk` wird genutzt (keine Lizenzabfrage, kein Download).
- **Lizenz:** Text von `android-sdk-license` aus `repository2-3.xml` (16 961 Zeichen); der Vermerk in `.tools/android/licenses/` trägt die SHA-1 des angezeigten Texts. Ändert Google den Text zwischen Anzeige und Annahme, wird nicht angenommen.
- **Bauen:** `build_all.py --platform android --android-abi arm64-v8a` aus den Discs in `play/games/<id>/disc.cfg`; ein Spiel ohne Disc wird übersprungen. Platzbedarf 0,75 GB (ITF) bzw. 1,15 GB (ITF 2) plus 0,3 GB. Signiert mit `play/android/itf.keystore` (PKCS12, Alias `itf`, beim ersten Bau erzeugt, danach immer derselbe, damit Updates ohne Neuinstallation gehen). APK nur arm64: 85 MB, Bau beider Spiele etwa 2 Minuten (16 Kerne).
- **Gefunden:** `build_apk.sh` gab `javac` die Quellpfade als `@argfile` ohne Anführungszeichen; in einem Ordner mit Leerzeichen brach der Bau ab. Behoben. `--setup-android` muss `build` mit offener stdin-Leitung starten, sonst beendet sich `build_all` (`--stop-on-stdin-eof`) sofort.
- Wechselt das SDK (System → eigenes), behält der vorhandene CMake-Build-Ordner den alten Compiler; erst ein frischer Ordner nutzt das neue NDK.
- **Geprüft (Linux):** `tools/setup_test.sh --android` im Arbeitsbaum und `--from-zip` mit dem Release-ZIP: ohne Spiele Exit 1, nach dem PC-Setup APK signiert (`CN=ITF Collection`), zweiter Lauf mit demselben Zertifikat. Die vier Pakete echt geladen und über `fetch_android` mit beiden Prüfsummen entpackt (ohne Lizenzvermerk), dann im ZIP-Baum ohne System-SDK (frische Build-Ordner) gebaut: APK 85 MB, kein Verweis auf `~/Android/Sdk` im Log. Seiten als Bildschirmfotos (`--android-page 1..3`, Seite 1 auch mit leerem SDK).
- Ungeprüft: Lizenz annehmen und Download per Klick (nur ohne Oberfläche bzw. per Funktion geprüft), `adb install` per Knopf (kein Gerät angeschlossen genutzt), SDL3-Download über github.com im Setup.
- **Nutzertest 2026-12-10:** Die Setup-APK (aus dem Release-ZIP, gebaut mit dem frisch geladenen SDK) per `adb push` aufs Xiaomi Pad 6 kopiert und dort von Hand installiert. Die alte App mit dem früheren Schlüssel musste vorher deinstalliert werden. Beide Spiele laufen.

### Eigenes Menü in Launcher und Spiel (2026-12-29)
- Die Runtime speichert die Lautstärke nur über ihr Startfenster. Mit `--no-launcher` ginge eine Änderung im Spiel verloren; `itf_game_menu.cpp` schreibt sie nach dem Schließen selbst in `settings.toml` (Haupt-Thread, dort schreibt auch die Runtime).
- Nach einem Spiel muss der Launcher `io.ClearInputKeys()` rufen: Das Loslassen der Starttaste ging an `run_game`, ImGui hielt sie sonst für gedrückt und das Menü blieb gesperrt.
- Eigene Launcher-Tests immer mit `--games-dir`, `--games-root` **und** `--config-dir` auf Testordner. Ohne `--games-root` findet er auch die Spiele unter `games/*/build-release` und ändert deren Einstellungen.
- Geprüft: `launcher_menu_test`, `launcher_game_menu_test` (echte SDL-Ereignisse, auch Gamepad, gegen eine nachgebaute Runtime), beide Spiele unter Xvfb mit Tastatur und Maus. Ungeprüft: echtes Gamepad, echtes Windows.

### Seite „Android-App“ (2026-12-29)
- Aufbau `launcher/src/android_page.*` (ohne Prozesse, getestet in `launcher_menu_test`), Ablauf `launcher/src/setup_android.*`. Zeilen dürfen beim Bauen weder dazukommen noch wegfallen, sonst springt der Zeiger.
- Gerätename: `ro.product.marketname` (Xiaomi), sonst `ro.product.model`. Gesucht wird alle 3 s, nur solange die Seite offen ist.
- Die SDL3-Quelle findet `itf_android.py` jetzt auch unter `~/.cache/itf-collection/src` (Standardort von `build_all.py`).
- Geprüft: Launcher unter Xvfb mit echtem Bau beider Spiele und Abbruch; Kopieren und Installieren mit nachgestelltem adb. Ungeprüft: Kopieren auf ein echtes Gerät über die Seite.

### Rekorde im Spielspeicher (Phase 10, 2026-12-30)
Am laufenden Spiel belegt (Dev-Build, Skripte `race100.txt`, Speicherabbilder über den Debugserver).
- **ITF 1:** Tabelle bei `0x801052A8`, 11 Einträge zu 60 Bytes: Name (8 Zeichen), Rekord als float (+8), Qualifikation als float (+16), +20 wird bei einem Spielerrekord 1. Dahinter die Punkteliste: 10 Namen zu 8 Bytes ab `0x80105518`, 10 Zahlen ab `0x80105568`. Geschrieben schon vor der Ergebnistafel (8,44 s PLAYER1). Auf der Memory Card steht derselbe Block (Name des ersten Eintrags bei Karte `0x22A4`).
- **ITF 2:** Tabelle bei `0x800A851C`, 12 Einträge zu 72 Bytes: Name, Rekord als Ganzzahl in 1/10000 (+8), +32 wird bei einem Spielerrekord 1. Punkteliste: Namen ab `0x800A8858`, Zahlen ab `0x800A88A8`. Geschrieben erst nach der Siegerszene (Funktion `0x80037078`), nicht schon bei „NEW RECORD“.
- Reihenfolge ITF 2: 100 m, Weitsprung, Stabhochsprung, Hammer, Speer, Gewichtheben, Turmspringen, 50 m Freistil, Pferdsprung, 1 km Zeitfahren, Sprint (kein Wert), Kanu. ITF 1: 100 m, Weitsprung, Kugel, 100 m Freistil, 110 m Hürden, Hochsprung, Hammer, Dreisprung, Speer, Stabhochsprung, Diskus. Belegt ist jeweils nur der 100-m-Platz, der Rest ist aus Werten, Menüreihenfolge (ITF 2) und Textreihenfolge in der EXE (ITF 1, rückwärts) erschlossen.
- Ohne Speichern auf Memory Card sind neue Rekorde nach dem Beenden weg.
- Punkteliste ITF 1 belegt: nach dem Aus im Weitsprung steht PLAYER1 mit 1519 Punkten auf Platz 10. Bei ITF 2 ist die Punkteliste nicht am laufenden Spiel belegt.
- Geprüft (Release-Build, `itf.records`): Rekordlauf beider Spiele schreibt `bestzeiten.txt`, 14 000 Bilder Leerlauf mit Demo schreiben nichts, eine bessere Zeit in der Datei bleibt stehen. Ungeprüft: Schreiben auf einem echten Android-Gerät.
