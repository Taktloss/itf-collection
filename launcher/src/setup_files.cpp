// setup_files.cpp – siehe setup_files.h.
#include "setup_files.h"
#include "app_icon.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

namespace fs = std::filesystem;

namespace {

// Persönliche Dateien je Spiel: wie USER_PATHS in tools/itf_install.py, dazu
// keybinds.ini (die Runtime speichert umbelegte Tasten dort).
const char* const kUserPaths[] = {"mc", "settings.toml", "input.ini", "disc.cfg", "mods/state.toml",
                                  "mods/texture-packs", "bestzeiten.txt", "keybinds.ini"};

// Kopiert src (Datei oder Ordner) nach dst, ohne Vorhandenes zu überschreiben.
int copy_missing(const fs::path& src, const fs::path& dst, std::error_code& ec) {
    int n = 0;
    if (fs::is_regular_file(src, ec)) {
        if (fs::exists(dst, ec)) return 0;
        fs::create_directories(dst.parent_path(), ec);
        if (fs::copy_file(src, dst, ec)) n++;
        return n;
    }
    if (!fs::is_directory(src, ec)) return 0;
    for (auto it = fs::recursive_directory_iterator(src, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        n += copy_missing(it->path(), dst / fs::relative(it->path(), src, ec), ec);
    }
    return n;
}

std::string escape_exec(const std::string& s) {
    // Desktop Entry Spec: in Anführungszeichen \ " ` $ mit Backslash schützen.
    std::string out;
    for (char c : s) {
        if (c == '\\' || c == '"' || c == '`' || c == '$') out += '\\';
        out += c;
    }
    return out;
}

}  // namespace

std::string read_disc_cfg(const std::string& game_dir) {
    std::ifstream f(fs::u8path(game_dir) / "disc.cfg");
    std::string line;
    if (!f || !std::getline(f, line)) return {};
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    return line;
}

MigrateResult migrate_install(const std::string& old_root, const std::string& new_root) {
    MigrateResult r;
    std::error_code ec;
    const fs::path old_play = fs::u8path(old_root) / "play", new_play = fs::u8path(new_root) / "play";
    if (!fs::is_directory(old_play / "games", ec)) {
        r.message = "Im gewählten Ordner gibt es keine Installation (play/games fehlt).";
        return r;
    }
    if (fs::equivalent(fs::u8path(old_root), fs::u8path(new_root), ec)) {
        r.message = "Das ist der Ordner dieser Version. Bitte den Ordner der alten Version wählen.";
        return r;
    }
    for (const auto& game : fs::directory_iterator(old_play / "games", ec)) {
        if (!game.is_directory(ec)) continue;
        const fs::path dst = new_play / "games" / game.path().filename();
        for (const char* p : kUserPaths) r.files += copy_missing(game.path() / p, dst / p, ec);
    }
    r.files += copy_missing(old_play / "config", new_play / "config", ec);
    // Signaturschlüssel der Android-APK: Mit einem neuen Schlüssel ließe sich
    // die App auf dem Handy nicht mehr aktualisieren (Spielstände dort weg).
    r.files += copy_missing(old_play / "android" / "itf.keystore", new_play / "android" / "itf.keystore", ec);
    r.ok = true;
    r.message = r.files ? std::to_string(r.files) + " Datei(en) übernommen (Spielstände, Einstellungen, "
                                                    "Texturpakete)."
                        : "Nichts zu übernehmen: alles ist schon da.";
    return r;
}

std::string desktop_entry(const std::string& exe, const std::string& icon) {
    std::string d = "[Desktop Entry]\n"
                    "Type=Application\n"
                    "Name=International Track & Field Collection\n"
                    "Comment=ITF und ITF 2, nativ gebaut aus der eigenen Disc\n"
                    "Exec=\"" + escape_exec(exe) + "\"\n"
                    "Path=" + fs::u8path(exe).parent_path().u8string() + "\n";
    if (!icon.empty()) d += "Icon=" + icon + "\n";
    d += "Terminal=false\nCategories=Game;\n";
    return d;
}

bool create_shortcut(const std::string& exe) {
#ifdef _WIN32
    PWSTR desktop = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktop))) return false;
    const fs::path lnk = fs::path(desktop) / L"ITF Collection.lnk";
    CoTaskMemFree(desktop);
    const fs::path target = fs::u8path(exe);
    const bool init = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    bool ok = false;
    IShellLinkW* link = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                   (void**)&link))) {
        link->SetPath(target.wstring().c_str());
        link->SetWorkingDirectory(target.parent_path().wstring().c_str());
        IPersistFile* file = nullptr;
        if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, (void**)&file))) {
            ok = SUCCEEDED(file->Save(lnk.wstring().c_str(), TRUE));
            file->Release();
        }
        link->Release();
    }
    if (init) CoUninitialize();
    return ok;
#else
    fs::path dir;
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg) dir = xdg;
    else if (const char* home = std::getenv("HOME"); home && *home) dir = fs::path(home) / ".local/share";
    else return false;
    // Icon nach icons/hicolor (Name statt Pfad, damit es im Menü überall gefunden wird).
    std::error_code ec;
    const fs::path icons = dir / "icons/hicolor/256x256/apps";
    fs::create_directories(icons, ec);
    size_t icon_size = 0;
    const unsigned char* icon_data = app_icon_png(&icon_size);
    std::ofstream icon(icons / "itf-collection.png", std::ios::binary);
    icon.write(reinterpret_cast<const char*>(icon_data), static_cast<std::streamsize>(icon_size));
    const bool icon_ok = icon.good();
    icon.close();
    dir /= "applications";
    fs::create_directories(dir, ec);
    std::ofstream f(dir / "itf-collection.desktop");
    f << desktop_entry(exe, icon_ok ? "itf-collection" : "");
    return f.good();
#endif
}
