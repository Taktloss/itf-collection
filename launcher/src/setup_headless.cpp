// setup_headless.cpp – siehe setup_headless.h.
#include "setup_headless.h"

#include "games.h"
#include "setup_download.h"
#include "setup_logic.h"
#include "setup_process.h"
#include "setup_python.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <filesystem>

namespace {

#ifdef _WIN32
constexpr bool kWindows = true;
#else
constexpr bool kWindows = false;
#endif

bool file_exists(const std::string& p) { return path_is_file(p); }

std::string absolute(const std::string& p) {
    std::error_code ec;
    auto a = std::filesystem::absolute(std::filesystem::u8path(p), ec);
    return ec ? p : a.lexically_normal().u8string();
}

std::string size_text(long long bytes) {
    if (bytes <= 0) return "Größe unbekannt";
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.0f MB", bytes / 1e6);
    return buf;
}

// Fortschritt eines Downloads in Zehnerschritten („  30 %“).
struct PercentPrinter {
    int last = -1;
    void operator()(long long done, long long total) {
        if (total <= 0) return;
        const int tenth = (int)(done * 10 / total);
        if (tenth == last) return;
        last = tenth;
        std::printf("  %d %%\n", tenth * 10);
    }
};

// Läuft einen Befehl bis zum Ende; Ereignisse an on_event.
template <class F>
int run_to_end(const std::vector<std::string>& cmd, const std::string& root, const std::string& log,
               bool stdin_pipe, F on_event) {
    SetupProcess p;
    if (!p.start(cmd, root, log, stdin_pipe)) {
        std::fprintf(stderr, "Fehler: %s\n", p.error().c_str());
        return 1;
    }
    while (p.running()) {
        for (const auto& e : p.poll()) on_event(e);
        SDL_Delay(20);
    }
    p.wait();
    for (const auto& e : p.poll()) on_event(e);
    return p.exit_code();
}

const CollectionGame* game_by_id(const std::string& id) {
    for (int i = 0; i < kGameCount; i++)
        if (id == kGames[i].id) return &kGames[i];
    return nullptr;
}

const CollectionGame* other_game(const CollectionGame* g) {
    for (int i = 0; i < kGameCount; i++)
        if (&kGames[i] != g) return &kGames[i];
    return nullptr;
}

}  // namespace

int run_setup_headless(const HeadlessOptions& o, const std::string& exe_dir) {
    for (const auto& e : o.errors) std::fprintf(stderr, "Fehler: %s\n", e.c_str());
    if (!o.errors.empty()) return 2;
    if (o.discs.empty()) {
        std::fprintf(stderr, "Fehler: mindestens eine Disc angeben (--itf1996 <disc>, --itf2000 <disc>)\n");
        return 2;
    }
    const std::string root = find_project_root(exe_dir, o.project_root);
    if (root.empty()) {
        std::fprintf(stderr, "Fehler: Projektordner nicht gefunden (tools/build_all.py)\n");
        return 2;
    }
    if (kWindows && !python_present(root)) {
        const std::string host = "www.python.org";
        if (!o.allow_download) {
            std::fprintf(stderr, "Fehlt: Python %s (Embeddable)\n  Download: %s, Quelle %s (%s), mit "
                                 "--allow-download laden\n",
                         kPython.version, kPython.url, host.c_str(), size_text((long long)kPython.size).c_str());
            return 1;
        }
        std::printf("== Python wird geladen\n");
        PercentPrinter percent;
        std::string error;
        if (!fetch_python(root,
                          [&](unsigned long long d, unsigned long long t) {
                              percent((long long)d, (long long)t);
                              return true;
                          },
                          error)) {
            std::fprintf(stderr, "Fehler: %s\n", error.c_str());
            return 1;
        }
    }
    const auto py = find_python(root);
    if (py.empty()) {
        std::fprintf(stderr, "Fehler: Python 3 nicht gefunden%s\n",
                     kWindows ? " (erwartet unter .tools/python/)" : " (bitte python3 installieren)");
        return 1;
    }
    std::printf("== Projektordner: %s\n", root.c_str());

    // 1. Werkzeuge
    std::vector<SetupEvent> missing;
    std::string tools_error;
    const int tools_code = run_to_end(tools_check_cmd(py, root), root, "", false, [&](const SetupEvent& e) {
        if (e.kind == EventKind::Missing) missing.push_back(e);
        if (e.kind == EventKind::Error) tools_error = e.message;
    });
    if (tools_check_failed(tools_code, missing)) {
        std::fprintf(stderr, "Fehler: Werkzeugprüfung fehlgeschlagen (Exit %d)%s%s\n", tools_code,
                     tools_error.empty() ? "" : ": ", tools_error.c_str());
        return 1;
    }
    bool fetch = false, blocked = false;
    for (const auto& m : missing) {
        if (!m.blocking) {
            std::printf("Hinweis: %s – %s%s%s\n", m.name.c_str(), m.hint.c_str(),
                        m.url.empty() ? "" : "\n  Download beim Bauen: ", m.url.c_str());
        } else if (m.id == "toolchain" && !m.url.empty() && o.allow_download) {
            fetch = true;
        } else {
            blocked = true;
            std::fprintf(stderr, "Fehlt: %s\n  %s\n", m.name.c_str(), m.hint.c_str());
            if (!m.url.empty())
                std::fprintf(stderr, "  Download: %s (%s), mit --allow-download laden\n", m.url.c_str(),
                             size_text(m.size).c_str());
        }
    }
    if (blocked) return 1;

    unsigned long long free_bytes = 0;
    bool writable = false;
    probe_root(root, &free_bytes, &writable);
    const RootCheck rc = check_root(root, kWindows, (int)o.discs.size(), fetch, free_bytes, writable);
    if (!rc.writable) std::fprintf(stderr, "Fehler: in %s darf nicht geschrieben werden\n", root.c_str());
    if (rc.too_long)
        std::fprintf(stderr, "Fehler: Ordnerpfad zu lang (höchstens %d Zeichen); bitte in einen kurzen "
                             "Ordner wie C:\\Spiele\\ITF entpacken\n", kMaxRootLenWindows);
    if (rc.non_ascii)
        std::fprintf(stderr, "Fehler: Umlaute oder Sonderzeichen im Ordnerpfad (%s); psxrecomp kann so nicht "
                             "bauen. Bitte in einen Ordner nur mit A–Z, 0–9, Leerzeichen entpacken\n", root.c_str());
    if (rc.low_space)
        std::fprintf(stderr, "Fehler: zu wenig Platz: %.1f GB nötig, %.1f GB frei\n", rc.need_bytes / 1e9,
                     rc.free_bytes / 1e9);
    if (!rc.ok()) return 1;

    if (fetch) {
        std::printf("== Werkzeugpaket wird geladen\n");
        PercentPrinter percent;
        const int code = run_to_end(fetch_toolchain_cmd(py, root), root, "", false, [&](const SetupEvent& e) {
            if (e.kind == EventKind::Progress) percent(e.done, e.total);
            if (e.kind == EventKind::Error) std::fprintf(stderr, "%s\n", e.message.c_str());
        });
        if (code != 0) return 1;
    }

    // 2. Discs
    BuildRequest req;
    req.bios = o.bios.empty() ? "" : absolute(o.bios);
    req.build_type = o.build_type;
    req.jobs = o.jobs;
    req.skip_hash = o.skip_hash;
    for (const auto& [id, disc_in] : o.discs) {
        const CollectionGame* g = game_by_id(id);
        const CollectionGame* other = other_game(g);
        const std::string disc = absolute(disc_in);
        auto verify = [&](const std::string& gid, bool* verified) {
            return run_to_end(verify_disc_cmd(py, root, gid, disc, false), root, "", false,
                              [&](const SetupEvent& e) {
                                  if (e.kind == EventKind::Result && verified) *verified = e.verified;
                              });
        };
        int this_exit = -1, other_exit = -1;
        bool verified = false;
        const bool exists = file_exists(disc);
        const bool deferred = exists && disc_check_deferred(disc);
        if (exists && !deferred) {
            this_exit = verify(id, &verified);
            if (this_exit == kExitVerify && other) other_exit = verify(other->id, nullptr);
        }
        const DiscStatus st = deferred ? DiscStatus::Deferred : classify_disc(exists, this_exit, verified, other_exit);
        std::printf("%s: %s\n", id.c_str(), disc_status_text(st, *g, other).c_str());
        if (st == DiscStatus::CheckFailed) {
            std::fprintf(stderr, "Fehler: verify-disc endete mit Exit %d\n", this_exit);
            return 1;
        }
        if (st == DiscStatus::Ok || st == DiscStatus::Deferred || (st == DiscStatus::Unknown && o.skip_hash)) {
            req.discs[id] = disc;
            continue;
        }
        if (st == DiscStatus::Unknown) std::fprintf(stderr, "  mit --skip-hash-check trotzdem versuchen\n");
        return 3;
    }

    // 3. Bauen
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(root + "/play"), ec);
    const std::string log = root + "/play/setup.log";
    std::printf("== Bauen (Log: %s)\n", log.c_str());
    std::string last_line;
    Uint64 last_tick = 0;
    const int code = run_to_end(build_cmd(py, root, req), root, log, true, [&](const SetupEvent& e) {
        if (e.kind == EventKind::Phase) {
            std::printf("%s: %s\n", e.game.c_str(), e.phase.c_str());
        } else if (e.kind == EventKind::Progress && e.total > 0 && SDL_GetTicks() - last_tick > 2000) {
            last_tick = SDL_GetTicks();
            std::printf("%s: %s %d/%d\n", e.game.c_str(), e.phase.c_str(), e.done, e.total);
        } else if (e.kind == EventKind::Error) {
            std::fprintf(stderr, "%s\n", e.message.c_str());
        }
        std::fflush(stdout);
    });
    if (code == 0) std::printf("== Setup fertig: %s/play/games\n", root.c_str());
    else std::fprintf(stderr, "== Setup fehlgeschlagen (Exit %d), Log: %s\n", code, log.c_str());
    return code;
}

int run_setup_android_headless(const HeadlessOptions& o, const std::string& exe_dir) {
    for (const auto& e : o.errors) std::fprintf(stderr, "Fehler: %s\n", e.c_str());
    if (!o.errors.empty()) return 2;
    if (!o.discs.empty()) {
        std::fprintf(stderr, "Fehler: --setup-android nimmt die Discs aus dem PC-Setup, keine --itf1996/--itf2000\n");
        return 2;
    }
    if (kWindows) {
        std::fprintf(stderr, "Fehler: die Android-APK lässt sich nur unter Linux bauen\n");
        return 2;
    }
    const std::string root = find_project_root(exe_dir, o.project_root);
    if (root.empty()) {
        std::fprintf(stderr, "Fehler: Projektordner nicht gefunden (tools/build_all.py)\n");
        return 2;
    }
    if (!android_games_ready(root)) {
        std::fprintf(stderr, "Fehler: noch kein Spiel eingerichtet. Erst das PC-Setup (--setup) ausführen.\n");
        return 1;
    }
    const auto py = find_python(root);
    if (py.empty()) {
        std::fprintf(stderr, "Fehler: Python 3 nicht gefunden (bitte python3 installieren)\n");
        return 1;
    }
    std::printf("== Projektordner: %s\n", root.c_str());
    // stdin_pipe nur beim Bauen: build_all beendet sich mit --stop-on-stdin-eof,
    // sobald stdin zu ist.
    auto android = [&](const std::vector<std::string>& args, auto on_event, bool stdin_pipe = false,
                       const std::string& log = "") {
        std::string error;
        const int code = run_to_end(android_cmd(py, root, args), root, log, stdin_pipe, [&](const SetupEvent& e) {
            if (e.kind == EventKind::Error && error.empty()) error = e.message;
            on_event(e);
        });
        if (code != 0 && !error.empty())
            std::fprintf(stderr, "%s%s\n", error.rfind("Fehler", 0) == 0 ? "" : "Fehler: ", error.c_str());
        return code;
    };

    // 1. Werkzeuge
    std::vector<SetupEvent> missing;
    const int check_code = android({"check"}, [&](const SetupEvent& e) {
        if (e.kind == EventKind::Missing) missing.push_back(e);
    });
    if (tools_check_failed(check_code, missing)) return 1;
    bool license = false, packages = false, sdl3 = false, blocked = false;
    for (const auto& m : missing) {
        if (m.id == "android-license") license = true;
        else if (m.id == "android-sdk") packages = true;
        else if (m.id == "sdl3-source") sdl3 = true;
        else blocked = true;
        if (m.id != "android-license")
            std::fprintf(stderr, "Fehlt: %s\n  %s\n", m.name.c_str(), m.hint.c_str());
    }
    if (blocked) return 1;
    if ((packages || sdl3) && !o.allow_download) {
        std::fprintf(stderr, "  mit --allow-download laden\n");
        return 1;
    }
    if (license) {
        std::string text, sha1;
        if (android({"license"}, [&](const SetupEvent& e) {
                if (e.type == "license") text = e.message, sha1 = e.sha1;
            }) != 0)
            return 1;
        if (!o.accept_android_license) {
            std::printf("%s\n\n", text.c_str());
            std::fprintf(stderr, "Die Android-SDK-Lizenz oben ist noch nicht angenommen. Mit "
                                 "--accept-android-license annehmen und die Pakete laden.\n");
            return 1;
        }
        if (android({"accept-license", "--sha1", sha1}, [](const SetupEvent&) {}) != 0) return 1;
        std::printf("== Android-SDK-Lizenz angenommen\n");
    }
    if (packages) {
        std::printf("== Android-Werkzeuge werden geladen\n");
        std::string current;
        PercentPrinter percent;
        if (android({"fetch", "android"}, [&](const SetupEvent& e) {
                if (e.kind != EventKind::Progress) return;
                if (e.id != current) {
                    current = e.id;
                    percent = PercentPrinter();
                    std::printf("%s\n", current.c_str());
                }
                percent(e.done, e.total);
                std::fflush(stdout);
            }) != 0)
            return 1;
    }
    if (sdl3) {
        std::printf("== SDL3-Quelle wird geladen\n");
        PercentPrinter percent;
        if (android({"fetch", "sdl3"}, [&](const SetupEvent& e) {
                if (e.kind == EventKind::Progress) percent(e.done, e.total);
            }) != 0)
            return 1;
    }

    // 2. Bauen
    std::vector<std::string> args = {"build"};
    if (o.jobs > 0) args.insert(args.end(), {"--jobs", std::to_string(o.jobs)});
    if (o.skip_hash) args.push_back("--skip-hash-check");
    std::string apk;
    Uint64 last_tick = 0;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(root + "/play/android"), ec);
    const std::string log = root + "/play/android/build.log";
    std::printf("== Android-APK wird gebaut (nur arm64-v8a, Log: %s)\n", log.c_str());
    const int code = android(args, [&](const SetupEvent& e) {
        if (e.type == "skip") std::printf("%s: übersprungen (%s)\n", e.id.c_str(), e.reason.c_str());
        else if (e.type == "apk") apk = e.path;
        else if (e.kind == EventKind::Phase) std::printf("%s: %s\n", e.game.c_str(), e.phase.c_str());
        else if (e.kind == EventKind::Progress && e.total > 0 && SDL_GetTicks() - last_tick > 2000) {
            last_tick = SDL_GetTicks();
            std::printf("%s: %s %d/%d\n", e.game.c_str(), e.phase.c_str(), e.done, e.total);
        }
        std::fflush(stdout);
    }, true, log);
    if (code != 0) {
        if (code == 3) std::fprintf(stderr, "  Disc passt nicht; ein eigener Dump geht mit --skip-hash-check\n");
        std::fprintf(stderr, "== Android-APK fehlgeschlagen (Exit %d), Log: %s\n", code, log.c_str());
        return code;
    }
    std::printf("== APK fertig: %s\n"
                "Aufs Handy: die APK kopieren, dort Installation aus unbekannten Quellen erlauben und die Datei "
                "antippen. Die Disc-Datei(en) ebenfalls aufs Handy kopieren; die App fragt beim ersten Start "
                "danach (.chd spart Platz).\n",
                apk.c_str());
    return 0;
}
