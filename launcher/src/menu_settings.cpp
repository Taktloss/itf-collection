// menu_settings.cpp – siehe menu_settings.h.
#include "menu_settings.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) a++;
    while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> out;
    for (size_t p = 0; p < text.size();) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        out.push_back(text.substr(p, e - p));
        p = e + 1;
    }
    return out;
}

// Abschnittsname einer Kopfzeile, sonst "".
std::string head_of(const std::string& line) {
    const std::string t = trim(line);
    return t.size() > 2 && t.front() == '[' && t.back() == ']' && t[1] != '[' ? trim(t.substr(1, t.size() - 2)) : "";
}

bool split_line(const std::string& line, std::string* key, std::string* value) {
    const std::string t = trim(line);
    const size_t eq = t.find('=');
    if (t.empty() || t[0] == '#' || t[0] == ';' || eq == std::string::npos) return false;
    *key = trim(t.substr(0, eq));
    std::string v = trim(t.substr(eq + 1));
    if (!v.empty() && v[0] == '"') {
        const size_t end = v.find('"', 1);
        if (end != std::string::npos) v.erase(end + 1);
    } else {
        v = trim(v.substr(0, v.find('#')));
    }
    *value = v;
    return true;
}

std::string player_section(int player) { return "player" + std::to_string(player + 1); }

// Das digitale Pad folgt in den Vorgaben auch dem linken Stick.
std::string stick_twin(const std::string& action) {
    for (const char* d : {"up", "down", "left", "right"})
        if (action == d) return "ls_" + action;
    return "";
}

}  // namespace

std::string ini_get(const std::string& text, const std::string& section, const std::string& key) {
    std::string cur, k, v;
    for (const auto& line : split_lines(text)) {
        const std::string h = head_of(line);
        if (!h.empty()) cur = h;
        else if (cur == section && split_line(line, &k, &v) && k == key) return v;
    }
    return "";
}

std::string ini_set(const std::string& text, const std::string& section, const std::string& key,
                    const std::string& value) {
    auto lines = split_lines(text);
    std::string cur, k, v;
    int last = -1;  // letzte gefüllte Zeile des Abschnitts
    bool done = false;
    for (int i = 0; i < (int)lines.size() && !done; i++) {
        const std::string h = head_of(lines[i]);
        if (!h.empty()) cur = h;
        if (cur != section) continue;
        if (!trim(lines[i]).empty()) last = i;
        if (h.empty() && split_line(lines[i], &k, &v) && k == key) {
            lines[i] = lines[i].substr(0, lines[i].find('=') + 1) + " " + value;
            done = true;
        }
    }
    if (!done && last >= 0) {
        lines.insert(lines.begin() + last + 1, key + " = " + value);
    } else if (!done) {
        if (!lines.empty() && !trim(lines.back()).empty()) lines.push_back("");
        lines.push_back("[" + section + "]");
        lines.push_back(key + " = " + value);
    }
    std::string out;
    for (const auto& l : lines) out += l + "\n";
    return out;
}

const std::vector<Setting>& picture_settings() {
    static const std::vector<SettingOption> on_off = {{"false", "Aus"}, {"true", "An"}};
    static const std::vector<Setting> list = {
        {"fullscreen", "video", "fullscreen", "Anzeige", "So startet das Spiel. Im Spiel wechselt das Spielmenü (F10).",
         {{"0", "Fenster"}, {"1", "Vollbild"}}, 0, ""},
        {"vsync", "video", "vsync", "VSync", "Verhindert Risse im Bild.", {{"\"off\"", "Aus"}, {"\"on\"", "An"}}, 1, ""},
        {"resolution", "video", "internal_resolution", "Auflösung",
         "Zeichnet die 3D-Szene feiner als die PlayStation. Höher braucht eine stärkere Grafikkarte.",
         {{"\"1x\"", "Original"}, {"\"2x\"", "2-fach"}, {"\"3x\"", "3-fach"}, {"\"4x\"", "4-fach"},
          {"\"6x\"", "6-fach"}, {"\"8x\"", "8-fach"}, {"\"display\"", "Wie Bildschirm"}}, 3, ""},
        {"aa", "video", "antialiasing_mode", "Kantenglättung", "Glättet Treppenstufen an Kanten.",
         {{"\"off\"", "Aus"}, {"\"fxaa\"", "An"}, {"\"fxaa_hq\"", "Hoch"}}, 0, ""},
        {"steady", "video", "geometry_correction", "Ruhige 3D-Grafik",
         "Gegen das typische Zittern und die verzerrten Texturen der PlayStation.", on_off, 0, "perspective_texturing"},
        {"sharpen", "video", "post_shader", "Nachschärfen", "FSR 1 rechnet das Bild auf die Fenstergröße hoch und schärft es.",
         {{"\"\"", "Aus"}, {"\"builtin:sharpen\"", "Schärfen"}, {"\"builtin:fsr\"", "FSR 1"}}, 0, ""},
        {"screen", "video", "crt_filter", "Fernseher", "Ahmt einen alten Röhrenfernseher nach.",
         {{"\"raw\"", "Modern"}, {"\"crt\"", "Röhre"}, {"\"composite\"", "Röhre mit Antennenkabel"}, {"\"trinitron\"", "Trinitron"}}, 0, ""},
        {"scanlines", "video", "scanlines", "Bildzeilen", "Dunkle Zeilen wie auf der Röhre.", on_off, 0, ""},
    };
    return list;
}

const Setting& mash_setting() {
    static const Setting s = {"mash", "controller", "pulse_stretch", "Hilfe beim Hämmern",
        "Hält jeden Tastendruck mindestens so viele Bilder lang. So geht bei schnellem Hämmern keiner verloren. Empfohlen: 2.",
        {{"0", "Aus (Original)"}, {"1", "1 Bild"}, {"2", "2 Bilder"}, {"3", "3 Bilder"}, {"4", "4 Bilder"}}, 0, ""};
    return s;
}

Setting device_setting(int player, const std::vector<PadInfo>& pads, const std::string& settings) {
    const std::string n = std::to_string(player + 1);
    Setting s;
    s.id = "device" + std::to_string(player);
    s.section = "controller";
    s.key = "p" + n + "_device";
    s.label = "Spieler " + n;
    s.help = player == 0 ? "Automatisch nimmt das erste angeschlossene Gamepad, sonst die Tastatur."
           : player == 1 ? "Zwei Spieler passen auch an eine Tastatur (Seite TASTEN)."
                         : "Drei bis fünf Spieler gehen nur in Track & Field 1. Teil 2 kennt zwei.";
    if (player == 0) s.options.push_back({"\"auto\"", "Automatisch"});
    if (player < 2) s.options.push_back({"\"keyboard\"", "Tastatur"});
    for (const auto& p : pads) s.options.push_back({"\"" + p.guid + "\"", p.name});
    if (player > 0) s.options.push_back({"\"none\"", "Aus"});
    s.fallback = player == 0 ? 0 : (int)s.options.size() - 1;
    const std::string cur = ini_get(settings, s.section, s.key);
    const bool known = std::any_of(s.options.begin(), s.options.end(), [&](const SettingOption& o) { return o.value == cur; });
    if (cur.size() > 2 && !known) s.options.push_back({cur, cur == "\"keyboard\"" ? "Tastatur" : "Gamepad (nicht verbunden)"});
    return s;
}

int setting_index(const Setting& s, const std::string& settings) {
    const std::string cur = ini_get(settings, s.section, s.key);
    if (cur.empty()) return s.fallback;
    for (int i = 0; i < (int)s.options.size(); i++)
        if (s.options[i].value == cur) return i;
    return -1;
}

std::string setting_label(const Setting& s, const std::string& settings) {
    const int i = setting_index(s, settings);
    return i < 0 ? "Eigene" : s.options[i].label;
}

std::string setting_step(const Setting& s, const std::string& settings, int dir) {
    const int n = (int)s.options.size(), cur = setting_index(s, settings);
    const int next = cur < 0 ? (dir > 0 ? 0 : n - 1) : (cur + dir + n) % n;
    std::string out = ini_set(settings, s.section, s.key, s.options[next].value);
    if (!s.twin_key.empty()) out = ini_set(out, s.section, s.twin_key, s.options[next].value);
    return out;
}

int volume_get(const std::string& settings) {
    const std::string v = ini_get(settings, "audio", "volume");
    return v.empty() ? 100 : std::clamp(std::atoi(v.c_str()), 0, 100);
}

std::string volume_set(const std::string& settings, int volume) {
    return ini_set(settings, "audio", "volume", std::to_string(std::clamp(volume, 0, 100)));
}

const std::vector<KeyAction>& key_actions() {
    static const std::vector<KeyAction> list = {
        {"square", "Viereck (hämmern)"}, {"circle", "Kreis (hämmern)"}, {"cross", "Kreuz"}, {"triangle", "Dreieck"},
        {"up", "Hoch"}, {"down", "Runter"}, {"left", "Links"}, {"right", "Rechts"},
        {"l1", "L1"}, {"r1", "R1"}, {"start", "Start"}, {"select", "Select"}};
    return list;
}

std::string key_name(const std::string& keybinds, int player, const std::string& action) {
    const std::string v = ini_get(keybinds, player_section(player), action);
    return v.empty() ? "None" : v;
}

std::string key_assign(const std::string& keybinds, int player, const std::string& action, const std::string& name) {
    std::string out = keybinds;
    if (name != "None") {
        std::string cur, k, v;
        std::vector<std::pair<std::string, std::string>> taken;
        for (const auto& line : split_lines(keybinds)) {
            const std::string h = head_of(line);
            if (!h.empty()) cur = h;
            else if (cur.rfind("player", 0) == 0 && split_line(line, &k, &v) && v == name) taken.push_back({cur, k});
        }
        for (const auto& t : taken) out = ini_set(out, t.first, t.second, "None");
    }
    out = ini_set(out, player_section(player), action, name);
    const std::string twin = stick_twin(action);
    if (!twin.empty()) out = ini_set(out, player_section(player), twin, name);
    return out;
}

bool key_reserved(const std::string& name) {
    if (name.empty() || name.find(',') != std::string::npos || name.find('#') != std::string::npos ||
        name.find('=') != std::string::npos || name.find(';') != std::string::npos) return true;
    for (const char* r : {"Escape", "Tab", "F", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "Keypad +", "Keypad -"})
        if (name == r) return true;
    return false;
}
