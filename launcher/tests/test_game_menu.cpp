// Spielmenü: Anbieter aus shared/menu/itf_game_menu.cpp gegen eine nachgebaute
// Runtime (PsxMenuHost). Eingaben sind SDL-Ereignisse wie im Spiel.
#include "menu_settings.h"
#include "psx_menu_host.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok    " : "FEHLER", what);
    if (!ok) failures++;
}

// ---- nachgebaute Runtime ----------------------------------------------------
static const PsxMenuProvider* menu = nullptr;
extern "C" int psx_menu_set_provider(const PsxMenuProvider* p) { menu = p; return 1; }

static int paused = 0, exits = -1, reloads = 0;
static std::map<int, int> values;
static PsxHostVideoSettings video{};
static int set_paused(int p) { paused = p; return 1; }
static void video_get(PsxHostVideoSettings* o) { *o = video; }
static unsigned video_apply(const PsxHostVideoSettings* n) { video = *n; return 0; }
static void reload() { reloads++; }
static void request_exit(int how) { exits = how; }
static int session_get(int s, int* v) { auto i = values.find(s); if (i == values.end()) return 0; *v = i->second; return 1; }
static int session_set(int s, int v) { values[s] = v; return s == PSX_MENU_SESSION_PGXP ? PSX_MENU_SESSION_AT_RESTART : 1; }
static int session_enabled(int) { return 1; }

static std::string read(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// ---- Eingaben ---------------------------------------------------------------
static int send(const SDL_Event& e) { return menu->event(nullptr, &e); }
static void frame() { menu->draw(nullptr, 1280, 720); }
static int key(SDL_Scancode sc, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = sc;
    e.key.key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
    e.key.down = down;
    const int used = send(e);
    frame(); frame();
    return used;
}
static int pad(int button, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
    e.gbutton.button = (Uint8)button;
    e.gbutton.down = down;
    const int used = send(e);
    frame(); frame();
    return used;
}
static void tap(SDL_Scancode sc) { key(sc, true); key(sc, false); }
static void press(int button) { pad(button, true); pad(button, false); }
static bool is_open() { return menu->is_open(nullptr) != 0; }
static void open_pad() {
    pad(SDL_GAMEPAD_BUTTON_BACK, true);
    pad(SDL_GAMEPAD_BUTTON_LEFT_STICK, true);
    pad(SDL_GAMEPAD_BUTTON_LEFT_STICK, false);
    pad(SDL_GAMEPAD_BUTTON_BACK, false);
}

static void run(const fs::path& dir) {
    std::printf("-- Tastatur\n");
    check(!key(SDL_SCANCODE_W, true) && !key(SDL_SCANCODE_W, false), "geschlossen: Tasten gehen ans Spiel");
    tap(SDL_SCANCODE_F10);
    check(is_open() && paused, "F10 öffnet und hält das Spiel an");
    check(key(SDL_SCANCODE_W, true) && key(SDL_SCANCODE_W, false), "offen: das Spiel sieht keine Taste");
    tap(SDL_SCANCODE_F10);
    check(!is_open() && !paused, "F10 schließt");
    tap(SDL_SCANCODE_F10);
    key(SDL_SCANCODE_RETURN, true);
    check(is_open() && paused, "Weiter mit gehaltenem Enter: Spiel steht noch");
    check(key(SDL_SCANCODE_RETURN, false) && !is_open() && !paused, "erst nach dem Loslassen geht es weiter");
    tap(SDL_SCANCODE_F10);
    key(SDL_SCANCODE_ESCAPE, true);
    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    send(lost);
    check(!is_open() && !paused, "Fenster verlassen: bleibt nicht hängen");
    key(SDL_SCANCODE_ESCAPE, false);

    std::printf("-- Gamepad\n");
    open_pad();
    check(is_open() && paused, "Select + L3 öffnet");
    press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    press(SDL_GAMEPAD_BUTTON_SOUTH);  // Einstellungen, erste Zeile: Anzeige
    press(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    check(video.fullscreen == 1, "Vollbild an");
    press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    press(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    check(values[PSX_MENU_SESSION_INTERNAL_RESOLUTION] == 2, "Auflösung kleiner");
    press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    press(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    check(values[PSX_MENU_SESSION_POST_SHADER] == 4, "Nachschärfen in Menüreihenfolge");
    press(SDL_GAMEPAD_BUTTON_DPAD_UP);
    press(SDL_GAMEPAD_BUTTON_DPAD_UP);
    press(SDL_GAMEPAD_BUTTON_DPAD_UP);
    press(SDL_GAMEPAD_BUTTON_DPAD_UP);  // oben geht es unten weiter: Lautstärke
    press(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    check(values[PSX_MENU_SESSION_VOLUME] == 75, "Lautstärke leiser");
    press(SDL_GAMEPAD_BUTTON_EAST);
    check(is_open(), "B geht erst eine Ebene zurück");
    pad(SDL_GAMEPAD_BUTTON_EAST, true);
    check(paused, "gehaltenes B: Spiel steht noch");
    pad(SDL_GAMEPAD_BUTTON_EAST, false);
    check(!is_open() && !paused, "B schließt");
    check(volume_get(read(dir / "settings.toml")) == 75, "Lautstärke gespeichert");
    check(ini_get(read(dir / "settings.toml"), "video", "vsync") == "\"on\"", "übrige Einstellungen bleiben");

    std::printf("-- Tasten belegen\n");
    tap(SDL_SCANCODE_F10);
    tap(SDL_SCANCODE_Q);  // letzter Reiter: Tasten
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_G);
    check(key_name(read(dir / "keybinds.ini"), 0, "square") == "G" && reloads == 1, "Viereck auf G, neu geladen");
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_F9);
    check(key_name(read(dir / "keybinds.ini"), 0, "square") == "G" && is_open(), "gesperrte Taste abgelehnt");
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_ESCAPE);
    check(key_name(read(dir / "keybinds.ini"), 0, "square") == "G" && is_open(), "Esc bricht nur die Abfrage ab");
    tap(SDL_SCANCODE_ESCAPE);

    std::printf("-- Neu starten und beenden\n");
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    check(exits == -1 && is_open(), "Beenden fragt nach");
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    check(exits == -1, "Weitergehen verwirft die Rückfrage");
    tap(SDL_SCANCODE_RETURN);
    check(exits == PSX_MENU_EXIT_QUIT && !is_open() && !paused, "zweites Drücken beendet");
    tap(SDL_SCANCODE_F10);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_UP);
    tap(SDL_SCANCODE_RETURN);
    tap(SDL_SCANCODE_RETURN);
    check(exits == PSX_MENU_EXIT_RELAUNCH && values[PSX_MENU_SESSION_RESTART_GAME] == 1, "Neu starten");
}

int main() {
    // Ohne Bildschirm: SDLs Offscreen-Treiber (EGL).
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    SDL_Window* win = nullptr;
    SDL_GLContext gl = nullptr;
    if (SDL_Init(SDL_INIT_VIDEO)) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        win = SDL_CreateWindow("test", 1280, 720, SDL_WINDOW_OPENGL);
        if (win) gl = SDL_GL_CreateContext(win);
    }
    if (!gl) {
        std::printf("FEHLER kein OpenGL ohne Bildschirm: %s\n", SDL_GetError());
        return 1;
    }
    const fs::path dir = fs::temp_directory_path() / ("itf_game_menu_test." + std::to_string(SDL_GetPerformanceCounter()));
    fs::create_directories(dir / "assets");
    fs::copy(FONT_DIR, dir / "assets" / "fonts");
    fs::copy_file(KEYBINDS_FILE, dir / "keybinds.ini");
    std::ofstream(dir / "settings.toml") << "settings_format = 2\n\n[video]\nvsync = \"on\"\n\n[audio]\nvolume = 80\n";
    const std::string assets = (dir / "assets").string();
    PsxMenuHost host{};
    host.abi_version = PSX_MENU_ABI_VERSION;
    host.set_paused = set_paused;
    host.video_get = video_get;
    host.video_apply = video_apply;
    host.reload_bindings = reload;
    host.request_exit = request_exit;
    host.assets_dir = assets.c_str();
    host.session_get = session_get;
    host.session_set = session_set;
    host.session_enabled = session_enabled;
    video.vsync = 1;
    values = {{PSX_MENU_SESSION_INTERNAL_RESOLUTION, 3}, {PSX_MENU_SESSION_POST_SHADER, 0}, {PSX_MENU_SESSION_VOLUME, 80}};
    check(menu && menu->attach(nullptr, win, gl, &host), "angemeldet");
    run(dir);
    menu->detach(nullptr);
    fs::remove_all(dir);
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(win);
    SDL_Quit();
    std::printf("%d Fehler\n", failures);
    return failures ? 1 : 0;
}
