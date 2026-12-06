"""Read, write and check `kaskad-bim/1` building models (Brick Chantier).

A model is one JSON document in metres: levels, walls with their layered
type, openings hosted by a wall segment, slabs, roofs, columns, beams,
rooms, viewpoints, work packages ("lots") and reserves. The format is
described in docs/chantier-v2-spec.md (section 3); `columns` and `beams`
are an extension for timber and steel frames.

The C++ side (src/bim/ModelText.cpp) never reads JSON: this module turns the
document into plain text, one element per line, and merges the lines the
application sends back (new statuses, reserves, placed elements) into the
document, keeping what C++ does not know (GUIDs, addresses, photos).

Standard library only: the same module runs on the headset.
"""

import json
import math
import uuid
from pathlib import Path

FORMAT = "kaskad-bim/1"

# Material codes understood by glsl/mesh.frag (see src/bim/Model.hpp).
MATERIAL_CODES = (
    "plain", "concrete", "block", "brick", "wood", "slate", "glass",
    "plaster", "render", "insulation", "tile", "steel", "metal", "cladding",
    "grass",
)
STATUSES = ("todo", "doing", "done", "checked")
SEVERITIES = ("blocking", "major", "minor")
RESERVE_STATUSES = ("open", "lifted", "verified")
OPENING_KINDS = ("door", "window", "french_window", "sliding", "garage", "void")
REFERENCES = ("exterior", "axis", "interior")
ROOF_KINDS = ("gable", "flat", "shed")

_IFC_ALPHABET = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_$"


def new_guid(seed=None):
    """An IFC GUID: 128 bits in 22 characters of the IFC base 64 alphabet.

    With a seed the GUID is stable (uuid5), so generated example files do
    not change from one run to the next.
    """
    value = (uuid.uuid5(uuid.NAMESPACE_URL, seed) if seed else uuid.uuid4()).int
    chars = []
    for _ in range(22):
        chars.append(_IFC_ALPHABET[value & 63])
        value >>= 6
    return "".join(reversed(chars))


def num(value):
    """A number as the line format writes it: at most three decimals."""
    text = "%.3f" % float(value)
    text = text.rstrip("0").rstrip(".")
    return "0" if text in ("-0", "") else text


def _pt(point):
    return num(point[0]) + "," + num(point[1])


def _parse_pt(text):
    x, y = text.split(",")
    return [float(x), float(y)]


def signed_area(points):
    """Shoelace formula: positive for a counter-clockwise outline."""
    total = 0.0
    for i, (x0, y0) in enumerate(points):
        x1, y1 = points[(i + 1) % len(points)]
        total += x0 * y1 - x1 * y0
    return total / 2.0


def segment_length(wall, index):
    pts = wall["points"]
    a = pts[index]
    b = pts[(index + 1) % len(pts)]
    return math.hypot(b[0] - a[0], b[1] - a[1])


def segment_count(wall):
    n = len(wall["points"])
    return n if wall.get("closed") else n - 1


def load(path):
    """Read a model file; raises ValueError when it is not kaskad-bim/1."""
    with open(Path(path).expanduser(), encoding="utf-8") as handle:
        doc = json.load(handle)
    if not isinstance(doc, dict) or doc.get("format") != FORMAT:
        raise ValueError("ce fichier n'est pas une maquette kaskad-bim/1")
    return doc


def normalise(doc):
    """Closed walls and slab outlines run counter-clockwise.

    Then "swing": "left" always opens towards the inside of an exterior
    wall. Opening offsets are moved with the reversed segments.
    """
    for wall in doc.get("walls", []):
        if not wall.get("closed") or signed_area(wall["points"]) >= 0:
            continue
        pts = wall["points"]
        n = len(pts)
        lengths = [segment_length(wall, i) for i in range(n)]
        # Reversed outline: point i becomes point (n - i) % n, so segment i
        # (from p_i to p_i+1) becomes segment (n - 1 - i).
        wall["points"] = [pts[0]] + list(reversed(pts[1:]))
        for opening in doc.get("openings", []):
            if opening.get("wall") != wall["id"]:
                continue
            old = opening["segment"]
            opening["segment"] = (n - 1 - old) % n
            opening["offset"] = round(lengths[old] - opening["offset"] - opening["width"], 3)
            opening["hinge"] = "end" if opening.get("hinge") == "start" else "start"
            opening["swing"] = "right" if opening.get("swing") == "left" else "left"
    for slab in doc.get("slabs", []):
        if signed_area(slab["outline"]) < 0:
            slab["outline"] = list(reversed(slab["outline"]))
    return doc


def save(doc, path):
    """Write a model, normalised, with stable key order."""
    normalise(doc)
    path = Path(path).expanduser()
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(doc, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")


def _text(value):
    return " ".join(str(value or "").split())


def to_lines(doc):
    """The model as the text lines C++ reads (src/bim/ModelText.cpp)."""
    out = ["#" + FORMAT]
    project = doc.get("project", {})
    out.append("PROJ | " + _text(project.get("name", "Projet")))
    for lot in doc.get("progress", {}).get("lots", []):
        out.append(f"LOT {lot['code']} | {_text(lot['name'])}")
    for m in doc.get("materials", []):
        out.append(f"MAT {m['id']} {m['code']} {m['rgb'].lstrip('#').lower()} | {_text(m.get('label'))}")
    for t in doc.get("wall_types", []):
        layers = " ".join(
            f"{layer['material']}{'*' if layer.get('core') else ''}:{num(layer['thickness'])}"
            for layer in t["layers"])
        out.append(f"WTYPE {t['id']} {layers} | {_text(t.get('label'))}")
    for lv in doc.get("levels", []):
        out.append(f"LEVEL {lv['id']} {num(lv['elevation'])} {num(lv['height'])} | {_text(lv.get('name'))}")
    for w in doc.get("walls", []):
        pts = " ".join(_pt(p) for p in w["points"])
        out.append(
            f"WALL {w['id']} {w['level']} {w['type']} {num(w['height'])} "
            f"{num(w.get('base_offset', 0))} {w.get('reference', 'axis')} "
            f"{'closed' if w.get('closed') else 'open'} {w.get('lot', '02')} "
            f"{w.get('status', 'todo')} {pts}")
    for o in doc.get("openings", []):
        out.append(
            f"OPEN {o['id']} {o['kind']} {o['wall']} {int(o['segment'])} {num(o['offset'])} "
            f"{num(o['width'])} {num(o['height'])} {num(o.get('sill', 0))} "
            f"{o.get('hinge', 'start')} {o.get('swing', 'left')} {o.get('catalog', '-')} "
            f"{o.get('lot', '04')} {o.get('status', 'todo')} "
            f"{o.get('frame_material', 'alu')} {o.get('leaf_material', o.get('frame_material', 'alu'))} "
            f"{int(o.get('leaves', 1))}")
    for s in doc.get("slabs", []):
        pts = " ".join(_pt(p) for p in s["outline"])
        out.append(
            f"SLAB {s['id']} {s['level']} {s.get('kind', 'floor')} {num(s['thickness'])} "
            f"{num(s['top'])} {s['material']} {s.get('lot', '02')} {s.get('status', 'todo')} {pts}")
    for r in doc.get("roofs", []):
        out.append(
            f"ROOF {r['id']} {r['level']} {r['kind']} {r['outline_from']} {r.get('ridge_axis', 'x')} "
            f"{num(r.get('pitch_pct', 0))} {num(r.get('overhang', 0))} {num(r['eave_height'])} "
            f"{num(r['thickness'])} {r['material']} {r.get('lot', '03')} {r.get('status', 'todo')}")
    for c in doc.get("columns", []):
        out.append(
            f"COL {c['id']} {c['level']} {num(c['position'][0])} {num(c['position'][1])} "
            f"{num(c['width'])} {num(c['depth'])} {num(c['height'])} {num(c.get('base_offset', 0))} "
            f"{c['material']} {c.get('lot', '02')} {c.get('status', 'todo')}")
    for b in doc.get("beams", []):
        out.append(
            f"BEAM {b['id']} {b['level']} {_pt(b['a'])} {_pt(b['b'])} {num(b['width'])} "
            f"{num(b['depth'])} {num(b['top'])} {b['material']} {b.get('lot', '02')} "
            f"{b.get('status', 'todo')}")
    for room in doc.get("rooms", []):
        pts = " ".join(_pt(p) for p in room.get("outline", []))
        out.append(
            f"ROOM {room['id']} {room['level']} {num(room['seed'][0])} {num(room['seed'][1])} "
            f"{room.get('floor_material', '-')}{(' ' + pts) if pts else ''} | {_text(room['name'])}")
    for v in doc.get("viewpoints", []):
        out.append(
            f"VIEW {v['id']} {v['level']} {num(v['position'][0])} {num(v['position'][1])} "
            f"{num(v.get('yaw_deg', 0))} {num(v.get('pitch_deg', 0))} | {_text(v['name'])}")
    for r in doc.get("reserves", []):
        p = r.get("point", [0, 0, 0])
        out.append(
            f"RES {r['id']} {r['element']} {num(p[0])} {num(p[1])} {num(p[2])} "
            f"{r.get('lot', '02')} {r.get('severity', 'minor')} {r.get('status', 'open')} | "
            f"{_text(r.get('title'))}")
    return "\n".join(out) + "\n"


def from_lines(text):
    """Parse the line format into lists of plain dicts, keyed by kind."""
    parsed = {k: [] for k in ("walls", "openings", "slabs", "roofs", "columns",
                              "beams", "rooms", "viewpoints", "reserves")}
    for number, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        head, _, label = line.partition(" | ")
        f = head.split()
        try:
            kind = f[0]
            if kind == "WALL":
                parsed["walls"].append({
                    "id": f[1], "level": f[2], "type": f[3], "height": float(f[4]),
                    "base_offset": float(f[5]), "reference": f[6],
                    "closed": f[7] == "closed", "lot": f[8], "status": f[9],
                    "points": [_parse_pt(p) for p in f[10:]]})
            elif kind == "OPEN":
                parsed["openings"].append({
                    "id": f[1], "kind": f[2], "wall": f[3], "segment": int(f[4]),
                    "offset": float(f[5]), "width": float(f[6]), "height": float(f[7]),
                    "sill": float(f[8]), "hinge": f[9], "swing": f[10], "catalog": f[11],
                    "lot": f[12], "status": f[13], "frame_material": f[14],
                    "leaf_material": f[15], "leaves": int(f[16])})
            elif kind == "SLAB":
                parsed["slabs"].append({
                    "id": f[1], "level": f[2], "kind": f[3], "thickness": float(f[4]),
                    "top": float(f[5]), "material": f[6], "lot": f[7], "status": f[8],
                    "outline": [_parse_pt(p) for p in f[9:]]})
            elif kind == "ROOF":
                parsed["roofs"].append({
                    "id": f[1], "level": f[2], "kind": f[3], "outline_from": f[4],
                    "ridge_axis": f[5], "pitch_pct": float(f[6]), "overhang": float(f[7]),
                    "eave_height": float(f[8]), "thickness": float(f[9]),
                    "material": f[10], "lot": f[11], "status": f[12]})
            elif kind == "COL":
                parsed["columns"].append({
                    "id": f[1], "level": f[2], "position": [float(f[3]), float(f[4])],
                    "width": float(f[5]), "depth": float(f[6]), "height": float(f[7]),
                    "base_offset": float(f[8]), "material": f[9], "lot": f[10],
                    "status": f[11]})
            elif kind == "BEAM":
                parsed["beams"].append({
                    "id": f[1], "level": f[2], "a": _parse_pt(f[3]), "b": _parse_pt(f[4]),
                    "width": float(f[5]), "depth": float(f[6]), "top": float(f[7]),
                    "material": f[8], "lot": f[9], "status": f[10]})
            elif kind == "ROOM":
                room = {"id": f[1], "level": f[2], "seed": [float(f[3]), float(f[4])],
                        "floor_material": f[5], "name": label.strip()}
                if len(f) > 6:
                    room["outline"] = [_parse_pt(p) for p in f[6:]]
                parsed["rooms"].append(room)
            elif kind == "VIEW":
                parsed["viewpoints"].append({
                    "id": f[1], "level": f[2], "position": [float(f[3]), float(f[4])],
                    "yaw_deg": float(f[5]), "pitch_deg": float(f[6]), "name": label.strip()})
            elif kind == "RES":
                parsed["reserves"].append({
                    "id": f[1], "element": f[2],
                    "point": [float(f[3]), float(f[4]), float(f[5])], "lot": f[6],
                    "severity": f[7], "status": f[8], "title": label.strip()})
        except (IndexError, ValueError) as error:
            raise ValueError(f"ligne {number} : {error}") from None
    return parsed


def merge_lines(doc, text, today=None, author="Kaskad"):
    """Bring the lines C++ sends back into the document.

    Elements are matched by id: known fields are updated, unknown fields
    (guid, photo, address...) are kept, new elements get a GUID, elements
    missing from the lines are removed. Every status change is logged in
    progress.log with the date.
    """
    parsed = from_lines(text)
    log = doc.setdefault("progress", {}).setdefault("log", [])
    date = today or __import__("datetime").date.today().isoformat()
    for key, items in parsed.items():
        if key == "rooms" and not items and doc.get("rooms"):
            continue
        old = {item["id"]: item for item in doc.get(key, [])}
        merged = []
        for item in items:
            previous = old.get(item["id"])
            if previous is None:
                if key not in ("viewpoints",):
                    item["guid"] = new_guid()
                if key == "reserves":
                    item["created"] = date
                merged.append(item)
                continue
            before = previous.get("status")
            previous.update(item)
            if key != "reserves" and before and before != item.get("status"):
                log.append({"date": date, "element": item["id"], "from": before,
                            "to": item["status"], "by": author})
            merged.append(previous)
        doc[key] = merged
    return doc


def validate(doc):
    """Problems of a model, as French messages; empty when it is sound."""
    problems = []
    if doc.get("format") != FORMAT:
        problems.append('format doit valoir "%s"' % FORMAT)
    levels = {lv["id"]: lv for lv in doc.get("levels", [])}
    materials = {m["id"]: m for m in doc.get("materials", [])}
    types = {t["id"]: t for t in doc.get("wall_types", [])}
    walls = {w["id"]: w for w in doc.get("walls", [])}
    for m in materials.values():
        if m.get("code") not in MATERIAL_CODES:
            problems.append(f"matériau {m['id']} : code inconnu {m.get('code')}")
    for t in types.values():
        for layer in t["layers"]:
            if layer["material"] not in materials:
                problems.append(f"type {t['id']} : matériau inconnu {layer['material']}")
    ids = set()
    for key in ("walls", "openings", "slabs", "roofs", "columns", "beams", "rooms", "reserves"):
        for item in doc.get(key, []):
            if item["id"] in ids:
                problems.append(f"identifiant en double : {item['id']}")
            ids.add(item["id"])
            if "level" in item and item["level"] not in levels:
                problems.append(f"{item['id']} : niveau inconnu {item['level']}")
            if "status" in item and key != "reserves" and item["status"] not in STATUSES:
                problems.append(f"{item['id']} : statut inconnu {item['status']}")
            if "material" in item and item["material"] not in materials:
                problems.append(f"{item['id']} : matériau inconnu {item['material']}")
    for w in walls.values():
        if w["type"] not in types:
            problems.append(f"{w['id']} : type de mur inconnu {w['type']}")
        if w.get("reference") not in REFERENCES:
            problems.append(f"{w['id']} : ligne de référence inconnue")
        if len(w["points"]) < 2 or (w.get("closed") and len(w["points"]) < 3):
            problems.append(f"{w['id']} : pas assez de points")
        if w["height"] <= 0:
            problems.append(f"{w['id']} : hauteur nulle")
    by_segment = {}
    for o in doc.get("openings", []):
        wall = walls.get(o["wall"])
        if wall is None:
            problems.append(f"{o['id']} : mur hôte inconnu {o['wall']}")
            continue
        if o["kind"] not in OPENING_KINDS:
            problems.append(f"{o['id']} : genre inconnu {o['kind']}")
        if not 0 <= o["segment"] < segment_count(wall):
            problems.append(f"{o['id']} : segment {o['segment']} absent de {wall['id']}")
            continue
        length = segment_length(wall, o["segment"])
        if o["offset"] < 0 or o["offset"] + o["width"] > length + 1e-6:
            problems.append(f"{o['id']} : la baie sort du segment ({length:.3f} m)")
        top = wall.get("base_offset", 0) + wall["height"]
        if o.get("sill", 0) < 0 or o.get("sill", 0) + o["height"] > top + 1e-6:
            problems.append(f"{o['id']} : allège + hauteur dépasse le haut du mur ({top:.2f} m)")
        if o.get("sill", 0) + o["height"] <= wall.get("base_offset", 0):
            problems.append(f"{o['id']} : la baie est sous le mur")
        by_segment.setdefault((o["wall"], o["segment"]), []).append(o)
    for (wall_id, seg), items in by_segment.items():
        items = sorted(items, key=lambda o: o["offset"])
        for a, b in zip(items, items[1:]):
            if a["offset"] + a["width"] > b["offset"] + 1e-6:
                problems.append(f"{a['id']} et {b['id']} se chevauchent sur {wall_id}")
    for r in doc.get("roofs", []):
        if r["outline_from"] not in walls:
            problems.append(f"{r['id']} : mur de contour inconnu {r['outline_from']}")
        if r["kind"] not in ROOF_KINDS:
            problems.append(f"{r['id']} : genre de toiture inconnu {r['kind']}")
    for res in doc.get("reserves", []):
        if res["element"] not in ids:
            problems.append(f"{res['id']} : élément inconnu {res['element']}")
        if res.get("severity") not in SEVERITIES:
            problems.append(f"{res['id']} : gravité inconnue")
        if res.get("status") not in RESERVE_STATUSES:
            problems.append(f"{res['id']} : statut de réserve inconnu")
    return problems


def wall_thickness(doc, wall):
    types = {t["id"]: t for t in doc.get("wall_types", [])}
    return sum(layer["thickness"] for layer in types[wall["type"]]["layers"])


def room_area(room):
    """Net floor area of a room from its outline (shoelace formula)."""
    outline = room.get("outline") or []
    return abs(signed_area(outline)) if len(outline) >= 3 else 0.0


def lot_progress(doc):
    """Progress of each lot: [(code, name, done, total)], weighted by count.

    An element counts as done when its status is done or checked.
    """
    lots = doc.get("progress", {}).get("lots", [])
    result = []
    for lot in lots:
        done = total = 0
        for key in ("walls", "openings", "slabs", "roofs", "columns", "beams"):
            for item in doc.get(key, []):
                if item.get("lot") == lot["code"]:
                    total += 1
                    done += item.get("status") in ("done", "checked")
        result.append((lot["code"], lot["name"], done, total))
    return result


def main(argv):
    """Command line, for the tests and the shell.

    python3 scripts/bim.py lines <model.bim.json>... <folder>
        writes the text form of each model in the folder;
    python3 scripts/bim.py check <model.bim.json>...
        validates each model and its JSON -> lines -> JSON round trip.
    """
    import copy
    import sys

    if len(argv) >= 3 and argv[0] == "lines":
        folder = Path(argv[-1])
        folder.mkdir(parents=True, exist_ok=True)
        for name in argv[1:-1]:
            stem = Path(name).name.replace(".bim.json", "")
            (folder / f"{stem}.lines").write_text(to_lines(load(name)), encoding="utf-8")
        return 0
    if len(argv) >= 2 and argv[0] == "check":
        failed = 0
        for name in argv[1:]:
            doc = load(name)
            problems = validate(doc)
            again = merge_lines(copy.deepcopy(doc), to_lines(doc))
            if again != doc:
                problems.append("aller-retour JSON -> lignes -> JSON avec perte")
            for problem in problems:
                print(f"{name}: {problem}")
            if not problems:
                print(f"{name}: ok")
            failed += bool(problems)
        return 1 if failed else 0
    print(main.__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    import sys

    raise SystemExit(main(sys.argv[1:]))
