// Tests der Setup-Logik ohne Oberfläche (src/setup_*.h).
#include "setup_events.h"
#include "setup_logic.h"
#include "setup_files.h"
#include "setup_process.h"
#include "setup_python.h"
#include "setup_download.h"
#include "sha256.h"
#include "app_icon.h"
#include "zip_test_util.h"
#include <cstdlib>
#include <sstream>

#include <algorithm>
#include <filesystem>
#include <fstream>

#include <cstdio>
#include <string>
#include <chrono>
#include <thread>

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FEHLER: %s\n", what); failures++; }
}

static void events_tests() {
    SetupEvent e = parse_event(R"({"event":"progress","game":"itf1996","phase":"build","done":3,"total":9})");
    check(e.kind == EventKind::Progress && e.game == "itf1996" && e.phase == "build" && e.done == 3 &&
          e.total == 9, "events_progress");

    e = parse_event(u8R"({"event":"error","message":"Prüfsumme stimmt nicht – Fehler","code":3})");
    check(e.kind == EventKind::Error && e.code == 3 &&
          e.message == u8"Prüfsumme stimmt nicht – Fehler", "events_utf8");

    e = parse_event(R"({"event":"license","id":"android-sdk-license","text":"Terms","sha1":"abc"})");
    check(e.kind == EventKind::Other && e.type == "license" && e.message == "Terms" && e.sha1 == "abc",
          "events_license");
    e = parse_event(R"({"event":"device","serial":"7ed5","state":"unauthorized","hint":"Am Handy"})");
    check(e.type == "device" && e.serial == "7ed5" && e.state == "unauthorized" && e.hint == "Am Handy",
          "events_device");
    e = parse_event(R"({"event":"apk","path":"/a b/ITF-Collection.apk"})");
    check(e.type == "apk" && e.path == "/a b/ITF-Collection.apk", "events_apk");
    e = parse_event(R"({"event":"skip","id":"itf2000","reason":"Disc fehlt"})");
    check(e.type == "skip" && e.id == "itf2000" && e.reason == "Disc fehlt", "events_skip");

    e = parse_event(R"({"event":"log","text":"[3/9] cc x.c"})");
    check(e.kind == EventKind::Log && e.message == "[3/9] cc x.c", "events_log_text");

    e = parse_event("[3/9] cc x.c");
    check(e.kind == EventKind::Invalid && e.message == "[3/9] cc x.c", "events_invalid");

    e = parse_event(R"({"event":"missing","id":"toolchain","name":"Paket","blocking":true,"hint":"h",)"
                    R"("download":{"url":"https://x/y.zip","size":209497009,"sha256":"ab"}})");
    check(e.kind == EventKind::Missing && e.blocking && e.url == "https://x/y.zip" &&
          e.size == 209497009LL && e.sha256 == "ab", "events_missing_download");
    e = parse_event(R"({"event":"missing","id":"ninja","name":"Ninja","blocking":true,"hint":"h","download":null})");
    check(e.kind == EventKind::Missing && e.url.empty(), "events_missing_null");

    e = parse_event(R"({"event":"result","code":0,"games":["itf1996"]})");
    check(e.kind == EventKind::Result && e.games.size() == 1 && e.games[0] == "itf1996", "events_result_games");
    e = parse_event(R"({"event":"result","ok":true,"verified":true})");
    check(e.kind == EventKind::Result && e.ok && e.verified && e.code == 0, "events_result_psxrecomp");
    e = parse_event(R"({"event":"disc","serial":"x"})");
    check(e.kind == EventKind::Disc, "events_disc");
    e = parse_event(R"({"event":"neu"})");
    check(e.kind == EventKind::Other, "events_other");
    e = parse_event(R"([1,2])");
    check(e.kind == EventKind::Invalid, "events_not_object");

    // EventsTest.no_result_means_failure
    RunSummary s;
    summary_add(s, parse_event(R"({"event":"phase","phase":"build"})"));
    check(!s.has_result && summary_exit(s, 0) == 1, "no_result_means_failure");
    check(summary_exit(s, 7) == 7, "no_result_keeps_exit");
    summary_add(s, parse_event(R"({"event":"error","message":"erste","code":3})"));
    summary_add(s, parse_event(R"({"event":"error","message":"zweite","code":1})"));
    summary_add(s, parse_event(R"({"event":"result","code":3,"games":[]})"));
    check(s.has_result && summary_exit(s, 0) == 3 && s.error == "erste", "result_code");
    RunSummary ok;
    summary_add(ok, parse_event(R"({"event":"result","ok":false})"));
    check(summary_exit(ok, 0) == 1, "result_ok_false");
}

static bool has(const std::vector<std::string>& v, const std::string& x) {
    return std::find(v.begin(), v.end(), x) != v.end();
}

static std::string tmpdir(const char* name) {
    auto d = std::filesystem::temp_directory_path() / ("itf_setup_test_" + std::string(name));
    std::filesystem::remove_all(d);
    std::filesystem::create_directories(d);
    return d.string();
}

static void touch(const std::string& p) {
    std::filesystem::create_directories(std::filesystem::path(p).parent_path());
    std::ofstream(p) << "x";
}

static bool same_dir(const std::string& a, const std::string& b) {
    std::error_code ec;
    return !a.empty() && std::filesystem::equivalent(std::filesystem::u8path(a), std::filesystem::u8path(b), ec);
}

static void logic_tests() {
    {
        namespace fs = std::filesystem;
        const fs::path r = fs::temp_directory_path() / "itf_android_games";
        fs::remove_all(r);
        fs::create_directories(r / "play/games/itf2000");
        check(!android_games_ready(r.u8string()), "android_games_none");
        std::ofstream(r / "play/games/itf2000/disc.cfg") << "/x.cue\n";
        check(android_games_ready(r.u8string()), "android_games_one");
        fs::remove_all(r);
        const auto c = android_cmd({"python3"}, "/r", {"fetch", "android"});
        check(c == std::vector<std::string>{"python3", "/r/tools/itf_android.py", "fetch", "android"},
              "android_cmd");
        const fs::path nr = fs::temp_directory_path() / "itf_android_need";
        fs::remove_all(nr);
        fs::create_directories(nr);
        check(android_need_bytes(nr.u8string(), {"itf1996"}) == 1050000000ULL, "android_need_one");
        check(android_need_bytes(nr.u8string(), {"itf1996", "itf2000"}) == 2200000000ULL, "android_need_both");
        fs::create_directories(nr / "games/itf2000/build-release-android-arm64");
        check(android_need_bytes(nr.u8string(), {"itf1996", "itf2000"}) == 1050000000ULL, "android_need_rebuild");
        fs::remove_all(nr);
    }

    const std::vector<std::string> py = {"/usr/bin/python3"};
    const std::string disc = "/x/International Track & Field (Europe).cue";
    BuildRequest r;
    r.discs["itf1996"] = disc;
    auto b = build_cmd(py, "/p", r);
    auto v = verify_disc_cmd(py, "/p", "itf1996", disc, false);
    // CommandLineTest.keeps_spaces_and_ampersand
    check(has(b, disc) && has(v, disc), "keeps_spaces_and_ampersand");
    check(b[0] == "/usr/bin/python3" && b[1] == "/p/tools/build_all.py" && has(b, "--install") &&
          has(b, "/p/play") && has(b, "--no-launcher") && has(b, "--json-progress") && has(b, "--stop-on-stdin-eof") &&
          !has(b, "--jobs") && !has(b, "--skip-hash-check") && !has(b, "--build-type"), "build_cmd_default");
    check(v[1] == "/p/psxrecomp/psxrecomp_cli.py" && v[2] == "verify-disc" && has(v, "/p/games/itf1996/game.toml") &&
          has(v, "/p/games/itf1996") && has(v, "--json-progress") && !has(v, "--skip-hash-check"), "verify_cmd");
    check(has(verify_disc_cmd(py, "/p", "itf1996", disc, true), "--skip-hash-check"), "verify_skip");

    // PlanTest.one_disc_builds_one_game
    BuildRequest r2;
    r2.discs["itf2000"] = "/d/b.cue";
    r2.jobs = 4;
    r2.build_type = "dev";
    r2.skip_hash = true;
    r2.bios = "/b/bios.bin";
    b = build_cmd(py, "/p", r2);
    check(has(b, "--itf2000") && !has(b, "--itf1996") && has(b, "--jobs") && has(b, "4") &&
          has(b, "--build-type") && has(b, "dev") && has(b, "--skip-hash-check") && has(b, "/b/bios.bin"),
          "one_disc_builds_one_game");

    auto t = tools_check_cmd(py, "/p");
    check(t.size() == 3 && t[1] == "/p/tools/itf_tools.py" && t[2] == "check", "tools_check_cmd");
    auto f = fetch_toolchain_cmd(py, "/p");
    check(f.size() == 4 && f[2] == "fetch" && f[3] == "toolchain", "fetch_cmd");

    // DiscCheckTest.wrong_game
    check(classify_disc(true, 3, false, 0) == DiscStatus::WrongGame, "wrong_game");
    check(classify_disc(true, 3, false, 3) == DiscStatus::Unknown, "unknown_image");
    check(classify_disc(true, 0, true, -1) == DiscStatus::Ok, "disc_ok");
    check(classify_disc(false, 0, true, -1) == DiscStatus::Missing, "disc_missing");
    // Review I/M4: Absturz oder Fehler der Prüfung ist kein „unbekanntes Image“.
    check(classify_disc(true, 1, false, -1) == DiscStatus::CheckFailed, "disc_check_crashed");
    check(classify_disc(true, 2, false, -1) == DiscStatus::CheckFailed, "disc_check_usage");
    check(classify_disc(true, 3, false, 1) == DiscStatus::Unknown, "unknown_other_crashed");
    // Review I4: .chd braucht libchdr (Build, evtl. Download) → erst beim Bauen prüfen.
    check(disc_check_deferred("/a/b/ITF.CHD") && disc_check_deferred("x.chd"), "chd_deferred");
    check(!disc_check_deferred("/a/ITF & Co.cue") && !disc_check_deferred("x.iso"), "cue_checked_now");
    // Review I1: Werkzeugprüfung ohne Ergebnis ist ein Fehler, nicht „alles da“.
    {
        std::vector<SetupEvent> none, blocking(1);
        blocking[0].kind = EventKind::Missing;
        blocking[0].blocking = true;
        check(tools_check_failed(1, none), "tools_crash_is_failure");
        check(!tools_check_failed(1, blocking), "tools_missing_is_not_crash");
        check(!tools_check_failed(0, none), "tools_ok");
    }
    check(disc_status_text(DiscStatus::Ok, kGames[0], &kGames[1]) ==
          "International Track & Field (SLES-00333) erkannt", "text_ok");
    check(disc_status_text(DiscStatus::WrongGame, kGames[0], &kGames[1]) ==
          "Falsches Spiel: das ist International Track & Field 2", "text_wrong");

    // Projektwurzel
    const std::string root = tmpdir("root");
    touch(root + "/tools/build_all.py");
    std::filesystem::create_directories(root + "/launcher/build-dev");
    check(same_dir(find_project_root(root + "/launcher/build-dev", ""), root), "root_dev_build");
    check(same_dir(find_project_root(root, ""), root), "root_zip_layout");
    const std::string other = tmpdir("root_other");
    touch(other + "/tools/build_all.py");
    check(same_dir(find_project_root(root, other), other), "root_override_wins");
    check(find_project_root(tmpdir("root_none"), "").empty(), "root_none");

    // Python
    auto exists_in = [](std::vector<std::string> files) {
        return [files](const std::string& p) { return std::find(files.begin(), files.end(), p) != files.end(); };
    };
    auto p1 = python_command("C:/itf", true, "C:/Python313;C:/x",
                             exists_in({"C:/itf/.tools/python/python.exe", "C:/Python313/python.exe"}));
    check(p1.size() == 1 && p1[0] == "C:/itf/.tools/python/python.exe", "python_windows_tools");
    auto p2 = python_command("C:/itf", true, "C:/Users/a/AppData/Local/Microsoft/WindowsApps;C:/Python313",
                             exists_in({"C:/Users/a/AppData/Local/Microsoft/WindowsApps/python.exe",
                                        "C:/Python313/python.exe"}));
    // Unter Windows nur das eigene Python (.tools/python), nie eins aus dem PATH.
    check(p2.empty(), "python_windows_bundled_only");
    auto p3 = python_command("/p", false, "/usr/local/bin:/usr/bin", exists_in({"/usr/bin/python3"}));
    check(p3.size() == 1 && p3[0] == "/usr/bin/python3", "python_linux");
    check(python_command("/p", false, "/usr/bin", exists_in({})).empty(), "python_none");

    // Ordnerprüfung
    const std::string long_root = "C:/" + std::string(78, 'a');  // 81 Zeichen
    check(check_root(long_root, true, 1, false, 100 * kGiB, true).too_long, "root_too_long");
    check(!check_root(long_root.substr(0, 80), true, 1, false, 100 * kGiB, true).too_long, "root_80_ok");
    check(!check_root("/" + std::string(200, 'a'), false, 1, false, 100 * kGiB, true).too_long, "root_linux_no_limit");
    check(!check_root(u8"C:/" + std::string(74, 'a') + u8"äöü", true, 1, false, 100 * kGiB, true).too_long,
          "root_umlaut_counts_once");
    // psxrecomp (file(STRINGS)) bricht an Nicht-ASCII im Projektpfad, auch unter Linux.
    check(check_root(u8"/home/a/ITF Prüfung", false, 1, false, 100 * kGiB, true).non_ascii &&
          !check_root(u8"/home/a/ITF Prüfung", false, 1, false, 100 * kGiB, true).ok(), "root_non_ascii");
    check(!check_root("/home/a/ITF Test & Co", false, 1, false, 100 * kGiB, true).non_ascii, "root_ascii_ok");
    RootCheck c = check_root("C:/itf", true, 2, true, 3 * kGiB, true);
    check(c.need_bytes == 2 * kGiB + 12 * kGiB / 10 && c.low_space && !c.ok(), "root_space");
    check(!check_root("/p", false, 2, false, 3 * kGiB, false).ok(), "root_not_writable");
    unsigned long long free_b = 0;
    bool writable = false;
    probe_root(root, &free_b, &writable);
    check(writable && free_b > 0, "probe_root");
}

static std::string slurp(const std::string& p) {
    std::ifstream f(p);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static void write(const std::string& p, const std::string& text) {
    std::filesystem::create_directories(std::filesystem::path(p).parent_path());
    std::ofstream(p) << text;
}

static void files_tests() {
    const std::string g = tmpdir("disc_cfg");
    check(read_disc_cfg(g).empty(), "disc_cfg_missing");
    write(g + "/disc.cfg", "/d/International Track & Field (Europe).cue\r\nrest\n");
    check(read_disc_cfg(g) == "/d/International Track & Field (Europe).cue", "disc_cfg_crlf");

    const std::string old_root = tmpdir("old"), new_root = tmpdir("new");
    const std::string og = old_root + "/play/games/itf1996", ng = new_root + "/play/games/itf1996";
    write(og + "/mc/a.mcd", "save");
    write(og + "/settings.toml", "alt");
    write(og + "/keybinds.ini", "tasten");
    write(og + "/mods/texture-packs/p/x.png", "png");
    write(og + "/mods/state.toml", "state");
    write(og + "/International_Track___Field", "exe");
    write(og + "/game.toml", "toml");
    write(old_root + "/play/config/settings.toml", "gemeinsam");
    write(old_root + "/play/android/itf.keystore", "schluessel");
    write(old_root + "/play/android/ITF-Collection.apk", "apk");
    write(ng + "/settings.toml", "neu");
    MigrateResult m = migrate_install(old_root, new_root);
    check(m.ok && m.files == 6, "migrate_counts");
    check(slurp(new_root + "/play/android/itf.keystore") == "schluessel" &&
          !std::filesystem::exists(new_root + "/play/android/ITF-Collection.apk"), "migrate_keeps_android_key");
    check(slurp(ng + "/mc/a.mcd") == "save" && slurp(ng + "/mods/texture-packs/p/x.png") == "png" &&
          slurp(ng + "/mods/state.toml") == "state" && slurp(ng + "/keybinds.ini") == "tasten" &&
          slurp(new_root + "/play/config/settings.toml") == "gemeinsam", "migrate_copies_user_files");
    check(!std::filesystem::exists(ng + "/International_Track___Field") &&
          !std::filesystem::exists(ng + "/game.toml"), "migrate_skips_program");
    check(slurp(ng + "/settings.toml") == "neu", "migrate_keeps_existing");
    check(slurp(og + "/mc/a.mcd") == "save", "migrate_keeps_old");

    // MigrateTest.rejects_non_install_and_self
    const std::string empty = tmpdir("not_install");
    m = migrate_install(empty, new_root);
    check(!m.ok && m.files == 0 && !m.message.empty(), "rejects_non_install");
    m = migrate_install(new_root, new_root + "/.");
    check(!m.ok && m.files == 0, "rejects_self");

    const std::string d = desktop_entry("/home/a b/ITF \"x\"/itf-collection", "/i/icon.png");
    check(d.find("[Desktop Entry]\n") == 0 && d.find("Categories=Game;") != std::string::npos &&
          d.find("Exec=\"/home/a b/ITF \\\"x\\\"/itf-collection\"\n") != std::string::npos &&
          d.find("Icon=/i/icon.png") != std::string::npos, "desktop_entry");

#ifndef _WIN32
    const std::string xdg = tmpdir("xdg");
    setenv("XDG_DATA_HOME", xdg.c_str(), 1);
    check(create_shortcut("/opt/itf/itf-collection") &&
          slurp(xdg + "/applications/itf-collection.desktop").find("Exec=\"/opt/itf/itf-collection\"") !=
              std::string::npos, "create_shortcut_linux");
    // Icon: eingebettetes PNG unter icons/hicolor, Desktop-Eintrag verweist per Name darauf.
    const std::string icon = slurp(xdg + "/icons/hicolor/256x256/apps/itf-collection.png");
    size_t icon_size = 0;
    const unsigned char* icon_data = app_icon_png(&icon_size);
    check(icon_size > 1000 && icon.size() == icon_size &&
          icon.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0 &&
          std::equal(icon.begin(), icon.end(), reinterpret_cast<const char*>(icon_data)),
          "create_shortcut_linux_icon_file");
    check(slurp(xdg + "/applications/itf-collection.desktop").find("Icon=itf-collection\n") != std::string::npos,
          "create_shortcut_linux_icon_entry");
#endif
}

// Review M1: Ereignisse, die nach dem Prozessende noch anstehen, dürfen nicht
// verloren gehen: running() bleibt true, bis poll() sie abgeholt hat.
static void process_tests() {
#ifndef _WIN32
    SetupProcess p;
    check(p.start({"sh", "-c", "echo '{\"event\": \"result\", \"code\": 0}'"}, ".", "", false), "proc_start");
    p.wait();
    check(p.running(), "proc_pending_counts_as_running");
    const auto ev = p.poll();
    check(ev.size() == 1 && ev[0].kind == EventKind::Result, "proc_result_delivered");
    check(!p.running(), "proc_done_after_poll");
#else
    // Review I2: Kinder ohne Konsolenfenster (CREATE_NO_WINDOW), Exit-Code bleibt echt.
    SetupProcess p;
    check(p.start({"cmd", "/c", "exit 7"}, ".", "", false), "proc_start");
    p.wait();
    check(p.exit_code() == 7, "proc_exit_code_kept");
#endif
}

static void python_tests() {
    namespace fs = std::filesystem;
    check(sha256_hex((const unsigned char*)"", 0) ==
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha_empty");
    check(sha256_hex((const unsigned char*)"abc", 3) ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha_abc");
    const std::string million(1000000, 'a');
    check(sha256_hex((const unsigned char*)million.data(), million.size()) ==
              "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "sha_million");

    const fs::path base = fs::temp_directory_path() / "itf_python_test";
    fs::remove_all(base);
    fs::create_directories(base);
    const std::string good = (base / "py.zip").string();
    ziptest::write_stored_zip(good, {{"python.exe", "EXE"}, {"python313.zip", "LIB"},
                                     {"python313._pth", "python313.zip\n.\n"}, {"Lib/x.py", "X"}});
    const std::string good_sha = sha256_file(good);
    check(good_sha.size() == 64, "sha_file");
    std::string err;
    const fs::path dest = base / "python";

    // python_installs
    check(install_python_zip(good, good_sha, dest.string(), err), "python_installs");
    check(fs::exists(dest / "python.exe") && fs::exists(dest / "python313.zip") &&
              fs::exists(dest / "Lib" / "x.py") && !fs::exists(dest / "python313._pth"),
          "python_installs_files");

    // python_bad_hash_writes_nothing
    const fs::path dest2 = base / "python2";
    err.clear();
    check(!install_python_zip(good, std::string(64, '0'), dest2.string(), err) &&
              err.find("Prüfsumme") != std::string::npos && !fs::exists(dest2),
          "python_bad_hash_writes_nothing");

    // python_rejects_traversal
    const std::string evil = (base / "evil.zip").string();
    ziptest::write_stored_zip(evil, {{"python.exe", "EXE"}, {"../evil.txt", "E"}});
    const fs::path dest3 = base / "sub" / "python3";
    fs::create_directories(base / "sub");
    check(!install_python_zip(evil, sha256_file(evil), dest3.string(), err) && !fs::exists(dest3) &&
              !fs::exists(base / "sub" / "evil.txt") && !fs::exists(base / "evil.txt"),
          "python_rejects_traversal");

    // python_install_replaces_existing
    const fs::path dest4 = base / "python4";
    fs::create_directories(dest4);
    std::ofstream(dest4 / "alt.txt") << "alt";
    check(install_python_zip(good, good_sha, dest4.string(), err) && !fs::exists(dest4 / "alt.txt") &&
              fs::exists(dest4 / "python.exe"),
          "python_install_replaces_existing");

    // python_failed_install_keeps_old
    check(!install_python_zip(good, std::string(64, '0'), dest4.string(), err) &&
              fs::exists(dest4 / "python.exe"),
          "python_failed_install_keeps_old");

    check(std::string(kPython.version) == "3.13.11" && kPython.size == 10927990ULL &&
              std::string(kPython.sha256) ==
                  "1ec066fb61ba5e8c73e29e048cd07c26850f74585e3a116005135b31b8004890",
          "python_package_pinned");
    fs::remove_all(base);
}

static std::string file_url(const std::filesystem::path& p) {
    std::string s = p.generic_u8string();
    return s.size() > 1 && s[1] == ':' ? "file:///" + s : "file://" + s;
}

static void set_env(const char* name, const std::string& value) {
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

// Wartet bis cond() oder 5 s; true wenn erfüllt.
template <class F> static bool wait_for(F cond) {
    for (int i = 0; i < 500; ++i) {
        if (cond()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

static void python_fetch_tests() {
    // Download, der erst auf Abbruch endet (wie ein langsames Netz).
    auto slow = [](const std::string&, const DownloadProgress& progress, std::string& error) {
        for (unsigned long long d = 1;; ++d) {
            if (!progress(d, 1000000)) {
                error = "abgebrochen";
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    };
    {
        BackgroundFetch f(slow);
        f.start("/x");
        check(wait_for([&] { return f.done() > 0; }), "fetch_reports_progress");
        check(f.running() && !f.poll(), "fetch_running_until_cancel");
        f.cancel();
        check(wait_for([&] { return f.poll(); }), "fetch_cancel_finishes");
        check(!f.running() && !f.ok() && f.cancelled() && f.error() == "abgebrochen", "fetch_cancel_state");
    }
    {
        BackgroundFetch f([](const std::string& root, const DownloadProgress& progress, std::string&) {
            progress(10, 10);
            return root == "/r";
        });
        f.start("/r");
        check(wait_for([&] { return f.poll(); }), "fetch_success_finishes");
        check(f.ok() && !f.cancelled() && f.error().empty(), "fetch_success_state");
    }
    {
        BackgroundFetch f(slow);
        f.start("/x");
    }  // Destruktor bricht ab und wartet, statt zu hängen
    check(true, "fetch_destructor_cancels");
}

static void download_tests() {
    namespace fs = std::filesystem;
    const fs::path base = fs::temp_directory_path() / "itf_download_test";
    fs::remove_all(base);
    fs::create_directories(base);
    const std::string payload(300 * 1024, 'x');
    std::ofstream(base / "src.bin", std::ios::binary) << payload;
    std::string err;

    // download_file_url_copies
    unsigned long long last_done = 0, last_total = 0;
    const fs::path dest = base / "out" / "copy.bin";
    fs::create_directories(dest.parent_path());
    const bool ok = download_file(file_url(base / "src.bin"), dest.u8string(),
                                  [&](unsigned long long d, unsigned long long t) {
                                      last_done = d;
                                      last_total = t;
                                      return true;
                                  },
                                  err);
    std::string got;
    {
        std::ifstream in(dest, std::ios::binary);  // vor remove_all schließen (Windows)
        got.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    check(ok && got == payload && last_done == payload.size() && last_total == payload.size() &&
              !fs::exists(dest.u8string() + ".part"),
          "download_file_url_copies");

    // download_cancel_leaves_nothing
    const fs::path dest2 = base / "out" / "cancel.bin";
    check(!download_file(file_url(base / "src.bin"), dest2.u8string(),
                         [](unsigned long long, unsigned long long) { return false; }, err) &&
              !fs::exists(dest2) && !fs::exists(dest2.u8string() + ".part"),
          "download_cancel_leaves_nothing");

    // download_missing_source
    const fs::path dest3 = base / "out" / "missing.bin";
    err.clear();
    check(!download_file(file_url(base / "gibtsnicht.bin"), dest3.u8string(), nullptr, err) && !err.empty() &&
              !fs::exists(dest3) && !fs::exists(dest3.u8string() + ".part"),
          "download_missing_source");

    // python_missing_without_exe
    const fs::path root = base / "root";
    fs::create_directories(root / ".tools" / "python");
    check(!python_present(root.u8string()), "python_missing_without_exe");

    // fetch_python_from_override: Hash passt nicht zur fest verdrahteten SHA-256
    const fs::path zip = base / "fake-python.zip";
    ziptest::write_stored_zip(zip.u8string(), {{"python.exe", "EXE"}});
    set_env("ITF_PYTHON_URL_OVERRIDE", file_url(zip));
    check(python_download_url() == file_url(zip), "python_url_override");
    err.clear();
    const bool fetched = fetch_python(root.u8string(), nullptr, err);
    std::error_code ec;
    const bool download_clean = !fs::exists(root / ".tools" / "download") ||
                                fs::is_empty(root / ".tools" / "download", ec);
    check(!fetched && err.find("Prüfsumme") != std::string::npos && download_clean &&
              !fs::exists(root / ".tools" / "python" / "python.exe"),
          "fetch_python_from_override");
    set_env("ITF_PYTHON_URL_OVERRIDE", "");
    check(python_download_url() == kPython.url, "python_url_default");
    fs::remove_all(base);
}

int main() {
    events_tests();
    python_tests();
    download_tests();
    python_fetch_tests();
    process_tests();
    logic_tests();
    files_tests();
    if (failures == 0) std::printf("alle Prüfungen bestanden\n");
    return failures == 0 ? 0 : 1;
}
