#!/usr/bin/env python3
# Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
"""Brick launcher: one window to start either interface.

    python3 lancer.py

Starts the Brick Explorer site in the background if it is not running, then
opens the application in the chosen mode. Build the application first:
cmake --preset default && cmake --build --preset default --parallel 8
"""

import os
import subprocess
import sys
import tkinter as tk
import urllib.request
import webbrowser
from pathlib import Path

ROOT = Path(__file__).resolve().parent
APP = ROOT / "build" / "bin" / "brick"
SERVER = os.environ.get("BRICK_SERVER", "http://127.0.0.1:8787")
PLANS = ROOT / "web" / "examples" / "plans"

INK, MUTED, LINE = "#1d2430", "#6b7280", "#e5e7eb"
RED, YELLOW = "#c91a09", "#f6b800"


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
        status.set("L'appli n'est pas compilee : voir le README (cmake --preset default).")
        return
    env = dict(os.environ, BRICK_SERVER=SERVER)
    env.pop("WAYLAND_DISPLAY", None)   # GLFW is most reliable through XWayland
    if demo:
        env["BRICK_DEMO"] = demo
    subprocess.Popen([str(APP), *args], env=env, cwd=ROOT)
    status.set("Lancement...")


root = tk.Tk()
root.title("Brick")
root.configure(bg="#f6f7f9")
root.geometry("980x560")
root.minsize(860, 520)

header = tk.Frame(root, bg=INK, height=86)
header.pack(fill="x")
tk.Label(header, text="Brick", fg="white", bg=INK,
         font=("Helvetica", 26, "bold")).pack(side="left", padx=28, pady=18)
tk.Label(header, text="XIDER  ·  evan · guillaume · utility · mais", fg="#cbd5e1",
         bg=INK, font=("Helvetica", 11)).pack(side="left", pady=26)
tk.Frame(root, bg=YELLOW, height=5).pack(fill="x")

cards = tk.Frame(root, bg="#f6f7f9")
cards.pack(fill="both", expand=True, padx=24, pady=22)


def card(parent, accent, title, subtitle, lines):
    frame = tk.Frame(parent, bg="white", highlightbackground=LINE, highlightthickness=1)
    tk.Frame(frame, bg=accent, height=6).pack(fill="x")
    tk.Label(frame, text=title, bg="white", fg=INK, font=("Helvetica", 19, "bold"),
             anchor="w").pack(fill="x", padx=22, pady=(16, 0))
    tk.Label(frame, text=subtitle, bg="white", fg=MUTED, font=("Helvetica", 11),
             anchor="w").pack(fill="x", padx=22)
    for line in lines:
        tk.Label(frame, text="•  " + line, bg="white", fg=INK, font=("Helvetica", 11),
                 anchor="w").pack(fill="x", padx=22, pady=1)
    return frame


def button(parent, text, command, primary=False, accent=INK):
    return tk.Button(parent, text=text, command=command, relief="flat", cursor="hand2",
                     bg=accent if primary else "#eef0f3",
                     fg="white" if primary else INK,
                     activebackground=accent, activeforeground="white",
                     font=("Helvetica", 11, "bold" if primary else "normal"),
                     padx=14, pady=8, bd=0)


left = card(cards, RED, "Brick", "Construire avec des briques, pour tous",
            ["Briques virtuelles, physique reelle", "Monuments et constructions partagees",
             "Defi chrono et classement"])
left.pack(side="left", fill="both", expand=True, padx=(0, 12))
row = tk.Frame(left, bg="white")
row.pack(fill="x", padx=22, pady=18, side="bottom")
button(row, "Construire", lambda: launch(), primary=True, accent=RED).pack(side="left")
button(row, "Demo physique", lambda: launch(demo="1")).pack(side="left", padx=8)
button(row, "Brick Explorer", lambda: webbrowser.open(SERVER)).pack(side="left")

right = card(cards, YELLOW, "Brick Chantier", "Suivi de chantier pour les professionnels du BTP",
             ["Plan d'architecte et maquette 3D par lots",
              "Malfacons, porte-a-faux, reserves en direct",
              "Test de solidite, rapport et tableau de bord"])
right.pack(side="left", fill="both", expand=True, padx=(12, 0))
# Packed from the bottom: tools last, then the sites, then their label.
row2 = tk.Frame(right, bg="white")
row2.pack(fill="x", padx=22, pady=18, side="bottom")
plans = tk.Frame(right, bg="white")
plans.pack(fill="x", padx=22, pady=(4, 0), side="bottom")
for label, slug in (("Maison", "maison"), ("Immeuble R+2", "immeuble"), ("Hangar", "hangar")):
    button(plans, label, lambda s=slug: launch("--chantier", str(PLANS / f"{s}.brick.json")),
           primary=True, accent=INK).pack(side="left", padx=(0, 8))
tk.Label(right, text="Ouvrir un chantier :", bg="white", fg=MUTED,
         font=("Helvetica", 10), anchor="w").pack(fill="x", padx=22, side="bottom")
button(row2, "Demo chantier",
       lambda: launch("--chantier", str(PLANS / "maison.brick.json"), demo="chantier")).pack(side="left")
button(row2, "Suivi de chantier", lambda: webbrowser.open(SERVER + "/chantiers")).pack(side="left", padx=8)
button(row2, "Plan d'architecte",
       lambda: webbrowser.open((PLANS / "maison.plan.svg").as_uri())).pack(side="left")

status = tk.StringVar(value="Site Brick Explorer : " + SERVER)
tk.Label(root, textvariable=status, bg="#f6f7f9", fg=MUTED,
         font=("Helvetica", 10)).pack(side="bottom", pady=8)

ensure_site()
root.mainloop()
