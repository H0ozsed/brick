#!/usr/bin/env bash
# Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
#
# Try every part of Brick from one menu: starts the Explorer site if it is
# not running, then launches the application in the chosen mode.
# Usage: tools/tester.sh  (build first: cmake --preset default &&
#        cmake --build --preset default --parallel 8)
set -uo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
app="$root/build/bin/brick"
server=${BRICK_SERVER:-http://127.0.0.1:8787}
export BRICK_SERVER="$server"
export BRICK_AUTHOR=${BRICK_AUTHOR:-$(whoami)}

if [ ! -x "$app" ]; then
	echo "L'appli n'est pas compilee : cmake --preset default && cmake --build --preset default --parallel 8"
	exit 1
fi

if ! curl -s -o /dev/null "$server/api/builds"; then
	echo "Demarrage du site Brick Explorer sur $server ..."
	(cd "$root" && python3 web/server.py --port "${server##*:}" > /tmp/brick-site.log 2>&1 &)
	sleep 1.5
fi

# GLFW under XWayland is the most reliable on Linux desktops.
run() {
	env -u WAYLAND_DISPLAY "$app" "$@"
}

first_build() {
	curl -s "$server/api/builds" | python3 -c "
import json, sys
builds = json.load(sys.stdin)['builds']
name = sys.argv[1]
print(next((b['id'] for b in builds if b['name'] == name), builds[0]['id']))" "$1"
}

while true; do
	cat <<'MENU'

  Brick - que veux-tu tester ?

   1  Construire librement (clic pour poser, M pour la demo physique)
   2  Demo physique automatique (mur, tour, seisme)
   3  Refaire la Tour Eiffel pas a pas, chronometre
   4  Voir le Colisee (plateau tournant : touche O)

   5  CHANTIER : demo automatique sur la maison (rapport a la fin)
   6  CHANTIER : construire l'immeuble R+2 soi-meme
   7  CHANTIER : le hangar, demo automatique

   8  Ouvrir Brick Explorer dans le navigateur
   9  Ouvrir le suivi de chantier dans le navigateur
   0  Quitter

MENU
	read -r -p "  Choix : " choice
	case "$choice" in
		1) run ;;
		2) BRICK_DEMO=1 run ;;
		3) run --rebuild "$server/api/builds/$(first_build 'Tour Eiffel')" ;;
		4) run --open "$root/web/examples/colisee.brick.json" ;;
		5) BRICK_DEMO=chantier run --chantier "$root/web/examples/plans/maison.brick.json" ;;
		6) run --chantier "$root/web/examples/plans/immeuble.brick.json" ;;
		7) BRICK_DEMO=chantier run --chantier "$root/web/examples/plans/hangar.brick.json" ;;
		8) xdg-open "$server" > /dev/null 2>&1 ;;
		9) xdg-open "$server/chantiers" > /dev/null 2>&1 ;;
		0) exit 0 ;;
		*) echo "  Choix inconnu" ;;
	esac
done
