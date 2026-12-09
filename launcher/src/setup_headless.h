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
    std::vector<std::string> errors;           // Aufruffehler aus parse_args
};

int run_setup_headless(const HeadlessOptions& o, const std::string& exe_dir);
