// setup_wizard.cpp – siehe setup_wizard.h.
#include "setup_wizard.h"

#include "setup_download.h"
#include "setup_files.h"
#include "setup_python.h"

#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

#ifdef _WIN32
constexpr bool kWindows = true;
#else
constexpr bool kWindows = false;
#endif

const ImVec4 kGreen(0.40f, 0.85f, 0.45f, 1.0f);
const ImVec4 kYellow(0.95f, 0.75f, 0.20f, 1.0f);
const ImVec4 kRed(0.95f, 0.40f, 0.35f, 1.0f);
constexpr size_t kLogLines = 500;
constexpr int kPickBios = 100, kPickMigrate = 200;

const CollectionGame* other_game(int i) { return kGameCount > 1 ? &kGames[(i + 1) % kGameCount] : nullptr; }

std::string size_text(long long bytes) {
    if (bytes <= 0) return "Größe unbekannt";
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.0f MB", bytes / 1e6);
    return buf;
}

std::string host_of(const std::string& url) {
    const size_t s = url.find("://");
    if (s == std::string::npos) return url;
    const size_t e = url.find('/', s + 3);
    return url.substr(s + 3, e == std::string::npos ? std::string::npos : e - s - 3);
}

std::string read_text(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

void load_licenses(Wizard& w) {
    if (!w.licenses.empty()) return;
    const fs::path root = fs::u8path(w.ctx.root);
    std::vector<std::pair<std::string, fs::path>> files = {
        {"psxrecomp (PolyForm Noncommercial 1.0.0)", root / "psxrecomp/LICENSE"},
        {"recomp-ui (MIT)", root / "recomp-ui/LICENSE"},
        {"OpenBIOS (MIT)", root / "psxrecomp/bios/OpenBIOS.LICENSE"},
    };
    std::error_code ec;
    std::vector<fs::path> extra;
    for (const auto& e : fs::directory_iterator(root / "psxrecomp/runtime/licenses", ec))
        if (e.is_regular_file(ec)) extra.push_back(e.path());
    std::sort(extra.begin(), extra.end());
    for (const auto& p : extra) files.push_back({p.filename().u8string(), p});
    std::string all;
    for (const auto& [name, path] : files) {
        const std::string text = read_text(path);
        if (text.empty()) continue;
        all += "==== " + name + " ====\n\n" + text + "\n\n";
    }
    w.licenses = all.empty() ? "Keine Lizenztexte gefunden (Projektordner unvollständig?)." : all;
}

void SDLCALL on_pick(void* userdata, const char* const* files, int) {
    auto* w = static_cast<Wizard*>(userdata);
    std::lock_guard<std::mutex> lock(w->pick_mutex);
    if (files && files[0]) {
        w->picked = files[0];
        w->pick_ready = true;
    } else {
        w->pick_target = -1;
    }
}

void open_file_dialog(Wizard& w, int target) {
    {
        std::lock_guard<std::mutex> lock(w.pick_mutex);
        w.pick_target = target;
        w.pick_ready = false;
    }
    if (target == kPickMigrate) {
        SDL_ShowOpenFolderDialog(on_pick, &w, w.ctx.window, nullptr, false);
    } else if (target == kPickBios) {
        static const SDL_DialogFileFilter bios[] = {{"BIOS", "bin;BIN"}};
        SDL_ShowOpenFileDialog(on_pick, &w, w.ctx.window, bios, 1, nullptr, false);
    } else {
        static const SDL_DialogFileFilter discs[] = {{"Disc-Image", "cue;iso;chd;CUE;ISO;CHD"}};
        SDL_ShowOpenFileDialog(on_pick, &w, w.ctx.window, discs, 1, nullptr, false);
    }
}

bool dialog_open(Wizard& w) {
    std::lock_guard<std::mutex> lock(w.pick_mutex);
    return w.pick_target >= 0;
}

// ---- Discs ------------------------------------------------------------------

void start_verify(Wizard& w, int i, int stage) {
    WizardDisc& d = w.discs[i];
    const CollectionGame& g = stage == 1 ? kGames[i] : *other_game(i);
    d.proc = std::make_unique<SetupProcess>();
    if (!d.proc->start(verify_disc_cmd(w.python, w.ctx.root, g.id, d.path, false), w.ctx.root, "", false)) {
        d.error = d.proc->error();
        d.proc.reset();
        d.stage = 0;
        d.status = DiscStatus::CheckFailed;
        return;
    }
    d.stage = stage;
}

void set_disc(Wizard& w, int i, const std::string& path) {
    WizardDisc& d = w.discs[i];
    if (d.proc) d.proc->stop();
    d.proc.reset();
    d.path = path;
    d.try_anyway = false;
    d.stage = 0;
    d.exit_this = -1;
    d.verified = false;
    d.error.clear();
    if (path.empty()) {
        d.status = DiscStatus::Empty;
    } else if (!path_is_file(path)) {
        d.status = DiscStatus::Missing;
    } else if (disc_check_deferred(path)) {
        d.status = DiscStatus::Deferred;  // libchdr fehlt evtl. noch, Prüfung im Codegen
    } else if (w.python.empty()) {
        d.status = DiscStatus::CheckFailed;
        d.error = "Python nicht gefunden";
    } else {
        d.status = DiscStatus::Checking;
        start_verify(w, i, 1);
    }
}

void update_discs(Wizard& w) {
    for (int i = 0; i < kGameCount; i++) {
        WizardDisc& d = w.discs[i];
        if (!d.proc) continue;
        for (const auto& e : d.proc->poll())
            if (e.kind == EventKind::Result && d.stage == 1) d.verified = e.verified;
        if (d.proc->running()) continue;
        d.proc->wait();
        const int code = d.proc->exit_code();
        if (d.stage == 1 && code != 0) {
            d.error = d.proc->summary().error;
            if (d.error.empty()) d.error = "Exit " + std::to_string(code);
        }
        d.proc.reset();
        if (d.stage == 1) {
            d.exit_this = code;
            if (code == kExitVerify && other_game(i)) {
                start_verify(w, i, 2);
                continue;
            }
            d.status = classify_disc(true, code, d.verified, -1);
        } else {
            d.status = classify_disc(true, d.exit_this, d.verified, code);
        }
        d.stage = 0;
    }
}

bool discs_ready(const Wizard& w) {
    int usable = 0;
    for (const auto& d : w.discs) {
        switch (d.status) {
        case DiscStatus::Empty: break;
        case DiscStatus::Ok:
        case DiscStatus::Deferred: usable++; break;
        case DiscStatus::Unknown:
            if (!d.try_anyway) return false;
            usable++;
            break;
        default: return false;  // prüft noch, fehlt, falsches Spiel, Prüfung gescheitert
        }
    }
    return usable > 0;
}

// Geht diese Disc in den Build? (Unknown nur mit „Trotzdem versuchen“)
bool disc_used(const WizardDisc& d) {
    return d.status == DiscStatus::Ok || d.status == DiscStatus::Deferred ||
           (d.status == DiscStatus::Unknown && d.try_anyway);
}

int disc_count(const Wizard& w) {
    int n = 0;
    for (const auto& d : w.discs) n += disc_used(d);
    return n;
}

// ---- Werkzeuge --------------------------------------------------------------

void start_tools_check(Wizard& w) {
    if (w.python.empty()) return;  // Seite zeigt „Python fehlt“
    w.missing.clear();
    w.tools_checked = false;
    w.tools_code = -1;
    w.tools_error.clear();
    w.tools_proc = std::make_unique<SetupProcess>();
    if (!w.tools_proc->start(tools_check_cmd(w.python, w.ctx.root), w.ctx.root, "", false)) w.tools_proc.reset();
}

bool toolchain_missing(const Wizard& w) {
    for (const auto& m : w.missing)
        if (m.id == "toolchain") return true;
    return false;
}

// Rechnet mit den zuletzt gemessenen Werten (billig, jedes Bild möglich).
void refresh_root_check(Wizard& w) {
    w.root_check = check_root(w.ctx.root, kWindows, std::max(1, disc_count(w)), toolchain_missing(w),
                              w.root_free, w.root_writable);
}

void update_root_check(Wizard& w) {
    probe_root(w.ctx.root, &w.root_free, &w.root_writable);
    refresh_root_check(w);
}

void update_tools(Wizard& w) {
    if (w.tools_proc) {
        for (const auto& e : w.tools_proc->poll())
            if (e.kind == EventKind::Missing) w.missing.push_back(e);
        if (!w.tools_proc->running()) {
            w.tools_proc->wait();
            w.tools_code = w.tools_proc->exit_code();
            if (tools_check_failed(w.tools_code, w.missing)) {
                w.tools_error = w.tools_proc->summary().error;
                if (w.tools_error.empty()) w.tools_error = "keine Ausgabe";
            }
            w.tools_proc.reset();
            w.tools_checked = true;
            update_root_check(w);
        }
    }
    if (w.fetch_proc) {
        for (const auto& e : w.fetch_proc->poll()) {
            if (e.kind == EventKind::Progress) {
                w.fetch_done = e.done;
                w.fetch_total = e.total;
            }
        }
        if (!w.fetch_proc->running()) {
            w.fetch_proc->wait();
            const int code = w.fetch_proc->exit_code();
            w.fetch_error = code == 0 ? "" : w.fetch_proc->summary().error;
            if (code != 0 && w.fetch_error.empty()) w.fetch_error = "Download fehlgeschlagen (Exit " +
                                                                    std::to_string(code) + ")";
            w.fetch_proc.reset();
            if (code == 0) start_tools_check(w);
        }
    }
}

// ---- Bauen ------------------------------------------------------------------

void start_build(Wizard& w) {
    BuildRequest r;
    for (int i = 0; i < kGameCount; i++) {
        const WizardDisc& d = w.discs[i];
        if (disc_used(d)) r.discs[kGames[i].id] = d.path;
        // build_all kennt --skip-hash-check nur für alle Discs zusammen.
        if (d.status == DiscStatus::Unknown && d.try_anyway) r.skip_hash = true;
        w.progress[i] = {};
    }
    r.bios = w.bios;
    r.build_type = w.build_type == 1 ? "dev" : "release";
    r.jobs = w.jobs;
    w.log.clear();
    w.build_finished = w.build_cancelled = false;
    w.build_code = -1;
    w.build_error.clear();
    std::error_code ec;
    fs::create_directories(fs::u8path(w.ctx.root + "/play"), ec);
    w.build_proc = std::make_unique<SetupProcess>();
    if (!w.build_proc->start(build_cmd(w.python, w.ctx.root, r), w.ctx.root, w.ctx.root + "/play/setup.log",
                             true)) {
        w.build_error = w.build_proc->error();
        w.build_proc.reset();
        w.build_finished = true;
        w.build_code = 1;
    }
}

int game_index(const std::string& id) {
    for (int i = 0; i < kGameCount; i++)
        if (id == kGames[i].id) return i;
    return -1;
}

void push_log(Wizard& w, const std::string& line) {
    w.log.push_back(line);
    while (w.log.size() > kLogLines) w.log.pop_front();
}

void update_build(Wizard& w) {
    if (!w.build_proc) return;
    for (const auto& e : w.build_proc->poll()) {
        const int gi = game_index(e.game);
        switch (e.kind) {
        case EventKind::Phase:
            // build_all baut die Spiele nacheinander: beginnt das nächste,
            // ist das vorige installiert.
            for (int k = 0; k < kGameCount; k++)
                if (k != gi && w.progress[k].phase == "install") w.progress[k].phase = "done";
            if (gi >= 0) w.progress[gi] = {e.phase, 0, 0};
            push_log(w, "== " + e.game + ": " + e.phase);
            break;
        case EventKind::Progress:
            if (gi >= 0) {
                w.progress[gi].done = e.done;
                w.progress[gi].total = e.total;
            }
            break;
        case EventKind::Error: push_log(w, e.message); break;
        case EventKind::Log:
        case EventKind::Invalid: push_log(w, e.message); break;
        case EventKind::Result:
            for (const auto& id : e.games)
                if (game_index(id) >= 0) w.progress[game_index(id)].phase = "done";
            break;
        default: break;
        }
    }
    if (w.build_proc->running()) return;
    w.build_proc->wait();
    w.build_code = w.build_proc->exit_code();
    w.build_error = w.build_proc->summary().error;
    w.build_proc.reset();
    w.build_finished = true;
    if (w.build_code == 0) w.step = WizardStep::Done;
}

// ---- Seiten -----------------------------------------------------------------

void page_header(ImFont* title, const char* text, int step) {
    ImGui::PushFont(title);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
    ImGui::TextDisabled("Einrichtung · Schritt %d von 5", step);
    ImGui::Separator();
}

void copy_button(const std::string& text, int id) {
    ImGui::PushID(id);
    if (ImGui::SmallButton("Kopieren")) SDL_SetClipboardText(text.c_str());
    ImGui::PopID();
}

void page_welcome(Wizard& w, ImFont* title) {
    page_header(title, "Willkommen", 1);
    ImGui::TextWrapped("Die Collection enthält keinen Spielcode. Sie wird hier auf deinem PC aus deiner "
                       "eigenen Disc von International Track & Field und/oder International Track & Field 2 "
                       "gebaut. Nichts davon wird hochgeladen.");
    ImGui::Spacing();
    ImGui::TextWrapped("Du brauchst ein Abbild deiner Disc (.cue/.bin, .iso oder .chd). Eine Disc reicht; das "
                       "andere Spiel kannst du später hinzufügen.");
    ImGui::Spacing();
    if (w.ctx.root.empty()) {
        ImGui::TextColored(kRed, "Projektordner nicht gefunden: Der Launcher muss im entpackten Quellpaket "
                                 "liegen (mit tools/build_all.py).");
        return;
    }
    if (!w.message.empty()) ImGui::TextWrapped("%s", w.message.c_str());
    ImGui::Spacing();
    if (ImGui::Button("Weiter")) wizard_goto(w, WizardStep::Tools);
    ImGui::SameLine();
    ImGui::BeginDisabled(dialog_open(w));
    if (ImGui::Button("Alte Installation übernehmen...")) open_file_dialog(w, kPickMigrate);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Lizenzen anzeigen")) {
        load_licenses(w);
        ImGui::OpenPopup("Lizenzen");
    }
    ImGui::SetNextWindowSize(ImVec2(760 * w.ctx.scale, 520 * w.ctx.scale), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Lizenzen")) {
        ImGui::BeginChild("text", ImVec2(0, -ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_Borders);
        ImGui::TextUnformatted(w.licenses.c_str());
        ImGui::EndChild();
        if (ImGui::Button("Schließen")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void page_discs(Wizard& w, ImFont* title) {
    page_header(title, "Discs", 3);
    ImGui::TextWrapped("Wähle je Spiel dein Disc-Abbild. Ein leeres Feld heißt: dieses Spiel nicht bauen.");
    ImGui::Spacing();
    for (int i = 0; i < kGameCount; i++) {
        WizardDisc& d = w.discs[i];
        ImGui::PushID(i);
        ImGui::BeginChild("disc", ImVec2(0, 112 * w.ctx.scale), ImGuiChildFlags_Borders);
        ImGui::Text("%s (%s)", kGames[i].title, kGames[i].serial);
        ImGui::TextUnformatted(d.path.empty() ? "(keine Disc)" : d.path.c_str());
        ImGui::BeginDisabled(dialog_open(w));
        if (ImGui::SmallButton("Datei wählen...")) open_file_dialog(w, i);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(d.path.empty());
        if (ImGui::SmallButton("Leeren")) set_disc(w, i, "");
        ImGui::EndDisabled();
        const std::string text = disc_status_text(d.status, kGames[i], other_game(i));
        if (!text.empty()) {
            ImGui::SameLine();
            const ImVec4 color = d.status == DiscStatus::Ok ? kGreen
                                 : d.status == DiscStatus::Unknown || d.status == DiscStatus::Checking ||
                                           d.status == DiscStatus::Deferred
                                       ? kYellow
                                                                                                       : kRed;
            ImGui::TextColored(color, "%s", text.c_str());
        }
        if (d.status == DiscStatus::CheckFailed && !d.error.empty()) ImGui::TextWrapped("%s", d.error.c_str());
        if (d.status == DiscStatus::Unknown) {
            ImGui::SameLine();
            ImGui::Checkbox("Trotzdem versuchen", &d.try_anyway);
        }
        ImGui::EndChild();
        ImGui::PopID();
    }
    ImGui::AlignTextToFramePadding();
    ImGui::Text("BIOS (optional): %s", w.bios.empty() ? "OpenBIOS (mitgeliefert)" : w.bios.c_str());
    ImGui::SameLine();
    ImGui::BeginDisabled(dialog_open(w));
    if (ImGui::SmallButton("BIOS wählen...")) open_file_dialog(w, kPickBios);
    ImGui::EndDisabled();
    if (!w.bios.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Ohne BIOS")) w.bios.clear();
    }
    if (ImGui::CollapsingHeader("Erweitert")) {
        ImGui::SetNextItemWidth(200 * w.ctx.scale);
        ImGui::Combo("Build-Typ", &w.build_type, "Release\0Dev (zum Entwickeln)\0");
        const int cores = SDL_GetNumLogicalCPUCores();
        int shown = w.jobs > 0 ? w.jobs : cores;
        ImGui::SetNextItemWidth(200 * w.ctx.scale);
        if (ImGui::SliderInt("CPU-Kerne", &shown, 1, std::max(1, cores))) w.jobs = shown == cores ? 0 : shown;
    }
    ImGui::Spacing();
    refresh_root_check(w);  // Platzbedarf hängt an der Zahl der Discs
    const RootCheck& rc = w.root_check;
    if (rc.low_space)
        ImGui::TextColored(kRed, "Zu wenig Platz: %.1f GB nötig, %.1f GB frei.", rc.need_bytes / 1e9,
                           rc.free_bytes / 1e9);
    ImGui::Spacing();
    if (ImGui::Button("Zurück")) w.step = WizardStep::Tools;
    ImGui::SameLine();
    ImGui::BeginDisabled(!discs_ready(w) || !rc.ok());
    if (ImGui::Button("Bauen")) wizard_goto(w, WizardStep::Build);
    ImGui::EndDisabled();
}

// Werkzeugseite ohne Python: Windows lädt es, Linux zeigt die Befehle.
void page_python(Wizard& w) {
    if (!kWindows) {
        ImGui::TextColored(kRed, "Fehlt: Python 3 (ab 3.11)");
        ImGui::TextWrapped("Bitte in einem Terminal installieren und dann erneut prüfen:");
        int id = 0;
        for (const char* cmd : {"sudo dnf install python3", "sudo apt install python3", "sudo pacman -S python"}) {
            ImGui::TextUnformatted(cmd);
            ImGui::SameLine();
            copy_button(cmd, id++);
        }
        ImGui::Spacing();
        if (ImGui::Button("Zurück")) w.step = WizardStep::Welcome;
        ImGui::SameLine();
        if (ImGui::Button("Erneut prüfen")) {
            w.python = find_python(w.ctx.root);
            start_tools_check(w);
        }
        return;
    }
    ImGui::BeginChild("python", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    ImGui::TextColored(kRed, "Fehlt: Python %s (Embeddable)", kPython.version);
    ImGui::TextWrapped("Quelle: www.python.org · %s · Prüfsumme SHA-256 %s", size_text((long long)kPython.size).c_str(),
                       kPython.sha256);
    if (w.py_thread.joinable()) {
        const unsigned long long d = w.py_done, t = w.py_total;
        ImGui::ProgressBar(t ? (float)d / (float)t : 0.0f, ImVec2(-1, 0), "Herunterladen...");
    } else {
        const std::string label = "Herunterladen (" + size_text((long long)kPython.size) + ")";
        if (ImGui::Button(label.c_str())) {
            w.py_error.clear();
            w.py_ok = false;
            w.py_done = w.py_total = 0;
            w.py_cancel = false;
            w.py_finished = false;
            Wizard* wp = &w;
            w.py_thread = std::thread([wp] {
                std::string error;
                const bool ok = fetch_python(wp->ctx.root,
                                             [wp](unsigned long long d, unsigned long long t) {
                                                 wp->py_done = d;
                                                 wp->py_total = t;
                                                 return !wp->py_cancel;
                                             },
                                             error);
                wp->py_ok = ok;
                wp->py_error = error;
                wp->py_finished = true;
            });
        }
        if (!w.py_error.empty()) ImGui::TextColored(kRed, "%s", w.py_error.c_str());
    }
    ImGui::EndChild();
    ImGui::Spacing();
    if (ImGui::Button("Zurück")) w.step = WizardStep::Welcome;
}

void update_python(Wizard& w) {
    if (!w.py_thread.joinable() || !w.py_finished) return;
    w.py_thread.join();
    if (!w.py_ok) return;  // Fehlermeldung steht in py_error
    w.python = find_python(w.ctx.root);
    start_tools_check(w);
}

void page_tools(Wizard& w, ImFont* title) {
    page_header(title, "Werkzeuge", 2);
    if (w.python.empty()) {
        page_python(w);
        return;
    }
    if (w.tools_proc) {
        ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), ImVec2(-1, 0), "Werkzeuge werden geprüft...");
        return;
    }
    bool blocked = false;
    int id = 0;
    for (const auto& m : w.missing) {
        ImGui::PushID(id++);
        ImGui::BeginChild("tool", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::TextColored(m.blocking ? kRed : kYellow, "%s %s", m.blocking ? "Fehlt:" : "Hinweis:",
                           m.name.c_str());
        if (m.id == "toolchain") {
            ImGui::TextWrapped("Quelle: %s · %s · Prüfsumme SHA-256 %s", host_of(m.url).c_str(),
                               size_text(m.size).c_str(), m.sha256.c_str());
            if (w.fetch_proc) {
                const bool unpacking = w.fetch_total > 0 && w.fetch_done >= w.fetch_total;
                ImGui::ProgressBar(unpacking ? -1.0f * (float)ImGui::GetTime()
                                             : w.fetch_total ? (float)w.fetch_done / w.fetch_total : 0.0f,
                                   ImVec2(-1, 0), unpacking ? "Entpacken..." : "Herunterladen...");
            } else {
                const std::string label = "Herunterladen (" + size_text(m.size) + ")";
                if (ImGui::Button(label.c_str())) {
                    w.fetch_error.clear();
                    w.fetch_done = w.fetch_total = 0;
                    w.fetch_proc = std::make_unique<SetupProcess>();
                    if (!w.fetch_proc->start(fetch_toolchain_cmd(w.python, w.ctx.root), w.ctx.root, "", false)) {
                        w.fetch_error = w.fetch_proc->error();
                        w.fetch_proc.reset();
                    }
                }
                if (!w.fetch_error.empty()) ImGui::TextColored(kRed, "%s", w.fetch_error.c_str());
            }
        } else {
            ImGui::TextWrapped("%s", m.hint.c_str());
            if (m.blocking) {
                ImGui::SameLine();
                copy_button(m.hint, id);
            } else if (!m.url.empty()) {
                ImGui::TextDisabled("Wird beim Bauen geladen: %s (%s)", host_of(m.url).c_str(),
                                    size_text(m.size).c_str());
            }
        }
        ImGui::EndChild();
        ImGui::PopID();
        blocked = blocked || m.blocking;
    }
    if (!w.tools_checked) {
        ImGui::TextColored(kRed, "Die Werkzeugprüfung ließ sich nicht starten.");
        blocked = true;
    } else if (!w.tools_error.empty()) {
        ImGui::TextColored(kRed, "Werkzeugprüfung fehlgeschlagen (Exit %d):", w.tools_code);
        ImGui::TextWrapped("%s", w.tools_error.c_str());
        blocked = true;
    } else if (w.missing.empty() || (!blocked && w.tools_code == 0)) {
        ImGui::TextColored(kGreen, "Alle Werkzeuge sind da.");
    } else if (blocked && !kWindows) {
        ImGui::TextWrapped("Bitte die fehlenden Pakete in einem Terminal installieren und dann erneut prüfen.");
    }
    const RootCheck& rc = w.root_check;
    if (!rc.writable) ImGui::TextColored(kRed, "In diesen Ordner darf nicht geschrieben werden. Bitte die "
                                               "Collection in einen eigenen Ordner entpacken (nicht Programme).");
    if (rc.too_long)
        ImGui::TextColored(kRed, "Der Ordnerpfad ist zu lang (höchstens %d Zeichen). Bitte in einen kurzen "
                                 "Ordner wie C:\\Spiele\\ITF entpacken.", kMaxRootLenWindows);
    if (rc.non_ascii)
        ImGui::TextColored(kRed, "Der Ordnerpfad enthält Umlaute oder Sonderzeichen; damit kann psxrecomp nicht "
                                 "bauen. Bitte in einen Ordner nur mit A-Z, 0-9 und Leerzeichen entpacken.");
    if (rc.low_space)
        ImGui::TextColored(kRed, "Zu wenig Platz: %.1f GB nötig, %.1f GB frei.", rc.need_bytes / 1e9,
                           rc.free_bytes / 1e9);
    ImGui::Spacing();
    if (ImGui::Button("Zurück")) w.step = WizardStep::Welcome;
    ImGui::SameLine();
    ImGui::BeginDisabled((bool)w.fetch_proc);
    if (ImGui::Button("Erneut prüfen")) start_tools_check(w);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(blocked || w.tools_code != 0 || !rc.ok() || w.fetch_proc);
    if (ImGui::Button("Weiter")) wizard_goto(w, WizardStep::Discs);
    ImGui::EndDisabled();
}

const char* phase_label(const std::string& p) {
    if (p == "generate") return "Code wird aus der Disc erzeugt";
    if (p == "configure") return "Build wird vorbereitet";
    if (p == "build") return "Kompilieren";
    if (p == "install") return "Installieren";
    if (p == "done") return "Fertig";
    return p.empty() ? "Wartet" : p.c_str();
}

void page_build(Wizard& w, ImFont* title) {
    page_header(title, "Bauen", 4);
    for (int i = 0; i < kGameCount; i++) {
        if (!disc_used(w.discs[i])) continue;
        const WizardGameProgress& p = w.progress[i];
        ImGui::Text("%s", kGames[i].title);
        char overlay[96];
        float frac;
        if (p.phase == "build" && p.total > 0) {
            std::snprintf(overlay, sizeof(overlay), "%s %d/%d", phase_label(p.phase), p.done, p.total);
            frac = (float)p.done / p.total;
        } else {
            std::snprintf(overlay, sizeof(overlay), "%s", phase_label(p.phase));
            const bool active = w.build_proc && !p.phase.empty() && p.phase != "done";
            frac = p.phase == "done" ? 1.0f : active ? -1.0f * (float)ImGui::GetTime() : 0.0f;
        }
        ImGui::ProgressBar(frac, ImVec2(-1, 0), overlay);
    }
    if (w.build_finished && w.build_code != 0) {
        ImGui::TextColored(kRed, "%s", w.build_cancelled ? "Abgebrochen. Beim nächsten Mal geht es dort weiter."
                                                         : "Das Bauen ist fehlgeschlagen.");
        if (!w.build_error.empty()) ImGui::TextWrapped("%s", w.build_error.c_str());
        ImGui::TextDisabled("Log: %s/play/setup.log", w.ctx.root.c_str());
        if (ImGui::Button("Log-Ordner öffnen")) SDL_OpenURL(("file://" + w.ctx.root + "/play").c_str());
        ImGui::SameLine();
        if (ImGui::Button("Zurück")) w.step = WizardStep::Discs;
        ImGui::SameLine();
        if (ImGui::Button("Erneut versuchen")) start_build(w);
    } else if (w.build_proc) {
        if (ImGui::Button("Abbrechen")) {
            w.build_cancelled = true;
            w.build_proc->stop();
        }
    }
    ImGui::SameLine();
    ImGui::Checkbox("Details anzeigen", &w.show_log);
    if (w.show_log) {
        ImGui::BeginChild("log", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
        for (const auto& line : w.log) ImGui::TextUnformatted(line.c_str());
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4) ImGui::SetScrollHereY(1.0f);
        ImGui::EndChild();
    }
}

bool page_done(Wizard& w, ImFont* title) {
    page_header(title, "Fertig", 5);
    ImGui::TextWrapped("Die Spiele sind gebaut und installiert unter %s/play/games. Spielstände und "
                       "Einstellungen liegen ebenfalls dort; zum Mitnehmen den ganzen Ordner kopieren.",
                       w.ctx.root.c_str());
    ImGui::Spacing();
    if (ImGui::Button(kWindows ? "Verknüpfung auf dem Desktop" : "Verknüpfung im Startmenü anlegen"))
        w.shortcut_message = create_shortcut(w.ctx.exe_path) ? "Verknüpfung angelegt."
                                                             : "Verknüpfung ließ sich nicht anlegen.";
    if (!w.shortcut_message.empty()) {
        ImGui::SameLine();
        ImGui::TextUnformatted(w.shortcut_message.c_str());
    }
    ImGui::Spacing();
    return ImGui::Button("Zu den Spielen");
}

void apply_pick(Wizard& w) {
    int target;
    std::string path;
    {
        std::lock_guard<std::mutex> lock(w.pick_mutex);
        if (!w.pick_ready) return;
        target = w.pick_target;
        path = w.picked;
        w.pick_target = -1;
        w.pick_ready = false;
    }
    if (target >= 0 && target < kGameCount) {
        set_disc(w, target, path);
    } else if (target == kPickBios) {
        w.bios = path;
    } else if (target == kPickMigrate) {
        w.message = migrate_install(path, w.ctx.root).message;
    }
}

}  // namespace

void wizard_open(Wizard& w, const WizardContext& ctx, bool rebuild) {
    wizard_shutdown(w);
    w.ctx = ctx;
    w.open = true;
    w.step = WizardStep::Welcome;
    w.message.clear();
    w.shortcut_message.clear();
    w.python = ctx.root.empty() ? std::vector<std::string>{} : find_python(ctx.root);
    for (int i = 0; i < kGameCount; i++) {
        const std::string cfg = rebuild ? read_disc_cfg(ctx.root + "/play/games/" + kGames[i].id) : "";
        set_disc(w, i, cfg);
    }
    w.build_finished = false;
    w.build_code = -1;
    if (rebuild) wizard_goto(w, WizardStep::Tools);
}

void wizard_goto(Wizard& w, WizardStep step) {
    static const char* const names[] = {"Willkommen", "Werkzeuge", "Discs", "Bauen", "Fertig"};
    if (step == WizardStep::Build) {
        for (const auto& d : w.discs) {
            if (d.proc) {  // erst die Disc-Prüfung abwarten (wizard_draw holt es nach)
                w.pending_step = (int)step;
                w.step = WizardStep::Discs;
                return;
            }
        }
    }
    w.pending_step = -1;
    w.step = step;
    SDL_Log("Assistent: Seite %s", names[(int)step]);
    if (step == WizardStep::Tools) start_tools_check(w);
    if (step == WizardStep::Discs) {
        // Ohne Python scheiterte die Prüfung beim Öffnen; jetzt nachholen.
        for (int i = 0; i < kGameCount; i++)
            if (w.discs[i].status == DiscStatus::CheckFailed && !w.discs[i].path.empty())
                set_disc(w, i, w.discs[i].path);
        update_root_check(w);
    }
    if (step == WizardStep::Build) start_build(w);
}

bool wizard_busy(const Wizard& w) {
    for (const auto& d : w.discs)
        if (d.proc) return true;
    return w.tools_proc || w.fetch_proc || w.build_proc || w.py_thread.joinable();
}

void wizard_shutdown(Wizard& w) {
    for (auto& d : w.discs) d.proc.reset();  // Destruktor beendet hart (kurze Prüfläufe)
    w.tools_proc.reset();
    if (w.py_thread.joinable()) {
        w.py_cancel = true;  // fetch_python räumt .part und .tools/download auf
        w.py_thread.join();
    }
    if (w.fetch_proc) {
        w.fetch_proc->stop();
        w.fetch_proc->wait();
        w.fetch_proc.reset();
    }
    if (w.build_proc) {
        w.build_proc->stop();  // build_all räumt seinen Prozessbaum selbst auf
        w.build_proc->wait();
        w.build_proc.reset();
    }
}

bool wizard_draw(Wizard& w, ImFont* title) {
    apply_pick(w);
    update_discs(w);
    if (w.pending_step >= 0) wizard_goto(w, (WizardStep)w.pending_step);
    update_python(w);
    update_tools(w);
    update_build(w);
    if (w.build_proc) w.build_proc->tick();
    if (w.fetch_proc) w.fetch_proc->tick();
    switch (w.step) {
    case WizardStep::Welcome: page_welcome(w, title); break;
    case WizardStep::Discs: page_discs(w, title); break;
    case WizardStep::Tools: page_tools(w, title); break;
    case WizardStep::Build: page_build(w, title); break;
    case WizardStep::Done:
        if (page_done(w, title)) {
            w.open = false;
            return true;
        }
        break;
    }
    return false;
}
