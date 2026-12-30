// menu.h – Menü der Collection: Startseite und Einstellungsseiten. Der
// Launcher zeigt es als Hauptmenü, die Spiele als Spielmenü (itf_game_menu.cpp).
//
// Zeichnet ein MenuModel und meldet, was gewählt wurde. Das Menü kennt weder
// Spiele noch Dateien (menu_settings.h, main.cpp). Maße sind Anteile der
// Bildhöhe, der Inhalt sitzt in einem 16:9-Kasten in der Mitte.
//
// Bedienung: Maus, Tastatur und Gamepad teilen sich genau einen markierten
// Eintrag; das zuletzt benutzte Gerät bestimmt ihn.
#pragma once

#include "imgui.h"

#include <string>
#include <vector>

struct MenuEntry {
    std::string id, label, sub;
    bool dim = false;  // wählbar, aber noch nicht eingerichtet
};

struct MenuRow {
    enum Kind { Section, Choice, Slider, Button, Info, Keys, Progress, Record } kind = Info;
    std::string id, label;
    std::string value, value2;  // Keys: zwei Felder (Spieler 1 und 2)
    std::string help;
    bool enabled = true;
    float fraction = 0;  // Slider, Progress: 0..1
    std::string value3;  // Record: Bestleistung, Name (value2) und Datum; enabled = false: blass
};

struct MenuTab {
    std::string title;
    std::vector<MenuRow> rows;
};

struct MenuModel {
    std::vector<MenuEntry> home;
    std::vector<MenuTab> tabs;  // nur einer: Seite ohne Reiterwechsel
    std::vector<std::pair<std::string, std::string>> status;  // unten links
    std::string title;        // nicht leer: Spielmenü über dem laufenden Bild
    std::string message;      // letzte Meldung, statt der Zeilenerklärung
    std::string capture;      // nicht leer: Fenster „Taste drücken“
    std::string confirm = "A", back = "B", tab_prev = "LB", tab_next = "RB";  // Gamepad-Aufdruck
};

struct MenuEvent {
    enum Type { None, Activate, Change, Slide, Cancel, Close } type = None;
    std::string id;
    int dir = 0;         // Change: -1 / +1
    int column = 0;      // Keys: 0 oder 1
    float fraction = 0;  // Slide
};

enum class MenuDevice { Keyboard, Mouse, Gamepad };

struct MenuState {
    int page = -1;  // -1 = Startseite, sonst Reiter
    int mark = 0, home_mark = 0, column = 0;
    MenuDevice device = MenuDevice::Keyboard;
    // Nach Spielende oder Tastenabfrage: erst alles loslassen.
    bool wait_release = true;
    float lane_y = -1;  // Lage des Balkens (gleitet)
    bool dragging = false;
};

constexpr int kMenuFontSizes = 6;
struct MenuArt {
    ImFont* regular[kMenuFontSizes] = {};
    ImFont* bold[kMenuFontSizes] = {};
    ImTextureID background = 0, title = 0;
    ImVec2 background_size{2520, 1080}, title_size{1200, 330};
};

// Vor dem ersten Bild aufrufen. dir endet mit '/'.
void menu_load_fonts(MenuArt& art, const std::string& dir);
// Ein Bild des Menüs (zwischen NewFrame und Render).
MenuEvent menu_draw(MenuState& state, const MenuModel& model, const MenuArt& art);
// Hintergrund abgedunkelt, für die Assistenten. Liefert den freien Bereich.
void menu_backdrop(const MenuArt& art, ImVec2* pos, ImVec2* size);
