// mash_meter – misst echtes Hämmern und schätzt verlorene Drücke.
//
// Zeichnet SDL-Events für zwei Hämmertasten mit Nanosekunden-Zeitstempeln auf
// (Tastatur: Z = □, S = ○ wie in keybinds.ini; Gamepad: West = □, Ost = ○)
// und simuliert dann, was davon ankommt:
//   - Runtime tastet den Zustand mit 50 Hz ab (einmal pro VBlank),
//   - ITF liest davon nur jeden 2. Wert (25 Hz, gemessen in Phase 5),
//   - zum Vergleich: Spiel liest jeden Frame (50 Hz),
//   - Gegenmaßnahme „Pulsdehnung“: jeder Druck mind. 2 Frames an, 2 Frames aus.
// Die Phase der Abtastung ist zufällig, daher wird über alle Phasen gemittelt.
//
// Aufruf: mash_meter [<ausgabe.json>] [--seconds N]
//   Pro Gerät (Tastatur, Gamepad) eine Messung: Taste drücken startet sie,
//   nach N Sekunden (Standard 10) endet sie. ESC beendet das Programm.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

constexpr Uint64 kFrameNs = 20000000ull;  // PAL 50 Hz

struct Ev { Uint64 t; int button; bool down; };   // button 0 = □, 1 = ○
struct Press { Uint64 down, up; int button; };

struct Session {
    std::string device;
    std::vector<Ev> events;
    Uint64 start = 0;
    bool running = false, done = false;
};

std::vector<Press> to_presses(const std::vector<Ev>& ev) {
    std::vector<Press> out;
    Uint64 open[2] = {0, 0};
    bool is_down[2] = {false, false};
    for (const auto& e : ev) {
        if (e.down && !is_down[e.button]) { is_down[e.button] = true; open[e.button] = e.t; }
        else if (!e.down && is_down[e.button]) {
            is_down[e.button] = false;
            out.push_back({open[e.button], e.t, e.button});
        }
    }
    return out;
}

bool held_at(const std::vector<Press>& p, int button, Uint64 t) {
    for (const auto& x : p)
        if (x.button == button && x.down <= t && t < x.up) return true;
    return false;
}

// Zählt steigende Flanken, die ein Leser sieht, der alle `every` Frames
// den bei Frame-Beginn abgetasteten Zustand liest. Gemittelt über Phasen.
double seen_presses(const std::vector<Press>& p, Uint64 t0, Uint64 t1, int every) {
    const Uint64 period = kFrameNs * (Uint64)every;
    const int steps = 40;
    double sum = 0;
    for (int s = 0; s < steps; s++) {
        const Uint64 phase = period * (Uint64)s / steps;
        int seen = 0;
        bool prev[2] = {false, false};
        for (Uint64 t = t0 + phase; t < t1 + 500000000ull; t += period) {
            for (int b = 0; b < 2; b++) {
                const bool h = held_at(p, b, t);
                if (h && !prev[b]) seen++;
                prev[b] = h;
            }
        }
        sum += seen;
    }
    return sum / steps;
}

// Pulsdehnung: Runtime erfasst jeden Druck per Event und gibt ihn als
// Frame-Puls aus (mind. 2 Frames an, 2 Frames aus, Rückstau max. 4).
double seen_with_stretch(const std::vector<Press>& p, Uint64 t0, Uint64 t1) {
    const int steps = 40;
    double sum = 0;
    for (int s = 0; s < steps; s++) {
        const Uint64 phase = 2 * kFrameNs * (Uint64)s / steps;
        int seen = 0;
        for (int b = 0; b < 2; b++) {
            std::vector<Uint64> downs;
            for (const auto& x : p) if (x.button == b) downs.push_back(x.down);
            std::sort(downs.begin(), downs.end());
            size_t next = 0;
            int pending = 0, on_left = 0, off_left = 0;
            bool out = false, prev_read = false;
            int frame = 0;
            for (Uint64 t = t0 + phase; t < t1 + 500000000ull; t += kFrameNs, frame++) {
                while (next < downs.size() && downs[next] <= t) { pending = std::min(pending + 1, 4); next++; }
                if (out) { if (--on_left <= 0) { out = false; off_left = 2; } }
                else if (off_left > 0) off_left--;
                if (!out && off_left == 0 && pending > 0) { out = true; on_left = 2; pending--; }
                if (frame % 2 == 0) {  // Spiel liest jeden 2. Frame
                    if (out && !prev_read) seen++;
                    prev_read = out;
                }
            }
        }
        sum += seen;
    }
    return sum / steps;
}

std::string analyze(const Session& s) {
    const auto p = to_presses(s.events);
    if (p.empty()) return s.device + ": keine Drücke\n";
    const Uint64 t0 = p.front().down, t1 = p.back().up;
    const double secs = (t1 - t0) / 1e9;
    std::vector<double> dwell;
    for (const auto& x : p) dwell.push_back((x.up - x.down) / 1e6);
    std::sort(dwell.begin(), dwell.end());
    auto pct = [&](double q) { return dwell[(size_t)std::min<double>(dwell.size() - 1, q * dwell.size())]; };
    const double n = (double)p.size();
    const double s50 = seen_presses(p, t0, t1, 1);
    const double s25 = seen_presses(p, t0, t1, 2);
    const double sst = seen_with_stretch(p, t0, t1);
    int short20 = 0, short40 = 0;
    for (double d : dwell) { if (d < 20) short20++; if (d < 40) short40++; }
    char buf[1024];
    std::snprintf(buf, sizeof buf,
        "%s: %d Drücke in %.1f s (%.1f/s)\n"
        "  Haltedauer ms: min %.1f  10%% %.1f  Median %.1f  90%% %.1f  max %.1f\n"
        "  kürzer als 20 ms: %d (%.1f%%), kürzer als 40 ms: %d (%.1f%%)\n"
        "  gesehen bei 50 Hz: %.1f (Verlust %.1f%%)\n"
        "  gesehen bei 25 Hz (ITF): %.1f (Verlust %.1f%%)\n"
        "  mit Pulsdehnung 2/2, 25 Hz: %.1f (Verlust %.1f%%)\n",
        s.device.c_str(), (int)n, secs, n / secs,
        dwell.front(), pct(0.1), pct(0.5), pct(0.9), dwell.back(),
        short20, 100.0 * short20 / n, short40, 100.0 * short40 / n,
        s50, 100.0 * (n - s50) / n, s25, 100.0 * (n - s25) / n,
        sst, 100.0 * (n - sst) / n);
    return buf;
}

void write_json(const std::string& path, const std::vector<Session>& ss) {
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) return;
    std::fprintf(f, "{\n");
    for (size_t i = 0; i < ss.size(); i++) {
        std::fprintf(f, "  \"%s\": [", ss[i].device.c_str());
        for (size_t j = 0; j < ss[i].events.size(); j++) {
            const auto& e = ss[i].events[j];
            std::fprintf(f, "%s[%llu,%d,%d]", j ? "," : "", (unsigned long long)e.t, e.button, e.down ? 1 : 0);
        }
        std::fprintf(f, "]%s\n", i + 1 < ss.size() ? "," : "");
    }
    std::fprintf(f, "}\n");
    std::fclose(f);
}

}  // namespace

int main(int argc, char** argv) {
    std::string out_path;
    double seconds = 10.0;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--seconds" && i + 1 < argc) seconds = std::atof(argv[++i]);
        else out_path = a;
    }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
    if (!SDL_CreateWindowAndRenderer("mash_meter", 900, 420, 0, &win, &ren)) return 1;
    SDL_SetRenderScale(ren, 2.0f, 2.0f);
    SDL_SetRenderVSync(ren, 1);

    std::vector<Session> sessions = {{"Tastatur"}, {"Gamepad"}};
    std::string report;
    bool quit = false;
    while (!quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            int dev = -1, button = -1;
            bool down = false;
            if (e.type == SDL_EVENT_QUIT) quit = true;
            if ((e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) && !e.key.repeat) {
                if (e.key.key == SDLK_ESCAPE) quit = true;
                if (e.key.key == SDLK_Z) button = 0;
                if (e.key.key == SDLK_S) button = 1;
                dev = 0; down = e.type == SDL_EVENT_KEY_DOWN;
            }
            if (e.type == SDL_EVENT_GAMEPAD_ADDED) SDL_OpenGamepad(e.gdevice.which);
            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
                if (e.gbutton.button == SDL_GAMEPAD_BUTTON_WEST) button = 0;
                if (e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) button = 1;
                dev = 1; down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            }
            if (dev < 0 || button < 0) continue;
            Session& s = sessions[dev];
            if (s.done) continue;
            // Event-Zeitstempel von SDL (ns), nicht die Abholzeit.
            const Uint64 t = e.common.timestamp;
            if (!s.running && down) { s.running = true; s.start = t; }
            if (s.running) s.events.push_back({t, button, down});
        }
        const Uint64 now = SDL_GetTicksNS();
        for (auto& s : sessions)
            if (s.running && !s.done && now - s.start > (Uint64)(seconds * 1e9)) {
                s.done = true; s.running = false;
                // offene Drücke schließen
                for (int b = 0; b < 2; b++) {
                    bool d = false;
                    for (const auto& ev : s.events) if (ev.button == b) d = ev.down;
                    if (d) s.events.push_back({now, b, false});
                }
                report += analyze(s);
                std::fputs(analyze(s).c_str(), stdout);
                std::fflush(stdout);
                if (!out_path.empty()) write_json(out_path, sessions);
            }

        SDL_SetRenderDrawColor(ren, 15, 18, 28, 255);
        SDL_RenderClear(ren);
        SDL_SetRenderDrawColor(ren, 230, 230, 230, 255);
        float y = 8;
        auto line = [&](const std::string& s) { SDL_RenderDebugText(ren, 8, y, s.c_str()); y += 12; };
        line("mash_meter - Haemmern messen (ESC = Ende)");
        line("");
        for (const auto& s : sessions) {
            char b[160];
            const char* how = s.device == "Tastatur" ? "Z und S abwechselnd" : "Quadrat und Kreis abwechselnd";
            if (s.done) std::snprintf(b, sizeof b, "%s: fertig", s.device.c_str());
            else if (s.running) std::snprintf(b, sizeof b, "%s: LAEUFT %.1f s, %zu Events",
                                              s.device.c_str(), (now - s.start) / 1e9, s.events.size());
            else std::snprintf(b, sizeof b, "%s: %s haemmern startet die Messung (%.0f s)",
                               s.device.c_str(), how, seconds);
            line(b);
        }
        line("");
        size_t pos = 0;
        while (pos < report.size()) {
            size_t nl = report.find('\n', pos);
            std::string l = report.substr(pos, nl - pos);
            // Debug-Font kann nur ASCII
            std::string a;
            for (unsigned char c : l) a += c < 128 ? (char)c : '?';
            line(a);
            pos = nl == std::string::npos ? report.size() : nl + 1;
        }
        SDL_RenderPresent(ren);
    }
    SDL_Quit();
    return 0;
}
