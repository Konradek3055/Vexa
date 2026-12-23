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

K = R / 47
V = [(6, 12), (31, 12), (50, 32.7), (69, 12), (94, 12), (50, 60), (6, 12)]
LEFT = [(6, 88), (38.3, 52.75), (50, 65.5), (50, 67.3), (31, 88), (6, 88)]
def outline(points, turned):
    points = [((100 - x if turned else x) - 50, y - 50) for x, y in points]
    return [((points[i][0] * K, points[i][1] * K), (points[i + 1][0] * K, points[i + 1][1] * K)) for i in range(len(points) - 1)]
LINES = outline(V, False) + outline(LEFT, False) + outline(LEFT, True)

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

/** "Made with Vexa" before a game. The settings of the export can leave it out, a key or a click skips it. */
inline const char* const INTRO = R"VX(
import math, random

now = 0
PARTS = [((-1, -1.09), "#ffa65c", [(6, 12), (31, 12), (50, 32.7), (50, 60)]), ((1, -1.09), "#f0651a", [(94, 12), (69, 12), (50, 32.7), (50, 60)]),
         ((-1, 1.09), "#e4e9f2", [(6, 88), (38.3, 52.75), (50, 65.5), (50, 67.3), (31, 88)]), ((1, 1.09), "#8d98ae", [(94, 88), (61.7, 52.75), (50, 65.5), (50, 67.3), (69, 88)])]
HIT = 0.95
sparks = []

def clamp(t): return max(0, min(1, t))
def soft(t):
    t = clamp(t)
    return t * t * (3 - 2 * t)
def fast(t): return clamp(t) ** 2
def tint(c, a): return c + ("0" + hex(int(clamp(a) * 255))[2:])[-2:]

def start():
    screen(900)
    background("#0a0b0e")
    for i in range(46):
        a = random.random() * math.tau
        sparks.append((a, 90 + random.random() * 380, 0.35 + random.random() * 0.6, 1 + random.random() * 2))

def update(dt):
    global now
    now += dt

def draw():
    w = width()
    h = height()
    cx = w / 2
    cy = h * 0.43
    out = 1 - soft((now - 2.75) / 0.4)
    k = 2.7 + 0.12 * soft(now / 3)
    after = now - HIT
    if after > 0:
        # light behind the sign, and sparks from where the blades met
        g = math.exp(-after * 2.2)
        for i in range(14):
            circle(cx, cy + 10 * k, 60 + i * 26, tint("#ff8a3d", (0.012 + 0.05 * g) * out * (1 - i / 14)))
        for a, far, life, size in sparks:
            t = after / life
            if t < 1:
                r = far * (1 - (1 - t) ** 3)
                x = cx + math.cos(a) * r
                y = cy + 10 * k + math.sin(a) * r * 0.8 + 60 * t * t
                line(x, y, x - math.cos(a) * 16 * (1 - t), y - math.sin(a) * 13 * (1 - t), tint("#ffc79a", (1 - t) * out), size * (1 - t * 0.6))
    for n, (way, color, points) in enumerate(PARTS):
        t = clamp((now - 0.1 - n * 0.07) / (HIT - 0.1 - n * 0.07))
        rest = 1 - fast(t)
        shake = math.exp(-after * 9) * math.sin(after * 60) * 1.6 if after > 0 else 0
        for ghost in (range(6, -1, -1) if rest > 0.01 else [0]):
            away = rest * 135 * (1 + ghost * 0.05) - shake
            poly([(cx + (x - 50 + way[0] * away) * k, cy + (y - 50 + way[1] * away) * k) for x, y in points], tint(color, (0.10 if ghost else 1) * soft(t * 5) * out))
    if 0 < after < 0.3:
        f = 1 - after / 0.3
        circle(cx, cy + 10 * k, 26 + 260 * (1 - f), tint("#ffffff", 0.16 * f * f))
        circle(cx, cy + 10 * k, 60 * f, tint("#ffffff", 0.8 * f))
    # a glint runs over the V
    s = (now - 1.35) / 0.55
    if 0 < s < 1:
        x = 6 + 88 * s
        top = max(12, 12 + (min(x, 100 - x) - 31) * 1.09)
        low = 12 + (min(x, 100 - x) - 6) * 1.09
        for i in range(5):
            line(cx + (x - 50) * k, cy + (top - 50) * k, cx + (x - 50) * k, cy + (low - 50) * k, tint("#ffffff", 0.16 * out), 3 + i * 5)
    # the name, letter by letter
    y = cy + 48 * k + 62
    gap = 62 - 14 * soft((now - 1.1) / 1.2)
    for i, c in enumerate("VEXA"):
        a = soft((now - 1.05 - i * 0.07) / 0.4)
        text(c, cx + (i - 1.5) * gap, y + 14 * (1 - a), 46, tint("#ffffff", a * out), align="center")
    text("made with", cx, y - 40, 15, tint("#9aa3b2", soft((now - 1.5) / 0.4) * out), align="center")
)VX";
constexpr float INTRO_SECONDS = 3.15f;

}  // namespace vxe
