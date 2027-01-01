#!/usr/bin/env python3
"""Light that is remembered: a red wall in the sun, behind the camera, lights a closed white room, and no sky shines through its roof.   light.py path/to/shot"""
import os, subprocess, sys, tempfile
shot = os.path.abspath(sys.argv[1])

GAME = '''
import math
sun(0.2, -1, 0.75, power=3)
sky("#6a8fc0", "#a0b4c8")
quality("high")
afterglow(ON)
def wall(x, y, z, sx, sy, sz, c="#d8d8d8"):
    spawn("cube", x, y, z, sx=sx, sy=sy, sz=sz, color=c, roughness=.9)
wall(0, -.1, 0, 8.4, .2, 12.4)
wall(-4.1, 2, 0, .2, 4, 12.4)
wall(4.1, 2, 0, .2, 4, 12.4)
wall(0, 2, -6.1, 8.4, 4, .2)
wall(0, 2, 6.1, 8.4, 4, .2, "#e02010")
wall(0, 4.1, -2, 8.4, .2, 8.4)
t = 0
def update(dt):
    global t
    t += 1
    a = max(0, 1 - t / 40) * math.pi          # it has looked at the wall, then it turns round
    camera(0, 1.8, 1, math.sin(a) * 5, 1.6, 1 - math.cos(a) * 5)
'''

def seen(on):
    with tempfile.TemporaryDirectory() as d:
        open(d + "/a.vx", "w").write(GAME.replace("ON", repr("high" if on else "off")))
        p = subprocess.run([shot, d + "/a.vx", d + "/p", "100", "320", "180", "100", "vulkan"], capture_output=True, text=True)
        if p.returncode: print(p.stderr[-800:]); sys.exit(1)
        b = open(d + "/p_0100.ppm", "rb").read()[-320 * 180 * 3:]
    return [sum(b[c::3]) / (320 * 180) for c in range(3)]

def picture(code, files={}):
    with tempfile.TemporaryDirectory() as d:
        for n, t in files.items(): open(d + "/" + n, "w").write(t)
        open(d + "/a.vx", "w").write(code)
        p = subprocess.run([shot, d + "/a.vx", d + "/p", "30", "320", "180", "30", "vulkan"], capture_output=True, text=True)
        if p.returncode: print(p.stderr[-800:]); sys.exit(1)
        b = open(d + "/p_0030.ppm", "rb").read()[-320 * 180 * 3:]
    return lambda x0, y0, x1, y1: [sum(b[(y * 320 + x) * 3 + c] for y in range(y0, y1) for x in range(x0, x1)) / ((x1 - x0) * (y1 - y0)) for c in range(3)]

# letters that glow, all in one mesh as wide as a wall: they light the room as the few hands of area that they are, and not as a wall of light
def letters(size):
    v, f = [], []
    for i in range(20):
        x, y, k = (i % 5 - 2) * .6, (i // 5 - 1.5) * .5, len(v) + 1
        v += ["v %g %g 0" % (x + a * size, y + b * size) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        f += ["f %d %d %d" % (k, k + 1, k + 2), "f %d %d %d" % (k, k + 2, k + 3)]
    return "\n".join(v + f)
ROOM = '''
sun(power=0)
sky("#000000", "#000000")
sky_light(0)
quality("high")
afterglow("high")
spawn("cube", 0, -.1, 0, size=(6, .2, 6), color="#d8d8d8")
e = spawn("sign.obj", 0, 1.5, -2)
e.color = "#ffa040"
e.emissive = 3
camera(0, 1.6, 2.6, 0, .4, -1)
'''
small, large = (picture(ROOM, {"sign.obj": letters(q)})(100, 140, 220, 175) for q in (.02, .25))
print("the floor under small letters", [round(c, 1) for c in small], "under a wall of light", [round(c, 1) for c in large])
signs = sum(small) * 3 < sum(large) and sum(large) > 30

# the air of kilometres lies on what one sees through as on everything else
FOG = '''
fog(None)
sky("#9fb4c8", "#c8d4de")
haze(.004, falloff=.0001, far=True)
spawn("plane", 0, 0, 0, size=(9000, 1, 9000), color="#446633")
spawn("cube", -130, 60, -1500, size=(200, 200, 2), color="#102008")
spawn("cube", 130, 60, -1500, size=(200, 200, 2), color="#102008f4")
camera(0, 20, 0, 0, 20, -100, fov=30)
'''
at = picture(FOG)
solid, clear = at(90, 78, 130, 88), at(190, 78, 230, 88)
print("far and solid", [round(c) for c in solid], "far and clear", [round(c) for c in clear])
fog = max(abs(a - b) for a, b in zip(solid, clear)) < 14 and min(solid) > 90

DEEP = '''
fog(None)
sky("#9fb4c8", "#c8d4de")
haze(.00003, falloff=.00001, far=True)
spawn("cube", -1600, 2000, -4000, size=(2400, 9000, 2), color="#102008")
spawn("cube", 24000, 2000, -60000, size=(36000, 90000, 2), color="#102008")
camera(0, 20, 0, 0, 20, -100, fov=40)
'''
at = picture(DEEP)
near, far = at(40, 60, 120, 100), at(200, 60, 280, 100)
print("four kilometres away", [round(c) for c in near], "sixty", [round(c) for c in far])
fog = fog and far[2] > near[2] + 60

off, on = seen(False), seen(True)
print("without", [round(c) for c in off], "with", [round(c) for c in on])
good = off[0] < off[2] and on[0] > on[2] * 1.4 and signs and fog
print("light: all right" if good else "light: FAIL")
sys.exit(not good)
