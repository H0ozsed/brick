"""Brick application script, run by the host through mais.

The host (platforms/desktop/main.cpp) owns the window, the engine, the frame
loop and the brick workshop (platforms/desktop/Workshop.cpp). This script
handles everything that touches files and the network:

- F1 saves the build as a `brick-build/1` JSON file in ~/Brick/builds,
- F2 publishes it to the Brick Explorer site (web/server.py),
- L loads the last saved build,
- `--rebuild <url or file>` and `--open <url or file>` fetch a shared build.

The workshop and this script talk through `host.brick` (BrickBridge in
src/scripting/Services.hpp): one brick per line, `part x y z rot rrggbb
loose`. Network calls run in a thread and their result is picked up by
`on_update`, so a slow server never freezes the window.

Settings from the environment:
- BRICK_SERVER: address of the site, http://127.0.0.1:8787 by default,
- BRICK_AUTHOR: name shown on the site, "Anonyme" by default,
- BRICK_NAME: name of the build, "Ma construction" by default.

Standard library only: the same script runs on a headset.
"""

import json
import os
import queue
import threading
import time
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

import bim
import host
import site_report

FORMAT = "brick-build/1"
SERVER = os.environ.get("BRICK_SERVER", "http://127.0.0.1:8787").rstrip("/")
BUILD_DIR = Path.home() / "Brick" / "builds"

_results = queue.Queue()
_last_rebuild = ""  # address of the build being rebuilt, for its scores
_site_name = "Chantier"  # name of the plan of the site mode
_site_sheet = ""  # its architect's floor plan, SVG, for the report


def lines_to_build(lines, name, author):
    """Turn the workshop's text lines into a brick-build/1 document."""
    bricks = []
    for line in lines.splitlines():
        fields = line.split()
        if len(fields) < 6:
            continue
        brick = {
            "part": fields[0],
            "x": int(fields[1]),
            "y": int(fields[2]),
            "z": int(fields[3]),
            "rot": int(fields[4]),
            "color": "#" + fields[5].lower(),
        }
        if len(fields) > 6 and fields[6] == "1":
            brick["loose"] = True
        bricks.append(brick)
    return {
        "format": FORMAT,
        "name": name,
        "author": author,
        "created": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "bricks": bricks,
    }


def build_to_lines(document):
    """Turn a brick-build/1 document into the workshop's text lines."""
    if document.get("format") != FORMAT:
        raise ValueError("ce fichier n'est pas une construction Brick")
    lines = []
    for brick in document.get("bricks", []):
        color = str(brick.get("color", "#c91a09")).lstrip("#")
        loose = 1 if brick.get("loose") else 0
        lines.append(
            f"{brick['part']} {int(brick['x'])} {int(brick['y'])} "
            f"{int(brick['z'])} {int(brick.get('rot', 0))} {color} {loose}"
        )
    return "\n".join(lines) + "\n"


MAX_BYTES = 2 * 1024 * 1024  # same limit as the site


def _fetch(source):
    """Read a build from a URL or a file path, at most MAX_BYTES."""
    if source.startswith(("http://", "https://")):
        with urllib.request.urlopen(source, timeout=10) as response:
            data = response.read(MAX_BYTES + 1)
    else:
        with open(Path(source).expanduser(), "rb") as handle:
            data = handle.read(MAX_BYTES + 1)
    if len(data) > MAX_BYTES:
        raise ValueError("fichier trop gros")
    return json.loads(data.decode("utf-8"))


def _publish(document):
    request = urllib.request.Request(
        SERVER + "/api/builds",
        data=json.dumps(document).encode("utf-8"),
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    with urllib.request.urlopen(request, timeout=10) as response:
        answer = json.loads(response.read().decode("utf-8"))
    return SERVER + answer.get("url", "/")


def _open_page(url):
    """Show a page of the site in the default browser (desktop only).

    BRICK_NO_BROWSER=1 turns it off, for automated runs (tools/shot.sh).
    """
    if os.environ.get("BRICK_NO_BROWSER") == "1":
        return
    try:
        import webbrowser

        webbrowser.open(url)
    except Exception:  # no browser on a headset: the message is enough
        pass


def _in_background(job):
    """Run `job` in a thread; its (message, incoming, guided) goes to the queue."""

    def run():
        try:
            _results.put(job())
        except Exception as error:  # reported in the window, never raised
            _results.put((f"Erreur : {error}", None, False))

    threading.Thread(target=run, daemon=True).start()


def _latest_save():
    files = sorted(BUILD_DIR.glob("*.brick.json"), key=lambda p: p.stat().st_mtime)
    return files[-1] if files else None


def _take_request(bridge):
    global _last_rebuild
    request, argument = bridge.request, bridge.argument
    bridge.request = ""
    if not request:
        return
    name = os.environ.get("BRICK_NAME", bridge.name)
    author = os.environ.get("BRICK_AUTHOR", bridge.author)

    if request == "save":
        document = lines_to_build(bridge.bricks, name, author)
        if not document["bricks"]:
            bridge.message = "Rien a sauvegarder : pose d'abord des briques"
            return
        BUILD_DIR.mkdir(parents=True, exist_ok=True)
        path = BUILD_DIR / f"{time.strftime('%Y%m%d-%H%M%S')}.brick.json"
        path.write_text(json.dumps(document, indent=1), encoding="utf-8")
        bridge.message = f"Sauvegarde : {path}"
    elif request == "publish":
        document = lines_to_build(bridge.bricks, name, author)
        if not document["bricks"]:
            bridge.message = "Rien a publier : pose d'abord des briques"
            return
        bridge.message = "Publication en cours..."

        def publish_and_show():
            url = _publish(document)
            _open_page(url)
            return (f"Publie sur {url}", None, False)

        _in_background(publish_and_show)
    elif request == "browse":
        _in_background(lambda: (_open_page(SERVER) or "Explorer ouvert", None, False))
    elif request == "load":
        latest = _latest_save()
        if latest is None:
            bridge.message = f"Aucune sauvegarde dans {BUILD_DIR}"
            return
        bridge.incoming = build_to_lines(_fetch(str(latest)))
        bridge.incoming_guided = False
    elif request == "score":
        # A rebuild from the site is finished: post the time to its board.
        if not _last_rebuild.startswith(("http://", "https://")):
            return
        seconds = round(float(argument), 1)
        url = _last_rebuild.rstrip("/") + "/scores"

        def post_score():
            request = urllib.request.Request(
                url,
                data=json.dumps({"name": author, "seconds": seconds}).encode("utf-8"),
                headers={"Content-Type": "application/json"},
                method="POST",
            )
            with urllib.request.urlopen(request, timeout=10) as response:
                rank = json.loads(response.read(4096).decode("utf-8")).get("rank")
            return (f"Score de {seconds} s envoye : {rank}e du classement", None, False)

        _in_background(post_score)
    elif request in ("rebuild", "open", "chantier"):
        guided = request == "rebuild"
        if guided:
            _last_rebuild = argument
        # A site plan reaches the workshop with "#chantier" on its first line.
        prefix = "#chantier\n" if request == "chantier" else ""
        bridge.message = "Telechargement de la construction..."

        def fetch_build():
            global _site_name, _site_sheet
            document = _fetch(argument)
            if prefix:
                _site_name = str(document.get("name", "Chantier"))[:60]
                # The architect's sheet beside the plan (tools/archiplan.py).
                sheet = Path(argument.replace(".brick.json", ".plan.svg")).expanduser()
                if sheet.is_file():
                    _site_sheet = sheet.read_text(encoding="utf-8")
                    _open_page(sheet.resolve().as_uri())
            return ("Plan recu : " + _site_name if prefix else "Construction recue",
                    prefix + build_to_lines(document), guided)

        _in_background(fetch_build)
    elif request == "briques":
        # Back to the brick interface: an empty build with a header line.
        bridge.incoming = "#briques\n"
        bridge.incoming_guided = False
    elif request == "report":
        # Site mode: the workshop sends a brick-site/1 document; the script
        # fills the names, files it as JSON and HTML, opens the page and
        # posts it to the site's dashboard.
        document = json.loads(argument)
        document["name"] = _site_name
        document["author"] = author
        document["created"] = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
        folder = Path.home() / "Brick" / "rapports"
        folder.mkdir(parents=True, exist_ok=True)
        stem = folder / f"chantier-{time.strftime('%Y%m%d-%H%M%S')}"
        stem.with_suffix(".json").write_text(json.dumps(document), encoding="utf-8")
        page = stem.with_suffix(".html")
        page.write_text(site_report.render(document, _site_sheet), encoding="utf-8")
        bridge.message = f"Rapport de chantier : {page}"

        def post_site():
            request = urllib.request.Request(
                SERVER + "/api/sites", data=json.dumps(document).encode("utf-8"),
                headers={"Content-Type": "application/json"}, method="POST")
            try:
                with urllib.request.urlopen(request, timeout=10) as response:
                    url = SERVER + json.loads(response.read(4096))["url"]
                _open_page(url)
                return (f"Rapport envoye au suivi de chantier : {url}", None, False)
            except Exception:
                # No site running: the local page is the report.
                _open_page(page.as_uri())
                return (f"Rapport de chantier : {page}", None, False)

        _in_background(post_site)


def _bim_model_path(argument):
    """The .bim.json of a request; an old .brick.json plan name such as
    plans/maison.brick.json maps to the model of the same project."""
    path = Path(argument).expanduser()
    if not path.is_file():
        # The host runs from its own directory: try the directory it was
        # started from, then the models copied next to the executable.
        for candidate in (Path(os.environ.get("PWD", ".")) / argument,
                          Path("bim") / path.name):
            if candidate.is_file():
                path = candidate
                break
    if path.name.endswith(".brick.json"):
        stem = path.name[: -len(".brick.json")]
        for folder in (Path("bim"), path.parent.parent / "bim", path.parent):
            candidate = folder / f"{stem}.bim.json"
            if candidate.is_file():
                return candidate
    return path


def _take_bim_request(bridge):
    """Brick Chantier: open a building model and hand it to the host."""
    request, argument = bridge.request, bridge.argument
    bridge.request = ""
    if request == "open":
        path = _bim_model_path(argument)
        doc = bim.load(path)
        problems = bim.validate(doc)
        bridge.incoming = bim.to_lines(doc)
        bridge.path = str(path.resolve())
        name = doc.get("project", {}).get("name", path.name)
        bridge.message = (f"{name} : {len(problems)} problème(s) dans la maquette"
                          if problems else f"Maquette ouverte : {name}")


def configure(settings):
    """Propose the window and engine settings, before the window exists."""
    settings.window_title = "Brick"
    settings.width = 1280
    settings.height = 800
    settings.target_fps = 60
    settings.msaa_samples = 1
    settings.camera_controls = True  # W/A/S/D, Q/E and right-button drag


def on_start(context):
    """Called once, when the window is open and the first scene is built."""
    print(f"app.py: Brick started, site {SERVER}, saves in {BUILD_DIR}")


def on_update(context):
    """Serve the workshop's requests and hand back finished downloads."""
    bridge = host.brick
    try:
        _take_request(bridge)
    except Exception as error:  # a bad file must not break the frame loop
        bridge.message = f"Erreur : {error}"
    try:
        _take_bim_request(host.bim)
    except Exception as error:
        host.bim.message = f"Erreur : {error}"
        print(f"app.py: chantier: {error}", flush=True)
    while not _results.empty():
        message, incoming, guided = _results.get_nowait()
        if incoming:
            bridge.incoming = incoming
            bridge.incoming_guided = guided
        bridge.message = message
    # The desktop workshop replaces this line with its own; a host without
    # the workshop (the headset) shows it as is.
    count = len(bridge.bricks.splitlines())
    context.status = f"Brick : {count} brique(s)"


def on_shutdown(context):
    """Called once, after the last frame."""
    print(f"app.py: stopped after {context.index} frames")
