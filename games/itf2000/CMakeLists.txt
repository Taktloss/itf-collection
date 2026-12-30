cmake_minimum_required(VERSION 3.20)
# Monorepo: ein gemeinsames psxrecomp-Submodule im Repo-Root (docs/DECISIONS.md).
set(PSXRECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../psxrecomp" CACHE PATH
    "Path to psxrecomp")
if(NOT EXISTS "${PSXRECOMP_ROOT}/runtime/runtime.cmake")
    message(FATAL_ERROR
        "PSXRecomp runtime is missing: ${PSXRECOMP_ROOT}/runtime/runtime.cmake\n"
        "This project expects the psxrecomp framework checkout at ${PSXRECOMP_ROOT}.\n"
        "Run: git submodule update --init --recursive\n"
        "If psxrecomp/ is not a submodule, set -DPSXRECOMP_ROOT=<path-to-psxrecomp>.")
endif()

project(itf2000 LANGUAGES C CXX)

# --- Opt-in product surfaces (OFF by default in the framework) -------------
# recomp-ui (Startmenü, Einstellungen, In-Game-Menü) aus dem gemeinsamen
# Root-Submodule (docs/DECISIONS.md, Launcher-Entscheidung). Setup-Assistent
# und Netplay bleiben vorerst aus (Phase 9 bzw. später).
option(ITF_WITH_RECOMP_UI "recomp-ui-Startmenü einbauen" ON)
if(ITF_WITH_RECOMP_UI)
    # FORCE nur, wenn leer: ältere Build-Ordner haben hier "" im Cache stehen.
    if(NOT RECOMP_UI_ROOT)
        set(RECOMP_UI_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../recomp-ui" CACHE PATH
            "Path to recomp-ui" FORCE)
    endif()
    if(NOT EXISTS "${RECOMP_UI_ROOT}/recomp_ui.cmake")
        message(FATAL_ERROR "recomp-ui fehlt unter ${RECOMP_UI_ROOT}: "
            "git submodule update --init --recursive")
    endif()
    set(PSX_RECOMP_UI ON CACHE BOOL "Build the shared recomp-ui launcher" FORCE)
else()
    set(PSX_RECOMP_UI OFF CACHE BOOL "Build the shared recomp-ui launcher" FORCE)
endif()
# Full netplay UI — enable after adding recomp-ui + testing:
# if(EXISTS "${PSXRECOMP_ROOT}/lib/recomp-net/CMakeLists.txt")
#     set(PSX_NETPLAY ON CACHE BOOL "…" FORCE)
# endif()
# First-run setup wizard — enable after testing:
# set(PSX_SETUP_WIZARD ON CACHE BOOL "…" FORCE)
include("${PSXRECOMP_ROOT}/runtime/runtime.cmake")

# This project's own mod catalog. The FRAMEWORK stages it -- together with its
# builtin psx.* packages -- into <exe-dir>/mods/bundled, and refuses to
# configure if a catalog exists here but is not declared. Shared Internal
# Resolution is included even with a builtin allowlist, enabled at 4x on fresh
# profiles, with 1x..32x choices; do not supply a title-local copy of that id.
# Never copy the catalog by hand: five titles did, and framework 4cc04be3's rename of the staged
# directory broke all five silently (bead beads-eio.3.101).
set(PSX_PRELOADED_MODS "${CMAKE_CURRENT_SOURCE_DIR}/mods/preloaded")
if(NOT IS_DIRECTORY "${PSX_PRELOADED_MODS}")
    set(PSX_PRELOADED_MODS "NONE")
endif()

# Projektcode im Spiel: Touch-Tasten (eingebautes Mod-Plugin itf.touch) und,
# mit recomp-ui (ImGui), das Spielmenü im Look des Hauptmenüs (shared/menu).
# Android behält das Menü von recomp-ui mit großen Touch-Zeilen.
set(ITF_EXTRAS "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/input/touch/itf_touch.c")
# Widescreen (Mod-Plugin itf.widescreen, experimentell, standardmäßig aus).
list(APPEND ITF_EXTRAS "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/video/itf_widescreen.c")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/../../shared/video/itf_widescreen.c"
    PROPERTIES COMPILE_DEFINITIONS ITF_WS_GAME=2000)
# Bestzeiten (Mod-Plugin itf.records): Rekorde mitlesen und als Textdatei merken.
set(ITF_RECORDS "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/records")
list(APPEND ITF_EXTRAS "${ITF_RECORDS}/itf_records.cpp" "${ITF_RECORDS}/records.cpp")
set_source_files_properties("${ITF_RECORDS}/itf_records.cpp"
    PROPERTIES COMPILE_DEFINITIONS ITF_WS_GAME=2000)
if(ITF_WITH_RECOMP_UI)
    set(ITF_MENU "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/menu")
    if(ANDROID)
        list(APPEND ITF_EXTRAS "${ITF_MENU}/itf_game_menu_android.c")
    else()
        list(APPEND ITF_EXTRAS "${ITF_MENU}/itf_game_menu.cpp" "${ITF_MENU}/menu.cpp"
            "${ITF_MENU}/menu_labels.cpp" "${ITF_MENU}/menu_settings.cpp")
        set_source_files_properties("${ITF_MENU}/itf_game_menu.cpp"
            PROPERTIES COMPILE_DEFINITIONS ITF_WS_GAME=2000)
    endif()
endif()

psxrecomp_add_game_runtime(psx-runtime
    PRELOADED_MODS_DIR "${PSX_PRELOADED_MODS}"
    # ENABLE_NETPLAY_IF_PRESENT
    # NETPLAY_LOBBY_URL "ws://netplay.retcomm.net:8765"
    # ENABLE_SETUP_WIZARD
    WINDOW_TITLE "International Track & Field 2"
    DEFAULT_GAME_CONFIG_PATH "game.toml"
    MAX_PLAYERS 5
    # LAUNCHER_BOXART "${CMAKE_CURRENT_SOURCE_DIR}/launcher_assets/img/boxart.tga"
    APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/psxrecomp.ico"
    # Spiel-C wird lokal aus der eigenen Disc erzeugt (tools/build_all.sh)
    # und NIE committet (CLAUDE.md, abweichend vom Upstream-Template).
    GEN_MARKER "generated/SLES_024.48_dispatch.c"
    GEN_FULL_GLOB "generated/SLES_024.48_full_*.c"
    # Event-Module aus VX161_E.BIN, vorab nativ übersetzt (aot/overlays.json).
    # generate erzeugt den Shard bei jedem Build aus der eigenen Disc.
    GAME_OVERLAY_STATIC_C "${CMAKE_CURRENT_SOURCE_DIR}/generated/overlays_static.c"
    # Touch-Tasten (Mod-Plugin itf.touch, mods/preloaded/packages/itf.input.touch), Spielmenü
    EXTRAS_SOURCES ${ITF_EXTRAS}
    # CODEGEN_SETUP_SOURCES — add with recomp-ui / wizard later
)

# MinGW-LTO bricht an der Overlay-Verteilerdatei ab (rund 37 000 statische
# Tabellen in einer Datei: „lto1: two or more sections for
# .gnu.lto_psx_ov_static_ranges_…“). Nur diese Datei ohne LTO übersetzen,
# der Rest bleibt mit LTO (docs/NOTES.md, Phase 7).
if(MINGW)
    set_source_files_properties(
        "${CMAKE_CURRENT_SOURCE_DIR}/generated/overlays_static.c"
        PROPERTIES COMPILE_OPTIONS "-fno-lto")
endif()

# Stage runtime configs next to the exe for direct build/ launches. Only copy
# files that exist — never fail POST_BUILD when game_options.toml is absent.
foreach(_PSX_RUNTIME_CONFIG game.toml game_options.toml)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_PSX_RUNTIME_CONFIG}")
        add_custom_command(TARGET psx-runtime POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/${_PSX_RUNTIME_CONFIG}"
                "$<TARGET_FILE_DIR:psx-runtime>/${_PSX_RUNTIME_CONFIG}"
            COMMENT "Staging ${_PSX_RUNTIME_CONFIG}"
            VERBATIM)
    endif()
endforeach()

# Tastaturbelegung für 2 Spieler (shared/input/keybinds.ini). Nur anlegen,
# wenn noch keine keybinds.ini neben der EXE liegt: die Runtime und recomp-ui
# schreiben Nutzeränderungen in dieselbe Datei.
add_custom_command(TARGET psx-runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND}
        -DSRC=${CMAKE_CURRENT_SOURCE_DIR}/../../shared/input/keybinds.ini
        -DDST=$<TARGET_FILE_DIR:psx-runtime>/keybinds.ini
        -P ${CMAKE_CURRENT_SOURCE_DIR}/../../tools/cmake/copy_if_missing.cmake
    COMMENT "Staging keybinds.ini (falls fehlend)"
    VERBATIM)

# Grafik-Presets beider Spiele (shared/graphics_presets.toml): keine
# Nutzerdatei, daher immer die aktuelle Fassung neben die EXE.
add_custom_command(TARGET psx-runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/../../shared/graphics_presets.toml
        $<TARGET_FILE_DIR:psx-runtime>/graphics_presets.toml
    COMMENT "Staging graphics_presets.toml"
    VERBATIM)
