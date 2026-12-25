#!/usr/bin/env python3
"""The library of the engine: photographed materials, models and skies of Poly Haven (CC0). The repository holds only the list with the address and SHA-256 of every
file and one picture with all previews; get_assets.bat and get_assets.sh get the files, or the editor gets one when it is wanted, or all.

  library.py add material|model|sky category id [id …]     looks it up at Poly Haven, downloads it once for the sums and puts it into the list
  library.py remove id …
  library.py --check                                       for CI: is the list in order?
Needs Pillow for add and remove."""
import concurrent.futures, hashlib, io, json, os, sys, urllib.request
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "vx", "library")
SIDE, COLUMNS = 128, 16
CATEGORIES = {"material": ["brick", "concrete", "plaster", "roof", "asphalt", "floor", "wood", "metal", "rock", "ground", "sand", "snow", "fabric"],
              "model": ["furniture", "containers", "industrial", "tools", "electronics", "lighting", "structures", "food", "decoration", "rocks", "plants", "props"],
              "sky": ["clear sky", "place", "interior"]}
DEEP = {"brick": 0.5, "roof": 0.5, "rock": 0.5, "ground": 0.4, "floor": 0.3}          # which materials get a height map, and how deep it is


def get(url):
    for i in range(4):
        try:
            return urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "VexaLibrary/1.0"}), timeout=90).read()
        except Exception as e:
            err = e
    raise err


def look(kind, category, id, info):
    j = json.loads(get("https://api.polyhaven.com/files/" + id))
    files = {}
    if kind == "material":
        for key, size, name in (("Diffuse", "2k", "color.jpg"), ("nor_gl", "2k", "normal.jpg"), ("arm", "1k", "surface.jpg"), ("Displacement", "1k", "height.jpg")):
            if key in j and (name != "height.jpg" or category in DEEP): files[name] = j[key][size]["jpg"]["url"]
    elif kind == "model":
        g = j["gltf"]["1k"]["gltf"]
        files = {id + ".gltf": g["url"], **{n: f["url"] for n, f in g["include"].items()}}
    else: files["sky.hdr"] = j["hdri"]["2k"]["hdr"]["url"]
    out = {}
    for n, u in files.items():
        b = get(u)
        out[n] = {"url": u, "size": len(b), "sha256": hashlib.sha256(b).hexdigest()}
    a = info[id]
    e = {"id": id, "kind": kind, "category": category, "name": a["name"], "author": ", ".join(a["authors"]), "tags": " ".join(a["tags"][:12]), "files": out}
    if a.get("polycount"): e["triangles"] = a["polycount"]
    if kind == "material": e["size"] = round(a["dimensions"][0] / 1000, 2)              # metres that one picture shows
    if "height.jpg" in out: e["relief"] = DEEP[category]
    from PIL import Image
    im = Image.open(io.BytesIO(get(a["thumbnail_url"].split("?")[0] + "?width=256&height=256"))).convert("RGBA")
    back = Image.new("RGBA", im.size, (38, 41, 48, 255)); back.alpha_composite(im); im = back.convert("RGB")
    w, h = im.size
    if kind == "model":
        s = max(w, h); q = Image.new("RGB", (s, s), (38, 41, 48)); q.paste(im, ((s - w) // 2, (s - h) // 2)); im = q
    else: s = min(w, h); im = im.crop(((w - s) // 2, (h - s) // 2, (w + s) // 2, (h + s) // 2))
    return e, im.resize((SIDE, SIDE), Image.LANCZOS)


def load():
    p = os.path.join(D, "index.json")
    return json.load(open(p, encoding="utf-8")) if os.path.exists(p) else {"format": "vexa-library", "side": SIDE, "columns": COLUMNS, "source": "https://polyhaven.com", "license": "CC0-1.0", "items": []}


def write(j, new):
    from PIL import Image
    old = os.path.join(D, "pictures.jpg")
    pictures = dict(new)
    if os.path.exists(old):
        a = Image.open(old).convert("RGB")
        for i, e in enumerate(load()["items"]): pictures.setdefault(e["id"], a.crop((i % COLUMNS * SIDE, i // COLUMNS * SIDE, (i % COLUMNS + 1) * SIDE, (i // COLUMNS + 1) * SIDE)))
    kinds = list(CATEGORIES)
    j["items"].sort(key=lambda e: (kinds.index(e["kind"]), CATEGORIES[e["kind"]].index(e["category"]), e["name"].lower()))
    a = Image.new("RGB", (COLUMNS * SIDE, -(-len(j["items"]) // COLUMNS) * SIDE), (38, 41, 48))
    for i, e in enumerate(j["items"]): a.paste(pictures[e["id"]], (i % COLUMNS * SIDE, i // COLUMNS * SIDE))
    a.save(old, quality=86)
    open(os.path.join(D, "index.json"), "w", encoding="utf-8", newline="\n").write(json.dumps(j, ensure_ascii=False, indent=0) + "\n")
    open(os.path.join(D, "files.txt"), "w", encoding="utf-8", newline="\n").write(flat(j))


def flat(j):
    """The same files, a line each: for get_assets.bat and get_assets.sh, which know no JSON."""
    return "# sha256 size kind path url (made by tools/library.py)\n" + "".join(f"{f['sha256']} {f['size']} {e['kind']} {e['id']}/{n} {f['url']}\n" for e in j["items"] for n, f in e["files"].items())


def add(jobs):
    from collections import defaultdict
    j = load()
    names = {"material": "textures", "model": "models", "sky": "hdris"}
    info = {k: json.loads(get("https://api.polyhaven.com/assets?t=" + names[k])) for k in {x[0] for x in jobs}}
    done, pictures = {}, {}
    with concurrent.futures.ThreadPoolExecutor(8) as p:
        for e, im in p.map(lambda x: look(x[0], x[1], x[2], info[x[0]]), jobs): done[e["id"]] = e; pictures[e["id"]] = im
    j["items"] = [e for e in j["items"] if e["id"] not in done] + list(done.values())
    write(j, pictures)


def check():
    j = load(); bad = []; ids = set()
    for e in j["items"]:
        if e["id"] in ids: bad.append(e["id"] + " is there twice")
        ids.add(e["id"])
        if e["category"] not in CATEGORIES.get(e["kind"], []): bad.append(e["id"] + ": category " + e["category"])
        for n, f in e["files"].items():
            if ".." in n or n.startswith("/") or not f["url"].startswith("https://dl.polyhaven.org/") or len(f["sha256"]) != 64 or f["size"] <= 0: bad.append(e["id"] + ": " + n)
    print(len(ids), "in the library,", round(sum(f["size"] for e in j["items"] for f in e["files"].values()) / 1e6), "MB")
    if open(os.path.join(D, "files.txt"), encoding="utf-8").read() != flat(j): bad.append("files.txt is not up to date")
    if any(" " in e["id"] + n + f["url"] for e in j["items"] for n, f in e["files"].items()): bad.append("a space in a name")
    if bad: sys.exit("\n".join(bad))


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["--check"]: check()
    elif a[:1] == ["add"] and len(a) > 3 and a[2] in CATEGORIES.get(a[1], []): add([(a[1], a[2], i) for i in a[3:]]); check()
    elif a[:1] == ["remove"] and len(a) > 1:
        j = load(); j["items"] = [e for e in j["items"] if e["id"] not in a[1:]]; write(j, {}); check()
    else: sys.exit(__doc__)
