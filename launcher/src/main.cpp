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
// Ist nur ein Spiel installiert, startet es ohne Menü direkt.
// Vor jedem Start bekommt das Spiel die gemeinsamen Einstellungen, nach dem
// Ende wandern seine Änderungen daran zurück (shared_settings.h).
//   -- <args...>   alles danach wird an das Spiel durchgereicht, {id} wird
//                  durch die Spiel-ID ersetzt (Tests)
#include "games.h"
#include "graphics_presets.h"
#include "shared_settings.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include "imgui.h"
#include "backends/imgui_impl_opengl3.h"
#include "backends/imgui_impl_sdl3.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <cstdio>
#include <cstring>
#include <string>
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

// Sucht die EXE eines Spiels. Reihenfolge: --games-dir, Paket-Layout neben
// dem Launcher (<launcher>/games/<id>/), dann Repo-Builds (Release vor Dev).
GameEntry find_game(const CollectionGame& g, const std::string& base_dir,
                    const std::string& games_dir, const std::string& games_root) {
    GameEntry e{&g, "", ""};
    const std::string exe = std::string(g.exe_name) + exe_suffix();
    std::vector<std::string> dirs;
    if (!games_dir.empty()) dirs.push_back(games_dir + "/" + g.id + "/");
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
        else SDL_Log("itf-collection: unbekannte Option %s", a.c_str());
    }
    return o;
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

}  // namespace

int main(int argc, char** argv) {
    Options opt = parse_args(argc, argv);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        SDL_Log("itf-collection: SDL_Init: %s", SDL_GetError());
        return 1;
    }
    const std::string base_dir = SDL_GetBasePath() ? SDL_GetBasePath() : "./";
    if (opt.games_root.empty()) opt.games_root = base_dir + "../../games";
    // Gemeinsame Einstellungen gehören in einen beschreibbaren Ordner: beim
    // AppImage neben die Spielordner (--games-dir), sonst neben den Launcher.
    if (opt.config_dir.empty())
        opt.config_dir = opt.games_dir.empty() ? base_dir + "config" : opt.games_dir + "/../config";
    if (opt.config_dir.back() != '/') opt.config_dir += '/';

    std::vector<GameEntry> games;
    for (int i = 0; i < kGameCount; i++) {
        games.push_back(find_game(kGames[i], base_dir, opt.games_dir, opt.games_root));
        SDL_Log("itf-collection: %s %s", kGames[i].id,
                games.back().exe_path.empty() ? "nicht gebaut"
                                              : games.back().exe_path.c_str());
    }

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
        // Nur ein Spiel installiert (nur eine Disc): direkt starten, ein Menü
        // mit einem Eintrag hätte keinen Zweck. Endet das Spiel, endet auch
        // die Collection (PLAN.md, Phase 7b).
        int ready = 0, only = -1;
        for (int i = 0; i < (int)games.size(); i++)
            if (!games[i].exe_path.empty()) { ready++; only = i; }
        if (ready == 1) {
            SDL_Log("itf-collection: nur %s installiert – direkter Start", games[only].meta->id);
            pending_launch = only;
            opt.quit_after_game = true;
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
        ImGui::PushFont(font_title);
        ImGui::TextUnformatted("International Track & Field Collection");
        ImGui::PopFont();
        ImGui::TextDisabled("Spiel wählen. Disc und Einstellungen stellst du im Spiel ein.");
        ImGui::Separator();

        const float card_h = 96.0f * scale;
        for (int i = 0; i < (int)games.size(); i++) {
            const GameEntry& g = games[i];
            const bool ready = !g.exe_path.empty();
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
            ImGui::EndChild();
            ImGui::PopID();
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
        const bool can_play = selected >= 0 && !games[selected].exe_path.empty();
        ImGui::BeginDisabled(!can_play);
        if (ImGui::Button("Spielen", ImVec2(200 * scale, 0))) pending_launch = selected;
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Beenden", ImVec2(200 * scale, 0))) running = false;
        if (selected < 0)
            ImGui::TextDisabled("Noch kein Spiel gebaut: tools/build_all.sh --itf1996 <cue>");
        ImGui::End();

        ImGui::Render();
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.06f, 0.07f, 0.11f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (!opt.shot_path.empty() && frame == 5) {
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
        if (pending_launch >= 0 && frame > 6) {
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

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
