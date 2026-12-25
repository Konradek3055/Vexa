#!/usr/bin/env python3
"""The guard of assets/vx/scripts/bot.vx: it sees, follows, strikes, flees, goes home.   bot.py path/to/vxengine"""
import json, os, subprocess, sys, tempfile
exe = os.path.abspath(sys.argv[1])
here = os.path.dirname(os.path.abspath(__file__))
code = open(os.path.join(here, "../../assets/vx/scripts/bot.vx"), encoding="utf-8").read()
MAIN = '''
n = 0
seen = []
def start():
    find("Player").health = 100
def update(dt):
    global n
    n += 1
    b, p = find("Bot"), find("Player")
    if not seen or seen[-1] != b.state: seen.append(b.state)
    if n == 120:                                 # behind it nobody is seen
        assert b.state == "guard" and p.health == 100, (b.state, p.health)
        b.ry = 180                               # now it looks at the player
    if n == 700:
        assert "chase" in seen and p.health < 100, (seen, p.health, b.x, b.z)
        assert b.distance(p) < 2.2
        p.x, p.z = 12, -7                        # past the end of the wall
    if n == 1100: assert b.distance(p) < 2.2 or "search" in seen, (seen, b.x, b.z)
    if n == 1101:
        b.health = 5
    if n == 1160: assert b.state in ("flee", "return"), b.state
    if n == 1161: p.destroy()
    if n == 2200:
        assert b.state == "guard" and b.distance(0, b.y, 5) < 2, (b.state, b.x, b.z, seen)
        print("bot ok", seen)
'''
box = lambda i, name, pos, scale, **k: dict({"id": i, "name": name, "shape": "cube", "pos": pos, "scale": scale, "body": "static"}, **k)
project = {"format": "vx-project", "version": 1, "name": "t", "settings": {"start_scene": "main"}, "assets": {}, "graphs": {}, "scripts": {"main.vx": MAIN, "bot.vx": code},
           "scenes": {"main": {"environment": {}, "entities": [box(1, "Floor", [0, -0.5, 0], [30, 1, 30]), box(2, "Wall", [0, 1.5, -4], [12, 3, 0.3]),
               {"id": 3, "name": "Player", "shape": "capsule", "pos": [0, 1, 0], "body": "character"},
               {"id": 4, "name": "Bot", "shape": "capsule", "pos": [0, 1, 5], "body": "character", "script": "Bot", "props": {"patrol": 0, "hearing": 0}}]}}}
with tempfile.TemporaryDirectory() as d:
    f = os.path.join(d, "t.vxp")
    json.dump(project, open(f, "w"))
    p = subprocess.run([exe, "--api"], input=json.dumps({"cmd": "open", "path": f}) + "\n" + json.dumps({"cmd": "run", "frames": 2210}) + "\n", capture_output=True, text=True, encoding="utf-8")
ok = "bot ok" in p.stdout
print("bot: all right" if ok else p.stdout[-1500:])
sys.exit(not ok)
