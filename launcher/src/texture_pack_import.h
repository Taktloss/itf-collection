// texture_pack_import.h – Texturpaket importieren und entfernen
// (docs/superpowers/specs/2026-12-08-texturpaket-import-design.md).
//
// Ziel ist der Standardordner der psxrecomp-Runtime:
// <game_dir>/mods/texture-packs/<serial>/ mit replacements/, dumps/ und
// config.yaml. dumps/ bleibt immer unberührt.
#pragma once

#include <cstddef>
#include <functional>
#include <string>

using ImportProgress = std::function<void(size_t done, size_t total)>;

// source: ZIP-Datei (Endung .zip, Schreibweise egal) oder Ordner. Schaltet
// das Mod „HD Texture Packs“ mit Ersatzbildern ein. Bei Fehler bleibt ein
// vorhandenes Paket unverändert. image_count (optional): übernommene Bilder.
bool texture_pack_import(const std::string& source, const std::string& game_dir,
                         const std::string& serial, const ImportProgress& progress,
                         std::string& error, size_t* image_count = nullptr);
// Löscht replacements/ und config.yaml und schaltet das Mod aus.
bool texture_pack_remove(const std::string& game_dir, const std::string& serial,
                         std::string& error);
// replacements/ enthält mindestens ein Bild.
bool texture_pack_present(const std::string& game_dir, const std::string& serial);
// Name des Versionsordners unter mods/bundled/psx.enhancement.hd-textures/, sonst leer.
std::string hd_textures_bundled_version(const std::string& game_dir);
// Dasselbe für ein beliebiges mitgeliefertes Mod-Paket.
std::string bundled_version(const std::string& game_dir, const std::string& package);
