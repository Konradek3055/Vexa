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

off, on = seen(False), seen(True)
print("without", [round(c) for c in off], "with", [round(c) for c in on])
good = off[0] < off[2] and on[0] > on[2] * 1.4
print("light: all right" if good else "light: FAIL")
sys.exit(not good)
