// main.cpp – Collection-Launcher (docs/DECISIONS.md, Launcher-Entscheidung).
//
// Listet die gebauten Spiele, startet das gewählte als Kindprozess und zeigt
// nach dessen Ende wieder das Menü ("Zurück zum Menü" = Spiel beenden).
// Disc-Wahl und Einstellungen übernimmt recomp-ui im jeweiligen Spiel.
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
//   --android-page <n>  Ablauf „Android-APK bauen“ auf Seite n öffnen
//                  (1 Werkzeuge, 2 Bauen, 3 Aufs Handy; Tests, Bildschirmfotos)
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
#include "setup_android.h"
#include "setup_headless.h"
#include "setup_logic.h"
#include "setup_wizard.h"
#include "shared_settings.h"
#include "texture_pack_import.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include "imgui.h"
#include "backends/imgui_impl_opengl3.h"
#include "backends/imgui_impl_sdl3.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#include "app_icon.h"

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
    int shot_delay = 0;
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

void presets_choose(PresetState& ps, const std::string& config_dir, int index) {
    const std::string now = shared_settings_load(config_dir, ps.game_dir);
    if (shared_settings_store(config_dir, graphics_presets_apply(now, ps.presets[index]))) {
        SDL_Log("itf-collection: Grafik-Preset %s", ps.presets[index].name.c_str());
        ps.current = index;
    }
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
    s.WindowRounding = 0.0f;
    s.FrameRounding = 6.0f;
    s.ChildRounding = 8.0f;
    s.FramePadding = ImVec2(14, 10);
    s.ItemSpacing = ImVec2(12, 12);
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.07f, 0.11f, 1.0f);
    c[ImGuiCol_ChildBg] = ImVec4(0.10f, 0.12f, 0.18f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.15f, 0.35f, 0.75f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.22f, 0.45f, 0.90f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.12f, 0.28f, 0.62f, 1.0f);
    c[ImGuiCol_NavHighlight] = ImVec4(0.95f, 0.75f, 0.20f, 1.0f);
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
                                          960, 600, flags);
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
    apply_style();
    ImGui::GetStyle().ScaleAllSizes(scale);
    ImGui_ImplSDL3_InitForOpenGL(window, gl);
    ImGui_ImplOpenGL3_Init("#version 330");

    int selected = -1;
    for (int i = 0; i < (int)games.size(); i++)
        if (!games[i].exe_path.empty()) { selected = i; break; }

    PresetState presets;
    presets_load(presets, games);
    presets_refresh(presets, opt.config_dir);

    TextureImport tex;
    texture_refresh(tex, games);

    Wizard wizard;
    AndroidWizard android;
    WizardContext wctx;
    wctx.root = project_root;
    wctx.exe_path = base_dir + "itf-collection" + exe_suffix();
    wctx.window = window;
    wctx.scale = scale;

    int frame = 0;
    bool running = true;
    int pending_launch = -1;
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
        if (opt.android_page >= 1 && opt.android_page <= 3) {
            android_open(android, wctx);
            if (!android.open) SDL_Log("itf-collection: Android: kein Spiel eingerichtet");
            else if (opt.android_page > 1) android_goto(android, (AndroidStep)(opt.android_page - 1));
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
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT) running = false;
            if (ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) running = false;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::Begin("##main", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings);
        if (android.open) {
            if (android_draw(android, font_title)) {
                android_shutdown(android);
                android.open = false;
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
                selected = -1;
                for (int i = 0; i < (int)games.size(); i++)
                    if (!games[i].exe_path.empty()) { selected = i; break; }
                if (to_android) android_open(android, wctx);
            }
        } else {  // Startseite mit den Spielen
        ImGui::PushFont(font_title);
        ImGui::TextUnformatted("International Track & Field Collection");
        ImGui::PopFont();
        ImGui::TextDisabled("Spiel wählen. Disc und Einstellungen stellst du im Spiel ein.");
        ImGui::Separator();

        // Fertigen Import abholen, gewählte Quelle starten.
        if (tex.finished.exchange(false)) {
            if (tex.worker.joinable()) tex.worker.join();
            tex.busy = false;
            texture_refresh(tex, games);
        }
        {
            std::string picked;
            int picked_game = -1;
            {
                std::lock_guard<std::mutex> lock(tex.mutex);
                picked.swap(tex.picked);
                picked_game = tex.picked_game;
                tex.picked_game = -1;
            }
            if (!picked.empty() && picked_game >= 0 && !tex.busy)
                texture_start(tex, games, picked_game, picked);
        }
        bool dialog_open;
        {
            std::lock_guard<std::mutex> lock(tex.mutex);
            dialog_open = tex.dialog_game >= 0;
        }
        const bool tex_busy = tex.busy || dialog_open;
        static int tex_popup_game = -1;
        bool open_import_popup = false, open_remove_popup = false;

        for (int i = 0; i < (int)games.size(); i++) {
            const GameEntry& g = games[i];
            const bool ready = !g.exe_path.empty();
            const float card_h = (ready ? 136.0f : 96.0f) * scale;
            ImGui::PushID(i);
            ImGui::BeginChild("card", ImVec2(0, card_h), ImGuiChildFlags_Borders);
            ImGui::BeginDisabled(!ready);
            const std::string label = std::string(g.meta->title) + "##sel";
            if (ImGui::Selectable(label.c_str(), selected == i, ImGuiSelectableFlags_AllowDoubleClick,
                                  ImVec2(0, 0))) {
                selected = i;
                if (ImGui::IsMouseDoubleClicked(0)) pending_launch = i;
            }
            if (ImGui::IsItemFocused() && ready) selected = i;
            ImGui::TextDisabled("%s · %s · %s", g.meta->year, g.meta->serial,
                                ready ? "bereit" : "nicht gebaut (Disc fehlt?)");
            ImGui::EndDisabled();
            if (ready) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(i < (int)tex.present.size() && tex.present[i]
                                           ? "Texturen: eigenes Paket" : "Texturen: original");
                ImGui::SameLine();
                ImGui::BeginDisabled(tex_busy);
                if (ImGui::SmallButton("Texturpaket importieren...")) {
                    tex_popup_game = i;
                    open_import_popup = true;
                }
                ImGui::SameLine();
                ImGui::BeginDisabled(i >= (int)tex.present.size() || !tex.present[i]);
                if (ImGui::SmallButton("Entfernen")) {
                    tex_popup_game = i;
                    open_remove_popup = true;
                }
                ImGui::EndDisabled();
                ImGui::EndDisabled();
            }
            ImGui::EndChild();
            ImGui::PopID();
        }

        if (open_import_popup) ImGui::OpenPopup("Texturpaket importieren");
        if (open_remove_popup) ImGui::OpenPopup("Texturpaket entfernen");
        if (ImGui::BeginPopupModal("Texturpaket importieren", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            const int gi = tex_popup_game;
            ImGui::Text("Texturpaket für %s wählen:", games[gi].meta->title);
            ImGui::TextDisabled("ZIP-Datei oder Ordner (z. B. ein DuckStation-Paket für %s).",
                                games[gi].meta->serial);
            if (gi < (int)tex.present.size() && tex.present[gi])
                ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.20f, 1.0f),
                                   "Das vorhandene Texturpaket wird ersetzt. Eigene Dumps bleiben.");
            auto pick = [&](bool folder) {
                {
                    std::lock_guard<std::mutex> lock(tex.mutex);
                    tex.dialog_game = gi;
                }
                if (folder) {
                    SDL_ShowOpenFolderDialog(on_texture_pick, &tex, window, nullptr, false);
                } else {
                    static const SDL_DialogFileFilter filters[] = {{"ZIP-Archiv", "zip"}};
                    SDL_ShowOpenFileDialog(on_texture_pick, &tex, window, filters, 1, nullptr, false);
                }
                ImGui::CloseCurrentPopup();
            };
            if (ImGui::Button("ZIP-Datei...")) pick(false);
            ImGui::SameLine();
            if (ImGui::Button("Ordner...")) pick(true);
            ImGui::SameLine();
            if (ImGui::Button("Abbrechen")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopupModal("Texturpaket entfernen", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            const int gi = tex_popup_game;
            ImGui::Text("Texturpaket von %s entfernen? Eigene Dumps bleiben.", games[gi].meta->title);
            if (ImGui::Button("Entfernen")) {
                std::string error;
                const bool ok = texture_pack_remove(games[gi].exe_dir, games[gi].meta->serial, error);
                std::lock_guard<std::mutex> lock(tex.mutex);
                tex.result = ok ? "Texturpaket von " + std::string(games[gi].meta->title) +
                                      " entfernt. Wirkt beim nächsten Start."
                                : "Texturpaket nicht entfernt: " + error;
                texture_refresh(tex, games);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Abbrechen")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (tex.busy) {
            const size_t total = tex.total, done = tex.done;
            ImGui::ProgressBar(total ? (float)done / (float)total : 0.0f, ImVec2(-1, 0),
                               "Texturpaket wird importiert...");
        } else {
            std::lock_guard<std::mutex> lock(tex.mutex);
            if (!tex.result.empty()) ImGui::TextWrapped("%s", tex.result.c_str());
        }

        if (!presets.presets.empty()) {
            ImGui::Spacing();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Grafik");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(260 * scale);
            const char* shown = presets.current >= 0
                ? presets.presets[presets.current].label.c_str() : "Eigene";
            if (ImGui::BeginCombo("##preset", shown)) {
                for (int i = 0; i < (int)presets.presets.size(); i++) {
                    ImGui::PushID(i);
                    if (ImGui::Selectable(presets.presets[i].label.c_str(), presets.current == i))
                        presets_choose(presets, opt.config_dir, i);
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            ImGui::TextDisabled("Feineinstellung im Spielmenü");
        }

        ImGui::Spacing();
        const bool can_play = selected >= 0 && !games[selected].exe_path.empty() && !tex_busy;
        ImGui::BeginDisabled(!can_play);
        if (ImGui::Button("Spielen", ImVec2(200 * scale, 0))) pending_launch = selected;
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Beenden", ImVec2(200 * scale, 0))) running = false;
        if (!project_root.empty()) {
            ImGui::SameLine();
            ImGui::BeginDisabled(tex_busy);
            if (ImGui::Button("Spiel hinzufügen / neu bauen...")) wizard_open(wizard, wctx, true);
            ImGui::EndDisabled();
#ifndef _WIN32
            // Nur Linux: die APK baut tools/itf_android.py mit Android-NDK.
            ImGui::SameLine();
            ImGui::BeginDisabled(tex_busy || !android_games_ready(project_root));
            if (ImGui::Button("Android-APK bauen...")) android_open(android, wctx);
            ImGui::EndDisabled();
            if (!android_games_ready(project_root) &&
                ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("Erst ein Spiel einrichten");
#endif
        }
        }  // Startseite
        ImGui::End();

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
            shared_settings_apply(opt.config_dir, games[pending_launch].exe_dir);
            run_game(games[pending_launch], window, args, &quit);
            shared_settings_collect(opt.config_dir, games[pending_launch].exe_dir);
            presets_refresh(presets, opt.config_dir);  // im Spiel geändert?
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
