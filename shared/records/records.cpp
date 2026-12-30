// records.cpp – siehe records.h. Lage der Tabellen: docs/NOTES.md,
// „Rekorde im Spielspeicher“.
#include "records.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

constexpr int kNameSize = 8;
constexpr int64_t kUnit = 10000;
constexpr const char* kHeader = "Bestzeiten";

uint32_t word(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

// Name bis zum Nullbyte. false: kein Text, die Tabelle ist noch nicht geladen.
bool read_name(const uint8_t* p, std::string& out) {
    out.clear();
    for (int i = 0; i < kNameSize && p[i]; i++) {
        if (p[i] < 0x20 || p[i] > 0x7E) return false;
        out += p[i] == '|' ? '/' : (char)p[i];
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return true;
}

bool read_value(const RecordGame& g, const uint8_t* p, int64_t& out) {
    const uint32_t raw = word(p);
    if (g.is_float) {
        float f;
        std::memcpy(&f, &raw, sizeof f);
        if (!std::isfinite(f) || f < 0 || f > 10000) return false;
        out = std::llround((double)f * kUnit);
    } else {
        out = raw;
    }
    return out <= 10000 * kUnit;
}

// Die Computergegner heißen COM1 bis COM4.
bool computer(const std::string& n) { return n.size() == 4 && n.compare(0, 3, "COM") == 0 && n[3] >= '1' && n[3] <= '4'; }

bool better(const RecordEvent& e, int64_t a, int64_t b) { return b == 0 || (e.time() ? a < b : a > b); }

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// „8,44 s“, „1:00,613 min“: Zahl am Anfang, 0 = keine.
int64_t parse_value(const std::string& s) {
    int64_t whole = 0, minutes = 0, frac = 0, scale = kUnit;
    size_t i = 0;
    if (s.empty() || s[0] < '0' || s[0] > '9') return 0;
    for (; i < s.size() && i < 12; i++) {
        if (s[i] == ':') minutes = whole, whole = 0;
        else if (s[i] >= '0' && s[i] <= '9') whole = whole * 10 + (s[i] - '0');
        else break;
    }
    if (i < s.size() && (s[i] == ',' || s[i] == '.'))
        for (i++; i < s.size() && s[i] >= '0' && s[i] <= '9' && scale > 1; i++) scale /= 10, frac += (s[i] - '0') * scale;
    return (minutes * 60 + whole) * kUnit + frac;
}

size_t letters(const std::string& s) {
    return (size_t)std::count_if(s.begin(), s.end(), [](char c) { return ((unsigned char)c & 0xC0) != 0x80; });
}

std::string line(std::string a, std::string b, const std::string& c, const std::string& d) {
    while (letters(a) < 18) a += ' ';
    while (letters(b) < 14) b += ' ';
    std::string out = a + " | " + b + " | " + c;
    if (!d.empty()) out += std::string(c.size() < 8 ? 8 - c.size() : 0, ' ') + " | " + d;
    return out + "\n";
}

}  // namespace

const RecordGame& record_game_1996() {
    static const RecordGame g = {"itf1996", "International Track & Field", "SLES-00333",
        0x801052A8, 60, true, 0x80105518, 0x80105568,
        {{"100 m", "s", 98500}, {"Weitsprung", "m", 89500}, {"Kugelstoßen", "m", 231200},
         {"100 m Freistil", "s", 540100}, {"110 m Hürden", "s", 129100}, {"Hochsprung", "m", 24500},
         {"Hammerwurf", "m", 867400}, {"Dreisprung", "m", 182900}, {"Speerwurf", "m", 956600},
         {"Stabhochsprung", "m", 61400}, {"Diskuswurf", "m", 740800}}};
    return g;
}

const RecordGame& record_game_2000() {
    static const RecordGame g = {"itf2000", "International Track & Field 2", "SLES-02448",
        0x800A851C, 72, false, 0x800A8858, 0x800A88A8,
        {{"100 m", "s", 97900}, {"Weitsprung", "m", 89500}, {"Stabhochsprung", "m", 61400},
         {"Hammerwurf", "m", 867400}, {"Speerwurf", "m", 984800}, {"Gewichtheben", "kg", 2625000},
         {"Turmspringen", "Punkte", 3000000}, {"50 m Freistil", "s", 245100}, {"Pferdsprung", "Punkte", 97000},
         {"1 km Zeitfahren", "s", 606130}, {"Sprint", "s", 0}, {"Kanu", "s", 850000}}};
    return g;
}

const RecordGame* record_game(const std::string& id) {
    for (const RecordGame* g : {&record_game_1996(), &record_game_2000()})
        if (id == g->id) return g;
    return nullptr;
}

int RecordBook::count() const {
    return (int)std::count_if(events.begin(), events.end(), [](const RecordEntry& e) { return e.value != 0; });
}

bool records_merge(const RecordGame& g, RecordBook& book, const uint8_t* block, const std::string& date) {
    // Erst alles lesen: Passt eine Stelle nicht, gilt der ganze Block nicht.
    std::vector<RecordEntry> now(g.events.size()), scores(kRecordScores);
    for (size_t i = 0; i < now.size(); i++) {
        const uint8_t* p = block + i * g.stride;
        if (!read_name(p, now[i].name) || !read_value(g, p + kNameSize, now[i].value)) return false;
        if (now[i].value == 0 && g.events[i].base != 0) return false;
    }
    for (int i = 0; i < kRecordScores; i++) {
        if (!read_name(block + (g.score_names - g.table) + i * kNameSize, scores[i].name)) return false;
        scores[i].value = word(block + (g.score_points - g.table) + i * 4);
        if (scores[i].value == 0 || scores[i].value > 1000000) return false;
    }

    book.events.resize(g.events.size());
    bool changed = false;
    for (size_t i = 0; i < now.size(); i++) {
        const RecordEvent& e = g.events[i];
        if (now[i].value == 0 || computer(now[i].name) || !better(e, now[i].value, e.base) ||
            !better(e, now[i].value, book.events[i].value)) continue;
        book.events[i] = {now[i].value, now[i].name, date};
        changed = true;
    }
    for (const auto& s : scores) {
        if (computer(s.name) || (s.name == "KONAMI" && s.value % 1000 == 0)) continue;  // Vorgabe
        auto same = [&](const RecordEntry& e) { return e.value == s.value && e.name == s.name; };
        if (std::any_of(book.scores.begin(), book.scores.end(), same)) continue;
        const auto at = std::find_if(book.scores.begin(), book.scores.end(), [&](const RecordEntry& e) { return e.value < s.value; });
        if (at - book.scores.begin() >= kRecordScores) continue;
        book.scores.insert(at, {s.value, s.name, date});
        if (book.scores.size() > kRecordScores) book.scores.pop_back();
        changed = true;
    }
    return changed;
}

std::string record_value_text(const RecordEvent& e, int64_t value) {
    const int64_t whole = value / kUnit;
    char frac[8], out[48];
    std::snprintf(frac, sizeof frac, "%04d", (int)(value % kUnit));
    for (int n = 4; n > 2 && frac[n - 1] == '0'; n--) frac[n - 1] = 0;
    if (e.time() && whole >= 60)
        std::snprintf(out, sizeof out, "%d:%02d,%s min", (int)(whole / 60), (int)(whole % 60), frac);
    else
        std::snprintf(out, sizeof out, "%d,%s %s", (int)whole, frac, e.unit);
    return out;
}

std::string records_write(const RecordGame& g, const RecordBook& book) {
    std::string out = std::string(kHeader) + " - " + g.title + " (" + g.serial + ")\n"
        "Das Spiel ergänzt diese Datei bei jedem neuen Rekord. Zum Zurücksetzen löschen.\n\n[Disziplinen]\n";
    for (size_t i = 0; i < g.events.size(); i++) {
        const RecordEvent& e = g.events[i];
        const RecordEntry r = i < book.events.size() ? book.events[i] : RecordEntry{};
        out += r.value ? line(e.label, record_value_text(e, r.value), r.name, r.date)
                       : line(e.label, "-", e.base ? "zu schlagen: " + record_value_text(e, e.base) : "noch keiner", "");
    }
    out += "\n[Punkte]\n";
    for (size_t i = 0; i < book.scores.size(); i++)
        out += line(std::to_string(i + 1), std::to_string(book.scores[i].value), book.scores[i].name, book.scores[i].date);
    return out;
}

bool records_read(const RecordGame& g, const std::string& text, RecordBook& book) {
    book = {};
    book.events.resize(g.events.size());
    size_t pos = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;  // Windows-Editor
    if (text.compare(pos, std::strlen(kHeader), kHeader) != 0) return false;
    bool scores = false;
    while (pos < text.size()) {
        const size_t end = std::min(text.find('\n', pos), text.size());
        const std::string l = trim(text.substr(pos, end - pos));
        pos = end + 1;
        if (!l.empty() && l[0] == '[') scores = l == "[Punkte]";
        std::vector<std::string> cell;
        for (size_t a = 0; a <= l.size();) {
            const size_t b = std::min(l.find('|', a), l.size());
            cell.push_back(trim(l.substr(a, b - a)));
            a = b + 1;
        }
        if (cell.size() != 4) continue;
        const int64_t v = parse_value(cell[1]);
        if (v == 0) continue;
        if (scores) {
            if (book.scores.size() < kRecordScores) book.scores.push_back({v / kUnit, cell[2], cell[3]});
            continue;
        }
        for (size_t i = 0; i < g.events.size(); i++)
            if (cell[0] == g.events[i].label) book.events[i] = {v, cell[2], cell[3]};
    }
    std::stable_sort(book.scores.begin(), book.scores.end(), [](const RecordEntry& a, const RecordEntry& b) { return a.value > b.value; });
    return true;
}
