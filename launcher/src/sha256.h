// sha256.h – SHA-256 (FIPS 180-4) ohne Abhängigkeiten, für Downloads.
#pragma once

#include <cstddef>
#include <string>

// Kleinbuchstaben-Hex.
std::string sha256_hex(const unsigned char* data, size_t size);
// Leer bei Lesefehler.
std::string sha256_file(const std::string& path);
