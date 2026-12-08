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
  (`files/games/<spiel>/mods/texture-packs/`). Ohne Entwicklerzugang kommt man
  dort noch nicht hin; ein Import über die Startseite fehlt.
- Ersatztexturen ändern nur die Darstellung. Zeiten, Weiten und Spielstände
  bleiben gleich.
- Mehr zum Format: `psxrecomp/docs/HD_TEXTURE_PACKS.md` und
  `psxrecomp/docs/DUCKSTATION_TEXTURE_FORMAT.md`.
