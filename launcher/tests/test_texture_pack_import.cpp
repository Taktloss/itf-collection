// Test von ZIP-Leser, Import und Entfernen (src/texture_pack_import.h).
// Die Test-ZIPs baut der Test selbst; es werden keine echten Pakete benutzt.
#include "texture_pack_import.h"
#include "zip_reader.h"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <zlib.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FEHLER: %s\n", what); failures++; }
}

using Bytes = std::vector<unsigned char>;

static Bytes text(const std::string& s) { return Bytes(s.begin(), s.end()); }

static Bytes random_bytes(size_t n, unsigned seed) {
    std::mt19937 rng(seed);
    Bytes b(n);
    for (auto& c : b) c = (unsigned char)(rng() % 7);  // gut komprimierbar
    return b;
}

static void put16(Bytes& o, uint32_t v) { o.push_back(v & 0xff); o.push_back((v >> 8) & 0xff); }
static void put32(Bytes& o, uint32_t v) { put16(o, v & 0xffff); put16(o, v >> 16); }

// Dünn besetzte Daten (wie Texturen mit viel Transparenz), mit zlib roh
// komprimiert: Solche Ströme lehnte der Inflate aus stb_image.h ab
// („bad huffman code“), echte ZIP-Werkzeuge erzeugen sie aber.
static Bytes sparse_bytes(size_t n) {
    unsigned s = 12345;
    auto rnd = [&]() { s = s * 1103515245u + 12345u; return s >> 16; };
    Bytes b(n);
    for (auto& c : b) c = rnd() % 50 == 0 ? (unsigned char)(rnd() & 0xff) : 0;
    return b;
}

static Bytes zlib_raw_deflate(const Bytes& in, int level) {
    z_stream z{};
    deflateInit2(&z, level, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
    Bytes out(deflateBound(&z, (uLong)in.size()));
    z.next_in = (Bytef*)in.data();
    z.avail_in = (uInt)in.size();
    z.next_out = out.data();
    z.avail_out = (uInt)out.size();
    deflate(&z, Z_FINISH);
    out.resize(out.size() - z.avail_out);
    deflateEnd(&z);
    return out;
}

struct TestEntry {
    std::string name;
    Bytes data;
    bool deflate = false;
    uint32_t flags = 0;
    bool corrupt = false;  // ein Datenbyte nach der CRC-Berechnung ändern
    int zlib_level = 0;    // >0: mit zlib statt stb_image_write komprimieren
};

static void write_zip(const fs::path& path, const std::vector<TestEntry>& entries) {
    Bytes out, central;
    for (const auto& e : entries) {
        const uint32_t crc = zip_crc32(e.data.data(), e.data.size());
        Bytes payload = e.data;
        if (e.zlib_level > 0) {
            payload = zlib_raw_deflate(e.data, e.zlib_level);
        } else if (e.deflate) {
            int len = 0;
            unsigned char* z = stbi_zlib_compress((unsigned char*)e.data.data(), (int)e.data.size(), &len, 8);
            payload.assign(z + 2, z + len - 4);  // zlib-Kopf und Adler-32 weg: rohes Deflate
            STBIW_FREE(z);
        }
        if (e.corrupt) payload[payload.size() / 2] ^= 0x55;
        const uint32_t offset = (uint32_t)out.size();
        put32(out, 0x04034b50); put16(out, 20); put16(out, e.flags); put16(out, e.deflate || e.zlib_level ? 8 : 0);
        put16(out, 0); put16(out, 0); put32(out, crc); put32(out, (uint32_t)payload.size());
        put32(out, (uint32_t)e.data.size()); put16(out, (uint32_t)e.name.size()); put16(out, 0);
        out.insert(out.end(), e.name.begin(), e.name.end());
        out.insert(out.end(), payload.begin(), payload.end());

        put32(central, 0x02014b50); put16(central, 20); put16(central, 20); put16(central, e.flags);
        put16(central, e.deflate || e.zlib_level ? 8 : 0); put16(central, 0); put16(central, 0); put32(central, crc);
        put32(central, (uint32_t)payload.size()); put32(central, (uint32_t)e.data.size());
        put16(central, (uint32_t)e.name.size()); put16(central, 0); put16(central, 0);
        put16(central, 0); put16(central, 0); put32(central, 0); put32(central, offset);
        central.insert(central.end(), e.name.begin(), e.name.end());
    }
    const uint32_t cd_offset = (uint32_t)out.size();
    out.insert(out.end(), central.begin(), central.end());
    put32(out, 0x06054b50); put16(out, 0); put16(out, 0);
    put16(out, (uint32_t)entries.size()); put16(out, (uint32_t)entries.size());
    put32(out, (uint32_t)central.size()); put32(out, cd_offset); put16(out, 0);
    std::ofstream(path, std::ios::binary).write((const char*)out.data(), (std::streamsize)out.size());
}

static Bytes read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return Bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

static void write_file(const fs::path& p, const Bytes& b) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary).write((const char*)b.data(), (std::streamsize)b.size());
}

static std::string read_text(const fs::path& p) {
    const Bytes b = read_file(p);
    return std::string(b.begin(), b.end());
}

static const char* kWidescreen =
    "format_version = 2\n\n[[package]]\nid = \"itf.enhancement.widescreen\"\nversion = \"1.0.0\"\n\n"
    "[[feature]]\npackage_id = \"itf.enhancement.widescreen\"\nid = \"widescreen\"\nenabled = true\n";

static fs::path make_game(const fs::path& root, const char* name, bool with_state) {
    const fs::path g = root / name;
    fs::create_directories(g / "mods/bundled/psx.enhancement.hd-textures/1.0.0");
    write_file(g / "mods/bundled/psx.enhancement.hd-textures/1.0.0/manifest.toml", text("# Test\n"));
    if (with_state) write_file(g / "mods/state.toml", text(kWidescreen));
    return g;
}

int main() {
    const char* tmp = std::getenv("TMPDIR");
    const fs::path root = fs::path(tmp && *tmp ? tmp : "/tmp") /
                          ("itf_texture_import_test_" + std::to_string((unsigned)std::random_device{}()));
    fs::remove_all(root);
    fs::create_directories(root);
    const std::string serial = "SLES-02448";
    std::string err;

    // import_zip_deflate
    const fs::path game = make_game(root, "game", true);
    const fs::path pack = game / "mods/texture-packs" / serial;
    const Bytes a = random_bytes(4096, 1);
    write_zip(root / "deflate.ZIP", {{"pack/replacements/a.png", a, true},
                                     {"pack/config.yaml", text("ResizeTextures: true\n")}});
    size_t images = 0;
    bool ok = texture_pack_import((root / "deflate.ZIP").string(), game.string(), serial, nullptr, err, &images);
    if (!ok) std::printf("  %s\n", err.c_str());
    check(ok && images == 1, "import_zip_deflate: Rückgabe");
    check(read_file(pack / "replacements/a.png") == a, "import_zip_deflate: Bild bytegleich");
    check(fs::exists(pack / "config.yaml"), "import_zip_deflate: config.yaml");
    std::string state = read_text(game / "mods/state.toml");
    check(state.find("itf.enhancement.widescreen") != std::string::npos, "import_zip_deflate: Widescreen bleibt");
    check(state.find("version = \"1.0.0\"\n\n[[feature]]\npackage_id = \"psx.enhancement.hd-textures\"") !=
              std::string::npos, "import_zip_deflate: Version aus bundled/");
    check(state.find("replacements = \"true\"") != std::string::npos, "import_zip_deflate: Ersatzbilder an");
    check(texture_pack_present(game.string(), serial), "import_zip_deflate: present");
    check(!fs::exists(pack / "replacements.import-tmp"), "import_zip_deflate: kein Zwischenordner");

    // import_zip_zlib_deflate
    const fs::path gamez = make_game(root, "gamez", true);
    const Bytes sparse = sparse_bytes(3277);
    TestEntry ze{"replacements/s.png", sparse};
    ze.zlib_level = 1;
    write_zip(root / "zlib.zip", {ze});
    ok = texture_pack_import((root / "zlib.zip").string(), gamez.string(), serial, nullptr, err);
    if (!ok) std::printf("  %s\n", err.c_str());
    check(ok && read_file(gamez / "mods/texture-packs" / serial / "replacements/s.png") == sparse,
          "import_zip_zlib_deflate");

    // import_folder
    const fs::path game2 = make_game(root, "game2", true);
    write_file(root / "folder/a.png", text("A"));
    write_file(root / "folder/b/c.png", text("C"));
    ok = texture_pack_import((root / "folder").string(), game2.string(), serial, nullptr, err);
    const fs::path pack2 = game2 / "mods/texture-packs" / serial;
    check(ok && read_text(pack2 / "replacements/a.png") == "A" &&
              read_text(pack2 / "replacements/b/c.png") == "C", "import_folder");

    // reimport_replaces
    write_file(pack / "dumps/keep.png", text("K"));
    write_zip(root / "second.zip", {{"z.png", text("Z")}});
    size_t calls = 0, last_done = 0, last_total = 0;
    ok = texture_pack_import((root / "second.zip").string(), game.string(), serial,
                             [&](size_t d, size_t t) { calls++; last_done = d; last_total = t; }, err);
    check(ok && !fs::exists(pack / "replacements/a.png") && fs::exists(pack / "replacements/z.png"),
          "reimport_replaces: altes Bild weg, neues da");
    check(!fs::exists(pack / "config.yaml"), "reimport_replaces: config.yaml weg");
    check(read_text(pack / "dumps/keep.png") == "K", "reimport_replaces: Dumps bleiben");
    check(calls > 0 && last_done == last_total, "reimport_replaces: Fortschritt bis zum Ende");

    // rejects_dotdot_zip
    write_zip(root / "evil.zip", {{"replacements/ok.png", text("O")}, {"../../evil.png", text("E")}});
    ok = texture_pack_import((root / "evil.zip").string(), game.string(), serial, nullptr, err);
    check(!ok && !fs::exists(game / "mods/evil.png") && !fs::exists(root / "evil.png") &&
              !fs::exists(game / "evil.png"), "rejects_dotdot_zip: abgelehnt, nichts geschrieben");
    check(fs::exists(pack / "replacements/z.png"), "rejects_dotdot_zip: Paket unverändert");

    // unsupported_entry
    TestEntry enc{"replacements/e.png", text("E")};
    enc.flags = 1;
    write_zip(root / "enc.zip", {{"replacements/ok.png", text("O")}, enc});
    ok = texture_pack_import((root / "enc.zip").string(), game.string(), serial, nullptr, err);
    check(!ok && err.find("nicht unterstützt") != std::string::npos, "unsupported_entry: Meldung");
    check(fs::exists(pack / "replacements/z.png") && !fs::exists(pack / "replacements/ok.png"),
          "unsupported_entry: Paket unverändert");
    check(!fs::exists(pack / "replacements.import-tmp"), "unsupported_entry: kein Zwischenordner");

    // bad_crc
    TestEntry bad{"replacements/b.png", random_bytes(512, 2)};
    bad.corrupt = true;
    write_zip(root / "bad.zip", {bad});
    ok = texture_pack_import((root / "bad.zip").string(), game.string(), serial, nullptr, err);
    check(!ok && fs::exists(pack / "replacements/z.png"), "bad_crc");

    // locked_old_pack: Das alte Paket lässt sich nur teilweise löschen
    // (Datei gesperrt bzw. Ordner schreibgeschützt). Der Import darf das alte
    // Paket nicht halb zerstört zurücklassen.
#ifndef _WIN32
    {
        const fs::path gl = make_game(root, "gamel", true);
        const fs::path pl = gl / "mods/texture-packs" / serial;
        write_file(pl / "replacements/a.png", text("A"));
        write_file(pl / "replacements/sub/b.png", text("B"));
        write_file(pl / "config.yaml", text("old\n"));
        fs::permissions(pl / "replacements/sub", fs::perms::owner_write, fs::perm_options::remove);
        write_zip(root / "new.zip", {{"n.png", text("N")}});
        ok = texture_pack_import((root / "new.zip").string(), gl.string(), serial, nullptr, err);
        const bool old_intact = read_text(pl / "replacements/a.png") == "A" &&
                                read_text(pl / "replacements/sub/b.png") == "B" &&
                                read_text(pl / "config.yaml") == "old\n";
        const bool new_in_place = read_text(pl / "replacements/n.png") == "N" &&
                                  !fs::exists(pl / "replacements/a.png") && !fs::exists(pl / "config.yaml");
        check((ok && new_in_place) || (!ok && old_intact), "locked_old_pack: alt ganz oder neu ganz");
        std::error_code ec;
        for (auto& d : {pl / "replacements/sub", pl / "replacements.old/sub"})
            fs::permissions(d, fs::perms::owner_all, fs::perm_options::add, ec);
    }
#endif

    // invalid_utf8_name: Namen ohne UTF-8 (alte Windows-ZIP-Werkzeuge) dürfen
    // keinen Absturz auslösen, nur eine Meldung oder einen normalen Import.
    {
        const fs::path gu = make_game(root, "gameu", true);
        write_zip(root / "cp437.zip", {{"replacements/\x9A" "bersetzung.png", text("U")}});
        err.clear();
        ok = texture_pack_import((root / "cp437.zip").string(), gu.string(), serial, nullptr, err);
        check(ok || !err.empty(), "invalid_utf8_name: kein Absturz, Meldung bei Fehler");
    }

    // remove
    ok = texture_pack_remove(game.string(), serial, err);
    state = read_text(game / "mods/state.toml");
    check(ok && !fs::exists(pack / "replacements"), "remove: replacements/ weg");
    check(read_text(pack / "dumps/keep.png") == "K", "remove: Dumps bleiben");
    check(state.find("hd-textures") == std::string::npos &&
              state.find("itf.enhancement.widescreen") != std::string::npos, "remove: state.toml");
    check(!texture_pack_present(game.string(), serial), "remove: nicht mehr present");

    // no_state_file
    const fs::path game3 = make_game(root, "game3", false);
    ok = texture_pack_import((root / "deflate.ZIP").string(), game3.string(), serial, nullptr, err);
    state = read_text(game3 / "mods/state.toml");
    check(ok && state.rfind("format_version = 2", 0) == 0 &&
              state.find("psx.enhancement.hd-textures") != std::string::npos, "no_state_file");

    fs::remove_all(root);
    if (failures == 0) std::printf("alle Prüfungen bestanden\n");
    return failures == 0 ? 0 : 1;
}
