"""Tests für tools/build_progress.py."""
import io
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from build_progress import Progress, parse_ninja  # noqa: E402


def events(out: io.StringIO) -> list[dict]:
    return [json.loads(line) for line in out.getvalue().splitlines()]


class ProgressTest(unittest.TestCase):
    def test_parse_ninja(self):
        self.assertEqual(parse_ninja("[12/731] Building C object x.obj"), (12, 731))
        self.assertIsNone(parse_ninja("warning: foo [-Wbar]"))
        self.assertIsNone(parse_ninja("x [1/2] y"))

    def test_progress_ignores_noise(self):
        out = io.StringIO()
        p = Progress(True, out)
        for line in ["[5/10] Building C object a.obj", "In file included from x.h:1:",
                     "x.c:1:1: warning: w [-Wfoo]", "[3/10] Building C object b.obj",
                     "[7/10] Linking C executable game"]:
            p.build_line("itf1996", line)
        prog = [e for e in events(out) if e["event"] == "progress"]
        self.assertEqual([e["done"] for e in prog], [5, 7])
        self.assertEqual(prog[0], {"event": "progress", "game": "itf1996", "phase": "build",
                                   "done": 5, "total": 10})
        logs = [e["text"] for e in events(out) if e["event"] == "log"]
        self.assertIn("x.c:1:1: warning: w [-Wfoo]", logs)

    def test_error_line_reported(self):
        out = io.StringIO()
        p = Progress(True, out)
        p.build_line("itf1996", "[1/3] Building C object a.obj")
        p.build_line("itf1996", "a.c:3:1: error: foo")
        p.build_line("itf1996", "ninja: build stopped: subcommand failed.")
        p.error("Build fehlgeschlagen", 1)
        err = events(out)[-1]
        self.assertEqual(err["event"], "error")
        self.assertEqual(err["code"], 1)
        self.assertIn("a.c:3:1: error: foo", err["message"])

    def test_json_lines_are_valid(self):
        out = io.StringIO()
        p = Progress(True, out)
        p.phase("itf2000", "generate")
        p.line("== itf2000: Codegen aus Übung & Co.cue")
        p.result(0, ["itf2000"])
        ev = events(out)
        self.assertEqual(ev[0], {"event": "phase", "game": "itf2000", "phase": "generate"})
        self.assertEqual(ev[1]["text"], "== itf2000: Codegen aus Übung & Co.cue")
        self.assertEqual(ev[2], {"event": "result", "code": 0, "games": ["itf2000"]})

    def test_error_line_ninja_order(self):
        # Echte Ninja-Reihenfolge: FAILED zuerst, dann Kommandozeile, dann Compilerfehler;
        # davor eine Warnung, die das Wort "error" enthält.
        out = io.StringIO()
        p = Progress(True, out)
        p.phase("itf1996", "build")
        for line in ["[1/9] Building C object a.o",
                     "runtime/a.c:10:5: warning: unused variable 'error' [-Wunused-variable]",
                     "FAILED: [code=1] game_0042.c.o",
                     "/usr/bin/gcc -O2 -c game_0042.c",
                     "game_0042.c:3:1: error: expected ';' before '}' token",
                     "ninja: build stopped: subcommand failed."]:
            p.build_line("itf1996", line)
        p.error("Build fehlgeschlagen", 1)
        self.assertIn("game_0042.c:3:1: error: expected ';'", events(out)[-1]["message"])

    def test_errors_reset_per_phase(self):
        out = io.StringIO()
        p = Progress(True, out)
        p.phase("itf1996", "build")
        p.build_line("itf1996", "x.c:1:1: error: alt")
        p.phase("itf2000", "build")
        p.build_line("itf2000", "FAILED: y.o")
        p.error("Build fehlgeschlagen", 1)
        msg = events(out)[-1]["message"]
        self.assertNotIn("alt", msg)
        self.assertIn("FAILED: y.o", msg)

    def test_cli_json_forwarded_as_log(self):
        out = io.StringIO()
        p = Progress(True, out)
        p.cli_line("itf1996", '{"event": "phase", "phase": "emit", "message": "Running psxrecomp-game"}')
        p.cli_line("itf1996", "kein json")
        logs = [e["text"] for e in events(out)]
        self.assertEqual(logs, ["Running psxrecomp-game", "kein json"])

    def test_cp1252_stream_does_not_crash(self):
        # Windows: stdout umgeleitet -> cp1252; Zeichen außerhalb davon dürfen nicht abbrechen.
        raw = io.BytesIO()
        out = io.TextIOWrapper(raw, encoding="cp1252")
        Progress(False, out).line("x \ufffd ä")
        out.flush()
        self.assertEqual(raw.getvalue(), "x ? ä\n".encode("cp1252"))

    def test_json_mode_writes_utf8(self):
        raw = io.BytesIO()
        out = io.TextIOWrapper(raw, encoding="cp1252")
        Progress(True, out).line("Übung \u2192")
        out.flush()
        self.assertEqual(json.loads(raw.getvalue().decode("utf-8"))["text"], "Übung \u2192")

    def test_text_mode_unchanged(self):
        out = io.StringIO()
        p = Progress(False, out)
        p.line("== x")
        p.phase("itf1996", "build")
        p.build_line("itf1996", "[1/2] a")
        p.result(0, [])
        self.assertEqual(out.getvalue(), "== x\n[1/2] a\n")


if __name__ == "__main__":
    unittest.main()
