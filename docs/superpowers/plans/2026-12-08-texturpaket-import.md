# Texturpaket-Import – Umsetzungsplan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Ziel:** Auf der Collection-Startseite (Desktop) und der Android-Startseite je Spiel ein HD-Texturpaket aus ZIP oder Ordner importieren bzw. entfernen; das Mod „HD Texture Packs“ wird dabei passend ein- bzw. ausgeschaltet.

**Aufbau:** Eine reine Logikschicht je Plattform (C++ im Launcher, Java in der App) ohne UI-Abhängigkeit, mit gleichen Regeln und gleichen Testfällen. Darüber je eine dünne UI-Schicht (ImGui bzw. Android-Views) mit Dateiauswahl des Systems und Hintergrund-Thread.

**Technik:** C++17, SDL3-Dialoge, `stb_image.h` (Inflate) und `stb_image_write.h` (nur im Test, Deflate) aus recomp-ui; Java mit `java.util.zip`, Storage Access Framework.

**Entwurf:** `docs/superpowers/specs/2026-12-08-texturpaket-import-design.md`

## Globale Vorgaben
- Keine Änderung an `psxrecomp/` oder `recomp-ui/` (nur deren Dateien einbinden).
- Keine neue Bibliothek, kein Download.
- Zielordner: `<Spielordner>/mods/texture-packs/<Seriennummer>/` (`SLES-00333`, `SLES-02448`); darin `replacements/`, `dumps/`, `config.yaml`.
- Übernommen werden nur Dateien mit Endung `.png .jpg .jpeg .webp` (Groß-/Kleinschreibung egal) und `config.yaml`.
- `dumps/` wird nie angefasst.
- Mod-Kennungen: Paket `psx.enhancement.hd-textures`, Feature `hd-textures`, Werte `replacements`, `dump` als Zeichenketten `"true"`/`"false"`.
- Version des Pakets = Name des einzigen Unterordners von `<Spielordner>/mods/bundled/psx.enhancement.hd-textures/`; fehlt er, Zeile `version` weglassen.
- Kein Spiel setzt das andere voraus. Fehlt ein Spiel, fehlen nur seine Buttons.
- Texte in der UI deutsch, Bezeichner englisch. Commits deutsch, ein Thema je Commit, mit `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- Kein Spiel-, Disc- oder Dump-Material ins Repo; Testpakete erzeugen die Tests selbst.

## Prüfschwerpunkte
1. ZIP von Windows-Werkzeugen mit `\` als Trenner → wie `/` behandeln (Test `backslash_paths`).
2. Ordner `Replacements/` oder Endung `.PNG` → gilt (Test `case_insensitive`).
3. ZIP aus macOS mit `__MACOSX/` und `._*`-Dateien → diese überspringen (Test `macos_junk`).
4. Verschlüsselte Einträge oder unbekannte Kompressionsmethode → klare Meldung, nichts geändert (Test `unsupported_entry`).
5. `state.toml` fehlt oder hat Windows-Zeilenenden → wird angelegt bzw. korrekt fortgeschrieben (Tests `state_missing`, `state_crlf`).

---

### Task 1: Gemeinsame Regeln in C++ (Auswahl der Dateien, `state.toml`)

**Dateien:**
- Neu: `launcher/src/texture_pack_rules.h`, `launcher/src/texture_pack_rules.cpp`
- Neu: `launcher/tests/test_texture_pack_rules.cpp`
- Ändern: `launcher/CMakeLists.txt` (Quelle in `itf-collection`, Testziel `launcher_texture_rules_test`)

**Schnittstellen (Produziert):**
```cpp
struct PackCopy { std::string source; std::string target; }; // target relativ zum Paketstamm, '/'-getrennt
// Wählt aus allen Dateipfaden der Quelle ('/' oder '\\' getrennt) die Kopien.
// false + error bei: absolutem Pfad, Segment "..", keinem einzigen Bild.
bool texture_pack_plan(const std::vector<std::string>& paths,
                       std::vector<PackCopy>& copies, std::string& error);
// Ersetzt in state.toml alle [[package]]/[[feature]]-Blöcke von psx.enhancement.hd-textures
// (samt ihrer Untertabellen) und hängt bei enabled einen frischen Satz an.
std::string mod_state_set_hd_textures(const std::string& state_text, bool enabled,
                                      const std::string& version);
```

Regeln für `texture_pack_plan` (Algorithmus, sonst offen):
- Pfade normalisieren (`\` → `/`), Einträge, die auf `/` enden, sind Ordner und werden ignoriert; `__MACOSX/…` und Dateien mit Namen `._*` überspringen.
- Gibt es ein Segment `replacements` (ohne Groß-/Kleinschreibung): den Treffer mit den wenigsten Segmenten davor nehmen; alles darunter wird `replacements/<Rest>`; `config.yaml` im Ordner direkt darüber wird `config.yaml`.
- Sonst: haben alle Dateien dasselbe erste Segment, dieses abschneiden; dann wird jedes Bild `replacements/<Pfad>`, ein `config.yaml` im Stamm wird `config.yaml`.
- Nur Bilder und `config.yaml` landen in `copies`; Ordner `dumps/` wird übersprungen.

Regeln für `mod_state_set_hd_textures`:
- Text in Blöcke teilen: ein Block beginnt mit einer Zeile, die (nach Leerraum) mit `[` anfängt. Untertabellen `[package.*]`/`[feature.*]` gehören zum vorigen `[[package]]`/`[[feature]]`-Block.
- Blöcke entfernen, deren `id` bzw. `package_id` `"psx.enhancement.hd-textures"` ist. Alles andere bleibt zeichengleich; `\r\n` bleibt `\r\n`.
- Leerer Text → mit `format_version = 2` beginnen.
- Bei `enabled` anhängen (mit `version`-Zeile nur, wenn nicht leer):
```toml

[[package]]
id = "psx.enhancement.hd-textures"
version = "<version>"

[[feature]]
package_id = "psx.enhancement.hd-textures"
id = "hd-textures"
enabled = true
[feature.values]
dump = "false"
replacements = "true"
```
- Bei `!enabled` nur entfernen (kein `[feature.resources]` – der Standardordner der Runtime gilt).

- [ ] **Schritt 1: Test schreiben** (`launcher/tests/test_texture_pack_rules.cpp`, eigenes `main`, gibt bei Fehler `1` zurück)
  - `with_replacements`: `{"pack/SLES-02448/replacements/a.png","pack/SLES-02448/replacements/sub/b.PNG","pack/SLES-02448/config.yaml","pack/SLES-02448/dumps/x.png"}` → Ziele `replacements/a.png`, `replacements/sub/b.PNG`, `config.yaml`; 3 Kopien.
  - `flat_with_top_folder`: `{"SLES-00333/a.png","SLES-00333/b/c.webp","SLES-00333/readme.txt"}` → `replacements/a.png`, `replacements/b/c.webp`; 2 Kopien.
  - `flat_no_top_folder`: `{"a.png","b.jpg"}` → `replacements/a.png`, `replacements/b.jpg`.
  - `case_insensitive`: `{"Replacements/A.PNG"}` → `replacements/A.PNG`.
  - `backslash_paths`: `{"pack\\replacements\\a.png"}` → `replacements/a.png`.
  - `macos_junk`: `{"__MACOSX/replacements/._a.png","replacements/a.png","replacements/._b.png"}` → nur `replacements/a.png`.
  - `rejects_dotdot`: `{"replacements/../../evil.png"}` → `false`, `error` nicht leer.
  - `rejects_absolute`: `{"/etc/a.png"}` und `{"C:/a.png"}` → `false`.
  - `rejects_no_images`: `{"readme.txt"}` → `false`, Fehler enthält „keine Bilder“.
  - `state_keeps_widescreen`: Eingabe = Inhalt von `games/itf2000/tests/mods_widescreen.toml` plus ein alter hd-textures-Satz mit `[feature.resources] pack = "/x"`; Ausgabe enthält den Widescreen-Satz zeichengleich, genau einmal `id = "hd-textures"`, kein `pack =`, `replacements = "true"`.
  - `state_disable`: dieselbe Eingabe mit `enabled=false` → kein `hd-textures` mehr, Widescreen unverändert.
  - `state_missing`: `""` → beginnt mit `format_version = 2`, enthält den Satz.
  - `state_crlf`: Eingabe mit `\r\n` → Widescreen-Teil behält `\r\n`.
  - `state_no_version`: `version=""` → keine Zeile `version =` im hd-textures-Satz.
- [ ] **Schritt 2:** `cmake --build launcher/build --target launcher_texture_rules_test` → schlägt fehl (Funktionen fehlen).
- [ ] **Schritt 3:** `texture_pack_rules.cpp` umsetzen, im CMake eintragen.
- [ ] **Schritt 4:** `launcher/build/launcher_texture_rules_test` → `alle Prüfungen bestanden`, Rückgabe 0.
- [ ] **Schritt 5: Commit** `Launcher: Regeln für den Texturpaket-Import`

### Task 2: ZIP-Leser und Import/Entfernen in C++

**Dateien:**
- Neu: `launcher/src/zip_reader.h`, `launcher/src/zip_reader.cpp` (enthält `#define STB_IMAGE_IMPLEMENTATION` mit `STBI_ONLY_PNG`, damit Inflate verfügbar ist)
- Neu: `launcher/src/texture_pack_import.h`, `launcher/src/texture_pack_import.cpp`
- Neu: `launcher/tests/test_texture_pack_import.cpp`
- Ändern: `launcher/CMakeLists.txt` (Quellen, Testziel `launcher_texture_import_test`)

**Schnittstellen:**
- Konsumiert: `texture_pack_plan`, `mod_state_set_hd_textures`, `PackCopy` (Task 1).
- Produziert:
```cpp
struct ZipEntry { std::string name; uint32_t method, flags, crc32; uint64_t compressed, size, local_offset; };
bool zip_list(const std::string& zip_path, std::vector<ZipEntry>& entries, std::string& error);
bool zip_read(const std::string& zip_path, const ZipEntry& entry, std::vector<unsigned char>& data, std::string& error);

using ImportProgress = std::function<void(size_t done, size_t total)>;
// source: ZIP-Datei (Endung .zip, egal welche Schreibweise) oder Ordner.
bool texture_pack_import(const std::string& source, const std::string& game_dir,
                         const std::string& serial, const ImportProgress& progress, std::string& error);
bool texture_pack_remove(const std::string& game_dir, const std::string& serial, std::string& error);
bool texture_pack_present(const std::string& game_dir, const std::string& serial); // replacements/ enthält mind. ein Bild
std::string hd_textures_bundled_version(const std::string& game_dir);
```
Vorgaben:
- `zip_list`: End-of-central-directory suchen (letzte 65 557 Byte), Zentralverzeichnis lesen. ZIP64 (Werte `0xFFFFFFFF` bzw. Signatur `0x06064b50`) → Fehler „ZIP über 4 GB wird nicht unterstützt“.
- `zip_read`: Methode 0 kopieren, Methode 8 mit `stbi_zlib_decode_noheader_buffer` in einen Puffer der Größe `size`; Ergebnislänge ≠ `size` oder CRC-32 falsch → Fehler. Flag-Bit 0 (verschlüsselt) oder andere Methode → Fehler „Eintrag <name>: nicht unterstützt (verschlüsselt oder unbekannte Kompression)“. Einträge über 256 MiB → Fehler.
- `texture_pack_import`: erst alle Pfade sammeln, `texture_pack_plan`; vor dem Schreiben **alle** ZIP-Einträge der Kopierliste auf Methode/Flags prüfen. Dann in `<pack>/replacements.import-tmp/` (vorher löschen) schreiben, danach altes `replacements/` löschen und umbenennen; `config.yaml` danach ersetzen oder (wenn das Paket keine hat) löschen. Dann `mods/state.toml` über `mod_state_set_hd_textures(…, true, hd_textures_bundled_version(game_dir))` schreiben (über `state.toml.tmp` + Umbenennen). Bei Fehler: Zwischenordner löschen, vorhandenes Paket bleibt unverändert.
- `texture_pack_remove`: `replacements/` und `config.yaml` löschen, Mod aus (`mod_state_set_hd_textures(…, false, …)`); `dumps/` bleibt.
- Dateisystem mit `std::filesystem` (UTF-8-Pfade über `std::filesystem::u8path`, wegen Windows).

- [ ] **Schritt 1: Test schreiben.** Der Test baut sich seine ZIPs selbst (kleiner Schreiber im Test: lokaler Header, Daten, Zentralverzeichnis, EOCD; Deflate über `stbi_zlib_compress` aus `stb_image_write.h`, davon 2 Byte Kopf und 4 Byte Adler entfernen) in einem Ordner unter `$TMPDIR`. Ein „Spielordner“ wird angelegt mit `mods/bundled/psx.enhancement.hd-textures/1.0.0/manifest.toml` und `mods/state.toml` = Widescreen-Satz.
  - `import_zip_deflate`: ZIP mit `pack/replacements/a.png` (deflate, 4 KiB Zufallsbytes) und `pack/config.yaml` (stored) → Datei unter `mods/texture-packs/SLES-02448/replacements/a.png` bytegleich, `config.yaml` da, `state.toml` enthält Widescreen und `version = "1.0.0"`, `replacements = "true"`, `texture_pack_present` = true.
  - `import_folder`: Ordner mit `a.png`, `b/c.png` → `replacements/a.png`, `replacements/b/c.png`.
  - `reimport_replaces`: zweiter Import mit nur `z.png` → `a.png` weg, `z.png` da, `config.yaml` weg, `dumps/keep.png` (vorher angelegt) noch da.
  - `rejects_dotdot_zip`: ZIP mit `../../evil.png` → `false`; außerhalb des Paketordners keine neue Datei; vorheriges Paket unverändert.
  - `unsupported_entry`: ZIP mit Flag-Bit 0 gesetzt → `false`, Meldung enthält „nicht unterstützt“, Paket unverändert, `replacements.import-tmp` existiert nicht.
  - `bad_crc`: ein Byte der Daten verändert → `false`.
  - `remove`: nach Import → `replacements/` weg, `dumps/keep.png` da, `state.toml` ohne hd-textures, Widescreen da.
  - `no_state_file`: ohne `mods/state.toml` → wird angelegt.
- [ ] **Schritt 2:** Testziel bauen → schlägt fehl.
- [ ] **Schritt 3:** `zip_reader.cpp` und `texture_pack_import.cpp` umsetzen.
- [ ] **Schritt 4:** `launcher/build/launcher_texture_import_test` → Rückgabe 0; dazu `launcher_texture_rules_test` und `launcher_presets_test` weiter grün.
- [ ] **Schritt 5: Commit** `Launcher: Texturpakete aus ZIP oder Ordner importieren`

### Task 3: Buttons auf der Desktop-Startseite

**Dateien:** Ändern `launcher/src/main.cpp` (Spielkarte, Popups, Thread), ggf. `card_h`.

**Schnittstellen:** Konsumiert `texture_pack_import`, `texture_pack_remove`, `texture_pack_present` (Task 2); `CollectionGame::serial`, `GameEntry::exe_dir`.

Verhalten:
- In jeder Karte eines gebauten Spiels eine Zeile: `Texturen: <„eigenes Paket“ | „original“>` und Buttons **„Texturpaket importieren…“**, **„Entfernen“** (nur aktiv, wenn `texture_pack_present`).
- „importieren…“ öffnet ein kleines Popup mit **„ZIP-Datei…“** (`SDL_ShowOpenFileDialog`, Filter `ZIP-Archiv` / `zip`) und **„Ordner…“** (`SDL_ShowOpenFolderDialog`). Liegt schon ein Paket vor, vorher Popup „Vorhandenes Texturpaket ersetzen?“ (Ja/Abbrechen).
- Import im `std::thread`; Fortschritt über `std::atomic<size_t>` als `ImGui::ProgressBar`; Buttons „Spielen“, Import und Entfernen sind solange gesperrt. Ergebnis als Zeile unter den Karten: „Texturpaket für <Titel> übernommen (<n> Bilder). Wirkt beim nächsten Start.“ bzw. „Texturpaket nicht übernommen: <Fehler>“.
- „Entfernen“ fragt „Texturpaket von <Titel> entfernen? Eigene Dumps bleiben.“
- Die SDL-Dialog-Callbacks laufen evtl. auf einem anderen Thread: Ergebnis nur in eine mit Mutex geschützte Variable schreiben, die Hauptschleife startet den Import.

- [ ] **Schritt 1:** Umsetzen, `cmake --build launcher/build` ohne Warnungen neu.
- [ ] **Schritt 2:** Prüfen mit `--shot`: `launcher/build/itf-collection --shot <scratchpad>/launcher_tex.png --games-dir <Ordner mit beiden Spielen>` → Bild zeigt beide Karten mit Texturzeile.
- [ ] **Schritt 3:** Handprüfung Linux: Bahntextur-Paket (Scratchpad `hdpack1`) als ZIP (`cd hdpack1 && zip -r ../hdpack1.zip .`) über den Button importieren; dann 100 m mit `tools/capture_test.sh … --to 5100` ohne `--mod-state`, aber mit dem Spielordner, in dem importiert wurde → Ersatztextur sichtbar; Zeit wie Referenz. Danach „Entfernen“ → Originaltextur.
- [ ] **Schritt 4:** `tools/build_all.sh` für Windows (bestehender Weg) baut ohne Fehler.
- [ ] **Schritt 5: Commit** `Launcher: Texturpaket importieren und entfernen je Spiel`

### Task 4: Gemeinsame Regeln und Import in Java

**Dateien:**
- Neu: `android/java/org/itfcollection/app/TexturePackImport.java` (keine `android.*`-Importe)
- Neu: `android/tests/TexturePackImportTest.java`, `android/tests/run_tests.sh` (übersetzt beide mit Host-`javac` nach `$TMPDIR` und startet den Test)

**Schnittstellen (Produziert):**
```java
final class TexturePackImport {
    interface Source { List<String> paths() throws IOException; InputStream open(String path) throws IOException; }
    interface Progress { void update(long done, long total); }
    static final class Copy { final String source, target; }
    static List<Copy> plan(List<String> paths) throws IOException;               // Regeln wie texture_pack_plan
    static String setHdTextures(String stateText, boolean enabled, String version); // wie mod_state_set_hd_textures
    static Source zipSource(File zip) throws IOException;                         // java.util.zip.ZipFile
    static int importPack(Source src, File gameDir, String serial, Progress p) throws IOException; // Anzahl Bilder
    static void removePack(File gameDir, String serial) throws IOException;
    static boolean present(File gameDir, String serial);
    static String bundledVersion(File gameDir);
}
```
Gleiches Verhalten wie Task 1/2 (Zwischenordner, `dumps/` bleibt, `state.toml` über `.tmp`). Ein ZIP über SAF wird erst in `cacheDir` kopiert und dann mit `zipSource` gelesen (Task 5).

- [ ] **Schritt 1: Test schreiben** mit denselben Fällen wie Task 1 (alle) und Task 2 (`import_zip_deflate`, `import_folder` über eine `Source` auf einen Ordner, `reimport_replaces`, `rejects_dotdot_zip`, `remove`, `no_state_file`). ZIPs erzeugt der Test mit `java.util.zip.ZipOutputStream`.
- [ ] **Schritt 2:** `android/tests/run_tests.sh` → schlägt fehl.
- [ ] **Schritt 3:** `TexturePackImport.java` umsetzen.
- [ ] **Schritt 4:** `android/tests/run_tests.sh` → `alle Prüfungen bestanden`.
- [ ] **Schritt 5: Commit** `Android: Regeln für den Texturpaket-Import`

### Task 5: Buttons auf der Android-Startseite

**Dateien:** Ändern `android/java/org/itfcollection/app/LauncherActivity.java`; neu `android/java/org/itfcollection/app/DocumentTreeSource.java` (`TexturePackImport.Source` über `DocumentsContract.buildChildDocumentsUriUsingTree`, rekursiv).

**Schnittstellen:** Konsumiert alles aus Task 4; `Games.Game.serial`, `GameData.dataDir`.

Verhalten wie Desktop: Zeile „Texturen: eigenes Paket | original“, Buttons **„Texturpaket…“** (Dialog: „ZIP-Datei“ → `ACTION_OPEN_DOCUMENT` mit Typ `application/zip`; „Ordner“ → `ACTION_OPEN_DOCUMENT_TREE`) und **„Entfernen“**; Rückfrage beim Ersetzen und Entfernen; Fortschritt und Ergebnis wie beim Disc-Import; `busy` sperrt alles. Neue Request-Codes `REQUEST_PACK_ZIP = 2`, `REQUEST_PACK_TREE = 3`.

- [ ] **Schritt 1:** Umsetzen; `tools/android/build_apk.sh` (bzw. der übliche Weg über `tools/build_all.sh`) baut.
- [ ] **Schritt 2:** APK per `adb push` nach `/sdcard/Download`; der Nutzer installiert von Hand.
- [ ] **Schritt 3:** Gerät: Testpaket-ZIP per `adb push` nach `/sdcard/Download`, über die Startseite importieren; 100 m starten → Ersatztextur sichtbar (Bildschirmfoto über `adb exec-out screencap`). Dann „Entfernen“ → Original.
- [ ] **Schritt 4: Commit** `Android: Texturpaket importieren und entfernen je Spiel`

### Task 6: Doku und Abschluss

**Dateien:** `docs/TEXTUREN.md` (Import beschreiben, Android-Grenze streichen, ZIP-Grenzen nennen), `docs/NOTES.md` (Abschnitt „Phase 8 – Texturpaket-Import“: Prüfungen, Windows nur gebaut), `docs/DECISIONS.md` (Startseiten statt Spielmenü; eigener ZIP-Leser statt miniz).

- [ ] **Schritt 1:** Doku schreiben.
- [ ] **Schritt 2:** `git status`: keine Spieldaten, keine Testpakete.
- [ ] **Schritt 3:** `tools/smoke_test.sh --itf1996 <cue> --itf2000 <cue>` (Launcher berührt keine Runtime, trotzdem zur Sicherheit, weil `tools/build_all.sh` neu baute) → „Rauchtest bestanden“.
- [ ] **Schritt 4: Commit** `Phase 8: Texturpaket-Import auf den Startseiten dokumentiert`
