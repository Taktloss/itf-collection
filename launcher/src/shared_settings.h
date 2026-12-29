// shared_settings.h – gemeinsame Einstellungen beider Spiele
// (docs/DECISIONS.md, „Gemeinsame Einstellungen über den Launcher“).
//
// Die Runtime liest settings.toml, input.ini und keybinds.ini nur aus dem
// Ordner der Spiel-EXE. Der Launcher hält deshalb eine gemeinsame Fassung in
// <config>/ und gleicht ab:
//   vor dem Start   gemeinsame Werte -> Spielordner   (shared_settings_apply)
//   nach dem Ende   Spielordner -> gemeinsame Werte   (shared_settings_collect)
// Gemeinsam sind input.ini und keybinds.ini ganz sowie in settings.toml die
// Abschnitte [video], [audio], [hotkeys] und [controller] ohne die
// spieleigenen Schlüssel (Multitap, Pad-Modus). Alles andere (Disc, BIOS,
// Memory Cards, [runtime] …) bleibt beim Spiel.
#pragma once

#include <string>

// Textebene (ohne Dateizugriff, für Tests):
// Holt die gemeinsamen Teile aus einer settings.toml eines Spiels.
std::string shared_settings_extract(const std::string& game_toml);
// Setzt die gemeinsamen Teile in eine settings.toml eines Spiels ein.
std::string shared_settings_merge(const std::string& game_toml,
                                  const std::string& shared_toml);

// Dateiebene. config_dir und game_dir enden mit '/'. Fehler werden geloggt,
// ein Spiel startet trotzdem.
void shared_settings_apply(const std::string& config_dir, const std::string& game_dir);
void shared_settings_collect(const std::string& config_dir, const std::string& game_dir);
// Die gemeinsame settings.toml; fehlt sie noch, die gemeinsamen Teile aus der
// settings.toml von game_dir (leer, wenn es beide nicht gibt).
std::string shared_settings_load(const std::string& config_dir, const std::string& game_dir);
// Schreibt die gemeinsame settings.toml (Grafik-Preset im Launcher).
bool shared_settings_store(const std::string& config_dir, const std::string& text);
// Kleine Textdateien (keybinds.ini, state.toml). Schreiben über eine Nachbardatei.
bool text_file_read(const std::string& path, std::string& text);
bool text_file_write(const std::string& path, const std::string& text);
