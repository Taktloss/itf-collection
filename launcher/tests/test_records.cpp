// Bestzeiten: Rekordtabellen beider Spiele lesen, vergleichen, als Text ablegen.
#include "records.h"

#include <cstdio>
#include <cstring>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok    " : "FEHLER", what);
    if (!ok) failures++;
}

using Block = std::vector<uint8_t>;
static void put(Block& b, size_t at, uint32_t v) { for (int i = 0; i < 4; i++) b[at + i] = (uint8_t)(v >> (8 * i)); }
static void put_name(Block& b, size_t at, const char* n) { std::memcpy(&b[at], n, std::strlen(n) + 1); }
static void put_event(const RecordGame& g, Block& b, int i, const char* name, double v) {
    put_name(b, i * g.stride, name);
    uint32_t raw = (uint32_t)(v * 10000 + .5);
    if (g.is_float) { const float f = (float)v; std::memcpy(&raw, &f, 4); }
    put(b, i * g.stride + 8, raw);
}
static void put_score(const RecordGame& g, Block& b, int i, const char* name, uint32_t v) {
    put_name(b, g.score_names - g.table + i * 8, name);
    put(b, g.score_points - g.table + i * 4, v);
}
// Stand nach dem Einschalten: überall die Vorgaben von KONAMI.
static Block fresh(const RecordGame& g) {
    Block b(g.size());
    for (size_t i = 0; i < g.events.size(); i++) put_event(g, b, (int)i, "KONAMI", g.events[i].base / 10000.0);
    for (int i = 0; i < 10; i++) put_score(g, b, i, "KONAMI", 10000 - 1000 * i);
    return b;
}

static void test_game(const RecordGame& g) {
    std::printf("-- %s\n", g.title);
    RecordBook book;
    check(!records_merge(g, book, Block(g.size()).data(), "1") && book.count() == 0, "leerer Speicher zählt nicht");
    Block b = fresh(g);
    check(!records_merge(g, book, b.data(), "1") && book.count() == 0 && book.scores.empty(), "Vorgaben sind keine Rekorde");

    put_event(g, b, 0, "PLAYER1", 8.44);
    check(records_merge(g, book, b.data(), "30.12.2026") && book.events[0].value == 84400 && book.events[0].name == "PLAYER1" &&
          book.events[0].date == "30.12.2026", "neuer Rekord");
    check(!records_merge(g, book, b.data(), "31.12.2026") && book.events[0].date == "30.12.2026", "derselbe Rekord schreibt nicht noch einmal");
    put_event(g, b, 0, "ANNA", 8.90);
    check(!records_merge(g, book, b.data(), "31.12.2026") && book.events[0].name == "PLAYER1", "schlechtere Zeit überschreibt nicht");
    put_event(g, b, 0, "COM3", 8.10);
    check(!records_merge(g, book, b.data(), "31.12.2026"), "Computergegner zählen nicht");
    put_event(g, b, 0, "PLAYER1", 8.44);
    put_event(g, b, 1, "ANNA", 9.02);
    check(records_merge(g, book, b.data(), "31.12.2026") && book.events[1].value == 90200 && book.count() == 2, "Weite: mehr ist besser");

    Block broken = b;
    broken[g.stride * 2] = 0x07;
    put_event(g, broken, 0, "X", 7.0);
    check(!records_merge(g, book, broken.data(), "1"), "halb geladene Tabelle wird ganz verworfen");

    put_score(g, b, 9, "PLAYER1", 1519);
    check(records_merge(g, book, b.data(), "31.12.2026") && book.scores.size() == 1 && book.scores[0].value == 1519, "Punkteliste");
    for (int i = 0; i < 10; i++) put_score(g, b, i, "ANNA", 9500 - 10 * i);
    check(records_merge(g, book, b.data(), "1") && book.scores.size() == 10 && book.scores[0].value == 9500 &&
          book.scores[9].value == 9410, "höchstens zehn, beste zuerst");
    check(!records_merge(g, book, b.data(), "2"), "volle Liste bleibt ruhig");

    const std::string text = records_write(g, book);
    RecordBook again;
    check(records_read(g, text, again) && records_write(g, again) == text && again.count() == 2 && again.scores.size() == 10,
          "schreiben und lesen ergibt dasselbe");
    std::string windows = "\xEF\xBB\xBF";
    for (char c : text) windows += c == '\n' ? std::string("\r\n") : std::string(1, c);
    check(records_read(g, windows, again) && records_write(g, again) == text, "auch nach dem Windows-Editor");
    check(!records_read(g, "irgendwas", again), "fremde Datei wird erkannt");
    std::printf("%s", text.c_str());
}

int main() {
    test_game(record_game_1996());
    test_game(record_game_2000());
    std::printf("-- Darstellung\n");
    const RecordGame& g = record_game_2000();
    check(record_value_text(g.events[0], 88200) == "8,82 s", "Zeit");
    check(record_value_text(g.events[9], 606130) == "1:00,613 min", "über eine Minute");
    check(record_value_text(g.events[5], 2625000) == "262,50 kg", "Gewicht");
    check(record_game("itf1996")->size() == 744 && record_game("itf2000")->size() == 948 && !record_game("x"), "Blockgröße");
    RecordBook book;
    std::string t = records_write(g, book);
    check(records_read(g, t, book) && book.count() == 0, "leere Liste");
    const size_t at = t.find("1 km Zeitfahren");
    t.replace(at, t.find('\n', at) - at, "1 km Zeitfahren | 1:00,013 min | A | 1.1.2027");
    check(records_read(g, t, book) && book.events[9].value == 600130, "Minuten lesen");
    std::printf("%d Fehler\n", failures);
    return failures ? 1 : 0;
}
