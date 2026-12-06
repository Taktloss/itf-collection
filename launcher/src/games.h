// games.h – Spiele der Collection (Metadaten für den Launcher).
//
// Jedes Spiel ist eine eigene EXE mit eingebautem recomp-ui (Disc-Wahl,
// Einstellungen). Der Launcher listet nur, startet und wartet.
// Ein fehlendes Spiel ist ein normaler Zustand (nur eine Disc vorhanden).
#pragma once

struct CollectionGame {
    const char* id;        // Ordnername unter games/
    const char* title;
    const char* serial;
    const char* year;
    const char* exe_name;  // ohne .exe; Name aus WINDOW_TITLE von psxrecomp
};

static const CollectionGame kGames[] = {
    {"itf1996", "International Track & Field", "SLES-00333", "1996",
     "International_Track___Field"},
    // EXE-Name von Spiel 2 wird in Phase 7 beim Scaffold festgelegt.
    {"itf2000", "International Track & Field 2", "SLES-02448", "2000",
     "International_Track___Field_2"},
};
static const int kGameCount = (int)(sizeof(kGames) / sizeof(kGames[0]));
