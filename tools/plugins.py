#!/usr/bin/env python3
"""plugins/catalogue.json: what the window Plugins finds online. Lists the plugins that come with the engine (assets/vx/plugins) and those that are
only downloaded (plugins/), with the size and SHA-256 of every file.   plugins.py [--check]"""
import hashlib, json, os, sys
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
os.chdir(root)
all = []
for base in ("assets/vx/plugins", "plugins"):
    for id in sorted(os.listdir(base)):
        d = f"{base}/{id}"
        if not os.path.isfile(d + "/plugin.json"): continue
        info = json.load(open(d + "/plugin.json", encoding="utf-8"))
        if info["id"] != id: sys.exit(f"{d}: the folder must be called like the id, {info['id']}")
        files = {}
        for at, dirs, names in os.walk(d):
            dirs.sort()
            for n in sorted(names):
                f = os.path.join(at, n)
                with open(f, "rb") as r: b = r.read()
                if n.rsplit(".", 1)[-1] in ("vx", "json", "txt", "md"): b = b.replace(b"\r\n", b"\n")        # as git keeps it
                files[os.path.relpath(f, d).replace(os.sep, "/")] = {"size": len(b), "sha256": hashlib.sha256(b).hexdigest()}
        all.append({"info": info, "from": d, "files": files})
text = json.dumps({"format": "vexa-plugins", "plugins": all}, ensure_ascii=False, indent=1) + "\n"
old = open("plugins/catalogue.json", encoding="utf-8").read() if os.path.exists("plugins/catalogue.json") else ""
if "--check" in sys.argv:
    if old != text: sys.exit("plugins/catalogue.json is not up to date: python3 tools/plugins.py")
    print(len(all), "plugins in the catalogue"); sys.exit()
# a change without a new version would never reach anybody
if old:
    was = {p["info"]["id"]: p for p in json.loads(old)["plugins"]}
    for p in all:
        o = was.get(p["info"]["id"])
        if o and o["files"] != p["files"] and o["info"]["version"] == p["info"]["version"]: print("note:", p["info"]["id"], "has changed, its version is still", p["info"]["version"])
open("plugins/catalogue.json", "w", encoding="utf-8", newline="\n").write(text)
print(len(all), "plugins")
