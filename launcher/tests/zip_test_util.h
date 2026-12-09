// zip_test_util.h – kleiner ZIP-Schreiber für Tests (nur „stored“).
#pragma once

#include "zip_reader.h"

#include <cstdint>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace ziptest {

inline void put16(std::vector<unsigned char>& o, uint32_t v) {
    o.push_back(v & 0xff);
    o.push_back((v >> 8) & 0xff);
}
inline void put32(std::vector<unsigned char>& o, uint32_t v) {
    put16(o, v & 0xffff);
    put16(o, v >> 16);
}

// entries: Name → Inhalt
inline void write_stored_zip(const std::string& path,
                             const std::vector<std::pair<std::string, std::string>>& entries) {
    std::vector<unsigned char> out, central;
    for (const auto& [name, text] : entries) {
        const uint32_t crc = zip_crc32((const unsigned char*)text.data(), text.size());
        const uint32_t offset = (uint32_t)out.size();
        put32(out, 0x04034b50); put16(out, 20); put16(out, 0); put16(out, 0);
        put16(out, 0); put16(out, 0); put32(out, crc); put32(out, (uint32_t)text.size());
        put32(out, (uint32_t)text.size()); put16(out, (uint32_t)name.size()); put16(out, 0);
        out.insert(out.end(), name.begin(), name.end());
        out.insert(out.end(), text.begin(), text.end());

        put32(central, 0x02014b50); put16(central, 20); put16(central, 20); put16(central, 0);
        put16(central, 0); put16(central, 0); put16(central, 0); put32(central, crc);
        put32(central, (uint32_t)text.size()); put32(central, (uint32_t)text.size());
        put16(central, (uint32_t)name.size()); put16(central, 0); put16(central, 0);
        put16(central, 0); put16(central, 0); put32(central, 0); put32(central, offset);
        central.insert(central.end(), name.begin(), name.end());
    }
    const uint32_t cd_offset = (uint32_t)out.size();
    out.insert(out.end(), central.begin(), central.end());
    put32(out, 0x06054b50); put16(out, 0); put16(out, 0);
    put16(out, (uint32_t)entries.size()); put16(out, (uint32_t)entries.size());
    put32(out, (uint32_t)central.size()); put32(out, cd_offset); put16(out, 0);
    std::ofstream(path, std::ios::binary).write((const char*)out.data(), (std::streamsize)out.size());
}

}  // namespace ziptest
