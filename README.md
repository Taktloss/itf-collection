# International Track & Field Collection

Die beiden PS1-Spiele **International Track & Field** (Konami, 1996) und **International Track & Field 2** (1999, in den USA *International Track & Field 2000*) als **native Programme** für Linux, Windows und Android. Ein gemeinsamer Launcher startet beide Spiele.

Die Spiele werden nicht emuliert. Mit [psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp) wird ihr MIPS-Code **statisch nach C übersetzt** und für die jeweilige Plattform kompiliert. Grafik, Ton und Eingabe übernimmt die psxrecomp-Runtime.

> **Dieses Repository enthält keinen Spielcode und keine Spieldaten.** Jeder baut die Spiele auf dem eigenen Rechner aus **seiner eigenen Disc**. Disc-Images, BIOS-Dateien, erzeugter Code (`generated/`) und fertige Builds werden nie veröffentlicht.

## Funktionen

- **Collection-Launcher:** Startseite mit beiden Spielen und gemeinsamen Einstellungen (Steuerung, Grafik). Spielstände bleiben je Spiel getrennt. Mit nur einer Disc ist ein Spiel allein ganz normal nutzbar, die zweite lässt sich später hinzufügen.
- **Setup-Assistent:** Er prüft die Werkzeuge, erkennt die Disc anhand ihrer Prüfsumme, rekompiliert und installiert. Unter Windows lädt er Python und das Compiler-Paket selbst.
- **Android-APK aus dem PC-Setup** (nur Linux): Der Assistent lädt die Android-Werkzeuge, baut die APK für arm64 und signiert sie mit einem eigenen Schlüssel. Aufs Handy kommt sie als Datei oder per USB.
- **Eingabe:** Tastatur, Gamepad, unter Android Touch-Steuerung mit Editor. Bis zu 4 Spieler über den emulierten Multitap. Wahlweise Pulsdehnung, damit beim schnellen Hämmern kein Tastendruck verloren geht.
- **Grafik (nur Darstellung, das Spieltempo bleibt original):**
  - höhere interne Auflösung, FSR 1 und Schärfen, Grafik-Presets
  - Widescreen für beide Spiele
  - Texturtausch im DuckStation-Format, Import von Texturpaketen auf der Startseite
- **Spielmenü** mit **F10** oder **Strg+L**, am Gamepad **Select + L3**, unter Android über die Menütaste: Anzeige, Ton, Steuerung und Spieloptionen.

## Unterstützte Discs

Erwartet werden die PAL-Fassungen. Die Prüfsummen stehen in `games/*/docs/DISC.md`.

| Spiel | Serial | Redump |
|---|---|---|
| International Track & Field (Europe) | SLES-00333 | [redump.org/disc/1019](http://redump.org/disc/1019/) |
| International Track & Field 2 (Europe) | SLES-02448 | [redump.org/disc/1020](http://redump.org/disc/1020/) |

Formate: `.cue/.bin` und `.chd`. Ein eigener Dump mit abweichender Prüfsumme lässt sich auf eigene Verantwortung trotzdem bauen („Trotzdem versuchen“ bzw. `--skip-hash-check`).

## Benutzung

### Mit dem Release-Paket (empfohlen)

`tools/make_release.py` erzeugt je Plattform ein ZIP mit Projektquellen und fertigem Launcher, ohne Spielcode.

1. Das ZIP in einen Ordner entpacken. Im Pfad nur A–Z, 0–9 und Leerzeichen verwenden, keine Umlaute. Unter Windows einen kurzen Ordner wie `C:\Spiele\ITF` wählen.
2. `itf-collection` starten (Windows: `itf-collection.exe`).
3. Der Assistent führt in fünf Schritten durch: Willkommen, Werkzeuge, Discs, Bauen, Fertig. Das Bauen dauert je nach Rechner einige Minuten.
4. Danach erscheint die Startseite mit den Spielen.

Platzbedarf: etwa 1 GB je Spiel, unter Windows dazu 1,2 GB für das Compiler-Paket.

**Linux, benötigte Pakete:** GCC/G++, CMake, Ninja, Python 3, zlib (Entwicklerpaket). Was fehlt, zeigt der Assistent samt Installationsbefehl an, zum Beispiel unter Fedora/Nobara:

```bash
sudo dnf install gcc gcc-c++ cmake ninja-build python3 zlib-ng-compat-devel
```

**Windows:** Es muss nichts installiert sein. Der Assistent lädt Python (python.org) und das psxrecomp-Werkzeugpaket (Clang, CMake, Ninja; 209 MB) nach `.tools/`.

**Neue Version:** Das neue Paket in einen neuen Ordner entpacken und im Assistenten „Alte Installation übernehmen…“ wählen. Spielstände, Einstellungen, Texturpakete und der Android-Schlüssel werden übernommen.

### Android

Voraussetzung: Unter Linux ist mindestens ein Spiel eingerichtet, dazu ein JDK ab Version 17 (zum Beispiel `java-21-openjdk-devel`).

1. Auf der Startseite oder der Fertig-Seite des Assistenten „Android-APK bauen…“ wählen.
2. **Werkzeuge:** Ist ein Android-SDK vorhanden (`ANDROID_HOME` oder `~/Android/Sdk`), wird es genutzt. Sonst zeigt der Assistent die Android-SDK-Lizenz an und lädt nach der Annahme Plattform 36, build-tools 36.1.0, NDK r28c und platform-tools (862 MB, geprüft per SHA-1 und SHA-256) nach `.tools/android`.
3. **Bauen:** Die APK für arm64-v8a entsteht unter `play/android/ITF-Collection.apk`.
4. **Aufs Handy:** Die APK kopieren und antippen; die Installation aus unbekannten Quellen muss dafür erlaubt sein. Alternativ „Per USB installieren“ (USB-Debugging an).
5. Die **Disc-Datei(en) ebenfalls aufs Handy** kopieren. Die App fragt beim ersten Start danach und kopiert sie in ihren Speicher; `.chd` spart Platz.

Warum die Disc auch aufs Handy muss: Rekompiliert wird nur der Programmcode. Grafiken, Musik und Videos liest das Spiel weiter zur Laufzeit von der Disc.

Der Signaturschlüssel `play/android/itf.keystore` bleibt bei jedem Bau derselbe, Updates lassen sich daher ohne Neuinstallation einspielen. Geht er verloren, muss die App auf dem Handy deinstalliert werden, und ihre Spielstände sind weg.

### Ohne Oberfläche (Kommandozeile)

```bash
./itf-collection --setup --itf1996 "/pfad/ITF.cue" --itf2000 "/pfad/ITF2.cue"
```

Weitere Optionen: `--bios <datei>`, `--jobs N`, `--build-type release|dev`, `--skip-hash-check`, `--allow-download` (Windows: Python und Compiler-Paket laden).

```bash
./itf-collection --setup-android --allow-download --accept-android-license
```

Damit wird die APK der eingerichteten Spiele gebaut (nur Linux). Ohne `--accept-android-license` wird nur der Lizenztext ausgegeben, ohne `--allow-download` nur die Liste der fehlenden Pakete.

Exit-Codes: 0 ok, 1 Fehler, 2 Aufruffehler, 3 Disc passt nicht.

## Aus dem Repository bauen (Entwicklung)

```bash
git clone --recurse-submodules https://github.com/Taktloss/itf-collection.git
cd itf-collection
```

Der einzige Build-Weg ist `tools/build_all.py`, auch der Assistent nutzt ihn (`tools/build_all.sh` ist nur eine Hülle):

```bash
tools/build_all.py --itf1996 "/pfad/ITF.cue" --itf2000 "/pfad/ITF2.cue"
```

| Option | Bedeutung |
|---|---|
| `--platform linux\|windows\|android` | Ziel; `windows` unter Linux als Cross-Build mit MinGW-w64, `android` nur unter Linux |
| `--android-abi arm64-v8a,x86_64` | ABIs der APK (x86_64 für den Emulator) |
| `--build-type Release\|Dev\|Debug` | Dev: optimiert mit TCP-Debugserver |
| `--install <ordner>` | Spiele nach `<ordner>/games/<spiel>/` installieren |
| `--launcher-only` | nur den Launcher bauen bzw. die APK aus vorhandenen Builds packen |
| `--skip-generate` | nur kompilieren, `generated/` existiert schon |

Alle Optionen: `tools/build_all.py --help`. Pfade zu Discs werden immer als Parameter übergeben, nie fest im Code.

Release-Pakete:

```bash
tools/make_release.py --platform linux
```

```bash
tools/make_release.py --platform windows
```

Das Skript nimmt die Dateien aus dem letzten Commit (nicht aus dem Arbeitsbaum) und bricht ab, wenn Spieldaten ins Paket kämen.

### Tests

| Befehl | Prüft |
|---|---|
| `tools/smoke_test.sh --itf1996 <cue> --itf2000 <cue>` | Rauchtest: festes Eingabeskript je Spiel, Bilder und Ton bitgleich zur lokalen Referenz (Software- und OpenGL-Renderer). Pflicht vor Änderungen an Runtime, Codegen oder Eingabe. |
| `tools/collection_test.sh` | Launcher mit beiden Spielen, je einem Spiel und Spielwechsel |
| `tools/setup_test.sh --itf1996 <cue> [--itf2000 <cue>] [--from-zip <zip>] [--android]` | Setup in einem frischen Baum bzw. aus dem Release-ZIP, optional mit APK-Bau |
| `launcher/run_tests.sh` | Unit-Tests des Launchers (C++) |
| `python3 -m unittest discover -s tools/tests` | Tests der Python-Werkzeuge |

Die Referenz des Rauchtests entsteht aus der eigenen Disc und liegt unter `testdata/` (nie committen).

## Aufbau

```
psxrecomp/        Submodul: Recompiler und PS1-Runtime (eigener Zweig)
recomp-ui/        Submodul: Spielmenü und Oberfläche (eigener Zweig)
games/itf1996/    Spiel 1: game.toml, Seeds, Mods, docs/DISC.md
games/itf2000/    Spiel 2, gleicher Aufbau
launcher/         Collection-Launcher mit Setup-Assistent (C++, SDL3, Dear ImGui)
shared/           Eingabe (Multitap, Pulsdehnung), Spielmenü, Grafik-Presets
android/          Android-Teil: Startseite, SAF-Import, Touch-Steuerung, APK-Bau
tools/            build_all.py, Setup-Werkzeuge, Tests, Release-Pakete
docs/             NOTES.md (Erkenntnisse), DECISIONS.md (Entscheidungen), Entwürfe
play/             lokal: installierte Spiele, Spielstände, APK (nicht im Repo)
```

Jedes Spiel wird als eigenes Programm gebaut. Beide Spiele haben Code an denselben PS1-Adressen, und die Runtime ist auf ein Spiel pro Prozess ausgelegt. Der Launcher startet das gewählte Spiel als Kindprozess und zeigt danach wieder die Startseite.

Der Ablauf des Projekts steht in [PLAN.md](PLAN.md), Erkenntnisse und Messungen in [docs/NOTES.md](docs/NOTES.md), Entscheidungen in [docs/DECISIONS.md](docs/DECISIONS.md).

## Stand

Phasen 0 bis 9 aus PLAN.md sind umgesetzt.

| Plattform | Geprüft |
|---|---|
| Linux (Fedora/Nobara) | beide Spiele, Setup aus dem Release-ZIP |
| Windows | unter Wine bitgleich zu Linux; ein echter Windows-PC ist noch nicht getestet |
| Android | Xiaomi Pad 6 (beide Spiele aus der Setup-APK); auf Pixel 9 und im Emulator gibt es noch Bildfehler |

Offen sind unter anderem die Bildinterpolation (zurückgestellt) und Online-Mehrspieler (Phase 10, optional).

## Rechtliches

- Ohne eigene, legal erworbene Disc lässt sich nichts bauen. Das Projekt verteilt keine Inhalte von Konami.
- Ohne Retail-BIOS nutzt die Runtime **OpenBIOS** (MIT). Ein eigenes BIOS lässt sich mit `--bios` angeben.
- **psxrecomp** steht unter der **PolyForm Noncommercial 1.0.0** (siehe `psxrecomp/LICENSE`). Damit sind auch die gebauten Spiele nur für nicht-kommerzielle Nutzung erlaubt.
- recomp-ui: MIT (`recomp-ui/LICENSE`). Weitere Lizenzen stehen unter `psxrecomp/runtime/licenses/`; der Assistent zeigt sie an.
- Die Android-Werkzeuge stammen von Google und stehen unter der Android-SDK-Lizenz. Der Assistent zeigt den Text vor dem Download an.
- Der eigene Projektcode (Launcher, Werkzeuge, Spielkonfiguration, Doku) steht unter der **MIT-Lizenz** ([LICENSE](LICENSE)). Sie gilt nicht für die Submodule und nicht für Spielcode oder Spieldaten.

International Track & Field ist eine Marke von Konami. Dieses Projekt steht in keiner Verbindung zu Konami.
