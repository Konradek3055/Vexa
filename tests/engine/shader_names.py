"""Every shader that the renderer asks for is in the program. One that is missing is only noticed when somebody chooses what needs it, and then the engine cannot go on."""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
asked = {}
for f in sorted((ROOT / "src").rglob("*.cpp")):
    if "embedded" in f.name:
        continue
    for name in re.findall(r'"([a-z][A-Za-z0-9]*(?:Ps|Vs))"', f.read_text(encoding="utf-8")):
        asked.setdefault(name, f.name)
there = set(re.findall(r'\{"([A-Za-z0-9]+(?:Ps|Vs))"', (ROOT / "src/render/shaders_embedded.cpp").read_text(encoding="utf-8")))
gone = {n: f for n, f in asked.items() if n not in there}
print(f"shaders: {len(asked)} asked for, {len(there)} there" + "".join(f"\n  missing: {n} ({f})" for n, f in gone.items()))
sys.exit(1 if gone or len(asked) < 50 else 0)
