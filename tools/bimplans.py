#!/usr/bin/env python3
# Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
"""Write the three example building models of Brick Chantier (kaskad-bim/1).

    python3 tools/bimplans.py

Writes maison, immeuble and hangar as `<slug>.bim.json` in web/examples/bim/
and assets/bim/ (copied next to the executable). Everything is in metres,
with real wall build-ups, French joinery sizes (docs/chantier-v2-spec.md,
section 2.5) and a realistic state of progress for the site tracking:

- maison: concrete strip footings, 20 cm block walls with lining, a timber
  floor upstairs, plasterboard partitions, a gable roof in clay tiles;
- immeuble: R+2 in cast concrete with a concrete party wall, concrete
  floors and a flat roof with a parapet;
- hangar: steel portal frame (HEA posts, IPE rafters) on concrete pads, a
  concrete plinth wall, steel cladding, sectional doors, a block office.

Then run `python3 tools/archiplan.py` for the architect's sheets.
"""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))

import bim  # noqa: E402

OUTS = [ROOT / "web" / "examples" / "bim", ROOT / "assets" / "bim"]

MATERIALS = [
    ("beton", "concrete", "#a9a8a2", "Béton banché"),
    ("parpaing", "block", "#b9b4aa", "Parpaing creux 20"),
    ("brique", "brick", "#b5643c", "Brique terre cuite"),
    ("enduit", "render", "#ece6da", "Enduit gratté"),
    ("placo", "plaster", "#f1eee8", "Plaque de plâtre"),
    ("isolant", "insulation", "#e9d9a6", "Laine minérale"),
    ("bois", "wood", "#b0814f", "Chêne"),
    ("douglas", "wood", "#c49a64", "Douglas lamellé-collé"),
    ("plancher", "wood", "#a8774a", "Parquet chêne sur solives"),
    ("bardage-bois", "wood", "#9c7a54", "Bardage mélèze"),
    ("tuile", "tile", "#b4583a", "Tuile terre cuite"),
    ("ardoise", "slate", "#4a5157", "Ardoise naturelle"),
    ("acier", "steel", "#6f7a82", "Acier S235 galvanisé"),
    ("alu", "metal", "#3b4146", "Aluminium RAL 7016"),
    ("bardage", "cladding", "#8c979c", "Bac acier RAL 9006"),
    ("vitrage", "glass", "#9fdad1", "Double vitrage"),
    ("terrasse", "concrete", "#8d8f8c", "Toiture-terrasse gravillonnée"),
]

WALL_TYPES = [
    ("parpaing-33", "Mur parpaing 20 + doublage 10+1",
     [("enduit", 0.015), ("parpaing", 0.200, True), ("isolant", 0.100), ("placo", 0.013)]),
    ("beton-33", "Mur béton banché 18 + doublage 12+1",
     [("enduit", 0.015), ("beton", 0.180, True), ("isolant", 0.120), ("placo", 0.013)]),
    ("brique-33", "Mur brique 20 + doublage 10+1",
     [("enduit", 0.015), ("brique", 0.200, True), ("isolant", 0.100), ("placo", 0.013)]),
    ("ossature-18", "Mur ossature bois 145 + bardage",
     [("bardage-bois", 0.022), ("douglas", 0.145, True), ("placo", 0.013)]),
    ("refend-20", "Voile béton 20", [("beton", 0.200, True)]),
    ("parpaing-20", "Mur parpaing 20 brut", [("parpaing", 0.200, True)]),
    ("cloison-7", "Cloison 72/48",
     [("placo", 0.013), ("isolant", 0.046, True), ("placo", 0.013)]),
    ("semelle-50", "Semelle filante béton 50 x 40", [("beton", 0.500, True)]),
    ("soubassement-20", "Soubassement béton 20", [("beton", 0.200, True)]),
    ("bardage-12", "Bardage double peau bac acier",
     [("bardage", 0.020), ("isolant", 0.080, True), ("bardage", 0.020)]),
]

LOTS = [
    ("01", "Fondations"),
    ("02", "Murs, gros œuvre"),
    ("03", "Toiture"),
    ("04", "Ouvertures, menuiseries"),
    ("05", "Cloisons, plâtrerie"),
    ("06", "Charpente, ossature"),
]

# Joinery catalogue: (kind, width, height, sill, leaves, frame, leaf).
CATALOG = {
    "PE90": ("door", 0.90, 2.15, 0.0, 1, "alu", "alu"),
    "PI83": ("door", 0.83, 2.04, 0.0, 1, "bois", "bois"),
    "PI93": ("door", 0.93, 2.04, 0.0, 1, "bois", "bois"),
    "PG": ("garage", 4.00, 4.50, 0.0, 1, "acier", "bardage"),
    "F60": ("window", 0.60, 0.75, 1.30, 1, "alu", "alu"),
    "F120": ("window", 1.20, 1.35, 0.90, 2, "alu", "alu"),
    "PF": ("french_window", 1.40, 2.15, 0.0, 2, "alu", "alu"),
    "BV": ("sliding", 2.40, 2.15, 0.0, 2, "alu", "alu"),
}


class Project:
    """Collects the elements of one model."""

    def __init__(self, slug, name, client, address):
        self.slug = slug
        self.doc = {
            "format": bim.FORMAT,
            "project": {"name": name, "client": client, "address": address,
                        "author": "Kaskad", "created": "2026-12-06T09:00:00Z",
                        "north_deg": 0},
            "materials": [{"id": i, "label": label, "code": code, "rgb": rgb}
                          for i, code, rgb, label in MATERIALS],
            "wall_types": [
                {"id": i, "label": label,
                 "layers": [dict({"material": m, "thickness": t}, **({"core": True} if rest else {}))
                            for m, t, *rest in layers]}
                for i, label, layers in WALL_TYPES],
            "levels": [], "walls": [], "openings": [], "slabs": [], "roofs": [],
            "columns": [], "beams": [], "rooms": [], "viewpoints": [],
            "progress": {"lots": [{"code": c, "name": n} for c, n in LOTS], "log": []},
            "reserves": [],
        }

    def _guid(self, ident):
        return bim.new_guid(f"kaskad:{self.slug}:{ident}")

    def level(self, ident, name, elevation, height):
        self.doc["levels"].append({"id": ident, "name": name,
                                   "elevation": elevation, "height": height})

    def wall(self, ident, level, kind, points, height, closed=False, reference="axis",
             base=0.0, lot="02", status="todo"):
        self.doc["walls"].append({
            "id": ident, "guid": self._guid(ident), "level": level, "type": kind,
            "height": height, "base_offset": base, "reference": reference,
            "points": [[round(x, 3), round(y, 3)] for x, y in points],
            "closed": closed, "lot": lot, "status": status})

    def opening(self, ident, code, wall, segment, offset, swing="left", hinge="start",
                status="todo", sill=None, height=None, width=None, kind=None, lot="04"):
        k, w, h, s, leaves, frame, leaf = CATALOG[code]
        self.doc["openings"].append({
            "id": ident, "guid": self._guid(ident), "kind": kind or k, "catalog": code,
            "wall": wall, "segment": segment, "offset": offset,
            "width": width or w, "height": height or h,
            "sill": s if sill is None else sill, "hinge": hinge, "swing": swing,
            "leaves": leaves, "frame_material": frame, "leaf_material": leaf,
            "lot": lot, "status": status})

    def void(self, ident, wall, segment, offset, width, height, status="todo"):
        self.doc["openings"].append({
            "id": ident, "guid": self._guid(ident), "kind": "void", "catalog": "-",
            "wall": wall, "segment": segment, "offset": offset, "width": width,
            "height": height, "sill": 0.0, "hinge": "start", "swing": "left",
            "leaves": 0, "frame_material": "beton", "leaf_material": "beton",
            "lot": "02", "status": status})

    def slab(self, ident, level, outline, thickness, material, kind="floor", top=0.0,
             lot="02", status="todo"):
        self.doc["slabs"].append({
            "id": ident, "guid": self._guid(ident), "level": level, "kind": kind,
            "thickness": thickness, "top": top, "material": material,
            "outline": [[round(x, 3), round(y, 3)] for x, y in outline], "holes": [],
            "lot": lot, "status": status})

    def roof(self, ident, level, kind, wall, eave, thickness, material, pitch=0.0,
             overhang=0.0, ridge="x", status="todo"):
        self.doc["roofs"].append({
            "id": ident, "guid": self._guid(ident), "level": level, "kind": kind,
            "outline_from": wall, "ridge_axis": ridge, "pitch_pct": pitch,
            "overhang": overhang, "eave_height": eave, "thickness": thickness,
            "material": material, "lot": "03", "status": status})

    def column(self, ident, level, x, y, size, height, material, base=0.0, lot="06",
               status="todo"):
        self.doc["columns"].append({
            "id": ident, "guid": self._guid(ident), "level": level,
            "position": [round(x, 3), round(y, 3)], "width": size[0], "depth": size[1],
            "height": height, "base_offset": base, "material": material,
            "lot": lot, "status": status})

    def beam(self, ident, level, a, b, width, depth, top, material, lot="06",
             status="todo"):
        self.doc["beams"].append({
            "id": ident, "guid": self._guid(ident), "level": level,
            "a": [round(a[0], 3), round(a[1], 3)], "b": [round(b[0], 3), round(b[1], 3)],
            "width": width, "depth": depth, "top": top, "material": material,
            "lot": lot, "status": status})

    def room(self, ident, level, name, x0, y0, x1, y1, floor="-"):
        self.doc["rooms"].append({
            "id": ident, "guid": self._guid(ident), "level": level, "name": name,
            "seed": [round((x0 + x1) / 2, 3), round((y0 + y1) / 2, 3)],
            "outline": [[round(x0, 3), round(y0, 3)], [round(x1, 3), round(y0, 3)],
                        [round(x1, 3), round(y1, 3)], [round(x0, 3), round(y1, 3)]],
            "floor_material": floor})

    def view(self, ident, level, name, x, y, yaw, pitch=-5.0):
        self.doc["viewpoints"].append({"id": ident, "name": name, "level": level,
                                       "position": [x, y], "yaw_deg": yaw,
                                       "pitch_deg": pitch})

    def reserve(self, ident, element, point, title, lot, severity, assignee, due,
                status="open"):
        self.doc["reserves"].append({
            "id": ident, "element": element, "point": point, "title": title,
            "lot": lot, "severity": severity, "assignee": assignee, "due": due,
            "status": status, "created": "2026-12-04"})

    def write(self):
        problems = bim.validate(self.doc)
        if problems:
            raise SystemExit(f"{self.slug}: " + "; ".join(problems))
        for folder in OUTS:
            bim.save(self.doc, folder / f"{self.slug}.bim.json")
        print(f"{self.slug}.bim.json: {len(self.doc['walls'])} murs, "
              f"{len(self.doc['openings'])} ouvertures, {len(self.doc['slabs'])} dalles")


def rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def maison():
    p = Project("maison", "Maison Hoarau", "M. et Mme Hoarau",
                "Chemin des Lataniers, 97410 Saint-Pierre")
    p.level("RDC", "Rez-de-chaussée", 0.0, 2.70)
    p.level("R1", "Étage", 2.70, 2.70)
    e = 0.328  # exterior wall: render, block 20, insulation 10, plaster
    # Foundations: strip footings under the block, ground-bearing slab.
    p.wall("SF1", "RDC", "semelle-50", rect(0.115, 0.115, 11.885, 8.885), 0.4,
           closed=True, base=-0.6, lot="01", status="checked")
    p.slab("D0", "RDC", rect(0, 0, 12, 9), 0.20, "beton", kind="base", lot="01",
           status="done")
    # Ground floor.
    p.wall("M1", "RDC", "parpaing-33", rect(0, 0, 12, 9), 2.70, closed=True,
           reference="exterior", status="done")
    p.wall("M2", "RDC", "cloison-7", [(7.2, e), (7.2, 9 - e)], 2.45, lot="05", status="done")
    p.wall("M3", "RDC", "cloison-7", [(7.236, 4.5), (12 - e, 4.5)], 2.45, lot="05",
           status="doing")
    p.wall("M4", "RDC", "cloison-7", [(9.6, 4.536), (9.6, 9 - e)], 2.45, lot="05")
    p.opening("F1", "F120", "M1", 0, 1.2, status="done")
    p.opening("BV1", "BV", "M1", 0, 3.6, status="done")
    p.opening("P1", "PE90", "M1", 0, 8.8, swing="left", hinge="start", status="doing")
    p.opening("F2", "F120", "M1", 1, 1.6, status="done")
    p.opening("F3", "F60", "M1", 1, 6.5, status="done")
    p.opening("F4", "F120", "M1", 2, 3.0, status="doing")
    p.opening("F5", "F120", "M1", 2, 6.8, status="done")
    p.opening("PF1", "PF", "M1", 3, 3.0, status="done")
    p.opening("P2", "PI83", "M2", 0, 1.2, swing="left", hinge="start", lot="05")
    p.opening("P3", "PI83", "M3", 0, 0.6, swing="left", hinge="start", lot="05")
    p.opening("P4", "PI83", "M3", 0, 2.9, swing="left", hinge="end", lot="05")
    p.room("S1", "RDC", "Séjour, cuisine", e, e, 7.164, 9 - e, "bois")
    p.room("S2", "RDC", "Entrée", 7.236, e, 12 - e, 4.464, "bois")
    p.room("S3", "RDC", "Bureau", 7.236, 4.536, 9.564, 9 - e, "bois")
    p.room("S4", "RDC", "WC, cellier", 9.636, 4.536, 12 - e, 9 - e, "bois")
    # Upper floor on a timber floor.
    p.slab("D1", "R1", rect(e, e, 12 - e, 9 - e), 0.25, "plancher", status="done")
    p.wall("M5", "R1", "parpaing-33", rect(0, 0, 12, 9), 2.50, closed=True,
           reference="exterior", status="doing")
    p.wall("M6", "R1", "cloison-7", [(6.0, e), (6.0, 9 - e)], 2.50, lot="05")
    p.wall("M7", "R1", "cloison-7", [(e, 4.2), (5.964, 4.2)], 2.50, lot="05")
    p.wall("M8", "R1", "cloison-7", [(6.036, 5.0), (12 - e, 5.0)], 2.50, lot="05")
    p.wall("M9", "R1", "cloison-7", [(9.0, 5.036), (9.0, 9 - e)], 2.50, lot="05")
    p.opening("F6", "F120", "M5", 0, 2.0)
    p.opening("F7", "F120", "M5", 0, 8.5)
    p.opening("F8", "F60", "M5", 1, 6.8)
    p.opening("F9", "F120", "M5", 2, 4.0)
    p.opening("F10", "F120", "M5", 2, 8.5)
    p.opening("F11", "F120", "M5", 3, 2.0)
    p.opening("P5", "PI83", "M6", 0, 2.0, lot="05")
    p.opening("P6", "PI83", "M6", 0, 5.6, lot="05")
    p.opening("P7", "PI83", "M8", 0, 0.8, lot="05")
    p.opening("P8", "PI83", "M8", 0, 3.6, lot="05")
    p.room("S5", "R1", "Chambre 1", e, e, 5.964, 4.164, "plancher")
    p.room("S6", "R1", "Chambre 2", e, 4.236, 5.964, 9 - e, "plancher")
    p.room("S7", "R1", "Palier", 6.036, e, 12 - e, 4.964, "plancher")
    p.room("S8", "R1", "Chambre 3", 6.036, 5.036, 8.964, 9 - e, "plancher")
    p.room("S9", "R1", "Salle de bains", 9.036, 5.036, 12 - e, 9 - e, "plancher")
    p.roof("T1", "R1", "gable", "M5", 2.50, 0.22, "tuile", pitch=40, overhang=0.4)
    p.view("V1", "RDC", "Arrivée", 9.25, -6.0, 0, -4)
    p.view("V2", "RDC", "Séjour", 5.5, 2.0, 225, -6)
    p.view("V3", "RDC", "Entrée", 9.2, 1.2, 0, -5)
    p.reserve("R1", "F1", [1.8, -0.05, 0.9], "Appui de fenêtre fissuré", "04", "major",
              "Menuiserie Grondin", "2026-12-20")
    p.reserve("R2", "M2", [7.2, 3.4, 1.5], "Cloison hors d'aplomb (8 mm)", "05", "minor",
              "Plâtrerie Payet", "2026-12-18")
    p.reserve("R3", "P1", [9.25, 0.2, 2.2], "Seuil de la porte d'entrée à reprendre",
              "04", "blocking", "Menuiserie Grondin", "2026-12-12")
    p.write()


def immeuble():
    p = Project("immeuble", "Résidence Les Filaos", "SHLMR",
                "Rue des Bougainvilliers, 97400 Saint-Denis")
    e = 0.328
    names = ["Rez-de-chaussée", "1er étage", "2e étage"]
    p.wall("SF1", "RDC", "semelle-50", rect(0.105, 0.105, 15.895, 10.895), 0.4,
           closed=True, base=-0.6, lot="01", status="checked")
    p.wall("SF2", "RDC", "semelle-50", [(8.0, 0.355), (8.0, 10.645)], 0.4, base=-0.6,
           lot="01", status="checked")
    states = [("done", "done", "done"), ("done", "doing", "todo"), ("doing", "todo", "todo")]
    for n in range(3):
        lv = ["RDC", "R1", "R2"][n]
        walls, openings, partitions = states[n]
        p.level(lv, names[n], round(2.9 * n, 3), 2.90)
        p.slab(f"D{n}", lv, rect(0, 0, 16, 11), 0.20, "beton",
               kind="base" if n == 0 else "floor", lot="01" if n == 0 else "02",
               status="done" if n < 2 else "doing")
        ring = f"M{n}1"
        p.wall(ring, lv, "beton-33", rect(0, 0, 16, 11), 2.70, closed=True,
               reference="exterior", status=walls)
        p.wall(f"M{n}2", lv, "refend-20", [(8.0, e), (8.0, 11 - e)], 2.70, status=walls)
        p.wall(f"M{n}3", lv, "cloison-7", [(e, 5.5), (7.9, 5.5)], 2.70, lot="05",
               status=partitions)
        p.wall(f"M{n}4", lv, "cloison-7", [(8.1, 5.5), (16 - e, 5.5)], 2.70, lot="05",
               status=partitions)
        if n == 0:
            p.opening("P01", "PE90", ring, 0, 6.6, status="done")
            p.opening("P02", "PE90", ring, 0, 8.5, hinge="end", status="done")
        else:
            p.opening(f"PF{n}1", "PF", ring, 0, 6.2, status=openings)
            p.opening(f"PF{n}2", "PF", ring, 0, 8.4, status=openings)
        for i, off in enumerate((1.5, 4.0, 10.6, 13.1)):
            p.opening(f"F{n}{i}", "F120", ring, 0, off, status=openings)
            p.opening(f"F{n}{i + 4}", "F120", ring, 2, off, status=openings)
        p.opening(f"F{n}8", "F120", ring, 1, 2.0, status=openings)
        p.opening(f"F{n}9", "F120", ring, 3, 7.8, status=openings)
        p.opening(f"P{n}3", "PI83", f"M{n}3", 0, 3.0, lot="05", status=partitions)
        p.opening(f"P{n}4", "PI83", f"M{n}4", 0, 3.0, swing="left", lot="05",
                  status=partitions)
        p.room(f"S{n}1", lv, "Logement A, séjour", e, e, 7.9, 5.464, "bois")
        p.room(f"S{n}2", lv, "Logement A, chambres", e, 5.536, 7.9, 11 - e, "bois")
        p.room(f"S{n}3", lv, "Logement B, séjour", 8.1, e, 16 - e, 5.464, "bois")
        p.room(f"S{n}4", lv, "Logement B, chambres", 8.1, 5.536, 16 - e, 11 - e, "bois")
    p.slab("D3", "R2", rect(0, 0, 16, 11), 0.20, "beton", top=2.90, status="todo")
    p.roof("T1", "R2", "flat", "M21", 2.90, 0.25, "terrasse")
    p.view("V1", "RDC", "Rue", 8.0, -9.0, 0, 6)
    p.view("V2", "R1", "Séjour A", 4.0, 2.5, 330, -5)
    p.reserve("R1", "M12", [8.0, 4.0, 4.2], "Nid de cailloux sur le voile de refend",
              "02", "major", "Maçonnerie Técher", "2026-12-15")
    p.reserve("R2", "F00", [2.1, -0.05, 1.6], "Joint de menuiserie absent", "04", "minor",
              "Alu Réunion", "2026-12-22")
    p.write()


def hangar():
    p = Project("hangar", "Hangar logistique Port-Est", "Port Réunion Logistique",
                "ZAC Pierre Lagourgue, 97420 Le Port")
    p.level("RDC", "Rez-de-chaussée", 0.0, 8.0)
    L, W = 30.0, 20.0
    i = 0.12 + 0.15   # post axis: inside the cladding
    xs = [i, 6, 12, 18, 24, L - i]
    p.slab("D0", "RDC", rect(0, 0, L, W), 0.20, "beton", kind="base", lot="01",
           status="done")
    n = 0
    for x in xs:
        for y in (i, W - i):
            n += 1
            p.column(f"MF{n}", "RDC", x, y, (1.0, 1.0), 0.8, "beton", base=-1.0, lot="01",
                     status="checked")
            p.column(f"C{n}", "RDC", x, y, (0.30, 0.30), 7.0, "acier", status="done")
    for k, y in enumerate((W / 3, 2 * W / 3)):
        for side, x in enumerate((i, L - i)):
            n += 1
            p.column(f"MF{n}", "RDC", x, y, (0.8, 0.8), 0.8, "beton", base=-1.0, lot="01",
                     status="checked")
            p.column(f"C{n}", "RDC", x, y, (0.24, 0.24), 7.6, "acier",
                     status="done" if side == 0 else "doing")
    for k, x in enumerate(xs):
        p.beam(f"B{k + 1}", "RDC", (x, i), (x, W - i), 0.2, 0.45, 7.0, "acier",
               status="done" if k < 4 else "doing")
    p.beam("B7", "RDC", (i, i), (L - i, i), 0.2, 0.3, 7.0, "acier", status="done")
    p.beam("B8", "RDC", (i, W - i), (L - i, W - i), 0.2, 0.3, 7.0, "acier", status="done")
    p.beam("B9", "RDC", (i, W / 2), (L - i, W / 2), 0.2, 0.3, 8.0, "acier", status="todo")
    p.wall("M1", "RDC", "soubassement-20", rect(0, 0, L, W), 1.0, closed=True,
           reference="exterior", status="done")
    p.wall("M2", "RDC", "bardage-12", rect(0, 0, L, W), 6.0, closed=True,
           reference="exterior", base=1.0, status="doing", lot="06")
    for k, off in enumerate((6.0, 18.0)):
        p.opening(f"PG{k + 1}", "PG", "M2", 0, off, status="todo")
        p.void(f"V{k + 1}", "M1", 0, off, 4.0, 1.0, status="done")
    p.opening("P1", "PE90", "M2", 0, 26.0, status="todo")
    p.void("V3", "M1", 0, 26.0, 0.9, 1.0, status="done")
    p.opening("F1", "F120", "M2", 0, 27.6, sill=1.1, status="todo")
    for k, off in enumerate((3.0, 8.8, 14.6)):
        p.opening(f"F{k + 2}", "F120", "M2", 1, off, sill=4.2, width=2.4, height=1.0)
        p.opening(f"F{k + 5}", "F120", "M2", 3, off, sill=4.2, width=2.4, height=1.0)
    p.wall("M3", "RDC", "parpaing-20", [(24.0, 0.12), (24.0, 5.0), (L - 0.12, 5.0)], 3.0,
           status="doing")
    p.opening("P2", "PI93", "M3", 1, 1.4, swing="right", lot="05")
    p.opening("F8", "F120", "M3", 0, 2.6, status="todo")
    p.roof("T1", "RDC", "gable", "M2", 7.0, 0.12, "bardage", pitch=10, overhang=0.3)
    p.room("S1", "RDC", "Zone de stockage", 0.12, 0.12, L - 0.12, W - 0.12, "beton")
    p.room("S2", "RDC", "Bureau", 24.1, 0.12, L - 0.12, 4.9, "beton")
    p.view("V1", "RDC", "Quai", 15.0, -16.0, 0, 4)
    p.view("V2", "RDC", "Intérieur", 3.0, 3.0, 45, 2)
    p.reserve("R1", "C2", [i, W - i, 3.5], "Platine de pied non scellée", "06", "blocking",
              "Charpente Métal Océan", "2026-12-10")
    p.reserve("R2", "M2", [30.0, 9.0, 3.0], "Bac acier rayé, à remplacer", "06", "minor",
              "Charpente Métal Océan", "2026-12-30")
    p.write()


if __name__ == "__main__":
    maison()
    immeuble()
    hangar()
