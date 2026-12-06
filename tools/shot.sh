#!/usr/bin/env bash
# Start Brick under XWayland, wait, and save a screenshot of its window.
# Usage: tools/shot.sh <output.png> [seconds] [brick arguments...]
# Needs xwd and ffmpeg. Used to check the rendering without a person.
set -euo pipefail
output=${1:?output png}
wait=${2:-10}
shift 2 || shift $#
root=$(cd "$(dirname "$0")/.." && pwd)
pkill -x brick || true
sleep 0.5
env -u WAYLAND_DISPLAY XDG_SESSION_TYPE=x11 BRICK_NO_BROWSER=1 "$root/build/bin/brick" "$@" \
	> /tmp/brick-shot.log 2>&1 &
sleep "$wait"
xwd -name Brick -silent > /tmp/brick-shot.xwd
ffmpeg -loglevel error -y -i /tmp/brick-shot.xwd "$output"
pkill -x brick || true
