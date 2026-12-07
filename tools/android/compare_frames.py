#!/usr/bin/env python3
"""compare_frames.py – Bildvergleich mit Toleranz für Gerätetests.

Vergleicht die PNGs eines Gerätelaufs mit Referenzbildern vom Desktop.
Verschiedene GPUs rastern Kantenpixel und Rundungen nicht bitgleich
(docs/DECISIONS.md, „Gerätetests mit Toleranz“). Erlaubt sind je Bild:
  - höchstens MAX_PIXELS abweichende Pixel (beliebige Stärke) und
  - davon höchstens MAX_BIG Pixel mit mehr als ±1 in einem Kanal.
Der Ton (audio.wav) muss bitgleich sein.

Aufruf: compare_frames.py <referenzordner> <geräteordner>
Exit-Codes: 0 innerhalb der Toleranz, 1 außerhalb, 2 Aufruffehler.
"""
import hashlib
import os
import sys

import numpy as np
from PIL import Image

MAX_PIXELS = 400   # ca. 0,5 % von 320×240
MAX_BIG = 64   # Kanten- und Interpolationspixel (docs/DECISIONS.md, 2026-12-07)


def sha(path):
    with open(path, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


def main():
    if len(sys.argv) != 3:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    ref, dev = sys.argv[1], sys.argv[2]
    names = sorted(f for f in os.listdir(ref) if f.endswith('.png'))
    if not names:
        print(f'Fehler: keine Referenzbilder in {ref}', file=sys.stderr)
        return 2
    bad = 0
    differ = 0
    total = 0
    for name in names:
        p = os.path.join(dev, name)
        if not os.path.exists(p):
            print(f'{name}: fehlt')
            bad += 1
            continue
        a = np.asarray(Image.open(os.path.join(ref, name)).convert('RGB')).astype(int)
        b = np.asarray(Image.open(p).convert('RGB')).astype(int)
        if a.shape != b.shape:
            print(f'{name}: Größe {b.shape[1]}×{b.shape[0]} statt {a.shape[1]}×{a.shape[0]}')
            bad += 1
            continue
        m = np.abs(b - a).max(axis=2)
        n = int((m > 0).sum())
        big = int((m > 1).sum())
        if n == 0:
            continue
        differ += 1
        total += n
        over = n > MAX_PIXELS or big > MAX_BIG
        if over:
            bad += 1
        print(f'{name}: {n} Pixel, davon {big} über ±1, max ±{int(m.max())}'
              + ('  ← außerhalb der Toleranz' if over else ''))
    ra, da = os.path.join(ref, 'audio.wav'), os.path.join(dev, 'audio.wav')
    if os.path.exists(ra):
        if not os.path.exists(da) or sha(ra) != sha(da):
            print('audio.wav: nicht bitgleich')
            bad += 1
        else:
            print('audio.wav: bitgleich')
    print(f'== {len(names)} Bilder, {differ} mit Abweichung ({total} Pixel), '
          f'{bad} außerhalb der Toleranz')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
