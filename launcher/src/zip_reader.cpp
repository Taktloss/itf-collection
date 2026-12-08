// zip_reader.cpp – siehe zip_reader.h.
#include "zip_reader.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

// Inflate über zlib (inflateInit2 mit -15 = rohes Deflate wie in ZIP).
// Der Inflate aus stb_image.h lehnt gültige Ströme ab („bad huffman code“),
// siehe Test import_zip_zlib_deflate.
#include <zlib.h>

namespace {

constexpr uint64_t kMaxEntry = 256ull << 20;  // 256 MiB je Datei

uint32_t rd16(const unsigned char* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
uint32_t rd32(const unsigned char* p) { return rd16(p) | (rd16(p + 2) << 16); }

bool read_at(std::ifstream& f, uint64_t offset, unsigned char* out, size_t size) {
    f.clear();
    f.seekg((std::streamoff)offset);
    f.read((char*)out, (std::streamsize)size);
    return (size_t)f.gcount() == size;
}

std::ifstream open(const std::string& path) {
    return std::ifstream(std::filesystem::u8path(path), std::ios::binary);
}

}  // namespace

uint32_t zip_crc32(const unsigned char* data, size_t size) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; i++) crc = table[(crc ^ data[i]) & 0xff] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

bool zip_list(const std::string& zip_path, std::vector<ZipEntry>& entries, std::string& error) {
    entries.clear();
    std::ifstream f = open(zip_path);
    if (!f) { error = "ZIP-Datei lässt sich nicht öffnen."; return false; }
    f.seekg(0, std::ios::end);
    const uint64_t file_size = (uint64_t)f.tellg();
    if (file_size < 22) { error = "Keine gültige ZIP-Datei."; return false; }

    // End-of-central-directory: in den letzten 22 + 65535 Byte suchen.
    const uint64_t tail = file_size < 65557 ? file_size : 65557;
    std::vector<unsigned char> buf((size_t)tail);
    if (!read_at(f, file_size - tail, buf.data(), buf.size())) {
        error = "ZIP-Datei lässt sich nicht lesen.";
        return false;
    }
    long eocd = -1;
    for (long i = (long)buf.size() - 22; i >= 0; i--)
        if (rd32(&buf[(size_t)i]) == 0x06054b50) { eocd = i; break; }
    if (eocd < 0) { error = "Keine gültige ZIP-Datei."; return false; }
    if (eocd >= 20 && rd32(&buf[(size_t)eocd - 20]) == 0x07064b50) {
        error = "ZIP über 4 GB wird nicht unterstützt.";
        return false;
    }
    const unsigned char* e = &buf[(size_t)eocd];
    const uint32_t count = rd16(e + 10);
    const uint32_t cd_size = rd32(e + 12);
    const uint32_t cd_offset = rd32(e + 16);
    if (count == 0xFFFF || cd_size == 0xFFFFFFFFu || cd_offset == 0xFFFFFFFFu) {
        error = "ZIP über 4 GB wird nicht unterstützt.";
        return false;
    }
    if ((uint64_t)cd_offset + cd_size > file_size) { error = "ZIP-Datei ist beschädigt."; return false; }

    std::vector<unsigned char> cd(cd_size);
    if (!read_at(f, cd_offset, cd.data(), cd.size())) { error = "ZIP-Datei ist beschädigt."; return false; }
    size_t p = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (p + 46 > cd.size() || rd32(&cd[p]) != 0x02014b50) {
            error = "ZIP-Datei ist beschädigt.";
            return false;
        }
        const unsigned char* h = &cd[p];
        ZipEntry z;
        z.flags = rd16(h + 8);
        z.method = rd16(h + 10);
        z.crc32 = rd32(h + 16);
        z.compressed = rd32(h + 20);
        z.size = rd32(h + 24);
        const uint32_t name_len = rd16(h + 28), extra_len = rd16(h + 30), comment_len = rd16(h + 32);
        z.local_offset = rd32(h + 42);
        if (z.compressed == 0xFFFFFFFFu || z.size == 0xFFFFFFFFu || z.local_offset == 0xFFFFFFFFu) {
            error = "ZIP über 4 GB wird nicht unterstützt.";
            return false;
        }
        if (p + 46 + name_len > cd.size()) { error = "ZIP-Datei ist beschädigt."; return false; }
        z.name.assign((const char*)h + 46, name_len);
        entries.push_back(std::move(z));
        p += 46 + name_len + extra_len + comment_len;
    }
    return true;
}

bool zip_entry_supported(const ZipEntry& entry, std::string& error) {
    if ((entry.flags & 1) || (entry.method != 0 && entry.method != 8)) {
        error = "Eintrag " + entry.name +
                ": nicht unterstützt (verschlüsselt oder unbekannte Kompression).";
        return false;
    }
    if (entry.size > kMaxEntry || entry.compressed > kMaxEntry) {
        error = "Eintrag " + entry.name + ": größer als 256 MiB, nicht unterstützt.";
        return false;
    }
    return true;
}

bool zip_read(const std::string& zip_path, const ZipEntry& entry, std::vector<unsigned char>& data,
              std::string& error) {
    if (!zip_entry_supported(entry, error)) return false;
    std::ifstream f = open(zip_path);
    unsigned char local[30];
    if (!f || !read_at(f, entry.local_offset, local, sizeof local) || rd32(local) != 0x04034b50) {
        error = "Eintrag " + entry.name + ": ZIP-Datei ist beschädigt.";
        return false;
    }
    const uint64_t start = entry.local_offset + 30 + rd16(local + 26) + rd16(local + 28);
    std::vector<unsigned char> raw((size_t)entry.compressed);
    if (!raw.empty() && !read_at(f, start, raw.data(), raw.size())) {
        error = "Eintrag " + entry.name + ": ZIP-Datei ist beschädigt.";
        return false;
    }
    if (entry.method == 0) {
        data = std::move(raw);
    } else {
        data.assign((size_t)entry.size, 0);
        z_stream z{};
        if (inflateInit2(&z, -15) != Z_OK) {
            error = "Eintrag " + entry.name + ": Entpacker lässt sich nicht starten.";
            return false;
        }
        z.next_in = raw.data();
        z.avail_in = (uInt)raw.size();
        z.next_out = data.data();
        z.avail_out = (uInt)data.size();
        const int status = inflate(&z, Z_FINISH);
        const uint64_t produced = z.total_out;
        inflateEnd(&z);
        if (status != Z_STREAM_END || produced != entry.size) {
            error = "Eintrag " + entry.name + ": lässt sich nicht entpacken.";
            return false;
        }
    }
    if (data.size() != entry.size || zip_crc32(data.data(), data.size()) != entry.crc32) {
        error = "Eintrag " + entry.name + ": Prüfsumme falsch, ZIP-Datei ist beschädigt.";
        return false;
    }
    return true;
}
