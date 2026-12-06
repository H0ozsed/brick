#!/usr/bin/env python3
# Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
"""Synthesise one sound per building material for the site mode.

Physical-ish models with the standard library only: a dull thud with grit
for blockwork, a deep thump for concrete, a resonant knock with a hammer
for timber, ringing partials for glass, inharmonic clang for steel and a
clatter for roof tiles. Written to assets/sounds/site-*.wav. When an
ElevenLabs key with sound effects is available, tools/site_sounds.py can
replace them with generated recordings.

    python3 tools/material_sounds.py
"""

import math
import random
import struct
import wave
from pathlib import Path

RATE = 44100
OUT = Path(__file__).resolve().parent.parent / "assets" / "sounds"


def write(name, samples):
    peak = max(1e-6, max(abs(s) for s in samples))
    with wave.open(str(OUT / f"{name}.wav"), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(b"".join(struct.pack("<h", int(s / peak * 0.85 * 32767))
                                 for s in samples))


def partials(freqs, decays, amps, seconds, attack=0.002):
    out = []
    for i in range(int(RATE * seconds)):
        t = i / RATE
        env = min(1.0, t / attack)
        out.append(env * sum(a * math.sin(2 * math.pi * f * t) * math.exp(-t / d)
                             for f, d, a in zip(freqs, decays, amps)))
    return out


def noise(seconds, decay, colour, seed):
    rng = random.Random(seed)
    low, out = 0.0, []
    for i in range(int(RATE * seconds)):
        low += (rng.uniform(-1, 1) - low) * colour
        out.append(low * math.exp(-(i / RATE) / decay))
    return out


def add(*tracks, offsets=None):
    offsets = offsets or [0.0] * len(tracks)
    length = max(int(o * RATE) + len(t) for t, o in zip(tracks, offsets))
    out = [0.0] * length
    for track, offset in zip(tracks, offsets):
        start = int(offset * RATE)
        for i, s in enumerate(track):
            out[start + i] += s
    return out


def block():      # concrete block on mortar: thud + gritty scrape
    return add(partials([95, 160, 240], [0.06, 0.04, 0.03], [1, 0.5, 0.3], 0.35),
               [s * 0.6 for s in noise(0.3, 0.08, 0.15, 1)],
               [s * 0.25 for s in noise(0.25, 0.12, 0.5, 2)], offsets=[0, 0, 0.05])


def concrete():   # slab settling: very low thump
    return add(partials([55, 90, 130], [0.12, 0.08, 0.05], [1, 0.6, 0.3], 0.6),
               [s * 0.5 for s in noise(0.4, 0.1, 0.05, 3)])


def wood():       # timber knock then two hammer hits
    knock = partials([420, 780, 1150], [0.05, 0.03, 0.02], [1, 0.5, 0.25], 0.2)
    hit = add(partials([1900, 3300], [0.015, 0.01], [1, 0.6], 0.08),
              [s * 0.5 for s in noise(0.05, 0.01, 0.8, 4)])
    return add(knock, hit, hit, offsets=[0, 0.22, 0.42])


def glass():      # pane in its frame: bright ringing partials
    return add(partials([2350, 3720, 5180, 6900], [0.35, 0.25, 0.18, 0.12],
                        [1, 0.6, 0.4, 0.25], 0.9),
               [s * 0.3 for s in noise(0.03, 0.01, 0.9, 5)])


def steel():      # I-beam clang: inharmonic, long decay
    return add(partials([210, 563, 1043, 1679, 2470], [0.9, 0.6, 0.45, 0.3, 0.2],
                        [1, 0.7, 0.5, 0.35, 0.2], 1.4),
               [s * 0.4 for s in noise(0.05, 0.02, 0.6, 6)])


def tile():       # clay roof tiles: a short clatter
    rng = random.Random(7)
    clicks = [partials([rng.uniform(1400, 2600), rng.uniform(3000, 4200)],
                       [0.02, 0.012], [1, 0.5], 0.06) for _ in range(4)]
    return add(*clicks, offsets=[0, 0.05, 0.09, 0.16])


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for name, make in [("site-block", block), ("site-concrete", concrete),
                       ("site-wood", wood), ("site-glass", glass),
                       ("site-steel", steel), ("site-tile", tile)]:
        write(name, make())
        print(f"assets/sounds/{name}.wav")
