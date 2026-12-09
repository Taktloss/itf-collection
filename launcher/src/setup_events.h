// setup_events.h – liest die JSON-Zeilen der Setup-Programme.
//
// Der Assistent startet tools/itf_tools.py, tools/itf_android.py, psxrecomp_cli.py verify-disc und
// tools/build_all.py --json-progress. Alle drei schreiben je Ereignis eine
// JSON-Zeile auf stdout ({"event": ...}); die letzte ist "result".
// Feldnamen: tools/build_progress.py, tools/itf_tools.py,
// psxrecomp/tools/sdk_progress.py.
#pragma once

#include <string>
#include <vector>

enum class EventKind { Phase, Progress, Log, Error, Result, Missing, Disc, Other, Invalid };

struct SetupEvent {
    EventKind kind = EventKind::Invalid;
    std::string game, phase, message, id, name, hint;
    int done = 0, total = 0, code = 0;
    bool blocking = false, ok = false, verified = false;
    std::string url, sha256;    // Missing: Download (leer = keiner)
    long long size = 0;         // Missing: Größe in Bytes, 0 = unbekannt
    std::vector<std::string> games;  // Result von build_all: gebaute Spiele
    // tools/itf_android.py: Name des Ereignisses bei Other (license, device,
    // hint, skip, apk) und dessen Felder.
    std::string type, serial, state, path, sha1, reason;
};

// Keine JSON-Zeile (z. B. Ninja-Ausgabe) -> Invalid, message = Zeile.
SetupEvent parse_event(const std::string& line);

// Zusammenfassung eines Laufs aus seinen Ereignissen.
struct RunSummary {
    bool has_result = false;
    int code = -1;
    std::string error;               // Meldung des ersten error-Ereignisses
    std::vector<std::string> games;
};
void summary_add(RunSummary& s, const SetupEvent& e);
// Exit-Code des Laufs: code aus result; ohne result der Prozess-Exit, mindestens 1.
int summary_exit(const RunSummary& s, int process_exit);
