// setup_python.cpp – siehe setup_python.h.
#include "setup_python.h"

#include "sha256.h"
#include "zip_reader.h"

#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

// python.org nennt nur MD5 (31d4552395818632076260d39c5ce6cf); die SHA-256
// stammt aus der so geprüften Datei (NOTES Phase 9). Ein Wechsel der Version
// ist eine Projektänderung mit neuem Test.
const PythonPackage kPython = {
    "3.13.11", "https://www.python.org/ftp/python/3.13.11/python-3.13.11-embed-amd64.zip",
    "1ec066fb61ba5e8c73e29e048cd07c26850f74585e3a116005135b31b8004890", 10927990ULL};

namespace {

// Nur einfache relative Namen: kein absoluter Pfad, kein „..“, kein „\“.
bool safe_name(const std::string& name) {
    if (name.empty() || name[0] == '/' || name.find('\\') != std::string::npos ||
        name.find(':') != std::string::npos)
        return false;
    size_t start = 0;
    while (start <= name.size()) {
        size_t end = name.find('/', start);
        if (end == std::string::npos) end = name.size();
        if (name.compare(start, end - start, "..") == 0 && end - start == 2) return false;
        start = end + 1;
    }
    return true;
}

bool ends_with(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

}  // namespace

bool install_python_zip(const std::string& zip_path, const std::string& sha256, const std::string& dest_dir,
                        std::string& error) {
    if (sha256_file(zip_path) != sha256) {
        error = "Prüfsumme passt nicht (Download beschädigt)";
        return false;
    }
    std::vector<ZipEntry> entries;
    if (!zip_list(zip_path, entries, error)) return false;
    for (const auto& e : entries) {
        if (!safe_name(e.name)) {
            error = "Ungültiger Name im Python-Paket: " + e.name;
            return false;
        }
    }
    const fs::path dest = fs::u8path(dest_dir);
    fs::path fresh = dest, old = dest;
    fresh += ".new";
    old += ".old";
    std::error_code ec;
    fs::remove_all(fresh, ec);
    fs::remove_all(old, ec);
    auto fail = [&](const std::string& msg) {
        error = msg;
        fs::remove_all(fresh, ec);
        return false;
    };
    fs::create_directories(fresh, ec);
    if (ec) return fail("Ordner lässt sich nicht anlegen: " + fresh.u8string());
    for (const auto& e : entries) {
        // Die ._pth schaltet den isolierten Modus ein: dann fehlt der
        // Skriptordner in sys.path und psxrecomp findet seine Module nicht.
        if (ends_with(e.name, "._pth")) continue;
        const fs::path target = fresh / fs::u8path(e.name);
        if (ends_with(e.name, "/")) {
            fs::create_directories(target, ec);
            continue;
        }
        std::vector<unsigned char> data;
        if (!zip_read(zip_path, e, data, error)) return fail(error);
        fs::create_directories(target.parent_path(), ec);
        std::ofstream out(target, std::ios::binary);
        out.write((const char*)data.data(), (std::streamsize)data.size());
        if (!out) return fail("Schreiben fehlgeschlagen: " + target.u8string());
    }
    if (fs::exists(dest)) {
        fs::rename(dest, old, ec);
        if (ec) return fail("Altes Python lässt sich nicht ersetzen: " + ec.message());
    }
    fs::rename(fresh, dest, ec);
    if (ec) {
        std::error_code ec2;
        if (fs::exists(old)) fs::rename(old, dest, ec2);
        return fail("Python lässt sich nicht einsetzen: " + ec.message());
    }
    fs::remove_all(old, ec);
    return true;
}
