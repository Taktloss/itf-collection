#!/usr/bin/env python3
"""pad_driver.py – Eingaben und Screenshots über den TCP-Debugserver der Runtime.

Braucht einen Build mit Debugserver (tools/build_all.sh --build-type Dev) und
einen Start mit `--debug-port 4370`. Tipp: `--hidden-window` läuft mit echten
50 Hz, `--headless` ungebremst. Ton aus: SDL_AUDIODRIVER=dummy.

Aufruf: pad_driver.py <ausgabeordner> <kommando>...
  wait <frames>                    Frames abwarten
  press <taste>[+taste] [frames]   Taste(n) drücken (Standard 3 Frames)
  mash <a> <b> <paare> <frames>    abwechselnd hämmern
  waitgo <max_frames>              warten, bis sich die 2P-Tempoanzeige ändert (Startschuss)
  tosel                            ITF 1 Practice: über das Pause-Menü zur Event-Auswahl (geprüft)
  shot <name>                      Screenshot nach <ausgabeordner>/<name>.png
  frame                            aktuellen Frame ausgeben
Tasten: select l3 r3 start up right down left l2 r2 l1 r1 tri circle cross square
Hinweis: Der Server beantwortet genau ein Kommando pro Verbindung.
"""
import json, socket, sys, time
BITS = dict(select=0,l3=1,r3=2,start=3,up=4,right=5,down=6,left=7,l2=8,r2=9,l1=10,r1=11,tri=12,circle=13,cross=14,square=15)
OUT = sys.argv[1]
def cmd(d):
    # Der Debug-Server beantwortet genau ein Kommando pro Verbindung.
    with socket.create_connection(("127.0.0.1", 4370), timeout=10) as s:
        s.sendall((json.dumps(d) + "\n").encode())
        buf = b""
        while True:
            chunk = s.recv(65536)
            if not chunk: break
            buf += chunk
        return json.loads(buf.decode())
def frame(): return cmd({"cmd": "frame"})["frame"]
def wait(n):
    t = frame() + n
    while frame() < t: time.sleep(0.01)
def mask(keys):
    m = 0xFFFF
    for k in keys.split("+"): m &= ~(1 << BITS[k])
    return m
args = sys.argv[2:]; i = 0
while i < len(args):
    a = args[i]
    if a == "wait": wait(int(args[i+1])); i += 2
    elif a == "press":
        n = int(args[i+2]) if i+2 < len(args) and args[i+2].isdigit() else 3
        cmd({"cmd": "press", "buttons": mask(args[i+1]), "frames": n}); wait(n + 2)
        i += 3 if i+2 < len(args) and args[i+2].isdigit() else 2
    elif a == "shot": r = cmd({"cmd": "screenshot", "path": f"{OUT}/{args[i+1]}.png"}); print("shot", args[i+1], "frame", frame()); i += 2
    elif a == "frame": print("frame", frame()); i += 1
    elif a == "mash":
        k1, k2, pairs = args[i+1], args[i+2], int(args[i+3]); n = int(args[i+4]); i += 5
        for _ in range(pairs):
            cmd({"cmd": "press", "buttons": mask(k1), "frames": n}); wait(n)
            cmd({"cmd": "press", "buttons": mask(k2), "frames": n}); wait(n)
    elif a == "waitgo":
        # wartet, bis sich die 2P-Geschwindigkeitsanzeige ändert (Rennen läuft)
        from PIL import Image
        def crop():
            cmd({"cmd": "screenshot", "path": f"{OUT}/_go.png"})
            im = Image.open(f"{OUT}/_go.png").convert("L")
            w, h = im.size
            return im.crop((int(w*150/512), int(h*192/240), int(w*250/512), int(h*212/240))).tobytes()
        base = crop(); t0 = frame()
        while frame() - t0 < int(args[i+1]):
            c = crop()
            if sum(abs(x-y) for x, y in zip(base, c)) > 2000:
                print("go bei frame", frame()); break
        i += 2
    elif a == "tosel":
        # ITF 1 Practice: über Pause-Menü (EVENT SELECT) zurück zur Event-Auswahl,
        # mit Prüfung per Screenshot (blaue Infobox unten), bis zu 6 Versuche.
        from PIL import Image
        def at_select():
            cmd({"cmd": "screenshot", "path": f"{OUT}/_sel.png"})
            im = Image.open(f"{OUT}/_sel.png").convert("RGB")
            w, h = im.size
            box = im.crop((int(w*60/512), int(h*165/240), int(w*450/512), int(h*172/240))).resize((1, 1)).getpixel((0, 0))
            top = im.crop((0, int(h*30/240), w, int(h*60/240))).resize((1, 1)).getpixel((0, 0))
            dark_top = max(top) < 80 and top[0] > top[1]   # dunkles Violett der Auswahl
            return dark_top and box[2] > 100 and box[2] > box[0] + 40 and box[2] > box[1] + 60
        ok = False
        for _ in range(6):
            if at_select(): ok = True; break
            cmd({"cmd": "press", "buttons": mask("start"), "frames": 6}); wait(60)
            cmd({"cmd": "press", "buttons": mask("down"), "frames": 8}); wait(40)
            cmd({"cmd": "press", "buttons": mask("cross"), "frames": 8}); wait(180)
        print("tosel", "ok" if ok else "FEHLGESCHLAGEN", "frame", frame())
        i += 1
    else: sys.exit(f"unbekannt: {a}")
