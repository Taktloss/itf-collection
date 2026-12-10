// setup_logic.cpp – siehe setup_logic.h.
#include "setup_logic.h"

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace {

bool has_build_script(const fs::path& dir) {
    std::error_code ec;
    return !dir.empty() && fs::is_regular_file(dir / "tools" / "build_all.py", ec);
}

std::string clean(const fs::path& dir) {
    std::error_code ec;
    fs::path p = fs::weakly_canonical(dir, ec);
    if (ec) p = dir.lexically_normal();
    std::string s = p.generic_string();
    while (s.size() > 1 && s.back() == '/') s.pop_back();
    return s;
}

// Anzahl Zeichen (nicht Bytes) eines UTF-8-Texts.
size_t utf8_length(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) n++;
    return n;
}

}  // namespace

std::string find_project_root(const std::string& exe_dir, const std::string& override_dir) {
    if (!override_dir.empty()) return has_build_script(override_dir) ? clean(override_dir) : std::string();
    for (const fs::path& d : {fs::path(exe_dir), fs::path(exe_dir) / ".." / ".."})
        if (has_build_script(d)) return clean(d);
    return {};
}

std::vector<std::string> python_command(const std::string& root, bool windows,
                                        const std::string& path_env,
                                        const std::function<bool(const std::string&)>& exists) {
    if (windows) {
        // Unter Windows nur das eigene Python (setup_download.h): ein Python
        // aus dem PATH kann der Store-Platzhalter oder zu alt sein.
        const std::string bundled = root + "/.tools/python/python.exe";
        if (exists(bundled)) return {bundled};
        return {};
    }
    size_t start = 0;
    while (start <= path_env.size()) {
        size_t end = path_env.find(':', start);
        if (end == std::string::npos) end = path_env.size();
        std::string dir = path_env.substr(start, end - start);
        start = end + 1;
        if (dir.empty()) continue;
        while (!dir.empty() && dir.back() == '/') dir.pop_back();
        const std::string cand = dir + "/python3";
        if (exists(cand)) return {cand};
    }
    return {};
}

bool path_is_file(const std::string& path) {
    std::error_code ec;
    return fs::is_regular_file(fs::u8path(path), ec);
}

std::vector<std::string> find_python(const std::string& root) {
#ifdef _WIN32
    const bool windows = true;
#else
    const bool windows = false;
#endif
    const char* path = std::getenv("PATH");
    return python_command(root, windows, path ? path : "", path_is_file);
}

std::vector<std::string> verify_disc_cmd(const std::vector<std::string>& py, const std::string& root,
                                         const std::string& game_id, const std::string& disc,
                                         bool skip_hash) {
    const std::string proj = root + "/games/" + game_id;
    std::vector<std::string> c = py;
    c.insert(c.end(), {root + "/psxrecomp/psxrecomp_cli.py", "verify-disc", "--config", proj + "/game.toml",
                       "--project-root", proj, "--disc", disc, "--json-progress"});
    if (skip_hash) c.push_back("--skip-hash-check");
    return c;
}

std::vector<std::string> tools_check_cmd(const std::vector<std::string>& py, const std::string& root) {
    std::vector<std::string> c = py;
    c.insert(c.end(), {root + "/tools/itf_tools.py", "check"});
    return c;
}

std::vector<std::string> android_cmd(const std::vector<std::string>& py, const std::string& root,
                                     const std::vector<std::string>& args) {
    std::vector<std::string> c = py;
    c.push_back(root + "/tools/itf_android.py");
    c.insert(c.end(), args.begin(), args.end());
    return c;
}

bool android_games_ready(const std::string& root) {
    std::error_code ec;
    for (int i = 0; i < kGameCount; i++)
        if (fs::is_regular_file(fs::u8path(root) / "play" / "games" / kGames[i].id / "disc.cfg", ec)) return true;
    return false;
}

unsigned long long android_need_bytes(const std::string& root, const std::vector<std::string>& game_ids) {
    unsigned long long need = 300000000ULL;
    std::error_code ec;
    for (const auto& id : game_ids) {
        if (fs::is_directory(fs::u8path(root) / "games" / id / "build-release-android-arm64", ec)) continue;
        need += id == "itf2000" ? 1150000000ULL : 750000000ULL;
    }
    return need;
}

std::vector<std::string> fetch_toolchain_cmd(const std::vector<std::string>& py, const std::string& root) {
    std::vector<std::string> c = py;
    c.insert(c.end(), {root + "/tools/itf_tools.py", "fetch", "toolchain"});
    return c;
}

std::vector<std::string> build_cmd(const std::vector<std::string>& py, const std::string& root,
                                   const BuildRequest& r) {
    std::vector<std::string> c = py;
    c.push_back(root + "/tools/build_all.py");
    for (int i = 0; i < kGameCount; i++) {
        auto it = r.discs.find(kGames[i].id);
        if (it != r.discs.end() && !it->second.empty())
            c.insert(c.end(), {std::string("--") + kGames[i].id, it->second});
    }
    // Der Launcher liegt fertig im ZIP; ihn neu zu bauen bräuchte OpenGL-Entwicklerpakete.
    c.insert(c.end(), {"--install", root + "/play", "--no-launcher", "--json-progress", "--stop-on-stdin-eof"});
    if (r.jobs > 0) c.insert(c.end(), {"--jobs", std::to_string(r.jobs)});
    if (r.build_type == "dev") c.insert(c.end(), {"--build-type", "dev"});
    if (!r.bios.empty()) c.insert(c.end(), {"--bios", r.bios});
    if (r.skip_hash) c.push_back("--skip-hash-check");
    return c;
}

DiscStatus classify_disc(bool file_exists, int exit_this, bool verified_this, int exit_other) {
    if (!file_exists) return DiscStatus::Missing;
    if (exit_this == 0) return DiscStatus::Ok;
    (void)verified_this;
    if (exit_this != kExitVerify) return DiscStatus::CheckFailed;  // Absturz, Aufruffehler
    if (exit_other == 0) return DiscStatus::WrongGame;
    return DiscStatus::Unknown;
}

std::string disc_status_text(DiscStatus s, const CollectionGame& g, const CollectionGame* other) {
    switch (s) {
    case DiscStatus::Empty: return "";
    case DiscStatus::Checking: return "Wird geprüft...";
    case DiscStatus::Ok: return std::string(g.title) + " (" + g.serial + ") erkannt";
    case DiscStatus::Unknown: return "Unbekanntes Image: Prüfsumme passt nicht";
    case DiscStatus::WrongGame:
        return std::string("Falsches Spiel: das ist ") + (other ? other->title : "ein anderes Spiel");
    case DiscStatus::Missing: return "Datei nicht gefunden";
    case DiscStatus::Deferred: return "CHD-Abbild: wird beim Bauen geprüft";
    case DiscStatus::CheckFailed: return "Prüfung fehlgeschlagen";
    }
    return "";
}

RootCheck check_root(const std::string& root, bool windows, int games, bool toolchain_missing,
                     unsigned long long free_bytes, bool writable) {
    RootCheck c;
    c.writable = writable;
    c.too_long = windows && utf8_length(root) > (size_t)kMaxRootLenWindows;
    for (unsigned char ch : root)
        if (ch >= 0x80) c.non_ascii = true;
    c.need_bytes = (unsigned long long)games * kGiB + (toolchain_missing ? 12 * kGiB / 10 : 0);
    c.free_bytes = free_bytes;
    c.low_space = free_bytes < c.need_bytes;
    return c;
}

void probe_root(const std::string& root, unsigned long long* free_bytes, bool* writable) {
    std::error_code ec;
    const fs::space_info si = fs::space(fs::u8path(root), ec);
    *free_bytes = ec ? 0 : (unsigned long long)si.available;
    const fs::path test = fs::u8path(root) / ".itf-write-test";
    { std::ofstream f(test); *writable = f.good() && (f << "x").good(); }
    fs::remove(test, ec);
}

bool disc_check_deferred(const std::string& path) {
    if (path.size() < 4) return false;
    std::string ext = path.substr(path.size() - 4);
    for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
    return ext == ".chd";
}

bool tools_check_failed(int code, const std::vector<SetupEvent>& missing) {
    if (code == 0) return false;
    for (const auto& m : missing)
        if (m.blocking) return false;  // Exit ≠ 0 erklärt sich durch das fehlende Werkzeug
    return true;
}
