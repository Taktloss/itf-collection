// setup_files.h – Setup-Assistent: Dateien der Installation.
//
// Installation (siehe tools/itf_install.py): <wurzel>/play/games/<id>/ je Spiel,
// gemeinsame Einstellungen des Launchers in <wurzel>/play/config/.
#pragma once

#include <string>

// Erste Zeile von <game_dir>/disc.cfg ohne Zeilenende; leer, wenn es sie nicht gibt.
std::string read_disc_cfg(const std::string& game_dir);

// "Alte Installation übernehmen…": old_root ist der Ordner der alten Version
// (mit play/games/). Kopiert je Spiel die persönlichen Dateien (wie USER_PATHS
// in tools/itf_install.py, dazu keybinds.ini) und play/config/ nach new_root.
// Vorhandene Dateien im Ziel bleiben; die alte Installation bleibt unverändert.
struct MigrateResult {
    bool ok = false;
    int files = 0;        // kopierte Dateien
    std::string message;  // für die Oberfläche
};
MigrateResult migrate_install(const std::string& old_root, const std::string& new_root);

// Inhalt einer .desktop-Datei für den Launcher (Linux).
std::string desktop_entry(const std::string& exe, const std::string& icon);
// Linux: $XDG_DATA_HOME/applications (sonst ~/.local/share/applications)/itf-collection.desktop.
// Windows: "ITF Collection.lnk" auf dem Desktop. false bei Fehler.
bool create_shortcut(const std::string& exe);
