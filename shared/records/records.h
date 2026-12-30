// records.h – Bestzeiten beider Spiele: Tabelle aus dem Spielspeicher lesen,
// mit den gemerkten Rekorden vergleichen, als lesbare Textdatei schreiben.
//
// Kennt weder Runtime noch Menü. Das Spiel (itf_records.cpp) und der Launcher
// (records_page.cpp) benutzen beide diesen Teil.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct RecordEvent {
    const char* label;
    const char* unit;    // "s" = Zeit: weniger ist besser
    int64_t base;        // Vorgabe des Spiels in 1/10000, 0 = keine
    bool time() const { return unit[0] == 's'; }
};

struct RecordGame {
    const char* id;
    const char* title;
    const char* serial;
    uint32_t table;      // Adresse des ersten Eintrags
    int stride;
    bool is_float;       // Wert als float, sonst Ganzzahl in 1/10000
    uint32_t score_names, score_points;  // 10 Namen zu 8 Bytes, 10 Zahlen
    std::vector<RecordEvent> events;
    size_t size() const { return score_points + 40 - table; }  // zusammenhängender Block
};

struct RecordEntry {
    int64_t value = 0;   // 1/10000 der Einheit bzw. Punkte, 0 = noch keiner
    std::string name, date;
};

struct RecordBook {
    std::vector<RecordEntry> events;  // je Disziplin einer
    std::vector<RecordEntry> scores;  // höchstens 10, beste zuerst
    int count() const;
};

constexpr const char* kRecordsFile = "bestzeiten.txt";
constexpr int kRecordScores = 10;

const RecordGame& record_game_1996();
const RecordGame& record_game_2000();
const RecordGame* record_game(const std::string& id);

// Übernimmt bessere Rekorde aus dem Speicherblock (game.size() Bytes ab
// game.table). Ein unfertiger Block (Spiel lädt noch) ändert nichts.
bool records_merge(const RecordGame& game, RecordBook& book, const uint8_t* block, const std::string& date);

std::string record_value_text(const RecordEvent& e, int64_t value);
std::string records_write(const RecordGame& game, const RecordBook& book);
// false: keine Bestzeiten-Datei. Unlesbare Zeilen gelten als „noch keiner“.
bool records_read(const RecordGame& game, const std::string& text, RecordBook& book);
