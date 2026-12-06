#!/usr/bin/env python3
# Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
"""Generate famous public-domain monuments as Brick builds.

Every shape is computed here from simple geometry, so the builds are ours
to publish (no downloaded model). The monuments are centuries old and in
the public domain; the spaceship and the castle are original designs.

    python3 tools/landmarks.py            # writes web/examples/*.brick.json
    python3 tools/landmarks.py --publish  # also posts them to the site

The site address comes from BRICK_SERVER (http://127.0.0.1:8787 by default).
"""

import json
import math
import os
import sys
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bricks import BASE, document, pack, save  # noqa: E402

OUT = Path(__file__).resolve().parent.parent / "web" / "examples"
AUTHOR = "Brick"


def eiffel():
    """Four legs that lean in, two platforms, a spire."""
    v = {}
    iron = "#7a5536"
    dark = "#5b3d27"
    top = 28
    c = BASE / 2 - 0.5
    for level in range(top):
        t = level / top
        half = 10.5 * (1 - t) ** 1.7 + 0.6
        if level in (7, 14):  # platforms
            for x in range(BASE):
                for z in range(BASE):
                    if max(abs(x - c), abs(z - c)) <= half + 1.2:
                        v[(x, level, z)] = dark
            continue
        if level < 14:
            leg = 2 if level < 7 else 1
            for sx in (-1, 1):
                for sz in (-1, 1):
                    cx = round(c + sx * (half - leg / 2))
                    cz = round(c + sz * (half - leg / 2))
                    for i in range(leg + 1):
                        for j in range(leg + 1):
                            x, z = cx - leg // 2 + i, cz - leg // 2 + j
                            if 0 <= x < BASE and 0 <= z < BASE:
                                v[(x, level, z)] = iron
            if level < 4:  # the great arches between the legs
                continue
        else:
            r = max(0, round(half - 0.2))
            for x in range(BASE):
                for z in range(BASE):
                    if max(abs(x - c), abs(z - c)) <= r + 0.5:
                        v[(x, level, z)] = iron
    v[(12, top, 12)] = "#f2cd37"
    return pack(v)


def pyramid():
    v = {}
    stone = ["#d9b36c", "#cfa75e"]
    for level in range(11):
        lo, hi = 1 + level, BASE - 2 - level
        for x in range(lo, hi + 1):
            for z in range(lo, hi + 1):
                v[(x, level, z)] = stone[level % 2]
    v[(11, 11, 11)] = "#f2cd37"
    return pack(v)


def colosseum():
    """An elliptic ring of arches, one side broken like the real one."""
    v = {}
    stone = "#c9b89a"
    shade = "#a8977a"
    cx, cz = 11.5, 11.5
    for level in range(9):
        for x in range(BASE):
            for z in range(BASE):
                e = ((x - cx) / 11.3) ** 2 + ((z - cz) / 9.0) ** 2
                if not (0.62 <= e <= 1.0):
                    continue
                angle = math.atan2(z - cz, x - cx)
                if level >= 6 and -0.6 < angle < 0.9:  # the fallen side
                    continue
                arch = level % 3 in (0, 1) and int((angle + math.pi) * 6) % 2 == 0
                if arch and e > 0.8 and level > 0:
                    continue
                v[(x, level, z)] = shade if level % 3 == 2 else stone
    for x in range(BASE):  # sandy arena
        for z in range(BASE):
            if ((x - cx) / 7.0) ** 2 + ((z - cz) / 5.0) ** 2 < 1:
                v[(x, 0, z)] = "#e6cf9c"
    return pack(v)


def castle():
    v = {}
    wall = "#9a9a9a"
    roof = "#0055bf"
    lo, hi = 3, 20
    for level in range(6):
        for i in range(lo, hi + 1):
            for x, z in ((i, lo), (i, hi), (lo, i), (hi, i)):
                gate = z == lo and 10 <= x <= 13 and level < 3
                if not gate:
                    v[(x, level, z)] = wall
    for i in range(lo, hi + 1, 2):  # battlements
        for x, z in ((i, lo), (i, hi), (lo, i), (hi, i)):
            v[(x, 6, z)] = wall
    for tx, tz in ((lo, lo), (hi, lo), (lo, hi), (hi, hi)):
        for level in range(10):
            for x in range(tx - 1, tx + 2):
                for z in range(tz - 1, tz + 2):
                    if 0 <= x < BASE and 0 <= z < BASE:
                        v[(x, level, z)] = roof if level >= 8 else wall
    for level in range(9):  # keep
        for x in range(9, 15):
            for z in range(10, 16):
                v[(x, level, z)] = "#c91a09" if level == 8 else wall
    return pack(v)


def rocket():
    """An original rocket: round body, red nose, fins."""
    v = {}
    c = 11.5
    for level in range(20):
        radius = 3.2 if level < 15 else 3.2 - (level - 14) * 0.6
        for x in range(BASE):
            for z in range(BASE):
                if math.hypot(x - c, z - c) <= radius:
                    colour = "#f4f4f4"
                    if level >= 15:
                        colour = "#c91a09"
                    elif level in (5, 10):
                        colour = "#0055bf"
                    v[(x, level, z)] = colour
    for level in range(5):  # fins
        for d in range(4, 7 - level // 2):
            for x, z in ((12 + d, 12), (11 - d, 11), (12, 11 - d), (11, 12 + d)):
                v[(x, level, z)] = "#c91a09"
    for x, z in ((11, 11), (12, 12)):
        v[(x, 20, z)] = "#f2cd37"
    return pack(v)


MONUMENTS = [
    ("Tour Eiffel", "tour-eiffel", eiffel),
    ("Pyramide de Gizeh", "pyramide", pyramid),
    ("Colisee", "colisee", colosseum),
    ("Chateau fort", "chateau", castle),
    ("Fusee Brick", "fusee-brick", rocket),
]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    server = os.environ.get("BRICK_SERVER", "http://127.0.0.1:8787").rstrip("/")
    for name, slug, make in MONUMENTS:
        doc = document(name, AUTHOR, make())
        path = OUT / f"{slug}.brick.json"
        save(path, doc)
        print(f"{path.relative_to(OUT.parent.parent)}: {len(doc['bricks'])} briques")
        if "--publish" in sys.argv:
            request = urllib.request.Request(
                server + "/api/builds", data=json.dumps(doc).encode("utf-8"),
                headers={"Content-Type": "application/json"}, method="POST")
            with urllib.request.urlopen(request, timeout=10) as response:
                print("  publie :", server + json.loads(response.read())["url"])


if __name__ == "__main__":
    main()
