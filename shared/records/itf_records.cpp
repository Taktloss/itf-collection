// itf_records.cpp – eingebautes Mod-Plugin itf.records: merkt sich Rekorde.
//
// Das Spiel vergisst neue Rekorde beim Beenden, wenn man nicht auf die Memory
// Card speichert. Dieses Plugin liest jede halbe Sekunde die Rekordtabelle und
// schreibt Verbesserungen nach bestzeiten.txt neben der EXE (Android:
// Datenordner des Spiels). Es liest nur, das Spiel läuft unverändert weiter.
#include "records.h"

#include "mod_plugins.h"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <vector>

#if ITF_WS_GAME == 1996
#define ITF_RECORD_GAME record_game_1996()
#elif ITF_WS_GAME == 2000
#define ITF_RECORD_GAME record_game_2000()
#else
#error "ITF_WS_GAME muss 1996 oder 2000 sein"
#endif

namespace {

constexpr int kEvery = 25;  // Bilder zwischen zwei Blicken
RecordBook g_book;
std::string g_path;         // leer = aus
std::vector<uint8_t> g_last, g_block;
int g_wait = 0;

std::string records_path() {
#if defined(__ANDROID__)
    const char* dir = std::getenv("PSX_ANDROID_DATA_DIR");
    return dir && *dir ? std::string(dir) + "/" + kRecordsFile : "";
#else
    const char* dir = SDL_GetBasePath();
    return dir ? std::string(dir) + kRecordsFile : "";
#endif
}

std::string today() {
    SDL_Time now = 0;
    SDL_DateTime d;
    if (!SDL_GetCurrentTime(&now) || !SDL_TimeToDateTime(now, &d, true)) return "";
    char out[32];
    SDL_snprintf(out, sizeof out, "%02d.%02d.%04d", d.day, d.month, d.year);
    return out;
}

bool store() {
    // Erst daneben schreiben, dann tauschen: ein Absturz lässt die alte Datei stehen.
    const std::string text = records_write(ITF_RECORD_GAME, g_book), part = g_path + ".neu";
    return SDL_SaveFile(part.c_str(), text.data(), text.size()) && SDL_RenamePath(part.c_str(), g_path.c_str());
}

void records_vblank() {
    if (g_path.empty() || ++g_wait < kEvery) return;
    g_wait = 0;
    const RecordGame& game = ITF_RECORD_GAME;
    for (size_t i = 0; i < g_block.size(); i += 4) {
        const uint32_t w = psx_mod_read_word(game.table + (uint32_t)i);
        for (int b = 0; b < 4; b++) g_block[i + b] = (uint8_t)(w >> (8 * b));
    }
    // Nur ein ruhiger Stand zählt: das Spiel trägt Name und Wert nacheinander ein.
    const bool quiet = g_block == g_last;
    g_last = g_block;
    if (!quiet || !records_merge(game, g_book, g_block.data(), today())) return;
    if (store()) SDL_Log("itf_records: neuer Rekord gespeichert");
    else SDL_Log("itf_records: %s nicht geschrieben: %s", g_path.c_str(), SDL_GetError());
}

void records_activate() {
    const RecordGame& game = ITF_RECORD_GAME;
    g_block.assign(game.size(), 0);
    g_last.clear();
    g_book = {};
    g_path = records_path();
    if (g_path.empty() || !SDL_GetPathInfo(g_path.c_str(), nullptr)) return;
    size_t size = 0;
    void* data = SDL_LoadFile(g_path.c_str(), &size);
    if (!data) {
        // Vorhanden, aber nicht lesbar: lieber nichts merken als überschreiben.
        SDL_Log("itf_records: %s nicht lesbar: %s", g_path.c_str(), SDL_GetError());
        g_path.clear();
        return;
    }
    const bool ok = records_read(game, std::string((const char*)data, size), g_book);
    SDL_free(data);
    if (!ok && size > 0) {
        const std::string old = g_path + ".alt";
        SDL_Log("itf_records: %s ist keine Bestzeiten-Datei, liegt jetzt unter %s", g_path.c_str(), old.c_str());
        if (!SDL_RenamePath(g_path.c_str(), old.c_str())) g_path.clear();
    }
}

}  // namespace

PSX_MOD_CONSTRUCTOR(itf_register_records_plugin) {
    (void)psx_mod_register_activation_plugin("itf.records", records_activate);
    (void)psx_mod_register_vblank_plugin("itf.records", records_vblank);
}
