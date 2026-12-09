// setup_headless.h – itf-collection --setup: Setup ohne Oberfläche.
//
//   itf-collection --setup --itf1996 <disc> [--itf2000 <disc>] [--bios <datei>]
//                  [--jobs N] [--build-type release|dev] [--skip-hash-check]
//                  [--allow-download] [--project-root <ordner>]
// Ablauf: Werkzeuge prüfen (fehlende listen; das Windows-Werkzeugpaket nur mit
// --allow-download laden), jede Disc prüfen, bauen und nach <wurzel>/play
// installieren. Exit-Codes wie build_all.py: 0 ok, 1 Fehler, 2 Aufruf, 3 Disc.
#pragma once

#include <map>
#include <string>
#include <vector>

struct HeadlessOptions {
    std::map<std::string, std::string> discs;  // Spiel-ID -> Disc
    std::string bios, build_type = "release", project_root;
    int jobs = 0;
    bool skip_hash = false, allow_download = false;
    bool accept_android_license = false;       // nur --setup-android
    std::vector<std::string> errors;           // Aufruffehler aus parse_args
};

int run_setup_headless(const HeadlessOptions& o, const std::string& exe_dir);

// itf-collection --setup-android [--allow-download] [--accept-android-license]
//                [--jobs N] [--skip-hash-check] [--project-root <ordner>]
// APK der am PC eingerichteten Spiele (tools/itf_android.py, nur Linux).
// Fehlendes JDK, Lizenz oder Pakete: Liste bzw. Lizenztext, Exit 1.
// Exit-Codes wie --setup: 0 ok, 1 Fehler, 2 Aufruf, 3 Disc.
int run_setup_android_headless(const HeadlessOptions& o, const std::string& exe_dir);
