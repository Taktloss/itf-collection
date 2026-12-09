// setup_wizard.h – Setup-Assistent auf der Startseite des Launchers.
//
// Seiten wie im Entwurf (docs/superpowers/specs/2026-12-09-setup-assistent-design.md,
// „Ablauf im Assistenten“): Willkommen, Discs, Werkzeuge, Bauen, Fertig.
// Die Arbeit machen Python-Programme als Kindprozesse (setup_process.h);
// hier stehen nur Zustand und Darstellung.
#pragma once

#include "games.h"
#include "setup_logic.h"
#include "setup_process.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <thread>

#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct ImFont;

// Reihenfolge (Nutzer, DECISIONS 2026-12-09): Werkzeuge vor Discs, weil die
// Disc-Prüfung Python braucht, das unter Windows erst der Werkzeugschritt lädt.
enum class WizardStep { Welcome, Tools, Discs, Build, Done };

struct WizardContext {
    std::string root;        // Projektordner; leer = kein Quellpaket
    std::string exe_path;    // Launcher selbst (Verknüpfung)
    SDL_Window* window = nullptr;
    float scale = 1.0f;
};

struct WizardDisc {
    std::string path;
    DiscStatus status = DiscStatus::Empty;
    bool try_anyway = false;  // „Trotzdem versuchen“ bei unbekanntem Image
    std::unique_ptr<SetupProcess> proc;
    int stage = 0;            // 0 frei, 1 prüft gegen dieses Spiel, 2 gegen das andere
    int exit_this = -1;
    bool verified = false;
    std::string error;        // Meldung von verify-disc bei CheckFailed
};

struct WizardGameProgress {
    std::string phase;        // generate | configure | build | install | done | failed
    int done = 0, total = 0;
};

struct Wizard {
    bool open = false;
    WizardStep step = WizardStep::Welcome;
    int pending_step = -1;    // wizard_goto, solange Discs noch geprüft werden
    WizardContext ctx;
    std::vector<std::string> python;
    WizardDisc discs[kGameCount];
    std::string bios;
    int build_type = 0;       // 0 release, 1 dev
    int jobs = 0;             // 0 = alle Kerne
    std::string message;      // Meldung der Willkommensseite (Übernahme)
    std::string licenses;     // geladen beim ersten Anzeigen

    // Dateidialoge melden sich auf einem anderen Thread.
    std::mutex pick_mutex;
    int pick_target = -1;     // 0..kGameCount-1 Disc, 100 BIOS, 200 Übernahme
    std::string picked;
    bool pick_ready = false;

    // Werkzeuge
    std::unique_ptr<SetupProcess> tools_proc, fetch_proc;
    bool tools_checked = false;
    std::string tools_error;  // Meldung, wenn die Prüfung selbst scheiterte
    int tools_code = -1;
    std::vector<SetupEvent> missing;
    long long fetch_done = 0, fetch_total = 0;
    std::string fetch_error;
    RootCheck root_check;
    unsigned long long root_free = 0;  // aus probe_root (update_root_check)
    bool root_writable = false;

    // Python (Windows): Download auf eigenem Thread (setup_download.h)
    std::thread py_thread;
    std::atomic<bool> py_finished{false}, py_cancel{false};
    std::atomic<unsigned long long> py_done{0}, py_total{0};
    bool py_ok = false;       // vom Thread geschrieben, gelesen nach join()
    std::string py_error;

    // Bauen
    std::unique_ptr<SetupProcess> build_proc;
    WizardGameProgress progress[kGameCount];
    std::deque<std::string> log;
    bool show_log = false;
    bool build_finished = false, build_cancelled = false;
    int build_code = -1;
    std::string build_error;
    std::string shortcut_message;
};

// Öffnet den Assistenten. rebuild: Disc-Felder aus disc.cfg der Installation.
void wizard_open(Wizard& w, const WizardContext& ctx, bool rebuild);
// Wechselt auf eine Seite und startet deren Arbeit (Werkzeugprüfung, Bauen).
void wizard_goto(Wizard& w, WizardStep step);
// Zeichnet die aktuelle Seite in das offene ImGui-Fenster. true = schließen
// und Spiele neu suchen.
bool wizard_draw(Wizard& w, ImFont* title);
// Läuft gerade ein Kindprozess?
bool wizard_busy(const Wizard& w);
// Beim Beenden des Launchers: laufende Kindprozesse stoppen und warten.
void wizard_shutdown(Wizard& w);
