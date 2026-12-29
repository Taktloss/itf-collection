// menu_labels.h – Aufdruck von Tasten und Gamepad-Knöpfen (SDL3).
#pragma once

#include <string>

// Knopf (SDL_GamepadButton) des ersten Gamepads, sonst fallback.
std::string pad_label(int button, const char* fallback);
// Aufdruck der Taste auf der Tastatur des Spielers (keybinds.ini nennt die Lage).
std::string key_text(const std::string& name);
