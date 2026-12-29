// itf_game_menu.cpp – Spielmenü (F10) im Look des Hauptmenüs.
//
// Eigener Anbieter für die Menü-Schnittstelle von psxrecomp (psx_menu_host.h).
// Die Runtime behält alle Regeln (Pause, Übernahme im Betrieb, Speichern in
// settings.toml), dieses Menü zeigt die Werte und meldet Änderungen. Keine
// Änderung an psxrecomp oder recomp-ui. Android nutzt weiter das Menü von
// recomp-ui mit großen Touch-Zeilen (itf_game_menu_android.c).
//
// Threads: event() läuft auf dem Haupt-Thread, draw() auf dem GL-Thread.
// event() reiht Eingaben nur ein; alles liegt unter g_mutex.
//
// Öffnen: F10, Strg+L oder Select + L3. Nach dem Schließen bleibt das Spiel
// angehalten, bis alle Tasten losgelassen sind: sonst käme das Enter oder A
// aus dem Menü im Spiel an.
#include "menu.h"
#include "menu_labels.h"
#include "menu_settings.h"
#include "psx_menu_host.h"

#include "imgui.h"
#include "imgui_impl_opengl3.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cfloat>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#if ITF_WS_GAME == 2000
constexpr const char* kTitle = "TRACK & FIELD 2";
#else
constexpr const char* kTitle = "TRACK & FIELD";
#endif

namespace {

std::mutex g_mutex;
const PsxMenuHost* g_host = nullptr;
bool g_open = false;     // sichtbar
bool g_closing = false;  // zu, wartet auf das Loslassen
std::set<int> g_held;    // gedrückt: Tasten, 1000 + Gamepad-Knopf, 2000 + Maustaste
std::vector<SDL_Event> g_queue;
MenuState g_state;
PsxHostVideoSettings g_video{};
std::string g_message, g_confirm;  // g_confirm: Eintrag, der ein zweites Mal gedrückt werden muss
std::string g_keybinds;
int g_volume = -1;  // geändert, noch nicht in settings.toml
int g_capture_player = -1;
std::string g_capture_action;
Uint64 g_capture_until = 0;

// GL-Thread
ImGuiContext* g_ctx = nullptr;
bool g_gl_ready = false;
MenuArt g_art;
Uint64 g_last_ns = 0;

constexpr int kPad = 1000, kMouse = 2000;
constexpr const char* kAtRestart = "Gespeichert. Wirkt nach einem Neustart des Spiels.";

// ---- Werte ------------------------------------------------------------------

struct Row {
    int setting;  // PSX_MENU_SESSION_*
    const char *id, *label, *help;
    std::vector<const char*> values;
    std::vector<int> order;  // Reihenfolge im Menü, leer = 0, 1, 2 ...
};

const std::vector<Row>& rows() {
    static const std::vector<Row> list = {
        {PSX_MENU_SESSION_INTERNAL_RESOLUTION, "resolution", "Auflösung",
         "Zeichnet die 3D-Szene feiner als die PlayStation. Höher braucht eine stärkere Grafikkarte.",
         {"Original", "2-fach", "3-fach", "4-fach", "5-fach", "6-fach", "8-fach"}, {}},
        {PSX_MENU_SESSION_ANTIALIASING, "aa", "Kantenglättung", "Glättet Treppenstufen an Kanten.", {"Aus", "An", "Hoch"}, {}},
        {PSX_MENU_SESSION_PGXP, "steady", "Ruhige 3D-Grafik",
         "Gegen Zittern und verzerrte Texturen. Wirkt nach einem Neustart des Spiels.", {"Aus", "An"}, {}},
        {PSX_MENU_SESSION_POST_SHADER, "sharpen", "Nachschärfen",
         "FSR 1 rechnet das Bild auf die Fenstergröße hoch und schärft es.",
         {"Aus", "FSR 1", "FSR 1 ausgewogen", "FSR 1 schnell", "Schärfen"}, {0, 4, 1, 2, 3}},
        {PSX_MENU_SESSION_CRT_FILTER, "screen", "Fernseher",
         "Ahmt einen alten Röhrenfernseher nach. Wirkt nach einem Neustart des Spiels.", {"Modern", "Röhre"}, {}},
        {PSX_MENU_SESSION_SCANLINES, "scanlines", "Bildzeilen", "Dunkle Zeilen wie auf der Röhre.", {"Aus", "An"}, {}},
        {PSX_MENU_SESSION_TEXTURE_FILTERING, "texture", "Texturen", "Pixelig wie auf der PlayStation oder weich gezeichnet.",
         {"Standard", "Pixelig", "Weich", "Gerundet (xBR)"}, {}},
        {PSX_MENU_SESSION_DITHERING, "dither", "Farbraster", "Das Punktmuster der PlayStation in Farbverläufen.",
         {"Aus", "Original", "Fein"}, {}},
    };
    return list;
}

bool session_get(int setting, int* value) {
    return g_host->session_get && g_host->session_get(setting, value);
}
bool session_enabled(int setting) { return g_host->session_enabled && g_host->session_enabled(setting); }

void session_set(int setting, int value) {
    const int rc = g_host->session_set ? g_host->session_set(setting, value) : 0;
    if (rc == PSX_MENU_SESSION_AT_RESTART) g_message = kAtRestart;
    else if (!rc) g_message = "Das geht gerade nicht.";
}

int preset_count() { return g_host->preset_count && g_host->preset_label ? g_host->preset_count() : 0; }

int wrap(int v, int n) { return ((v % n) + n) % n; }

void row_change(const Row& r, int dir) {
    int cur = 0;
    if (!session_get(r.setting, &cur)) return;
    const int n = (int)r.values.size();
    int at = cur;
    if (!r.order.empty()) at = (int)(std::find(r.order.begin(), r.order.end(), cur) - r.order.begin());
    at = wrap(at + dir, n);
    session_set(r.setting, r.order.empty() ? at : r.order[at]);
}

// ---- Tastatur ---------------------------------------------------------------

// Datei neben der EXE.
std::filesystem::path game_file(const char* name) {
    return std::filesystem::path(g_host->assets_dir ? g_host->assets_dir : "assets").parent_path() / name;
}

std::string file_read(const char* name) {
    std::ifstream f(game_file(name), std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// Über eine Nachbardatei, damit ein Abbruch die alte Datei nicht zerstört.
bool file_write(const char* name, const std::string& text) {
    const std::filesystem::path path = game_file(name);
    std::filesystem::path tmp = path;
    tmp += ".tmp";
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f << text;
    f.close();
    std::error_code ec;
    if (f) std::filesystem::rename(tmp, path, ec);
    return f && !ec;
}

// Die Runtime speichert die Lautstärke nur über ihr eigenes Startfenster, das
// der Launcher überspringt. Nur auf dem Haupt-Thread: dort schreibt auch sie.
void volume_save() {
    if (g_volume < 0) return;
    std::string text = file_read("settings.toml");
    if (text.empty()) text = "settings_format = 2\n";
    file_write("settings.toml", volume_set(text, g_volume));
    g_volume = -1;
}

void volume_change(int value) {
    session_set(PSX_MENU_SESSION_VOLUME, value);
    g_volume = value;
}

void keybinds_assign(const std::string& name) {
    const std::string next = key_assign(g_keybinds, g_capture_player, g_capture_action, name);
    if (!file_write("keybinds.ini", next)) {
        g_message = "Belegung lässt sich nicht speichern.";
        return;
    }
    g_keybinds = next;
    if (g_host->reload_bindings) g_host->reload_bindings();
}

// ---- Öffnen und Schließen ---------------------------------------------------

void finish_close() {
    g_closing = false;
    if (g_host->set_paused) g_host->set_paused(0);
}

void open_menu() {
    g_open = true;
    g_closing = false;
    g_queue.clear();
    g_state = MenuState();
    g_message.clear();
    g_confirm.clear();
    g_capture_player = -1;
    g_keybinds = file_read("keybinds.ini");
    if (g_host->video_get) g_host->video_get(&g_video);
    if (g_host->set_paused && !g_host->set_paused(1)) g_message = "Online läuft das Spiel weiter.";
}

void close_menu() {
    if (!g_open) return;
    g_open = false;
    g_closing = true;
    g_capture_player = -1;
    if (g_held.empty()) finish_close();
}

// ---- Modell -----------------------------------------------------------------

MenuModel build_model() {
    using K = MenuRow;
    MenuModel m;
    m.title = kTitle;
    m.home = {{"resume", "WEITER", ""},
              {"settings", "EINSTELLUNGEN", ""},
              {"restart", "NEU STARTEN", g_confirm == "restart" ? "wirklich? Nochmal drücken" : ""},
              {"quit", "SPIEL BEENDEN", g_confirm == "quit" ? "wirklich? Nochmal drücken" : ""}};

    MenuTab pic{"BILD & TON", {}};
    int v = 0;
    if (const int n = preset_count(); n > 0 && session_get(PSX_MENU_SESSION_PRESET, &v)) {
        const char* label = v < n ? g_host->preset_label(v) : nullptr;
        pic.rows.push_back({K::Section, "", "Schnellauswahl"});
        pic.rows.push_back({K::Choice, "preset", "Grafik", label ? label : "Eigene", "",
                            "Stellt die Zeilen unter Bildqualität passend ein. Danach lässt sich jede einzeln ändern.",
                            session_enabled(PSX_MENU_SESSION_PRESET)});
    }
    pic.rows.push_back({K::Section, "", "Bildschirm"});
    pic.rows.push_back({K::Choice, "fullscreen", "Anzeige", g_video.fullscreen ? "Vollbild" : "Fenster", "", ""});
    pic.rows.push_back({K::Choice, "vsync", "VSync", g_video.vsync == 0 ? "Aus" : g_video.vsync == 1 ? "An" : "Eigene", "",
                        "Verhindert Risse im Bild."});
    pic.rows.push_back({K::Section, "", "Bildqualität"});
    for (const Row& r : rows())
        if (session_get(r.setting, &v) && v >= 0 && v < (int)r.values.size())
            pic.rows.push_back({K::Choice, r.id, r.label, r.values[v], "", r.help, session_enabled(r.setting)});
    if (session_get(PSX_MENU_SESSION_VOLUME, &v)) {
        pic.rows.push_back({K::Section, "", "Ton"});
        pic.rows.push_back({K::Slider, "volume", "Lautstärke", std::to_string(v) + " %", "", "", true, v / 100.0f});
    }

    MenuTab keys{"TASTEN", {{K::Section, "", "Tastatur", "Spieler 1", "Spieler 2"}}};
    for (const auto& k : key_actions())
        keys.rows.push_back({K::Keys, "key:" + k.key, k.label, key_text(key_name(g_keybinds, 0, k.key)),
                             key_text(key_name(g_keybinds, 1, k.key)), "Eine Taste gehört immer zu einer Aktion.",
                             !g_keybinds.empty()});
    m.tabs = {pic, keys};
    m.message = g_message;
    if (g_capture_player >= 0)
        for (const auto& k : key_actions())
            if (k.key == g_capture_action) m.capture = "Spieler " + std::to_string(g_capture_player + 1) + ": Taste für " + k.label;
    m.confirm = pad_label(SDL_GAMEPAD_BUTTON_SOUTH, "A");
    m.back = pad_label(SDL_GAMEPAD_BUTTON_EAST, "B");
    return m;
}

void video_apply() {
    if (g_host->video_apply && g_host->video_apply(&g_video)) g_message = kAtRestart;
}

void handle(const MenuEvent& ev) {
    const std::string asked = g_confirm;
    if (ev.type != MenuEvent::None) {
        g_message.clear();
        g_confirm.clear();
    }
    switch (ev.type) {
    case MenuEvent::Close: close_menu(); break;
    case MenuEvent::Cancel: g_capture_player = -1; break;
    case MenuEvent::Slide:
        if (int cur = 0; session_get(PSX_MENU_SESSION_VOLUME, &cur)) {
            const int next = (int)(ev.fraction * 20 + .5f) * 5;
            if (next != cur) volume_change(next);
        }
        break;
    case MenuEvent::Change: {
        int cur = 0;
        if (ev.id == "volume") {
            if (session_get(PSX_MENU_SESSION_VOLUME, &cur))
                volume_change(std::clamp(cur + ev.dir * 5, 0, 100));
        } else if (ev.id == "preset") {
            const int n = preset_count();
            if (n > 0 && session_get(PSX_MENU_SESSION_PRESET, &cur))
                session_set(PSX_MENU_SESSION_PRESET, cur >= n ? (ev.dir > 0 ? 0 : n - 1) : wrap(cur + ev.dir, n));
        } else if (ev.id == "fullscreen") {
            g_video.fullscreen = g_video.fullscreen ? 0 : 1;
            video_apply();
        } else if (ev.id == "vsync") {
            g_video.vsync = g_video.vsync == 1 ? 0 : 1;
            video_apply();
        } else {
            for (const Row& r : rows())
                if (ev.id == r.id) row_change(r, ev.dir);
        }
        break;
    }
    case MenuEvent::Activate:
        if (ev.id == "resume") {
            close_menu();
        } else if (ev.id == "settings") {
            g_state.page = 0;
            g_state.mark = -1;
        } else if (ev.id == "restart" || ev.id == "quit") {
            if (asked != ev.id) {
                g_confirm = ev.id;
            } else if (ev.id == "quit") {
                close_menu();
                g_host->request_exit(PSX_MENU_EXIT_QUIT);
            } else if (session_enabled(PSX_MENU_SESSION_RESTART_GAME) &&
                       g_host->session_set(PSX_MENU_SESSION_RESTART_GAME, 1)) {
                close_menu();
                g_host->request_exit(PSX_MENU_EXIT_RELAUNCH);
            } else {
                g_message = "Neu starten geht online nicht.";
            }
        } else if (ev.id.rfind("key:", 0) == 0) {
            g_capture_player = ev.column;
            g_capture_action = ev.id.substr(4);
            g_capture_until = SDL_GetTicks() + 8000;
        }
        break;
    default: break;
    }
}

// ---- Eingabe ----------------------------------------------------------------

ImGuiKey imgui_key(SDL_Keycode k) {
    switch (k) {
    case SDLK_UP: return ImGuiKey_UpArrow;
    case SDLK_DOWN: return ImGuiKey_DownArrow;
    case SDLK_LEFT: return ImGuiKey_LeftArrow;
    case SDLK_RIGHT: return ImGuiKey_RightArrow;
    case SDLK_W: return ImGuiKey_W;
    case SDLK_A: return ImGuiKey_A;
    case SDLK_S: return ImGuiKey_S;
    case SDLK_D: return ImGuiKey_D;
    case SDLK_Q: return ImGuiKey_Q;
    case SDLK_E: return ImGuiKey_E;
    case SDLK_RETURN: return ImGuiKey_Enter;
    case SDLK_KP_ENTER: return ImGuiKey_KeypadEnter;
    case SDLK_SPACE: return ImGuiKey_Space;
    case SDLK_ESCAPE: return ImGuiKey_Escape;
    case SDLK_BACKSPACE: return ImGuiKey_Backspace;
    case SDLK_PAGEUP: return ImGuiKey_PageUp;
    case SDLK_PAGEDOWN: return ImGuiKey_PageDown;
    default: return ImGuiKey_None;
    }
}

ImGuiKey imgui_pad(int button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return ImGuiKey_GamepadDpadUp;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return ImGuiKey_GamepadDpadDown;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return ImGuiKey_GamepadDpadLeft;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return ImGuiKey_GamepadDpadRight;
    case SDL_GAMEPAD_BUTTON_SOUTH: return ImGuiKey_GamepadFaceDown;
    case SDL_GAMEPAD_BUTTON_EAST: return ImGuiKey_GamepadFaceRight;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return ImGuiKey_GamepadL1;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return ImGuiKey_GamepadR1;
    case SDL_GAMEPAD_BUTTON_START: return ImGuiKey_GamepadStart;
    default: return ImGuiKey_None;
    }
}

// „Taste drücken“: die Taste geht nur hierher, nicht ins Menü.
void capture_key(const SDL_KeyboardEvent& e) {
    const std::string name = SDL_GetScancodeName(e.scancode);
    if (e.scancode == SDL_SCANCODE_DELETE) keybinds_assign("None");
    else if (e.scancode != SDL_SCANCODE_ESCAPE && key_reserved(name))
        g_message = "Diese Taste braucht das Spiel selbst (Menü, Vorspulen). Bitte eine andere.";
    else if (e.scancode != SDL_SCANCODE_ESCAPE) keybinds_assign(name);
    g_capture_player = -1;
    g_state.wait_release = true;
}

// Eingereihte Ereignisse an ImGui (Maus in Bildpunkten des Bildpuffers).
void feed(ImGuiIO& io, float w, float h) {
    for (const SDL_Event& e : g_queue) {
        switch (e.type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (e.key.down && g_capture_player >= 0) {
                if (!e.key.repeat) capture_key(e.key);
                break;
            }
            io.AddKeyEvent(ImGuiMod_Alt, (e.key.mod & SDL_KMOD_ALT) != 0);
            if (const ImGuiKey k = imgui_key(e.key.key); k != ImGuiKey_None) io.AddKeyEvent(k, e.key.down);
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (const ImGuiKey k = imgui_pad(e.gbutton.button); k != ImGuiKey_None) io.AddKeyEvent(k, e.gbutton.down);
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
            const float v = e.gaxis.value / 32767.0f;
            auto stick = [&](ImGuiKey neg, ImGuiKey pos) {
                io.AddKeyAnalogEvent(neg, v < -.5f, std::max(0.0f, -v));
                io.AddKeyAnalogEvent(pos, v > .5f, std::max(0.0f, v));
            };
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) stick(ImGuiKey_GamepadLStickLeft, ImGuiKey_GamepadLStickRight);
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) stick(ImGuiKey_GamepadLStickUp, ImGuiKey_GamepadLStickDown);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            const bool motion = e.type == SDL_EVENT_MOUSE_MOTION;
            int ww = 0, wh = 0;
            SDL_Window* win = SDL_GetWindowFromID(motion ? e.motion.windowID : e.button.windowID);
            if (!win || !SDL_GetWindowSize(win, &ww, &wh) || ww <= 0 || wh <= 0) break;
            io.AddMousePosEvent((motion ? e.motion.x : e.button.x) * w / ww, (motion ? e.motion.y : e.button.y) * h / wh);
            if (!motion && e.button.button == SDL_BUTTON_LEFT) io.AddMouseButtonEvent(0, e.button.down);
            if (!motion && e.button.button == SDL_BUTTON_RIGHT) io.AddMouseButtonEvent(1, e.button.down);
            break;
        }
        default: break;
        }
    }
    g_queue.clear();
}

void track_held(const SDL_Event& e) {
    auto set = [](int id, bool down) { down ? (void)g_held.insert(id) : (void)g_held.erase(id); };
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: set((int)e.key.scancode, e.key.down); break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP: set(kPad + e.gbutton.button, e.gbutton.down); break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: set(kMouse + e.button.button, e.button.down); break;
    // Danach kommt kein Loslassen mehr an.
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_GAMEPAD_REMOVED: g_held.clear(); break;
    default: break;
    }
}

int p_event(void*, const void* data) {
    if (!data) return 0;
    const SDL_Event& e = *static_cast<const SDL_Event*>(data);
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_host) return 0;
    track_held(e);
    if (!g_open) volume_save();
    const bool down = (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    const bool toggle =
        (e.type == SDL_EVENT_KEY_DOWN && down && (e.key.key == SDLK_F10 || (e.key.key == SDLK_L && (e.key.mod & SDL_KMOD_CTRL)))) ||
        (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
         (e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK || e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_STICK) &&
         g_held.count(kPad + SDL_GAMEPAD_BUTTON_BACK) && g_held.count(kPad + SDL_GAMEPAD_BUTTON_LEFT_STICK));
    if (toggle) {
        if (g_open) close_menu();
        else open_menu();
        return 1;
    }
    if (g_closing) {
        if (g_held.empty()) finish_close();
    } else if (!g_open) {
        return 0;
    }
    switch (e.type) {  // solange das Menü offen ist, sieht das Spiel keine Eingabe
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (g_open && g_queue.size() < 512) g_queue.push_back(e);
        return 1;
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_MOUSE_WHEEL: return 1;
    default: return 0;
    }
}

// ---- Anbieter ---------------------------------------------------------------

int p_attach(void*, void*, void*, const PsxMenuHost* host) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!host || host->abi_version != PSX_MENU_ABI_VERSION) return 0;
    g_host = host;
    return 1;
}

int p_is_open(void*) {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_open || g_closing;
}

void p_set_open(void*, int open) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_host) return;
    if (open && !g_open) open_menu();
    if (!open) close_menu();
}

void p_draw(void*, int w, int h) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_host || !g_open || w <= 0 || h <= 0) return;
    ImGuiContext* prev = ImGui::GetCurrentContext();
    if (!g_ctx) {
        g_ctx = ImGui::CreateContext();
        ImGui::SetCurrentContext(g_ctx);
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_HasGamepad;
        g_art = MenuArt();
        menu_load_fonts(g_art, std::string(g_host->assets_dir ? g_host->assets_dir : "assets") + "/fonts/");
    }
    ImGui::SetCurrentContext(g_ctx);
    if (!g_gl_ready) g_gl_ready = ImGui_ImplOpenGL3_Init(nullptr);
    if (g_gl_ready) {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2((float)w, (float)h);
        // Neu geöffnet: was beim letzten Mal gedrückt war, zählt nicht mehr.
        if (ImGui::GetTime() == 0 || g_state.lane_y < 0) io.ClearInputKeys();
        feed(io, (float)w, (float)h);
        const Uint64 now = SDL_GetTicksNS();
        io.DeltaTime = g_last_ns && now > g_last_ns ? std::min(.1f, (float)(now - g_last_ns) / 1e9f) : 1.0f / 60;
        g_last_ns = now;
        if (g_capture_player >= 0 && SDL_GetTicks() > g_capture_until) g_capture_player = -1;
        const int page = g_state.page, mark = g_state.mark, home = g_state.home_mark;
        ImGui_ImplOpenGL3_NewFrame();
        ImGui::NewFrame();
        const MenuEvent ev = menu_draw(g_state, build_model(), g_art);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        // Meldung und Rückfrage gelten nur, bis man weitergeht.
        if (page != g_state.page || mark != g_state.mark || home != g_state.home_mark) {
            g_message.clear();
            g_confirm.clear();
        }
        handle(ev);
    }
    ImGui::SetCurrentContext(prev);
}

void p_detach(void*) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_ctx) {
        ImGuiContext* prev = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(g_ctx);
        if (g_gl_ready) ImGui_ImplOpenGL3_Shutdown();
        ImGui::DestroyContext(g_ctx);
        ImGui::SetCurrentContext(prev == g_ctx ? nullptr : prev);
        g_ctx = nullptr;
        g_gl_ready = false;
        g_last_ns = 0;
    }
    if (g_host && (g_open || g_closing)) {
        g_open = false;
        finish_close();
    }
    if (g_host) volume_save();
    g_held.clear();
    g_queue.clear();
    g_host = nullptr;
}

const PsxMenuProvider kProvider = {PSX_MENU_ABI_VERSION, "itf", nullptr, p_attach, p_event,
                                   p_is_open, p_set_open, p_draw, p_detach};

// Die Runtime verlangt die Anmeldung vor dem Öffnen des Spielfensters.
[[maybe_unused]] const int g_registered = psx_menu_set_provider(&kProvider);

}  // namespace
