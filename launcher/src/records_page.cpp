// records_page.cpp – siehe records_page.h.
#include "records_page.h"

std::vector<MenuTab> records_pages(const std::vector<RecordsView>& games) {
    using K = MenuRow;
    std::vector<MenuTab> tabs;
    for (const auto& v : games) {
        const RecordGame& g = *v.game;
        const std::string name = g.id == std::string("itf2000") ? "TRACK & FIELD 2" : "TRACK & FIELD";
        const MenuRow open{K::Button, std::string("records:") + g.id, "Als Textdatei", "Öffnen", "",
                           "Zum Ausdrucken, Sichern oder Weitergeben. Zum Zurücksetzen die Datei löschen.", v.file};

        MenuTab events{name, {{K::Section, "", "Bestleistungen"}}};
        for (size_t i = 0; i < g.events.size(); i++) {
            const RecordEvent& e = g.events[i];
            const RecordEntry r = i < v.book.events.size() ? v.book.events[i] : RecordEntry{};
            MenuRow row{K::Record, "", e.label, r.value ? record_value_text(e, r.value) : e.base ? record_value_text(e, e.base) : "-"};
            row.enabled = r.value != 0;
            row.value2 = r.value ? r.name : "noch zu schlagen";
            if (!r.value && !e.base) row.value2 = "noch keiner";
            row.value3 = r.date;
            events.rows.push_back(row);
        }
        events.rows.push_back(open);
        tabs.push_back(events);

        MenuTab scores{"PUNKTE", {{K::Section, "", "Beste Punktzahlen"}}};
        for (size_t i = 0; i < v.book.scores.size(); i++) {
            const RecordEntry& s = v.book.scores[i];
            MenuRow row{K::Record, "", std::to_string(i + 1) + ".", std::to_string(s.value) + " Punkte", s.name};
            row.value3 = s.date;
            scores.rows.push_back(row);
        }
        if (v.book.scores.empty())
            scores.rows.push_back({K::Info, "", "Noch keine. Wer im Wettkampf auf die Punktetafel kommt, steht danach hier."});
        scores.rows.push_back(open);
        tabs.push_back(scores);
    }
    return tabs;
}
