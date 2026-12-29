// texture_pack_import.cpp – siehe texture_pack_import.h.
#include "texture_pack_import.h"

#include "texture_pack_rules.h"
#include "zip_reader.h"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

namespace {

fs::path u8(const std::string& s) { return fs::u8path(s); }

fs::path pack_dir(const std::string& game_dir, const std::string& serial) {
    return u8(game_dir) / "mods" / "texture-packs" / u8(serial);
}

bool is_zip(const std::string& source) {
    std::string ext = u8(source).extension().u8string();
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    return ext == ".zip";
}

bool write_bytes(const fs::path& path, const unsigned char* data, size_t size, std::string& error) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write((const char*)data, (std::streamsize)size);
    f.close();
    if (ec || !f) {
        error = "Datei lässt sich nicht schreiben: " + path.u8string();
        return false;
    }
    return true;
}

bool read_bytes(const fs::path& path, std::vector<unsigned char>& data) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    data.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !f.bad();
}

// state.toml über eine Zwischendatei schreiben.
bool update_state(const std::string& game_dir, bool enabled, std::string& error) {
    const fs::path mods = u8(game_dir) / "mods";
    const fs::path state = mods / "state.toml";
    std::string text;
    {
        std::ifstream f(state, std::ios::binary);
        if (f) {
            std::stringstream ss;
            ss << f.rdbuf();
            text = ss.str();
        }
    }
    const std::string out =
        mod_state_set_hd_textures(text, enabled, hd_textures_bundled_version(game_dir));
    const fs::path tmp = mods / "state.toml.tmp";
    if (!write_bytes(tmp, (const unsigned char*)out.data(), out.size(), error)) return false;
    std::error_code ec;
    fs::rename(tmp, state, ec);
    if (ec) {
        fs::remove(tmp, ec);
        error = "Mod-Auswahl (state.toml) lässt sich nicht speichern.";
        return false;
    }
    return true;
}

}  // namespace

std::string hd_textures_bundled_version(const std::string& game_dir) {
    return bundled_version(game_dir, "psx.enhancement.hd-textures");
}

std::string bundled_version(const std::string& game_dir, const std::string& package) {
    const fs::path dir = u8(game_dir) / "mods" / "bundled" / package;
    std::error_code ec;
    std::vector<std::string> versions;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ec)) versions.push_back(it->path().filename().u8string());
    return versions.size() == 1 ? versions[0] : std::string();
}

namespace {

bool present_impl(const std::string& game_dir, const std::string& serial) {
    std::vector<PackCopy> copies;
    std::vector<std::string> paths;
    std::string error;
    const fs::path dir = pack_dir(game_dir, serial) / "replacements";
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec))
            paths.push_back("replacements/" + fs::relative(it->path(), dir, ec).generic_u8string());
    return !paths.empty() && texture_pack_plan(paths, copies, error);
}

bool import_impl(const std::string& source, const std::string& game_dir,
                 const std::string& serial, const ImportProgress& progress,
                 std::string& error, size_t* image_count) {
    const bool zip = is_zip(source);
    std::vector<std::string> paths;
    std::map<std::string, ZipEntry> zip_entries;
    std::error_code ec;
    if (zip) {
        std::vector<ZipEntry> entries;
        if (!zip_list(source, entries, error)) return false;
        for (auto& e : entries) {
            paths.push_back(e.name);
            zip_entries[e.name] = e;
        }
    } else {
        const fs::path root = u8(source);
        if (!fs::is_directory(root, ec)) {
            error = "Quelle ist weder eine ZIP-Datei noch ein Ordner.";
            return false;
        }
        for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec))
                paths.push_back(fs::relative(it->path(), root, ec).generic_u8string());
        if (ec) {
            error = "Ordner lässt sich nicht lesen: " + ec.message();
            return false;
        }
    }

    std::vector<PackCopy> copies;
    if (!texture_pack_plan(paths, copies, error)) return false;
    if (zip)
        for (const auto& c : copies)
            if (!zip_entry_supported(zip_entries[c.source], error)) return false;

    const fs::path pack = pack_dir(game_dir, serial);
    const fs::path tmp = pack / "replacements.import-tmp";
    const fs::path replacements = pack / "replacements";
    const fs::path old = pack / "replacements.old";
    const fs::path config = pack / "config.yaml";
    const fs::path config_new = pack / "config.yaml.new";
    const fs::path config_old = pack / "config.yaml.old";
    // Reste eines früheren, unterbrochenen Imports.
    fs::remove_all(tmp, ec);
    fs::remove_all(old, ec);
    fs::remove(config_new, ec);
    fs::remove(config_old, ec);
    ec.clear();
    fs::create_directories(tmp, ec);
    if (ec) {
        error = "Paketordner lässt sich nicht anlegen: " + pack.u8string();
        return false;
    }
    auto fail = [&]() {
        std::error_code ignored;
        fs::remove_all(tmp, ignored);
        fs::remove(config_new, ignored);
        return false;
    };

    size_t done = 0, images = 0;
    bool has_config = false;
    std::vector<unsigned char> data;
    for (const auto& c : copies) {
        if (zip) {
            if (!zip_read(source, zip_entries[c.source], data, error)) return fail();
        } else if (!read_bytes(u8(source) / u8(c.source), data)) {
            error = "Datei lässt sich nicht lesen: " + c.source;
            return fail();
        }
        const bool is_config = c.target == "config.yaml";
        const fs::path target = is_config ? config_new
                                          : tmp / u8(c.target.substr(std::string("replacements/").size()));
        if (!write_bytes(target, data.data(), data.size(), error)) return fail();
        has_config |= is_config;
        images += is_config ? 0 : 1;
        if (progress) progress(++done, copies.size());
    }

    // Tausch: Altes zur Seite (umbenennen geht auch, wenn einzelne Dateien
    // gesperrt sind), Neues an seine Stelle, Altes erst danach löschen. Bei
    // einem Fehler wird zurückgerollt; das alte Paket bleibt ganz.
    const bool had_config = fs::exists(config, ec);
    const bool had_replacements = fs::exists(replacements, ec);
    if (had_config) {
        fs::rename(config, config_old, ec);
        if (ec) { error = "config.yaml lässt sich nicht ersetzen: " + ec.message(); return fail(); }
    }
    auto restore_config = [&]() {
        std::error_code ignored;
        if (had_config) fs::rename(config_old, config, ignored);
    };
    if (had_replacements) {
        fs::rename(replacements, old, ec);
        if (ec) {
            error = "Altes Paket lässt sich nicht ersetzen: " + ec.message();
            restore_config();
            return fail();
        }
    }
    fs::rename(tmp, replacements, ec);
    if (ec) {
        error = "Paket lässt sich nicht übernehmen: " + ec.message();
        std::error_code ignored;
        if (had_replacements) fs::rename(old, replacements, ignored);
        restore_config();
        return fail();
    }
    if (has_config) fs::rename(config_new, config, ec);
    std::error_code ignored;
    fs::remove_all(old, ignored);
    fs::remove(config_old, ignored);
    if (image_count) *image_count = images;
    return update_state(game_dir, true, error);
}

bool remove_impl(const std::string& game_dir, const std::string& serial, std::string& error) {
    const fs::path pack = pack_dir(game_dir, serial);
    std::error_code ec;
    fs::remove_all(pack / "replacements", ec);
    if (!ec) fs::remove(pack / "config.yaml", ec);
    if (ec) {
        error = "Paket lässt sich nicht löschen: " + ec.message();
        return false;
    }
    return update_state(game_dir, false, error);
}

}  // namespace

// Dateisystem-Ausnahmen (z. B. Namen ohne gültiges UTF-8 unter Windows)
// werden zur Meldung, statt den Launcher zu beenden.
bool texture_pack_present(const std::string& game_dir, const std::string& serial) {
    try {
        return present_impl(game_dir, serial);
    } catch (const std::exception&) {
        return false;
    }
}

bool texture_pack_import(const std::string& source, const std::string& game_dir,
                         const std::string& serial, const ImportProgress& progress,
                         std::string& error, size_t* image_count) {
    try {
        return import_impl(source, game_dir, serial, progress, error, image_count);
    } catch (const std::exception& e) {
        error = std::string("Ungültiger Dateiname im Paket (") + e.what() + ").";
        std::error_code ignored;
        fs::remove_all(pack_dir(game_dir, serial) / "replacements.import-tmp", ignored);
        return false;
    }
}

bool texture_pack_remove(const std::string& game_dir, const std::string& serial,
                         std::string& error) {
    try {
        return remove_impl(game_dir, serial, error);
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}
