// android_page.h – Menüseite „Android-App“: baut die Zeilen aus dem Zustand.
//
// Kennt weder Prozesse noch Dateien (setup_android.h). Während etwas läuft,
// bleiben Zahl und Lage der Zeilen gleich, damit der Zeiger nicht springt.
#pragma once

#include "menu.h"

#include <string>
#include <vector>

struct AndroidGame {
    std::string id, title, disc;
    bool disc_present = false;
    std::string phase;  // Fortschritt beim Bauen, leer = noch nicht dran
    int done = 0, total = 0;
};

struct AndroidDevice {
    std::string serial, name, state;  // state wie bei adb; „device“ = bereit
    bool ready() const { return state == "device"; }
};

struct AndroidView {
    std::vector<AndroidGame> games;
    bool checked = false, tools_ok = false;
    std::string tools_missing;  // was fehlt, in Worten
    std::string apk;            // „heute 11:43, 89 MB“, leer = noch keine
    bool building = false, stopping = false, build_failed = false, wrong_disc = false;
    std::string build_error;
    bool devices_known = false;
    std::vector<AndroidDevice> devices;
    std::string device;         // gewählte Seriennummer
    bool copying = false, installing = false;
};

MenuTab android_page(const AndroidView& v);
// Gewähltes bereites Gerät, sonst das erste bereite, sonst nullptr.
const AndroidDevice* android_device(const AndroidView& v);
// Nächstes bereites Gerät in Richtung dir wählen.
void android_device_step(AndroidView& v, int dir);
