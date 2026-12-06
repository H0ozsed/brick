#!/usr/bin/env python3
# Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
"""Draw the architect's floor plans of the building models, as SVG.

Reads every kaskad-bim/1 model of web/examples/bim/ (the same JSON as the
3D view, written by tools/bimplans.py) and writes, next to each model and
in assets/bim/, one sheet per level:

    maison.plan.svg        first level (ground floor)
    maison.R1.plan.svg     every other level

    python3 tools/archiplan.py [model.bim.json ...]

The drawing itself is scripts/bim_sheet.py, also used by the site report.
"""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))

import bim  # noqa: E402
import bim_sheet  # noqa: E402

OUTS = [ROOT / "web" / "examples" / "bim", ROOT / "assets" / "bim"]


def main(paths):
    models = [Path(p) for p in paths] or sorted(OUTS[0].glob("*.bim.json"))
    for path in models:
        doc = bim.load(path)
        stem = path.name.replace(".bim.json", "")
        for index, level in enumerate(doc["levels"]):
            name = f"{stem}.plan.svg" if index == 0 else f"{stem}.{level['id']}.plan.svg"
            svg = bim_sheet.render(doc, level["id"])
            for folder in OUTS:
                folder.mkdir(parents=True, exist_ok=True)
                (folder / name).write_text(svg, encoding="utf-8")
            print(name)


if __name__ == "__main__":
    main(sys.argv[1:])
