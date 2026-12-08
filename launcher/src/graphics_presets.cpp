// graphics_presets.cpp – siehe graphics_presets.h.
#include "graphics_presets.h"

#include <cctype>
#include <set>
#include <sstream>

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) a++;
    while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

// Zeile ohne Kommentar (ein '#' außerhalb von Anführungszeichen).
std::string strip_comment(const std::string& line) {
    bool quoted = false;
    for (size_t i = 0; i < line.size(); i++) {
        if (line[i] == '"') quoted = !quoted;
        else if (line[i] == '#' && !quoted) return line.substr(0, i);
    }
    return line;
}

std::vector<std::string> lines_of(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(line);
    }
    return out;
}

// "[name]" -> "name", sonst "" (auch für [[array]]).
std::string section_of(const std::string& line) {
    const std::string t = trim(strip_comment(line));
    if (t.size() > 2 && t.front() == '[' && t.back() == ']' && t[1] != '[')
        return trim(t.substr(1, t.size() - 2));
    return "";
}

bool split_kv(const std::string& line, std::string* key, std::string* value) {
    const std::string t = trim(strip_comment(line));
    const size_t eq = t.find('=');
    if (t.empty() || eq == std::string::npos) return false;
    *key = trim(t.substr(0, eq));
    *value = trim(t.substr(eq + 1));
    return !key->empty();
}

bool is_string(const std::string& v) {
    return v.size() >= 2 && v.front() == '"' && v.back() == '"' &&
           v.find('"', 1) == v.size() - 1;
}

// Vergleichsform eines Werts: Zeichenkette ohne Anführungszeichen.
std::string normal(const std::string& v) {
    return is_string(v) ? v.substr(1, v.size() - 2) : v;
}

}  // namespace

std::vector<LauncherPreset> graphics_presets_parse(const std::string& text, std::string* error) {
    std::vector<LauncherPreset> out;
    if (error) error->clear();
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        out.clear();
        return out;
    };
    std::vector<std::string> order;
    bool have_order = false;
    std::vector<LauncherPreset> tables;
    for (const auto& line : lines_of(text)) {
        const std::string sec = section_of(line);
        if (!sec.empty()) {
            tables.push_back({sec, "", {}});
            continue;
        }
        std::string k, v;
        if (!split_kv(line, &k, &v)) {
            if (!trim(strip_comment(line)).empty()) return fail("Zeile nicht lesbar: " + line);
            continue;
        }
        if (tables.empty()) {
            if (k != "order") return fail("unbekannter Schlüssel " + k);
            if (v.size() < 2 || v.front() != '[' || v.back() != ']')
                return fail("order ist keine Liste in einer Zeile");
            std::string item;
            std::istringstream items(v.substr(1, v.size() - 2));
            while (std::getline(items, item, ',')) {
                item = trim(item);
                if (item.empty()) continue;
                if (!is_string(item)) return fail("order enthält " + item);
                order.push_back(normal(item));
            }
            have_order = true;
            continue;
        }
        LauncherPreset& t = tables.back();
        if (k == "label") {
            if (!is_string(v)) return fail("[" + t.name + "] label ist keine Zeichenkette");
            t.label = normal(v);
        } else if (is_string(v) || v == "true" || v == "false") {
            t.values.emplace_back(k, v);
        } else {
            return fail("[" + t.name + "] " + k + " ist weder Zeichenkette noch true/false");
        }
    }
    if (!have_order) return fail("kein order");
    std::set<std::string> seen;
    for (const auto& name : order) {
        if (!seen.insert(name).second) return fail(name + " doppelt in order");
        const LauncherPreset* found = nullptr;
        for (const auto& t : tables)
            if (t.name == name) found = &t;
        if (!found) return fail("keine Tabelle [" + name + "]");
        if (found->label.empty()) return fail("[" + name + "] ohne label");
        if (found->values.empty()) return fail("[" + name + "] setzt nichts");
        out.push_back(*found);
    }
    return out;
}

int graphics_presets_match(const std::vector<LauncherPreset>& presets,
                           const std::string& settings_toml) {
    std::vector<std::pair<std::string, std::string>> video;
    bool in_video = false;
    for (const auto& line : lines_of(settings_toml)) {
        const std::string sec = section_of(line);
        if (!sec.empty()) { in_video = sec == "video"; continue; }
        std::string k, v;
        if (in_video && split_kv(line, &k, &v)) video.emplace_back(k, normal(v));
    }
    for (size_t i = 0; i < presets.size(); i++) {
        bool all = true;
        for (const auto& kv : presets[i].values) {
            bool hit = false;
            for (const auto& cur : video)
                if (cur.first == kv.first) hit = cur.second == normal(kv.second);
            if (!hit) { all = false; break; }
        }
        if (all) return (int)i;
    }
    return -1;
}

std::string graphics_presets_apply(const std::string& settings_toml, const LauncherPreset& preset) {
    std::vector<std::string> lines = lines_of(settings_toml);
    // [video] suchen: Kopfzeile und das Ende seines Inhalts (letzte nicht
    // leere Zeile vor dem nächsten Abschnitt).
    int head = -1, last = -1;
    for (int i = 0; i < (int)lines.size(); i++) {
        const std::string sec = section_of(lines[i]);
        if (!sec.empty()) {
            if (head >= 0) break;
            if (sec == "video") { head = i; last = i; }
            continue;
        }
        if (head >= 0 && !trim(lines[i]).empty()) last = i;
    }
    if (head < 0) {
        while (!lines.empty() && trim(lines.back()).empty()) lines.pop_back();
        if (!lines.empty()) lines.push_back("");
        lines.push_back("[video]");
        head = last = (int)lines.size() - 1;
    }
    for (const auto& kv : preset.values) {
        const std::string row = kv.first + " = " + kv.second;
        bool replaced = false;
        for (int i = head + 1; i <= last; i++) {
            std::string k, v;
            if (split_kv(lines[i], &k, &v) && k == kv.first) {
                lines[i] = row;
                replaced = true;
            }
        }
        if (!replaced) lines.insert(lines.begin() + ++last, row);
    }
    std::string out;
    for (const auto& l : lines) out += l + "\n";
    return out;
}
