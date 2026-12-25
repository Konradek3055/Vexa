#!/usr/bin/env python3
"""Large pictures come in steps: what is seen is the same as with all of them whole, in less memory, also on a crowded card.   pictures.py path/to/shot"""
import os, random, re, struct, subprocess, sys, tempfile, zlib
shot = os.path.abspath(sys.argv[1])
random.seed(3)

def png(path, n, colour):
    tiles = [[bytes(min(255, max(0, c + random.randint(-50, 50))) for c in colour) for _ in range(32)] for _ in range(32)]
    rows = []
    for y in range(n):
        row = b"".join((b"\xff\xff\xff" * 3 + t * (n // 32 - 3)) if y % (n // 32) > 2 else b"\xff" * (3 * (n // 32)) for t in tiles[y * 32 // n])
        rows.append(b"\0" + row)
    part = lambda kind, d: struct.pack(">I", len(d)) + kind + d + struct.pack(">I", zlib.crc32(kind + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(b"".join(rows), 1)) + part(b"IEND", b""))

GAME = '''
n = 0
def start():
    spawn("plane", 0, 0, 0, size=400, color="#888888")
    for i in range(6):
        spawn("cube", (i % 3 - 1) * 5, 1.5, -i * 12, size=3, texture=f"t{i}.png")
def update(dt):
    global n
    n += 1
    z = 8 - min(n, 600) * 0.12
    camera(0, 3, z, 0, 1.5, z - 10, fov=55)
'''
bad = 0
with tempfile.TemporaryDirectory() as d:
    for i in range(6): png(f"{d}/t{i}.png", 2048, [random.randint(60, 200) for _ in range(3)])
    open(d + "/a.vx", "w").write(GAME)
    seen, most = {}, {}
    for name, more in (("whole", {"VXE_ROOM": "1000"}), ("steps", {"VXE_ROOM": "1000", "VXE_HURRY": "1"}), ("crowded", {"VXE_ROOM": "6", "VXE_HURRY": "1"})):
        p = subprocess.run([shot, d + "/a.vx", f"{d}/{name}", "600", "320", "180", "100", "vulkan", "1"], capture_output=True, text=True, env={**os.environ, **more})
        if p.returncode: print(name, p.returncode, p.stderr[-800:]); sys.exit(1)
        seen[name] = [open(f"{d}/{name}_{n:04d}.ppm", "rb").read() for n in range(100, 601, 100)]
        most[name] = [int(m) for m in re.findall(r"frame \d+: pictures (\d+) MB", p.stderr)]
    for name in ("steps", "crowded"):
        off = max(max(abs(a - b) for a, b in zip(x, y)) for x, y in zip(seen["whole"], seen[name]))
        print(name, "off by", off, "of 255, MB:", most[name])
        bad |= off > 6
    bad |= max(most["steps"]) > 24 or most["crowded"][-1] > most["steps"][-1]           # all of them whole have 32 or, without blocks, 128
print("pictures in steps: FAILED" if bad else "pictures in steps: all right")
sys.exit(bad)
