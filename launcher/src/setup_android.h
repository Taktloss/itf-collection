// setup_android.h – Android-App bauen und aufs Gerät bringen (nur Linux).
//
// Zustand und Kindprozesse hinter der Menüseite „Android-App“
// (android_page.h). Die Arbeit macht tools/itf_android.py (setup_process.h).
// Nur Download und Google-Lizenz haben ein eigenes Fenster
// (android_draw_tools), weil man den Lizenztext lesen können muss.
#pragma once

#include "android_page.h"
#include "setup_process.h"
#include "setup_wizard.h"

#include <memory>
#include <string>
#include <vector>

struct ImFont;

struct AndroidApp {
    WizardContext ctx;
    std::vector<std::string> python;
    AndroidView view;
    std::string message;        // Ergebnis für die Meldungszeile, einmal abholen
    bool build_wanted = false;  // „Bauen“ vor dem Ende der Prüfung gedrückt

    // Werkzeuge
    bool tools_open = false;
    std::unique_ptr<SetupProcess> check_proc, license_proc, fetch_proc;
    int check_code = -1;
    std::string check_error, sdk_path;
    bool sdk_own = true;
    std::vector<SetupEvent> missing;
    std::string license_text, license_sha1, license_error;
    std::vector<std::vector<std::string>> fetch_queue;  // noch auszuführende itf_android-Aufrufe
    std::string fetch_id, fetch_error;
    long long fetch_done = 0, fetch_total = 0;
    bool fetch_cancelled = false;

    // Bauen, Gerät
    std::unique_ptr<SetupProcess> build_proc, devices_proc, job_proc;
    std::vector<AndroidDevice> found;  // laufende Suche
    Uint64 devices_at = 0;             // nächste Suche
};

// Spiele des Hauptmenüs mit ihrer Disc; während des Bauens ohne Wirkung.
void android_set_games(AndroidApp& a, const std::vector<AndroidGame>& games);
// Seite wurde geöffnet: Werkzeuge prüfen, vorhandene APK ansehen.
void android_enter(AndroidApp& a, const WizardContext& ctx);
// In jedem Bild; visible: nach Geräten suchen.
void android_update(AndroidApp& a, bool visible);
void android_action(AndroidApp& a, const std::string& id);
// Fenster für Werkzeuge und Lizenz; true = zurück zur Seite.
bool android_draw_tools(AndroidApp& a, ImFont* title);
void android_shutdown(AndroidApp& a);
