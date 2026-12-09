// Tests der Setup-Logik ohne Oberfläche (src/setup_*.h).
#include "setup_events.h"

#include <cstdio>
#include <string>

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FEHLER: %s\n", what); failures++; }
}

static void events_tests() {
    SetupEvent e = parse_event(R"({"event":"progress","game":"itf1996","phase":"build","done":3,"total":9})");
    check(e.kind == EventKind::Progress && e.game == "itf1996" && e.phase == "build" && e.done == 3 &&
          e.total == 9, "events_progress");

    e = parse_event(u8R"({"event":"error","message":"Prüfsumme stimmt nicht – Fehler","code":3})");
    check(e.kind == EventKind::Error && e.code == 3 &&
          e.message == u8"Prüfsumme stimmt nicht – Fehler", "events_utf8");

    e = parse_event("[3/9] cc x.c");
    check(e.kind == EventKind::Invalid && e.message == "[3/9] cc x.c", "events_invalid");

    e = parse_event(R"({"event":"missing","id":"toolchain","name":"Paket","blocking":true,"hint":"h",)"
                    R"("download":{"url":"https://x/y.zip","size":209497009,"sha256":"ab"}})");
    check(e.kind == EventKind::Missing && e.blocking && e.url == "https://x/y.zip" &&
          e.size == 209497009LL && e.sha256 == "ab", "events_missing_download");
    e = parse_event(R"({"event":"missing","id":"ninja","name":"Ninja","blocking":true,"hint":"h","download":null})");
    check(e.kind == EventKind::Missing && e.url.empty(), "events_missing_null");

    e = parse_event(R"({"event":"result","code":0,"games":["itf1996"]})");
    check(e.kind == EventKind::Result && e.games.size() == 1 && e.games[0] == "itf1996", "events_result_games");
    e = parse_event(R"({"event":"result","ok":true,"verified":true})");
    check(e.kind == EventKind::Result && e.ok && e.verified && e.code == 0, "events_result_psxrecomp");
    e = parse_event(R"({"event":"disc","serial":"x"})");
    check(e.kind == EventKind::Disc, "events_disc");
    e = parse_event(R"({"event":"neu"})");
    check(e.kind == EventKind::Other, "events_other");
    e = parse_event(R"([1,2])");
    check(e.kind == EventKind::Invalid, "events_not_object");

    // EventsTest.no_result_means_failure
    RunSummary s;
    summary_add(s, parse_event(R"({"event":"phase","phase":"build"})"));
    check(!s.has_result && summary_exit(s, 0) == 1, "no_result_means_failure");
    check(summary_exit(s, 7) == 7, "no_result_keeps_exit");
    summary_add(s, parse_event(R"({"event":"error","message":"erste","code":3})"));
    summary_add(s, parse_event(R"({"event":"error","message":"zweite","code":1})"));
    summary_add(s, parse_event(R"({"event":"result","code":3,"games":[]})"));
    check(s.has_result && summary_exit(s, 0) == 3 && s.error == "erste", "result_code");
    RunSummary ok;
    summary_add(ok, parse_event(R"({"event":"result","ok":false})"));
    check(summary_exit(ok, 0) == 1, "result_ok_false");
}

int main() {
    events_tests();
    if (failures == 0) std::printf("alle Prüfungen bestanden\n");
    return failures == 0 ? 0 : 1;
}
