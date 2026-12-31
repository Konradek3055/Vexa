// What a game shows from the double click to its first frame: its picture over the whole window, its icon and name with the bar of loading, and ribbons that come out of the side
// and go again: "made with Vexa", and, when the game carries NVIDIA DLSS, the names that the licence of DLSS asks for (docs/DLSS.md), while the picture goes from coarse squares
// to sharp, which is what an upscaler does. It is the same for every game: one without a picture gets colours and letters made from its name. The words of NVIDIA stand still;
// their logo is shown only from a file of theirs, unchanged.
//
// The program tells the script: progress (0 … 1, loading), step ("load", "made", "dlss", "leave"), last (the step before), since (seconds in this step), title, logo, own_icon.
// Pictures: sharp, soft, coarse, icon, nvidia.
#pragma once

namespace vxe {

constexpr float LAUNCH_LEAST = 1.7f, MADE_SECONDS = 3.1f, DLSS_SECONDS = 5.1f, LEAVE_SECONDS = 0.75f;

inline const char* const LAUNCH = R"VX(
import math, random

last = "load"
progress = 0
step = "load"
last = "load"
since = 0
title = ""
aspect = 1.7778
pictures = False
logo = False
own_icon = False
clock = 0
bar = 0
sparks = []
RED = "#ff8a3d"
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

def fitting(words, size, room):
    """As large as it may be"""
    return min(size, size * room / max(1, text_width(words, size)))

def hue(turn, light):
    """A colour of the game's own, made from its name: for games without a picture"""
    n = 0
    for c in title: n = (n * 31 + ord(c)) % 3600
    p = (n / 3600 + turn) % 1 * 6
    return "#" + "".join([("0" + hex(int(255 * light * (0.35 + 0.65 * clamp(abs((p + q) % 6 - 3) - 1))))[2:])[-2:] for q in (0, 4, 2)])

def crop(w, h):
    """The middle of the picture, in the shape of w to h"""
    r = w / max(1, h) / aspect
    return (0.5 - r / 2, 0, 0.5 + r / 2, 1) if r < 1 else (0, 0.5 - 0.5 / r, 1, 0.5 + 0.5 / r)

COLS = 44
LEAN = 0.55
def squares():
    """The picture dissolves into a coarse one, and a slanted edge of light wipes over the window: before it the coarse picture, behind it the sharp one"""
    w, h = width(), height()
    bw = max(w, h * aspect)
    bh = bw / aspect
    x0, y0 = (w - bw) / 2, (h - bh) / 2
    rows = max(1, round(COLS / aspect))
    cw, ch, span = bw / COLS, bh / rows, w + h * LEAN
    come = soft((since - 0.15) / 0.5)
    q = soft((since - 1.1) / 1.7)
    at = -0.06 + 1.12 * q
    for r in range(rows):
        cy = y0 + (r + 0.5) * ch
        if cy < -ch or cy > h + ch: continue
        for c in range(COLS):
            cx = x0 + (c + 0.5) * cw
            if cx < -cw or cx > w + cw: continue
            a = come * clamp(((cx + cy * LEAN) / span - at) / 0.035)
            if a > 0.01:
                sprite("coarse", cx - cw / 2, cy - ch / 2, cw + 0.6, ch + 0.6, cols=COLS, rows=rows, frame=r * COLS + c, color=tint("#ffffff", a))
    if 0 < q < 1:
        x = span * at - h * LEAN
        a = min(1, 5 * q, 5 * (1 - q))
        for i in range(10):
            k = 2 + i * i * 1.6
            poly([(x + h * LEAN - k, 0), (x + h * LEAN + k, 0), (x + k, h), (x - k, h)], tint("#cfe4ff", 0.045 * a))
        line(x + h * LEAN, 0, x, h, tint("#ffffff", 0.85 * a), 2.5)

def behind():
    """The picture of the game over the whole window. A game without one gets lights in its own colours"""
    w, h = width(), height()
    a = soft(clock / 0.45)
    if pictures:
        z = 1.0 + 0.09 * (1 - out(clock / 7)) + (0.05 * soft(since / 0.6) if step == "leave" else 0)
        x, y, bw, bh = (w - w * z) / 2, (h - h * z) / 2, w * z, h * z
        l, t, r, b = crop(w, h)
        sprite("sharp", x, y, bw, bh, area=(l, t, r, b), color=tint("#ffffff", a))
        if step == "dlss" and since < 3.1: squares()
    else:
        for n in range(3):
            x, y = w * (0.2 + 0.3 * n) + math.sin(clock * 0.3 + n * 2) * 60, h * (0.75 - 0.25 * n) + math.cos(clock * 0.24 + n) * 40
            for i in range(80):                                  # so many that no ring is seen
                circle(x, y, h * 0.75 * (1 - i / 80), tint(hue(0.09 * n, 0.9), 0.008 * a))
    n = 60                                                       # darker below, where the name stands
    for i in range(n):
        rect(0, h * (0.5 + 0.5 * i / n), w, h * 0.5 / n, tint("#050608", 0.88 * soft((i + 1) / n) * a))

def tile(x, y, w, r, a):
    """The icon of the game, or its letters"""
    for i in range(8):                                           # its shadow
        q = (8 - i) * 4
        rect(x - q, y - q + 10, w + 2 * q, w + 2 * q, tint("#000000", 0.045 * a), round=r + q)
    if pictures:
        sprite("icon", x, y, w, w, color=tint("#ffffff", a), round=r)
        return
    rect(x, y, w, w, tint(hue(0, 0.62), a), round=r)
    letters = "".join([p[0] for p in title.split()[:2]]).upper()
    text(letters, x + w / 2, y + w * 0.29, w * 0.42, tint("#ffffff", a), align="center")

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
            far = rest * 26 * (1 + ghost * 0.09) - shake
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

def slab(left, right, y, h, color, a):
    """A slanted strip like the blades of Vexa, with soft edges"""
    lean = h * LEAN
    points = [(left + lean, y), (right + lean, y), (right, y + h), (left, y + h)]
    poly(points, tint(color, a))
    line(left + lean, y, left, y + h, tint(color, a * 0.4), 1.6)
    line(right + lean, y, right, y + h, tint(color, a * 0.4), 1.6)

def glide(t):
    """0 … 1, fast at first; a little too far, then back"""
    t = clamp(t)
    return 1 - (1 - t) ** 3 * (1 - 1.9 * t) if t < 1 else 1

def ribbon(t, over, long, y, h, colors, k):
    """Comes out of the side of the window: three blades first, the strip behind them. At `over` it goes back, the strip first. Gives its left edge when it is open, or None"""
    w = width()
    lean = h * LEAN
    def edge(late, early): return glide((t - late) / 0.55) * (1 - soft((t - over - early) / 0.38) ** 1.5)
    main = w + 30 - (long + 30) * edge(0.14, 0)
    if t > 0.14:
        for i in range(6):                                       # its shadow
            slab(main - (6 - i) * 4 * k, w + 60, y + (12 - i) * k, h, "#000000", 0.06)
        if pictures:                                             # glass: what lies behind, blurred
            n = max(1, int(h / 2))
            l, u, r, b = crop(w, height())
            for i in range(n):
                x, top = main + lean * (1 - (i + 0.5) / n), y + h * i / n
                if x < w:
                    v = u + (b - u) * top / height()
                    sprite("soft", x, top, w - x, h / n, area=(l + (r - l) * max(0, x) / w, v, r, v + (b - u) * h / n / height()))
        slab(main, w + 60, y, h, "#0b0d12", 0.72 if pictures else 0.94)
        line(main + lean, y + 0.5, w, y + 0.5, "#ffffff2b", 1)
        line(main, y + h - 0.5, w, y + h - 0.5, "#ffffff14", 1)
        q = (t - 0.75) / 0.7                                     # light runs along it once
        if 0 < q < 1:
            for i in range(6):
                b = (8 + i * 12) * k
                c = main + (w - main) * q
                poly([(c - b + lean, y), (c + b + lean, y), (c + b, y + h), (c - b, y + h)], tint("#ffffff", 0.012 * math.sin(q * math.pi)))
    for i, c in enumerate(colors):
        e = edge(0.05 * (2 - i), 0.05 + 0.05 * i)
        x = w + 40 - (long + 40 + (i + 1) * 21 * k) * e
        fast = max(0, 1 - (t - 0.05 * (2 - i)) / 0.4)
        if e > 0:
            slab(x, x + (13 + 60 * fast) * k, y, h, c, 1)
    return main + lean if 0.6 < t < over else None

RIGHTS = "NVIDIA, GeForce RTX and DLSS are trademarks and/or registered trademarks of NVIDIA Corporation in the U.S. and other countries."
def named(x, y, room, h, k):
    """The names, plain and still, and the logo of NVIDIA as they made it, if whoever built the game has put it there"""
    if logo:
        lw, lh = image_size("nvidia")
        s = min(room * 0.42 / lw, h * 0.6 / lh)
        sprite("nvidia", x, y + h / 2 - lh * s / 2, lw * s, lh * s)
        x, room = x + lw * s + 40 * k, room - lw * s - 40 * k
    text("This game uses", x, y + 30 * k, 19 * k, "#9aa3b2")
    text("NVIDIA DLSS", x, y + 54 * k, fitting("NVIDIA DLSS", 48 * k, room), "#ffffff")
    text("NVIDIA GeForce RTX", x, y + 116 * k, 19 * k, "#c3c9d4")
    text("TM", x + text_width("NVIDIA GeForce RTX", 19 * k) + 2, y + 115 * k, 10 * k, "#c3c9d4")
    text(RIGHTS, width() / 2, height() - 34, fitting(RIGHTS, 13, width() * 0.94), "#a4abb8", align="center")

def draw():
    """The picture of the game fills the window, its icon and name stand below with the bar of loading. From the side comes a ribbon that says what it was made with, and goes again;
    then one with the names of DLSS, while the picture turns from coarse to sharp"""
    w, h = width(), height()
    k = min(1, w / 1160)
    behind()
    see = soft((clock - 0.3) / 0.35)
    side = 132 * k
    x, y = 72 * k, h - 72 * k - side + 40 * (1 - out((clock - 0.3) / 0.6))
    boxed = own_icon or not pictures                              # an icon that is only the picture again says nothing
    if see > 0:
        if boxed: tile(x, y, side, 20 * k, see)
        a = soft((clock - 0.45) / 0.35)
        left = x + (side + 34 * k if boxed else 0)
        room = w - left - x
        size = fitting(title, (58 if boxed else 76) * k, room)
        full = 1 if step == "load" else 1 - soft(since / 0.4) if last == "load" else 0
        text(title, left + 30 * k * (1 - out((clock - 0.45) / 0.6)), y + side / 2 - size * (0.5 + 0.22 * full), size, tint("#ffffff", a))
        if full > 0:
            long = min(460 * k, room)
            by = y + side - 26 * k
            rect(left, by, long, 4, tint("#ffffff", 0.22 * a * full), round=2)
            if bar * long > 4: rect(left, by, long * bar, 4, tint(RED, a * full), round=2)
            pulse = 0.5 + 0.5 * math.sin(clock * 5)
            for i in range(5):
                circle(left + long * bar, by + 2, 3 + i * 3, tint("#ffb27a", (0.14 + 0.10 * pulse) * (1 - i / 5) * a * full))
    ry, rh = h * 0.13, 164 * k
    if step == "made":
        long = 500 * k
        ribbon(since, 2.55, long, ry, rh, ["#ffa65c", "#f0651a", "#e4e9f2"], k)
        t = since - 0.5
        a = 1 - soft((since - 2.4) / 0.18)
        if t > 0 and a > 0:
            cx, cy = w - long + 176 * k, ry + rh / 2 - 2 * k
            sign(cx, cy, 122 * k, t, a)
            words = cx + 104 * k
            q = soft((t - 0.5) / 0.3)
            text("made with", words + 14 * k * (1 - q), cy - 40 * k, 17 * k, tint("#9aa3b2", q * a))
            for i, c in enumerate("VEXA"):
                q = soft((t - 0.56 - i * 0.05) / 0.3)
                text(c, words + i * 41 * k + 14 * k * (1 - q), cy - 14 * k, 46 * k, tint("#ffffff", q * a))
    elif step == "dlss":
        long = (760 if logo else 560) * k
        open_ = ribbon(since, 4.62, long, ry, rh, ["#ffffff", "#aab2c0", "#5d6675"], k)
        if open_ is not None and since > 0.62: named(w - long + 128 * k, ry, long - 170 * k, rh, k)
    elif step == "leave":
        # the blades of the ribbon come once more, over the whole window, and close it
        lean = h * LEAN
        for i, c in enumerate(["#e4e9f2", "#f0651a", "#ffa65c", "#000000"]):
            q = soft((since - i * 0.055) / 0.5)
            if q > 0: slab(w - (w + lean) * q, w + lean, 0, h, c, 1)
)VX";

}  // namespace vxe
