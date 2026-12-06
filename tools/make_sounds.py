#!/usr/bin/env python3
# Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
"""Synthesise Brick's sound effects into assets/sounds/*.wav.

Standard library only, no recorded sample: every sound is computed here, so
the files are ours to publish. Run it again after changing a sound:

    python3 tools/make_sounds.py
"""

import math
import random
import struct
import wave
from pathlib import Path

RATE = 44100
OUT = Path(__file__).resolve().parent.parent / "assets" / "sounds"


def write(name, samples):
    """Write mono 16-bit samples in [-1, 1]."""
    OUT.mkdir(parents=True, exist_ok=True)
    peak = max(1e-6, max(abs(s) for s in samples))
    scale = 0.85 / peak
    with wave.open(str(OUT / f"{name}.wav"), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(
            b"".join(struct.pack("<h", int(s * scale * 32767)) for s in samples)
        )


def env(t, attack, decay):
    return min(1.0, t / attack) * math.exp(-t / decay) if attack else math.exp(-t / decay)


def snap():
    """Two plastic ticks: the brick touching, then locking on the studs."""
    rng = random.Random(1)
    out = []
    for i in range(int(RATE * 0.09)):
        t = i / RATE
        tick1 = (rng.uniform(-1, 1) * 0.6 + math.sin(2 * math.pi * 3100 * t)) * env(t, 0.0005, 0.006)
        t2 = t - 0.028
        tick2 = 0.0
        if t2 > 0:
            tick2 = (rng.uniform(-1, 1) * 0.5 + math.sin(2 * math.pi * 2300 * t2)
                     + 0.6 * math.sin(2 * math.pi * 900 * t2)) * env(t2, 0.0005, 0.012)
        out.append(tick1 * 0.7 + tick2)
    return out


def pop():
    """A brick pulled off: a short rising blip."""
    out = []
    for i in range(int(RATE * 0.08)):
        t = i / RATE
        freq = 500 + 4000 * t
        out.append(math.sin(2 * math.pi * freq * t) * env(t, 0.002, 0.02))
    return out


def thud():
    """Something falls or gets pushed."""
    rng = random.Random(2)
    out = []
    for i in range(int(RATE * 0.25)):
        t = i / RATE
        body = math.sin(2 * math.pi * (140 - 200 * t) * t) * env(t, 0.002, 0.06)
        noise = rng.uniform(-1, 1) * env(t, 0.001, 0.01) * 0.4
        out.append(body + noise)
    return out


def rumble():
    """The earthquake: low filtered noise that swells and fades."""
    rng = random.Random(3)
    out = []
    low = 0.0
    duration = 2.2
    for i in range(int(RATE * duration)):
        t = i / RATE
        low += (rng.uniform(-1, 1) - low) * 0.02
        swell = math.sin(math.pi * t / duration) ** 0.6
        wobble = 0.7 + 0.3 * math.sin(2 * math.pi * 7 * t)
        out.append((low * 6 + 0.25 * math.sin(2 * math.pi * 48 * t)) * swell * wobble)
    return out


def fanfare():
    """A rebuild is finished: a bright arpeggio."""
    notes = [523.25, 659.25, 783.99, 1046.5, 1318.5]
    out = []
    step = 0.09
    total = step * len(notes) + 0.6
    for i in range(int(RATE * total)):
        t = i / RATE
        s = 0.0
        for k, f in enumerate(notes):
            tk = t - k * step
            if tk > 0:
                s += (math.sin(2 * math.pi * f * tk) + 0.3 * math.sin(4 * math.pi * f * tk)) * env(tk, 0.004, 0.35)
        out.append(s)
    return out


if __name__ == "__main__":
    for name, make in [("snap", snap), ("pop", pop), ("thud", thud),
                       ("rumble", rumble), ("fanfare", fanfare)]:
        write(name, make())
        print(f"assets/sounds/{name}.wav")
