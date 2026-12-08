// Test des Preset-Lesers im Launcher (src/graphics_presets.h).
#include "graphics_presets.h"

#include <cstdio>
#include <fstream>
#include <sstream>

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FEHLER: %s\n", what); failures++; }
}

int main() {
    std::ifstream f(PRESETS_FILE);
    std::stringstream ss;
    ss << f.rdbuf();
    std::string error;
    const auto p = graphics_presets_parse(ss.str(), &error);
    check(error.empty(), "echte Datei ohne Fehler");
    check(p.size() == 4, "vier Presets");
    if (p.size() != 4) { std::printf("%s\n", error.c_str()); return 1; }
    check(p[0].label == "Original" && p[2].name == "handy", "Reihenfolge aus order");

    // Ohne [video] angelegt, danach erkannt.
    const std::string base = "settings_format = 2\n\n[audio]\nvolume = 80\n";
    const std::string a = graphics_presets_apply(base, p[2]);
    check(a.find("[audio]\nvolume = 80") != std::string::npos, "andere Abschnitte bleiben");
    check(a.find("post_shader = \"builtin:sharpen\"") != std::string::npos, "Wert geschrieben");
    check(graphics_presets_match(p, a) == 2, "Handy erkannt");

    // Vorhandene Zeilen ersetzt, fremde Schlüssel bleiben, Kommentar egal.
    const std::string own = "[video]\nrenderer = \"opengl\"\ninternal_resolution = \"8x\"  # alt\n\n[audio]\n";
    const std::string b = graphics_presets_apply(own, p[1]);
    check(b.find("8x") == std::string::npos, "alter Wert ersetzt");
    check(b.find("renderer = \"opengl\"") != std::string::npos, "fremder Schlüssel bleibt");
    check(b.find("scanlines = false\n\n[audio]") != std::string::npos, "neue Zeilen im Abschnitt");
    check(graphics_presets_match(p, b) == 1, "Scharf erkannt");
    check(graphics_presets_match(p, own) == -1, "eigene Werte: kein Preset");

    // Eine Zeile geändert: kein Preset mehr.
    std::string c = b;
    c.replace(c.find("\"fxaa\""), 6, "\"off\"");
    check(graphics_presets_match(p, c) == -1, "geänderte Zeile");

    // Fehlerhafte Dateien.
    check(graphics_presets_parse("[a]\nlabel = \"A\"\nx = 1\n", &error).empty() && !error.empty(), "ohne order");
    check(graphics_presets_parse("order = [\"a\"]\n[a]\nlabel = \"A\"\nx = 1\n", &error).empty(), "Zahl");
    check(graphics_presets_parse("order = [\"a\", \"a\"]\n[a]\nlabel = \"A\"\nx = true\n", &error).empty(), "doppelt");
    check(graphics_presets_parse("order = [\"b\"]\n[a]\nlabel = \"A\"\nx = true\n", &error).empty(), "Tabelle fehlt");

    std::printf(failures ? "%d Fehler\n" : "alles ok\n", failures);
    return failures ? 1 : 0;
}
