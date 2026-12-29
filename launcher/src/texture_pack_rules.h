// texture_pack_rules.h – Regeln für den Texturpaket-Import
// (docs/superpowers/specs/2026-12-08-texturpaket-import-design.md).
//
// Reine Logik ohne Dateisystem: welche Dateien eines Pakets übernommen
// werden und wie mods/state.toml das Mod „HD Texture Packs“ ein- oder
// ausschaltet. Dieselben Regeln hat die Android-App in
// TexturePackImport.java; beide Tests prüfen dieselben Fälle.
#pragma once

#include <string>
#include <vector>

struct PackCopy {
    std::string source;  // Pfad in der Quelle, wie übergeben
    std::string target;  // relativ zum Paketstamm, '/'-getrennt
};

// Wählt aus allen Dateipfaden der Quelle ('/' oder '\\' getrennt) die Kopien.
// false + error bei absolutem Pfad, Segment "..", keinem einzigen Bild.
bool texture_pack_plan(const std::vector<std::string>& paths,
                       std::vector<PackCopy>& copies, std::string& error);

// Ersetzt in state.toml alle Sätze von psx.enhancement.hd-textures und hängt
// bei enabled einen frischen Satz an (Ersatzbilder an, Dump aus). Alles
// andere bleibt zeichengleich.
std::string mod_state_set_hd_textures(const std::string& state_text, bool enabled,
                                      const std::string& version);

// Dasselbe für das Mod „Widescreen“ (itf.enhancement.widescreen). aspect ist
// "16:9", "16:10" oder "auto"; leer schaltet es aus.
std::string mod_state_set_widescreen(const std::string& state_text, const std::string& aspect,
                                     const std::string& version);
// Gewähltes Seitenverhältnis, leer = Mod aus.
std::string mod_state_widescreen(const std::string& state_text);
