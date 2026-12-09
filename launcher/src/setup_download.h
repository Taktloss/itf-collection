// setup_download.h – Datei laden (Windows: WinHTTP; überall: file://) und
// das Embeddable-Python nach .tools/python holen.
#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <thread>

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

// fetch_python in einem eigenen Thread, für den Assistenten. Fortschritt und
// Abbruch über atomics; ok()/error() gelten erst, nachdem poll() true lieferte.
class BackgroundFetch {
public:
    using Fetch = std::function<bool(const std::string& root, const DownloadProgress&, std::string& error)>;
    explicit BackgroundFetch(Fetch fetch = fetch_python);
    ~BackgroundFetch();  // bricht ab und wartet
    BackgroundFetch(const BackgroundFetch&) = delete;
    BackgroundFetch& operator=(const BackgroundFetch&) = delete;

    void start(const std::string& root);  // nur wenn !running()
    void cancel();
    bool running() const { return thread_.joinable(); }
    bool poll();  // true, sobald der Lauf fertig ist (einmalig; danach !running())
    bool ok() const { return ok_; }
    bool cancelled() const { return cancelled_; }
    const std::string& error() const { return error_; }
    unsigned long long done() const { return done_; }
    unsigned long long total() const { return total_; }

private:
    Fetch fetch_;
    std::thread thread_;
    std::atomic<bool> finished_{false}, cancel_{false};
    std::atomic<unsigned long long> done_{0}, total_{0};
    bool ok_ = false, cancelled_ = false;  // vom Thread geschrieben, gelesen nach join()
    std::string error_;
};
