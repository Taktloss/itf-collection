# Entwurf: APK aus dem PC-Setup (Phase 9, Teil 4)

Stand 2026-12-09 · ergänzt `2026-12-09-setup-assistent-design.md`

## Ziel und Grund
Wer die Collection unter Linux mit dem Assistenten eingerichtet hat, soll
ohne Kommandozeile auch eine APK für sein Android-Handy bekommen. Gebaut wird
aus derselben eigenen Disc; die APK enthält Spielcode und bleibt deshalb wie
die PC-Builds nur beim Spieler. Damit ist Phase 9 fertig („Das PC-Setup
erzeugt eine funktionierende APK“).

## Entscheidungen des Nutzers (2026-12-09)
- **Bauen am PC**, nicht auf dem Handy. Bauen auf dem Handy (allgemeine APK
  ohne Spielcode, Codegenerator und Compiler auf dem Gerät) ist eine mögliche
  spätere Phase, vorher ein Messtest auf dem Pixel (Übersetzungszeit und RAM
  für eine der 163 Quelldateien).
- **Werkzeuge lädt der Assistent** (Variante A): Googles cmdline-tools mit
  fester URL und SHA-256, Android-SDK-Lizenz wird angezeigt und vom Spieler
  per Klick angenommen, danach installiert `sdkmanager` Plattform,
  build-tools, NDK und platform-tools. JDK als Systempaket mit Hinweis.
- **Aufs Handy:** Datei mit Anleitung **und** Knopf „Per USB installieren“
  (adb aus den platform-tools).
- **Ort im Assistenten:** eigener kurzer Ablauf nach dem PC-Setup, erreichbar
  über „Android-APK bauen...“ auf der Fertig-Seite und der Startseite.

## Fertig, wenn (Nutzer, 2026-12-09)
Die APK aus dem Assistenten (bzw. `--setup-android`) in einem frischen Baum
aus dem Linux-Release-ZIP installiert sich auf dem Xiaomi Pad 6 und startet
beide Spiele (Installation durch den Nutzer). Die Bildfehler auf Pixel 9 und
Emulator bleiben ein eigener offener Punkt aus Phase 6c und gehören nicht zu
Teil 4.

## Nicht-Ziele
- Keine APK unter Windows (bleibt aus dem Hauptentwurf).
- Kein Bauen auf dem Handy, kein Google Play, kein Update-Kanal.
- Kein x86_64-APK für Spieler (nur arm64-v8a; x86_64 bleibt Entwicklerweg
  für den Emulator über `build_all.py --android-abi`).
- Keine Änderung an psxrecomp, recomp-ui oder der Android-App selbst
  (`android/java`), außer wenn ein Fehler dazu zwingt.

## Darf nicht passieren
- Die APK oder Spielcode landen im Release-ZIP oder werden hochgeladen.
- Ein Neu-Bauen der APK verhindert ein Update auf dem Handy: Der
  Signaturschlüssel bleibt über Neu-Bauen und „Alte Installation übernehmen“
  derselbe (sonst müsste der Spieler die App löschen, mit Spielständen).
- Eine Lizenz gilt als angenommen, ohne dass der Spieler geklickt hat.
- Ein Download ohne vorherige Anzeige (Name, Quelle, Größe).
- Der PC-Ablauf wird länger oder hängt von Android-Werkzeugen ab.

## Ablauf „Android-APK bauen“
Eigener Ablauf mit drei Seiten, Kopfzeile „Android · Schritt n von 3“.

1. **Werkzeuge.** Prüft JDK (17+), Android-Werkzeuge und SDL3-Quelle.
   - Fehlt das JDK: Befehle für dnf, apt, pacman mit Kopierknopf, „Erneut
     prüfen“ (wie Python unter Linux).
   - Fehlen Android-Werkzeuge: ein Eintrag mit Gesamtgröße (Download etwa
     860 MB, Platz etwa 3 GB) und Liste der Pakete. Nachtrag Plan
     (2026-12-09): **ohne sdkmanager und cmdline-tools.** Die vier Pakete sind
     einzelne ZIPs auf dl.google.com; der Assistent lädt sie direkt mit fest
     verdrahteter URL, Größe, SHA-1 (von Google) und SHA-256 (eigene) und
     entpackt sie in die SDK-Ordner. Den Lizenztext von
     `android-sdk-license` liest er aus Googles Paketliste
     (`repository2-3.xml`, 440 KB) und zeigt ihn scrollbar an, **bevor**
     etwas geladen wird. Knopf „Lizenz annehmen und herunterladen“; die
     Annahme wird unter `.tools/android/licenses/` vermerkt. Fortschritt,
     „Abbrechen“.
   - Versionen genau gepinnt: `platforms;android-36`, `build-tools;36.1.0`,
     `ndk;28.2.13676358`, `platform-tools` 37.0.3. Ein vorhandenes SDK zählt nur, wenn
     genau diese Pakete da sind; es wird angezeigt („Gefunden: <pfad>“) und
     ohne Download genutzt.
   - Fehlt die SDL3-Quelle: fest verdrahtet aus
     `psxrecomp/third_party/deps.manifest` (URL, SHA-256), Knopf mit Größe.
   - Vorhandenes SDK unter `ANDROID_HOME` bzw. `~/Android/Sdk` mit allen
     Paketen wird genutzt, nichts geladen.
2. **Bauen.** Spiele = die am PC eingerichteten (`play/games/<id>/disc.cfg`),
   Disc-Pfad von dort, Prüfung wie beim PC-Bauen. Ist eine Disc nicht mehr
   da, steht das Spiel als „Disc fehlt“ da und wird nicht gebaut; ohne Spiel
   ist „Bauen“ gesperrt. Die Seite nennt die Spiele, die in die APK kommen.
   Nur arm64-v8a. `generated/` liegt wie beim PC-Build in `games/<id>/` und
   wird beim Bauen neu erzeugt (Nachtrag Plan: eine eigene Prüfung „passt
   zur Disc“ wäre neue Logik für wenige Minuten Ersparnis). Platzprüfung vorher mit gemessenem
   Bedarf je Spiel (Android-Build-Ordner bleiben für schnelles Neu-Bauen). Fortschritt wie beim PC-Bauen
   (JSON-Zeilen aus `build_all.py`), „Abbrechen“, Log.
3. **Aufs Handy.** Pfad der APK, „Ordner öffnen“, Anleitung: APK kopieren,
   unbekannte Quellen erlauben, antippen; **die Disc-Datei(en) ebenfalls aufs
   Handy kopieren**, die App fragt beim ersten Start danach („Disc wählen…“)
   und kopiert sie in ihren Speicher (Platz auf dem Handy: Größe der Disc,
   `.chd` spart). Eine neue APK überschreibt die alte Datei. Darunter „Per USB
   installieren“:
   - Liste aus `adb devices`: kein Gerät → Hinweis USB-Debugging;
     `unauthorized` → „Am Handy die Anfrage bestätigen“; ein Gerät → Knopf.
   - `adb install -r`. Fehler `INSTALL_FAILED_UPDATE_INCOMPATIBLE` (alte App
     mit anderem Schlüssel): Hinweis, dass die alte App erst deinstalliert
     werden muss und dabei ihre Spielstände verliert; kein automatisches
     Deinstallieren.

Ohne eingerichtete Spiele ist „Android-APK bauen...“ gesperrt mit Hinweis.

## Ohne Oberfläche
`itf-collection --setup-android [--allow-download] [--accept-android-license]
[--jobs N]`: dieselben Schritte bis zur fertigen APK, Ausgabe wie `--setup`.
Ohne `--allow-download` listet es Fehlendes und endet mit Exit 1; fehlt die
Lizenzannahme, zeigt es den Lizenztext und endet mit Exit 1. Kein
USB-Installieren ohne Oberfläche. Exit-Codes wie `--setup`.

## Ablage
- Android-Werkzeuge: `.tools/android/` (SDK-Wurzel mit
  `platforms/android-36`, `build-tools/<ver>`, `ndk/28.2.13676358`,
  `platform-tools`), Zwischenablage `.tools/download/` wie bei Python.
- SDL3-Quelle: `.tools/src/SDL3-3.4.10/`.
- Schlüssel: `play/android/itf.keystore`, beim ersten Bauen mit `keytool`
  erzeugt (fester Alias und festes Passwort wie ein Debug-Schlüssel; das
  Passwort schützt nur die Datei, signieren kann nur, wer die Datei hat).
  `build_apk.sh` bekommt das Passwort dafür über die Umgebung
  (`ITF_ANDROID_KS_PASS`), weil der Launcher kein Terminal hat. Liegt unter
  `play/`, damit Neu-Bauen und „Alte Installation übernehmen“ ihn behalten.
  Der Entwicklerweg (`build_all.py` direkt, eigener Schlüssel) bleibt wie
  heute; Geräte mit Entwickler-APKs brauchen für eine Setup-APK einmal
  Deinstallieren.
- Der Assistent baut keine „debuggable“-APK; das bleibt Entwicklerweg
  (`ITF_ANDROID_DEBUGGABLE=1`, Gerätetest).
- APK: `play/android/ITF-Collection.apk`.
- `build_all.py` und `build_apk.sh` bekommen Pfade per Option bzw. Umgebung
  (`ANDROID_HOME`, `ANDROID_NDK_HOME`, `PSX_SDL3_SOURCE_DIR`,
  `ITF_ANDROID_KEYSTORE`); keine festen Pfade im Code.

## Prüfung
- Werkzeugprüfung und Download-Ablauf mit Testüberschreibungen
  (`file://`, wie `ITF_PYTHON_URL_OVERRIDE`).
- Ende-zu-Ende unter Linux in frischem Baum aus dem Release-ZIP mit dem
  vorhandenen SDK (`ANDROID_HOME`), damit keine Lizenz neu angenommen werden
  muss. Ein Lauf mit frischem `.tools/android` braucht die Lizenzannahme:
  dafür vorher ausdrücklich beim Nutzer fragen.
- Die APK aus dem Setup läuft im Gerätetest (`tools/android/device_test.sh`)
  wie bisher; installiert wird nur vom Nutzer oder mit seiner Zustimmung.
- Der Knopf „Per USB installieren“ wird bis zum adb-Aufruf geprüft; den
  echten Klick am Pixel macht der Nutzer.

## Dem Umsetzer überlassen
Aufteilung zwischen `itf_tools.py` (Prüfen, Laden, sdkmanager) und Launcher,
genaue Version der build-tools (installiert: 36.1.0) und der cmdline-tools
(URL und SHA-256 von developer.android.com, im Plan festhalten), Texte.
