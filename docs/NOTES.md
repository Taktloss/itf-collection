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
