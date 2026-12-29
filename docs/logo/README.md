# Logo

Eigenes Logo der ITF Collection (Läufer-Piktogramm auf Tartanbahn), Teil des Projektcodes unter MIT. Keine Grafiken aus den Spielen und kein Konami-Logo.

| Datei | Zweck |
|---|---|
| `icon-src.svg`, `banner-src.svg`, `social-src.svg` | Quellen zum Bearbeiten (Text als Schrift „Inter Display“) |
| `logo.svg`, `logo-512.png` | Symbol, quadratisch |
| `banner.svg` | Kopf der README (Text in Pfade umgewandelt, braucht keine Schrift) |
| `social.svg`, `social-preview.png` | GitHub-Vorschaubild 1280 × 640 (Settings → Social preview) |
| `game1-src.svg`, `game2-src.svg` → `game1.svg`, `game2.svg` | Spiel-Icons mit Nummer |
| `android-bleed-src.svg` | Android-Icon randlos (adaptives Icon, 108 dp) |

## Wo die Icons benutzt werden

| Ziel | Datei | Eingebunden über |
|---|---|---|
| Launcher-Fenster, Linux-Menüeintrag | `launcher/assets/itf-collection.png` | in die EXE eingebettet (`launcher/cmake/embed_png.cmake`, `app_icon.cpp`); der Setup-Assistent legt es unter `~/.local/share/icons/hicolor/256x256/apps/` ab |
| Hauptmenü des Launchers | `launcher/assets/menu-bg.jpg`, `menu-title.png` | erzeugt von `docs/logo/menu_art.py` (inkscape, magick), eingebettet über `menu_art.cpp` |
| Launcher-EXE unter Windows | `launcher/assets/itf-collection.ico` | `launcher/src/itf-collection.rc` |
| AppImage | `launcher/assets/itf-collection.png` | `tools/package.sh` |
| Spiel-Fenster und Spiel-EXE | `games/*/assets/psxrecomp.{png,ico,svg}` | `APP_ICON` in `games/*/CMakeLists.txt` (Dateiname von psxrecomp vorgegeben) |
| Android-App | `android/res/` | `tools/android/build_apk.sh` (`aapt2 compile`) |

Neu erzeugen nach Änderungen an den Quellen:

```bash
inkscape banner-src.svg --export-text-to-path --export-plain-svg --export-filename=banner.svg
inkscape social-src.svg --export-text-to-path --export-plain-svg --export-filename=social.svg
inkscape icon-src.svg --export-plain-svg --export-filename=logo.svg
magick -background none logo.svg -resize 512x512 logo-512.png
magick -background none social.svg social-preview.png
for n in 1 2; do inkscape game$n-src.svg --export-text-to-path --export-plain-svg --export-filename=game$n.svg; done
# Icons im Projekt (vom Repo-Wurzelordner aus):
ICO="-define icon:auto-resize=256,128,64,48,32,16"
magick -background none docs/logo/logo.svg -resize 256x256 launcher/assets/itf-collection.png
magick -background none docs/logo/logo.svg -resize 256x256 $ICO launcher/assets/itf-collection.ico
magick -background none docs/logo/game1.svg -resize 512x512 games/itf1996/assets/psxrecomp.png
magick -background none docs/logo/game1.svg -resize 256x256 $ICO games/itf1996/assets/psxrecomp.ico
magick -background none docs/logo/game2.svg -resize 512x512 games/itf2000/assets/psxrecomp.png
magick -background none docs/logo/game2.svg -resize 256x256 $ICO games/itf2000/assets/psxrecomp.ico
magick -background none docs/logo/android-bleed-src.svg -resize 432x432 android/res/drawable-nodpi/ic_launcher_background.png
```

Farben: Nachtblau `#1c3264` → `#0b1330`, Bahnrot `#c8341f` → `#f26b38`, Hellblau `#7fb4ff`, Gold `#ffe08a`.
