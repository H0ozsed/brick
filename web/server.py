#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Ethaniel
"""Brick Explorer: petit serveur communautaire pour partager des constructions.

Bibliotheque standard Python 3 uniquement. Lancement :
    python3 web/server.py [--port 8787] [--host 0.0.0.0]
"""

import argparse
import json
import mimetypes
import os
import re
import secrets
import sys
import tempfile
import threading
from collections import Counter
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit

ROOT = os.path.dirname(os.path.abspath(__file__))
STATIC_DIR = os.path.join(ROOT, "static")
DATA_DIR = os.path.join(ROOT, "data")

FORMAT = "brick-build/1"
# part -> (largeur x, profondeur z, hauteur en plaques), avant rotation.
PART_SIZES = {
    "1x1": (1, 1, 3), "1x2": (1, 2, 3), "1x4": (1, 4, 3),
    "2x2": (2, 2, 3), "2x4": (2, 4, 3), "plate2x4": (2, 4, 1),
    "slope2x2": (2, 2, 3), "round1x1": (1, 1, 3), "tile2x2": (2, 2, 1),
}
PARTS = set(PART_SIZES)
ROTS = {0, 90, 180, 270}
MAX_BRICKS = 5000
MAX_BODY = 2 * 1024 * 1024
MAX_NAME = 60
MAX_AUTHOR = 40
MAX_SCORE_NAME = 30
MAX_SCORES = 20
MIN_SECONDS = 1
MAX_SECONDS = 36000

ID_RE = re.compile(r"^[0-9a-f]{8}$")
COLOR_RE = re.compile(r"^#[0-9a-fA-F]{6}$")

_write_lock = threading.Lock()
# Serialise les lectures-modifications-ecritures d'un fichier (likes, scores).
_update_lock = threading.Lock()


def now_iso(delta_minutes=0):
    t = datetime.now(timezone.utc) - timedelta(minutes=delta_minutes)
    return t.strftime("%Y-%m-%dT%H:%M:%SZ")


# --------------------------------------------------------------------------
# Stockage
# --------------------------------------------------------------------------

def build_path(build_id):
    return os.path.join(DATA_DIR, build_id + ".json")


def save_build(build_id, build):
    os.makedirs(DATA_DIR, exist_ok=True)
    fd, tmp = tempfile.mkstemp(dir=DATA_DIR, prefix=".tmp-", suffix=".json")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump(build, f, ensure_ascii=False, separators=(",", ":"))
        os.replace(tmp, build_path(build_id))
    except BaseException:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise


def load_build(build_id):
    if not ID_RE.match(build_id):
        return None
    try:
        with open(build_path(build_id), encoding="utf-8") as f:
            build = json.load(f)
    except (OSError, ValueError):
        return None
    build["id"] = build_id
    return build


def new_id():
    with _write_lock:
        while True:
            build_id = secrets.token_hex(4)
            if not os.path.exists(build_path(build_id)):
                return build_id


def summary(build_id, build):
    bricks = build.get("bricks", [])
    counts = Counter(b.get("color", "").lower() for b in bricks)
    colors = [c for c, _ in counts.most_common(5) if c]
    return {
        "id": build_id,
        "name": build.get("name", ""),
        "author": build.get("author", "Anonyme"),
        "created": build.get("created", ""),
        "brick_count": len(bricks),
        "colors": colors,
        "likes": likes_of(build),
        "best_seconds": best_seconds(build),
    }


# --------------------------------------------------------------------------
# Likes et scores du defi chrono
# --------------------------------------------------------------------------

def likes_of(build):
    n = build.get("likes", 0)
    return n if _is_int(n) and n >= 0 else 0


def _score_key(sc):
    return (sc["seconds"], str(sc.get("date", "")))


def scores_of(build):
    """Scores valides d'une construction, du meilleur au moins bon."""
    scores = build.get("scores")
    if not isinstance(scores, list):
        return []
    ok = [sc for sc in scores if isinstance(sc, dict)
          and isinstance(sc.get("seconds"), (int, float))
          and not isinstance(sc.get("seconds"), bool)]
    return sorted(ok, key=_score_key)


def best_seconds(build):
    scores = scores_of(build)
    return scores[0]["seconds"] if scores else None


def add_like(build_id):
    """Ajoute un like. Retourne le nouveau total, ou None si introuvable."""
    with _update_lock:
        build = load_build(build_id)
        if build is None:
            return None
        build.pop("id", None)
        build["likes"] = likes_of(build) + 1
        save_build(build_id, build)
        return build["likes"]


def validate_score(data):
    if not isinstance(data, dict):
        raise Invalid("le corps doit etre un objet JSON")
    name = data.get("name")
    if name is None:
        name = ""
    if not isinstance(name, str):
        raise Invalid("name doit etre une chaine")
    name = " ".join(name.split()) or "Anonyme"
    if len(name) > MAX_SCORE_NAME:
        raise Invalid("name depasse %d caracteres" % MAX_SCORE_NAME)
    seconds = data.get("seconds")
    if (isinstance(seconds, bool) or not isinstance(seconds, (int, float))
            or seconds != seconds or not MIN_SECONDS <= seconds <= MAX_SECONDS):
        raise Invalid("seconds doit etre un nombre entre %d et %d"
                      % (MIN_SECONDS, MAX_SECONDS))
    return {"name": name, "seconds": round(float(seconds), 2), "date": now_iso()}


def add_score(build_id, score):
    """Enregistre un score. Retourne le rang (1 = meilleur), ou None."""
    with _update_lock:
        build = load_build(build_id)
        if build is None:
            return None
        build.pop("id", None)
        scores = scores_of(build)
        rank = 1 + sum(1 for sc in scores if sc["seconds"] <= score["seconds"])
        scores.append(score)
        scores.sort(key=_score_key)
        build["scores"] = scores[:MAX_SCORES]
        save_build(build_id, build)
        return rank


def public_scores(build):
    return [{"name": str(sc.get("name", "Anonyme")), "seconds": sc["seconds"],
             "date": str(sc.get("date", ""))} for sc in scores_of(build)]


def list_builds():
    items = []
    try:
        names = os.listdir(DATA_DIR)
    except OSError:
        return items
    for name in names:
        if not name.endswith(".json") or name.startswith("."):
            continue
        build_id = name[:-5]
        build = load_build(build_id)
        if build is not None:
            items.append(summary(build_id, build))
    items.sort(key=lambda s: s["created"], reverse=True)
    return items


# --------------------------------------------------------------------------
# Validation
# --------------------------------------------------------------------------

class Invalid(Exception):
    pass


def _is_int(v):
    return isinstance(v, int) and not isinstance(v, bool)


def validate(data):
    """Retourne une construction normalisee ou leve Invalid."""
    if not isinstance(data, dict):
        raise Invalid("le corps doit etre un objet JSON")
    if data.get("format") != FORMAT:
        raise Invalid('format doit valoir "%s"' % FORMAT)

    name = data.get("name", "")
    if not isinstance(name, str):
        raise Invalid("name doit etre une chaine")
    name = name.strip() or "Sans titre"
    if len(name) > MAX_NAME:
        raise Invalid("name depasse %d caracteres" % MAX_NAME)

    author = data.get("author", "")
    if author is None:
        author = ""
    if not isinstance(author, str):
        raise Invalid("author doit etre une chaine")
    author = author.strip() or "Anonyme"
    if len(author) > MAX_AUTHOR:
        raise Invalid("author depasse %d caracteres" % MAX_AUTHOR)

    bricks = data.get("bricks")
    if not isinstance(bricks, list) or not bricks:
        raise Invalid("bricks doit etre une liste non vide")
    if len(bricks) > MAX_BRICKS:
        raise Invalid("trop de briques (max %d)" % MAX_BRICKS)

    clean = []
    for i, b in enumerate(bricks):
        where = "brique %d : " % (i + 1)
        if not isinstance(b, dict):
            raise Invalid(where + "objet attendu")
        if b.get("part") not in PARTS:
            raise Invalid(where + "part inconnue (%s)" % ", ".join(sorted(PARTS)))
        for k in ("x", "y", "z"):
            if not _is_int(b.get(k)):
                raise Invalid(where + "%s doit etre un entier" % k)
        if not _is_int(b.get("rot")) or b["rot"] not in ROTS:
            raise Invalid(where + "rot doit valoir 0, 90, 180 ou 270")
        color = b.get("color")
        if not isinstance(color, str) or not COLOR_RE.match(color):
            raise Invalid(where + 'color doit etre au format "#rrggbb"')
        brick = {"part": b["part"], "x": b["x"], "y": b["y"], "z": b["z"],
                 "rot": b["rot"], "color": color.lower()}
        # A badly fitted brick: the application lets it fall.
        if b.get("loose") is True:
            brick["loose"] = True
        clean.append(brick)

    created = data.get("created")
    if not isinstance(created, str) or not created or len(created) > 40:
        created = now_iso()

    return {"format": FORMAT, "name": name, "author": author,
            "created": created, "bricks": clean}


# --------------------------------------------------------------------------
# Exemples
# --------------------------------------------------------------------------

def _b(part, x, y, z, rot, color):
    return {"part": part, "x": x, "y": y, "z": z, "rot": rot, "color": color}


def seed_house():
    bricks = []
    green, wall, white, roof, blue = "#4b9f4a", "#f2cd37", "#f4f4f4", "#c91a09", "#5a93db"
    # Socle 8x6 en plaques
    for x in (0, 4):
        for z in (0, 2, 4):
            bricks.append(_b("plate2x4", x, 0, z, 90, green))
    # Murs : 3 rangees de briques 1x4 sur le pourtour
    for row in range(3):
        y = 1 + row * 3
        c = wall if row != 1 else white
        for x in (0, 4):
            bricks.append(_b("1x4", x, y, 0, 90, c))
            bricks.append(_b("1x4", x, y, 5, 90, c))
        bricks.append(_b("1x4", 0, y, 1, 0, c))
        bricks.append(_b("1x4", 7, y, 1, 0, c))
    # Toit : deux couches de plaques
    for x in (0, 4):
        for z in (0, 2, 4):
            bricks.append(_b("plate2x4", x, 10, z, 90, roof))
    for x in (1, 3):
        bricks.append(_b("2x4", x, 11, 1, 0, roof))
    bricks.append(_b("2x2", 5, 11, 2, 0, roof))
    bricks.append(_b("1x1", 6, 14, 3, 0, "#6d6e5c"))
    # Lucarnes bleues sur le toit
    bricks.append(_b("1x2", 2, 11, 0, 90, blue))
    bricks.append(_b("1x2", 4, 11, 5, 90, blue))
    return bricks


def seed_tower():
    bricks = []
    for x in (0, 2):
        bricks.append(_b("plate2x4", x, 0, 0, 0, "#6d6e5c"))
    palette = ["#0055bf", "#f4f4f4", "#0055bf", "#f2cd37", "#0055bf", "#f4f4f4",
               "#0055bf", "#f2cd37", "#0055bf", "#f4f4f4"]
    for i, c in enumerate(palette):
        bricks.append(_b("2x2", 1, 1 + i * 3, 1, 0, c))
    bricks.append(_b("1x1", 1, 31, 1, 0, "#c91a09"))
    bricks.append(_b("1x1", 2, 31, 2, 0, "#c91a09"))
    bricks.append(_b("1x1", 1, 34, 1, 0, "#f2cd37"))
    return bricks


def seed_car():
    bricks = []
    black, red, glass, grey = "#1b2a34", "#c91a09", "#9fc3e9", "#a0a5a9"
    # Roues
    for x in (-1, 2):
        for z in (1, 6):
            bricks.append(_b("1x1", x, 0, z, 0, black))
    # Chassis
    bricks.append(_b("plate2x4", 0, 3, 0, 0, grey))
    bricks.append(_b("plate2x4", 0, 3, 4, 0, grey))
    # Carrosserie
    bricks.append(_b("2x4", 0, 4, 0, 0, red))
    bricks.append(_b("2x4", 0, 4, 4, 0, red))
    # Habitacle
    bricks.append(_b("1x2", 0, 7, 3, 90, glass))
    bricks.append(_b("2x2", 0, 7, 4, 0, red))
    bricks.append(_b("1x2", 0, 10, 4, 90, red))
    # Phares
    bricks.append(_b("1x1", 0, 7, 0, 0, "#f2cd37"))
    bricks.append(_b("1x1", 1, 7, 0, 0, "#f2cd37"))
    return bricks


def seed_chalet():
    bricks = []
    grass, wood, door, roof, ridge, glass = (
        "#4b9f4a", "#a0522d", "#5c3317", "#c91a09", "#720e0f", "#9fc3e9")
    # Socle 4x4
    for x in (0, 2):
        bricks.append(_b("plate2x4", x, 0, 0, 0, grass))
    # Murs sur deux rangees, porte et fenetre en facade
    for row, y in enumerate((1, 4)):
        bricks.append(_b("1x4", 0, y, 0, 0, wood))
        bricks.append(_b("1x4", 3, y, 0, 0, wood))
        bricks.append(_b("1x2", 1, y, 0, 90, door if row == 0 else glass))
        bricks.append(_b("1x2", 1, y, 3, 90, wood))
    # Toit a deux pentes : le cote bas vers -x (270) et vers +x (90)
    for z in (0, 2):
        bricks.append(_b("slope2x2", 0, 7, z, 270, roof))
        bricks.append(_b("slope2x2", 2, 7, z, 90, roof))
    # Faitage lisse
    bricks.append(_b("tile2x2", 1, 10, 0, 0, ridge))
    bricks.append(_b("tile2x2", 1, 10, 2, 0, ridge))
    return bricks


def seed_rocket():
    bricks = []
    pad, white, red, orange, flame = "#6d6e5c", "#f4f4f4", "#c91a09", "#fe8a18", "#f2cd37"
    # Pas de tir 4x4
    for x in (0, 2):
        bricks.append(_b("plate2x4", x, 0, 0, 0, pad))
    # Corps
    for i in range(5):
        bricks.append(_b("2x2", 1, 1 + i * 3, 1, 0, white if i % 2 == 0 else red))
    # Propulseurs ronds autour du corps
    for x, z in ((0, 1), (3, 2), (2, 0), (1, 3)):
        bricks.append(_b("round1x1", x, 1, z, 0, flame))
        bricks.append(_b("round1x1", x, 4, z, 0, orange))
    # Coiffe
    for x, z in ((1, 1), (2, 1), (1, 2), (2, 2)):
        bricks.append(_b("round1x1", x, 16, z, 0, red))
    bricks.append(_b("round1x1", 1, 19, 1, 0, white))
    return bricks


def seed_garden():
    bricks = []
    grass, path, water, trunk, leaf, stem = (
        "#4b9f4a", "#e4cd9e", "#5a93db", "#5c3317", "#237841", "#237841")
    # Pelouse 8x8
    for x in (0, 2, 4, 6):
        for z in (0, 4):
            bricks.append(_b("plate2x4", x, 0, z, 0, grass))
    # Allee de dalles lisses
    for z in (0, 2, 4, 6):
        bricks.append(_b("tile2x2", 3, 1, z, 0, path))
    # Bassin
    bricks.append(_b("tile2x2", 0, 1, 3, 0, water))
    # Fleurs : une tige ronde et une fleur ronde
    for (x, z), petal in (((0, 1), "#e85b9b"), ((1, 6), "#f2cd37"),
                          ((6, 1), "#c91a09"), ((7, 7), "#a83d9a")):
        bricks.append(_b("round1x1", x, 1, z, 0, stem))
        bricks.append(_b("round1x1", x, 4, z, 0, petal))
    # Arbre
    bricks.append(_b("1x1", 6, 1, 5, 0, trunk))
    bricks.append(_b("1x1", 6, 4, 5, 0, trunk))
    bricks.append(_b("2x2", 5, 7, 4, 0, leaf))
    bricks.append(_b("slope2x2", 5, 10, 4, 0, leaf))
    return bricks


def _count_builds():
    try:
        return [n for n in os.listdir(DATA_DIR)
                if n.endswith(".json") and not n.startswith(".")]
    except OSError:
        return []


def seed():
    """Ajoute des exemples : les 3 classiques si le dossier est vide, puis
    3 exemples avec les nouvelles pieces s'il y a moins de 6 constructions."""
    os.makedirs(DATA_DIR, exist_ok=True)
    added = 0
    if not _count_builds():
        for name, author, bricks, age in [
                ("Petite maison", "Ethaniel", seed_house(), 30),
                ("Tour", "Camille", seed_tower(), 20),
                ("Voiture", "Nour", seed_car(), 10)]:
            build = {"format": FORMAT, "name": name, "author": author,
                     "created": now_iso(age), "bricks": bricks}
            save_build(new_id(), validate(build))
            added += 1
    if len(_count_builds()) < 6:
        names = {b["name"] for b in list_builds()}
        for name, author, bricks, age in [
                ("Chalet", "Lina", seed_chalet(), 8),
                ("Fusée", "Sacha", seed_rocket(), 6),
                ("Jardin", "Malo", seed_garden(), 4)]:
            if name in names:
                continue
            build = {"format": FORMAT, "name": name, "author": author,
                     "created": now_iso(age), "bricks": bricks}
            save_build(new_id(), validate(build))
            added += 1
    if added:
        print("Brick Explorer : %d constructions d'exemple ajoutees dans %s"
              % (added, DATA_DIR))


# --------------------------------------------------------------------------
# HTTP
# --------------------------------------------------------------------------

class Handler(BaseHTTPRequestHandler):
    server_version = "BrickExplorer/1.0"

    def log_message(self, fmt, *args):
        sys.stderr.write("[%s] %s\n" % (self.log_date_time_string(), fmt % args))

    # -- reponses --
    def _cors(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")

    def send_json(self, status, obj):
        body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self._cors()
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def send_file(self, path):
        try:
            with open(path, "rb") as f:
                body = f.read()
        except OSError:
            return self.send_text(404, "Introuvable")
        ctype = mimetypes.guess_type(path)[0] or "application/octet-stream"
        if ctype.startswith("text/") or ctype in ("application/javascript",):
            ctype += "; charset=utf-8"
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-cache")
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def send_text(self, status, text):
        body = text.encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    # -- routes --
    def do_OPTIONS(self):
        self.send_response(204)
        self._cors()
        self.send_header("Content-Length", "0")
        self.end_headers()

    def do_HEAD(self):
        self.do_GET()

    def do_GET(self):
        path = urlsplit(self.path).path
        if path == "/api/builds" or path == "/api/builds/":
            return self.send_json(200, {"builds": list_builds()})
        if path.startswith("/api/builds/"):
            parts = path[len("/api/builds/"):].strip("/").split("/")
            if len(parts) == 2 and parts[1] == "scores":
                build = load_build(parts[0])
                if build is None:
                    return self.send_json(404, {"error": "construction introuvable"})
                return self.send_json(200, {"scores": public_scores(build)})
            if len(parts) != 1:
                return self.send_json(404, {"error": "route inconnue"})
            build = load_build(parts[0])
            if build is None:
                return self.send_json(404, {"error": "construction introuvable"})
            build["likes"] = likes_of(build)
            build["best_seconds"] = best_seconds(build)
            build.pop("scores", None)
            return self.send_json(200, build)
        if path.startswith("/api/"):
            return self.send_json(404, {"error": "route inconnue"})
        if path in ("/", "/index.html"):
            return self.send_file(os.path.join(STATIC_DIR, "index.html"))
        if path.startswith("/build/"):
            build_id = path[len("/build/"):].strip("/")
            if not ID_RE.match(build_id):
                return self.send_text(404, "Construction introuvable")
            return self.send_file(os.path.join(STATIC_DIR, "build.html"))
        if path.startswith("/static/"):
            rel = path[len("/static/"):]
            full = os.path.realpath(os.path.join(STATIC_DIR, rel))
            if not full.startswith(os.path.realpath(STATIC_DIR) + os.sep):
                return self.send_text(404, "Introuvable")
            return self.send_file(full)
        return self.send_text(404, "Introuvable")

    def do_POST(self):
        path = urlsplit(self.path).path
        if path.startswith("/api/builds/") and path.strip("/") != "api/builds":
            return self.post_sub(path)
        if path not in ("/api/builds", "/api/builds/"):
            return self.send_json(404, {"error": "route inconnue"})
        data = self.read_json()
        if data is None:
            return
        try:
            build = validate(data)
        except Invalid as e:
            return self.send_json(400, {"error": str(e)})
        build_id = new_id()
        save_build(build_id, build)
        return self.send_json(201, {"id": build_id, "url": "/build/" + build_id})

    def post_sub(self, path):
        parts = path[len("/api/builds/"):].strip("/").split("/")
        if len(parts) != 2 or parts[1] not in ("like", "scores"):
            return self.send_json(404, {"error": "route inconnue"})
        build_id, action = parts
        if not ID_RE.match(build_id) or not os.path.exists(build_path(build_id)):
            return self.send_json(404, {"error": "construction introuvable"})
        if action == "like":
            # Le corps eventuel est ignore, mais on le consomme.
            try:
                length = int(self.headers.get("Content-Length", "0") or "0")
            except ValueError:
                length = 0
            if 0 < length <= MAX_BODY:
                self.rfile.read(length)
            likes = add_like(build_id)
            if likes is None:
                return self.send_json(404, {"error": "construction introuvable"})
            return self.send_json(200, {"likes": likes})
        data = self.read_json(max_body=4096)
        if data is None:
            return
        try:
            score = validate_score(data)
        except Invalid as e:
            return self.send_json(400, {"error": str(e)})
        rank = add_score(build_id, score)
        if rank is None:
            return self.send_json(404, {"error": "construction introuvable"})
        return self.send_json(201, {"rank": rank})

    def read_json(self, max_body=MAX_BODY):
        """Lit le corps JSON. En cas d'erreur, repond et retourne None.
        Un corps JSON qui n'est pas un objet est refuse ici."""
        try:
            length = int(self.headers.get("Content-Length", ""))
        except ValueError:
            self.send_json(411, {"error": "Content-Length requis"})
            return None
        if length < 0 or length > max_body:
            self.send_json(413, {"error": "corps trop gros (max %d octets)" % max_body})
            return None
        raw = self.rfile.read(length)
        try:
            data = json.loads(raw.decode("utf-8"))
        except (UnicodeDecodeError, ValueError):
            self.send_json(400, {"error": "JSON invalide"})
            return None
        if not isinstance(data, dict):
            self.send_json(400, {"error": "le corps doit etre un objet JSON"})
            return None
        return data


def main():
    global DATA_DIR
    parser = argparse.ArgumentParser(description="Brick Explorer, site communautaire")
    parser.add_argument("--host", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8787)
    parser.add_argument("--data", default=DATA_DIR,
                        help="dossier des constructions (defaut : web/data)")
    args = parser.parse_args()


    DATA_DIR = os.path.abspath(args.data)

    mimetypes.add_type("text/javascript", ".js")
    mimetypes.add_type("text/css", ".css")
    seed()
    httpd = ThreadingHTTPServer((args.host, args.port), Handler)
    httpd.daemon_threads = True
    print("Brick Explorer sur http://%s:%d/" % (args.host, args.port))
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        httpd.server_close()


if __name__ == "__main__":
    main()
