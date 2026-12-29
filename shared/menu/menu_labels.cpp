// menu_labels.cpp – siehe menu_labels.h.
#include "menu_labels.h"

#include <SDL3/SDL.h>

std::string pad_label(int button, const char* fallback) {
    int n = 0;
    std::string out = fallback;
    SDL_JoystickID* ids = SDL_GetGamepads(&n);
    if (n > 0) {
        switch (SDL_GetGamepadButtonLabelForType(SDL_GetGamepadTypeForID(ids[0]), (SDL_GamepadButton)button)) {
        case SDL_GAMEPAD_BUTTON_LABEL_A: out = "A"; break;
        case SDL_GAMEPAD_BUTTON_LABEL_B: out = "B"; break;
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS: out = "Kreuz"; break;
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: out = "Kreis"; break;
        default: break;
        }
    }
    SDL_free(ids);
    return out;
}

std::string key_text(const std::string& name) {
    if (name == "None") return "-";
    const SDL_Scancode sc = SDL_GetScancodeFromName(name.c_str());
    const char* shown = sc == SDL_SCANCODE_UNKNOWN ? "" : SDL_GetKeyName(SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false));
    const std::string s = shown && *shown ? shown : name;
    static const char* const names[][2] = {{"Return", "Enter"}, {"Space", "Leertaste"}, {"Up", "Pfeil hoch"},
        {"Down", "Pfeil runter"}, {"Left", "Pfeil links"}, {"Right", "Pfeil rechts"}, {"Left Shift", "Umschalt links"},
        {"Right Shift", "Umschalt rechts"}, {"Left Ctrl", "Strg links"}, {"Right Ctrl", "Strg rechts"}};
    for (const auto& n : names)
        if (s == n[0]) return n[1];
    return s;
}
