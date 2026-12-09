// setup_process.cpp – siehe setup_process.h.
#include "setup_process.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

SetupProcess::~SetupProcess() {
    if (running_) {
        stop();
        if (proc_) SDL_KillProcess(proc_, true);
    }
    if (thread_.joinable()) thread_.join();
    if (proc_) SDL_DestroyProcess(proc_);
}

bool SetupProcess::start(const std::vector<std::string>& args, const std::string& cwd,
                         const std::string& log_path, bool stdin_pipe) {
    if (proc_ || args.empty()) return false;
    std::vector<const char*> argv;
    for (const auto& a : args) argv.push_back(a.c_str());
    argv.push_back(nullptr);
    // Python: ungepuffert und UTF-8, auch unter Windows (cp1252-Konsole).
    SDL_Environment* env = SDL_CreateEnvironment(true);
    SDL_SetEnvironmentVariable(env, "PYTHONUNBUFFERED", "1", true);
    SDL_SetEnvironmentVariable(env, "PYTHONUTF8", "1", true);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)argv.data());
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
    if (!cwd.empty())
        SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, cwd.c_str());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER,
                          stdin_pipe ? SDL_PROCESS_STDIO_APP : SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
#ifdef _WIN32
    // Der Launcher hat keine Konsole: ohne CREATE_NO_WINDOW (SDL: „background“)
    // öffnete jedes Python-Kind ein eigenes Konsolenfenster.
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
#endif
    proc_ = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    SDL_DestroyEnvironment(env);
    if (!proc_) {
        start_error_ = std::string(args[0]) + " lässt sich nicht starten: " + SDL_GetError();
        return false;
    }
#ifdef _WIN32
    // SDL meldet bei „background“ immer Exit 0; den echten Code liefert ein
    // eigenes Handle (solange SDL seins hält, bleibt die PID gültig).
    const DWORD pid = (DWORD)SDL_GetNumberProperty(SDL_GetProcessProperties(proc_), SDL_PROP_PROCESS_PID_NUMBER, 0);
    win_handle_ = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
#endif
    input_ = stdin_pipe ? SDL_GetProcessInput(proc_) : nullptr;
    log_path_ = log_path;
    if (!log_path_.empty()) {
        SDL_IOStream* io = SDL_IOFromFile(log_path_.c_str(), "w");  // je Lauf neu
        if (io) SDL_CloseIO(io);
    }
    running_ = true;
    thread_ = std::thread(&SetupProcess::reader, this);
    return true;
}

void SetupProcess::reader() {
    SDL_IOStream* out = SDL_GetProcessOutput(proc_);
    SDL_IOStream* log = log_path_.empty() ? nullptr : SDL_IOFromFile(log_path_.c_str(), "a");
    std::string buf;
    char chunk[4096];
    auto handle_line = [&](std::string line) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (log) {
            SDL_WriteIO(log, line.data(), line.size());
            SDL_WriteIO(log, "\n", 1);
            SDL_FlushIO(log);
        }
        SetupEvent e = parse_event(line);
        std::lock_guard<std::mutex> lock(mutex_);
        summary_add(summary_, e);
        pending_.push_back(std::move(e));
    };
    while (out) {
        const size_t n = SDL_ReadIO(out, chunk, sizeof(chunk));
        if (n > 0) {
            buf.append(chunk, n);
            for (size_t p; (p = buf.find('\n')) != std::string::npos; buf.erase(0, p + 1))
                handle_line(buf.substr(0, p));
            continue;
        }
        if (SDL_GetIOStatus(out) == SDL_IO_STATUS_NOT_READY) {
            SDL_Delay(10);
            continue;
        }
        break;  // EOF oder Fehler
    }
    if (!buf.empty()) handle_line(buf);
    int code = -1;
    SDL_WaitProcess(proc_, true, &code);
#ifdef _WIN32
    DWORD rc;
    if (win_handle_ && GetExitCodeProcess((HANDLE)win_handle_, &rc)) code = (int)rc;
    if (win_handle_) CloseHandle((HANDLE)win_handle_);
    win_handle_ = nullptr;
#endif
    if (log) SDL_CloseIO(log);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        process_exit_ = code;
    }
    running_ = false;
}

bool SetupProcess::running() const {
    if (running_) return true;
    std::lock_guard<std::mutex> lock(mutex_);
    return !pending_.empty();
}

std::vector<SetupEvent> SetupProcess::poll() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<SetupEvent> out;
    out.swap(pending_);
    return out;
}

int SetupProcess::exit_code() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return summary_exit(summary_, process_exit_);
}

RunSummary SetupProcess::summary() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return summary_;
}

void SetupProcess::stop() {
    if (!proc_ || !running_ || stop_at_) return;
    if (input_) {
        SDL_CloseIO(input_);  // build_all --stop-on-stdin-eof räumt selbst auf
        input_ = nullptr;
        stop_at_ = SDL_GetTicks() + 10000;
    } else {
        SDL_KillProcess(proc_, false);
        stop_at_ = SDL_GetTicks() + 3000;
    }
}

void SetupProcess::tick() {
    if (running_ && stop_at_ && SDL_GetTicks() > stop_at_) {
        SDL_KillProcess(proc_, true);
        stop_at_ = SDL_GetTicks() + 3600000;
    }
}

void SetupProcess::wait() {
    while (running_) {
        tick();
        SDL_Delay(20);
    }
    if (thread_.joinable()) thread_.join();
}
