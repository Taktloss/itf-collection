// graphics_presets.h – Grafik-Presets im Launcher
// (docs/DECISIONS.md, „Grafik-Presets aus einer gemeinsamen Datei“).
//
// Liest shared/graphics_presets.toml, das neben jeder Spiel-EXE liegt, und
// schreibt ein gewähltes Preset in den [video]-Abschnitt der gemeinsamen
// settings.toml. Beim nächsten Start übernimmt das Spiel die Werte
// (shared_settings_apply). Dieselbe Datei liest die Menüzeile „Preset“ im
// Spiel (psxrecomp, graphics_presets.h) und die Android-Startseite.
//
// Der Leser kennt nur das Format dieser Datei: `order = [...]`, Tabellen
// [name] mit `label` und Schlüsseln, deren Werte Zeichenketten oder
// true/false sind.
#pragma once

#include <string>
#include <utility>
#include <vector>

struct LauncherPreset {
    std::string name;
    std::string label;
    // (Schlüssel aus [video], Wert wie in TOML geschrieben: "\"2x\"" oder "true")
    std::vector<std::pair<std::string, std::string>> values;
};

// Liest den Inhalt der Datei. Fehlerhafte Datei: leere Liste, *error gesetzt.
std::vector<LauncherPreset> graphics_presets_parse(const std::string& text, std::string* error);

// Index des ersten Presets, dessen Werte alle so in [video] von settings_toml
// stehen, sonst -1.
int graphics_presets_match(const std::vector<LauncherPreset>& presets,
                           const std::string& settings_toml);

// settings_toml mit den Werten des Presets in [video] (ersetzt vorhandene
// Zeilen, hängt fehlende an, legt [video] bei Bedarf an).
std::string graphics_presets_apply(const std::string& settings_toml, const LauncherPreset& preset);
