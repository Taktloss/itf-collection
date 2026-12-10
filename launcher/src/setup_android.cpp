// setup_android.cpp – siehe setup_android.h.
#include "setup_android.h"

#include "games.h"
#include "setup_logic.h"

#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

const ImVec4 kGreen(0.40f, 0.85f, 0.45f, 1.0f);
const ImVec4 kRed(0.95f, 0.40f, 0.35f, 1.0f);
constexpr size_t kLogLines = 500;
const char* const kStepNames[] = {"Werkzeuge", "Bauen", "Aufs Handy"};

std::unique_ptr<SetupProcess> start(AndroidWizard& a, const std::vector<std::string>& args,
                                    const std::string& log = "", bool stdin_pipe = false) {
    auto p = std::make_unique<SetupProcess>();
    if (!p->start(android_cmd(a.python, a.ctx.root, args), a.ctx.root, log, stdin_pipe)) return nullptr;
    return p;
}

std::string first_line(const fs::path& p) {
    std::ifstream f(p);
    std::string line;
    std::getline(f, line);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    return line;
}

void load_games(AndroidWizard& a) {
    a.games.clear();
    std::error_code ec;
    for (int i = 0; i < kGameCount; i++) {
        const fs::path cfg = fs::u8path(a.ctx.root) / "play" / "games" / kGames[i].id / "disc.cfg";
        if (!fs::is_regular_file(cfg, ec)) continue;
        AndroidGame g;
        g.id = kGames[i].id;
        g.title = kGames[i].title;
        g.disc = first_line(cfg);
        g.disc_present = !g.disc.empty() && fs::is_regular_file(fs::u8path(g.disc), ec);
        a.games.push_back(g);
    }
    bool writable = false;
    probe_root(a.ctx.root, &a.free_bytes, &writable);
}

bool missing_has(const AndroidWizard& a, const char* id) {
    for (const auto& m : a.missing)
        if (m.id == id) return true;
    return false;
}

void start_check(AndroidWizard& a) {
    a.missing.clear();
    a.checked = false;
    a.check_code = -1;
    a.check_error.clear();
    a.check_proc = start(a, {"check"});
    if (!a.check_proc) a.check_error = "tools/itf_android.py ließ sich nicht starten";
}

void push_log(AndroidWizard& a, const std::string& line) {
    a.log.push_back(line);
    while (a.log.size() > kLogLines) a.log.pop_front();
}

void start_next_fetch(AndroidWizard& a) {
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

void update_tools(AndroidWizard& a) {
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
            a.checked = true;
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

void start_build(AndroidWizard& a) {
    std::vector<std::string> args = {"build"};
    if (a.skip_hash) args.push_back("--skip-hash-check");
    for (auto& g : a.games) g.phase.clear(), g.done = g.total = 0;
    a.log.clear();
    a.build_finished = a.build_cancelled = false;
    a.build_code = -1;
    a.build_error.clear();
    std::error_code ec;
    fs::create_directories(fs::u8path(a.ctx.root + "/play/android"), ec);
    a.build_proc = start(a, args, a.ctx.root + "/play/android/build.log", true);
    if (!a.build_proc) {
        a.build_error = "tools/itf_android.py ließ sich nicht starten";
        a.build_finished = true;
        a.build_code = 1;
    }
}

AndroidGame* game_by_id(AndroidWizard& a, const std::string& id) {
    for (auto& g : a.games)
        if (g.id == id) return &g;
    return nullptr;
}

void update_build(AndroidWizard& a) {
    if (!a.build_proc) return;
    for (const auto& e : a.build_proc->poll()) {
        AndroidGame* g = game_by_id(a, e.game);
        if (e.type == "apk") {
            a.apk_path = e.path;
        } else if (e.type == "skip") {
            push_log(a, "== " + e.id + ": übersprungen (" + e.reason + ")");
        } else if (e.kind == EventKind::Phase) {
            for (auto& o : a.games)
                if (&o != g && !o.phase.empty() && o.phase != "done") o.phase = "done";
            if (g) g->phase = e.phase, g->done = g->total = 0;
            push_log(a, "== " + e.game + ": " + e.phase);
        } else if (e.kind == EventKind::Progress && g) {
            g->done = e.done;
            g->total = e.total;
        } else if (e.kind == EventKind::Error || e.kind == EventKind::Log || e.kind == EventKind::Invalid) {
            push_log(a, e.message);
        }
    }
    if (a.build_proc->running()) return;
    a.build_proc->wait();
    a.build_code = a.build_proc->exit_code();
    a.build_error = a.build_proc->summary().error;
    a.build_proc.reset();
    a.build_finished = true;
    if (a.build_code == 0) {
        for (auto& g : a.games)
            if (g.disc_present) g.phase = "done";
        android_goto(a, AndroidStep::Phone);
    }
}

void update_phone(AndroidWizard& a) {
    if (a.devices_proc) {
        for (const auto& e : a.devices_proc->poll()) {
            if (e.type == "device") a.devices.push_back(e);
            if (e.type == "hint") a.devices_hint = e.message;
        }
        if (!a.devices_proc->running()) {
            a.devices_proc->wait();
            if (a.devices_proc->exit_code() != 0) a.devices_error = a.devices_proc->summary().error;
            a.devices_proc.reset();
            a.devices_listed = true;
        }
    }
    if (a.install_proc && !a.install_proc->running()) {
        a.install_proc->poll();
        a.install_proc->wait();
        a.install_ok = a.install_proc->exit_code() == 0;
        a.install_message = a.install_ok ? "Installiert. Die App heißt „ITF Collection“."
                                         : a.install_proc->summary().error;
        if (!a.install_ok && a.install_message.empty()) a.install_message = "Installation fehlgeschlagen";
        a.install_proc.reset();
    }
}

// ---- Seiten -----------------------------------------------------------------

void header(ImFont* title, const char* text, int step) {
    ImGui::PushFont(title);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
    ImGui::TextDisabled("Android · Schritt %d von 3", step);
    ImGui::Separator();
}

const char* phase_label(const std::string& p) {
    if (p == "generate") return "Code wird aus der Disc erzeugt";
    if (p == "configure") return "Build wird vorbereitet";
    if (p == "build") return "Kompilieren";
    if (p == "android") return "APK wird gepackt";
    if (p == "done") return "Fertig";
    return p.empty() ? "Wartet" : p.c_str();
}

bool page_tools(AndroidWizard& a, ImFont* title) {
    header(title, "Android-Werkzeuge", 1);
    bool close = false;
    if (a.check_proc) {
        ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), ImVec2(-1, 0), "Werkzeuge werden geprüft...");
        return false;
    }
    if (!a.check_error.empty()) ImGui::TextColored(kRed, "Prüfung fehlgeschlagen: %s", a.check_error.c_str());
    if (a.checked && !a.sdk_own && !a.sdk_path.empty())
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
    ImGui::SameLine();
    ImGui::BeginDisabled(a.check_code != 0);
    if (ImGui::Button("Weiter")) android_goto(a, AndroidStep::Build);
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    return close;
}

void page_build(AndroidWizard& a, ImFont* title) {
    header(title, "APK bauen", 2);
    ImGui::TextWrapped("In die APK kommen die am PC eingerichteten Spiele, gebaut für Handys mit 64-Bit-ARM "
                       "(arm64-v8a). Das dauert etwa so lange wie das Bauen am PC.");
    std::vector<std::string> ids;
    for (const auto& g : a.games)
        if (g.disc_present) ids.push_back(g.id);
    if (!ids.empty()) {
        const unsigned long long need = android_need_bytes(a.ctx.root, ids);
        ImGui::TextColored(a.free_bytes < need ? kRed : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),
                           "Platzbedarf etwa %.1f GB, frei %.1f GB", need / 1e9, a.free_bytes / 1e9);
    }
    int usable = 0;
    for (const auto& g : a.games) {
        ImGui::TextUnformatted(g.title.c_str());
        if (!g.disc_present) {
            ImGui::SameLine();
            ImGui::TextColored(kRed, "Disc fehlt (%s), wird nicht gebaut", g.disc.c_str());
            continue;
        }
        usable++;
        char overlay[96];
        float frac;
        if (g.phase == "build" && g.total > 0) {
            std::snprintf(overlay, sizeof(overlay), "%s %d/%d", phase_label(g.phase), g.done, g.total);
            frac = (float)g.done / g.total;
        } else {
            std::snprintf(overlay, sizeof(overlay), "%s", phase_label(g.phase));
            const bool active = a.build_proc && !g.phase.empty() && g.phase != "done";
            frac = g.phase == "done" ? 1.0f : active ? -1.0f * (float)ImGui::GetTime() : 0.0f;
        }
        ImGui::ProgressBar(frac, ImVec2(-1, 0), overlay);
    }
    if (a.build_finished && a.build_code != 0) {
        ImGui::TextColored(kRed, "%s", a.build_cancelled ? "Abgebrochen." : "Das Bauen ist fehlgeschlagen.");
        if (!a.build_error.empty()) ImGui::TextWrapped("%s", a.build_error.c_str());
        if (a.build_code == 3 && !a.skip_hash) {
            ImGui::TextWrapped("Die Disc passt nicht zur bekannten Prüfsumme (eigener Dump?).");
            if (ImGui::Button("Trotzdem versuchen")) {
                a.skip_hash = true;
                start_build(a);
            }
            ImGui::SameLine();
        }
        ImGui::TextDisabled("Log: %s/play/android/build.log", a.ctx.root.c_str());
    }
    if (a.build_proc) {
        if (ImGui::Button("Abbrechen")) {
            a.build_cancelled = true;
            a.build_proc->stop();
        }
    } else {
        if (ImGui::Button("Zurück")) android_goto(a, AndroidStep::Tools);
        ImGui::SameLine();
        ImGui::BeginDisabled(usable == 0);
        if (ImGui::Button(a.build_finished ? "Erneut bauen" : "Bauen")) start_build(a);
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Details anzeigen", &a.show_log);
    if (a.show_log) {
        ImGui::BeginChild("log", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
        for (const auto& line : a.log) ImGui::TextUnformatted(line.c_str());
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4) ImGui::SetScrollHereY(1.0f);
        ImGui::EndChild();
    }
}

bool page_phone(AndroidWizard& a, ImFont* title) {
    header(title, "Aufs Handy", 3);
    const std::string apk = a.apk_path.empty() ? a.ctx.root + "/play/android/ITF-Collection.apk" : a.apk_path;
    std::error_code ec;
    if (!fs::is_regular_file(fs::u8path(apk), ec)) {
        ImGui::TextColored(kRed, "Noch keine APK gebaut.");
        if (ImGui::Button("Zurück")) android_goto(a, AndroidStep::Build);
        return false;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, kGreen);
    ImGui::TextWrapped("APK fertig: %s", apk.c_str());
    ImGui::PopStyleColor();
    if (ImGui::Button("Ordner öffnen")) SDL_OpenURL(("file://" + a.ctx.root + "/play/android").c_str());
    ImGui::Spacing();
    ImGui::TextWrapped("So kommt sie aufs Handy: Die APK-Datei aufs Handy kopieren (Kabel, Cloud oder Nachricht an "
                       "dich selbst), dort die Installation aus unbekannten Quellen erlauben und die Datei "
                       "antippen. Die Disc-Datei(en) ebenfalls aufs Handy kopieren: Die App fragt beim ersten Start "
                       "danach und kopiert sie in ihren Speicher (.chd spart Platz).");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextUnformatted("Per USB installieren (USB-Debugging am Handy eingeschaltet):");
    ImGui::BeginDisabled(a.devices_proc || a.install_proc);
    if (ImGui::Button("Geräte suchen")) {
        a.devices.clear();
        a.devices_hint.clear();
        a.devices_error.clear();
        a.devices_listed = false;
        a.install_message.clear();
        a.devices_proc = start(a, {"devices"});
    }
    ImGui::EndDisabled();
    if (!a.devices_error.empty()) ImGui::TextColored(kRed, "%s", a.devices_error.c_str());
    if (a.devices_listed && !a.devices_hint.empty()) ImGui::TextWrapped("%s", a.devices_hint.c_str());
    int id = 0;
    for (const auto& d : a.devices) {
        ImGui::PushID(id++);
        ImGui::Text("Gerät %s", d.serial.c_str());
        ImGui::SameLine();
        if (d.state == "device") {
            ImGui::BeginDisabled(a.install_proc != nullptr);
            if (ImGui::Button("Installieren")) {
                a.install_serial = d.serial;
                a.install_message.clear();
                a.install_proc = start(a, {"install", "--serial", d.serial});
            }
            ImGui::EndDisabled();
        } else {
            ImGui::TextColored(kRed, "%s", d.hint.c_str());
        }
        ImGui::PopID();
    }
    if (a.install_proc) ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), ImVec2(-1, 0), "Wird installiert...");
    if (!a.install_message.empty())
        ImGui::TextColored(a.install_ok ? kGreen : kRed, "%s", a.install_message.c_str());
    ImGui::Spacing();
    ImGui::Separator();
    bool close = false;
    ImGui::BeginDisabled(a.install_proc != nullptr);
    if (ImGui::Button("Zurück")) android_goto(a, AndroidStep::Build);
    ImGui::SameLine();
    if (ImGui::Button("Zur Startseite")) close = true;
    ImGui::EndDisabled();
    return close;
}

}  // namespace

void android_open(AndroidWizard& a, const WizardContext& ctx) {
    android_shutdown(a);
    a = AndroidWizard{};
    a.ctx = ctx;
    a.python = find_python(ctx.root);
    load_games(a);
    a.open = !a.python.empty() && !a.games.empty();
    if (a.open) android_goto(a, AndroidStep::Tools);
}

void android_goto(AndroidWizard& a, AndroidStep step) {
    a.step = step;
    SDL_Log("Android: Seite %s", kStepNames[(int)step]);
    if (step == AndroidStep::Tools) start_check(a);
    if (step == AndroidStep::Build) load_games(a);
}

bool android_busy(const AndroidWizard& a) {
    return a.check_proc || a.license_proc || a.fetch_proc || a.build_proc || a.devices_proc || a.install_proc;
}

void android_shutdown(AndroidWizard& a) {
    for (auto* p : {&a.check_proc, &a.license_proc, &a.fetch_proc, &a.build_proc, &a.devices_proc, &a.install_proc}) {
        if (!*p) continue;
        (*p)->stop();  // build_all beendet bei geschlossenem stdin seinen Prozessbaum
        (*p)->wait();
        p->reset();
    }
}

bool android_draw(AndroidWizard& a, ImFont* title) {
    update_tools(a);
    update_build(a);
    update_phone(a);
    for (auto* p : {&a.fetch_proc, &a.build_proc})
        if (*p) (*p)->tick();
    switch (a.step) {
    case AndroidStep::Tools: return page_tools(a, title);
    case AndroidStep::Build: page_build(a, title); return false;
    case AndroidStep::Phone: return page_phone(a, title);
    }
    return false;
}
