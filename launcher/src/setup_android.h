// setup_android.h – Ablauf „Android-APK bauen“ nach dem PC-Setup (nur Linux).
//
// Drei Seiten (docs/superpowers/specs/2026-12-09-setup-apk-design.md):
// Werkzeuge (JDK, Lizenz, Android-Pakete, SDL3-Quelle), Bauen (arm64-v8a aus
// den eingerichteten Discs), Aufs Handy (Datei, Anleitung, USB per adb).
// Die Arbeit macht tools/itf_android.py als Kindprozess (setup_process.h).
#pragma once

#include "setup_process.h"
#include "setup_wizard.h"

#include <deque>
#include <memory>
#include <string>
#include <vector>

struct ImFont;

enum class AndroidStep { Tools, Build, Phone };

struct AndroidGame {
    std::string id, title, disc;  // disc leer = keine disc.cfg
    bool disc_present = false;
    std::string phase;            // Fortschritt beim Bauen
    int done = 0, total = 0;
};

struct AndroidWizard {
    bool open = false;
    AndroidStep step = AndroidStep::Tools;
    WizardContext ctx;
    std::vector<std::string> python;
    std::vector<AndroidGame> games;
    unsigned long long free_bytes = 0;  // beim Laden der Spiele gemessen

    // Werkzeuge
    std::unique_ptr<SetupProcess> check_proc, license_proc, fetch_proc;
    bool checked = false;
    int check_code = -1;
    std::string check_error, sdk_path;
    bool sdk_own = true;
    std::vector<SetupEvent> missing;
    std::string license_text, license_sha1, license_error;
    std::vector<std::vector<std::string>> fetch_queue;  // noch auszuführende itf_android-Aufrufe
    std::string fetch_id, fetch_error;
    long long fetch_done = 0, fetch_total = 0;
    bool fetch_cancelled = false;

    // Bauen
    std::unique_ptr<SetupProcess> build_proc;
    bool build_finished = false, build_cancelled = false, skip_hash = false, show_log = false;
    int build_code = -1;
    std::string build_error, apk_path;
    std::deque<std::string> log;

    // Aufs Handy
    std::unique_ptr<SetupProcess> devices_proc, install_proc;
    bool devices_listed = false;
    std::vector<SetupEvent> devices;
    std::string devices_hint, devices_error, install_serial, install_message;
    bool install_ok = false;
};

// Ohne Python oder ohne eingerichtetes Spiel bleibt der Ablauf zu.
void android_open(AndroidWizard& a, const WizardContext& ctx);
void android_goto(AndroidWizard& a, AndroidStep step);
// true = zurück zur Startseite.
bool android_draw(AndroidWizard& a, ImFont* title);
bool android_busy(const AndroidWizard& a);
void android_shutdown(AndroidWizard& a);
