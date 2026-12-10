// setup_logic.h – Setup-Assistent: Befehlszeilen und Prüfungen ohne Oberfläche.
//
// Der Launcher baut nicht selbst, er startet Python-Programme aus dem
// Projektordner (siehe docs/superpowers/specs/2026-12-09-setup-assistent-design.md).
// Befehle sind Argumentlisten, nie Shell-Zeilen: Disc-Pfade enthalten
// Leerzeichen, '&' und Klammern.
#pragma once

#include "games.h"
#include "setup_events.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

// Projektwurzel = erster Ordner mit tools/build_all.py: override (wenn gesetzt,
// sonst nichts), exe_dir (ZIP-Layout), exe_dir/../.. (launcher/build-*). Ohne
// abschließenden '/'; leer, wenn keiner passt.
std::string find_project_root(const std::string& exe_dir, const std::string& override_dir);

// Python für die Setup-Programme. Windows: nur <root>/.tools/python/python.exe
// (lädt der Launcher, setup_download.h); Linux: python3 im PATH. Leer = keins.
std::vector<std::string> python_command(const std::string& root, bool windows,
                                        const std::string& path_env,
                                        const std::function<bool(const std::string&)>& exists);

// python_command mit dem PATH dieses Prozesses und dem echten Dateisystem.
std::vector<std::string> find_python(const std::string& root);
// Datei vorhanden (UTF-8-Pfad)?
bool path_is_file(const std::string& path);

std::vector<std::string> verify_disc_cmd(const std::vector<std::string>& py, const std::string& root,
                                         const std::string& game_id, const std::string& disc,
                                         bool skip_hash);
std::vector<std::string> tools_check_cmd(const std::vector<std::string>& py, const std::string& root);
std::vector<std::string> fetch_toolchain_cmd(const std::vector<std::string>& py, const std::string& root);
// tools/itf_android.py <args...> (Android-APK aus dem PC-Setup, nur Linux).
std::vector<std::string> android_cmd(const std::vector<std::string>& py, const std::string& root,
                                     const std::vector<std::string>& args);
// Mindestens ein Spiel am PC eingerichtet (play/games/<id>/disc.cfg)?
bool android_games_ready(const std::string& root);
// Platzbedarf des APK-Baus für diese Spiele; gleiche Werte wie
// ANDROID_BUILD_BYTES und APK_EXTRA_BYTES in tools/itf_android.py.
// Ein vorhandener Ordner games/<id>/build-release-android-arm64 baut nur noch
// inkrementell und zählt nicht mit.
unsigned long long android_need_bytes(const std::string& root, const std::vector<std::string>& game_ids);

struct BuildRequest {
    std::map<std::string, std::string> discs;  // Spiel-ID -> Disc; fehlt = nicht bauen
    std::string bios;
    std::string build_type = "release";        // release | dev
    int jobs = 0;                               // 0 = alle Kerne
    bool skip_hash = false;
};
std::vector<std::string> build_cmd(const std::vector<std::string>& py, const std::string& root,
                                   const BuildRequest& r);

// Deferred: .chd, Prüfung erst beim Bauen. CheckFailed: verify-disc selbst
// scheiterte (Absturz, Exit ≠ 0/3), über das Image ist nichts bekannt.
constexpr int kExitVerify = 3;  // psxrecomp_cli EXIT_VERIFY: Prüfsumme passt nicht
enum class DiscStatus { Empty, Checking, Ok, Unknown, WrongGame, Missing, Deferred, CheckFailed };
// .chd braucht libchdr; psxrecomp baut es bei verify-disc nach und lädt dafür
// womöglich Werkzeuge. Solche Images prüft erst der Codegen beim Bauen.
bool disc_check_deferred(const std::string& path);
// itf_tools.py check endete mit Fehler, ohne ein blockierendes Werkzeug zu melden.
bool tools_check_failed(int code, const std::vector<SetupEvent>& missing);
// exit_this/verified_this: verify-disc gegen dieses Spiel; exit_other: gegen
// das andere Spiel (-1 = nicht geprüft).
DiscStatus classify_disc(bool file_exists, int exit_this, bool verified_this, int exit_other);
std::string disc_status_text(DiscStatus s, const CollectionGame& g, const CollectionGame* other);

// Prüfung des Projektordners vor dem Bauen.
constexpr int kMaxRootLenWindows = 80;  // längster Build-Pfad = 2 × Wurzel + 82, MAX_PATH 260
constexpr unsigned long long kGiB = 1024ull * 1024 * 1024;
struct RootCheck {
    bool writable = true, too_long = false, low_space = false;
    // Nicht-ASCII im Pfad: psxrecomp liest die Liste der erzeugten Quellen mit
    // file(STRINGS), das an Umlauten trennt; der Build scheitert (docs/NOTES.md).
    bool non_ascii = false;
    unsigned long long need_bytes = 0, free_bytes = 0;
    bool ok() const { return writable && !too_long && !low_space && !non_ascii; }
};
RootCheck check_root(const std::string& root, bool windows, int games, bool toolchain_missing,
                     unsigned long long free_bytes, bool writable);
// Liest freien Platz und Schreibrecht des Ordners vom Dateisystem.
void probe_root(const std::string& root, unsigned long long* free_bytes, bool* writable);
