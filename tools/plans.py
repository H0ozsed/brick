#!/usr/bin/env python3
# Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
"""Generate architect's plans for Brick's site mode (--chantier).

Each plan is built in the order a real site would go: foundations, then
the walls of each floor with their openings, floor slabs, and the roof.
The work packages ("lots") follow from the heights: foundations, one per
floor, then the roof (slopes).

    python3 tools/plans.py   # writes web/examples/plans/*.brick.json

Then:  ./build/bin/brick --chantier web/examples/plans/maison.brick.json
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bricks import document, pack, save  # noqa: E402

OUT = Path(__file__).resolve().parent.parent / "web" / "examples" / "plans"
# Also next to the executable (assets/ is copied there), for the buttons.
ASSETS = Path(__file__).resolve().parent.parent / "assets" / "plans"

CONCRETE = "#9e9e9e"
BRICK = "#c1440e"
WHITE = "#f4f4f4"
WOOD = "#8d5a2b"
ROOF = "#5d4037"
GLASS = "#7fb2ff"


def footing(x0, z0, x1, z1, colour=CONCRETE):
    """A slab on the ground, as voxels at level 0."""
    return {(x, 0, z): colour for x in range(x0, x1) for z in range(z0, z1)}


def walls(x0, z0, x1, z1, levels, colour, openings=()):
    """Walls around [x0, x1) x [z0, z1) for the given levels.

    openings: (side, start, width, from_level, to_level) with side in
    "n", "s", "e", "w"; the cells are left empty (doors, windows).
    """
    v = {}
    for level in levels:
        for x in range(x0, x1):
            for z in range(z0, z1):
                if not (x in (x0, x1 - 1) or z in (z0, z1 - 1)):
                    continue
                hole = False
                for side, start, width, lo, hi in openings:
                    if not (lo <= level <= hi):
                        continue
                    if side == "s" and z == z0 and start <= x < start + width:
                        hole = True
                    if side == "n" and z == z1 - 1 and start <= x < start + width:
                        hole = True
                    if side == "w" and x == x0 and start <= z < start + width:
                        hole = True
                    if side == "e" and x == x1 - 1 and start <= z < start + width:
                        hole = True
                if not hole:
                    v[(x, level, z)] = colour
    return v


def slab(x0, z0, x1, z1, level, colour=CONCRETE):
    return {(x, level, z): colour for x in range(x0, x1) for z in range(z0, z1)}


def roof(x0, z0, x1, z1, level, colour=ROOF):
    """Two rows of 2x2 slopes facing out along z, with a ridge of 2x4."""
    bricks = []
    for x in range(x0, x1, 2):
        bricks.append({"part": "slope2x2", "x": x, "y": level * 3, "z": z0,
                       "rot": 180, "color": colour})
        bricks.append({"part": "slope2x2", "x": x, "y": level * 3, "z": z1 - 2,
                       "rot": 0, "color": colour})
        for z in range(z0 + 2, z1 - 2, 4 if z1 - z0 - 4 >= 4 else 2):
            part = "2x4" if z + 4 <= z1 - 2 else "2x2"
            bricks.append({"part": part, "x": x, "y": level * 3, "z": z,
                           "rot": 0, "color": colour})
    return bricks


def maison():
    """A detached house: slab, ground floor with door and windows, roof."""
    v = footing(5, 6, 19, 18)
    v.update(walls(5, 6, 19, 18, range(1, 4), BRICK, openings=[
        ("s", 10, 2, 1, 2),   # front door
        ("s", 14, 2, 2, 2),   # window
        ("s", 6, 2, 2, 2),
        ("n", 8, 2, 2, 2),
        ("e", 10, 2, 2, 2),
        ("w", 9, 2, 2, 2),
    ]))
    v.update({(x, 2, z): GLASS for (x, l, z) in list(walls(5, 6, 19, 18, [2], BRICK))
              if (x, 2, z) not in v})
    bricks = pack(v)
    bricks += roof(5, 6, 19, 18, 4)
    return bricks


def immeuble():
    """A small R+2 block: posts and slabs, then infill walls, flat roof."""
    v = footing(4, 4, 20, 16)
    for floor in range(3):
        base = 1 + floor * 3
        for level in range(base, base + 2):
            for x in (4, 9, 14, 19):
                for z in (4, 15):
                    v[(x, level, z)] = CONCRETE
        v.update(walls(4, 4, 20, 16, range(base, base + 2), WHITE, openings=[
            ("s", 6, 2, base + 1, base + 1), ("s", 11, 2, base + 1, base + 1),
            ("s", 16, 2, base + 1, base + 1), ("n", 6, 2, base + 1, base + 1),
            ("n", 11, 2, base + 1, base + 1), ("n", 16, 2, base + 1, base + 1),
            ("s", 11, 2, 1, 1) if floor == 0 else ("s", 0, 0, 0, 0),
        ]))
        v.update(slab(4, 4, 20, 16, base + 2))
    return pack(v)


def hangar():
    """A warehouse: posts, high walls with a big gate, roof of slopes."""
    v = footing(3, 5, 21, 19)
    v.update(walls(3, 5, 21, 19, range(1, 6), "#607d8b", openings=[
        ("s", 9, 6, 1, 4),    # loading gate
        ("e", 9, 2, 3, 3),
        ("w", 9, 2, 3, 3),
    ]))
    for level in range(1, 6):
        for x, z in ((3, 5), (20, 5), (3, 18), (20, 18)):
            v[(x, level, z)] = "#f6b800"
    bricks = pack(v)
    bricks += roof(3, 5, 21, 19, 6, colour="#455a64")
    return bricks


PLANS = [
    ("Maison individuelle", "maison", maison),
    ("Immeuble R+2", "immeuble", immeuble),
    ("Hangar logistique", "hangar", hangar),
]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name, slug, make in PLANS:
        doc = document(name, "Bureau d'etudes Brick", make())
        path = OUT / f"{slug}.brick.json"
        save(path, doc)
        ASSETS.mkdir(parents=True, exist_ok=True)
        save(ASSETS / f"{slug}.brick.json", doc)
        print(f"web/examples/plans/{slug}.brick.json: {len(doc['bricks'])} briques")


if __name__ == "__main__":
    main()
