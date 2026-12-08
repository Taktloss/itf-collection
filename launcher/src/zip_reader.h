// zip_reader.h – kleiner ZIP-Leser für den Texturpaket-Import.
//
// Liest das Zentralverzeichnis und entpackt Einträge mit den Methoden
// „stored“ (0) und „deflate“ (8); Inflate kommt aus stb_image.h
// (recomp-ui). Kein ZIP64, keine Verschlüsselung: beides meldet einen Fehler.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct ZipEntry {
    std::string name;
    uint32_t method = 0, flags = 0, crc32 = 0;
    uint64_t compressed = 0, size = 0, local_offset = 0;
};

bool zip_list(const std::string& zip_path, std::vector<ZipEntry>& entries, std::string& error);
// Prüft nur, ob zip_read den Eintrag lesen kann (Methode, Verschlüsselung, Größe).
bool zip_entry_supported(const ZipEntry& entry, std::string& error);
bool zip_read(const std::string& zip_path, const ZipEntry& entry, std::vector<unsigned char>& data,
              std::string& error);
uint32_t zip_crc32(const unsigned char* data, size_t size);
