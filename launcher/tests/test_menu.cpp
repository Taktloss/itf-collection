// Hauptmenü: Werte in settings.toml/keybinds.ini/state.toml und Bedienung mit
// Tastatur, Gamepad und Maus. ImGui läuft ohne Fenster und ohne Grafik.
#include "android_page.h"
#include "imgui.h"
#include "menu.h"
#include "menu_settings.h"
#include "records_page.h"
#include "texture_pack_rules.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok    " : "FEHLER", what);
    if (!ok) failures++;
}

static MenuState st;
static MenuModel model;
static MenuArt art;

static MenuEvent frame() {
    ImGui::GetIO().DeltaTime = 1.0f / 60;
    ImGui::NewFrame();
    const MenuEvent ev = menu_draw(st, model, art);
    ImGui::Render();
    return ev;
}
static MenuEvent tap(ImGuiKey k) {
    ImGui::GetIO().AddKeyEvent(k, true);
    const MenuEvent ev = frame();
    ImGui::GetIO().AddKeyEvent(k, false);
    frame();
    return ev;
}
static void move(float x, float y) {  // in 720er Einheiten des 16:9-Kastens
    ImGuiIO& io = ImGui::GetIO();
    const float h = std::min(io.DisplaySize.y, io.DisplaySize.x * 9 / 16), u = h / 720;
    io.AddMousePosEvent((io.DisplaySize.x - h * 16 / 9) / 2 + x * u, (io.DisplaySize.y - h) / 2 + y * u);
    frame();
}
static MenuEvent click(float x, float y) {
    move(x, y);
    ImGui::GetIO().AddMouseButtonEvent(0, true);
    const MenuEvent ev = frame();
    ImGui::GetIO().AddMouseButtonEvent(0, false);
    frame();
    return ev;
}
static void reset(int page = -1) {
    st = MenuState();
    st.page = page;
    model.message.clear();
    model.capture.clear();
    frame();
    frame();
}

static void test_values() {
    const std::string toml = "# Kopf\n[video]\nvsync = \"on\"  # fest\nfullscreen        = 0\n\n[audio]\nvolume = 80\n";
    check(ini_get(toml, "video", "vsync") == "\"on\"", "Wert mit Kommentar");
    check(ini_get(toml, "audio", "vsync").empty(), "Schlüssel nur im eigenen Abschnitt");
    std::string t = ini_set(toml, "video", "fullscreen", "1");
    check(ini_get(t, "video", "fullscreen") == "1" && t.find("# Kopf") == 0, "Wert ersetzt, Rest bleibt");
    t = ini_set(toml, "video", "scanlines", "true");
    check(t.find("scanlines") < t.find("[audio]"), "neuer Schlüssel im richtigen Abschnitt");
    check(ini_get(ini_set("", "controller", "pulse_stretch", "2"), "controller", "pulse_stretch") == "2", "neue Datei");
    check(volume_get(toml) == 80 && volume_get("") == 100 && volume_get(volume_set(toml, 140)) == 100, "Lautstärke");

    for (const auto& s : picture_settings()) {
        std::string cur;
        bool all = true;
        for (size_t i = 0; i < s.options.size(); i++) {
            cur = setting_step(s, cur, 1);
            all = all && setting_index(s, cur) == (int)((s.fallback + 1 + i) % s.options.size());
        }
        check(all && setting_index(s, setting_step(s, cur, -1)) >= 0, ("durchschalten: " + s.id).c_str());
        if (!s.twin_key.empty())
            check(ini_get(cur, s.section, s.key) == ini_get(cur, s.section, s.twin_key), "Zwillingsschlüssel gleich");
    }
    const std::string odd = "[video]\npost_shader = \"builtin:fsr:quality\"\n";
    for (const auto& s : picture_settings())
        if (s.id == "sharpen") check(setting_index(s, odd) == -1 && setting_label(s, odd) == "Eigene", "unbekannter Wert heißt Eigene");

    const std::vector<PadInfo> pads = {{"abc", "Pad"}};
    check(setting_label(device_setting(0, pads, ""), "") == "Automatisch", "Spieler 1 ab Werk automatisch");
    check(setting_label(device_setting(1, pads, ""), "") == "Aus", "Spieler 2 ab Werk aus");
    const std::string gone = "[controller]\np2_device = \"xyz\"\n";
    check(setting_label(device_setting(1, pads, gone), gone) == "Gamepad (nicht verbunden)", "fehlendes Gamepad bleibt wählbar");
}

static void test_keybinds() {
    std::ifstream f(KEYBINDS_FILE);
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string k = ss.str();
    check(key_name(k, 0, "square") == "Z" && key_name(k, 1, "square") == "J", "Belegung gelesen");
    std::string t = key_assign(k, 0, "square", "J");
    check(key_name(t, 0, "square") == "J" && key_name(t, 1, "square") == "None", "Taste gehört zu einer Aktion");
    t = key_assign(k, 1, "up", "Keypad 8");
    check(ini_get(t, "player2", "ls_up") == "Keypad 8", "Stick folgt der Richtung");
    t = key_assign(k, 0, "start", "W");
    check(key_name(t, 0, "up") == "None" && ini_get(t, "player1", "ls_up") == "None", "Richtung samt Stick frei");
    check(t.find("# Tastaturbelegung") == 0 && ini_get(t, "player3", "l3") == "F13", "Kommentare und Spieler 3 bleiben");
    check(key_reserved("Tab") && key_reserved("F10") && key_reserved(",") && !key_reserved("G"), "gesperrte Tasten");
}

static void test_widescreen() {
    check(mod_state_widescreen("").empty(), "Breitbild ab Werk aus");
    std::string s = mod_state_set_hd_textures("", true, "1.0.0");
    s = mod_state_set_widescreen(s, "16:10", "1.0.0");
    check(mod_state_widescreen(s) == "16:10", "Breitbild gemerkt");
    check(s.find("hd-textures") != std::string::npos, "Texturpaket bleibt an");
    const std::string twice = mod_state_set_widescreen(s, "auto", "1.0.0");
    check(mod_state_widescreen(twice) == "auto" && twice.find("16:10") == std::string::npos, "nur ein Satz");
    const std::string off = mod_state_set_widescreen(twice, "", "1.0.0");
    check(mod_state_widescreen(off).empty() && off == mod_state_set_hd_textures("", true, "1.0.0"), "aus lässt den Rest zeichengleich");
}

static void test_navigation(bool pad) {
    const ImGuiKey up = pad ? ImGuiKey_GamepadDpadUp : ImGuiKey_UpArrow, down = pad ? ImGuiKey_GamepadDpadDown : ImGuiKey_DownArrow;
    const ImGuiKey left = pad ? ImGuiKey_GamepadDpadLeft : ImGuiKey_LeftArrow, right = pad ? ImGuiKey_GamepadDpadRight : ImGuiKey_RightArrow;
    const ImGuiKey take = pad ? ImGuiKey_GamepadFaceDown : ImGuiKey_Enter, back = pad ? ImGuiKey_GamepadFaceRight : ImGuiKey_Escape;
    const ImGuiKey next = pad ? ImGuiKey_GamepadR1 : ImGuiKey_E, prev = pad ? ImGuiKey_GamepadL1 : ImGuiKey_Q;
    std::printf("-- %s\n", pad ? "Gamepad" : "Tastatur");
    reset();
    check(tap(down).type == MenuEvent::None && st.home_mark == 1, "runter");
    tap(up); tap(up);
    check(st.home_mark == 2, "oben geht es unten weiter");
    MenuEvent ev = tap(take);
    check(ev.type == MenuEvent::Activate && ev.id == "quit", "Eintrag nehmen");
    check(tap(back).type == MenuEvent::None && st.page == -1, "Zurück auf der Startseite beendet nicht");
    check(st.device == (pad ? MenuDevice::Gamepad : MenuDevice::Keyboard), "Gerät erkannt");
    tap(next);
    check(st.page == 0 && st.mark == 1, "Reiter öffnen, Überschrift übersprungen");
    ev = tap(right);
    check(ev.type == MenuEvent::Change && ev.id == "a" && ev.dir == 1 && st.mark == 1, "rechts ändert, Zeiger bleibt");
    ev = tap(left);
    check(ev.type == MenuEvent::Change && ev.dir == -1, "links ändert zurück");
    check(tap(down).type == MenuEvent::None && st.mark == 3, "Blättern ändert nichts, gesperrte Zeile übersprungen");
    ev = tap(right);
    check(ev.type == MenuEvent::Change && ev.id == "vol", "Regler");
    tap(next);
    check(st.page == 1 && st.mark == 0, "nächster Reiter");
    tap(right);
    ev = tap(take);
    check(ev.type == MenuEvent::Activate && ev.id == "key:x" && ev.column == 1, "Feld von Spieler 2");
    tap(next);
    check(st.page == 0, "nach dem letzten Reiter der erste");
    tap(prev);
    check(st.page == 1, "Reiter zurück");
    check(tap(back).type == MenuEvent::Cancel && st.page == -1, "Zurück zur Startseite");
}

static void test_mouse(float w, float h) {
    std::printf("-- Maus %.0fx%.0f\n", w, h);
    ImGui::GetIO().DisplaySize = ImVec2(w, h);
    ImGui::GetIO().AddMousePosEvent(-1000, -1000);
    reset();
    const float top = 288 + 14;
    MenuEvent ev = click(200, top + 72 + 30);
    check(ev.type == MenuEvent::Activate && ev.id == "settings", "Klick auf Eintrag");
    tap(ImGuiKey_UpArrow);
    frame();
    check(st.home_mark == 0, "ruhende Maus holt den Zeiger nicht zurück");
    check(click(1000, 200).type == MenuEvent::None, "Klick daneben tut nichts");
    reset(0);
    // Karte: links 150, oben 98, Zeile 40 hoch; Regler ab 682
    ev = click(700, 98 + 10 + 40 + 20);
    check(ev.type == MenuEvent::Change && ev.dir == -1, "Pfeil links");
    ev = click(1090, 98 + 10 + 40 + 20);
    check(ev.type == MenuEvent::Change && ev.dir == 1, "Pfeil rechts");
    check(click(200, 98 + 10 + 40 + 20).type == MenuEvent::None, "Klick auf den Namen ändert nichts");
    click(700, 98 + 10 + 80 + 20);
    check(st.mark != 2, "gesperrte Zeile nicht wählbar");
    ev = click(682 + 12 + (420 - 96) / 2.0f, 98 + 10 + 120 + 20);
    check(ev.type == MenuEvent::Slide && ev.fraction > .48f && ev.fraction < .52f, "Regler auf die Mitte");
    ev = click(1215, 688);
    check(ev.type == MenuEvent::Cancel && st.page == -1, "Klick auf Zurück");
}

static void test_game_menu() {
    std::printf("-- Spielmenü\n");
    ImGui::GetIO().DisplaySize = ImVec2(1280, 720);
    model.title = "SPIEL";
    for (ImGuiKey k : {ImGuiKey_Escape, ImGuiKey_GamepadFaceRight}) {
        reset(0);
        check(tap(k).type == MenuEvent::Cancel && st.page == -1, "Zurück führt erst zur Startseite");
        check(tap(k).type == MenuEvent::Close, "dann zurück ins Spiel");
    }
    reset();
    check(click(1215, 688).type == MenuEvent::Close, "Klick auf Weiterspielen");
    model.title.clear();
    reset();
    check(tap(ImGuiKey_Escape).type == MenuEvent::None, "Hauptmenü schließt nicht mit Esc");
}

static void test_guards() {
    std::printf("-- Sperren\n");
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1280, 720);
    // Nach Spielende noch gedrückt: darf nicht gleich wieder starten.
    reset();
    st.wait_release = true;
    io.AddKeyEvent(ImGuiKey_GamepadFaceDown, true);
    bool fired = false;
    for (int i = 0; i < 90; i++) fired = fired || frame().type != MenuEvent::None;
    io.AddKeyEvent(ImGuiKey_GamepadFaceDown, false);
    frame(); frame();
    check(!fired, "gehaltene Taste löst nichts aus");
    check(tap(ImGuiKey_GamepadFaceDown).type == MenuEvent::Activate, "nach dem Loslassen wieder");
    // Gehaltenes Enter startet nur einmal.
    reset();
    int count = 0;
    io.AddKeyEvent(ImGuiKey_Enter, true);
    for (int i = 0; i < 90; i++) count += frame().type == MenuEvent::Activate;
    io.AddKeyEvent(ImGuiKey_Enter, false);
    frame();
    check(count == 1, "gehaltenes Enter zählt einmal");
    reset(1);
    model.capture = "Taste drücken";
    check(tap(ImGuiKey_DownArrow).type == MenuEvent::None && st.mark == 0, "Tastenabfrage sperrt das Menü");
    check(tap(ImGuiKey_GamepadFaceRight).type == MenuEvent::Cancel && st.page == 1, "B bricht die Abfrage ab");
    model.capture.clear();
    // Nur ein Spiel, keine Seiten
    MenuModel full = model;
    model.home = {{"play:x", "EINS", ""}, {"quit", "BEENDEN", ""}};
    model.tabs.clear();
    st = MenuState();
    st.home_mark = 7;
    frame(); frame();
    check(st.home_mark == 1 && tap(ImGuiKey_E).type == MenuEvent::None && st.page == -1, "kürzere Liste, keine Reiter");
    model = full;
}

static const MenuRow* row(const MenuTab& t, const std::string& id) {
    for (const auto& r : t.rows)
        if (r.id == id) return &r;
    return nullptr;
}

static void test_android() {
    std::printf("-- Android-App\n");
    ImGui::GetIO().DisplaySize = ImVec2(1280, 720);
    ImGui::GetIO().AddMousePosEvent(-1000, -1000);
    const MenuModel full = model;
    AndroidView v;
    v.games = {{"itf1996", "Eins", "/a.cue", true}, {"itf2000", "Zwei", "", false}};
    MenuTab t = android_page(v);
    check(row(t, "build")->enabled && !row(t, "push")->enabled && !row(t, "folder")->enabled, "am Anfang nur Bauen");
    check(t.rows[2].value.find("Disc fehlt") == 0, "Spiel ohne Disc wird genannt");
    v.checked = true;
    v.tools_missing = "JDK";
    t = android_page(v);
    check(row(t, "build")->enabled && row(t, "build")->value == "Werkzeuge laden" &&
          row(t, "build")->help.find("JDK") != std::string::npos, "fehlende Werkzeuge");
    v.tools_ok = true;
    v.apk = "heute 11:43, 89 MB";
    v.devices_known = true;
    check(row(android_page(v), "build")->help.find("USB-Debugging") != std::string::npos, "ohne Gerät: was zu tun ist");
    v.devices = {{"A", "", "unauthorized"}};
    t = android_page(v);
    check(row(t, "device")->value == "Anfrage am Gerät bestätigen" && !row(t, "push")->enabled, "nicht freigegebenes Gerät");
    v.devices.push_back({"B", "Pixel 9", "device"});
    t = android_page(v);
    check(row(t, "device")->kind == MenuRow::Info && row(t, "device")->value == "Pixel 9" && row(t, "push")->enabled,
          "bereites Gerät");
    v.devices.push_back({"C", "Xiaomi Pad 6", "device"});
    check(row(android_page(v), "device")->kind == MenuRow::Choice, "mehrere Geräte zur Wahl");
    android_device_step(v, 1);
    check(android_device(v)->serial == "C", "Gerät wechseln überspringt gesperrte");
    android_device_step(v, 1);
    check(android_device(v)->serial == "B", "und beginnt von vorn");
    v.device = "C";
    v.devices.pop_back();
    check(android_device(v)->serial == "B", "abgezogenes Gerät: das andere gilt");

    // Bedienung: eigene Seite ohne Reiterwechsel, der Zeiger bleibt beim Bauen stehen.
    for (bool pad : {false, true}) {
        v.building = false;
        model.tabs = {android_page(v)};
        reset(0);
        MenuEvent ev = tap(pad ? ImGuiKey_GamepadFaceDown : ImGuiKey_Enter);
        check(ev.type == MenuEvent::Activate && ev.id == "build", "erster Druck baut");
        const int mark = st.mark;
        tap(pad ? ImGuiKey_GamepadR1 : ImGuiKey_E);
        check(st.page == 0 && st.mark == mark, "kein Reiterwechsel");
        v.building = true;
        v.games[0].phase = "build";
        v.games[0].done = 30;
        v.games[0].total = 120;
        model.tabs = {android_page(v)};
        frame();
        check(model.tabs[0].rows[1].kind == MenuRow::Progress && model.tabs[0].rows[1].value == "Wird gebaut, 25 %" &&
              model.tabs[0].rows[1].fraction == .25f, "Fortschritt");
        ev = tap(pad ? ImGuiKey_GamepadFaceDown : ImGuiKey_Enter);
        check(st.mark == mark && ev.id == "build" && model.tabs[0].rows[mark].value == "Abbrechen", "zweiter Druck bricht ab");
        tap(pad ? ImGuiKey_GamepadDpadDown : ImGuiKey_DownArrow);
        check(st.mark > mark && model.tabs[0].rows[st.mark].id == "folder", "beim Bauen kein Kopieren");
        check(tap(pad ? ImGuiKey_GamepadFaceRight : ImGuiKey_Escape).type == MenuEvent::Cancel && st.page == -1, "zurück");
    }
    v.building = false;
    v.wrong_disc = true;
    check(row(android_page(v), "build")->value == "Trotzdem bauen", "fremdes Abbild");
    v.wrong_disc = false;
    v.build_failed = true;
    v.build_error = "Zu wenig Platz";
    t = android_page(v);
    check(row(t, "log") && row(t, "build")->help.find("Zu wenig Platz") != std::string::npos, "Fehler mit Grund und Protokoll");

    // Fünf Einträge auf der Startseite: enger, jeder anklickbar.
    model = full;
    model.home = {{"1", "A", ""}, {"2", "B", ""}, {"3", "C", ""}, {"4", "D", ""}, {"5", "E", ""}};
    reset();
    check(click(200, 288 + 4 * 60 + 24).id == "5", "fünfter Eintrag");
    model = full;
}

static void test_records() {
    std::printf("-- Bestzeiten\n");
    ImGui::GetIO().DisplaySize = ImVec2(1280, 720);
    ImGui::GetIO().AddMousePosEvent(-1000, -1000);
    const MenuModel full = model;
    RecordsView one{&record_game_1996(), {}, false}, two{&record_game_2000(), {}, true};
    two.book.events.resize(12);
    two.book.events[0] = {88200, "ANNA", "30.12.2026"};
    two.book.scores = {{1519, "ANNA", "30.12.2026"}};
    check(records_pages({one}).size() == 2, "ein Spiel: nur seine Reiter");
    model.tabs = records_pages({one, two});
    check(model.tabs.size() == 4 && model.tabs[0].rows[1].value == "9,85 s" && !model.tabs[0].rows[1].enabled &&
          model.tabs[0].rows[1].value2 == "noch zu schlagen", "ohne Rekord die Vorgabe, blass");
    check(model.tabs[2].rows[1].value == "8,82 s" && model.tabs[2].rows[1].enabled && model.tabs[2].rows[1].value2 == "ANNA", "eigener Rekord");
    for (ImGuiKey k : {ImGuiKey_E, ImGuiKey_GamepadR1}) {
        reset(0);
        check(tap(ImGuiKey_Enter).type == MenuEvent::None && tap(ImGuiKey_DownArrow).type == MenuEvent::None, "ohne Datei nichts zu wählen");
        tap(k);
        tap(k);
        check(st.page == 2, "Reiter wechseln");
        const MenuEvent ev = tap(k == ImGuiKey_E ? ImGuiKey_Enter : ImGuiKey_GamepadFaceDown);
        check(ev.type == MenuEvent::Activate && ev.id == "records:itf2000", "Textdatei öffnen");
        tap(k == ImGuiKey_E ? ImGuiKey_Escape : ImGuiKey_GamepadFaceRight);
        check(st.page == -1, "zurück zur Startseite");
    }
    model = full;
}

int main() {
    test_values();
    test_keybinds();
    test_widescreen();

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 720);
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    menu_load_fonts(art, FONT_DIR);
    unsigned char* px;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
    io.Fonts->SetTexID((ImTextureID)1);
    for (int cp : {0xC4, 0xDF, 0xFC, 0x2013, 0x201E})
        check(art.regular[0]->FindGlyphNoFallback((ImWchar)cp) != nullptr, "Zeichen in der Schrift");

    using K = MenuRow;
    model.home = {{"play:x", "EINS", "1996"}, {"settings", "EINSTELLUNGEN", ""}, {"quit", "BEENDEN", ""}};
    model.tabs = {{"BILD", {{K::Section, "", "Bild"}, {K::Choice, "a", "A", "An"}, {K::Button, "off", "Aus", "x", "", "", false},
                            {K::Slider, "vol", "Ton", "50 %", "", "", true, .5f}}},
                  {"TASTEN", {{K::Keys, "key:x", "X", "Y", "J"}, {K::Info, "", "Nur Text", "x"}}}};
    test_navigation(false);
    test_navigation(true);
    test_mouse(1280, 720);
    test_mouse(854, 480);
    test_mouse(3440, 1440);
    test_game_menu();
    test_guards();
    test_android();
    test_records();
    ImGui::DestroyContext();
    std::printf("%d Fehler\n", failures);
    return failures ? 1 : 0;
}
