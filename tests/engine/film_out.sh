#!/bin/bash
# Videos of films: tests/engine/film_out.sh path/to/vxengine   (needs a graphics card or a software Vulkan)
set -euo pipefail
ENGINE=$(realpath "$1"); OUT=$(mktemp -d); trap 'rm -rf "$OUT"' EXIT
python3 - "$OUT" <<'P'
import json, sys
box = [{"t": 0.5, "v": [0, 1, 0]}, {"t": 1.0, "v": [1, 1, 0]}]
json.dump({"format": "vx-project", "version": 1, "kind": "film", "name": "still", "settings": {"start_scene": "main"}, "scripts": {}, "assets": {},
           "scenes": {"main": {"environment": {"clouds": 0}, "entities": [{"id": 1, "name": "floor", "model": "plane", "pos": [0, 0, 0], "size": [20, 1, 20]}, {"id": 2, "name": "box", "model": "cube", "pos": [0, 1, 0]}]}},
           "films": {"F": {"scene": "main", "length": 2, "fps": 30, "samples": 16, "shutter": 180, "tracks": [{"object": 2, "curves": {"pos": box}}]}}}, open(sys.argv[1] + "/a.vxp", "w"))
P
run() { "$ENGINE" --film "$OUT/a.vxp" F "$@" --size 160x90 --level 0 2> "$OUT/err" | tail -1; }
number() { grep -oE "[0-9]+ $1" | grep -oE "^[0-9]+"; }
# frames in which nothing changes are made once: the box moves for half a second out of two
SAME=$(run "$OUT/a.png" | number "frames as the one before"); [ "$SAME" -ge 38 ] && [ "$SAME" -le 46 ] || { echo "same: $SAME"; exit 1; }
cmp "$OUT/a_0002.png" "$OUT/a_0010.png"; cmp "$OUT/a_0040.png" "$OUT/a_0060.png"; ! cmp -s "$OUT/a_0010.png" "$OUT/a_0060.png"; [ ! -e "$OUT/a.unfinished" ]
# stopped and continued: only what is missing is made, and it is the same
mkdir "$OUT/b"; (timeout -s KILL 1.5 "$ENGINE" --film "$OUT/a.vxp" F "$OUT/b/b.jpg" --size 160x90 --level 0 > /dev/null 2>&1) || true
if [ -e "$OUT/b/b.unfinished" ]; then
    HAD=$(ls "$OUT/b" | grep -c jpg || true); run "$OUT/b/b.jpg" --resume > "$OUT/said"; THERE=$(number "were there" < "$OUT/said")
    [ "$THERE" = "$(( HAD > 0 ? HAD - 1 : 0 ))" ] || { echo "there: $THERE of $HAD"; exit 1; }
    [ "$(ls "$OUT/b" | grep -c jpg)" = 60 ]
fi
if command -v ffprobe > /dev/null; then
    for c in h264 h265; do run "$OUT/$c.mp4" --codec $c --megabytes 0.05 > /dev/null; [ "$(stat -c %s "$OUT/$c.mp4")" -lt 60000 ]; ffprobe -v error "$OUT/$c.mp4"; done
fi
# a long .mp4 is written in parts: killed in the middle it goes on behind the last one, and with other choices nothing is lost
if command -v ffprobe > /dev/null; then
    for t in 6 12 24; do (timeout -s KILL $t "$ENGINE" --film "$OUT/a.vxp" F "$OUT/long.mp4" --size 160x90 --level 0 --fps 200 > /dev/null 2>&1) || true; ls "$OUT/long.parts/0000001.mp4" > /dev/null 2>&1 && break; done
    [ -e "$OUT/long.mp4" ] || {
        ! run "$OUT/long.mp4" --fps 200 --resume --samples 3; grep -q "other settings" "$OUT/err"
        [ "$(run "$OUT/long.mp4" --fps 200 --resume | number "were there")" -ge 120 ]; }
    [ "$(ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 "$OUT/long.mp4")" = 400 ]; [ ! -e "$OUT/long.parts" ]; [ ! -e "$OUT/long.unfinished" ]
fi
! run "$OUT/c.wav"; grep -q "no sound" "$OUT/err"
run "$OUT/best.png" --effort best --samples 64 --level 2 --to 0.1 | grep -q "3 frames" || { echo "only the parts that change: failed"; exit 1; }
# as a game draws it: one picture for every frame, also where nothing moves; the box is where the other way shows it
[ "$(run "$OUT/live.png" --render realtime --level 2 | number "frames,")" = 60 ] || { echo "real-time: failed"; exit 1; }
! cmp -s "$OUT/live_0010.png" "$OUT/live_0060.png"
run "$OUT/game.png" --render preview --level 2 --to 0.2 | grep -q "6 frames, 160 x 90, 1.0 pictures" || { echo "preview: failed"; exit 1; }
! run "$OUT/live.png" --render sometimes; grep -q "classic, realtime or preview" "$OUT/err"
echo "films: all right"
