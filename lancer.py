#!/usr/bin/env python3
# Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
"""Brick launcher, in the Kaskad brand: one window to start either interface.

    python3 lancer.py

Starts the Brick Explorer site in the background if it is not running, then
opens the application in the chosen mode. Build the application first:
cmake --preset default && cmake --build --preset default --parallel 8
"""

import os
import subprocess
import sys
import tkinter as tk
import tkinter.font as tkfont
import urllib.request
import webbrowser
from pathlib import Path

ROOT = Path(__file__).resolve().parent
APP = ROOT / "build" / "bin" / "brick"
SERVER = os.environ.get("BRICK_SERVER", "http://127.0.0.1:8787")
PLANS = ROOT / "web" / "examples" / "bim"   # kaskad-bim/1 models
LOGO = ROOT / "assets" / "brand" / "kaskad-logo.png"

# Kaskad brand (~/kaskad-brand/logo/brief-recraft.md).
BASALTE, SAFRAN, LAGON = "#1c2a2e", "#e4982b", "#4fb0aa"
LAGON_PALE, PAPIER, SABLE = "#d6efea", "#fdfcf9", "#f5efe4"
MUTED, RULE = "#5f6b6e", "#e3dccd"


def site_running():
    try:
        urllib.request.urlopen(SERVER + "/api/builds", timeout=1)
        return True
    except Exception:
        return False


def ensure_site():
    if not site_running():
        port = SERVER.rsplit(":", 1)[-1]
        subprocess.Popen([sys.executable, str(ROOT / "web" / "server.py"), "--port", port],
                         cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def launch(*args, demo=None):
    if not APP.exists():
        status.set("L'application n'est pas compilée : voir le README (cmake --preset default).")
        return
    env = dict(os.environ, BRICK_SERVER=SERVER)
    env.pop("WAYLAND_DISPLAY", None)   # GLFW is most reliable through XWayland
    if demo:
        env["BRICK_DEMO"] = demo
    subprocess.Popen([str(APP), *args], env=env, cwd=ROOT)
    status.set("Ouverture en cours...")


root = tk.Tk()
root.title("Brick par Kaskad")
root.configure(bg=PAPIER)
root.geometry("1000x600")
root.minsize(880, 560)

# Familjen Grotesk when installed, a clean sans-serif otherwise.
families = set(tkfont.families())
FONT = next((f for f in ("Familjen Grotesk", "Inter", "Helvetica") if f in families),
            "Helvetica")


def font(size, weight="normal"):
    return (FONT, size, weight)


header = tk.Frame(root, bg=PAPIER)
header.pack(fill="x", padx=36, pady=(24, 8))
if LOGO.exists():
    logo = tk.PhotoImage(file=str(LOGO)).subsample(2, 2)
    tk.Label(header, image=logo, bg=PAPIER).pack(side="left")
titles = tk.Frame(header, bg=PAPIER)
titles.pack(side="left", padx=18)
tk.Label(titles, text="Brick", fg=BASALTE, bg=PAPIER, font=font(24, "bold"),
         anchor="w").pack(fill="x")
tk.Label(titles, text="Construire, concevoir, suivre un chantier : en 3D et en réalité virtuelle",
         fg=MUTED, bg=PAPIER, font=font(11), anchor="w").pack(fill="x")
tk.Frame(root, bg=RULE, height=1).pack(fill="x", padx=36, pady=(8, 0))

cards = tk.Frame(root, bg=PAPIER)
cards.pack(fill="both", expand=True, padx=36, pady=22)


def card(parent, accent, kicker, title, subtitle, lines):
    frame = tk.Frame(parent, bg="white", highlightbackground=RULE, highlightthickness=1)
    tk.Label(frame, text=kicker.upper(), bg="white", fg=accent, font=font(9, "bold"),
             anchor="w").pack(fill="x", padx=26, pady=(22, 0))
    tk.Label(frame, text=title, bg="white", fg=BASALTE, font=font(20, "bold"),
             anchor="w").pack(fill="x", padx=26, pady=(2, 0))
    tk.Label(frame, text=subtitle, bg="white", fg=MUTED, font=font(11),
             anchor="w").pack(fill="x", padx=26, pady=(0, 10))
    for line in lines:
        tk.Label(frame, text="—  " + line, bg="white", fg=BASALTE, font=font(11),
                 anchor="w").pack(fill="x", padx=26, pady=2)
    return frame


def button(parent, text, command, primary=False, accent=BASALTE):
    return tk.Button(parent, text=text, command=command, relief="flat", cursor="hand2",
                     bg=accent if primary else SABLE,
                     fg="white" if primary else BASALTE,
                     activebackground=BASALTE, activeforeground="white",
                     font=font(11, "bold" if primary else "normal"),
                     padx=16, pady=9, bd=0, highlightthickness=0)


left = card(cards, LAGON, "Grand public", "Brick",
            "Construire avec des briques virtuelles",
            ["Physique réelle : pousser, secouer, emboîter",
             "Monuments et constructions de la communauté",
             "Refaire une construction au chrono"])
left.pack(side="left", fill="both", expand=True, padx=(0, 14))
row = tk.Frame(left, bg="white")
row.pack(fill="x", padx=26, pady=22, side="bottom")
button(row, "Construire", lambda: launch(), primary=True, accent=LAGON).pack(side="left")
button(row, "Démonstration", lambda: launch(demo="1")).pack(side="left", padx=8)
button(row, "Galerie", lambda: webbrowser.open(SERVER)).pack(side="left")

right = card(cards, SAFRAN, "Professionnels du bâtiment", "Brick Chantier",
             "Le projet de construction, du plan à la réception",
             ["Maquette en mètres : murs, baies, dalles, toiture",
              "Béton, parpaing, bois, acier, verre, tuiles",
              "Plan d'architecte, rapport et suivi en ligne"])
right.pack(side="left", fill="both", expand=True, padx=(14, 0))
# Packed from the bottom: tools last, then the projects, then their label.
row2 = tk.Frame(right, bg="white")
row2.pack(fill="x", padx=26, pady=22, side="bottom")
plans = tk.Frame(right, bg="white")
plans.pack(fill="x", padx=26, pady=(4, 0), side="bottom")
for label, slug in (("Maison", "maison"), ("Immeuble R+2", "immeuble"), ("Hangar", "hangar")):
    button(plans, label, lambda s=slug: launch("--chantier", str(PLANS / f"{s}.bim.json")),
           primary=True, accent=BASALTE).pack(side="left", padx=(0, 8))
tk.Label(right, text="Ouvrir un projet", bg="white", fg=MUTED,
         font=font(10), anchor="w").pack(fill="x", padx=26, side="bottom")
button(row2, "Démonstration",
       lambda: launch("--chantier", str(PLANS / "maison.bim.json")),
       primary=True, accent=SAFRAN).pack(side="left")
button(row2, "Suivi de chantier", lambda: webbrowser.open(SERVER + "/chantiers")).pack(side="left", padx=8)
button(row2, "Plan d'architecte",
       lambda: webbrowser.open((PLANS / "maison.plan.svg").as_uri())).pack(side="left")

footer = tk.Frame(root, bg=PAPIER)
footer.pack(side="bottom", fill="x", padx=36, pady=12)
status = tk.StringVar(value="Kaskad  ·  kaskad.re")
tk.Label(footer, textvariable=status, bg=PAPIER, fg=MUTED, font=font(10)).pack(side="left")
tk.Label(footer, text="Moteur XIDER : evan, guillaume, utility, mais", bg=PAPIER, fg=MUTED,
         font=font(10)).pack(side="right")

ensure_site()
root.mainloop()
