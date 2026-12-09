"""build_progress.py – Ausgabe von build_all.py als Klartext oder JSON-Zeilen.

JSON-Modus (--json-progress): genau ein JSON-Objekt je Zeile auf stdout,
angelehnt an psxrecomp (--json-progress):
  {"event":"phase","game":…,"phase":"generate|configure|build|install|launcher|apk"}
  {"event":"progress","game":…,"phase":"build","done":n,"total":m}
  {"event":"log","text":…}
  {"event":"error","message":…,"code":c}
  {"event":"result","code":c,"games":[…]}
Klartext-Modus: Ausgabe wie bisher, Zeile für Zeile durchgereicht.
"""
from __future__ import annotations

import json
import re
import sys
from typing import TextIO

_NINJA = re.compile(r"^\[(\d+)/(\d+)\] ")
# Eigentliche Fehlermeldung (Compiler, Linker, CMake); "FAILED:" von Ninja nur
# als Rückfall, weil Ninja es vor der Compilerzeile ausgibt.
_ERROR = re.compile(r"(: (fatal )?error\b|^(fatal )?error\b|CMake Error|undefined reference)", re.IGNORECASE)
_FAILED = re.compile(r"^FAILED:")


def parse_ninja(line: str) -> tuple[int, int] | None:
    m = _NINJA.match(line)
    return (int(m.group(1)), int(m.group(2))) if m else None


class Progress:
    def __init__(self, json_mode: bool, out: TextIO | None = None):
        self.json_mode = json_mode
        self.out = out or sys.stdout
        # Windows: umgeleitete Ausgabe ist cp1252. Nicht darstellbare Zeichen
        # werden ersetzt statt abzubrechen; JSON-Zeilen sind immer UTF-8.
        if hasattr(self.out, "reconfigure"):
            if json_mode:
                self.out.reconfigure(encoding="utf-8", errors="replace")
            else:
                self.out.reconfigure(errors="replace")
        self.done = 0
        self.errors: list[str] = []
        self.failed: list[str] = []

    def _emit(self, obj: dict) -> None:
        self.out.write(json.dumps(obj, ensure_ascii=False) + "\n")
        self.out.flush()

    def _text(self, text: str) -> None:
        self.out.write(text + "\n")
        self.out.flush()

    def line(self, text: str) -> None:
        if self.json_mode:
            self._emit({"event": "log", "text": text})
        else:
            self._text(text)

    def phase(self, game: str, name: str) -> None:
        self.done = 0
        self.errors.clear()
        self.failed.clear()
        if self.json_mode:
            self._emit({"event": "phase", "game": game, "phase": name})

    def build_line(self, game: str, text: str) -> None:
        """Eine Ausgabezeile von cmake/ninja: Fortschritt (monoton) oder Log."""
        if _ERROR.search(text):
            self.errors.append(text)
        elif _FAILED.match(text):
            self.failed.append(text)
        if not self.json_mode:
            self._text(text)
            return
        nm = parse_ninja(text)
        if nm is None:
            self._emit({"event": "log", "text": text})
        elif nm[0] > self.done:
            self.done = nm[0]
            self._emit({"event": "progress", "game": game, "phase": "build",
                        "done": nm[0], "total": nm[1]})

    def cli_line(self, game: str, text: str) -> None:
        """Eine Zeile der psxrecomp-CLI (mit --json-progress) als Log."""
        msg = text
        try:
            obj = json.loads(text)
            if isinstance(obj, dict):
                msg = str(obj.get("message") or obj.get("text") or text)
                if obj.get("event") == "error":
                    self.errors.append(msg)
        except ValueError:
            pass
        self.line(msg)

    def error(self, message: str, code: int) -> None:
        if self.json_mode:
            first = (self.errors or self.failed or [""])[0]
            detail = f": {first}" if first else ""
            self._emit({"event": "error", "message": message + detail, "code": code})

    def result(self, code: int, games: list[str]) -> None:
        if self.json_mode:
            self._emit({"event": "result", "code": code, "games": games})
