// What a game with NVIDIA DLSS shows when it starts. The licence of DLSS asks for the names (docs/DLSS.md); it asks for no picture, and the logo of NVIDIA may not be
// drawn again or get effects, so it is not here. The animation is the engine's own: its sign goes from coarse squares to sharp lines, which is what an upscaler does.
#pragma once

namespace vxe {

inline const char* const SPLASH = R"VX(
import math

LONG = 4.4                      # seconds
R = 118                         # size of the sign
CELL = 14                       # of the coarse squares
now = 0
cells = []
dust = []

def corner(i):
    a = math.radians(60 * i - 90)
    return (math.cos(a) * R, math.sin(a) * R)

HEX = [corner(i) for i in range(6)]
LINES = [(HEX[i], HEX[(i + 1) % 6]) for i in range(6)] + [((0, 0), HEX[1]), ((0, 0), HEX[3]), ((0, 0), HEX[5])]

def away(x, y, a, b):
    vx = b[0] - a[0]
    vy = b[1] - a[1]
    t = max(0, min(1, ((x - a[0]) * vx + (y - a[1]) * vy) / (vx * vx + vy * vy)))
    return math.hypot(x - a[0] - vx * t, y - a[1] - vy * t)

def ease(t):
    t = max(0, min(1, t))
    return t * t * (3 - 2 * t)

def tint(c, a):
    return c + ("0" + hex(int(max(0, min(1, a)) * 255))[2:])[-2:]

def start():
    global cells, dust
    screen(900)
    background("#07080b")
    n = int(R / CELL) + 2
    for j in range(-n, n + 1):
        for i in range(-n, n + 1):
            x = i * CELL
            y = j * CELL
            d = min([away(x, y, a, b) for a, b in LINES])
            if d < CELL * 0.8:
                cells.append((x, y, 1 - d / CELL * 0.75, ((i * 7 + j * 13) % 10) / 10))
    for i in range(70):
        dust.append((((i * 73) % 101) / 101, ((i * 37) % 89) / 89, 0.3 + ((i * 29) % 17) / 17))

def update(dt):
    global now
    now += dt

def draw():
    w = width()
    h = height()
    cx = w / 2
    cy = h * 0.42
    out = 1 - ease((now - LONG + 0.55) / 0.5)
    come = ease(now / 0.7)
    sweep = -R * 1.6 + R * 3.2 * ease((now - 0.8) / 1.3)          # left of it everything is sharp

    # a slow grid far behind, brighter where the light passes
    for i in range(-14, 15):
        x = cx + i * 90
        near = max(0, 1 - abs(x - cx - sweep * 4) / 420)
        rect(x, 0, 1, h, tint("#8fa3c4", (0.035 + 0.10 * near) * come * out))
    for i in range(-6, 7):
        rect(0, cy + i * 90, w, 1, tint("#8fa3c4", 0.035 * come * out))
    for a, b, s in dust:
        x = (a * w + now * 14 * s) % w
        y = b * h - now * 5 * s
        circle(x, y, 0.8 + s, tint("#ffb27a", 0.28 * s * come * out))

    # the sign: squares on the right of the light, lines on its left
    for x, y, bright, order in cells:
        if x > sweep:
            a = ease((now - order * 0.5) / 0.35) * bright * out
            k = CELL - 2
            rect(cx + x - k / 2, cy + y - k / 2, k, k, tint("#ff8a3d", a))
        else:
            fresh = 1 - (sweep - x) / 70
            if fresh > 0:
                k = (CELL - 2) * fresh
                rect(cx + x - k / 2, cy + y - k / 2, k, k, tint("#ffe2c8", fresh * out))
    for a, b in LINES:
        # only the part that the light has reached
        x1, y1 = a
        x2, y2 = b
        if x1 > x2:
            x1, y1, x2, y2 = x2, y2, x1, y1
        if x1 >= sweep:
            continue
        if x2 > sweep:
            t = (sweep - x1) / (x2 - x1)
            x2 = sweep
            y2 = y1 + (y2 - y1) * t
        line(cx + x1, cy + y1, cx + x2, cy + y2, tint("#ff8a3d", 0.13 * out), 16)
        line(cx + x1, cy + y1, cx + x2, cy + y2, tint("#ff8a3d", out), 8)
        for x, y in ((x1, y1), (x2, y2)):
            circle(cx + x, cy + y, 4, tint("#ff8a3d", out))
    if -R * 1.5 < sweep < R * 1.5:
        glow = 1 - abs(sweep) / (R * 1.5)
        for i in range(8):
            k = 3 + i * 7
            rect(cx + sweep - k / 2, cy - R * 1.25, k, R * 2.5, tint("#ffd9b8", 0.10 * glow * out))
        rect(cx + sweep - 1, cy - R * 1.35, 2, R * 2.7, tint("#ffffff", glow * out))

    # the names, plain and still
    a = ease((now - 1.75) / 0.6) * out
    y = cy + R + 92
    rect(cx - 150 * a, y - 30, 300 * a, 1, tint("#ffffff", 0.35 * a))
    text("This game uses NVIDIA DLSS", cx, y, 34, tint("#ffffff", a), align="center")
    c = tint("#c3c9d4", ease((now - 2.05) / 0.6) * out)
    text("NVIDIA GeForce RTX", cx, y + 52, 19, c, align="center")
    text("TM", cx + text_width("NVIDIA GeForce RTX", 19) / 2 + 2, y + 50, 9, c)
    text("NVIDIA, GeForce RTX and DLSS are trademarks and/or registered trademarks of NVIDIA Corporation in the U.S. and other countries.", cx, h - 44, 11.5, tint("#8a909c", a), align="center")
)VX";
constexpr float SPLASH_SECONDS = 4.4f;

}  // namespace vxe
