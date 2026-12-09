# Setup-Assistent (Phase 9, Teil 2) – Umsetzungsplan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Der Collection-Launcher führt einen Spieler ohne Kommandozeile von der eigenen Disc zur laufenden Collection (Linux und Windows), mit derselben Funktion ohne Oberfläche als `itf-collection --setup`.

**Architecture:** Der Launcher baut nichts selbst. Er startet drei Python-Programme als Kindprozesse und liest deren JSON-Zeilen: `tools/itf_tools.py` (Werkzeuge prüfen/laden), `psxrecomp/psxrecomp_cli.py verify-disc` (Disc prüfen) und `tools/build_all.py --install` (bauen). Logik ohne Oberfläche (Ereignis-Parser, Zustände, Befehlszeilen, Pfadprüfungen, Übernahme alter Installationen) liegt in eigenen Dateien mit Unit-Tests; die ImGui-Seiten sind nur Darstellung.

**Tech Stack:** C++17, SDL3 (`SDL_Process`, Dialoge), Dear ImGui (recomp-ui), json11 (aus `psxrecomp/runtime/third_party/json11`, MIT), `std::filesystem`; Python ≥ 3.11 nur Standardbibliothek.

**Spec:** `docs/superpowers/specs/2026-12-09-setup-assistent-design.md`

## Global Constraints
- Deutsch in Oberfläche, Meldungen, Doku, Commits; Code-Bezeichner englisch (CLAUDE.md).
- Jedes Spiel muss allein funktionieren: ein leeres Disc-Feld heißt „dieses Spiel nicht bauen“; keine Funktion setzt beide Spiele voraus.
- Keine Änderung an `psxrecomp/` oder `recomp-ui/` (Submodule bleiben, wo sie sind).
- Ein Neu-Bauen oder Übernehmen löscht nie `mc/`, `settings.toml`, `input.ini`, `disc.cfg`, `mods/state.toml`, `mods/texture-packs/` (Liste = `USER_PATHS` in `tools/itf_install.py`) und nie `config/` der Collection.
- Downloads nur fest verdrahtet (URL + SHA-256) und vorher mit Name, Quelle, Größe angezeigt; ohne Oberfläche nur mit `--allow-download`.
- Kein `sudo`, kein Paketmanager-Aufruf durch den Assistenten; unter Linux nur kopierbare Befehle.
- Spiellogik/Timing unverändert: ein Build aus dem Setup ist bitgleich zu `tools/smoke_test.sh`-Referenzen.
- Python-Version: ≥ 3.11 (psxrecomp-CLI).
- Paket: `cmake-clang-v1-windows-x64.zip` v1.0.14, SHA-256 `28da9742385e7ff875b3d9311e8ed89dbdc84f27b6ecba2bc0d0acc11f6d2b4d`, 209 497 009 Bytes.
- Projektpfad unter Windows höchstens **80 Zeichen** (gemessen: längster Build-Pfad = 2 × Projektpfad + 82, MAX_PATH 260).
- Platzbedarf: **1 GiB je Spiel** (gemessen ITF 0,35 GB, ITF 2 0,55 GB aus `generated/` + `build-release/`), dazu **1,2 GiB** unter Windows, wenn das Paket fehlt.
- Log des Bauens: `play/setup.log` (überschrieben je Lauf).

## Review Focus
1. **Leerzeichen, `&` und Umlaute im Disc- und Projektpfad** (die echten Discs heißen `International Track & Field (Europe).cue`): Argumente gehen als Liste an `SDL_CreateProcessWithProperties`, nie als Shell-Zeile → Test `CommandLineTest.keeps_spaces_and_ampersand` (Task 3) und echter Lauf in Task 7.
2. **Fenster schließen oder „Abbrechen“ mitten im Build**: kein verwaister Compiler, Neustart setzt fort → Test `StopTest.stdin_eof_stops_children` (Task 1) und Abbruch-Schritt in Task 7.
3. **Kindprozess endet ohne `result`-Zeile** (Python fehlt, Absturz, Ausgabe kein JSON): Assistent zeigt „fehlgeschlagen“ mit Exit-Code und Log statt zu hängen → Test `EventsTest.no_result_means_failure` (Task 2).
4. **Nur eine Disc angegeben** bzw. ITF-2-Disc im ITF-Feld: baut genau ein Spiel bzw. meldet „falsches Spiel“ → Tests `DiscCheckTest.wrong_game`, `PlanTest.one_disc_builds_one_game` (Task 3).
5. **Übernehmen aus einem Ordner, der selbst keine Installation ist** (oder dem eigenen Ordner): klare Meldung, nichts wird kopiert → Test `MigrateTest.rejects_non_install_and_self` (Task 4).

---

## Dateien

| Datei | Aufgabe |
|---|---|
| `tools/itf_tools.py` (neu) | Werkzeuge prüfen (`check`), Paket laden (`fetch toolchain`), JSON-Zeilen |
| `tools/build_all.py` | neu `--stop-on-stdin-eof`; Kindprozesse als Gruppe beenden |
| `launcher/src/setup_events.{h,cpp}` (neu) | eine JSON-Zeile → `SetupEvent`; Zusammenfassung eines Laufs |
| `launcher/src/setup_logic.{h,cpp}` (neu) | Projektwurzel, Python, Befehlszeilen, Disc-Einstufung, Bau-Plan, Pfad-/Platzprüfung |
| `launcher/src/setup_files.{h,cpp}` (neu) | `disc.cfg` lesen, alte Installation übernehmen, `.desktop`-Text, Windows-Verknüpfung |
| `launcher/src/setup_process.{h,cpp}` (neu) | Kindprozess starten, Zeilen auf eigenem Thread lesen, stoppen |
| `launcher/src/setup_wizard.{h,cpp}` (neu) | Zustand und ImGui-Seiten des Assistenten |
| `launcher/src/setup_headless.cpp` (neu) | `--setup` ohne Oberfläche |
| `launcher/src/main.cpp` | Spielsuche `play/games/`, Assistent statt leerer Startseite, Knopf, `--setup` |
| `launcher/CMakeLists.txt` | neue Quellen, json11, Testziel `launcher_setup_test` |
| `launcher/tests/test_setup.cpp` (neu) | Tests zu events, logic, files |
| `tools/setup_test.sh` (neu) | Ablauf ohne Oberfläche in frischem Ordner, danach Collection-Test |
| `docs/NOTES.md`, `PLAN.md`, `docs/DECISIONS.md` | Stand, Messwerte, eigene Entscheidungen |

---

### Task 1: Python-Seite – `itf_tools.py` und Stopp über stdin

**Files:**
- Create: `tools/itf_tools.py`, `tools/tests/test_itf_tools.py` (wird parallel von einem Agenten gebaut; hier prüfen und übernehmen)
- Modify: `tools/build_all.py` (`run`, `parse_args`, `main`), `tools/tests/test_build_all.py`

**Interfaces:**
- Produces (CLI, je Zeile ein JSON-Objekt auf stdout, letzte Zeile `result`):
  - `itf_tools.py check [--platform linux|windows] [--toolchain DIR]` → `{"event":"missing","id","name","blocking","hint","download":null|{"url","size","sha256"}}`…, `{"event":"result","code","missing"}`; Exit 0/1/2.
  - `itf_tools.py fetch toolchain [--toolchain DIR]` → `{"event":"progress","id":"toolchain","done","total"}`…, `error`, `result`; Exit 0/1.
  - `build_all.py … --stop-on-stdin-eof`: ein Thread liest stdin; bei EOF wird der laufende Kindprozess samt Kindern beendet, Ausgabe `error` „abgebrochen“ + `result` code 1, Exit 1.
- `run(cmd, env, on_line)` startet Kinder unter POSIX mit `start_new_session=True` und beendet per `os.killpg(SIGTERM)`, nach 5 s `SIGKILL`; unter Windows mit `CREATE_NEW_PROCESS_GROUP` und Beenden per `taskkill /T /F /PID <pid>`.

- [ ] **Step 1:** Bericht des Agenten lesen, `python3 -m unittest discover -s tools/tests` laufen lassen. Expected: `OK`. Abweichungen von der Schnittstelle oben als Ruling festhalten.
- [ ] **Step 2: Failing test** in `test_build_all.py`:

```python
class StopTest(unittest.TestCase):
    def test_stdin_eof_stops_children(self):
        # Fake-CLI schläft 60 s und startet ein Enkelkind (sleep 60).
        # build_all läuft mit --stop-on-stdin-eof --json-progress, stdin=PIPE.
        # Nach dem ersten phase-Ereignis stdin schließen.
        # Erwartet: Exit 1 binnen 10 s, letzte Zeile {"event":"result","code":1,...},
        # vorletzte error mit "abgebrochen", Enkelkind-PID existiert nicht mehr (os.kill(pid,0) -> ProcessLookupError).
```
Die Fake-CLI über `ITF_BUILD_CLI` (gibt es schon) schreibt die Enkel-PID in eine Datei im tmp-Ordner.
- [ ] **Step 3:** Run `python3 -m unittest tools.tests.test_build_all.StopTest -v` → FAIL (unbekannte Option, Exit 2).
- [ ] **Step 4:** Implementieren wie in Interfaces. Der stdin-Thread ruft `_thread.interrupt_main()`; `main` fängt `KeyboardInterrupt` schon ab (Meldung „Fehler: abgebrochen“).
- [ ] **Step 5:** Ganze Suite → `OK`. Commit: `Build: Abbruch über geschlossenes stdin, Kindprozesse als Gruppe beenden` (und getrennt: `Setup: Werkzeugprüfung und Paket-Download (itf_tools.py)`).

### Task 2: Ereignis-Parser `setup_events`

**Files:** Create `launcher/src/setup_events.{h,cpp}`, `launcher/tests/test_setup.cpp`; Modify `launcher/CMakeLists.txt` (json11-Quelle, Ziel `launcher_setup_test`, `add_test`).

**Interfaces:**
- Produces:
```cpp
enum class EventKind { Phase, Progress, Log, Error, Result, Missing, Disc, Other, Invalid };
struct SetupEvent {
    EventKind kind; std::string game, phase, message, id, name, hint;
    int done = 0, total = 0, code = 0; bool blocking = false, ok = false, verified = false;
    std::string url, sha256; long long size = 0;   // Missing.download
    std::vector<std::string> games;                 // Result.games (build_all)
};
SetupEvent parse_event(const std::string& line);    // keine JSON-Zeile -> Invalid, message = line
struct RunSummary { bool has_result = false; int code = -1; std::string error; std::vector<std::string> games; };
void summary_add(RunSummary& s, const SetupEvent& e);
int summary_exit(const RunSummary& s, int process_exit);  // ohne result: process_exit, mind. 1
```
- Feldnamen wie die Erzeuger: `build_progress.py` (`event`, `game`, `phase`, `done`, `total`, `message`, `code`, `games`), psxrecomp (`phase`, `message`, `ok`, `verified`, `code`), `itf_tools.py` (Task 1).

- [ ] **Step 1: Failing tests** (`test_setup.cpp`, gleiches Mini-Testgerüst wie `test_texture_pack_rules.cpp`):
  - `parse_event(R"({"event":"progress","game":"itf1996","phase":"build","done":3,"total":9})")` → Progress, done 3, total 9.
  - Zeile aus `tools/tests` mit Umlaut-Meldung (UTF-8) bleibt byte-gleich in `message`.
  - `parse_event("[3/9] cc x.c")` → Invalid, `message` = Zeile.
  - `missing` mit `download` → url/sha256/size gesetzt; `download:null` → url leer.
  - `EventsTest.no_result_means_failure`: Summary ohne result, `summary_exit(s, 0)` == 1; mit `result code 3` → 3.
- [ ] **Step 2:** `cmake --build launcher/build-dev --target launcher_setup_test && launcher/build-dev/launcher_setup_test` → Build-Fehler (Datei fehlt).
- [ ] **Step 3:** Umsetzen mit json11.
- [ ] **Step 4:** Test → alle grün; `ctest --test-dir launcher/build-dev` → alle grün.
- [ ] **Step 5:** Commit `Launcher: Parser für die JSON-Zeilen des Setups`.

### Task 3: Setup-Logik `setup_logic`

**Files:** Create `launcher/src/setup_logic.{h,cpp}`; Modify `test_setup.cpp`, `CMakeLists.txt`.

**Interfaces:**
- Consumes: `kGames` aus `games.h`.
- Produces:
```cpp
// Wurzel = erster Ordner mit tools/build_all.py: exe_dir, exe_dir/../.. (launcher/build-*), override.
std::string find_project_root(const std::string& exe_dir, const std::string& override_dir);
// Windows: <root>/.tools/python/python.exe, sonst "py" -3 bzw. "python"; Linux: "python3". Leer = keins.
std::vector<std::string> python_command(const std::string& root, bool windows,
                                        const std::function<bool(const std::string&)>& exists);
std::vector<std::string> verify_disc_cmd(const std::vector<std::string>& py, const std::string& root,
                                         const std::string& game_id, const std::string& disc, bool skip_hash);
std::vector<std::string> tools_check_cmd(const std::vector<std::string>& py, const std::string& root);
std::vector<std::string> fetch_toolchain_cmd(const std::vector<std::string>& py, const std::string& root);
struct BuildRequest { std::map<std::string, std::string> discs; std::string bios, build_type = "release";
                      int jobs = 0; bool skip_hash = false; };
std::vector<std::string> build_cmd(const std::vector<std::string>& py, const std::string& root, const BuildRequest& r);
enum class DiscStatus { Empty, Checking, Ok, Unknown, WrongGame, Missing };
// ok_this: verify gegen dieses Spiel; ok_other: gegen das andere Spiel (nur wenn ok_this falsch).
DiscStatus classify_disc(bool file_exists, int exit_this, bool verified_this, int exit_other);
std::string disc_status_text(DiscStatus s, const CollectionGame& g, const CollectionGame* other);
struct RootCheck { bool writable, too_long, low_space; unsigned long long need_bytes, free_bytes; };
RootCheck check_root(const std::string& root, bool windows, int games, bool toolchain_missing,
                     unsigned long long free_bytes, bool writable);
```
- `build_cmd`: `py… <root>/tools/build_all.py --itf1996 <disc> [--itf2000 <disc>] --install <root>/play --json-progress --stop-on-stdin-eof [--jobs N] [--build-type dev] [--bios X] [--skip-hash-check]`. Gibt es `--skip-hash-check` in `build_all.py` noch nicht, kommt es in diesem Task dazu (reicht an `generate` durch; Test in `test_build_all.py`).
- `verify_disc_cmd`: `py… <root>/psxrecomp/psxrecomp_cli.py verify-disc --config <root>/games/<id>/game.toml --project-root <root>/games/<id> --disc <disc> --json-progress [--skip-hash-check]`.
- Texte (`disc_status_text`): Ok „International Track & Field (SLES-00333) erkannt“, Unknown „Unbekanntes Image – Prüfsumme passt nicht“, WrongGame „Falsches Spiel: das ist International Track & Field 2“, Missing „Datei nicht gefunden“.
- `check_root`: `too_long` nur unter Windows, Grenze 80; `need_bytes` = 1 GiB × games + (toolchain_missing ? 1,2 GiB : 0).

- [ ] **Step 1: Failing tests:**
  - `CommandLineTest.keeps_spaces_and_ampersand`: Disc `/x/International Track & Field (Europe).cue` steht als **ein** Element unverändert in `build_cmd` und `verify_disc_cmd`.
  - `PlanTest.one_disc_builds_one_game`: nur itf2000 → enthält `--itf2000`, nicht `--itf1996`.
  - `DiscCheckTest.wrong_game`: `classify_disc(true, 3, false, 0)` == WrongGame; `(true,3,false,3)` == Unknown; `(true,0,true,-1)` == Ok; `(false,…)` == Missing.
  - `find_project_root`: tmp-Baum mit `tools/build_all.py` zwei Ebenen über exe_dir wird gefunden; Override gewinnt.
  - `python_command` Windows mit vorhandenem `.tools/python/python.exe` → genau dieser Pfad.
  - `check_root`: Windows, Wurzel mit 81 Zeichen → too_long; Linux nie; 2 Spiele + Paket fehlt → need 2 GiB + 1,2 GiB.
- [ ] **Step 2:** Test bauen/laufen → FAIL.
- [ ] **Step 3:** Umsetzen.
- [ ] **Step 4:** `launcher_setup_test` und `python3 -m unittest discover -s tools/tests` grün.
- [ ] **Step 5:** Commit `Launcher: Setup-Logik (Befehle, Disc-Prüfung, Ordnerprüfung)`.

### Task 4: Dateien `setup_files`

**Files:** Create `launcher/src/setup_files.{h,cpp}`; Modify `test_setup.cpp`, `CMakeLists.txt`.

**Interfaces:**
```cpp
std::string read_disc_cfg(const std::string& game_dir);   // erste Zeile ohne \r\n, leer wenn fehlt
// old_root = Ordner der alten Version (mit play/ oder play/games/). Kopiert je vorhandenem Spiel die
// USER_PATHS und <old>/config/ nach new_root. Überschreibt nichts Vorhandenes; Rückgabe: Meldung für die Oberfläche.
struct MigrateResult { bool ok; int files; std::string message; };
MigrateResult migrate_install(const std::string& old_root, const std::string& new_root);
std::string desktop_entry(const std::string& exe, const std::string& icon);   // Linux .desktop-Text
bool create_shortcut(const std::string& exe);  // Linux: ~/.local/share/applications/itf-collection.desktop;
                                               // Windows: Desktop\ITF Collection.lnk über IShellLinkW
```
- `USER_PATHS` als Konstante in `setup_files.cpp` mit Kommentar „gleich wie tools/itf_install.py“.

- [ ] **Step 1: Failing tests:** `read_disc_cfg` mit `\r\n`; `migrate_install` kopiert `mc/a.mcd`, `settings.toml`, `mods/texture-packs/p/x.png`, `config/settings.toml`, **nicht** `International_Track___Field`/`game.toml`; vorhandene Zieldatei bleibt; `MigrateTest.rejects_non_install_and_self` (Ordner ohne `play/games` → ok=false, 0 Dateien; old == new → ok=false); `desktop_entry` enthält `Exec="<exe>"` mit Anführungszeichen und `Categories=Game;`.
- [ ] **Step 2–4:** RED, umsetzen (`std::filesystem`), GREEN.
- [ ] **Step 5:** Commit `Launcher: Übernahme alter Installationen und Verknüpfungen`.

### Task 5: Kindprozess `setup_process` und `--setup` ohne Oberfläche

**Files:** Create `launcher/src/setup_process.{h,cpp}`, `launcher/src/setup_headless.cpp`; Modify `main.cpp` (`Options`, `parse_args`, Abzweig vor `SDL_CreateWindow`), `CMakeLists.txt`; Create `tools/setup_test.sh`.

**Interfaces:**
```cpp
class SetupProcess {  // ein Lauf; Zeilen kommen auf einem eigenen Thread an
public:
    bool start(const std::vector<std::string>& args, const std::string& cwd, const std::string& log_path);
    std::vector<SetupEvent> poll();   // neue Ereignisse seit dem letzten Aufruf (thread-sicher)
    bool running() const;  int exit_code() const;  const RunSummary& summary() const;
    void stop();                      // schließt stdin (build_all --stop-on-stdin-eof); nach 10 s SDL_KillProcess
};
int run_setup_headless(const HeadlessOptions& o);  // Exit-Codes wie build_all: 0, 1, 2, 3
```
- stdin = `SDL_PROCESS_STDIO_APP`, stdout = APP, stderr in dieselbe Log-Datei (`play/setup.log`) über einen zweiten Lese-Thread; jede stdout-Zeile wird auch ins Log geschrieben.
- `--setup` Optionen: `--itf1996 <cue> --itf2000 <cue> --bios <f> --jobs N --build-type release|dev --allow-download --skip-hash-check --project-root <dir>`. Ablauf: `tools_check_cmd` → fehlt Blockierendes: Liste (Name, Quelle, Größe, Hinweis) auf stderr, Exit 1, außer `--allow-download` und Download vorhanden → `fetch_toolchain_cmd`; je Disc `verify_disc_cmd` (Exit 3 mit Text aus `disc_status_text`); dann `build_cmd`. Fortschritt als Textzeilen „itf1996: build 120/412“.
- Ohne Disc-Option: Exit 2 „mindestens eine Disc angeben“.

- [ ] **Step 1: Failing test** `tools/setup_test.sh` (Bash, wie `collection_test.sh`): legt in `${TMPDIR}` einen frischen Baum an (`git ls-files --recurse-submodules` + kopierter `launcher/build-dev`-Launcher unter `<frisch>/launcher/build-dev/`), ruft `itf-collection --setup --itf1996 "$D1"` und prüft danach `play/games/itf1996/International_Track___Field`, `disc.cfg`, Exit 0; zweiter Lauf mit ITF-2-Disc im `--itf1996`-Feld → Exit 3; Lauf ohne Disc → Exit 2.
- [ ] **Step 2:** `tools/setup_test.sh --itf1996 "$D1" --itf2000 "$D2"` → FAIL (unbekannte Option `--setup`).
- [ ] **Step 3:** Umsetzen.
- [ ] **Step 4:** Setup-Test grün; zusätzlich `tools/collection_test.sh` mit `--games-dir <frisch>/play/games` (bitgleich wie bisher).
- [ ] **Step 5:** Commit `Launcher: --setup ohne Oberfläche`.

### Task 6: Assistent in der Oberfläche

**Files:** Create `launcher/src/setup_wizard.{h,cpp}`; Modify `main.cpp`, `CMakeLists.txt`, `tools/collection_test.sh`.

**Interfaces:**
- Consumes: alles aus Task 2–5.
- Produces:
```cpp
enum class WizardStep { Welcome, Discs, Tools, Build, Done };
struct Wizard { /* Zustand, besitzt SetupProcess für Prüfung/Download/Build */ };
void wizard_open(Wizard& w, const WizardContext& ctx, bool rebuild);  // rebuild: Disc-Felder aus disc.cfg
// Zeichnet die aktuelle Seite; true, wenn der Assistent geschlossen werden soll (Spiele neu suchen).
bool wizard_draw(Wizard& w, SDL_Window* window, ImFont* title);
```
- `find_game` sucht zusätzlich `<root>/play/games/<id>/` direkt nach `--games-dir` (vor dem Paket-Layout).
- Kein gebautes Spiel → Assistent statt Startseite, Logzeile `itf-collection: Startseite: Assistent`. Sonst Knopf „Spiel hinzufügen / neu bauen…“ unter den Spielkarten.
- Seiten (Texte aus der Spec, Abschnitt „Ablauf im Assistenten“):
  1. Willkommen: Hinweis eigene Disc / nichts wird hochgeladen; Knöpfe „Weiter“, „Alte Installation übernehmen…“ (Ordnerdialog → `migrate_install`, Meldung), „Lizenzen anzeigen“ (Fenster mit `psxrecomp/LICENSE`, `recomp-ui/LICENSE`, `psxrecomp/bios/OpenBIOS.LICENSE` und den Dateien in `psxrecomp/runtime/licenses/`, Text aus den Dateien geladen).
  2. Discs: je Spiel Feld + „Datei wählen…“ (Filter `cue;iso;chd`) + Statuszeile (Prüfung startet beim Wählen; WrongGame prüft gegen das andere Spiel nach); Häkchen „Trotzdem versuchen“ nur bei Unknown; optional BIOS. „Weiter“ nur, wenn ≥ 1 Feld Ok oder (Unknown + Häkchen) und kein Feld WrongGame/Missing.
  3. Werkzeuge: `tools_check_cmd`; Liste der `missing` (Name, Hinweis als kopierbarer Text mit Knopf „Kopieren“ → `SDL_SetClipboardText`); Downloads mit Name, Quelle (Host der URL), Größe und Knopf „Herunterladen (≈ 210 MB)“ → `fetch_toolchain_cmd` mit Fortschrittsbalken; „Erneut prüfen“. Unter Windows davor `check_root` (zu lang / nicht beschreibbar / zu wenig Platz → Hinweis, Weiter gesperrt). Fehlt Python unter Windows: Hinweis „Python fehlt – kommt mit Teil 3“ (Download der Embeddable-Version ist Teil 3).
  4. Bauen: `build_cmd`; je Spiel ein Balken (Codegen = unbestimmt, build = done/total, Installation), „Details anzeigen“ (letzte 500 Logzeilen), Kerne (Standard `SDL_GetNumLogicalCPUCores()`), „Abbrechen“ → `stop()`. Bei Fehler: Fehlerzeile, Pfad `play/setup.log`, „Log-Ordner öffnen“ (`SDL_OpenURL("file://…/play")`).
  5. Fertig: „Verknüpfung anlegen“ (`create_shortcut`), „Zu den Spielen“ → schließt, Spiele werden neu gesucht.
- Fenster schließen während eines Laufs: `stop()` und auf Ende warten (höchstens 10 s), dann beenden.

- [ ] **Step 1: Failing test** in `tools/collection_test.sh`: neuer Fall `none` mit leerem `--games-dir` erwartet die Logzeile `Startseite: Assistent` und ein Bildschirmfoto (`--shot`).
- [ ] **Step 2:** Lauf → FAIL (Logzeile fehlt).
- [ ] **Step 3:** Umsetzen.
- [ ] **Step 4:** Collection-Test grün (alle Fälle); Bildschirmfotos jeder Seite (über `--setup-page <n>` nur mit `--shot`, nur Darstellung) ansehen; einmal durch die Oberfläche mit echter Disc bis „Fertig“ und Abbruch mitten im Build mit anschließendem Neustart, der fortsetzt.
- [ ] **Step 5:** Commit `Launcher: Setup-Assistent`.

### Task 7: Prüfung unter Windows (Wine) und Doku

**Files:** Modify `docs/NOTES.md`, `PLAN.md`, `docs/DECISIONS.md`, `CLAUDE.md` (Wichtige Pfade: `launcher/src/setup_*`, `tools/itf_tools.py`).

- [ ] **Step 1:** Windows-Launcher per Cross-Build, in einen frischen Baum kopieren, Embeddable-Python nach `.tools/python/` (aus dem Scratchpad, schon geladen), `wine itf-collection.exe --setup --itf1996 Z:\… --allow-download` mit `ITF_TOOLS_URL_OVERRIDE=file://…` auf das schon geladene Paket. Expected: Exit 0, race100 bitgleich (74/74) mit der installierten EXE. Wine-Abstürze bis zu 3 Läufe.
- [ ] **Step 2:** Pfad mit Leerzeichen und Umlaut (`…/ITF Prüfung/`) unter Linux mit `tools/setup_test.sh` laufen lassen. Expected: grün.
- [ ] **Step 3:** Doku: NOTES (Messwerte Pfadlänge/Platz, Wine-Ergebnis, ungeprüft: echtes Windows), DECISIONS (eigene Entscheidungen: Disc-Einstufung über Gegenprüfung, Stopp über stdin, Python unter Windows erst Teil 3), PLAN Phase 9 „Teil 2 fertig“.
- [ ] **Step 4:** Rauchtest `tools/smoke_test.sh` (Runtime unberührt, aber Build-Weg geändert) → bestanden. Commit `Phase 9: Setup-Assistent dokumentiert`.

---

**Nicht in diesem Plan (Teil 3/4 bzw. später):** Download des Embeddable-Pythons durch den Launcher (Teil 3), Release-ZIP-Skript und Launcher mit `lib/`/RPATH (Teil 3), APK aus dem Setup (Teil 4).
