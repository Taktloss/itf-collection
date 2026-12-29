// android_page.cpp – siehe android_page.h.
#include "android_page.h"

namespace {

std::string phase_text(const AndroidGame& g) {
    if (g.phase == "generate") return "Disc wird gelesen";
    if (g.phase == "configure") return "Wird vorbereitet";
    if (g.phase == "build")
        return g.total > 0 ? "Wird gebaut, " + std::to_string(100 * g.done / g.total) + " %" : "Wird gebaut";
    if (g.phase == "android") return "App wird gepackt";
    if (g.phase == "done") return "Fertig";
    return g.phase.empty() ? "Wartet" : g.phase;
}

std::string device_text(const AndroidView& v) {
    if (const AndroidDevice* d = android_device(v)) return d->name.empty() ? d->serial : d->name;
    if (!v.devices_known) return "wird gesucht";
    if (v.devices.empty()) return "keins, per USB verbinden";
    const std::string& s = v.devices[0].state;
    if (s == "unauthorized") return "Anfrage am Gerät bestätigen";
    if (s == "no permissions") return "kein Zugriff, udev-Regeln fehlen";
    return "bitte neu verbinden";
}

}  // namespace

const AndroidDevice* android_device(const AndroidView& v) {
    const AndroidDevice* first = nullptr;
    for (const auto& d : v.devices) {
        if (!d.ready()) continue;
        if (d.serial == v.device) return &d;
        if (!first) first = &d;
    }
    return first;
}

void android_device_step(AndroidView& v, int dir) {
    std::vector<std::string> ready;
    int at = 0;
    const AndroidDevice* now = android_device(v);
    for (const auto& d : v.devices) {
        if (!d.ready()) continue;
        if (&d == now) at = (int)ready.size();
        ready.push_back(d.serial);
    }
    const int n = (int)ready.size();
    if (n) v.device = ready[(at + dir + n) % n];
}

MenuTab android_page(const AndroidView& v) {
    using K = MenuRow;
    MenuTab t{"ANDROID-APP", {}};
    t.rows.push_back({K::Section, "", "App mit deinen Spielen"});
    bool any = false;
    for (const auto& g : v.games) {
        any = any || g.disc_present;
        if (v.building && g.disc_present) {
            MenuRow r{K::Progress, "", g.title, phase_text(g)};
            r.fraction = g.phase == "done" ? 1.0f : g.phase == "build" && g.total > 0 ? (float)g.done / g.total : 0.0f;
            t.rows.push_back(r);
        } else {
            t.rows.push_back({K::Info, "", g.title, g.disc_present ? "kommt mit" : "Disc fehlt, kommt nicht mit"});
        }
    }
    int ready = 0;
    for (const auto& d : v.devices) ready += d.ready();
    const std::string how = "Zum Kopieren am Gerät USB-Debugging einschalten (Entwickleroptionen) und per Kabel verbinden.";
    t.rows.push_back({K::Info, "", "Fertige App", v.apk.empty() ? "noch keine" : v.apk});

    const bool need_tools = v.checked && !v.tools_ok;
    MenuRow build{K::Button, "build", "App bauen", v.apk.empty() ? "Bauen" : "Neu bauen"};
    build.help = "Beim ersten Mal dauert es etwa so lange wie das Einrichten am PC, danach geht es viel schneller.";
    build.enabled = any || v.building;
    if (!v.apk.empty() && v.devices_known && v.devices.empty()) build.help = how;
    if (!any) build.help = "Dafür braucht mindestens ein Spiel seine Disc.";
    else if (need_tools) build.value = "Werkzeuge laden", build.help = "Zum Bauen fehlt noch: " + v.tools_missing;
    else if (v.wrong_disc) build.value = "Trotzdem bauen", build.help = "Die Disc passt nicht zur bekannten Prüfsumme. Bei einem eigenen Abbild kann das trotzdem klappen.";
    else if (v.build_failed) build.help = "Das Bauen ist fehlgeschlagen" + (v.build_error.empty() ? "." : ": " + v.build_error);
    if (v.building) build.value = v.stopping ? "Wird abgebrochen ..." : "Abbrechen", build.help = "Du kannst die Seite verlassen, es wird weiter gebaut.";
    t.rows.push_back(build);
    if (v.build_failed && !v.building)
        t.rows.push_back({K::Button, "log", "Protokoll", "Öffnen", "", "Zeigt, was beim Bauen passiert ist."});

    t.rows.push_back({K::Section, "", "Aufs Handy oder Tablet"});
    t.rows.push_back({ready > 1 ? K::Choice : K::Info, "device", "Gerät", device_text(v)});
    const bool can = ready > 0 && !v.apk.empty() && !v.building;
    t.rows.push_back({K::Button, "push", "In den Ordner Download kopieren", v.copying ? "Wird kopiert ..." : "Kopieren", "",
                      "Danach am Gerät die Datei ITF-Collection.apk antippen. Beim ersten Start fragt die App nach deiner "
                      "Disc-Datei, sie muss auch aufs Gerät.", can});
    t.rows.push_back({K::Button, "install", "Direkt installieren", v.installing ? "Wird installiert ..." : "Installieren", "",
                      "Ohne Umweg über Download. Manche Geräte sperren das, zum Beispiel Xiaomi. Dann bitte kopieren.", can});
    t.rows.push_back({K::Button, "folder", "Auf anderem Weg", "Ordner öffnen", "",
                      "Zeigt die Datei ITF-Collection.apk, um sie von Hand zu kopieren. Nicht weitergeben, sie enthält Spielcode.", !v.apk.empty()});
    return t;
}
