// What a game shows from the double click to its first frame, as one piece: its own picture and name while it loads, "made with Vexa", and, when it carries NVIDIA DLSS, the
// names that the licence of DLSS asks for (docs/DLSS.md). It asks for no picture, and the logo of NVIDIA may not be drawn again or get effects, so it is not here, and
// its words stand still. Behind them the picture of the game goes from coarse squares to sharp, which is what an upscaler does.
//
// The program tells the script: progress (0 … 1, loading), step ("load", "made", "dlss", "leave"), since (seconds in this step), title. Pictures: soft, sharp, coarse, icon.
#pragma once

namespace vxe {

constexpr float LAUNCH_LEAST = 1.7f, MADE_SECONDS = 3.1f, DLSS_SECONDS = 4.0f, LEAVE_SECONDS = 0.45f;

inline const char* const LAUNCH = R"VX(
import math, random

progress = 0
step = "load"
since = 0
title = ""
aspect = 1.7778
pictures = False
clock = 0
bar = 0
sparks = []
RED = "#ff8a3d"
STRIPS = 64
PARTS = [((-1, -1.09), "#ffa65c", [(6, 12), (31, 12), (50, 32.7), (50, 60)]), ((1, -1.09), "#f0651a", [(94, 12), (69, 12), (50, 32.7), (50, 60)]),
         ((-1, 1.09), "#e4e9f2", [(6, 88), (38.3, 52.75), (50, 65.5), (50, 67.3), (31, 88)]), ((1, 1.09), "#8d98ae", [(94, 88), (61.7, 52.75), (50, 65.5), (50, 67.3), (69, 88)])]

def clamp(t): return max(0, min(1, t))
def soft(t):
    t = clamp(t)
    return t * t * (3 - 2 * t)
def out(t): return 1 - (1 - clamp(t)) ** 4
def spring(t):
    """Comes quickly, goes a little too far and settles"""
    if t <= 0: return 0
    return 1 - math.exp(-6.5 * t) * math.cos(9 * t)
def tint(c, a): return c + ("0" + hex(int(clamp(a) * 255))[2:])[-2:]

def start():
    screen(900)
    background("#090a0d")
    for i in range(34):
        a = random.random() * math.tau
        sparks.append((a, 60 + random.random() * 210, 0.35 + random.random() * 0.5, 1 + random.random() * 1.8))

def update(dt):
    global clock, bar
    clock += dt
    bar += (progress - bar) * min(1, dt * 7)

def cover(zoom):
    w, h = width(), height()
    bw = max(w, h * aspect) * zoom
    return (w - bw) / 2, (h - bw / aspect) / 2, bw, bw / aspect

def behind(a):
    """The picture of the game, soft and dark; it comes nearer very slowly"""
    w, h = width(), height()
    if pictures and a > 0:
        x, y, bw, bh = cover(1.16 - 0.10 * out(clock / 9))
        sprite("soft", x + math.sin(clock * 0.21) * 8, y, bw, bh, color=tint("#ffffff", a))
    # darker towards the edges, so that the words can be read
    n = 40
    for i in range(n):
        k = i / n
        rect(0, h * (0.62 + 0.38 * k), w, h * 0.38 / n, tint("#050608", 0.75 * (k + 1 / n) * a))
        rect(0, h * 0.24 * (1 - k - 1 / n), w, h * 0.24 / n, tint("#050608", 0.42 * (k + 1 / n) * a))

def sign(cx, cy, size, t, a):
    """The four blades of Vexa fly in and meet after 0.6 seconds"""
    k = size / 100
    hit = t - 0.6
    if hit > 0:
        g = math.exp(-hit * 2.4)
        for i in range(9):
            circle(cx, cy + 10 * k, size * (0.35 + i * 0.13), tint(RED, (0.010 + 0.045 * g) * a * (1 - i / 9)))
        for d, far, life, w in sparks:
            q = hit / life
            if q < 1:
                r = far * (1 - (1 - q) ** 3)
                x, y = cx + math.cos(d) * r, cy + 10 * k + math.sin(d) * r * 0.8 + 40 * q * q
                line(x, y, x - math.cos(d) * 12 * (1 - q), y - math.sin(d) * 10 * (1 - q), tint("#ffc79a", (1 - q) * a), w * (1 - q * 0.6))
    for n, (way, color, points) in enumerate(PARTS):
        q = clamp((t - n * 0.05) / (0.6 - n * 0.05))
        rest = 1 - q * q
        shake = math.exp(-hit * 10) * math.sin(hit * 62) * 1.3 if hit > 0 else 0
        for ghost in (range(5, -1, -1) if rest > 0.01 else [0]):
            far = rest * 120 * (1 + ghost * 0.06) - shake
            poly([(cx + (x - 50 + way[0] * far) * k, cy + (y - 50 + way[1] * far) * k) for x, y in points], tint(color, (0.10 if ghost else 1) * soft(q * 4) * a))
    if 0 < hit < 0.3:
        f = 1 - hit / 0.3
        circle(cx, cy + 10 * k, size * (0.14 + 1.1 * (1 - f)), tint("#ffffff", 0.15 * f * f * a))
        circle(cx, cy + 10 * k, size * 0.24 * f, tint("#ffffff", 0.75 * f * a))
    s = (t - 1.0) / 0.5                                         # a glint runs over the V
    if 0 < s < 1:
        x = 6 + 88 * s
        top = max(12, 12 + (min(x, 100 - x) - 31) * 1.09)
        low = 12 + (min(x, 100 - x) - 6) * 1.09
        for i in range(4):
            line(cx + (x - 50) * k, cy + (top - 50) * k, cx + (x - 50) * k, cy + (low - 50) * k, tint("#ffffff", 0.16 * a), 2 + i * 4 * k)

def fitting(words, size, room):
    """As large as it may be"""
    return min(size, size * room / max(1, text_width(words, size)))

def game(a, join):
    """Icon and name of the game. join 0: in the middle, 1: on the left, beside the sign of Vexa"""
    w, h = width(), height()
    cx, cy = w / 2, h * 0.43
    come = spring(clock - 0.12)
    see = soft((clock - 0.05) / 0.35) * a
    side = (250 - 70 * join) * (0.72 + 0.28 * come)
    x, y = cx - 215 * join, cy - 26 + 26 * join - 6 * math.sin(clock * 1.3) * (1 - join)
    if pictures:
        big = side * 1.5                                          # the picture has room for its shadow
        sprite("icon", x, y, big, big, center=True, color=tint("#ffffff", see))
        s = (clock - 0.75) / 0.6
        if 0 < s < 1:                                              # light passes over the icon once
            q = x - side / 2 + side * s
            for i in range(5):
                k = 6 + i * 9
                l, r = max(x - side / 2, q - k), min(x + side / 2, q + k)
                if r > l: rect(l, y - side / 2, r - l, side, tint("#ffffff", 0.045 * see))
    size = fitting(title, 58, w * 0.8)
    name = soft((clock - 0.35) / 0.45) * a
    if join < 1:
        text(title, cx, (y + side / 2 + 44 if pictures else cy - size / 2) + 16 * (1 - out((clock - 0.35) / 0.6)), size, tint("#ffffff", name * (1 - join) ** 2), align="center")
    if join > 0:
        small = fitting(title, 26, 330)
        text(title, x, y + side / 2 + 26 if pictures else cy - small / 2, small, tint("#ffffff", soft(join * 2 - 1) * a), align="center")

def loading(a):
    w, h = width(), height()
    long = min(420, w * 0.6)
    x, y = w / 2 - long / 2, h - 96
    a *= soft((clock - 0.6) / 0.5)
    rect(x, y, long, 3, tint("#ffffff", 0.16 * a))
    rect(x, y, long * bar, 3, tint(RED, a))
    q = x + long * bar
    pulse = 0.5 + 0.5 * math.sin(clock * 5)
    for i in range(5):
        circle(q, y + 1.5, 3 + i * 3, tint("#ffb27a", (0.16 + 0.10 * pulse) * (1 - i / 5) * a))

def revealed():
    """Coarse squares on the right of the light, the sharp picture on its left"""
    w, h = width(), height()
    x, y, bw, bh = cover(1.04)
    at = -60 + (w + 120) * soft((since - 0.35) / 1.7)
    if pictures:
        k = bw / STRIPS
        for i in range(STRIPS):
            l = x + i * k
            if l + k < 0 or l > w: continue
            sprite("sharp" if l + k / 2 < at else "coarse", l, y, k + 0.6, bh, cols=STRIPS, frame=i)
    if 0 < at < w:
        for i in range(9):
            k = 2 + i * 9
            rect(at - k / 2, 0, k, h, tint("#ffd9b8", 0.075))
        rect(at - 1, 0, 2, h, tint("#ffffff", 0.9))

def named():
    """The names, plain and still"""
    w, h = width(), height()
    n = 60
    for i in range(n):
        rect(0, h * 0.52 + h * 0.48 * i / n, w, h * 0.48 / n, tint("#050608", 0.94 * soft((i + 1) / n * 1.7)))
    y = h * 0.76
    rect(w / 2 - 150, y - 26, 300, 1, "#ffffff59")
    text("This game uses NVIDIA DLSS", w / 2, y, 36, "#ffffff", align="center")
    text("NVIDIA GeForce RTX", w / 2, y + 54, 19, "#c3c9d4", align="center")
    text("TM", w / 2 + text_width("NVIDIA GeForce RTX", 19) / 2 + 2, y + 52, 9, "#c3c9d4")
    text("NVIDIA, GeForce RTX and DLSS are trademarks and/or registered trademarks of NVIDIA Corporation in the U.S. and other countries.", w / 2, h - 40, fitting("NVIDIA, GeForce RTX and DLSS are trademarks and/or registered trademarks of NVIDIA Corporation in the U.S. and other countries.", 12, w * 0.94), "#8a909c", align="center")

def draw():
    w, h = width(), height()
    if step == "load":
        behind(soft(clock / 0.5))
        game(1, 0)
        loading(1)
    elif step == "made":
        behind(1)
        loading(1 - soft(since / 0.25))
        game(1 - soft((since - 2.75) / 0.3), soft(since / 0.55))
        a = 1 - soft((since - 2.75) / 0.3)
        cx, cy = w / 2 + 215, h * 0.43
        rect(w / 2 - 0.5, cy - 95 * out((since - 0.3) / 0.5), 1, 190 * out((since - 0.3) / 0.5), tint("#ffffff", 0.28 * a))
        if since > 0.35:
            sign(cx, cy, 175, since - 0.35, a)
        text("made with", cx, cy + 96, 14, tint("#9aa3b2", soft((since - 1.1) / 0.35) * a), align="center")
        gap = 30 - 7 * soft((since - 1.15) / 0.7)
        for i, c in enumerate("VEXA"):
            q = soft((since - 1.15 - i * 0.06) / 0.35)
            text(c, cx + (i - 1.5) * gap, cy + 116 + 8 * (1 - q), 26, tint("#ffffff", q * a), align="center")
    elif step == "dlss":
        revealed()
        named()
        rect(0, 0, w, h, tint("#050608", 1 - soft(since / 0.3)))
    else:
        if last == "dlss":
            revealed_still()
        else:
            behind(1)
            if last == "load":
                game(1, 0)
                loading(1)
        rect(0, 0, w, h, tint("#000000", soft(since / 0.4)))

last = "load"
def revealed_still():
    global since
    now = since
    since = 9
    revealed()
    named()
    since = now
)VX";

}  // namespace vxe
