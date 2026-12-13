# Logo

Eigenes Logo der ITF Collection (Läufer-Piktogramm auf Tartanbahn), Teil des Projektcodes unter MIT. Keine Grafiken aus den Spielen und kein Konami-Logo.

| Datei | Zweck |
|---|---|
| `icon-src.svg`, `banner-src.svg`, `social-src.svg` | Quellen zum Bearbeiten (Text als Schrift „Inter Display“) |
| `logo.svg`, `logo-512.png` | Symbol, quadratisch |
| `banner.svg` | Kopf der README (Text in Pfade umgewandelt, braucht keine Schrift) |
| `social.svg`, `social-preview.png` | GitHub-Vorschaubild 1280 × 640 (Settings → Social preview) |

Neu erzeugen nach Änderungen an den Quellen:

```bash
inkscape banner-src.svg --export-text-to-path --export-plain-svg --export-filename=banner.svg
inkscape social-src.svg --export-text-to-path --export-plain-svg --export-filename=social.svg
inkscape icon-src.svg --export-plain-svg --export-filename=logo.svg
magick -background none logo.svg -resize 512x512 logo-512.png
magick -background none social.svg social-preview.png
```

Farben: Nachtblau `#1c3264` → `#0b1330`, Bahnrot `#c8341f` → `#f26b38`, Hellblau `#7fb4ff`, Gold `#ffe08a`.
