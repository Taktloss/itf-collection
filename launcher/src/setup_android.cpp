// setup_android.cpp – siehe setup_android.h.
#include "setup_android.h"

#include "setup_logic.h"

#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace fs = std::filesystem;

namespace {

const ImVec4 kGreen(0.40f, 0.85f, 0.45f, 1.0f);
const ImVec4 kRed(0.95f, 0.40f, 0.35f, 1.0f);
constexpr Uint64 kDevicesEvery = 3000;  // ms

std::unique_ptr<SetupProcess> start(AndroidApp& a, const std::vector<std::string>& args,
                                    const std::string& log = "", bool stdin_pipe = false) {
    auto p = std::make_unique<SetupProcess>();
    if (!p->start(android_cmd(a.python, a.ctx.root, args), a.ctx.root, log, stdin_pipe)) return nullptr;
    return p;
}

std::string apk_path(const AndroidApp& a) { return a.ctx.root + "/play/android/ITF-Collection.apk"; }

// „heute 11:43, 89 MB“; leer ohne APK.
std::string apk_text(const std::string& path) {
    SDL_PathInfo info;
    SDL_DateTime at, now;
    SDL_Time ticks = 0;
    if (!SDL_GetPathInfo(path.c_str(), &info) || info.type != SDL_PATHTYPE_FILE) return "";
    if (!SDL_TimeToDateTime(info.modify_time, &at, true) || !SDL_GetCurrentTime(&ticks) ||
        !SDL_TimeToDateTime(ticks, &now, true)) return "vorhanden";
    char day[32], text[96];
    if (at.year == now.year && at.month == now.month && at.day == now.day) std::snprintf(day, sizeof(day), "heute");
    else std::snprintf(day, sizeof(day), "%02d.%02d.%d", at.day, at.month, at.year);
    std::snprintf(text, sizeof(text), "%s %02d:%02d, %.0f MB", day, at.hour, at.minute, info.size / 1e6);
    return text;
}

bool missing_has(const AndroidApp& a, const char* id) {
    for (const auto& m : a.missing)
        if (m.id == id) return true;
    return false;
}

void start_check(AndroidApp& a) {
    a.missing.clear();
    a.view.checked = false;
    a.check_code = -1;
    a.check_error.clear();
    a.check_proc = start(a, {"check"});
    if (!a.check_proc) a.check_error = "tools/itf_android.py ließ sich nicht starten";
}

void start_next_fetch(AndroidApp& a) {
    if (a.fetch_queue.empty()) {
        start_check(a);
        return;
    }
    const auto args = a.fetch_queue.front();
    a.fetch_queue.erase(a.fetch_queue.begin());
    a.fetch_id.clear();
    a.fetch_done = a.fetch_total = 0;
    a.fetch_proc = start(a, args);
    if (!a.fetch_proc) {
        a.fetch_error = "tools/itf_android.py ließ sich nicht starten";
        a.fetch_queue.clear();
    }
}

void update_tools(AndroidApp& a) {
    if (a.check_proc) {
        for (const auto& e : a.check_proc->poll()) {
            if (e.kind == EventKind::Missing) a.missing.push_back(e);
            if (e.type == "sdk") a.sdk_path = e.path;
        }
        if (!a.check_proc->running()) {
            a.check_proc->wait();
            a.check_code = a.check_proc->exit_code();
            if (tools_check_failed(a.check_code, a.missing)) {
                a.check_error = a.check_proc->summary().error;
                if (a.check_error.empty()) a.check_error = "Prüfung ohne Ergebnis";
            }
            a.sdk_own = a.sdk_path.empty() || a.sdk_path == a.ctx.root + "/.tools/android";
            a.check_proc.reset();
            a.view.checked = true;
            a.view.tools_ok = a.check_code == 0;
            a.view.tools_missing = a.check_error;
            for (const auto& m : a.missing) a.view.tools_missing += (a.view.tools_missing.empty() ? "" : ", ") + m.name;
            if (missing_has(a, "android-license") && a.license_text.empty() && !a.license_proc)
                a.license_proc = start(a, {"license"});
        }
    }
    if (a.license_proc) {
        for (const auto& e : a.license_proc->poll())
            if (e.type == "license") a.license_text = e.message, a.license_sha1 = e.sha1;
        if (!a.license_proc->running()) {
            a.license_proc->wait();
            if (a.license_proc->exit_code() != 0) a.license_error = a.license_proc->summary().error;
            a.license_proc.reset();
        }
    }
    if (a.fetch_proc) {
        for (const auto& e : a.fetch_proc->poll()) {
            if (e.kind != EventKind::Progress) continue;
            a.fetch_id = e.id;
            a.fetch_done = e.done;
            a.fetch_total = e.total;
        }
        if (!a.fetch_proc->running()) {
            a.fetch_proc->wait();
            const int code = a.fetch_proc->exit_code();
            if (code != 0) {
                a.fetch_error = a.fetch_cancelled ? "" : a.fetch_proc->summary().error;
                if (!a.fetch_cancelled && a.fetch_error.empty())
                    a.fetch_error = "Download fehlgeschlagen (Exit " + std::to_string(code) + ")";
                a.fetch_queue.clear();
                a.fetch_proc.reset();
                start_check(a);
            } else {
                a.fetch_proc.reset();
                start_next_fetch(a);
            }
        }
    }
}

void start_build(AndroidApp& a) {
    AndroidView& v = a.view;
    std::vector<std::string> args = {"build"};
    if (v.wrong_disc) args.push_back("--skip-hash-check");
    for (auto& g : v.games) {
        g.phase.clear();
        g.done = g.total = 0;
        if (g.disc_present) args.insert(args.end(), {"--" + g.id, g.disc});
    }
    v.build_failed = v.wrong_disc = v.stopping = false;
    v.build_error.clear();
    std::error_code ec;
    fs::create_directories(fs::u8path(a.ctx.root + "/play/android"), ec);
    a.build_proc = start(a, args, a.ctx.root + "/play/android/build.log", true);
    v.building = a.build_proc != nullptr;
    if (!v.building) a.message = "tools/itf_android.py ließ sich nicht starten";
}

void update_build(AndroidApp& a) {
    if (!a.build_proc) return;
    AndroidView& v = a.view;
    for (const auto& e : a.build_proc->poll()) {
        if (e.kind != EventKind::Phase && e.kind != EventKind::Progress) continue;
        for (auto& g : v.games) {
            const bool same = g.id == e.game;
            if (e.kind == EventKind::Progress) {
                if (same) g.done = e.done, g.total = e.total;
            } else if (same) {
                g.phase = e.phase;
                g.done = g.total = 0;
            } else if (!g.phase.empty()) {
                g.phase = "done";
            }
        }
    }
    if (a.build_proc->running()) return;
    a.build_proc->wait();
    const int code = a.build_proc->exit_code();
    v.build_error = a.build_proc->summary().error;
    a.build_proc.reset();
    v.building = false;
    v.apk = apk_text(apk_path(a));
    if (code == 0) {
        a.message = "Die App ist fertig. Jetzt kannst du sie aufs Gerät kopieren.";
    } else if (v.stopping) {
        a.message = "Abgebrochen.";
    } else {
        v.wrong_disc = code == 3;
        v.build_failed = !v.wrong_disc;
    }
    SDL_Log("Android: Bau beendet (Exit %d)", code);
}

void update_devices(AndroidApp& a, bool visible) {
    AndroidView& v = a.view;
    if (a.devices_proc) {
        for (const auto& e : a.devices_proc->poll())
            if (e.type == "device") a.found.push_back({e.serial, e.name, e.state});
        if (a.devices_proc->running()) return;
        a.devices_proc->wait();
        a.devices_proc.reset();
        v.devices.swap(a.found);
        v.devices_known = true;
        a.devices_at = SDL_GetTicks() + kDevicesEvery;
    } else if (visible && !a.job_proc && v.checked && !missing_has(a, "android-sdk") && SDL_GetTicks() >= a.devices_at) {
        a.found.clear();
        a.devices_proc = start(a, {"devices"});
        a.devices_at = SDL_GetTicks() + kDevicesEvery;
    }
}

void start_job(AndroidApp& a, bool copy) {
    const AndroidDevice* d = android_device(a.view);
    if (!d || a.job_proc || a.view.building) return;
    a.job_proc = start(a, {copy ? "push" : "install", "--serial", d->serial});
    if (!a.job_proc) a.message = "tools/itf_android.py ließ sich nicht starten";
    else (copy ? a.view.copying : a.view.installing) = true;
}

void update_job(AndroidApp& a) {
    if (!a.job_proc) return;
    a.job_proc->poll();
    if (a.job_proc->running()) return;
    a.job_proc->wait();
    const std::string error = a.job_proc->summary().error;
    if (a.job_proc->exit_code() != 0) a.message = error.empty() ? "Das hat nicht geklappt." : error;
    else if (a.view.copying) a.message = "Kopiert. Öffne am Gerät den Ordner Download und tippe ITF-Collection.apk an.";
    else a.message = "Installiert. Die App heißt ITF Collection.";
    a.job_proc.reset();
    a.view.copying = a.view.installing = false;
}

// ---- Werkzeuge und Lizenz -----------------------------------------------------

}  // namespace

bool android_draw_tools(AndroidApp& a, ImFont* title) {
    ImGui::PushFont(title);
    ImGui::TextUnformatted("Werkzeuge für die Android-App");
    ImGui::PopFont();
    ImGui::Separator();
    if (a.view.checked && a.view.tools_ok) return true;  // alles da
    bool close = false;
    if (a.check_proc) {
        ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), ImVec2(-1, 0), "Werkzeuge werden geprüft...");
        return false;
    }
    if (!a.check_error.empty()) ImGui::TextColored(kRed, "Prüfung fehlgeschlagen: %s", a.check_error.c_str());
    if (a.view.checked && !a.sdk_own && !a.sdk_path.empty())
        ImGui::TextColored(kGreen, "Android-SDK gefunden: %s", a.sdk_path.c_str());
    int id = 0;
    for (const auto& m : a.missing) {
        if (m.id == "android-license") continue;  // steht beim Download
        ImGui::PushID(id++);
        ImGui::BeginChild("tool", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::TextColored(kRed, "Fehlt: %s", m.name.c_str());
        ImGui::TextWrapped("%s", m.hint.c_str());
        if (m.id == "jdk") {
            if (ImGui::SmallButton("Kopieren")) ImGui::SetClipboardText(m.hint.c_str());
        } else if (!m.url.empty()) {
            ImGui::TextDisabled("Quelle: %s", m.url.c_str());
        }
        ImGui::EndChild();
        ImGui::PopID();
    }
    const bool need_license = missing_has(a, "android-license");
    const bool need_download = missing_has(a, "android-sdk") || missing_has(a, "sdl3-source");
    if (need_license) {
        ImGui::TextUnformatted("Android-SDK-Lizenz (Google). Bitte lesen; die Pakete werden erst nach der "
                               "Annahme geladen:");
        // Rest des Fensters bis auf zwei Knopfzeilen (Download, Zurück/Weiter).
        const float rows = 2.0f * ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
        const float h = std::max(100.0f * a.ctx.scale, ImGui::GetContentRegionAvail().y - rows);
        ImGui::BeginChild("license", ImVec2(0, h), ImGuiChildFlags_Borders);
        if (a.license_proc) ImGui::TextUnformatted("Lizenztext wird geladen...");
        else if (!a.license_error.empty()) ImGui::TextColored(kRed, "%s", a.license_error.c_str());
        else ImGui::TextWrapped("%s", a.license_text.c_str());
        ImGui::EndChild();
    }
    if (a.fetch_proc || !a.fetch_queue.empty()) {
        char overlay[96];
        std::snprintf(overlay, sizeof(overlay), "%s: %.0f / %.0f MB", a.fetch_id.empty() ? "Start" : a.fetch_id.c_str(),
                      a.fetch_done / 1e6, a.fetch_total / 1e6);
        ImGui::ProgressBar(a.fetch_total > 0 ? (float)((double)a.fetch_done / a.fetch_total) : 0.0f, ImVec2(-1, 0),
                           overlay);
        if (ImGui::Button("Abbrechen") && a.fetch_proc) {
            a.fetch_cancelled = true;
            a.fetch_queue.clear();
            a.fetch_proc->stop();
        }
    } else if (need_download) {
        if (a.fetch_cancelled) ImGui::TextDisabled("Abgebrochen.");
        if (!a.fetch_error.empty()) ImGui::TextColored(kRed, "%s", a.fetch_error.c_str());
        const bool license_ready = !need_license || !a.license_sha1.empty();
        ImGui::BeginDisabled(!license_ready);
        long long bytes = 0;
        for (const auto& m : a.missing) bytes += m.size;
        std::string label = need_license ? "Lizenz annehmen und herunterladen" : "Herunterladen";
        if (bytes > 0) label += " (" + std::to_string((bytes + 500000) / 1000000) + " MB)";
        if (ImGui::Button(label.c_str())) {
            a.fetch_error.clear();
            a.fetch_cancelled = false;
            a.fetch_queue.clear();
            if (need_license) a.fetch_queue.push_back({"accept-license", "--sha1", a.license_sha1});
            if (missing_has(a, "android-sdk")) a.fetch_queue.push_back({"fetch", "android"});
            if (missing_has(a, "sdl3-source")) a.fetch_queue.push_back({"fetch", "sdl3"});
            start_next_fetch(a);
        }
        ImGui::EndDisabled();
    }
    ImGui::Spacing();
    const bool busy = a.fetch_proc || a.license_proc;
    ImGui::BeginDisabled(busy);
    if (ImGui::Button("Zurück")) close = true;
    ImGui::SameLine();
    if (ImGui::Button("Erneut prüfen")) start_check(a);
    ImGui::EndDisabled();
    return close;
}

void android_set_games(AndroidApp& a, const std::vector<AndroidGame>& games) {
    if (!a.view.building) a.view.games = games;
}

void android_enter(AndroidApp& a, const WizardContext& ctx) {
    SDL_Log("Android: Seite App");
    a.ctx = ctx;
    if (a.python.empty()) a.python = find_python(ctx.root);
    a.view.apk = apk_text(apk_path(a));
    a.devices_at = 0;
    if (!a.check_proc && !a.fetch_proc && !a.view.building) start_check(a);
}

void android_update(AndroidApp& a, bool visible) {
    update_tools(a);
    update_build(a);
    update_job(a);
    update_devices(a, visible);
    for (auto* p : {&a.fetch_proc, &a.build_proc})
        if (*p) (*p)->tick();
    if (a.build_wanted && a.view.checked) {
        a.build_wanted = false;
        android_action(a, "build");
    }
}

void android_action(AndroidApp& a, const std::string& id) {
    if (id == "build") {
        if (a.build_proc) {
            a.view.stopping = true;
            a.build_proc->stop();
        } else if (!a.view.checked) {
            a.build_wanted = true;
        } else if (!a.view.tools_ok) {
            a.tools_open = true;
        } else if (!a.job_proc) {
            start_build(a);
        }
    } else if (id == "push" || id == "install") {
        start_job(a, id == "push");
    } else if (id == "folder") {
        SDL_OpenURL(("file://" + a.ctx.root + "/play/android").c_str());
    } else if (id == "log") {
        SDL_OpenURL(("file://" + a.ctx.root + "/play/android/build.log").c_str());
    }
}

void android_shutdown(AndroidApp& a) {
    for (auto* p : {&a.check_proc, &a.license_proc, &a.fetch_proc, &a.build_proc, &a.devices_proc, &a.job_proc}) {
        if (!*p) continue;
        (*p)->stop();  // build_all beendet bei geschlossenem stdin seinen Prozessbaum
        (*p)->wait();
        p->reset();
    }
}
