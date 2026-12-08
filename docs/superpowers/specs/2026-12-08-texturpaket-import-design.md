# Entwurf: Texturpaket-Import auf den Startseiten

Stand 2026-12-08 · Phase 8 (Nacharbeit Texturtausch)

## Ziel und Grund
Falls es einmal ein HD-Texturpaket für ITF oder ITF 2 gibt (z. B. ein
DuckStation-Paket für SLES-00333 bzw. SLES-02448), soll ein Spieler es mit
wenigen Klicks installieren können, auf Linux, Windows und Android. Heute geht
das nur am Desktop über die Ordnerauswahl im Spiel-Launcher, und das Mod muss
man selbst einschalten. Unter Android geht es gar nicht.

## Ziele
- Auf der Collection-Startseite (Desktop, `launcher/`) und der Android-Startseite
  (`LauncherActivity`) je Spiel: **„Texturpaket importieren…“** und
  **„Texturpaket entfernen“**.
- Quelle: eine **ZIP-Datei** oder ein **Ordner**.
- Nach dem Import ist das Mod „HD Texture Packs“ für dieses Spiel an, mit
  `replacements = true` und `dump = false`. Der nächste Spielstart zeigt das Paket.
- Jedes Spiel einzeln: Der Import für ein Spiel setzt das andere nicht voraus.

## Nicht-Ziele
- Kein Import im Spielmenü während des Spiels (Weg B verworfen).
- Keine 7z- oder RAR-Archive, kein ZIP64 (über 4 GB). Klare Fehlermeldung.
- Kein Herunterladen von Paketen, keine Paketliste.
- Keine Änderung an psxrecomp oder recomp-ui.

## Darf nicht passieren
- Dateien außerhalb des Paketordners schreiben (Pfade mit `..` oder absolut im
  ZIP werden abgelehnt).
- Andere Mod-Einstellungen (z. B. Widescreen) in `state.toml` verlieren.
- Ein halb kopiertes Paket als fertig melden: erst in einen Zwischenordner,
  dann umbenennen.
- Spiellogik berühren. Der Import ändert nur Dateien vor dem Spielstart.

## Ansätze
- **A – Startseiten (gewählt vom Nutzer):** Import in unseren eigenen
  Startseiten, beide Submodule bleiben unverändert.
- B – Spielmenü: überall gleich, aber Dateiauswahl in recomp-ui nötig (unter
  Android über Java), Wirkung erst nach Neustart, Änderungen an zwei Submodulen.
- C – nur Android: kleinster Aufwand, am Desktop kein ZIP und kein
  automatisches Einschalten.

## Aufbau
**Zielordner:** der Standardordner der Runtime,
`<Spielordner>/mods/texture-packs/<Spiel-ID>/` (Desktop neben der EXE,
Android `files/games/<spiel>/mods/texture-packs/<Spiel-ID>/`). Die Runtime nimmt
ihn, solange in `state.toml` kein eigener Pfad steht.

**Was übernommen wird:**
- Hat die Quelle irgendwo einen Ordner `replacements/`, wird dessen Inhalt
  übernommen (der erste, flachste Treffer).
- Sonst gilt der ganze Inhalt als Ersatzbilder. Ein einzelner oberster Ordner
  (z. B. `SLES-02448/`) wird dabei übersprungen.
- Übernommen werden nur `.png .jpg .jpeg .webp` (Unterordner bleiben erhalten)
  und eine `config.yaml` neben `replacements/` bzw. im Paketstamm.
- Findet sich kein einziges Bild: Abbruch mit Meldung, nichts geändert.

**Ablauf:** Bilder nach `replacements.import-tmp/` schreiben → altes
`replacements/` löschen → umbenennen. `dumps/` bleibt unberührt. Liegt schon ein
Paket vor, fragt die Startseite vorher („Vorhandenes Paket ersetzen?“).

**Entfernen:** löscht `replacements/` und `config.yaml` (mit Rückfrage),
`dumps/` bleibt. Schaltet das Mod aus.

**`state.toml`:** Die Startseite schreibt die Datei blockweise neu: Blöcke
`[[package]]`/`[[feature]]` von `psx.enhancement.hd-textures` werden ersetzt,
alle anderen bleiben Wort für Wort erhalten. Version des Pakets aus dem
mitgelieferten Manifest gelesen, nicht fest im Code. Ein eigener
Paketpfad (`[feature.resources] pack`) wird dabei entfernt, damit der
Standardordner gilt.

**Desktop:** C++ im Launcher. Datei- bzw. Ordnerauswahl über SDL3
(`SDL_ShowOpenFileDialog`, `SDL_ShowOpenFolderDialog`). ZIP mit eigenem kleinem
Leser (Zentralverzeichnis, Methoden „stored“ und „deflate“); entpackt wird mit
`stbi_zlib_decode_noheader_buffer` aus dem schon vorhandenen `stb_image.h`
(recomp-ui). **Keine neue Bibliothek** (statt miniz; spart einen Download).
Import in einem Hintergrund-Thread mit Fortschrittsanzeige.

**Android:** Java in `GameData`/`LauncherActivity`. ZIP über
`ACTION_OPEN_DOCUMENT` und `java.util.zip.ZipInputStream`, Ordner über
`ACTION_OPEN_DOCUMENT_TREE` und `DocumentsContract`. Hintergrund-Thread wie
beim Disc-Import.

**Gemeinsame Regeln** (welche Dateien, `replacements/` finden, `state.toml`)
gibt es zweimal (C++ und Java). Beide bekommen denselben Testfall.

## Prüfung
- Einheitentest Desktop (`launcher_texture_import_test`): ZIP mit und ohne
  `replacements/`, mit oberstem Ordner, mit `..`-Pfad (abgelehnt), ohne Bilder
  (abgelehnt); `state.toml` mit Widescreen-Eintrag bleibt erhalten.
- Linux: Import des Testpakets aus der Phase-8-Prüfung (Bahntextur) als ZIP und
  als Ordner, dann 100 m: Ersatztextur sichtbar, Zeit gleich.
- Android (Pad 6): dasselbe ZIP über die Startseite. APK per `adb push`, der
  Nutzer installiert von Hand.
- Windows: nur gebaut (kein Windows-Rechner zum Testen), so im Bericht genannt.

## Dem Bauenden überlassen
Genaue Texte der Buttons und Meldungen, Fortschrittsanzeige, Aufteilung in
Dateien.
