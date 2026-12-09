# build_all.py (Phase 9, Teil 1) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `tools/build_all.py` ersetzt `tools/build_all.sh` als einziger Build-Weg, baut zusätzlich nativ unter Windows mit dem psxrecomp-Werkzeugpaket, installiert Spiele nach `play/games/<id>/` und meldet Fortschritt als JSON-Zeilen.

**Architecture:** Ein Python-Skript nur mit Standardbibliothek (≥ 3.11), aufgeteilt in reine Funktionen (Optionen, CMake-Argumente, Umgebung, Installation, Fortschritt), die per `unittest` getestet werden, und eine dünne Ablaufschicht, die `psxrecomp_cli.py generate`, `cmake` und `ninja` als Unterprozesse startet. `build_all.sh` ruft nur noch das Python-Skript auf.

**Tech Stack:** Python 3.11+ (nur stdlib), CMake/Ninja, GCC (Linux), MinGW-GCC (Cross), llvm-mingw-Clang aus `cmake-clang-v1` v1.0.14 (Windows nativ), Android-NDK (unverändert).

**Spec:** `docs/superpowers/specs/2026-12-09-setup-assistent-design.md`

## Global Constraints

- Nur Python-Standardbibliothek, lauffähig ab Python 3.11 (Embeddable-Python unter Windows hat kein pip).
- Gleiche Optionen und Exit-Codes wie `build_all.sh`: `--itf1996 --itf2000 --bios --build-type Release|Dev|Debug --platform linux|windows|android --android-abi --no-lto --skip-generate --launcher-only -h`; 0 ok, 1 Build-Fehler, 2 Aufruffehler, 3 Disc passt nicht.
- Neue Optionen: `--install <ordner>`, `--json-progress`, `--jobs N`, `--toolchain <ordner>`, `--no-launcher`.
- Gleiche CMake-Optionen wie heute (`-DPSX_RUNTIME_IPO`, `-DPSXRECOMP_REQUIRE_GAME_C=ON`, `-DPSX_DEBUG_TOOLS`, `-DPSXRECOMP_FORCE_SETUP_HOST=OFF`, `-DPSXRECOMP_ALLOW_NO_BIOS=OFF`); ein Linux-Build muss bitgleich zum heutigen laufen (Rauchtest, Collection-Test).
- Windows nativ: Paket `cmake-clang-v1` v1.0.14, Standardort `%LOCALAPPDATA%\retcomm\toolchains\cmake-clang-v1\v1.0.14`, zusätzlich `-DCMAKE_CXX_FLAGS=-DFMT_CONSTEVAL=` (fmt 9.1.0 mit Clang 22, NOTES).
- Keine Shell beim Starten von Unterprozessen (Disc-Pfade enthalten Leerzeichen und `&`).
- Installation überschreibt nie: `mc/`, `settings.toml`, `input.ini`, `disc.cfg`, `mods/state.toml`, `mods/texture-packs/`.
- Kein Eingriff in `psxrecomp/` oder `recomp-ui/`.
- Nie Spieldaten, `generated/` oder Builds committen. Commit-Nachrichten deutsch, Ende `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. Disc-Pfad mit Leerzeichen, `&`, Umlauten (der echte Pfad heißt `International Track & Field (Europe).cue`): muss unverändert beim CLI ankommen. → Test in Task 2 (`test_generate_args_keep_path`).
2. Neu-Installieren über eine bespielte Installation: Spielstände, Einstellungen, Mod-Auswahl und Texturpakete bleiben bytegleich. → Test in Task 3 (`test_reinstall_keeps_user_files`).
3. Nur eine Disc angegeben: das andere Spiel wird übersprungen, Exit 0, keine Installation des fehlenden Spiels. → Test in Task 2 (`test_only_one_disc_plans_one_game`).
4. Falsche Disc: Exit 3 des CLI kommt als Exit 3 an, nicht als 1. → Test in Task 2 (`test_exit_code_from_generate`).
5. Ninja-Ausgabe mit anderen Zeilen dazwischen (Warnungen, mehrzeilige Fehler): der Fortschritt springt nicht zurück und die Fehlerzeile landet im `error`-Ereignis. → Test in Task 4 (`test_progress_ignores_noise`, `test_error_line_reported`).

---

### Task 1: Optionen und Build-Plan als reine Funktionen

**Files:**
- Create: `tools/build_all.py`
- Create: `tools/tests/test_build_all.py`

**Interfaces:**
- Produces:
  - `@dataclass Options(discs: dict[str, str], bios: str, build_type: str, platform: str, android_abis: list[str], lto: bool, skip_generate: bool, launcher_only: bool, install: str, json_progress: bool, jobs: int, toolchain: str, no_launcher: bool)`
  - `class UsageError(Exception)` (führt zu Exit 2, Meldung auf stderr, deutsch wie heute)
  - `parse_args(argv: list[str]) -> Options`
  - `GAMES = ("itf1996", "itf2000")`
  - `build_dir_name(opts: Options, abi: str | None = None) -> str` – `build-release|build-dev|build-debug`, mit `-win64` bzw. `-android-<arm64|x86_64>`
  - `cmake_game_args(opts: Options, root: Path, game: str, host_is_windows: bool) -> list[str]` – Argumente nach `cmake -S … -B …` (ohne `-S/-B`)
  - `ipo_enabled(opts: Options) -> bool` – nur Release mit LTO, nie android

- [ ] **Step 1: Tests schreiben** (`unittest`, Datei startet mit `sys.path`-Eintrag auf `tools/`)

```python
def test_defaults(self):
    o = parse_args(["--itf1996", "a.cue"])
    self.assertEqual((o.build_type, o.platform, o.lto, o.jobs), ("Release", "linux", True, 0))
def test_no_disc_is_usage_error(self):
    with self.assertRaises(UsageError): parse_args([])
def test_launcher_only_needs_no_disc(self):
    self.assertTrue(parse_args(["--launcher-only"]).launcher_only)
def test_bad_build_type(self):
    with self.assertRaises(UsageError): parse_args(["--itf1996", "a", "--build-type", "Fast"])
def test_build_dir_names(self):
    self.assertEqual(build_dir_name(parse_args(["--itf1996","a","--build-type","Dev"])), "build-dev")
    self.assertEqual(build_dir_name(parse_args(["--itf1996","a","--platform","windows"])), "build-release-win64")
    self.assertEqual(build_dir_name(parse_args(["--itf1996","a","--platform","android"]), "arm64-v8a"), "build-release-android-arm64")
def test_cmake_args_linux_match_sh(self):
    a = cmake_game_args(parse_args(["--itf1996","a"]), ROOT, "itf1996", False)
    for x in ["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DPSX_RUNTIME_IPO=ON",
              "-DPSXRECOMP_REQUIRE_GAME_C=ON", "-DPSX_DEBUG_TOOLS=OFF",
              "-DPSXRECOMP_FORCE_SETUP_HOST=OFF", "-DPSXRECOMP_ALLOW_NO_BIOS=OFF",
              "-DCMAKE_C_COMPILER=gcc", "-DCMAKE_CXX_COMPILER=g++"]:
        self.assertIn(x, a)
def test_cmake_args_dev_and_nolto(self):
    a = cmake_game_args(parse_args(["--itf1996","a","--build-type","Dev"]), ROOT, "itf1996", False)
    self.assertIn("-DPSX_DEBUG_TOOLS=ON", a); self.assertIn("-DPSX_RUNTIME_IPO=OFF", a)
def test_cmake_args_windows_cross(self):
    a = cmake_game_args(parse_args(["--itf1996","a","--platform","windows"]), ROOT, "itf1996", False)
    self.assertIn(f"-DCMAKE_TOOLCHAIN_FILE={ROOT/'tools/cmake/toolchain-mingw-w64.cmake'}", a)
def test_cmake_args_windows_native(self):
    a = cmake_game_args(parse_args(["--itf1996","a","--platform","windows"]), ROOT, "itf1996", True)
    self.assertIn("-DCMAKE_CXX_FLAGS=-DFMT_CONSTEVAL=", a)
    self.assertFalse(any(x.startswith("-DCMAKE_TOOLCHAIN_FILE") for x in a))
```

- [ ] **Step 2: Tests laufen lassen, sie scheitern**

Run: `python3 -m unittest discover -s tools/tests -v`
Expected: FAIL (`ModuleNotFoundError: build_all`)

- [ ] **Step 3: Funktionen umsetzen.** `$CC/$CXX` aus der Umgebung wie im Bash-Skript (Standard `gcc/g++`). Hilfetext (`-h`) aus dem Modul-Docstring, Inhalt wie der Kopfkommentar von `build_all.sh` plus die neuen Optionen. Bei nativem Windows kommen die Compiler aus der Paket-Umgebung (Task 5), hier also keine Compiler-Argumente.

- [ ] **Step 4: Tests laufen lassen, sie bestehen**

Run: `python3 -m unittest discover -s tools/tests -v`
Expected: alle OK

- [ ] **Step 5: Commit** – `Build: Optionen von build_all als Python`

---

### Task 2: Ablauf Linux (Codegen, Spiele, Launcher, Android) und build_all.sh als Hülle

**Files:**
- Modify: `tools/build_all.py`
- Modify: `tools/build_all.sh` (wird Hülle, Kopfkommentar bleibt als Hilfe-Verweis)
- Test: `tools/tests/test_build_all.py`

**Interfaces:**
- Consumes: Task 1
- Produces:
  - `generate_cmd(opts: Options, root: Path, game: str, python: str) -> list[str]` – `[python, <root>/psxrecomp/psxrecomp_cli.py, "generate", "--config", <proj>/game.toml, "--project-root", <proj>, "--disc", disc, "--no-toolchain-download", (+"--bios", bios)]`
  - `ensure_framework_link(proj: Path, root: Path) -> None` – Symlink `games/<id>/psxrecomp → ../../psxrecomp` (Linux); unter Windows eine Junction über `_winapi.CreateJunction`; vorhandenes Verzeichnis, das kein Link/keine Junction ist → `UsageError` mit der Meldung von heute
  - `planned_games(opts: Options) -> list[str]` – Spiele mit Disc, in `GAMES`-Reihenfolge
  - `run(cmd: list[str], env: dict | None = None, on_line=None) -> int` – startet ohne Shell, reicht jede Ausgabezeile an `on_line` (Standard: unverändert auf stdout)
  - `main(argv: list[str]) -> int`

- [ ] **Step 1: Tests schreiben**

```python
def test_generate_args_keep_path(self):
    disc = "/x/International Track & Field (Europe)/ITF & Co ä.cue"
    c = generate_cmd(parse_args(["--itf1996", disc]), ROOT, "itf1996", "py")
    self.assertEqual(c[c.index("--disc") + 1], disc)
    self.assertIn("--no-toolchain-download", c)
def test_only_one_disc_plans_one_game(self):
    self.assertEqual(planned_games(parse_args(["--itf2000", "b.cue"])), ["itf2000"])
def test_exit_code_from_generate(self):
    # main() mit einem Fake-CLI, das 3 liefert (über Umgebungsvariable ITF_BUILD_CLI
    # auf ein Testskript umgelenkt), endet mit 3 und baut nichts.
    self.assertEqual(main_with_fake_cli(exit_code=3), 3)
# main_with_fake_cli: Testhilfe in der Testdatei; schreibt ein Python-Skript, das
# mit exit_code endet, setzt ITF_BUILD_CLI darauf und ruft main(["--itf1996", <tmp-cue>,
# "--no-launcher"]) mit einem tmp-Projektbaum (games/itf1996/game.toml) auf.
def test_framework_link_rejects_real_dir(self):
    # tmp/games/x/psxrecomp ist ein echtes Verzeichnis -> UsageError
```
Die Umlenkung `ITF_BUILD_CLI` (Pfad zum CLI-Skript, Standard `psxrecomp/psxrecomp_cli.py`) ist nur für Tests gedacht und im Hilfetext nicht erwähnt.

- [ ] **Step 2: Tests scheitern lassen** – Run wie Task 1, Expected: FAIL

- [ ] **Step 3: Umsetzen.** Ablauf wie `build_all.sh` (Zeilen 120–230): Prüfung auf Submodule, je Spiel Projekt-/Disc-Prüfung, Link, Codegen (außer `--skip-generate`), `cmake -S <proj> -B <proj>/<dir> …` und `cmake --build … --target psx-runtime` (mit `-j N`, wenn `--jobs`), danach Launcher (außer `--no-launcher`) bzw. für android Stage und `tools/android/build_apk.sh` wie heute. Die Ausgabezeilen `== …` bleiben wörtlich gleich (Tests und Skripte grepen danach, z. B. `collection_test.sh` nicht, aber Nutzer-Logs). Exit-Code des ersten fehlgeschlagenen Schritts weiterreichen (2 und 3 vom CLI unverändert, sonst 1).
- `tools/build_all.sh` wird zu: Kopfkommentar (Verweis auf `build_all.py -h`), `exec python3 "$(dirname "$0")/build_all.py" "$@"`.

- [ ] **Step 4: Unit-Tests bestehen** – Run wie Task 1, Expected: alle OK

- [ ] **Step 5: Bitgleichheit prüfen**

Run (Disc-Pfade siehe CLAUDE.md-Umgebung):
```bash
tools/build_all.sh --itf1996 "$D1" --itf2000 "$D2"
tools/smoke_test.sh --itf1996 "$D1" --itf2000 "$D2"
tools/package.sh && tools/collection_test.sh --itf1996 "$D1" --itf2000 "$D2"
tools/build_all.sh --launcher-only --platform windows
```
Expected: Rauchtest bestanden, `== Collection-Test bestanden`, Windows-Launcher gebaut.

- [ ] **Step 6: Commit** – `Build: build_all als Python, build_all.sh ruft es auf`

---

### Task 3: Installation nach play/games/<id>/

**Files:**
- Create: `tools/itf_install.py`
- Modify: `tools/build_all.py` (`--install` ruft es nach jedem Spiel auf)
- Modify: `tools/package.sh` (Kopierschritt je Spiel über `python3 tools/itf_install.py`; DLL-Kopie für Windows bleibt im Shell-Skript)
- Test: `tools/tests/test_itf_install.py`

**Interfaces:**
- Produces:
  - `PROGRAM_FILES = ("game.toml", "game_options.toml")`, `PROGRAM_DIRS = ("bios", "mods", "assets")`
  - `USER_PATHS = ("mc", "settings.toml", "input.ini", "disc.cfg", "mods/state.toml", "mods/texture-packs")`
  - `install_game(build_dir: Path, dest: Path, root: Path, disc: str | None) -> None` – kopiert EXE (`International_Track*` ohne `.json`, mit `.exe` unter Windows), `PROGRAM_FILES`, `PROGRAM_DIRS`, dazu `shared/input/keybinds.ini` und `shared/graphics_presets.toml`; `USER_PATHS` im Ziel werden nie gelöscht oder überschrieben; `disc.cfg` wird nur geschrieben, wenn `disc` gesetzt ist (eine Zeile, der Pfad)
  - Kommandozeile: `python3 tools/itf_install.py <build_dir> <dest> [--disc <pfad>]`
  - `--install <ordner>` in `build_all.py`: Ziel je Spiel `<ordner>/games/<id>/`

- [ ] **Step 1: Tests schreiben**

```python
def test_fresh_install_layout(self):   # EXE, game.toml, bios/, mods/, assets/, keybinds.ini, graphics_presets.toml vorhanden; kein CMakeFiles/, kein build.ninja
def test_reinstall_keeps_user_files(self):
    # Ziel vorher mit mc/card1.mcd, settings.toml, input.ini, disc.cfg,
    # mods/state.toml, mods/texture-packs/SLES-00333/replacements/a.png;
    # nach install_game(..., disc=None) sind alle bytegleich, und mods/bundled/
    # aus dem neuen Build ist da.
def test_disc_cfg_written(self):       # disc="/x/a & b.cue" -> disc.cfg == "/x/a & b.cue\n"
def test_missing_exe_fails(self):      # build_dir ohne EXE -> FileNotFoundError
```

- [ ] **Step 2: Tests scheitern lassen** – Run: `python3 -m unittest discover -s tools/tests -v`, Expected: FAIL

- [ ] **Step 3: Umsetzen.** Programmverzeichnisse werden pro Datei kopiert (`shutil.copy2`), nicht gelöscht und neu angelegt, damit `mods/state.toml` und `mods/texture-packs/` in `mods/` stehen bleiben. Veraltete Programmdateien im Ziel dürfen bleiben.

- [ ] **Step 4: Tests bestehen**, dann `tools/package.sh && tools/collection_test.sh …` → `== Collection-Test bestanden`

- [ ] **Step 5: Commit** – `Build: Installationsschritt nach play/games`

---

### Task 4: Fortschritt als JSON-Zeilen

**Files:**
- Create: `tools/build_progress.py`
- Modify: `tools/build_all.py`
- Test: `tools/tests/test_build_progress.py`

**Interfaces:**
- Produces:
  - `class Progress(json_mode: bool, out=sys.stdout)` mit `phase(game: str, name: str)` (`name` aus `"generate"|"configure"|"build"|"install"|"launcher"|"apk"`), `line(text: str)`, `error(message: str, code: int)`, `result(code: int, games: list[str])`
  - JSON-Ereignisse, je eine Zeile, UTF-8: `{"event":"phase","game":…,"phase":…}`, `{"event":"progress","game":…,"phase":"build","done":n,"total":m}`, `{"event":"log","text":…}`, `{"event":"error","message":…,"code":c}`, `{"event":"result","code":c,"games":[…]}`
  - `parse_ninja(line: str) -> tuple[int, int] | None` – erkennt `[n/m] …`
  - Ohne `--json-progress` bleibt die Ausgabe wie heute (Klartext).
  - Für den Codegen ruft `build_all.py` das CLI mit `--json-progress` auf und reicht dessen `phase/log/error` als `log` weiter.

- [ ] **Step 1: Tests schreiben**

```python
def test_parse_ninja(self):
    self.assertEqual(parse_ninja("[12/731] Building C object x.obj"), (12, 731))
    self.assertIsNone(parse_ninja("warning: foo [-Wbar]"))
def test_progress_ignores_noise(self):
    # Zeilen [5/10], "In file included from…", "[3/10] …" -> progress-Ereignisse nur mit done 5,
    # danach kein Rücksprung auf 3 (done bleibt monoton)
def test_error_line_reported(self):
    # Zeile "x.c:3:1: error: foo" im build -> nach Fehlschlag enthält das error-Ereignis diese Zeile
def test_json_lines_are_valid(self):   # jede Ausgabezeile json.loads-bar, Umlaute erhalten
def test_text_mode_unchanged(self):    # json_mode=False: line("== x") schreibt genau "== x\n"
```

- [ ] **Step 2–4:** scheitern lassen, umsetzen, bestehen (Run wie oben)

- [ ] **Step 5: Gegenprobe** – `tools/build_all.py --itf1996 "$D1" --skip-generate --no-launcher --json-progress | python3 -c 'import sys,json;[json.loads(l) for l in sys.stdin]'` → kein Fehler, letzte Zeile `result` mit `code` 0.

- [ ] **Step 6: Commit** – `Build: Fortschritt als JSON-Zeilen`

---

### Task 5: Windows nativ mit dem Werkzeugpaket

**Files:**
- Modify: `tools/build_all.py`
- Test: `tools/tests/test_build_all.py`

**Interfaces:**
- Consumes: `cmake_game_args(..., host_is_windows=True)` aus Task 1
- Produces:
  - `TOOLCHAIN_TAG = "v1.0.14"`
  - `default_toolchain_dir(env: Mapping[str,str]) -> Path` – `%LOCALAPPDATA%/retcomm/toolchains/cmake-clang-v1/v1.0.14`
  - `toolchain_env(pack: Path, base: Mapping[str,str]) -> dict[str,str]` – wie `env.bat`: `PATH` mit `<pack>/bin` vorn, `CC=<pack>/bin/clang.exe`, `CXX=<pack>/bin/clang++.exe`, `AR`, `RANLIB`, `RETCOMM_TOOLCHAIN_DIR=<pack>`, `ZLIB_ROOT=<pack>/deps` und `SDL3_DIR=<pack>/deps/lib/cmake/SDL3` wenn vorhanden, `PYTHONHOME`/`PYTHONPATH` entfernt, `PYTHONNOUSERSITE=1`
  - `check_toolchain(pack: Path) -> list[str]` – fehlende Teile (`bin/clang.exe`, `bin/cmake.exe`, `bin/ninja.exe`, `deps/lib/cmake/SDL3`), leer = ok; sonst Exit 2 mit Liste
  - Unter Windows ist `--platform windows` Standard; das CLI wird mit `sys.executable` gestartet.

- [ ] **Step 1: Tests schreiben**

```python
def test_toolchain_env(self):
    e = toolchain_env(Path("C:/tc"), {"PATH": "C:/Windows", "PYTHONHOME": "x"})
    self.assertTrue(e["PATH"].startswith(str(Path("C:/tc/bin"))))
    self.assertEqual(e["CXX"], str(Path("C:/tc/bin/clang++.exe")))
    self.assertNotIn("PYTHONHOME", e); self.assertEqual(e["PYTHONNOUSERSITE"], "1")
def test_default_toolchain_dir(self):
    self.assertEqual(default_toolchain_dir({"LOCALAPPDATA": "C:/U/AppData/Local"}),
        Path("C:/U/AppData/Local/retcomm/toolchains/cmake-clang-v1/v1.0.14"))
def test_check_toolchain_lists_missing(self):  # leerer tmp-Ordner -> 4 Einträge
```

- [ ] **Step 2–4:** scheitern lassen, umsetzen, bestehen

- [ ] **Step 5: Unter Wine prüfen** (braucht Windows-Python: Embeddable-Paket von python.org, feste 3.12.x, etwa 11 MB, nach `scratchpad`; **Download vorher beim Nutzer anmelden**). Paket liegt schon entpackt im Scratchpad (Test vom 2026-12-09).

Run: `wine <python.exe> tools\build_all.py --itf1996 Z:\…\ITF.cue --toolchain Z:\…\tc --no-launcher --install Z:\…\winplay` (bei Wine-Absturz bis zu 3 Läufe), danach race100 mit `--renderer software` gegen `testdata/itf1996/smoke-software.sha256`.
Expected: alle 74 Einträge gleich.

- [ ] **Step 6: Commit** – `Build: Windows nativ mit dem psxrecomp-Werkzeugpaket`

---

### Task 6: Doku und Abschluss

**Files:**
- Modify: `CLAUDE.md` (Pfad `tools/build_all.py` als einziger Build-Weg, `build_all.sh` als Hülle)
- Modify: `docs/NOTES.md` (Phase 9, Teil 1: fmt-Umweg, Wine-Abstürze, Junction statt Symlink, Testergebnisse)
- Modify: `PLAN.md` (Phase 9 auf „in Arbeit“, Teil 1 erledigt)

- [ ] **Step 1:** Alle Tests: `python3 -m unittest discover -s tools/tests -v`, Launcher-Tests, `tools/smoke_test.sh`, `tools/collection_test.sh` → alles bestanden
- [ ] **Step 2:** `git status` – keine Spieldaten, kein `generated/`, keine Builds
- [ ] **Step 3: Commit** – `Phase 9: build_all.py dokumentiert`
