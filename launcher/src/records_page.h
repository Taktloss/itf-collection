// records_page.h – Menüseite „Bestzeiten“: je Spiel ein Reiter für die
// Disziplinen und einer für die Punkteliste. Liest bestzeiten.txt nicht selbst.
#pragma once

#include "menu.h"
#include "records.h"

#include <vector>

struct RecordsView {
    const RecordGame* game = nullptr;
    RecordBook book;
    bool file = false;  // bestzeiten.txt vorhanden
};

std::vector<MenuTab> records_pages(const std::vector<RecordsView>& games);
