// shared_settings.cpp – siehe shared_settings.h.
#include "shared_settings.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

// Abschnitte, die ganz gemeinsam sind.
const char* const kWholeSections[] = {"video", "audio", "hotkeys"};
// [controller] ist gemeinsam bis auf diese Schlüssel: ITF 2 braucht
// multitap = false (docs/NOTES.md, Phase 7), der Pad-Modus ist pro Spiel
// wählbar (docs/DECISIONS.md).
const char* const kGameControllerKeys[] = {
    "multitap", "multitap_analog", "multitap_port",
    "p1_mode", "p2_mode", "p3_mode", "p4_mode", "p5_mode"};
// Ganze Dateien, die gemeinsam sind.
const char* const kWholeFiles[] = {"input.ini", "keybinds.ini"};

struct Section {
    std::string name;                // "" = Zeilen vor dem ersten Abschnitt
    std::vector<std::string> lines;  // ohne die Kopfzeile
};

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) a++;
    while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

std::vector<Section> parse(const std::string& text) {
    std::vector<Section> out(1);
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string t = trim(line);
        if (t.size() > 2 && t.front() == '[' && t.back() == ']' && t[1] != '[') {
            out.push_back({lower(trim(t.substr(1, t.size() - 2))), {}});
            continue;
        }
        out.back().lines.push_back(line);
    }
    return out;
}

// Schlüssel einer Zeile "key = wert", sonst "".
std::string key_of(const std::string& line) {
    const std::string t = trim(line);
    if (t.empty() || t[0] == '#') return "";
    const size_t eq = t.find('=');
    return eq == std::string::npos ? "" : lower(trim(t.substr(0, eq)));
}

bool is_whole(const std::string& name) {
    for (const char* s : kWholeSections)
        if (name == s) return true;
    return false;
}

bool is_game_controller_key(const std::string& key) {
    for (const char* k : kGameControllerKeys)
        if (key == k) return true;
    return false;
}

// Zeilen eines Abschnitts ohne Leerzeilen am Ende.
std::vector<std::string> body(const Section& s) {
    std::vector<std::string> l = s.lines;
    while (!l.empty() && trim(l.back()).empty()) l.pop_back();
    return l;
}

std::string join(const std::vector<Section>& secs) {
    std::string out;
    for (const auto& s : secs) {
        const auto l = body(s);
        if (!s.name.empty()) {
            if (!out.empty()) out += "\n";
            out += "[" + s.name + "]\n";
        }
        for (const auto& line : l) out += line + "\n";
    }
    return out;
}

const Section* find(const std::vector<Section>& secs, const std::string& name) {
    for (const auto& s : secs)
        if (s.name == name) return &s;
    return nullptr;
}

bool read_file(const fs::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

// Erst in eine Nachbardatei schreiben, dann umbenennen: Ein Abbruch lässt
// nie eine halbe Einstellungsdatei zurück.
bool write_file(const fs::path& p, const std::string& text) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    const fs::path tmp = p.string() + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f || !(f << text)) return false;
    }
    fs::rename(tmp, p, ec);
    if (ec) {
        SDL_Log("itf-collection: %s nicht geschrieben: %s", p.string().c_str(),
                ec.message().c_str());
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

void copy_if_present(const fs::path& from, const fs::path& to) {
    std::string text;
    if (read_file(from, text)) write_file(to, text);
}

}  // namespace

std::string shared_settings_extract(const std::string& game_toml) {
    const auto game = parse(game_toml);
    std::vector<Section> out(1);
    // settings_format mitnehmen: Ein neu angelegtes settings.toml eines Spiels
    // braucht es, sonst liest die Runtime es als altes Format.
    for (const auto& line : game[0].lines)
        if (key_of(line) == "settings_format") out[0].lines.push_back(line);
    for (const auto& s : game) {
        if (is_whole(s.name)) {
            out.push_back({s.name, body(s)});
        } else if (s.name == "controller") {
            Section c{"controller", {}};
            for (const auto& line : s.lines) {
                const std::string k = key_of(line);
                if (!k.empty() && !is_game_controller_key(k)) c.lines.push_back(line);
            }
            if (!c.lines.empty()) out.push_back(c);
        }
    }
    return join(out);
}

std::string shared_settings_merge(const std::string& game_toml,
                                  const std::string& shared_toml) {
    auto game = parse(game_toml);
    const auto shared = parse(shared_toml);

    if (trim(game_toml).empty()) game[0] = shared[0];  // neues settings.toml

    // Ganze Abschnitte: die gemeinsame Fassung gilt, auch wenn sie fehlt.
    std::vector<Section> out;
    for (const auto& s : game) {
        if (is_whole(s.name)) {
            if (const Section* sh = find(shared, s.name)) out.push_back(*sh);
        } else {
            out.push_back(s);
        }
    }
    for (const auto& sh : shared)
        if (is_whole(sh.name) && !find(out, sh.name)) out.push_back(sh);

    // [controller]: spieleigene Schlüssel bleiben, der Rest kommt gemeinsam.
    std::vector<std::string> shared_ctrl;
    if (const Section* sh = find(shared, "controller"))
        for (const auto& line : sh->lines)
            if (!key_of(line).empty() && !is_game_controller_key(key_of(line)))
                shared_ctrl.push_back(line);
    bool have_ctrl = false;
    for (auto& s : out) {
        if (s.name != "controller") continue;
        have_ctrl = true;
        std::vector<std::string> keep;
        for (const auto& line : s.lines) {
            const std::string k = key_of(line);
            if (k.empty() ? !trim(line).empty() : is_game_controller_key(k))
                keep.push_back(line);  // Kommentare und spieleigene Werte
        }
        s.lines = shared_ctrl;
        s.lines.insert(s.lines.end(), keep.begin(), keep.end());
    }
    if (!have_ctrl && !shared_ctrl.empty()) out.push_back({"controller", shared_ctrl});
    return join(out);
}

void shared_settings_apply(const std::string& config_dir, const std::string& game_dir) {
    const fs::path cfg(config_dir), dir(game_dir);
    std::string shared;
    if (!read_file(cfg / "settings.toml", shared)) {
        SDL_Log("itf-collection: noch keine gemeinsamen Einstellungen in %s", config_dir.c_str());
        return;
    }
    std::string game;
    read_file(dir / "settings.toml", game);  // fehlt beim ersten Start
    const std::string merged = shared_settings_merge(game, shared);
    if (merged != game) write_file(dir / "settings.toml", merged);
    for (const char* f : kWholeFiles) copy_if_present(cfg / f, dir / f);
    SDL_Log("itf-collection: gemeinsame Einstellungen übernommen");
}

void shared_settings_collect(const std::string& config_dir, const std::string& game_dir) {
    const fs::path cfg(config_dir), dir(game_dir);
    std::string game;
    if (read_file(dir / "settings.toml", game))
        write_file(cfg / "settings.toml", shared_settings_extract(game));
    for (const char* f : kWholeFiles) copy_if_present(dir / f, cfg / f);
}

std::string shared_settings_load(const std::string& config_dir, const std::string& game_dir) {
    std::string text;
    if (read_file(fs::path(config_dir) / "settings.toml", text)) return text;
    if (!game_dir.empty() && read_file(fs::path(game_dir) / "settings.toml", text))
        return shared_settings_extract(text);
    return "";
}

bool shared_settings_store(const std::string& config_dir, const std::string& text) {
    return write_file(fs::path(config_dir) / "settings.toml", text);
}

bool text_file_read(const std::string& path, std::string& text) { return read_file(fs::u8path(path), text); }

bool text_file_write(const std::string& path, const std::string& text) { return write_file(fs::u8path(path), text); }
