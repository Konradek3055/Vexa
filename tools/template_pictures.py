#!/usr/bin/env python3
"""Makes the pictures of the templates (assets/vx/pictures) with the engine itself.   template_pictures.py path/to/shot [id …]"""
import json, pathlib, subprocess, sys, tempfile
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent / "assets/vx"
shot, only = sys.argv[1], sys.argv[2:]
(ROOT / "pictures").mkdir(exist_ok=True)
FRAMES = {"night_watch": 180, "tumble": 70, "fox": 160, "racing": 330, "platformer": 200, "courtyard": 40, "islands": 60, "studio": 90, "island": 60}
for t in json.load(open(ROOT / "templates.json")):
    if only and t["id"] not in only or t["id"] in ("empty_film", "courtyard_film"): continue
    with tempfile.TemporaryDirectory() as d:
        f = ROOT / t["file"] if "file" in t else pathlib.Path(d) / "game.vx"
        if "parts" in t: f.write_text('import json\nCONFIG = json.loads("""' + json.dumps(t["config"]) + '""")\n' + "\n".join((ROOT / p).read_text() for p in t["parts"]))
        elif "file" not in t: f.write_text('def start():\n    hour(15.5)\n    real_sky(0.45)\n    fog("#ffffff", 200, 3000)\n    spawn("plane", 0, 0, 0, size=900, color="#7fa86a", pattern="noise", pattern_color="#2e4d2266", pattern_scale=0.5)\n    spawn("cube", 0, 0.75, 0, size=1.5, color="#ff8a3d", roughness=0.4, ry=30)\n    camera(4, 1.5, 5, 0, 1.1, 0, fov=45)\n')
        n = FRAMES.get(t["id"], 120)
        subprocess.run([shot, str(f), d + "/p", str(n), "960", "540", str(n), "vulkan", "3"] + (["fuzz"] if "parts" in t else []), check=True, capture_output=True, env={**__import__("os").environ, "VXE_TOUCH": "0"})
        p = next(pathlib.Path(d).glob("p_*.ppm"))
        Image.open(p).resize((480, 270), Image.LANCZOS).save(ROOT / t["picture"], quality=86)
        print(t["id"])
