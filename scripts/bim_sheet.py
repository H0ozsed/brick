"""The architect's floor plan of a kaskad-bim/1 model, as an SVG sheet.

The same JSON model as the 3D view: walls cut at 1.20 m with their layers
(load-bearing core hatched), doors with their leaf and swing arc on the
side they really open, windows in three lines, columns, beams above the
cut in dashes, rooms with their net area, overall and chained dimensions,
numbered reserves, north arrow and the architect's title block.

    import bim, bim_sheet
    svg = bim_sheet.render(bim.load("maison.bim.json"), level="RDC")

Used by tools/archiplan.py (sheets next to the models) and by
scripts/site_report.py (the plan of the site report). Standard library only.
"""

import html
import math

import bim

CUT = 1.20          # height of the cutting plane, metres
BASALTE = "#1c2a2e"
SAFRAN = "#e4982b"
LAGON = "#4fb0aa"
PAPIER = "#fdfcf9"
SABLE = "#f5efe4"
TERRE = "#b5482f"
CORE_LOOKS = ("concrete", "block", "brick", "wood", "steel")


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1])


def _add(a, b, k=1.0):
    return (a[0] + b[0] * k, a[1] + b[1] * k)


def _norm(v):
    n = math.hypot(v[0], v[1]) or 1.0
    return (v[0] / n, v[1] / n)


def _left(u):
    return (-u[1], u[0])


def _intersect(p, d, q, e):
    """Intersection of the lines p + t d and q + s e (q if parallel)."""
    den = d[0] * e[1] - d[1] * e[0]
    if abs(den) < 1e-9:
        return q
    t = ((q[0] - p[0]) * e[1] - (q[1] - p[1]) * e[0]) / den
    return (p[0] + d[0] * t, p[1] + d[1] * t)


def face_offsets(wall, thickness):
    """Offsets of the left and right faces from the reference line, along
    the left normal of each segment (the convention of src/bim/Geometry)."""
    e = -1.0 if wall.get("closed") else 1.0   # side of the exterior face
    ref = wall.get("reference", "axis")
    fe = 0.0 if ref == "exterior" else e * thickness / 2 if ref == "axis" else e * thickness
    fi = fe - e * thickness
    return max(fe, fi), min(fe, fi)


def wall_corners(wall, thickness):
    """Per segment: (start-left, start-right, end-left, end-right) points of
    the faces, with mitred joints."""
    pts = [tuple(p) for p in wall["points"]]
    closed = wall.get("closed")
    n = len(pts)
    count = n if closed else n - 1
    dl, dr = face_offsets(wall, thickness)
    segs = []
    for i in range(count):
        a, b = pts[i], pts[(i + 1) % n]
        u = _norm(_sub(b, a))
        segs.append((a, b, u, _left(u)))

    def joint(i, d, at_start):
        a, b, u, nrm = segs[i]
        base = _add(a if at_start else b, nrm, d)
        j = (i - 1) if at_start else (i + 1)
        if not closed and (j < 0 or j >= count):
            return base
        j %= count
        a2, b2, u2, n2 = segs[j]
        return _intersect(base, u, _add(a2, n2, d), u2)

    return [(joint(i, dl, True), joint(i, dr, True), joint(i, dl, False),
             joint(i, dr, False), segs[i]) for i in range(count)]


class Sheet:
    def __init__(self, doc, level):
        self.doc = doc
        self.level = level
        self.types = {t["id"]: t for t in doc.get("wall_types", [])}
        self.mats = {m["id"]: m for m in doc.get("materials", [])}
        walls = [w for w in doc.get("walls", []) if w["level"] == level]
        xs = [p[0] for w in walls for p in w["points"]] or [0, 10]
        ys = [p[1] for w in walls for p in w["points"]] or [0, 10]
        self.x0, self.x1 = min(xs), max(xs)
        self.y0, self.y1 = min(ys), max(ys)
        span = max(self.x1 - self.x0, (self.y1 - self.y0) * 1.25, 1.0)
        self.k = min(860.0 / span, 70.0)     # pixels per metre
        self.ox, self.oy = 110.0, 90.0
        self.width = self.ox * 2 + (self.x1 - self.x0) * self.k + 320
        self.height = max(self.oy * 2 + (self.y1 - self.y0) * self.k + 60, 760)
        self.out = []

    def p(self, x, y):
        return (self.ox + (x - self.x0) * self.k, self.oy + (self.y1 - y) * self.k)

    def poly(self, points, **attrs):
        pts = " ".join("%.1f,%.1f" % self.p(*q) for q in points)
        extra = " ".join(f'{k.replace("_", "-")}="{v}"' for k, v in attrs.items())
        self.out.append(f'<polygon points="{pts}" {extra}/>')

    def line(self, a, b, **attrs):
        (x1, y1), (x2, y2) = self.p(*a), self.p(*b)
        extra = " ".join(f'{k.replace("_", "-")}="{v}"' for k, v in attrs.items())
        self.out.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" {extra}/>')

    def text(self, at, content, size=13, anchor="middle", weight="normal", fill=BASALTE,
             rotate=0):
        x, y = self.p(*at)
        rot = f' transform="rotate({rotate} {x:.1f} {y:.1f})"' if rotate else ""
        self.out.append(f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" text-anchor="{anchor}" '
                        f'font-weight="{weight}" fill="{fill}"{rot}>{html.escape(content)}</text>')

    # -- elements --------------------------------------------------------

    def slabs(self):
        for s in self.doc.get("slabs", []):
            if s["level"] == self.level and s.get("kind") in ("floor", "base"):
                self.poly(s["outline"], fill=SABLE, stroke="none")

    def walls(self):
        openings = self.doc.get("openings", [])
        for w in self.doc.get("walls", []):
            if w["level"] != self.level:
                continue
            wtype = self.types[w["type"]]
            thick = sum(layer["thickness"] for layer in wtype["layers"])
            base = w.get("base_offset", 0.0)
            cut = base < CUT < base + w["height"]
            if base + w["height"] <= 0.0:
                continue                      # footings: below the floor
            core = next((layer for layer in wtype["layers"] if layer.get("core")),
                        wtype["layers"][0])
            look = self.mats.get(core["material"], {}).get("code", "plain")
            if not cut:
                fill, stroke, width = "none", BASALTE, 0.8
            elif thick < 0.1:
                fill, stroke, width = BASALTE, BASALTE, 0.8
            elif look in CORE_LOOKS:
                fill, stroke, width = "url(#hatch)", BASALTE, 1.6
            else:
                fill, stroke, width = "#cfd6d8", BASALTE, 1.4
            for i, (sl, sr, el, er, (a, b, u, nrm)) in enumerate(wall_corners(w, thick)):
                length = math.hypot(b[0] - a[0], b[1] - a[1])
                cuts = sorted((o for o in openings if o["wall"] == w["id"] and o["segment"] == i),
                              key=lambda o: o["offset"])
                dl, dr = face_offsets(w, thick)
                start_l, start_r = sl, sr
                for o in cuts:
                    crosses = o.get("sill", 0) < CUT < o.get("sill", 0) + o["height"] and cut
                    s0, s1 = o["offset"], o["offset"] + o["width"]
                    pl0, pr0 = _add(_add(a, u, s0), nrm, dl), _add(_add(a, u, s0), nrm, dr)
                    pl1, pr1 = _add(_add(a, u, s1), nrm, dl), _add(_add(a, u, s1), nrm, dr)
                    if crosses:
                        self.poly([start_l, pl0, pr0, start_r], fill=fill, stroke=stroke,
                                  stroke_width=width)
                        start_l, start_r = pl1, pr1
                    self.opening(o, a, u, nrm, dl, dr, crosses)
                self.poly([start_l, el, er, start_r], fill=fill, stroke=stroke,
                          stroke_width=width)
                del length

    def opening(self, o, a, u, nrm, dl, dr, crosses):
        s0, s1 = o["offset"], o["offset"] + o["width"]
        mid = (dl + dr) / 2
        if not crosses:
            # Above or below the cut: drawn in dashes.
            for d in (dl, dr):
                self.line(_add(_add(a, u, s0), nrm, d), _add(_add(a, u, s1), nrm, d),
                          stroke=BASALTE, stroke_width=0.7, stroke_dasharray="4 3")
            return
        kind = o["kind"]
        if kind in ("window", "french_window", "sliding"):
            for d in (dl, dr):
                self.line(_add(_add(a, u, s0), nrm, d), _add(_add(a, u, s1), nrm, d),
                          stroke=BASALTE, stroke_width=0.9)
            if kind == "sliding":
                h = o["width"] / 2
                for k, d in ((0, mid + 0.03), (1, mid - 0.03)):
                    self.line(_add(_add(a, u, s0 + k * h * 0.9), nrm, d),
                              _add(_add(a, u, s0 + h * 1.1 + k * h * 0.9), nrm, d),
                              stroke=LAGON, stroke_width=2.2)
            else:
                self.line(_add(_add(a, u, s0), nrm, mid), _add(_add(a, u, s1), nrm, mid),
                          stroke=LAGON, stroke_width=2.0)
            for s in (s0, s1):
                self.line(_add(_add(a, u, s), nrm, dl), _add(_add(a, u, s), nrm, dr),
                          stroke=BASALTE, stroke_width=0.9)
            if kind == "french_window":
                self.door_leaf(o, a, u, nrm, dl, dr, leaves=2)
        elif kind == "door":
            self.door_leaf(o, a, u, nrm, dl, dr, leaves=1)
        elif kind == "garage":
            self.line(_add(_add(a, u, s0), nrm, mid), _add(_add(a, u, s1), nrm, mid),
                      stroke=SAFRAN, stroke_width=2.0, stroke_dasharray="9 4")
            centre = _add(_add(a, u, (s0 + s1) / 2), nrm, min(dl, dr) - 0.9)
            self.text(centre, "Porte sectionnelle %s m" % _fr(o["width"]), size=12, fill=BASALTE)
        else:   # void: a trémie
            for d in (dl, dr):
                self.line(_add(_add(a, u, s0), nrm, d), _add(_add(a, u, s1), nrm, d),
                          stroke=BASALTE, stroke_width=0.6, stroke_dasharray="2 3")

    def door_leaf(self, o, a, u, nrm, dl, dr, leaves):
        s0, s1 = o["offset"], o["offset"] + o["width"]
        side = 1.0 if o.get("swing", "left") == "left" else -1.0
        face = dl if side > 0 else dr
        hinges = [(s0, 1.0), (s1, -1.0)] if leaves == 2 else \
            [(s0, 1.0)] if o.get("hinge", "start") == "start" else [(s1, -1.0)]
        radius = o["width"] / leaves
        for s, towards in hinges:
            hinge = _add(_add(a, u, s), nrm, face)
            tip = _add(hinge, nrm, side * radius)
            closed = _add(hinge, u, towards * radius)
            self.line(hinge, tip, stroke=BASALTE, stroke_width=2.2)
            (hx, hy), (tx, ty), (cx, cy) = self.p(*hinge), self.p(*tip), self.p(*closed)
            r = radius * self.k
            cross = (tx - hx) * (cy - hy) - (ty - hy) * (cx - hx)
            sweep = 1 if cross > 0 else 0
            self.out.append(f'<path d="M {tx:.1f} {ty:.1f} A {r:.1f} {r:.1f} 0 0 {sweep} '
                            f'{cx:.1f} {cy:.1f}" fill="none" stroke="{BASALTE}" '
                            'stroke-width="0.9" stroke-dasharray="5 3" opacity="0.75"/>')

    def frame(self):
        for c in self.doc.get("columns", []):
            if c["level"] != self.level or c.get("base_offset", 0) + c["height"] <= 0:
                continue
            x, y = c["position"]
            hw, hd = c["width"] / 2, c["depth"] / 2
            look = self.mats.get(c["material"], {}).get("code")
            self.poly([(x - hw, y - hd), (x + hw, y - hd), (x + hw, y + hd), (x - hw, y + hd)],
                      fill=BASALTE if look != "wood" else "#b0814f", stroke=BASALTE,
                      stroke_width=1)
        for b in self.doc.get("beams", []):
            if b["level"] == self.level:
                self.line(b["a"], b["b"], stroke=BASALTE, stroke_width=1.0,
                          stroke_dasharray="10 4 2 4", opacity="0.6")

    def rooms(self):
        for r in self.doc.get("rooms", []):
            if r["level"] != self.level:
                continue
            x, y = r["seed"]
            self.text((x, y), r["name"], size=14, weight="bold")
            area = bim.room_area(r)
            if area:
                self.text((x, y - 0.45 * 30 / self.k), "%s m²" % _fr(area, 1), size=12,
                          fill="#55636a")

    def dimensions(self):
        k = self.k
        y = self.y0 - 1.1 * 40 / k
        self.dim((self.x0, y), (self.x1, y), _fr(self.x1 - self.x0, 2) + " m")
        x = self.x1 + 1.1 * 40 / k
        self.dim((x, self.y0), (x, self.y1), _fr(self.y1 - self.y0, 2) + " m", vertical=True)
        # Chained dimensions of the openings of the first segment of the
        # first closed wall: what the mason measures.
        ring = next((w for w in self.doc.get("walls", [])
                     if w["level"] == self.level and w.get("closed")
                     and w.get("reference") == "exterior"), None)
        if ring is None:
            return
        a = ring["points"][0]
        b = ring["points"][1]
        u = _norm(_sub(tuple(b), tuple(a)))
        marks = [0.0]
        for o in sorted((o for o in self.doc.get("openings", [])
                         if o["wall"] == ring["id"] and o["segment"] == 0),
                        key=lambda o: o["offset"]):
            marks += [o["offset"], o["offset"] + o["width"]]
        marks.append(math.hypot(b[0] - a[0], b[1] - a[1]))
        yy = self.y0 - 0.55 * 40 / k
        for s0, s1 in zip(marks, marks[1:]):
            if s1 - s0 < 0.05:
                continue
            p0 = _add(tuple(a), u, s0)
            p1 = _add(tuple(a), u, s1)
            self.dim((p0[0], yy), (p1[0], yy), _fr(s1 - s0, 2), small=True)

    def dim(self, a, b, label, vertical=False, small=False):
        self.line(a, b, stroke=BASALTE, stroke_width=0.8)
        for q in (a, b):
            x, y = self.p(*q)
            self.out.append(f'<line x1="{x - 4:.1f}" y1="{y + 4:.1f}" x2="{x + 4:.1f}" '
                            f'y2="{y - 4:.1f}" stroke="{BASALTE}" stroke-width="1.2"/>')
        mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        if vertical:
            x, y = self.p(*mid)
            self.out.append(f'<text x="{x + 14:.1f}" y="{y:.1f}" font-size="13" text-anchor="middle" '
                            f'transform="rotate(90 {x + 14:.1f} {y:.1f})" fill="{BASALTE}" '
                            'font-variant-numeric="tabular-nums">'
                            f'{html.escape(label)}</text>')
        else:
            x, y = self.p(*mid)
            self.out.append(f'<text x="{x:.1f}" y="{y - 5:.1f}" font-size="{10 if small else 13}" '
                            f'text-anchor="middle" fill="{BASALTE}" '
                            'font-variant-numeric="tabular-nums">'
                            f'{html.escape(label)}</text>')

    def reserves(self):
        levels = {lv["id"]: lv for lv in self.doc.get("levels", [])}
        elements = {}
        for key in ("walls", "openings", "slabs", "roofs", "columns", "beams"):
            for item in self.doc.get(key, []):
                elements[item["id"]] = item
        for number, r in enumerate(self.doc.get("reserves", []), 1):
            element = elements.get(r["element"], {})
            level = element.get("level")
            if level is None and "wall" in element:
                level = elements.get(element["wall"], {}).get("level")
            if level != self.level and level in levels:
                continue
            x, y = self.p(r["point"][0], r["point"][1])
            colour = TERRE if r.get("severity") in ("blocking", "major") else SAFRAN
            done = r.get("status") != "open"
            self.out.append(
                f'<circle cx="{x:.1f}" cy="{y:.1f}" r="11" fill="{PAPIER if done else colour}" '
                f'stroke="{colour}" stroke-width="2"/>'
                f'<text x="{x:.1f}" y="{y + 4.5:.1f}" font-size="12" font-weight="bold" '
                f'text-anchor="middle" fill="{colour if done else PAPIER}">{number}</text>')

    def cartouche(self):
        project = self.doc.get("project", {})
        level = next((lv for lv in self.doc.get("levels", []) if lv["id"] == self.level), {})
        x = self.width - 300
        # North arrow.
        nx, ny = x + 130, 90
        self.out.append(
            f'<circle cx="{nx}" cy="{ny}" r="30" fill="none" stroke="{BASALTE}"/>'
            f'<path d="M {nx} {ny - 26} L {nx - 9} {ny + 11} L {nx} {ny + 4} L {nx + 9} {ny + 11} Z" '
            f'fill="{BASALTE}"/><text x="{nx}" y="{ny - 36}" text-anchor="middle" '
            'font-size="15" font-weight="bold">N</text>')
        # Legend.
        ly = 170
        legend = [("url(#hatch)", "Mur porteur coupé (béton, parpaing)"),
                  ("#cfd6d8", "Bardage, doublage"),
                  (BASALTE, "Cloison, poteau"),
                  (PAPIER, "Élément sous la coupe (1,20 m)")]
        for i, (fill, label) in enumerate(legend):
            self.out.append(
                f'<rect x="{x}" y="{ly + i * 26}" width="26" height="14" fill="{fill}" '
                f'stroke="{BASALTE}"/><text x="{x + 36}" y="{ly + i * 26 + 12}" '
                f'font-size="12">{html.escape(label)}</text>')
        ly += len(legend) * 26 + 8
        self.out.append(
            f'<line x1="{x}" y1="{ly + 6}" x2="{x + 26}" y2="{ly + 6}" stroke="{LAGON}" '
            f'stroke-width="2.4"/><text x="{x + 36}" y="{ly + 11}" font-size="12">Vitrage</text>'
            f'<circle cx="{x + 13}" cy="{ly + 34}" r="9" fill="{TERRE}"/>'
            f'<text x="{x + 13}" y="{ly + 38}" font-size="10" fill="{PAPIER}" '
            'text-anchor="middle" font-weight="bold">1</text>'
            f'<text x="{x + 36}" y="{ly + 38}" font-size="12">Réserve numérotée</text>')
        # Title block.
        rows = [("Projet", project.get("name", "")), ("Client", project.get("client", "")),
                ("Adresse", project.get("address", "")),
                ("Niveau", level.get("name", self.level)),
                ("Coupe", "plan coupé à 1,20 m"), ("Date", project.get("created", "")[:10]),
                ("Indice", "A"), ("Bureau", "Kaskad, kaskad.re")]
        top = self.height - 40 - len(rows) * 24
        self.out.append(f'<rect x="{x - 12}" y="{top - 26}" width="292" '
                        f'height="{len(rows) * 24 + 40}" fill="{PAPIER}" stroke="{BASALTE}" '
                        'stroke-width="1.4"/>')
        for i, (key, value) in enumerate(rows):
            value = value if len(value) < 34 else value[:33] + "…"
            self.out.append(f'<text x="{x}" y="{top + i * 24}" font-size="11" '
                            f'fill="#6b7480">{key}</text><text x="{x + 66}" y="{top + i * 24}" '
                            f'font-size="12" font-weight="bold">{html.escape(value)}</text>')
        self.out.append(f'<rect x="{x - 12}" y="{top - 26}" width="6" '
                        f'height="{len(rows) * 24 + 40}" fill="{SAFRAN}"/>')

    def render(self, with_reserves=True):
        w, h = int(self.width), int(self.height)
        head = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" '
                f'height="{h}" font-family="Familjen Grotesk, Arial, sans-serif" '
                f'fill="{BASALTE}">',
                '<defs><pattern id="hatch" width="5" height="5" patternUnits="userSpaceOnUse" '
                'patternTransform="rotate(45)"><rect width="5" height="5" fill="#e8e4da"/>'
                f'<line x1="0" y1="0" x2="0" y2="5" stroke="{BASALTE}" stroke-width="1.5"/>'
                '</pattern></defs>',
                f'<rect width="{w}" height="{h}" fill="{PAPIER}"/>']
        # Grid of 1 m, stronger every 5 m.
        for i in range(int(self.x0) - 1, int(self.x1) + 2):
            self.line((i, self.y0 - 1), (i, self.y1 + 1), stroke="#d6efea",
                      stroke_width=1.0 if i % 5 == 0 else 0.5)
        for j in range(int(self.y0) - 1, int(self.y1) + 2):
            self.line((self.x0 - 1, j), (self.x1 + 1, j), stroke="#d6efea",
                      stroke_width=1.0 if j % 5 == 0 else 0.5)
        self.slabs()
        self.rooms()
        self.frame()
        self.walls()
        self.dimensions()
        if with_reserves:
            self.reserves()
        self.cartouche()
        return "\n".join(head + self.out + ["</svg>"]) + "\n"


def _fr(value, decimals=2):
    """A number the French way: 4,35."""
    return ("%.*f" % (decimals, value)).replace(".", ",")


def render(doc, level=None, with_reserves=True):
    """The SVG sheet of one level (the first one by default)."""
    if level is None:
        level = doc["levels"][0]["id"]
    return Sheet(doc, level).render(with_reserves)
