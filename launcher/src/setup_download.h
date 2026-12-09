// setup_download.h – Datei laden (Windows: WinHTTP; überall: file://) und
// das Embeddable-Python nach .tools/python holen.
#pragma once

#include <functional>
#include <string>

// false aus dem Rückruf bricht ab. total = 0, wenn die Größe unbekannt ist.
using DownloadProgress = std::function<bool(unsigned long long done, unsigned long long total)>;

// Schreibt nach dest + ".part" und benennt erst am Ende um. Bei Fehler oder
// Abbruch bleibt weder .part noch dest. https:// nur unter Windows.
bool download_file(const std::string& url, const std::string& dest, const DownloadProgress& progress,
                   std::string& error);

// ITF_PYTHON_URL_OVERRIDE (für Tests, auch file://) oder kPython.url.
std::string python_download_url();
// <root>/.tools/python/python.exe vorhanden?
bool python_present(const std::string& root);
// Lädt nach <root>/.tools/download/, installiert nach <root>/.tools/python
// (Prüfsumme kPython.sha256) und räumt .tools/download/ immer auf.
bool fetch_python(const std::string& root, const DownloadProgress& progress, std::string& error);
