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

# App-Icon (docs/logo): PNG als C-Array einbetten, für Fenster und Desktop-Eintrag.
set(APP_ICON_PNG "${CMAKE_CURRENT_SOURCE_DIR}/assets/itf-collection.png")
set(APP_ICON_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated/app_icon_data.h")
add_custom_command(OUTPUT "${APP_ICON_HEADER}"
    COMMAND ${CMAKE_COMMAND} -DIN=${APP_ICON_PNG} -DOUT=${APP_ICON_HEADER} -DNAME=kAppIconPng
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_png.cmake"
    DEPENDS "${APP_ICON_PNG}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_png.cmake"
    COMMENT "App-Icon einbetten"
    VERBATIM)
set_source_files_properties(src/app_icon.cpp PROPERTIES OBJECT_DEPENDS "${APP_ICON_HEADER}")
add_executable(itf-collection
    src/main.cpp
    src/setup_events.cpp
    src/setup_logic.cpp
    src/setup_files.cpp
    src/app_icon.cpp
    src/setup_process.cpp
    src/setup_headless.cpp
    src/setup_wizard.cpp
    src/setup_android.cpp
    src/setup_python.cpp
    src/sha256.cpp
    src/setup_download.cpp
    ${JSON11_DIR}/json11.cpp
    src/shared_settings.cpp
    src/graphics_presets.cpp
    src/texture_pack_rules.cpp
    src/texture_pack_import.cpp
    src/zip_reader.cpp
    ${RUI_THIRD}/imgui/imgui.cpp
    ${RUI_THIRD}/imgui/imgui_draw.cpp
    ${RUI_THIRD}/imgui/imgui_tables.cpp
    ${RUI_THIRD}/imgui/imgui_widgets.cpp
    ${RUI_THIRD}/imgui/backends/imgui_impl_sdl3.cpp
    ${RUI_THIRD}/imgui/backends/imgui_impl_opengl3.cpp
)
target_include_directories(itf-collection PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated" ${RUI_THIRD} ${RUI_THIRD}/imgui ${JSON11_DIR})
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
