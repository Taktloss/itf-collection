#!/usr/bin/env python3
"""Zeichnet das Hintergrundbild und den Schriftzug des Hauptmenüs.

Aufruf: docs/logo/menu_art.py   (braucht inkscape, magick und Inter Display)
Ergebnis: launcher/assets/menu-bg.jpg (21:9) und launcher/assets/menu-title.png.
Alles selbst gezeichnet, keine Grafik aus den Spielen.
"""
import math
import random
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "launcher" / "assets"
W, H = 2520, 1080
VX, VY = 1330, 560          # Fluchtpunkt der Laufbahn


def limb(points: list[tuple[float, float, float]], fill: str) -> str:
    """Kette von Punkten (x, y, Radius) als sich verjüngende, runde Glieder."""
    out = []
    for (x1, y1, r1), (x2, y2, r2) in zip(points, points[1:]):
        d = math.hypot(x2 - x1, y2 - y1)
        base, off = math.atan2(y2 - y1, x2 - x1), math.acos((r1 - r2) / d)
        q = [(x + r * math.cos(base + s * off), y + r * math.sin(base + s * off))
             for x, y, r, s in ((x1, y1, r1, 1), (x2, y2, r2, 1), (x2, y2, r2, -1), (x1, y1, r1, -1))]
        out.append('<path d="M' + " L".join(f"{x:.1f},{y:.1f}" for x, y in q) + f' Z" fill="{fill}"/>')
        out += [f'<circle cx="{x}" cy="{y}" r="{r}" fill="{fill}"/>' for x, y, r in ((x1, y1, r1), (x2, y2, r2))]
    return "".join(out)


def sprinter(tx: float, ty: float, s: float) -> str:
    """Sprinter in der Flugphase, Nullpunkt an der Hüfte."""
    near, far, shoe = "#fff3cf", "#93a9d8", "#f26b38"
    body = [
        # abgewandte Seite: Arm nach vorn, Bein nach hinten
        limb([(95, -222, 27), (176, -128, 21), (268, -214, 13), (282, -232, 17)], far),
        limb([(0, 0, 42), (-78, 158, 27), (-150, 192, 25), (-262, 178, 12)], far),
        limb([(-262, 178, 14), (-300, 128, 10)], shoe),
        # Hals und Kopf mit Haar
        limb([(98, -262, 23), (122, -308, 20)], near),
        '<ellipse cx="140" cy="-346" rx="40" ry="49" transform="rotate(14 140 -346)" fill="#fff3cf"/>',
        '<path d="M176,-376 C160,-410 108,-408 98,-366 C92,-338 104,-318 114,-312 C112,-336 122,-352 134,-366 C150,-366 166,-368 176,-376 Z" fill="#1c3264"/>',
        '<path d="M98,-362 L178,-372 L180,-360 L99,-349 Z" fill="#f26b38"/>',
        # zugewandtes Bein nach vorn, kurze Hose
        limb([(4, 0, 46), (172, -26, 30), (152, 60, 27), (128, 176, 12)], near),
        limb([(124, 180, 15), (184, 196, 9)], shoe),
        limb([(4, -6, 50), (104, -20, 42)], "#16295a"),
        # Trikot mit Startnummer
        limb([(84, -212, 58), (40, -96, 43), (6, -24, 48)], "url(#vest)"),
        '<path d="M112,-262 L8,-10 L26,-2 L130,-254 Z" fill="#fff" opacity=".9"/>',
        # zugewandter Arm nach hinten
        limb([(76, -218, 32), (-52, -196, 23), (-84, -92, 14), (-86, -72, 18)], near),
    ]
    lines = "".join(f'<line x1="{a}" y1="{y}" x2="{b}" y2="{y}"/>' for a, b, y in
                    ((-420, -190, -300), (-350, -150, -215), (-450, -170, -60), (-400, -215, 60)))
    figure = "".join(body)
    shadow = re.sub(r'fill="[^"]*"', 'fill="#070d22"', figure)
    return (f'<g transform="translate({tx},{ty}) scale({s})">'
            f'<ellipse cx="10" cy="335" rx="270" ry="22" fill="#2a0803" opacity=".7" filter="url(#b20)"/>'
            f'<g stroke="#bcd6ff" stroke-width="9" stroke-linecap="round" opacity=".6">{lines}</g>'
            f'<g opacity=".55" filter="url(#b6)" transform="translate(-10,8)">{shadow}</g>'
            f'{figure}</g>')


def background() -> str:
    rnd = random.Random(1996)
    p = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">', """<defs>
<linearGradient id="sky" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#050a1c"/><stop offset=".6" stop-color="#17306a"/><stop offset="1" stop-color="#3a5aa6"/></linearGradient>
<linearGradient id="stand" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#0a1330"/><stop offset="1" stop-color="#14224c"/></linearGradient>
<linearGradient id="track" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#7c2014"/><stop offset=".45" stop-color="#c8341f"/><stop offset="1" stop-color="#ec5f30"/></linearGradient>
<linearGradient id="grass" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#0d3327"/><stop offset="1" stop-color="#16533a"/></linearGradient>
<linearGradient id="vest" gradientUnits="userSpaceOnUse" x1="-20" y1="0" x2="140" y2="-240"><stop offset="0" stop-color="#b52a18"/><stop offset="1" stop-color="#f26b38"/></linearGradient>
<radialGradient id="glow"><stop offset="0" stop-color="#e8f1ff" stop-opacity=".95"/><stop offset=".25" stop-color="#9cc2ff" stop-opacity=".4"/><stop offset="1" stop-color="#7fb4ff" stop-opacity="0"/></radialGradient>
<linearGradient id="beam" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#cfe2ff" stop-opacity=".3"/><stop offset="1" stop-color="#cfe2ff" stop-opacity="0"/></linearGradient>
<filter id="b6" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="7"/></filter>
<filter id="b20" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="22"/></filter>
</defs>"""]
    p.append(f'<rect width="{W}" height="{H}" fill="url(#sky)"/>')
    # Tribüne mit Publikum: gebogene Oberkante, zum Fluchtpunkt hin niedriger.
    top = lambda x: 330 + 120 * (1 - min(1, abs(x - VX) / 1300) ** 1.4)
    edge = " ".join(f"L{x},{top(x):.0f}" for x in range(0, W + 1, 40))
    p.append(f'<path d="M0,{VY + 20} {edge} L{W},{VY + 20} Z" fill="url(#stand)"/>')
    colors = ["#5f7fc4", "#8fb0ea", "#c9d8f5", "#f26b38", "#ffe08a", "#3f5c9e"]
    for row in range(17):
        for x in range(-10, W + 10, 15):
            y0 = top(x) + 26
            y = y0 + (VY - 20 - y0) * row / 16
            if rnd.random() < .7:
                p.append(f'<circle cx="{x + rnd.uniform(-4, 4):.0f}" cy="{y + rnd.uniform(-2, 2):.0f}" r="{rnd.uniform(2, 4.2):.1f}" fill="{rnd.choice(colors)}" opacity="{rnd.uniform(.15, .6):.2f}"/>')
    p.append(f'<path d="M0,{top(0):.0f} {edge}" fill="none" stroke="#8fb4f5" stroke-width="5" opacity=".5"/>')
    # Flutlicht
    for mx, s in ((520, 1.0), (1010, .8), (1700, .8), (2260, 1.05)):
        ty = 150 if s > .9 else 215
        p.append(f'<path d="M{mx - 60 * s},{ty + 20} L{mx + 60 * s},{ty + 20} L{mx + 420 * s},{VY + 80} L{mx - 420 * s},{VY + 80} Z" fill="url(#beam)" filter="url(#b20)"/>')
        p.append(f'<path d="M{mx - 6},{ty} L{mx - 10},{top(mx) + 10:.0f} L{mx + 10},{top(mx) + 10:.0f} L{mx + 6},{ty} Z" fill="#0a1330"/>')
        p.append(f'<circle cx="{mx}" cy="{ty}" r="{300 * s}" fill="url(#glow)"/>')
        for i in range(5):
            for j in range(3):
                p.append(f'<circle cx="{mx + (i - 2) * 27 * s:.0f}" cy="{ty + (j - 1) * 25 * s:.0f}" r="{10 * s:.1f}" fill="#fff"/>')
    # Rasen, Bande, Bahn
    p.append(f'<rect y="{VY}" width="{W}" height="{H - VY}" fill="url(#grass)"/>')
    p.append(f'<rect y="{VY - 16}" width="{W}" height="22" fill="#e9effc" opacity=".85"/><rect y="{VY + 2}" width="{W}" height="6" fill="#0b1330"/>')
    lanes = [-1150, -520, 110, 740, 1370, 2000, 2630, 3260]
    y0 = VY + 8
    at = lambda bx, y: VX + (bx - VX) * (y - VY + 26) / (H - VY + 26)
    p.append(f'<path d="M{at(lanes[0], y0):.1f},{y0} L{at(lanes[-1], y0):.1f},{y0} L{lanes[-1]},{H} L{lanes[0]},{H} Z" fill="url(#track)"/>')
    for bx in lanes:
        a, b = at(bx - 9, y0), at(bx + 9, y0)
        p.append(f'<path d="M{a:.1f},{y0} L{b:.1f},{y0} L{bx + 9},{H} L{bx - 9},{H} Z" fill="#fff" opacity=".92"/>')
    for _ in range(1500):   # Körnung des Tartans
        y = VY + 20 + (H - VY - 20) * rnd.random() ** .6
        p.append(f'<circle cx="{rnd.uniform(0, W):.0f}" cy="{y:.0f}" r="{(y - VY) / 260:.1f}" fill="{rnd.choice(["#7c1c10", "#ff9a6a"])}" opacity=".22"/>')
    p.append(sprinter(1850, 572, 1.3))
    p.append('</svg>')
    return "\n".join(p)


TITLE = """<svg xmlns="http://www.w3.org/2000/svg" width="1200" height="400" viewBox="0 0 1200 400">
<defs><linearGradient id="t" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#c8341f"/><stop offset="1" stop-color="#f26b38"/></linearGradient>
<linearGradient id="w" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="#ffe9b0"/></linearGradient></defs>
<g transform="skewX(-12)" font-family="Inter Display">
<text x="92" y="78" font-weight="800" font-size="62" letter-spacing="17" fill="#a9c8ff">INTERNATIONAL</text>
<text x="104" y="230" font-weight="900" font-size="158" letter-spacing="-4" fill="url(#w)" stroke="#070d22" stroke-width="16" paint-order="stroke" stroke-linejoin="round">TRACK &amp; FIELD</text>
<path d="M128,270 H1150 V346 H128 Z" fill="url(#t)"/>
<path d="M128,276 H1150 M128,340 H1150" stroke="#fff" stroke-width="5"/>
<text x="164" y="328" font-weight="900" font-size="54" letter-spacing="26" fill="#fff">COLLECTION</text>
</g></svg>"""


def main() -> None:
    with tempfile.TemporaryDirectory() as d:
        for name, svg in (("bg", background()), ("title", TITLE)):
            src, png = Path(d) / f"{name}.svg", Path(d) / f"{name}.png"
            src.write_text(svg, encoding="utf-8")
            subprocess.run(["inkscape", str(src), f"--export-filename={png}"], check=True, stderr=subprocess.DEVNULL)
        subprocess.run(["magick", f"{d}/bg.png", "-attenuate", "0.05", "+noise", "Gaussian", "-strip", "-interlace", "none",
                        "-quality", "88", str(OUT / "menu-bg.jpg")], check=True)
        subprocess.run(["magick", f"{d}/title.png", "-trim", "+repage", "-strip", str(OUT / "menu-title.png")], check=True)


if __name__ == "__main__":
    main()
