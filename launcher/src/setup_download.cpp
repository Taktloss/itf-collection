// setup_download.cpp – siehe setup_download.h.
#include "setup_download.h"

#include "setup_python.h"

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace fs = std::filesystem;

namespace {

constexpr size_t kChunk = 64 * 1024;

std::string percent_decode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit((unsigned char)s[i + 1]) &&
            std::isxdigit((unsigned char)s[i + 2])) {
            out += (char)std::stoi(s.substr(i + 1, 2), nullptr, 16);
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

// file:///C:/x → C:/x, file:///home/x → /home/x
std::string file_url_path(const std::string& url) {
    std::string p = percent_decode(url.substr(7));
    if (p.size() > 2 && p[0] == '/' && p[2] == ':') p.erase(0, 1);
    return p;
}

// Schreibt Blöcke nach .part; am Ende umbenennen, sonst aufräumen.
class PartFile {
public:
    explicit PartFile(const std::string& dest) : dest_(fs::u8path(dest)), part_(dest_) {
        part_ += ".part";
        std::error_code ec;
        fs::create_directories(dest_.parent_path(), ec);
        out_.open(part_, std::ios::binary | std::ios::trunc);
    }
    ~PartFile() {
        if (!done_) {
            out_.close();
            std::error_code ec;
            fs::remove(part_, ec);
        }
    }
    bool ok() const { return (bool)out_; }
    bool write(const char* p, size_t n) {
        out_.write(p, (std::streamsize)n);
        return (bool)out_;
    }
    bool commit(std::string& error) {
        out_.close();
        if (!out_) {
            error = "Schreiben fehlgeschlagen: " + part_.u8string();
            return false;
        }
        std::error_code ec;
        fs::remove(dest_, ec);
        fs::rename(part_, dest_, ec);
        if (ec) {
            error = "Umbenennen fehlgeschlagen: " + ec.message();
            return false;
        }
        done_ = true;
        return true;
    }

private:
    fs::path dest_, part_;
    std::ofstream out_;
    bool done_ = false;
};

bool copy_file_url(const std::string& url, const std::string& dest, const DownloadProgress& progress,
                   std::string& error) {
    const fs::path src = fs::u8path(file_url_path(url));
    std::ifstream in(src, std::ios::binary);
    std::error_code ec;
    const auto total = fs::file_size(src, ec);
    if (!in || ec) {
        error = "Datei nicht gefunden: " + src.u8string();
        return false;
    }
    PartFile out(dest);
    if (!out.ok()) {
        error = "Datei lässt sich nicht anlegen: " + dest;
        return false;
    }
    std::vector<char> buf(kChunk);
    unsigned long long done = 0;
    while (in) {
        in.read(buf.data(), (std::streamsize)buf.size());
        const size_t n = (size_t)in.gcount();
        if (n == 0) break;
        if (!out.write(buf.data(), n)) {
            error = "Schreiben fehlgeschlagen: " + dest;
            return false;
        }
        done += n;
        if (progress && !progress(done, total)) {
            error = "abgebrochen";
            return false;
        }
    }
    if (in.bad()) {
        error = "Lesen fehlgeschlagen: " + src.u8string();
        return false;
    }
    return out.commit(error);
}

#ifdef _WIN32
std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

struct WinHttpHandle {
    HINTERNET h = nullptr;
    ~WinHttpHandle() {
        if (h) WinHttpCloseHandle(h);
    }
};

bool http_download(const std::string& url, const std::string& dest, const DownloadProgress& progress,
                   std::string& error) {
    const std::wstring wurl = widen(url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256], path[2048];
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) {
        error = "Ungültige Adresse: " + url;
        return false;
    }
    auto fail = [&](const char* what) {
        error = std::string(what) + " (Fehler " + std::to_string(GetLastError()) + ")";
        return false;
    };
    WinHttpHandle session, connect, request;
    session.h = WinHttpOpen(L"itf-collection", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                            WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session.h) return fail("Keine Internetverbindung möglich");
    connect.h = WinHttpConnect(session.h, host, uc.nPort, 0);
    if (!connect.h) return fail("Verbindung fehlgeschlagen");
    request.h = WinHttpOpenRequest(connect.h, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES,
                                   uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!request.h) return fail("Anfrage fehlgeschlagen");
    if (!WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.h, nullptr))
        return fail("Download fehlgeschlagen");
    DWORD status = 0, size = sizeof(status);
    WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &size, WINHTTP_NO_HEADER_INDEX);
    if (status != 200) {
        error = "Download fehlgeschlagen (HTTP " + std::to_string(status) + ")";
        return false;
    }
    wchar_t length_text[32] = L"";
    DWORD length_size = sizeof(length_text);
    unsigned long long total = 0;
    if (WinHttpQueryHeaders(request.h, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, length_text,
                            &length_size, WINHTTP_NO_HEADER_INDEX))
        total = std::wcstoull(length_text, nullptr, 10);
    PartFile out(dest);
    if (!out.ok()) {
        error = "Datei lässt sich nicht anlegen: " + dest;
        return false;
    }
    std::vector<char> buf(kChunk);
    unsigned long long done = 0;
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(request.h, buf.data(), (DWORD)buf.size(), &got)) return fail("Download abgebrochen");
        if (got == 0) break;
        if (!out.write(buf.data(), got)) {
            error = "Schreiben fehlgeschlagen: " + dest;
            return false;
        }
        done += got;
        if (progress && !progress(done, total)) {
            error = "abgebrochen";
            return false;
        }
    }
    if (total && done != total) {
        error = "Download unvollständig";
        return false;
    }
    return out.commit(error);
}
#endif

}  // namespace

bool download_file(const std::string& url, const std::string& dest, const DownloadProgress& progress,
                   std::string& error) {
    if (url.rfind("file://", 0) == 0) return copy_file_url(url, dest, progress, error);
#ifdef _WIN32
    if (url.rfind("https://", 0) == 0 || url.rfind("http://", 0) == 0)
        return http_download(url, dest, progress, error);
#endif
    error = "Download nur unter Windows: " + url;
    return false;
}

std::string python_download_url() {
    const char* o = std::getenv("ITF_PYTHON_URL_OVERRIDE");
    return o && *o ? std::string(o) : std::string(kPython.url);
}

bool python_present(const std::string& root) {
    std::error_code ec;
    return fs::is_regular_file(fs::u8path(root) / ".tools" / "python" / "python.exe", ec);
}

bool fetch_python(const std::string& root, const DownloadProgress& progress, std::string& error) {
    const std::string url = python_download_url();
    const fs::path dir = fs::u8path(root) / ".tools" / "download";
    std::string name = url.substr(url.find_last_of('/') + 1);
    if (name.empty()) name = "python-embed.zip";
    const fs::path zip = dir / fs::u8path(name);
    const bool ok = download_file(url, zip.u8string(), progress, error) &&
                    install_python_zip(zip.u8string(), kPython.sha256,
                                       (fs::u8path(root) / ".tools" / "python").u8string(), error);
    std::error_code ec;
    fs::remove_all(dir, ec);
    return ok;
}

BackgroundFetch::BackgroundFetch(Fetch fetch) : fetch_(std::move(fetch)) {}

BackgroundFetch::~BackgroundFetch() {
    if (thread_.joinable()) {
        cancel_ = true;  // fetch_python räumt .part und .tools/download auf
        thread_.join();
    }
}

void BackgroundFetch::start(const std::string& root) {
    if (thread_.joinable()) return;
    ok_ = cancelled_ = false;
    error_.clear();
    done_ = total_ = 0;
    cancel_ = finished_ = false;
    thread_ = std::thread([this, root] {
        std::string error;
        const bool ok = fetch_(root,
                               [this](unsigned long long d, unsigned long long t) {
                                   done_ = d;
                                   total_ = t;
                                   return !cancel_;
                               },
                               error);
        ok_ = ok;
        cancelled_ = !ok && cancel_;
        error_ = error;
        finished_ = true;
    });
}

void BackgroundFetch::cancel() { cancel_ = true; }

bool BackgroundFetch::poll() {
    if (!thread_.joinable() || !finished_) return false;
    thread_.join();
    return true;
}
