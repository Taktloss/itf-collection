// Test der Import-Regeln (src/texture_pack_rules.h). Dieselben Fälle prüft
// android/tests/TexturePackImportTest.java.
#include "texture_pack_rules.h"

#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FEHLER: %s\n", what); failures++; }
}

static std::vector<std::string> targets(const std::vector<std::string>& paths, bool* ok,
                                        std::string* error = nullptr) {
    std::vector<PackCopy> copies;
    std::string err;
    *ok = texture_pack_plan(paths, copies, err);
    if (error) *error = err;
    std::vector<std::string> t;
    for (const auto& c : copies) t.push_back(c.target);
    return t;
}

static size_t count(const std::string& s, const std::string& what) {
    size_t n = 0;
    for (size_t p = s.find(what); p != std::string::npos; p = s.find(what, p + 1)) n++;
    return n;
}

static const char* kWidescreen =
    "# Mod-Auswahl\n"
    "format_version = 2\n"
    "\n"
    "[[package]]\n"
    "id = \"itf.enhancement.widescreen\"\n"
    "version = \"1.0.0\"\n"
    "\n"
    "[[feature]]\n"
    "package_id = \"itf.enhancement.widescreen\"\n"
    "id = \"widescreen\"\n"
    "enabled = true\n"
    "[feature.values]\n"
    "aspect = \"16:9\"\n";

static const char* kOldHd =
    "\n[[package]]\n"
    "id = \"psx.enhancement.hd-textures\"\n"
    "version = \"0.9.0\"\n"
    "\n[[feature]]\n"
    "package_id = \"psx.enhancement.hd-textures\"\n"
    "id = \"hd-textures\"\n"
    "enabled = false\n"
    "[feature.values]\n"
    "dump = \"true\"\n"
    "[feature.resources]\n"
    "pack = \"/x\"\n";

int main() {
    bool ok = false;
    std::string err;

    auto t = targets({"pack/SLES-02448/replacements/a.png", "pack/SLES-02448/replacements/sub/b.PNG",
                      "pack/SLES-02448/config.yaml", "pack/SLES-02448/dumps/x.png"}, &ok);
    check(ok && t == std::vector<std::string>{"replacements/a.png", "replacements/sub/b.PNG", "config.yaml"},
          "with_replacements");

    t = targets({"SLES-00333/a.png", "SLES-00333/b/c.webp", "SLES-00333/readme.txt"}, &ok);
    check(ok && t == std::vector<std::string>{"replacements/a.png", "replacements/b/c.webp"},
          "flat_with_top_folder");

    t = targets({"a.png", "b.jpg"}, &ok);
    check(ok && t == std::vector<std::string>{"replacements/a.png", "replacements/b.jpg"},
          "flat_no_top_folder");

    t = targets({"Replacements/A.PNG"}, &ok);
    check(ok && t == std::vector<std::string>{"replacements/A.PNG"}, "case_insensitive");

    t = targets({"pack\\replacements\\a.png"}, &ok);
    check(ok && t == std::vector<std::string>{"replacements/a.png"}, "backslash_paths");

    t = targets({"__MACOSX/replacements/._a.png", "replacements/a.png", "replacements/._b.png"}, &ok);
    check(ok && t == std::vector<std::string>{"replacements/a.png"}, "macos_junk");

    t = targets({"replacements/../../evil.png"}, &ok, &err);
    check(!ok && !err.empty(), "rejects_dotdot");

    targets({"/etc/a.png"}, &ok);
    check(!ok, "rejects_absolute (/)");
    targets({"C:/a.png"}, &ok);
    check(!ok, "rejects_absolute (C:)");

    // Laufwerksangabe mitten im Pfad: unter Windows ersetzt sie beim
    // Zusammensetzen den Paketordner (Schreiben außerhalb).
    targets({"pack/replacements/C:/evil.png"}, &ok);
    check(!ok, "rejects_drive_segment (C:/)");
    targets({"pack/replacements/D:evil.png"}, &ok);
    check(!ok, "rejects_drive_segment (D:name)");
    targets({"top\\C:\\Users\\x\\evil.png"}, &ok);
    check(!ok, "rejects_drive_segment (Backslash)");

    targets({"readme.txt"}, &ok, &err);
    check(!ok && err.find("keine Bilder") != std::string::npos, "rejects_no_images");

    const std::string in = std::string(kWidescreen) + kOldHd;
    std::string out = mod_state_set_hd_textures(in, true, "1.0.0");
    check(out.find(kWidescreen) == 0, "state_keeps_widescreen: Widescreen zeichengleich");
    check(count(out, "id = \"hd-textures\"") == 1, "state_keeps_widescreen: genau ein Satz");
    check(out.find("pack =") == std::string::npos, "state_keeps_widescreen: kein eigener Pfad");
    check(out.find("replacements = \"true\"") != std::string::npos &&
          out.find("dump = \"false\"") != std::string::npos, "state_keeps_widescreen: Werte");
    check(out.find("version = \"1.0.0\"") != std::string::npos &&
          out.find("0.9.0") == std::string::npos, "state_keeps_widescreen: Version");

    out = mod_state_set_hd_textures(in, false, "1.0.0");
    check(out.find("hd-textures") == std::string::npos, "state_disable: Satz weg");
    check(out.find(kWidescreen) == 0, "state_disable: Widescreen bleibt");

    out = mod_state_set_hd_textures("", true, "1.0.0");
    check(out.rfind("format_version = 2", 0) == 0 && count(out, "id = \"hd-textures\"") == 1,
          "state_missing");

    std::string crlf;
    for (char c : std::string(kWidescreen) + kOldHd) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    std::string ws_crlf;
    for (char c : std::string(kWidescreen)) {
        if (c == '\n') ws_crlf += '\r';
        ws_crlf += c;
    }
    out = mod_state_set_hd_textures(crlf, true, "1.0.0");
    check(out.find(ws_crlf) == 0 && count(out, "id = \"hd-textures\"") == 1, "state_crlf");

    out = mod_state_set_hd_textures(kWidescreen, true, "");
    const size_t hd = out.find("psx.enhancement.hd-textures");
    check(hd != std::string::npos && out.find("version =", hd) == std::string::npos, "state_no_version");

    if (failures == 0) std::printf("alle Prüfungen bestanden\n");
    return failures == 0 ? 0 : 1;
}
