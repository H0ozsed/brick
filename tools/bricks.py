# Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
"""Turn voxels into Brick builds (brick-build/1).

A voxel is one stud wide and one brick (three plates) tall: (x, level, z) on
a board of 24 x 24 studs. pack() covers the voxels of each level with the
biggest bricks that fit and share a colour: 2x4, 2x2, 1x4, 1x2, then 1x1.
Bricks of a level are shifted by one level of building order only, so a
rebuild goes from the ground up.

Standard library only. Used by tools/landmarks.py and tools/vox2brick.py.
"""

import json
from datetime import datetime, timezone

BASE = 24
PLATES_PER_LEVEL = 3

# (part, width along x, depth along z) for rot 0; rot 90 swaps them.
SHAPES = [("2x4", 2, 4), ("2x2", 2, 2), ("1x4", 1, 4), ("1x2", 1, 2), ("1x1", 1, 1)]


def pack(voxels):
    """voxels: {(x, level, z): "#rrggbb"} -> list of brick dicts, bottom up."""
    bricks = []
    levels = sorted({level for (_, level, _) in voxels})
    for level in levels:
        free = {(x, z): c for (x, l, z), c in voxels.items() if l == level}
        for part, w, d in SHAPES:
            for rot, (fw, fd) in ((0, (w, d)), (90, (d, w))):
                if part == "1x1" and rot == 90:
                    continue
                for x in range(BASE):
                    for z in range(BASE):
                        colour = free.get((x, z))
                        if colour is None:
                            continue
                        cells = [(x + i, z + j) for i in range(fw) for j in range(fd)]
                        if all(free.get(cell) == colour for cell in cells):
                            for cell in cells:
                                del free[cell]
                            bricks.append({"part": part, "x": x,
                                           "y": level * PLATES_PER_LEVEL,
                                           "z": z, "rot": rot, "color": colour})
    return bricks


def document(name, author, bricks):
    return {
        "format": "brick-build/1",
        "name": name,
        "author": author,
        "created": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "bricks": bricks,
    }


def save(path, doc):
    with open(path, "w", encoding="utf-8") as out:
        json.dump(doc, out, indent=1)
