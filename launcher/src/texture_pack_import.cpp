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
    const fs::path dir = u8(game_dir) / "mods" / "bundled" / "psx.enhancement.hd-textures";
    std::error_code ec;
    std::vector<std::string> versions;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ec)) versions.push_back(it->path().filename().u8string());
    return versions.size() == 1 ? versions[0] : std::string();
}

bool texture_pack_present(const std::string& game_dir, const std::string& serial) {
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

bool texture_pack_import(const std::string& source, const std::string& game_dir,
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
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);
    if (ec) {
        error = "Paketordner lässt sich nicht anlegen: " + pack.u8string();
        return false;
    }
    auto fail = [&]() {
        std::error_code ignored;
        fs::remove_all(tmp, ignored);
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
        // Ersatzbilder in den Zwischenordner, config.yaml dorthin als Datei
        // „config.yaml“ neben replacements/ (erst nach dem Umbenennen).
        const bool config = c.target == "config.yaml";
        const fs::path target = config ? tmp / ".config.yaml"
                                       : tmp / u8(c.target.substr(std::string("replacements/").size()));
        if (!write_bytes(target, data.data(), data.size(), error)) return fail();
        has_config |= config;
        images += config ? 0 : 1;
        if (progress) progress(++done, copies.size());
    }

    // Umschalten: altes replacements/ weg, Zwischenordner an seine Stelle.
    const fs::path config_tmp = tmp / ".config.yaml";
    const fs::path config = pack / "config.yaml";
    fs::remove(config, ec);
    if (has_config) {
        fs::rename(config_tmp, config, ec);
        if (ec) { error = "config.yaml lässt sich nicht übernehmen."; return fail(); }
    }
    fs::remove_all(pack / "replacements", ec);
    fs::rename(tmp, pack / "replacements", ec);
    if (ec) {
        error = "Paket lässt sich nicht übernehmen: " + ec.message();
        return fail();
    }
    if (image_count) *image_count = images;
    return update_state(game_dir, true, error);
}

bool texture_pack_remove(const std::string& game_dir, const std::string& serial,
                         std::string& error) {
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
