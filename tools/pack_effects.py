#!/usr/bin/env python3
"""Puts the pictures of tools/bake_effects.cpp into the program: python3 tools/pack_effects.py FOLDER [SIZE OF ONE PICTURE]
Three JPEG files for every sheet: light from the right, the left and the top; from below, from the eye and from behind; how much is hidden and how hot it is."""
import io, sys
from pathlib import Path

import numpy as np
from PIL import Image

folder, size = Path(sys.argv[1]), int(sys.argv[2]) if len(sys.argv) > 2 else 160
out = ["// Moving pictures of smoke and fire, 8 × 8 of them in a sheet. Made by tools/bake_effects.cpp and tools/pack_effects.py; do not edit.", "#include <cstddef>", "namespace vxe::effects {"]


def spread(c, a):
    """Colours go on beyond the edge of the smoke, so that nothing foreign comes in when the picture is made smaller."""
    w = np.clip(a - 0.004, 0, 1)[..., None]
    c, w = c * w, w.copy()
    for step in (1, 1, 2, 2, 4, 4, 8, 8, 16):
        s, t = c.copy(), w.copy()
        for dy, dx in ((0, step), (0, -step), (step, 0), (-step, 0)): s += np.roll(c, (dy, dx), (0, 1)); t += np.roll(w, (dy, dx), (0, 1))
        empty = w[..., 0] < 1e-4
        c[empty], w[empty] = (s / np.maximum(t, 1e-6))[empty] * np.minimum(t, 0.01)[empty], np.minimum(t, 0.01)[empty]
    return np.where(w > 1e-7, c / np.maximum(w, 1e-7), 0.6)


total = 0
for name in ("smoke", "fire"):
    a, b = (Image.open(folder / f"{name}_{k}.png") for k in "ab")
    # each channel for itself: Pillow would take the fourth for transparency and lose the others
    if a.width != size * 8: a, b = (Image.merge("RGBA", [c.resize((size * 8, size * 8), Image.LANCZOS) for c in x.split()]) for x in (a, b))
    a, b = (np.asarray(x).astype(np.float32) / 255 for x in (a, b))
    light = np.concatenate([a[..., :3], b[..., :3]], -1)
    for y in range(8):
        for x in range(8):
            t = np.s_[y * size:(y + 1) * size, x * size:(x + 1) * size]
            light[t] = spread(light[t], a[t][..., 3])
    third = np.stack([a[..., 3], b[..., 3], np.zeros_like(a[..., 3])], -1)
    for i, p in enumerate((light[..., :3], light[..., 3:], third)):
        f = io.BytesIO()
        Image.fromarray((np.clip(p, 0, 1) * 255 + 0.5).astype(np.uint8)).save(f, "JPEG", quality=72 if i < 2 else 86, subsampling=0, optimize=True)
        d = f.getvalue()
        total += len(d)
        print(name, i, len(d))
        out.append(f"extern const unsigned char {name}{i}[] = {{")
        out += [",".join(map(str, d[k:k + 64])) + "," for k in range(0, len(d), 64)]
        out.append(f"}};\nextern const size_t {name}{i}Size = sizeof {name}{i};")
out.append("}  // namespace vxe::effects")
target = Path(__file__).resolve().parent.parent / "src/engine/effects_embedded.cpp"
target.write_text("\n".join(out) + "\n", encoding="utf-8")
print(total, "bytes,", target.stat().st_size, "in the source")
