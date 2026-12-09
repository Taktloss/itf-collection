// setup_process.h – ein Setup-Programm als Kindprozess.
//
// Startet ohne Shell (Argumentliste), liest stdout (stderr hängt daran) auf
// einem eigenen Thread, zerlegt es in Zeilen und Ereignisse (setup_events.h)
// und schreibt jede Zeile ins Log. stop() schließt stdin – build_all.py
// beendet dann mit --stop-on-stdin-eof seinen Prozessbaum –, nach 10 s
// oder ohne stdin-Leitung wird der Prozess hart beendet.
#pragma once

#include "setup_events.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class SetupProcess {
public:
    SetupProcess() = default;
    ~SetupProcess();
    SetupProcess(const SetupProcess&) = delete;
    SetupProcess& operator=(const SetupProcess&) = delete;

    // stdin_pipe: stdin bleibt offen, bis stop() ihn schließt (build_all).
    // log_path leer = kein Log. false, wenn der Start scheitert (error()).
    bool start(const std::vector<std::string>& args, const std::string& cwd,
               const std::string& log_path, bool stdin_pipe);
    std::vector<SetupEvent> poll();   // neue Ereignisse seit dem letzten Aufruf
    // true, solange der Prozess läuft oder noch Ereignisse auf poll() warten.
    bool running() const;
    bool started() const { return proc_ != nullptr; }
    int exit_code() const;            // nach dem Ende: summary_exit
    RunSummary summary() const;
    const std::string& error() const { return start_error_; }
    void stop();
    void tick();                      // regelmäßig aufrufen: harter Abbruch nach Frist
    void wait();                      // blockiert bis zum Ende

private:
    void reader();
    SDL_Process* proc_ = nullptr;
    SDL_IOStream* input_ = nullptr;
    std::thread thread_;
    std::atomic<bool> running_{false};
    mutable std::mutex mutex_;
    std::vector<SetupEvent> pending_;
    RunSummary summary_;
    int process_exit_ = -1;
    std::string log_path_, start_error_;
    Uint64 stop_at_ = 0;
    void* win_handle_ = nullptr;  // Windows: eigenes Prozess-Handle für den Exit-Code
};
