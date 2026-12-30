<h1 align="center">
  <img src="docs/logo/banner.svg" alt="ITF Collection – International Track &amp; Field 1 + 2, natively recompiled" width="820">
</h1>

<p align="center">
  <a href="https://github.com/Taktloss/itf-collection/releases/latest"><img src="https://img.shields.io/github/v/release/Taktloss/itf-collection?color=f26b38&label=release" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/platforms-Linux%20%7C%20Windows%20%7C%20Android-1c3264" alt="Platforms: Linux, Windows, Android">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-7fb4ff" alt="License: MIT"></a>
  <a href="https://github.com/RetroPortingToolKit/psxrecomp"><img src="https://img.shields.io/badge/built%20with-psxrecomp-0b1330" alt="Built with psxrecomp"></a>
</p>

The two PS1 games **International Track & Field** (Konami, 1996) and **International Track & Field 2** (1999, released in the US as *International Track & Field 2000*) as **native programs** for Linux, Windows and Android. A shared launcher starts both games.

The games are not emulated. [psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp) **statically translates** their MIPS code **to C**, which is then compiled for each platform. Graphics, sound and input are handled by the psxrecomp runtime.

> **This repository contains no game code and no game data.** Everyone builds the games on their own machine from **their own disc**. Disc images, BIOS files, generated code (`generated/`) and finished builds are never published.

The user interface (launcher, setup wizard, game menu) is currently in German. UI labels below are quoted in German with an English translation.

## Download

**Latest release: [ITF Collection 0.10.0](https://github.com/Taktloss/itf-collection/releases/latest)**

| Platform | Package |
|---|---|
| Linux x86_64 | [ITF-Collection-0.10.0-linux-x64.zip](https://github.com/Taktloss/itf-collection/releases/download/v0.10.0/ITF-Collection-0.10.0-linux-x64.zip) |
| Windows x86_64 | [ITF-Collection-0.10.0-windows-x64.zip](https://github.com/Taktloss/itf-collection/releases/download/v0.10.0/ITF-Collection-0.10.0-windows-x64.zip) |
| Android | built by the setup wizard on Linux from your own disc (see [Android](#android)) |

Unpack, start `itf-collection` and follow the setup wizard; see [Usage](#usage). All releases: [Releases](https://github.com/Taktloss/itf-collection/releases).

## Features

- **Collection launcher:** a main menu with both games and shared settings (picture, sound, controls, keys, texture packs), usable with mouse, keyboard or gamepad. Save data stays separate per game. With only one disc, that game works on its own; the second one can be added later.
- **Setup wizard:** checks the build tools, identifies the disc by its checksum, recompiles and installs. On Windows it downloads Python and the compiler package by itself.
- **Android app at the push of a button** (Linux only): the „Android-App“ page in the main menu builds the APK for arm64, signs it with your own key and copies it to the phone or tablet via USB. Missing Android tools are downloaded on request.
- **Input:** keyboard, gamepad, and on Android touch controls with a layout editor. Up to 4 players through the emulated Multitap. Optional pulse stretching so no button press is lost when mashing fast.
- **Graphics (presentation only, the game speed stays original):**
  - higher internal resolution, FSR 1 and sharpening, graphics presets
  - widescreen for both games
  - texture replacement in DuckStation format, texture pack import on the home screen
- **Personal records:** new records are kept automatically, even without saving to the memory card. The „Bestzeiten“ page in the main menu shows them per event with name and date, and `bestzeiten.txt` next to each game holds them as readable text.
- **Game menu** with **F10** or **Ctrl+L**, **Select + L3** on a gamepad, or the menu button on Android: picture, sound, keys, restart and quit. On desktop it matches the main menu; Android keeps a touch-friendly version.

## Supported discs

The PAL releases are expected. The checksums are listed in `games/*/docs/DISC.md`.

| Game | Serial | Redump |
|---|---|---|
| International Track & Field (Europe) | SLES-00333 | [redump.org/disc/1019](http://redump.org/disc/1019/) |
| International Track & Field 2 (Europe) | SLES-02448 | [redump.org/disc/1020](http://redump.org/disc/1020/) |

Formats: `.cue/.bin` and `.chd`. Your own dump with a different checksum can still be built at your own risk („Trotzdem versuchen“ / try anyway, or `--skip-hash-check`).

## Usage

### With the release package (recommended)

`tools/make_release.py` creates one ZIP per platform with the project sources and a prebuilt launcher, without any game code.

1. Unpack the ZIP into a folder. Use only A–Z, 0–9 and spaces in the path, no umlauts or other special characters. On Windows choose a short folder such as `C:\Games\ITF`.
2. Start `itf-collection` (Windows: `itf-collection.exe`).
3. The wizard guides you through five steps: welcome, tools, discs, build, done. Building takes a few minutes depending on the machine.
4. Afterwards the home screen with the games appears.

Disk space: about 1 GB per game, plus 1.2 GB for the compiler package on Windows.

**Linux, required packages:** GCC/G++, CMake, Ninja, Python 3, zlib (development package). The wizard lists anything missing together with the install command, for example on Fedora/Nobara:

```bash
sudo dnf install gcc gcc-c++ cmake ninja-build python3 zlib-ng-compat-devel
```

**Windows:** nothing needs to be installed. The wizard downloads Python (python.org) and the psxrecomp tool package (Clang, CMake, Ninja; 209 MB) into `.tools/`.

**New version:** unpack the new package into a new folder and choose „Alte Installation übernehmen…“ (import old installation) in the wizard. Save data, settings, texture packs and the Android signing key are carried over.

### Android

Requirements: at least one game set up on Linux, plus a JDK 17 or newer (for example `java-21-openjdk-devel`).

1. Open „Android-App“ in the main menu and choose „Bauen“ (build).
2. **Tools:** an existing Android SDK (`ANDROID_HOME` or `~/Android/Sdk`) is used. Otherwise a window shows the Android SDK license and, once accepted, downloads platform 36, build-tools 36.1.0, NDK r28c and platform-tools (862 MB, verified by SHA-1 and SHA-256) into `.tools/android`.
3. **Build:** the arm64-v8a APK is written to `play/android/ITF-Collection.apk`.
4. **To the phone or tablet:** enable USB debugging and connect the cable. „In den Ordner Download kopieren“ copies the APK to the Download folder; tap it there (installing from unknown sources must be allowed). „Direkt installieren“ installs it without that step, but some devices block this, for example Xiaomi. Without USB, „Ordner öffnen“ shows the file.
5. Copy the **disc file(s) to the phone as well.** The app asks for them on first start and copies them into its storage; `.chd` saves space.

Why the disc is needed on the phone too: only the program code is recompiled. The game still reads graphics, music and videos from the disc at runtime.

The signing key `play/android/itf.keystore` stays the same for every build, so updates install without reinstalling. If it is lost, the app has to be uninstalled on the phone, and its save data is gone.

### Headless (command line)

```bash
./itf-collection --setup --itf1996 "/path/ITF.cue" --itf2000 "/path/ITF2.cue"
```

More options: `--bios <file>`, `--jobs N`, `--build-type release|dev`, `--skip-hash-check`, `--allow-download` (Windows: download Python and the compiler package).

```bash
./itf-collection --setup-android --allow-download --accept-android-license
```

This builds the APK of the games that are set up (Linux only). Without `--accept-android-license` only the license text is printed, without `--allow-download` only the list of missing packages.

Exit codes: 0 ok, 1 error, 2 usage error, 3 disc does not match.

## Building from the repository (development)

```bash
git clone --recurse-submodules https://github.com/Taktloss/itf-collection.git
cd itf-collection
```

The only build path is `tools/build_all.py`, which the wizard uses as well (`tools/build_all.sh` is just a wrapper):

```bash
tools/build_all.py --itf1996 "/path/ITF.cue" --itf2000 "/path/ITF2.cue"
```

| Option | Meaning |
|---|---|
| `--platform linux\|windows\|android` | target; `windows` on Linux is a MinGW-w64 cross build, `android` works on Linux only |
| `--android-abi arm64-v8a,x86_64` | ABIs of the APK (x86_64 for the emulator) |
| `--build-type Release\|Dev\|Debug` | Dev: optimized with TCP debug server |
| `--install <folder>` | install games to `<folder>/games/<game>/` |
| `--launcher-only` | build only the launcher, or pack the APK from existing builds |
| `--skip-generate` | compile only, `generated/` already exists |

All options: `tools/build_all.py --help`. Disc paths are always passed as parameters, never hard-coded.

Release packages:

```bash
tools/make_release.py --platform linux
```

```bash
tools/make_release.py --platform windows
```

The script takes the files from the last commit (not from the working tree) and aborts if any game data would end up in the package.

### Tests

| Command | Checks |
|---|---|
| `tools/smoke_test.sh --itf1996 <cue> --itf2000 <cue>` | smoke test: fixed input script per game, frames and audio bit-identical to the local reference (software and OpenGL renderer). Required before changes to runtime, codegen or input. |
| `tools/collection_test.sh` | launcher with both games, each game alone, and switching games |
| `tools/setup_test.sh --itf1996 <cue> [--itf2000 <cue>] [--from-zip <zip>] [--android]` | setup in a fresh tree or from the release ZIP, optionally including the APK build |
| `launcher/run_tests.sh` | launcher unit tests (C++), including menu navigation with keyboard, gamepad and mouse |
| `python3 -m unittest discover -s tools/tests` | tests of the Python tools |

The smoke test reference is created from your own disc and lives in `testdata/` (never commit it).

## Layout

```
psxrecomp/        submodule: recompiler and PS1 runtime (own branch)
recomp-ui/        submodule: game menu and UI (own branch)
games/itf1996/    game 1: game.toml, seeds, mods, docs/DISC.md
games/itf2000/    game 2, same layout
launcher/         collection launcher with setup wizard (C++, SDL3, Dear ImGui)
shared/           input (Multitap, pulse stretching), game menu, records, graphics presets
android/          Android part: home screen, SAF import, touch controls, APK build
tools/            build_all.py, setup tools, tests, release packages
docs/             NOTES.md (findings), DECISIONS.md (decisions), design docs
play/             local only: installed games, save data, APK (not in the repo)
```

Each game is built as a separate program. Both games have code at the same PS1 addresses, and the runtime is designed for one game per process. The launcher starts the chosen game as a child process and shows the home screen again afterwards.

The project plan is in [PLAN.md](PLAN.md), findings and measurements in [docs/NOTES.md](docs/NOTES.md), decisions in [docs/DECISIONS.md](docs/DECISIONS.md) (all in German).

## Status

Phases 0 to 9 of PLAN.md are done.

| Platform | Tested |
|---|---|
| Linux (Fedora/Nobara) | both games, setup from the release ZIP |
| Windows | bit-identical to Linux under Wine; not yet tested on a real Windows PC |
| Android | Xiaomi Pad 6 (both games from the setup APK); graphics glitches remain on Pixel 9 and in the emulator |

Still open, among others: frame interpolation (postponed) and online multiplayer (phase 10, optional).

## Legal

- Nothing can be built without your own, legally obtained disc. The project distributes no Konami content.
- Without a retail BIOS the runtime uses **OpenBIOS** (MIT). Your own BIOS can be passed with `--bios`.
- **psxrecomp** is licensed under **PolyForm Noncommercial 1.0.0** (see `psxrecomp/LICENSE`). Games built with it may therefore only be used non-commercially.
- recomp-ui: MIT (`recomp-ui/LICENSE`). Further licenses are in `psxrecomp/runtime/licenses/`; the wizard displays them.
- The Android tools come from Google and are covered by the Android SDK license. The wizard shows its text before downloading.
- The project's own code (launcher, tools, game configuration, docs) is licensed under the **MIT License** ([LICENSE](LICENSE)). It does not cover the submodules, game code or game data.

International Track & Field is a trademark of Konami. This project is not affiliated with Konami.
