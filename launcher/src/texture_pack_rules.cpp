// texture_pack_rules.cpp – siehe texture_pack_rules.h.
#include "texture_pack_rules.h"

#include <utility>
#include <cctype>

namespace {

const char* kPackage = "psx.enhancement.hd-textures";

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool ends_with(const std::string& s, const char* suffix) {
    const std::string t(suffix);
    return s.size() >= t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0;
}

bool is_image(const std::string& name) {
    const std::string n = lower(name);
    return ends_with(n, ".png") || ends_with(n, ".jpg") || ends_with(n, ".jpeg") ||
           ends_with(n, ".webp");
}

bool is_config(const std::string& name) { return lower(name) == "config.yaml"; }

std::string join(const std::vector<std::string>& seg, size_t from, size_t to) {
    std::string s;
    for (size_t i = from; i < to; i++) {
        if (!s.empty()) s += '/';
        s += seg[i];
    }
    return s;
}

struct Entry {
    std::string source;
    std::vector<std::string> seg;
};

}  // namespace

bool texture_pack_plan(const std::vector<std::string>& paths, std::vector<PackCopy>& copies,
                       std::string& error) {
    copies.clear();
    std::vector<Entry> files;
    for (const auto& path : paths) {
        std::string p = path;
        for (char& c : p)
            if (c == '\\') c = '/';
        if (p.empty() || p.back() == '/') continue;  // Ordner-Eintrag
        if (p[0] == '/' || (p.size() >= 2 && p[1] == ':')) {
            error = "Unzulässiger Pfad im Paket: " + path;
            return false;
        }
        Entry e{path, {}};
        size_t start = 0;
        while (start <= p.size()) {
            const size_t end = p.find('/', start);
            const std::string part = p.substr(start, end == std::string::npos ? std::string::npos
                                                                               : end - start);
            // ".." und Laufwerksangaben („C:“) mitten im Pfad: unter Windows
            // würde das Zusammensetzen den Paketordner verlassen.
            if (part == ".." || part.find(':') != std::string::npos) {
                error = "Unzulässiger Pfad im Paket: " + path;
                return false;
            }
            if (!part.empty() && part != ".") e.seg.push_back(part);
            if (end == std::string::npos) break;
            start = end + 1;
        }
        if (e.seg.empty()) continue;
        if (e.seg[0] == "__MACOSX" || e.seg.back().rfind("._", 0) == 0) continue;
        files.push_back(std::move(e));
    }

    // Flachster Ordner "replacements" (Groß-/Kleinschreibung egal).
    size_t best = std::string::npos;
    std::vector<std::string> prefix;
    for (const auto& f : files) {
        for (size_t i = 0; i + 1 < f.seg.size() && i < best; i++) {
            if (lower(f.seg[i]) == "replacements") {
                best = i;
                prefix.assign(f.seg.begin(), f.seg.begin() + (long)i);
                break;
            }
        }
    }

    size_t images = 0;
    if (best != std::string::npos) {
        for (const auto& f : files) {
            bool same_prefix = f.seg.size() > best;
            for (size_t i = 0; same_prefix && i < best; i++) same_prefix = f.seg[i] == prefix[i];
            if (!same_prefix) continue;
            if (f.seg.size() > best + 1 && lower(f.seg[best]) == "replacements" &&
                is_image(f.seg.back())) {
                copies.push_back({f.source, "replacements/" + join(f.seg, best + 1, f.seg.size())});
                images++;
            } else if (f.seg.size() == best + 1 && is_config(f.seg.back())) {
                copies.push_back({f.source, "config.yaml"});
            }
        }
    } else {
        // Ein gemeinsamer oberster Ordner (z. B. SLES-02448/) fällt weg.
        size_t skip = 0;
        if (!files.empty() && files[0].seg.size() > 1) {
            skip = 1;
            for (const auto& f : files)
                if (f.seg.size() < 2 || f.seg[0] != files[0].seg[0]) skip = 0;
        }
        for (const auto& f : files) {
            if (lower(f.seg[skip]) == "dumps" && f.seg.size() > skip + 1) continue;
            if (is_image(f.seg.back())) {
                copies.push_back({f.source, "replacements/" + join(f.seg, skip, f.seg.size())});
                images++;
            } else if (f.seg.size() == skip + 1 && is_config(f.seg.back())) {
                copies.push_back({f.source, "config.yaml"});
            }
        }
    }
    if (images == 0) {
        copies.clear();
        error = "Das Paket enthält keine Bilder (png, jpg, webp).";
        return false;
    }
    return true;
}

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) a++;
    while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

// Wert von `key = "..."` in einer Zeile, sonst leer.
std::string value_of(const std::string& line, const char* key) {
    const std::string t = trim(line);
    const std::string k(key);
    if (t.compare(0, k.size(), k) != 0) return {};
    const std::string rest = trim(t.substr(k.size()));
    if (rest.empty() || rest[0] != '=') return {};
    return trim(rest.substr(1));
}

// Ersetzt alle Sätze eines Pakets und hängt bei enabled einen frischen an.
std::string mod_state_set(const std::string& state_text, const std::string& package, const std::string& feature,
                          const std::vector<std::pair<std::string, std::string>>& values, bool enabled,
                          const std::string& version) {
    const bool crlf = state_text.find("\r\n") != std::string::npos;
    const std::string nl = crlf ? "\r\n" : "\n";

    // Zeilen samt Zeilenende.
    std::vector<std::string> lines;
    for (size_t pos = 0; pos < state_text.size();) {
        size_t end = state_text.find('\n', pos);
        end = end == std::string::npos ? state_text.size() : end + 1;
        lines.push_back(state_text.substr(pos, end - pos));
        pos = end;
    }

    // Blöcke: Vorspann, dann je Kopfzeile. [package.x]/[feature.x] gehören
    // zum vorigen [[package]]/[[feature]].
    struct Block { std::string kind, text; bool drop = false; };
    std::vector<Block> blocks(1);
    const std::string quoted = "\"" + package + "\"";
    for (const auto& line : lines) {
        const std::string t = trim(line);
        if (!t.empty() && t[0] == '[') {
            const bool sub = (t.rfind("[package.", 0) == 0 && blocks.back().kind == "package") ||
                             (t.rfind("[feature.", 0) == 0 && blocks.back().kind == "feature");
            if (!sub) {
                Block b;
                b.kind = t == "[[package]]" ? "package" : t == "[[feature]]" ? "feature" : "other";
                blocks.push_back(b);
            }
        } else if (blocks.back().kind == "package" && value_of(line, "id") == quoted) {
            blocks.back().drop = true;
        } else if (blocks.back().kind == "feature" && value_of(line, "package_id") == quoted) {
            blocks.back().drop = true;
        }
        blocks.back().text += line;
    }

    std::string out;
    for (const auto& b : blocks)
        if (!b.drop) out += b.text;
    // Leerzeilen am Ende weg, damit wiederholtes Umschalten nichts anhäuft.
    while (!out.empty()) {
        const size_t last = out.find_last_not_of("\r\n");
        if (last == std::string::npos) { out.clear(); break; }
        out.erase(last + 1);
        out += nl;
        break;
    }
    if (trim(out).empty()) out = "format_version = 2" + nl;

    if (enabled) {
        out += nl + "[[package]]" + nl + "id = " + quoted + nl;
        if (!version.empty()) out += "version = \"" + version + "\"" + nl;
        out += nl + "[[feature]]" + nl + "package_id = " + quoted + nl + "id = \"" + feature + "\"" +
               nl + "enabled = true" + nl + "[feature.values]" + nl;
        for (const auto& v : values) out += v.first + " = \"" + v.second + "\"" + nl;
    }
    return out;
}

constexpr const char* kWidescreen = "itf.enhancement.widescreen";

}  // namespace

std::string mod_state_set_hd_textures(const std::string& state_text, bool enabled, const std::string& version) {
    return mod_state_set(state_text, kPackage, "hd-textures", {{"dump", "false"}, {"replacements", "true"}}, enabled,
                         version);
}

std::string mod_state_set_widescreen(const std::string& state_text, const std::string& aspect,
                                     const std::string& version) {
    return mod_state_set(state_text, kWidescreen, "widescreen", {{"aspect", aspect}}, !aspect.empty(), version);
}

std::string mod_state_widescreen(const std::string& state_text) {
    std::string aspect;
    bool feature = false, ours = false, on = false;
    auto unquote = [](std::string v) {
        return v.size() >= 2 && v.front() == '"' && v.back() == '"' ? v.substr(1, v.size() - 2) : v;
    };
    for (size_t pos = 0; pos < state_text.size();) {
        size_t end = state_text.find('\n', pos);
        if (end == std::string::npos) end = state_text.size();
        const std::string line = state_text.substr(pos, end - pos), t = trim(line);
        pos = end + 1;
        if (!t.empty() && t[0] == '[') {
            if (feature && t.rfind("[feature.", 0) == 0) continue;
            if (ours && on) break;
            feature = t == "[[feature]]";
            ours = on = false;
            aspect.clear();
        } else if (feature) {
            if (unquote(value_of(line, "package_id")) == kWidescreen) ours = true;
            if (value_of(line, "enabled") == "true") on = true;
            if (const std::string v = value_of(line, "aspect"); !v.empty()) aspect = unquote(v);
        }
    }
    if (!ours || !on) return "";
    return aspect.empty() ? "16:9" : aspect;
}
