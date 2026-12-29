// menu_settings.h – was das Hauptmenü einstellt, ohne Oberfläche.
//
// Liest und schreibt einzelne Werte in settings.toml und keybinds.ini (beide
// zeilenweise: [abschnitt], schlüssel = wert) und beschreibt die Zeilen der
// Einstellungsseiten. Alles andere in den Dateien bleibt zeichengleich.
#pragma once

#include <string>
#include <utility>
#include <vector>

// Wert, wie er in der Datei steht (mit Anführungszeichen), sonst "".
std::string ini_get(const std::string& text, const std::string& section, const std::string& key);
// Ersetzt die Zeile oder ergänzt Schlüssel und Abschnitt.
std::string ini_set(const std::string& text, const std::string& section, const std::string& key,
                    const std::string& value);

// Eine Zeile der Einstellungen mit festen Werten zum Durchschalten.
struct SettingOption {
    std::string value;  // wie in der Datei
    std::string label;
};
struct Setting {
    std::string id;  // zugleich Name der Menüzeile
    std::string section, key;
    std::string label, help;
    std::vector<SettingOption> options;
    int fallback = 0;         // gilt, wenn der Schlüssel fehlt
    std::string twin_key;     // bekommt denselben Wert (leer = keiner)
};
const std::vector<Setting>& picture_settings();
// Hämmer-Hilfe
const Setting& mash_setting();

struct PadInfo {
    std::string guid, name;
};
constexpr int kMenuPlayers = 5;
// Eingabegerät eines Spielers (0..4). Ein gespeichertes, gerade nicht
// angeschlossenes Gamepad bleibt wählbar.
Setting device_setting(int player, const std::vector<PadInfo>& pads, const std::string& settings);

// Index der gewählten Option, -1 = ein Wert, den das Menü nicht kennt.
int setting_index(const Setting& s, const std::string& settings);
std::string setting_label(const Setting& s, const std::string& settings);
// Schaltet um dir weiter (im Kreis).
std::string setting_step(const Setting& s, const std::string& settings, int dir);

int volume_get(const std::string& settings);
std::string volume_set(const std::string& settings, int volume);

// Tastatur: Spieler 0 oder 1, Aktion aus key_actions().
struct KeyAction {
    std::string key, label;
};
const std::vector<KeyAction>& key_actions();
std::string key_name(const std::string& keybinds, int player, const std::string& action);
// Legt die Taste (SDL-Name) auf eine Aktion. Bisherige Stellen der Taste
// werden frei. "None" leert das Feld.
std::string key_assign(const std::string& keybinds, int player, const std::string& action,
                       const std::string& name);
// Tasten, die die Runtime selbst braucht oder die Datei nicht darstellen kann.
bool key_reserved(const std::string& name);
