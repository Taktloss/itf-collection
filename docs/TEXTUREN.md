# Eigene Texturen (HD-Texturpakete)

Beide Spiele können ihre Originaltexturen als PNG speichern („dumpen“) und
beim Spielen durch eigene, auch höher aufgelöste Bilder ersetzen. Das macht
das Mod **HD Texture Packs** aus psxrecomp. Es ist standardmäßig aus.

Die Collection liefert **keine** Ersatztexturen mit. Gedumpte Texturen sind
Grafik aus dem Spiel: Sie bleiben auf dem eigenen Rechner und werden nicht
weitergegeben.

## Wo die Dateien liegen

Je Spiel ein Ordner neben dem Programm des Spiels:

```
mods/texture-packs/SLES-00333/   International Track & Field
mods/texture-packs/SLES-02448/   International Track & Field 2
    dumps/          hier legt der Dump-Modus die Originale ab
    replacements/   hier liegen die Ersatzbilder
```

Beim ersten Einschalten legt der Launcher den Ordner an. Über **Open folder**
öffnet er sich, **Change folder** wählt einen anderen Ordner (zum Beispiel ein
heruntergeladenes Paket).

## Paket importieren (Startseite)

Ein fertiges Paket, etwa ein DuckStation-Paket für SLES-00333 oder SLES-02448,
installiert die Startseite der Collection mit einem Klick, am PC wie unter
Android:

1. Bei dem Spiel **Texturpaket importieren…** (Android: **Texturpaket…**)
   wählen.
2. **ZIP-Datei** oder **Ordner** wählen.
3. Die Startseite kopiert die Bilder nach `replacements/` und schaltet
   **HD Texture Packs** mit **Load replacements** ein. Die Karte zeigt dann
   „Texturen: eigenes Paket“. Das Paket wirkt beim nächsten Spielstart.

**Entfernen** löscht das Paket wieder und schaltet das Mod aus. Eigene Dumps
in `dumps/` bleiben bei beidem erhalten. Ein Spiel hat immer höchstens ein
Paket; ein neuer Import ersetzt das alte.

Was übernommen wird: Enthält das Paket einen Ordner `replacements/`, dessen
Inhalt; sonst alle Bilder (ein gemeinsamer oberster Ordner wie `SLES-02448/`
fällt weg). Dazu eine `config.yaml` im Paketstamm. Nicht möglich sind 7z- und
RAR-Archive, verschlüsselte ZIPs und ZIPs über 4 GB: vorher selbst entpacken
und den Ordner wählen.

Die Startseite erscheint auch, wenn nur ein Spiel installiert ist. Wer ein
Spiel ohne die Collection startet, kann ein Paket weiterhin über die
Mods-Liste im Spiel-Launcher wählen (**Select Texture Pack Folder**, danach
**Load replacements** einschalten).

## Texturen dumpen

1. In der Mods-Liste des Spiels **HD Texture Packs** einschalten.
2. **Load replacements** aus, **Dump textures** an.
3. Spielen und die Stellen besuchen, deren Texturen gebraucht werden. Jedes
   Event lädt eigene Texturen.
4. Das Spiel beenden. Erst dann sind alle PNG-Dateien in `dumps/` geschrieben.

Ein 100-m-Lauf ergibt bei ITF etwa 40, bei ITF 2 etwa 120 Texturen: Trikots,
Gesichter, Bahn, Tribünen, Logos, Schrift.

## Texturen ersetzen

1. Gewünschte PNGs aus `dumps/` nach `replacements/` kopieren. Der
   **Dateiname muss bleiben**, er enthält die Kennung der Originaltextur.
   Unterordner in `replacements/` sind erlaubt.
2. Die Bilder bearbeiten oder vergrößern. Das Seitenverhältnis muss bleiben;
   am besten ein ganzzahliges Vielfaches (2×, 4×). Durchsichtige Stellen
   (Alpha 0) bleiben durchsichtig.
3. **Load replacements** an, **Dump textures** aus.
4. Spiel starten. Neue oder geänderte Dateien werden erst beim nächsten Start
   gelesen.

Erlaubt sind PNG, JPEG und WebP, höchstens 8192 Pixel je Seite. Das Format
ist das von DuckStation; Pakete für die PAL-Fassungen (SLES-00333,
SLES-02448) aus DuckStation sollten also passen (nicht mit einem echten Paket geprüft). Pakete für andere Regionen
passen meist nicht.

## Grenzen

- **Renderer:** Ersatzbilder zeigt nur **OpenGL** an (unter Android OpenGL
  ES). Mit Vulkan oder dem Software-Renderer bleibt die Originalgrafik; dumpen
  geht dort trotzdem.
- **Android:** Der Ordner liegt im privaten Bereich der App
  (`files/games/<spiel>/mods/texture-packs/`). Pakete kommen über den Import
  auf der Startseite hinein; an die Dumps kommt man ohne Entwicklerzugang
  nicht heran.
- Ersatztexturen ändern nur die Darstellung. Zeiten, Weiten und Spielstände
  bleiben gleich.
- Mehr zum Format: `psxrecomp/docs/HD_TEXTURE_PACKS.md` und
  `psxrecomp/docs/DUCKSTATION_TEXTURE_FORMAT.md`.
