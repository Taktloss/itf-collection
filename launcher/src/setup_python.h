// setup_python.h – Embeddable-Python für Windows (.tools/python).
//
// Python kann sich nicht selbst laden; der Launcher holt es (setup_download.h)
// und entpackt es hier.
#pragma once

#include <string>

struct PythonPackage {
    const char* version;
    const char* url;
    const char* sha256;
    unsigned long long size;
};
extern const PythonPackage kPython;

// Prüft die SHA-256 von zip_path und entpackt alles außer *._pth nach
// dest_dir. Ein vorhandenes dest_dir wird erst ersetzt, wenn alles
// geschrieben ist; bei Fehlern bleibt es unverändert.
bool install_python_zip(const std::string& zip_path, const std::string& sha256, const std::string& dest_dir,
                        std::string& error);
