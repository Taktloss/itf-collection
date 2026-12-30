// main.cpp – Collection-Launcher (docs/DECISIONS.md, Launcher-Entscheidung).
//
// Listet die gebauten Spiele, startet das gewählte als Kindprozess und zeigt
// nach dessen Ende wieder das Menü ("Zurück zum Menü" = Spiel beenden).
// Einstellungen stehen im Hauptmenü (menu.h); das Spiel startet ohne das
// recomp-ui-Fenster (--no-launcher). Das bleibt über „Alte Einstellungen“ erreichbar.
//
// Aufruf: itf-collection [--games-dir <ordner>] [--games-root <ordner>]
//                        [--hidden] [--shot <png>]
//                        [--autostart <id>[,<id>...]] [--quit-after-game]
//                        [--config-dir <ordner>]
//   --games-dir    Ordner mit <id>/<exe>, wird zuerst durchsucht (AppImage:
//                  beschreibbarer Datenordner, siehe tools/appimage/AppRun)
//   --games-root   Ordner mit <id>/build-release|build-dev/<exe>
//                  (Standard: <exe-ordner>/../../games, also der Repo-Baum)
//   --hidden       Fenster versteckt (automatische Tests)
//   --shot <png>   nach dem ersten Aufbau einen Screenshot schreiben
//   --autostart    Spiel <id> sofort starten; mit Liste nacheinander, dazwischen
//                  das Menü (Wechsel-Test). Danach beenden. (Tests)
//   --quit-after-game  nach dem Ende des Spiels beenden (Tests)
//   --config-dir   Ordner der gemeinsamen Einstellungen (Standard: neben
//                  dem --games-dir-Ordner, sonst <exe-ordner>/config)
// Die Startseite erscheint auch, wenn nur ein Spiel installiert ist.
// Vor jedem Start bekommt das Spiel die gemeinsamen Einstellungen, nach dem
// Ende wandern seine Änderungen daran zurück (shared_settings.h).
//   --project-root Projektordner (Standard: gesucht ab dem Launcher, siehe
//                  setup_logic.h); Spiele dann zuerst unter <projekt>/play/games
//   --setup-page <n>  Assistent auf Seite n öffnen, Disc-Felder aus der
//                  Installation, Arbeit der Seite starten (Tests, Bildschirmfotos)
//   --android-page <n>  Seite „Android-App“ öffnen (2: Fenster für Werkzeuge)
//                  (1 Werkzeuge, 2 Bauen, 3 Aufs Handy; Tests, Bildschirmfotos)
//   --menu-page <n>  Einstellungen auf Reiter n öffnen (0 Bild … 4 Spiele; Bildschirmfotos)
//   --window <b>x<h>  Fenstergröße (Standard 1280x720; Tests)
//   --shot-delay <ms> Bildschirmfoto erst nach ms Millisekunden (Standard: Bild 5)
//   --setup        Setup ohne Oberfläche (setup_headless.h): Discs prüfen,
//                  bauen, nach <projekt>/play installieren. Danach beenden.
//   --setup-android  Android-APK der eingerichteten Spiele ohne Oberfläche
//                  (nur Linux, setup_headless.h), mit --allow-download und
//                  --accept-android-license. Danach beenden.
//   -- <args...>   alles danach wird an das Spiel durchgereicht, {id} wird
//                  durch die Spiel-ID ersetzt (Tests)
#include "games.h"
#include "graphics_presets.h"
#include "menu.h"
#include "records_page.h"
#include "menu_art.h"
#include "menu_labels.h"
#include "menu_settings.h"
#include "setup_android.h"
#include "setup_files.h"
#include "setup_headless.h"
#include "setup_logic.h"
#include "setup_wizard.h"
#include "shared_settings.h"
#include "texture_pack_import.h"
#include "texture_pack_rules.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include "imgui.h"
#include "backends/imgui_impl_opengl3.h"
#include "backends/imgui_impl_sdl3.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"
#include "app_icon.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

struct GameEntry {
    const CollectionGame* meta;
    std::string exe_path;  // leer = nicht gebaut
    std::string exe_dir;
};

struct Options {
    std::string games_dir;
    std::string games_root;
    std::string shot_path;
    std::string autostart;
    std::string config_dir;
    bool hidden = false;
    bool quit_after_game = false;
    bool setup = false, setup_android = false;
    int setup_page = -1;
    int android_page = 0;
    int records_page = 0;
    int shot_delay = 0;
    int menu_page = -1;
    int window_w = 1280, window_h = 720;
    HeadlessOptions headless;
    std::vector<std::string> game_args;  // nach "--"
};

bool file_exists(const std::string& p) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(p.c_str(), &info) && info.type == SDL_PATHTYPE_FILE;
}

std::string exe_suffix() {
#ifdef _WIN32
    return ".exe";
#else
    return "";
#endif
}

// Sucht die EXE eines Spiels. Reihenfolge: --games-dir, Installation des
// Setups (<projekt>/play/games/<id>/), Paket-Layout neben dem Launcher
// (<launcher>/games/<id>/), dann Repo-Builds (Release vor Dev).
GameEntry find_game(const CollectionGame& g, const std::string& base_dir,
                    const std::string& games_dir, const std::string& games_root,
                    const std::string& project_root) {
    GameEntry e{&g, "", ""};
    const std::string exe = std::string(g.exe_name) + exe_suffix();
    std::vector<std::string> dirs;
    if (!games_dir.empty()) dirs.push_back(games_dir + "/" + g.id + "/");
    if (!project_root.empty()) dirs.push_back(project_root + "/play/games/" + g.id + "/");
    dirs.push_back(base_dir + "games/" + g.id + "/");
    dirs.push_back(games_root + "/" + g.id + "/build-release/");
    dirs.push_back(games_root + "/" + g.id + "/build-dev/");
    for (const auto& d : dirs) {
        if (file_exists(d + exe)) {
            e.exe_dir = d;
            e.exe_path = d + exe;
            break;
        }
    }
    return e;
}

// Startet das Spiel und wartet auf sein Ende. Das Menü-Fenster ist solange
// versteckt; Events werden weiter abgeholt, damit das System nicht meckert.
// Kommt dabei ein Beenden-Wunsch (SIGTERM, Abmelden), setzt es *quit, damit
// der Launcher nach dem Spiel nicht im Menü stehen bleibt.
int run_game(const GameEntry& g, SDL_Window* window,
             const std::vector<std::string>& extra, bool* quit) {
    std::vector<const char*> args = {g.exe_path.c_str()};
    for (const auto& a : extra) args.push_back(a.c_str());
    args.push_back(nullptr);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)args.data());
    // Das Spiel erwartet game.toml, BIOS und Saves neben der EXE.
    SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING,
                          g.exe_dir.c_str());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER,
                          SDL_PROCESS_STDIO_INHERITED);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER,
                          SDL_PROCESS_STDIO_INHERITED);
    SDL_Process* proc = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!proc) {
        SDL_Log("itf-collection: Start von %s fehlgeschlagen: %s",
                g.exe_path.c_str(), SDL_GetError());
        return -1;
    }
    SDL_Log("itf-collection: %s gestartet", g.meta->id);
    SDL_HideWindow(window);
    int code = 0;
    while (!SDL_WaitProcess(proc, false, &code)) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev))
            if (ev.type == SDL_EVENT_QUIT) *quit = true;
        SDL_Delay(50);
    }
    SDL_DestroyProcess(proc);
    SDL_Log("itf-collection: %s beendet (Exit-Code %d)", g.meta->id, code);
    SDL_ShowWindow(window);
    SDL_RaiseWindow(window);
    return code;
}

// Grafik-Presets aus dem Ordner des ersten installierten Spiels (die Datei
// liegt neben jeder Spiel-EXE, beide gleich). Ohne Datei keine Auswahl.
struct PresetState {
    std::vector<LauncherPreset> presets;
    std::string game_dir;  // Quelle der Einstellungen, solange es keine gemeinsamen gibt
    int current = -1;      // -1 = eigene Einstellungen
};

void presets_load(PresetState& ps, const std::vector<GameEntry>& games) {
    for (const auto& g : games) {
        if (g.exe_path.empty()) continue;
        ps.game_dir = g.exe_dir;
        size_t size = 0;
        void* data = SDL_LoadFile((g.exe_dir + "graphics_presets.toml").c_str(), &size);
        if (!data) break;
        std::string error;
        ps.presets = graphics_presets_parse(std::string((const char*)data, size), &error);
        SDL_free(data);
        if (!error.empty()) SDL_Log("itf-collection: graphics_presets.toml: %s", error.c_str());
        break;
    }
}

void presets_refresh(PresetState& ps, const std::string& config_dir) {
    ps.current = graphics_presets_match(ps.presets, shared_settings_load(config_dir, ps.game_dir));
}

bool write_shot(SDL_Window* window, const std::string& path) {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    std::vector<unsigned char> px((size_t)w * h * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    stbi_flip_vertically_on_write(1);
    return stbi_write_png(path.c_str(), w, h, 4, px.data(), w * 4) != 0;
}

Options parse_args(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        auto next = [&](std::string& dst) { if (i + 1 < argc) dst = argv[++i]; };
        if (a == "--") {
            for (i++; i < argc; i++) o.game_args.push_back(argv[i]);
            break;
        }
        if (a == "--games-dir") next(o.games_dir);
        else if (a == "--games-root") next(o.games_root);
        else if (a == "--shot") next(o.shot_path);
        else if (a == "--autostart") next(o.autostart);
        else if (a == "--config-dir") next(o.config_dir);
        else if (a == "--hidden") o.hidden = true;
        else if (a == "--quit-after-game") o.quit_after_game = true;
        else if (a == "--setup") o.setup = true;
        else if (a == "--setup-android") o.setup_android = true;
        else if (a == "--accept-android-license") o.headless.accept_android_license = true;
        else if (a == "--shot-delay") {
            std::string n;
            next(n);
            o.shot_delay = SDL_atoi(n.c_str());
        } else if (a == "--menu-page") {
            std::string n;
            next(n);
            o.menu_page = SDL_atoi(n.c_str());
        } else if (a == "--window") {
            std::string n;
            next(n);
            int w = 0, h = 0;
            if (SDL_sscanf(n.c_str(), "%dx%d", &w, &h) == 2 && w >= 320 && h >= 200) {
                o.window_w = w;
                o.window_h = h;
            }
        } else if (a == "--records-page") {
            std::string n;
            next(n);
            o.records_page = SDL_atoi(n.c_str());
        } else if (a == "--android-page") {
            std::string n;
            next(n);
            o.android_page = SDL_atoi(n.c_str());
        } else if (a == "--setup-page") {
            std::string n;
            next(n);
            o.setup_page = SDL_atoi(n.c_str());
        }
        else if (a == "--bios") next(o.headless.bios);
        else if (a == "--build-type") next(o.headless.build_type);
        else if (a == "--project-root") next(o.headless.project_root);
        else if (a == "--skip-hash-check") o.headless.skip_hash = true;
        else if (a == "--allow-download") o.headless.allow_download = true;
        else if (a == "--jobs") {
            std::string n;
            next(n);
            o.headless.jobs = SDL_atoi(n.c_str());
            if (o.headless.jobs <= 0) o.headless.errors.push_back("--jobs braucht eine Zahl > 0");
        } else {
            bool game = false;
            for (int g = 0; g < kGameCount; g++) {
                if (a == std::string("--") + kGames[g].id) {
                    game = true;
                    if (i + 1 < argc) o.headless.discs[kGames[g].id] = argv[++i];
                    else o.headless.errors.push_back(a + " braucht einen Disc-Pfad");
                }
            }
            if (!game) {
                SDL_Log("itf-collection: unbekannte Option %s", a.c_str());
                o.headless.errors.push_back("unbekannte Option " + a);
            }
        }
    }
    return o;
}

// Texturpaket-Import (docs/TEXTUREN.md). Die Systemdialoge melden sich über
// einen Callback, ggf. auf einem anderen Thread; die Hauptschleife holt die
// Wahl ab und importiert in einem eigenen Thread.
struct TextureImport {
    std::mutex mutex;
    std::string picked;      // gewählte Datei/Ordner, vom Dialog gesetzt
    int picked_game = -1;
    int dialog_game = -1;    // Spiel, für das gerade ein Dialog offen ist
    std::thread worker;
    std::atomic<bool> busy{false}, finished{false};
    std::atomic<size_t> done{0}, total{0};
    int game = -1;
    std::string result;      // Meldung des letzten Imports
    std::vector<bool> present;
};

void SDLCALL on_texture_pick(void* userdata, const char* const* files, int) {
    auto* t = static_cast<TextureImport*>(userdata);
    std::lock_guard<std::mutex> lock(t->mutex);
    if (files && files[0]) {
        t->picked = files[0];
        t->picked_game = t->dialog_game;
    } else if (!files) {
        t->result = std::string("Auswahl fehlgeschlagen: ") + SDL_GetError();
    }
    t->dialog_game = -1;
}

void texture_refresh(TextureImport& t, const std::vector<GameEntry>& games) {
    t.present.assign(games.size(), false);
    for (size_t i = 0; i < games.size(); i++)
        if (!games[i].exe_path.empty())
            t.present[i] = texture_pack_present(games[i].exe_dir, games[i].meta->serial);
}

void texture_start(TextureImport& t, const std::vector<GameEntry>& games, int game,
                   const std::string& source) {
    if (t.worker.joinable()) t.worker.join();
    t.game = game;
    t.done = 0;
    t.total = 0;
    t.finished = false;
    t.busy = true;
    const GameEntry g = games[game];
    t.worker = std::thread([&t, g, source]() {
        std::string error;
        size_t images = 0;
        const bool ok = texture_pack_import(
            source, g.exe_dir, g.meta->serial,
            [&t](size_t d, size_t n) { t.done = d; t.total = n; }, error, &images);
        std::lock_guard<std::mutex> lock(t.mutex);
        t.result = ok ? "Texturpaket für " + std::string(g.meta->title) + " übernommen (" +
                            std::to_string(images) + " Bilder). Wirkt beim nächsten Start."
                      : "Texturpaket nicht übernommen: " + error;
        SDL_Log("itf-collection: %s", t.result.c_str());
        t.finished = true;
    });
}

void apply_style() {
    ImGuiStyle& s = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    s.WindowRounding = 6.0f;
    s.FrameRounding = 6.0f;
    s.ChildRounding = 8.0f;
    s.FramePadding = ImVec2(14, 10);
    s.ItemSpacing = ImVec2(12, 12);
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.043f, 0.075f, 0.19f, 0.94f);
    c[ImGuiCol_ChildBg] = ImVec4(0.10f, 0.12f, 0.18f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.13f, 0.22f, 0.43f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.78f, 0.20f, 0.12f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.62f, 0.15f, 0.09f, 1.0f);
    c[ImGuiCol_NavHighlight] = ImVec4(0.95f, 0.75f, 0.20f, 1.0f);
}

// ---- Hauptmenü --------------------------------------------------------------

struct MenuApp {
    std::string config_dir;
    std::string settings, keybinds;  // gemeinsame settings.toml und keybinds.ini
    std::string message;
    int confirm_remove = -1;         // Spiel, dessen Texturpaket gleich gelöscht wird
    int capture_player = -1;         // läuft gerade „Taste drücken“?
    std::string capture_action;
    Uint64 capture_until = 0;
};

void menu_reload(MenuApp& a, const std::vector<GameEntry>& games) {
    std::string dir;
    for (const auto& g : games)
        if (dir.empty() && !g.exe_path.empty()) dir = g.exe_dir;
    a.settings = shared_settings_load(a.config_dir, dir);
    if (!text_file_read(a.config_dir + "keybinds.ini", a.keybinds) && !dir.empty())
        text_file_read(dir + "keybinds.ini", a.keybinds);
}

void menu_store(MenuApp& a) {
    // Beide zusammen: shared_settings_apply übernimmt nur, wenn es eine settings.toml gibt.
    bool ok = shared_settings_store(a.config_dir, a.settings);
    if (!a.keybinds.empty()) ok = text_file_write(a.config_dir + "keybinds.ini", a.keybinds) && ok;
    if (!ok) a.message = "Einstellungen lassen sich nicht speichern: " + a.config_dir;
}

std::vector<PadInfo> connected_pads() {
    std::vector<PadInfo> out;
    int n = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&n);
    for (int i = 0; i < n; i++) {
        char guid[64] = "";
        SDL_GUIDToString(SDL_GetGamepadGUIDForID(ids[i]), guid, sizeof(guid));
        const char* name = SDL_GetGamepadNameForID(ids[i]);
        bool seen = false;  // gleiche Modelle haben dieselbe GUID
        for (const auto& p : out) seen = seen || p.guid == guid;
        if (!seen) out.push_back({guid, name ? name : "Gamepad"});
    }
    SDL_free(ids);
    return out;
}

// Vorhandene Disc des Spiels, sonst leer.
std::string disc_path(const GameEntry& g) {
    std::string disc = read_disc_cfg(g.exe_dir);
    if (file_exists(disc)) return disc;
    std::string own;
    text_file_read(g.exe_dir + "settings.toml", own);
    disc = ini_get(own, "disc", "path");
    if (disc.size() > 2) disc = disc.substr(1, disc.size() - 2);
    return file_exists(disc) ? disc : "";
}

constexpr const char* kWideValues[] = {"", "16:9", "16:10", "auto"};
constexpr const char* kWideNames[] = {"4:3 (Original)", "16:9", "16:10", "Wie Fenster"};

int wide_index(const std::vector<GameEntry>& games) {
    for (const auto& g : games) {
        if (g.exe_path.empty()) continue;
        std::string state;
        text_file_read(g.exe_dir + "mods/state.toml", state);
        const std::string aspect = mod_state_widescreen(state);
        for (int i = 0; i < 4; i++)
            if (aspect == kWideValues[i]) return i;
        return 0;
    }
    return 0;
}

bool wide_choose(const std::vector<GameEntry>& games, int index) {
    bool ok = true;
    for (const auto& g : games) {
        if (g.exe_path.empty()) continue;
        std::string state;
        text_file_read(g.exe_dir + "mods/state.toml", state);
        ok = text_file_write(g.exe_dir + "mods/state.toml",
                             mod_state_set_widescreen(state, kWideValues[index],
                                                      bundled_version(g.exe_dir, "itf.enhancement.widescreen"))) && ok;
    }
    return ok;
}

struct MenuExtras {
    bool project = false;    // Quellpaket: Einrichten möglich
    const AndroidView* android = nullptr;  // Seite „Android-App“, nur Linux mit Quellpaket
    bool android_page = false;             // ist gerade offen
    std::vector<RecordsView> records;      // Seite „Bestzeiten“, je eingerichtetem Spiel
    bool records_page = false;
    bool tex_busy = false;
    size_t tex_done = 0, tex_total = 0;
    int wide = 0;
    std::vector<PadInfo> pads;
    std::vector<bool> discs;
};

MenuModel menu_model(const MenuApp& a, const std::vector<GameEntry>& games, const PresetState& presets,
                     const std::vector<bool>& textures, const MenuExtras& x) {
    using K = MenuRow;
    MenuModel m;
    int ready = 0;
    for (size_t i = 0; i < games.size(); i++) {
        const GameEntry& g = games[i];
        const bool ok = !g.exe_path.empty();
        ready += ok;
        if (!ok && !x.project) continue;  // nur eine Disc: das andere Spiel fehlt einfach
        std::string label = g.meta->title;
        const std::string prefix = "International ";
        if (label.rfind(prefix, 0) == 0) label.erase(0, prefix.size());
        std::transform(label.begin(), label.end(), label.begin(), [](unsigned char c) { return (char)std::toupper(c); });
        m.home.push_back({std::string("play:") + g.meta->id, label,
                          !ok ? "einrichten" : x.discs[i] ? g.meta->year : "Disc fehlt", !ok});
    }
    if (!x.records.empty()) m.home.push_back({"records", "BESTZEITEN", ""});
    m.home.push_back({"settings", "EINSTELLUNGEN", ""});
    if (x.android) m.home.push_back({"android", "ANDROID-APP", x.android->building ? "wird gebaut" : ""});
    m.home.push_back({"quit", "BEENDEN", ""});

    auto choice = [&](const Setting& s) {
        return MenuRow{K::Choice, s.id, s.label, setting_label(s, a.settings), "", s.help};
    };
    MenuTab picture{"BILD & TON", {}};
    if (!presets.presets.empty()) {
        picture.rows.push_back({K::Section, "", "Schnellauswahl"});
        picture.rows.push_back({K::Choice, "preset", "Grafik",
                                presets.current >= 0 ? presets.presets[presets.current].label : "Eigene", "",
                                "Stellt die Zeilen unter Bildqualität passend ein. Danach lässt sich jede einzeln ändern."});
    }
    for (const auto& s : picture_settings()) {
        if (s.id == "fullscreen") picture.rows.push_back({K::Section, "", "Bildschirm"});
        if (s.id == "resolution") {
            picture.rows.push_back({K::Choice, "wide", "Format", kWideNames[x.wide], "",
                                    "Breitbild zeigt in den Wettkämpfen mehr vom Stadion. Menüs bleiben 4:3. Experimentell."});
            picture.rows.push_back({K::Section, "", "Bildqualität"});
        }
        picture.rows.push_back(choice(s));
    }
    const int volume = volume_get(a.settings);
    picture.rows.push_back({K::Section, "", "Ton"});
    picture.rows.push_back({K::Slider, "volume", "Lautstärke", std::to_string(volume) + " %", "", "", true, volume / 100.0f});

    MenuTab control{"STEUERUNG", {{K::Section, "", "Wer spielt womit"}}};
    for (int i = 0; i < kMenuPlayers; i++) control.rows.push_back(choice(device_setting(i, x.pads, a.settings)));
    control.rows.push_back({K::Section, "", "Hämmern"});
    control.rows.push_back(choice(mash_setting()));

    MenuTab keys{"TASTEN", {{K::Section, "", "Tastatur", "Spieler 1", "Spieler 2"}}};
    for (const auto& k : key_actions())
        keys.rows.push_back({K::Keys, "key:" + k.key, k.label, key_text(key_name(a.keybinds, 0, k.key)),
                             key_text(key_name(a.keybinds, 1, k.key)),
                             "Eine Taste gehört immer zu einer Aktion. Gamepads belegst du unter SPIELE, Alte Einstellungen.", !a.keybinds.empty()});

    MenuTab tex{"TEXTUREN", {}}, setup{"SPIELE", {}};
    for (size_t i = 0; i < games.size(); i++) {
        const GameEntry& g = games[i];
        if (g.exe_path.empty()) continue;
        const std::string id = g.meta->id;
        const bool own = i < textures.size() && textures[i];
        tex.rows.push_back({K::Section, "", g.meta->title});
        tex.rows.push_back({K::Info, "", "Benutzt", own ? "eigenes Paket" : "Original"});
        const std::string help = std::string("DuckStation-Paket für ") + g.meta->serial + (own ? ". Ersetzt das vorhandene, eigene Dumps bleiben." : ".");
        tex.rows.push_back({K::Button, "texzip:" + id, "Paket importieren", "ZIP-Datei wählen", "", help, !x.tex_busy});
        tex.rows.push_back({K::Button, "texdir:" + id, "", "Ordner wählen", "", help, !x.tex_busy});
        tex.rows.push_back({K::Button, "texdel:" + id, "Paket entfernen", a.confirm_remove == (int)i ? "Wirklich entfernen?" : "Entfernen",
                            "", "Danach gelten wieder die Originaltexturen. Eigene Dumps bleiben.", own && !x.tex_busy});
        const std::string disc = read_disc_cfg(g.exe_dir);
        const size_t slash = disc.find_last_of("/\\");
        setup.rows.push_back({K::Section, "", g.meta->title});
        setup.rows.push_back({K::Info, "", "Disc", x.discs[i] ? (disc.empty() ? "bereit" : disc.substr(slash == std::string::npos ? 0 : slash + 1)) : "nicht gefunden"});
        setup.rows.push_back({K::Button, "old:" + id, "Alte Einstellungen", "Öffnen", "",
                              "Das Fenster von psxrecomp, für Seltenes: Gamepad-Tasten, Memory Cards, andere Disc, weitere Mods, Online-Spiel."});
    }
    if (x.tex_busy) {
        const int pct = x.tex_total ? (int)(100 * x.tex_done / x.tex_total) : 0;
        m.message = "Texturpaket wird importiert ... " + std::to_string(pct) + " %";
    }
    if (x.project) {
        setup.rows.push_back({K::Section, "", "Einrichten"});
        setup.rows.push_back({K::Button, "wizard", "Spiel hinzufügen oder neu bauen", "Assistent öffnen", "",
                              "Prüft deine Disc und baut das Spiel daraus.", !x.tex_busy});
    }
    m.tabs = {picture, control, keys};
    if (!tex.rows.empty()) m.tabs.push_back(tex);
    if (!setup.rows.empty()) m.tabs.push_back(setup);
    if (x.android && x.android_page) m.tabs = {android_page(*x.android)};
    if (x.records_page) m.tabs = records_pages(x.records);

    m.status.push_back({"SPIELE", ready == 1 ? "1 bereit" : std::to_string(ready) + " bereit"});
    m.status.push_back({"SPIELER 1", setting_label(device_setting(0, x.pads, a.settings), a.settings)});
    if (!presets.presets.empty())
        m.status.push_back({"GRAFIK", presets.current >= 0 ? presets.presets[presets.current].label : "Eigene"});
    if (m.message.empty()) m.message = a.message;
    if (a.capture_player >= 0) {
        for (const auto& k : key_actions())
            if (k.key == a.capture_action) m.capture = "Spieler " + std::to_string(a.capture_player + 1) + ": Taste für " + k.label;
    }
    m.confirm = pad_label(SDL_GAMEPAD_BUTTON_SOUTH, "A");
    m.back = pad_label(SDL_GAMEPAD_BUTTON_EAST, "B");
    return m;
}

ImTextureID load_texture(const unsigned char* data, size_t size, ImVec2* dim) {
    int w = 0, h = 0, comp = 0;
    unsigned char* px = stbi_load_from_memory(data, (int)size, &w, &h, &comp, 4);
    if (!px) {
        SDL_Log("itf-collection: Menübild: %s", stbi_failure_reason());
        return 0;
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /* GL_CLAMP_TO_EDGE */);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    stbi_image_free(px);
    *dim = ImVec2((float)w, (float)h);
    return (ImTextureID)tex;
}

// Windows: der Launcher ist ein GUI-Programm ohne Konsole. Für --setup an
// die Konsole des Aufrufers hängen (cmd/PowerShell), damit die Ausgabe dort
// erscheint. cmd wartet trotzdem nicht: „start /wait itf-collection --setup …“.
void attach_parent_console() {
#ifdef _WIN32
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
    std::freopen("CONOUT$", "w", stdout);
    std::freopen("CONOUT$", "w", stderr);
    SetConsoleOutputCP(CP_UTF8);
#endif
}

}  // namespace

int main(int argc, char** argv) {
    Options opt = parse_args(argc, argv);
    if (opt.setup_android) {
        const char* base = SDL_GetBasePath();
        return run_setup_android_headless(opt.headless, base ? base : "./");
    }
    if (opt.setup) {
        attach_parent_console();
        if (opt.headless.build_type != "release" && opt.headless.build_type != "dev")
            opt.headless.errors.push_back("--build-type release|dev");
        const char* base = SDL_GetBasePath();
        return run_setup_headless(opt.headless, base ? base : "./");
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        SDL_Log("itf-collection: SDL_Init: %s", SDL_GetError());
        return 1;
    }
    const std::string base_dir = SDL_GetBasePath() ? SDL_GetBasePath() : "./";
    if (opt.games_root.empty()) opt.games_root = base_dir + "../../games";
    // Projektordner (Quellpaket) für Setup und Installation unter play/.
    const std::string project_root = find_project_root(base_dir, opt.headless.project_root);
    // Gemeinsame Einstellungen gehören in einen beschreibbaren Ordner: beim
    // AppImage neben die Spielordner (--games-dir), im Quellpaket nach
    // play/config (neben die Installation), sonst neben den Launcher.
    if (opt.config_dir.empty())
        opt.config_dir = !opt.games_dir.empty() ? opt.games_dir + "/../config"
                         : !project_root.empty() ? project_root + "/play/config"
                                                 : base_dir + "config";
    if (opt.config_dir.back() != '/') opt.config_dir += '/';

    std::vector<GameEntry> games;
    auto scan_games = [&]() {
        games.clear();
        for (int i = 0; i < kGameCount; i++) {
            games.push_back(find_game(kGames[i], base_dir, opt.games_dir, opt.games_root, project_root));
            SDL_Log("itf-collection: %s %s", kGames[i].id,
                    games.back().exe_path.empty() ? "nicht gebaut" : games.back().exe_path.c_str());
        }
    };
    scan_games();

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                            SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (opt.hidden) flags |= SDL_WINDOW_HIDDEN;
    SDL_Window* window = SDL_CreateWindow("International Track & Field Collection",
                                          opt.window_w, opt.window_h, flags);
    if (!window) {
        SDL_Log("itf-collection: Fenster: %s", SDL_GetError());
        return 1;
    }
    {
        // Fenster-Icon aus dem eingebetteten PNG (launcher/assets/itf-collection.png).
        size_t icon_size = 0;
        const unsigned char* icon_png = app_icon_png(&icon_size);
        int w = 0, h = 0, comp = 0;
        if (unsigned char* px = stbi_load_from_memory(icon_png, static_cast<int>(icon_size), &w, &h, &comp, 4)) {
            if (SDL_Surface* icon = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, px, w * 4)) {
                if (!SDL_SetWindowIcon(window, icon)) SDL_Log("itf-collection: Icon: %s", SDL_GetError());
                SDL_DestroySurface(icon);
            }
            stbi_image_free(px);
        } else {
            SDL_Log("itf-collection: Icon: %s", stbi_failure_reason());
        }
    }
    SDL_GLContext gl = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, gl);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;  // keine imgui.ini neben der EXE
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    const float scale = SDL_GetWindowDisplayScale(window) > 0 ? SDL_GetWindowDisplayScale(window) : 1.0f;
    const std::string font_dir = base_dir + "fonts/";
    ImFont* font_body = io.Fonts->AddFontFromFileTTF((font_dir + "LatoLatin-Regular.ttf").c_str(), 22.0f * scale);
    ImFont* font_title = io.Fonts->AddFontFromFileTTF((font_dir + "LatoLatin-Bold.ttf").c_str(), 34.0f * scale);
    if (!font_body) font_body = io.Fonts->AddFontDefault();
    if (!font_title) font_title = font_body;
    MenuArt art;
    menu_load_fonts(art, font_dir);
    apply_style();
    ImGui::GetStyle().ScaleAllSizes(scale);
    ImGui_ImplSDL3_InitForOpenGL(window, gl);
    ImGui_ImplOpenGL3_Init("#version 330");

    {
        size_t n = 0;
        const unsigned char* data = menu_background_jpg(&n);
        art.background = load_texture(data, n, &art.background_size);
        data = menu_title_png(&n);
        art.title = load_texture(data, n, &art.title_size);
    }

    PresetState presets;
    presets_load(presets, games);
    presets_refresh(presets, opt.config_dir);

    TextureImport tex;
    texture_refresh(tex, games);

    MenuApp app;
    app.config_dir = opt.config_dir;
    MenuState menu;
    MenuExtras extras;
    AndroidApp android;
#ifndef _WIN32
    // Die APK baut tools/itf_android.py mit dem Android-NDK, nur unter Linux.
    if (!project_root.empty()) extras.android = &android.view;
#endif
    // Was auf der Platte steht, nur bei Änderungen lesen, nicht in jedem Bild.
    auto refresh_menu = [&]() {
        menu_reload(app, games);
        extras.project = !project_root.empty();
        extras.wide = wide_index(games);
        extras.pads = connected_pads();
        extras.discs.clear();
        extras.records.clear();
        std::vector<AndroidGame> apps;
        for (const auto& g : games) {
            const std::string disc = g.exe_path.empty() ? "" : disc_path(g);
            extras.discs.push_back(!disc.empty());
            if (g.exe_path.empty()) continue;
            if (const RecordGame* rg = record_game(g.meta->id)) {
                RecordsView v{rg, {}, false};
                std::string text;
                v.file = text_file_read(g.exe_dir + kRecordsFile, text) && records_read(*rg, text, v.book);
                extras.records.push_back(v);
            }
            apps.push_back({g.meta->id, g.meta->title, disc, !disc.empty()});
        }
        android_set_games(android, apps);
    };
    refresh_menu();
    if (opt.menu_page >= 0) menu.page = opt.menu_page;
    Wizard wizard;
    WizardContext wctx;
    wctx.root = project_root;
    wctx.exe_path = base_dir + "itf-collection" + exe_suffix();
    wctx.window = window;
    wctx.scale = scale;
    auto open_records = [&]() {
        extras.records_page = true;
        menu.page = 0;
        menu.mark = -1;
    };
    auto open_android = [&]() {
        extras.android_page = true;
        menu.page = 0;
        menu.mark = -1;
        android_enter(android, wctx);
    };

    int frame = 0;
    bool running = true;
    int pending_launch = -1;
    bool old_window = false;  // nächster Start mit dem recomp-ui-Fenster
    std::vector<int> queue;  // --autostart: Spiele nacheinander
    if (!opt.autostart.empty()) {
        std::string list = opt.autostart + ",";
        for (size_t p = 0, q; (q = list.find(',', p)) != std::string::npos; p = q + 1) {
            const std::string id = list.substr(p, q - p);
            int found = -1;
            for (int i = 0; i < (int)games.size(); i++)
                if (id == games[i].meta->id && !games[i].exe_path.empty()) found = i;
            if (found < 0) SDL_Log("itf-collection: --autostart %s nicht verfügbar", id.c_str());
            else queue.push_back(found);
        }
        if (queue.size() > 1) opt.quit_after_game = false;  // erst nach dem letzten
    } else {
        // Auch mit nur einem Spiel (nur eine Disc) erscheint die Startseite:
        // Dort liegen Texturpaket-Import und Grafik-Preset (docs/DECISIONS.md,
        // „Startseite auch mit einem Spiel“). Bis 2026-12-08 startete das
        // einzige Spiel direkt (Phase 7b).
        int ready = 0;
        for (const auto& g : games) ready += g.exe_path.empty() ? 0 : 1;
        if (opt.records_page >= 1 && !extras.records.empty()) {
            open_records();
            menu.page = opt.records_page - 1;
        } else if (opt.android_page >= 1 && ready > 0 && extras.android) {
            open_android();
            android.tools_open = opt.android_page == 2;
        } else if (ready == 0 || opt.setup_page >= 0) {
            // Ohne Spiel führt der Assistent durch das Setup.
            wizard_open(wizard, wctx, opt.setup_page >= 0);
            if (opt.setup_page >= 0 && opt.setup_page <= (int)WizardStep::Done)
                wizard_goto(wizard, (WizardStep)opt.setup_page);
            SDL_Log("itf-collection: Startseite: Assistent");
        } else {
            SDL_Log("itf-collection: Startseite: %d Spiel%s", ready, ready == 1 ? "" : "e");
        }
    }

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (app.capture_player >= 0 && ev.type == SDL_EVENT_KEY_DOWN) {
                // „Taste drücken“: die Taste geht nur hierher, nicht ins Menü.
                if (ev.key.repeat) continue;
                const std::string name = SDL_GetScancodeName(ev.key.scancode);
                if (ev.key.scancode == SDL_SCANCODE_ESCAPE) {
                    app.capture_player = -1;
                } else if (ev.key.scancode == SDL_SCANCODE_DELETE || !key_reserved(name)) {
                    app.keybinds = key_assign(app.keybinds, app.capture_player, app.capture_action,
                                              ev.key.scancode == SDL_SCANCODE_DELETE ? "None" : name);
                    app.message.clear();
                    menu_store(app);
                    app.capture_player = -1;
                } else {
                    app.message = "Diese Taste braucht das Spiel selbst (Menü, Vorspulen). Bitte eine andere.";
                    app.capture_player = -1;
                }
                menu.wait_release = true;
                continue;
            }
            if (ev.type == SDL_EVENT_GAMEPAD_ADDED || ev.type == SDL_EVENT_GAMEPAD_REMOVED)
                extras.pads = connected_pads();
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT) running = false;
            if (ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) running = false;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        android_update(android, extras.android_page);
        const bool assistant = android.tools_open || wizard.open;
        if (assistant) {
            ImVec2 pos, size;
            menu_backdrop(art, &pos, &size);
            ImGui::SetNextWindowPos(pos);
            ImGui::SetNextWindowSize(size);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24 * scale, 20 * scale));
            ImGui::Begin("##main", nullptr,
                         ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::PopStyleVar();
        }
        if (android.tools_open) {
            if (android_draw_tools(android, font_title)) {
                android.tools_open = false;
                menu.wait_release = true;
            }
        } else if (wizard.open) {
            bool any_ready = false;
            for (const auto& g : games) any_ready = any_ready || !g.exe_path.empty();
            bool close = wizard_draw(wizard, font_title);
            if (any_ready && !wizard_busy(wizard) && wizard.step != WizardStep::Done) {
                ImGui::Spacing();
                ImGui::Separator();
                if (ImGui::Button("Zur Startseite")) close = true;
            }
            const bool to_android = wizard.want_android;
            wizard.want_android = false;  // nur einmal auswerten
            if (to_android) close = true;
            if (close) {
                wizard_shutdown(wizard);
                wizard.open = false;
                scan_games();
                texture_refresh(tex, games);
                presets_load(presets, games);
                presets_refresh(presets, opt.config_dir);
                refresh_menu();
                menu = MenuState();
                if (to_android && extras.android) open_android();
            }
        } else {
            // Fertigen Import abholen, gewählte Quelle starten.
            if (tex.finished.exchange(false)) {
                if (tex.worker.joinable()) tex.worker.join();
                tex.busy = false;
                texture_refresh(tex, games);
            }
            std::string picked;
            int picked_game = -1;
            {
                std::lock_guard<std::mutex> lock(tex.mutex);
                picked.swap(tex.picked);
                picked_game = tex.picked_game;
                tex.picked_game = -1;
                if (!tex.result.empty()) app.message.swap(tex.result);
                tex.result.clear();
                extras.tex_busy = tex.busy || tex.dialog_game >= 0;
            }
            if (!picked.empty() && picked_game >= 0 && !tex.busy) texture_start(tex, games, picked_game, picked);
            extras.tex_done = tex.done;
            extras.tex_total = tex.total;
            if (app.capture_player >= 0 && SDL_GetTicks() > app.capture_until) app.capture_player = -1;

            if (!android.message.empty()) app.message.swap(android.message), android.message.clear();
            const MenuModel model = menu_model(app, games, presets, tex.present, extras);
            if (menu.page >= (int)model.tabs.size()) menu.page = -1;
            const int page = menu.page, mark = menu.mark, home = menu.home_mark;
            const MenuEvent act = menu_draw(menu, model, art);
            const bool on_android = extras.android_page;
            if (menu.page < 0) extras.android_page = extras.records_page = false;
            // Meldung und Rückfrage gelten nur, bis man weitergeht.
            if (act.type != MenuEvent::None || page != menu.page || mark != menu.mark || home != menu.home_mark)
                app.message.clear();
            const std::string id = act.id, arg = id.find(':') == std::string::npos ? "" : id.substr(id.find(':') + 1);
            int game = -1;
            for (int i = 0; i < (int)games.size(); i++)
                if (arg == games[i].meta->id) game = i;
            const int asked = app.confirm_remove;
            if (act.type != MenuEvent::None || mark != menu.mark || page != menu.page) app.confirm_remove = -1;

            if (act.type == MenuEvent::Cancel) {
                app.capture_player = -1;
            } else if (act.type == MenuEvent::Slide && id == "volume") {
                const std::string next = volume_set(app.settings, (int)(act.fraction * 20 + .5f) * 5);
                if (next != app.settings) { app.settings = next; menu_store(app); }
            } else if (act.type == MenuEvent::Change && on_android) {
                android_device_step(android.view, act.dir);
            } else if (act.type == MenuEvent::Activate && on_android) {
                android_action(android, id);
            } else if (act.type == MenuEvent::Change) {
                if (id == "preset") {
                    const int n = (int)presets.presets.size();
                    const int next = presets.current < 0 ? (act.dir > 0 ? 0 : n - 1) : (presets.current + act.dir + n) % n;
                    app.settings = graphics_presets_apply(app.settings, presets.presets[next]);
                } else if (id == "wide") {
                    extras.wide = (extras.wide + act.dir + 4) % 4;
                    if (!wide_choose(games, extras.wide)) app.message = "Format lässt sich nicht speichern.";
                } else if (id == "volume") {
                    app.settings = volume_set(app.settings, volume_get(app.settings) + act.dir * 5);
                } else {
                    std::vector<Setting> all = picture_settings();
                    all.push_back(mash_setting());
                    for (int i = 0; i < kMenuPlayers; i++) all.push_back(device_setting(i, extras.pads, app.settings));
                    for (const auto& s : all)
                        if (s.id == id) app.settings = setting_step(s, app.settings, act.dir);
                }
                if (id != "wide") menu_store(app);
                presets.current = graphics_presets_match(presets.presets, app.settings);
            } else if (act.type == MenuEvent::Activate) {
                if (id == "quit") {
                    running = false;
                } else if (id == "settings") {
                    menu.page = 0;
                    menu.mark = -1;
                } else if (id == "records") {
                    open_records();
                } else if (id.rfind("records:", 0) == 0) {
                    if (!SDL_OpenURL((games[game].exe_dir + kRecordsFile).c_str()))
                        app.message = "Datei: " + games[game].exe_dir + kRecordsFile;
                } else if (id == "android") {
                    open_android();
                } else if (android.view.building && (id == "wizard" || id.rfind("play:", 0) == 0 || id.rfind("old:", 0) == 0)) {
                    // Das Spiel blockiert dieses Fenster, der Assistent baut in dieselben Ordner.
                    app.message = "Die Android-App wird noch gebaut. Bitte warten oder dort abbrechen.";
                } else if (id == "wizard" || (id.rfind("play:", 0) == 0 && games[game].exe_path.empty())) {
                    wizard_open(wizard, wctx, true);
                } else if (id.rfind("play:", 0) == 0 || id.rfind("old:", 0) == 0) {
                    pending_launch = game;
                    // Ohne Disc fragt das alte Fenster danach.
                    old_window = id[0] == 'o' || !extras.discs[game];
                } else if (id.rfind("key:", 0) == 0) {
                    app.capture_player = act.column;
                    app.capture_action = arg;
                    app.capture_until = SDL_GetTicks() + 8000;
                } else if (id.rfind("texdel:", 0) == 0) {
                    if (asked != game) {
                        app.confirm_remove = game;
                    } else {
                        std::string error;
                        app.message = texture_pack_remove(games[game].exe_dir, games[game].meta->serial, error)
                            ? "Texturpaket entfernt. Wirkt beim nächsten Start." : "Texturpaket nicht entfernt: " + error;
                        texture_refresh(tex, games);
                    }
                } else if (id.rfind("texzip:", 0) == 0 || id.rfind("texdir:", 0) == 0) {
                    {
                        std::lock_guard<std::mutex> lock(tex.mutex);
                        tex.dialog_game = game;
                    }
                    if (id.rfind("texdir:", 0) == 0) {
                        SDL_ShowOpenFolderDialog(on_texture_pick, &tex, window, nullptr, false);
                    } else {
                        static const SDL_DialogFileFilter filters[] = {{"ZIP-Archiv", "zip"}};
                        SDL_ShowOpenFileDialog(on_texture_pick, &tex, window, filters, 1, nullptr, false);
                    }
                }
            }
        }
        if (assistant) ImGui::End();

        ImGui::Render();
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.06f, 0.07f, 0.11f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        static Uint64 shot_at = SDL_GetTicks() + (Uint64)opt.shot_delay;
        static bool shot_done = false;
        if (!opt.shot_path.empty() && !shot_done && frame >= 5 && SDL_GetTicks() >= shot_at) {
            shot_done = true;
            SDL_Log("itf-collection: Screenshot %s %s", opt.shot_path.c_str(),
                    write_shot(window, opt.shot_path) ? "ok" : "FEHLER");
        }
        SDL_GL_SwapWindow(window);
        frame++;

        // Autostart-Liste: jedes Spiel erst, nachdem das Menü wieder einige
        // Bilder gezeigt hat (wie ein Wechsel von Hand).
        static int queue_pos = 0, menu_frames = 0;
        const bool from_queue = pending_launch < 0 && queue_pos < (int)queue.size();
        if (from_queue && ++menu_frames > 6) { pending_launch = queue[queue_pos++]; menu_frames = 0; }
        if (pending_launch >= 0 && frame > 6 && !tex.busy) {
            bool quit = false;
            std::vector<std::string> args = opt.game_args;
            for (auto& a : args)
                for (size_t p; (p = a.find("{id}")) != std::string::npos;)
                    a.replace(p, 4, games[pending_launch].meta->id);
            if (!from_queue && queue.empty()) {
                args.insert(args.begin(), old_window ? "--launcher" : "--no-launcher");
                // Ohne Wahl nähme das Spiel nur die Tastatur an.
                if (ini_get(app.settings, "controller", "p1_device").empty()) {
                    app.settings = ini_set(app.settings, "controller", "p1_device", "\"auto\"");
                    menu_store(app);
                }
            }
            shared_settings_apply(opt.config_dir, games[pending_launch].exe_dir);
            run_game(games[pending_launch], window, args, &quit);
            shared_settings_collect(opt.config_dir, games[pending_launch].exe_dir);
            presets_refresh(presets, opt.config_dir);  // im Spiel geändert?
            refresh_menu();
            // Das Loslassen der Starttaste ging an run_game: für ImGui wäre sie
            // sonst noch gedrückt und das Menü bliebe gesperrt.
            io.ClearInputKeys();
            io.ClearInputMouse();
            menu.wait_release = true;
            old_window = false;
            pending_launch = -1;
            const bool queue_done = !queue.empty() && queue_pos >= (int)queue.size();
            if (quit || opt.quit_after_game || queue_done) running = false;
        }
    }

    if (tex.worker.joinable()) tex.worker.join();
    wizard_shutdown(wizard);  // laufendes Bauen sauber abbrechen
    android_shutdown(android);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
