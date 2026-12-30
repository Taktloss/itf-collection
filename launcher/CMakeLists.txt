cmake_minimum_required(VERSION 3.20)
# Collection-Launcher: listet die Spiele, startet sie als eigene EXE.
# Enthält keinen Spielcode und darf öffentlich gebaut werden.
project(itf_collection_launcher LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Dear ImGui, stb und Schriften kommen aus dem recomp-ui-Submodule.
set(RECOMP_UI_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../recomp-ui" CACHE PATH "Path to recomp-ui")
set(RUI_THIRD "${RECOMP_UI_ROOT}/src/third_party")
if(NOT EXISTS "${RUI_THIRD}/imgui/imgui.h")
    message(FATAL_ERROR "recomp-ui fehlt: git submodule update --init --recursive")
endif()

find_package(SDL3 REQUIRED CONFIG)
find_package(OpenGL REQUIRED)
# zlib: Entpacken von Texturpaketen (ZIP). Die Spiele brauchen es ohnehin.
find_package(ZLIB REQUIRED)

set(JSON11_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../psxrecomp/runtime/third_party/json11")

# Bilder (docs/logo) als C-Array einbetten: App-Icon für Fenster und
# Desktop-Eintrag, Hintergrund und Schriftzug des Hauptmenüs.
set(GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated")
function(embed_image file header name source)
    add_custom_command(OUTPUT "${GENERATED}/${header}"
        COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/assets/${file} -DOUT=${GENERATED}/${header}
                -DNAME=${name} -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_png.cmake"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/${file}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_png.cmake"
        COMMENT "${file} einbetten"
        VERBATIM)
    set_property(SOURCE ${source} APPEND PROPERTY OBJECT_DEPENDS "${GENERATED}/${header}")
endfunction()
embed_image(itf-collection.png app_icon_data.h kAppIconPng src/app_icon.cpp)
embed_image(menu-bg.jpg menu_background_data.h kMenuBackground src/menu_art.cpp)
embed_image(menu-title.png menu_title_data.h kMenuTitle src/menu_art.cpp)
# Menü, das Launcher und Spiele gemeinsam nutzen.
set(SHARED_MENU "${CMAKE_CURRENT_SOURCE_DIR}/../shared/menu")
set(SHARED_RECORDS "${CMAKE_CURRENT_SOURCE_DIR}/../shared/records")
set(IMGUI_CORE ${RUI_THIRD}/imgui/imgui.cpp ${RUI_THIRD}/imgui/imgui_draw.cpp
    ${RUI_THIRD}/imgui/imgui_tables.cpp ${RUI_THIRD}/imgui/imgui_widgets.cpp)
add_executable(itf-collection
    src/main.cpp
    src/menu_art.cpp
    ${SHARED_MENU}/menu.cpp
    ${SHARED_MENU}/menu_labels.cpp
    ${SHARED_MENU}/menu_settings.cpp
    src/setup_events.cpp
    src/setup_logic.cpp
    src/setup_files.cpp
    src/app_icon.cpp
    src/setup_process.cpp
    src/setup_headless.cpp
    src/setup_wizard.cpp
    src/setup_android.cpp
    src/android_page.cpp
    src/records_page.cpp
    ${SHARED_RECORDS}/records.cpp
    src/setup_python.cpp
    src/sha256.cpp
    src/setup_download.cpp
    ${JSON11_DIR}/json11.cpp
    src/shared_settings.cpp
    src/graphics_presets.cpp
    src/texture_pack_rules.cpp
    src/texture_pack_import.cpp
    src/zip_reader.cpp
    ${IMGUI_CORE}
    ${RUI_THIRD}/imgui/backends/imgui_impl_sdl3.cpp
    ${RUI_THIRD}/imgui/backends/imgui_impl_opengl3.cpp
)
target_include_directories(itf-collection PRIVATE ${SHARED_MENU} ${SHARED_RECORDS} src "${CMAKE_CURRENT_BINARY_DIR}/generated" ${RUI_THIRD} ${RUI_THIRD}/imgui ${JSON11_DIR})
target_link_libraries(itf-collection PRIVATE SDL3::SDL3 OpenGL::GL ZLIB::ZLIB)
if(UNIX AND NOT APPLE AND NOT ANDROID)
    # Release-ZIP: SDL3 liegt neben dem Launcher unter lib/ (tools/make_release.py).
    # Fehlt der Ordner, gilt wie bisher die Systembibliothek.
    set_target_properties(itf-collection PROPERTIES BUILD_RPATH "\$ORIGIN/lib")
endif()
if(WIN32)
    set_target_properties(itf-collection PROPERTIES WIN32_EXECUTABLE ON)
    # EXE-Icon für Explorer und Desktop-Verknüpfung.
    enable_language(RC)
    target_sources(itf-collection PRIVATE src/itf-collection.rc)
endif()

# Schriften neben die EXE (OFL, siehe recomp-ui/assets/common/fonts).
set(_fonts "${RECOMP_UI_ROOT}/assets/common/fonts")
add_custom_command(TARGET itf-collection POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:itf-collection>/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${_fonts}/LatoLatin-Regular.ttf" "${_fonts}/LatoLatin-Bold.ttf" "${_fonts}/NOTICE.md"
        "$<TARGET_FILE_DIR:itf-collection>/fonts/"
    COMMENT "Schriften für den Launcher bereitstellen"
    VERBATIM)

# Test des Preset-Lesers gegen die echte shared/graphics_presets.toml.
add_executable(launcher_presets_test tests/test_graphics_presets.cpp src/graphics_presets.cpp)
target_include_directories(launcher_presets_test PRIVATE src)
target_compile_definitions(launcher_presets_test PRIVATE
    PRESETS_FILE="${CMAKE_CURRENT_SOURCE_DIR}/../shared/graphics_presets.toml")

# Hauptmenü: Werte und Bedienung (Maus, Tastatur, Gamepad) ohne Fenster.
add_executable(launcher_menu_test tests/test_menu.cpp ${SHARED_MENU}/menu.cpp ${SHARED_MENU}/menu_settings.cpp
               src/texture_pack_rules.cpp src/android_page.cpp
               src/records_page.cpp ${SHARED_RECORDS}/records.cpp
               ${IMGUI_CORE})
target_include_directories(launcher_menu_test PRIVATE src ${SHARED_MENU} ${SHARED_RECORDS} ${RUI_THIRD}/imgui)
target_compile_definitions(launcher_menu_test PRIVATE
    FONT_DIR="${RECOMP_UI_ROOT}/assets/common/fonts/"
    KEYBINDS_FILE="${CMAKE_CURRENT_SOURCE_DIR}/../shared/input/keybinds.ini")

# Spielmenü (shared/menu/itf_game_menu.cpp) mit nachgebauter Runtime: Eingaben
# über echte SDL-Ereignisse, auch Gamepad und gehaltene Tasten.
add_executable(launcher_game_menu_test tests/test_game_menu.cpp ${SHARED_MENU}/itf_game_menu.cpp
               ${SHARED_MENU}/menu.cpp ${SHARED_MENU}/menu_labels.cpp ${SHARED_MENU}/menu_settings.cpp
               ${IMGUI_CORE} ${RUI_THIRD}/imgui/backends/imgui_impl_opengl3.cpp)
target_include_directories(launcher_game_menu_test PRIVATE ${SHARED_MENU} ${RUI_THIRD}/imgui ${RUI_THIRD}/imgui/backends
                           ${CMAKE_CURRENT_SOURCE_DIR}/../psxrecomp/runtime/include)
target_compile_definitions(launcher_game_menu_test PRIVATE ITF_WS_GAME=2000
    FONT_DIR="${RECOMP_UI_ROOT}/assets/common/fonts/"
    KEYBINDS_FILE="${CMAKE_CURRENT_SOURCE_DIR}/../shared/input/keybinds.ini")
target_link_libraries(launcher_game_menu_test PRIVATE SDL3::SDL3 OpenGL::GL)

# Bestzeiten: Tabelle aus dem Spielspeicher, Vergleich, Textdatei.
add_executable(launcher_records_test tests/test_records.cpp ${SHARED_RECORDS}/records.cpp)
target_include_directories(launcher_records_test PRIVATE ${SHARED_RECORDS})

# Regeln des Texturpaket-Imports (Dateiauswahl, state.toml).
add_executable(launcher_texture_rules_test tests/test_texture_pack_rules.cpp src/texture_pack_rules.cpp)
target_include_directories(launcher_texture_rules_test PRIVATE src)

# ZIP-Leser, Import und Entfernen von Texturpaketen.
add_executable(launcher_texture_import_test tests/test_texture_pack_import.cpp
    src/texture_pack_import.cpp src/zip_reader.cpp src/texture_pack_rules.cpp)
target_include_directories(launcher_texture_import_test PRIVATE src ${RUI_THIRD})
target_link_libraries(launcher_texture_import_test PRIVATE ZLIB::ZLIB)

# Setup-Assistent: Logik ohne Oberfläche (Ereignisse, Befehle, Dateien).
add_executable(launcher_setup_test tests/test_setup.cpp src/setup_events.cpp src/setup_logic.cpp src/setup_files.cpp
               src/app_icon.cpp src/setup_process.cpp src/setup_python.cpp src/sha256.cpp src/zip_reader.cpp src/setup_download.cpp
               ${JSON11_DIR}/json11.cpp)
target_include_directories(launcher_setup_test PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated" ${JSON11_DIR})
target_link_libraries(launcher_setup_test PRIVATE SDL3::SDL3 ZLIB::ZLIB)
if(WIN32)
    # Verknüpfung auf dem Desktop (IShellLinkW), Python-Download (WinHTTP).
    target_link_libraries(launcher_setup_test PRIVATE ole32 uuid shell32 winhttp)
    target_link_libraries(itf-collection PRIVATE ole32 uuid shell32 winhttp)
endif()
