// setup_events.cpp – siehe setup_events.h.
#include "setup_events.h"

#include "json11.hpp"

namespace {

std::string str(const json11::Json& j, const char* key) {
    const auto& v = j[key];
    return v.is_string() ? v.string_value() : std::string();
}

int num(const json11::Json& j, const char* key) {
    const auto& v = j[key];
    return v.is_number() ? (int)v.number_value() : 0;
}

}  // namespace

SetupEvent parse_event(const std::string& line) {
    SetupEvent e;
    std::string err;
    const json11::Json j = json11::Json::parse(line, err);
    if (!err.empty() || !j.is_object() || !j["event"].is_string()) {
        e.message = line;
        return e;
    }
    const std::string kind = j["event"].string_value();
    if (kind == "phase") e.kind = EventKind::Phase;
    else if (kind == "progress") e.kind = EventKind::Progress;
    else if (kind == "log") e.kind = EventKind::Log;
    else if (kind == "error") e.kind = EventKind::Error;
    else if (kind == "result") e.kind = EventKind::Result;
    else if (kind == "missing") e.kind = EventKind::Missing;
    else if (kind == "disc") e.kind = EventKind::Disc;
    else e.kind = EventKind::Other;

    e.game = str(j, "game");
    e.phase = str(j, "phase");
    e.message = str(j, "message");
    if (e.message.empty()) e.message = str(j, "text");  // log von build_all
    e.id = str(j, "id");
    e.name = str(j, "name");
    e.hint = str(j, "hint");
    e.done = num(j, "done");
    e.total = num(j, "total");
    e.code = num(j, "code");
    // psxrecomp meldet im result nur "ok", build_all und itf_tools "code".
    if (e.kind == EventKind::Result && !j["code"].is_number()) e.code = j["ok"].bool_value() ? 0 : 1;
    e.blocking = j["blocking"].bool_value();
    e.ok = j["ok"].bool_value();
    e.verified = j["verified"].bool_value();
    const auto& dl = j["download"];
    if (dl.is_object()) {
        e.url = str(dl, "url");
        e.sha256 = str(dl, "sha256");
        e.size = dl["size"].is_number() ? (long long)dl["size"].number_value() : 0;
    }
    e.type = kind;
    e.serial = str(j, "serial");
    e.state = str(j, "state");
    e.path = str(j, "path");
    e.sha1 = str(j, "sha1");
    e.reason = str(j, "reason");
    for (const auto& g : j["games"].array_items())
        if (g.is_string()) e.games.push_back(g.string_value());
    return e;
}

void summary_add(RunSummary& s, const SetupEvent& e) {
    if (e.kind == EventKind::Error && s.error.empty()) s.error = e.message;
    if (e.kind != EventKind::Result) return;
    s.has_result = true;
    s.games = e.games;
    s.code = e.code;
}

int summary_exit(const RunSummary& s, int process_exit) {
    if (!s.has_result) return process_exit != 0 ? process_exit : 1;
    return s.code;
}
