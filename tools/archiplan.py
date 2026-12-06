#!/usr/bin/env python3
# Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
"""Draw the architect's floor plans of Brick's site plans, as SVG.

A plan sheet like the ones an architect hands to a site: walls cut and
hatched, doors with their swing (which way they open), windows, overall
dimensions in metres, rooms with their area, a north arrow and the title
block. One stud of the model is 0.5 m on site.

    python3 tools/archiplan.py   # writes <slug>.plan.svg next to the plans

The application opens the sheet when a site starts (--chantier) and the
site report embeds it.
"""

from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUTS = [ROOT / "web" / "examples" / "plans", ROOT / "assets" / "plans"]
CELL = 36          # pixels per stud on the sheet
METRES = 0.5       # metres per stud on site

# Each plan: outer walls (x0, z0, x1, z1) in studs, openings and rooms.
# Openings: (kind, side, start, width, swing) - kind "door" or "window",
# side "s" (front, bottom of the sheet), "n", "e" or "w"; swing "in-left"
# or "in-right" for doors (hinge side seen from outside).
# Partitions: (x0, z0, x1, z1) inner walls; rooms: (label, cx, cz).
SHEETS = {
    "maison": {
        "title": "Maison individuelle", "level": "Plan du rez-de-chaussee",
        "walls": (5, 6, 19, 18),
        "openings": [("door", "s", 10, 2, "in-left"), ("window", "s", 14, 2, ""),
                     ("window", "s", 6, 2, ""), ("window", "n", 8, 2, ""),
                     ("window", "e", 10, 2, ""), ("window", "w", 9, 2, ""),
                     ("door", "x", 12, 2, "in-right")],
        "partitions": [(12, 6, 13, 13), (5, 12, 12, 13)],
        "rooms": [("Sejour", 15.5, 10.5), ("Chambre", 8.5, 9.0),
                  ("Cuisine", 8.5, 15.0), ("Degagement", 15.5, 15.5)],
    },
    "immeuble": {
        "title": "Immeuble R+2", "level": "Plan d'etage courant",
        "walls": (4, 4, 20, 16),
        "openings": [("door", "s", 11, 2, "in-left"), ("window", "s", 6, 2, ""),
                     ("window", "s", 16, 2, ""), ("window", "n", 6, 2, ""),
                     ("window", "n", 11, 2, ""), ("window", "n", 16, 2, "")],
        "partitions": [(12, 4, 13, 16)],
        "posts": [(4, 4), (9, 4), (14, 4), (19, 4), (4, 15), (9, 15), (14, 15), (19, 15)],
        "rooms": [("Logement A", 8, 10), ("Logement B", 16.5, 10)],
    },
    "hangar": {
        "title": "Hangar logistique", "level": "Plan de masse",
        "walls": (3, 5, 21, 19),
        "openings": [("gate", "s", 9, 6, ""), ("window", "e", 9, 2, ""),
                     ("window", "w", 9, 2, "")],
        "partitions": [],
        "posts": [(3, 5), (20, 5), (3, 18), (20, 18)],
        "rooms": [("Zone de stockage", 12, 12)],
    },
}


def px(v):
    return 60 + v * CELL


def wall_rects(x0, z0, x1, z1, openings):
    """Wall segments of the outer walls with the openings cut out."""
    cut = {"s": set(), "n": set(), "e": set(), "w": set()}
    for kind, side, start, width, _ in openings:
        if side in cut:
            cut[side].update(range(start, start + width))
    rects = []
    for x in range(x0, x1):
        if x not in cut["s"]:
            rects.append((x, z1 - 1, 1, 1))
        if x not in cut["n"]:
            rects.append((x, z0, 1, 1))
    for z in range(z0 + 1, z1 - 1):
        if z not in cut["w"]:
            rects.append((x0, z, 1, 1))
        if z not in cut["e"]:
            rects.append((x1 - 1, z, 1, 1))
    return rects


def render(sheet):
    x0, z0, x1, z1 = sheet["walls"]
    w, h = 60 * 2 + 24 * CELL + 300, 60 * 2 + 24 * CELL
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" '
           f'width="{w}" height="{h}" font-family="Arial, sans-serif">',
           '<defs><pattern id="hatch" width="6" height="6" patternUnits="userSpaceOnUse" '
           'patternTransform="rotate(45)"><line x1="0" y1="0" x2="0" y2="6" '
           'stroke="#1d2430" stroke-width="1.6"/></pattern>'
           '<marker id="tick" markerWidth="8" markerHeight="8" refX="4" refY="4">'
           '<line x1="0" y1="8" x2="8" y2="0" stroke="#1d2430" stroke-width="1.2"/></marker></defs>',
           f'<rect width="{w}" height="{h}" fill="#fbfaf6"/>']
    # Grid of the sheet.
    for i in range(25):
        out.append(f'<line x1="{px(i)}" y1="{px(0)}" x2="{px(i)}" y2="{px(24)}" '
                   'stroke="#e7e3d8" stroke-width="0.6"/>')
        out.append(f'<line x1="{px(0)}" y1="{px(i)}" x2="{px(24)}" y2="{px(i)}" '
                   'stroke="#e7e3d8" stroke-width="0.6"/>')
    # Floor.
    out.append(f'<rect x="{px(x0)}" y="{px(z0)}" width="{(x1 - x0) * CELL}" '
               f'height="{(z1 - z0) * CELL}" fill="#f1ece0"/>')
    # Rooms.
    for label, cx, cz in sheet["rooms"]:
        out.append(f'<text x="{px(cx)}" y="{px(cz)}" text-anchor="middle" font-size="15" '
                   f'fill="#1d2430" font-weight="bold">{label}</text>')
    # Walls cut by the plane: hatched poché with a thick outline.
    for x, z, ww, hh in wall_rects(x0, z0, x1, z1, sheet["openings"]):
        out.append(f'<rect x="{px(x)}" y="{px(z)}" width="{ww * CELL}" height="{hh * CELL}" '
                   'fill="url(#hatch)" stroke="#1d2430" stroke-width="1.4"/>')
    for ax0, az0, ax1, az1 in sheet["partitions"]:
        out.append(f'<rect x="{px(ax0) + CELL * 0.3}" y="{px(az0)}" '
                   f'width="{(ax1 - ax0) * CELL * 0.4}" height="{(az1 - az0) * CELL}" '
                   'fill="#1d2430"/>' if ax1 - ax0 == 1 else
                   f'<rect x="{px(ax0)}" y="{px(az0) + CELL * 0.3}" '
                   f'width="{(ax1 - ax0) * CELL}" height="{(az1 - az0) * CELL * 0.4}" '
                   'fill="#1d2430"/>')
    for x, z in sheet.get("posts", []):
        out.append(f'<rect x="{px(x) + 4}" y="{px(z) + 4}" width="{CELL - 8}" '
                   f'height="{CELL - 8}" fill="#1d2430"/>')
    # Openings.
    for kind, side, start, width, swing in sheet["openings"]:
        if side == "x":   # door in the partition, swinging into the living room
            hx, hz = px(12.5), px(start)
            r = width * CELL * 0.8
            out.append(f'<line x1="{hx}" y1="{hz}" x2="{hx + r}" y2="{hz}" stroke="#c62828" stroke-width="2.4"/>')
            out.append(f'<path d="M {hx + r} {hz} A {r} {r} 0 0 1 {hx} {hz + r}" fill="none" '
                       'stroke="#c62828" stroke-width="1.2" stroke-dasharray="5 3"/>')
            continue
        horizontal = side in ("s", "n")
        if horizontal:
            zline = z1 - 1 if side == "s" else z0
            ax, ay = px(start), px(zline)
            aw, ah = width * CELL, CELL
        else:
            xline = x0 if side == "w" else x1 - 1
            ax, ay = px(xline), px(start)
            aw, ah = CELL, width * CELL
        if kind == "window":
            out.append(f'<rect x="{ax}" y="{ay}" width="{aw}" height="{ah}" fill="#fff" '
                       'stroke="#1d2430" stroke-width="1.2"/>')
            for f in (0.35, 0.5, 0.65):
                if horizontal:
                    out.append(f'<line x1="{ax}" y1="{ay + ah * f}" x2="{ax + aw}" '
                               f'y2="{ay + ah * f}" stroke="#1565c0" stroke-width="1.4"/>')
                else:
                    out.append(f'<line x1="{ax + aw * f}" y1="{ay}" x2="{ax + aw * f}" '
                               f'y2="{ay + ah}" stroke="#1565c0" stroke-width="1.4"/>')
        elif kind == "gate":
            out.append(f'<rect x="{ax}" y="{ay + ah * 0.4}" width="{aw}" height="{ah * 0.2}" '
                       'fill="none" stroke="#c62828" stroke-width="1.6" stroke-dasharray="8 4"/>')
            out.append(f'<text x="{ax + aw / 2}" y="{ay + ah + 18}" text-anchor="middle" '
                       'font-size="12" fill="#c62828">Porte sectionnelle 3,00 m</text>')
        else:
            # A door on the front wall opening inwards: the leaf and its arc.
            r = aw
            hinge_x = ax if swing == "in-left" else ax + aw
            out.append(f'<rect x="{ax}" y="{ay}" width="{aw}" height="{ah}" fill="#fff"/>')
            leaf_x = hinge_x
            out.append(f'<line x1="{leaf_x}" y1="{ay}" x2="{leaf_x}" y2="{ay - r}" '
                       'stroke="#c62828" stroke-width="2.6"/>')
            sweep = 1 if swing == "in-left" else 0
            end_x = ax + aw if swing == "in-left" else ax
            out.append(f'<path d="M {leaf_x} {ay - r} A {r} {r} 0 0 {sweep} {end_x} {ay}" '
                       'fill="none" stroke="#c62828" stroke-width="1.2" stroke-dasharray="5 3"/>')
            out.append(f'<text x="{ax + aw / 2}" y="{ay + ah + 18}" text-anchor="middle" '
                       'font-size="12" fill="#c62828">Entree</text>')
    # Overall dimensions.
    wid, dep = (x1 - x0) * METRES, (z1 - z0) * METRES
    yd = px(z1) + 34
    out.append(f'<line x1="{px(x0)}" y1="{yd}" x2="{px(x1)}" y2="{yd}" stroke="#1d2430" '
               'stroke-width="1" marker-start="url(#tick)" marker-end="url(#tick)"/>')
    out.append(f'<text x="{(px(x0) + px(x1)) / 2}" y="{yd - 6}" text-anchor="middle" '
               f'font-size="14">{wid:.2f} m</text>')
    xd = px(x1) + 34
    out.append(f'<line x1="{xd}" y1="{px(z0)}" x2="{xd}" y2="{px(z1)}" stroke="#1d2430" '
               'stroke-width="1" marker-start="url(#tick)" marker-end="url(#tick)"/>')
    out.append(f'<text x="{xd + 8}" y="{(px(z0) + px(z1)) / 2}" font-size="14" '
               f'transform="rotate(90 {xd + 8} {(px(z0) + px(z1)) / 2})" '
               f'text-anchor="middle">{dep:.2f} m</text>')
    # North arrow.
    nx, ny = px(24) + 150, 110
    out.append(f'<circle cx="{nx}" cy="{ny}" r="34" fill="none" stroke="#1d2430"/>'
               f'<path d="M {nx} {ny - 30} L {nx - 10} {ny + 12} L {nx} {ny + 4} '
               f'L {nx + 10} {ny + 12} Z" fill="#1d2430"/>'
               f'<text x="{nx}" y="{ny - 40}" text-anchor="middle" font-size="16" '
               'font-weight="bold">N</text>')
    # Legend and title block.
    lx, ly = px(24) + 40, 220
    legend = [('url(#hatch)', "Mur porteur (beton / parpaing)"),
              ("#1d2430", "Cloison, poteau"), ("#fff", "Baie vitree")]
    for i, (fill, text) in enumerate(legend):
        out.append(f'<rect x="{lx}" y="{ly + i * 30}" width="26" height="16" fill="{fill}" '
                   'stroke="#1d2430"/>'
                   f'<text x="{lx + 36}" y="{ly + i * 30 + 13}" font-size="13">{text}</text>')
    out.append(f'<path d="M {lx} {ly + 112} A 20 20 0 0 1 {lx + 20} {ly + 92}" fill="none" '
               f'stroke="#c62828" stroke-dasharray="5 3"/><line x1="{lx}" y1="{ly + 92}" '
               f'x2="{lx}" y2="{ly + 112}" stroke="#c62828" stroke-width="2.4"/>'
               f'<text x="{lx + 36}" y="{ly + 106}" font-size="13">Porte et sens d\'ouverture</text>')
    area = wid * dep
    tb_y = h - 220
    out.append(f'<rect x="{lx - 10}" y="{tb_y}" width="250" height="180" fill="#fff" '
               'stroke="#1d2430" stroke-width="1.4"/>')
    rows = [("Projet", sheet["title"]), ("Vue", sheet["level"]),
            ("Echelle", "1/50"), ("Surface", f"{area:.1f} m2 hors oeuvre"),
            ("Bureau", "Bureau d'etudes Brick"), ("Indice", "A - Bon pour execution")]
    for i, (k, v) in enumerate(rows):
        out.append(f'<text x="{lx}" y="{tb_y + 26 + i * 26}" font-size="11" '
                   f'fill="#6b7280">{k}</text><text x="{lx + 70}" y="{tb_y + 26 + i * 26}" '
                   f'font-size="13" font-weight="bold">{v}</text>')
    out.append("</svg>")
    return "\n".join(out)


def main():
    for slug, sheet in SHEETS.items():
        svg = render(sheet)
        for folder in OUTS:
            folder.mkdir(parents=True, exist_ok=True)
            (folder / f"{slug}.plan.svg").write_text(svg, encoding="utf-8")
        print(f"{slug}.plan.svg")


if __name__ == "__main__":
    main()
