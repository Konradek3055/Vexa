#!/usr/bin/env python3
"""The server for AI programs (vxengine --mcp): protocol, every kind of tool, paths that must be refused.

python3 tests/mcp.py path/to/vxengine [--no-pictures]
"""
import base64
import json
import os
import subprocess
import sys
import tempfile
import time

exe = os.path.abspath(sys.argv[1])
pictures = "--no-pictures" not in sys.argv
folder = tempfile.mkdtemp(prefix="vx_mcp_")
server = subprocess.Popen([exe, "--mcp", folder], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
number, failed = 0, 0


def raw(line):
    server.stdin.write(line.encode() + b"\n")
    server.stdin.flush()
    return json.loads(server.stdout.readline())


def ask(method, params=None, **more):
    global number
    number += 1
    r = raw(json.dumps({"jsonrpc": "2.0", "id": number, "method": method, "params": params or {}, **more}))
    assert r["id"] == number and r["jsonrpc"] == "2.0", r
    return r


def tool(tool_name, **args):
    r = ask("tools/call", {"name": tool_name, "arguments": args})["result"]
    text = [c["text"] for c in r["content"] if c["type"] == "text"]
    images = [base64.b64decode(c["data"]) for c in r["content"] if c["type"] == "image"]
    if r.get("isError"):
        return text[0], images
    return json.loads(text[-1]), images


def check(name, ok, more=""):
    global failed
    print(("ok   " if ok else "FAIL ") + name + ("" if ok else f"   {more}"))
    failed += not ok


try:
    # ---- the protocol, old and new
    r = ask("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}})["result"]
    check("initialize", r["protocolVersion"] == "2025-06-18" and r["serverInfo"]["name"] == "vexa" and "tools" in r["capabilities"])
    server.stdin.write(b'{"jsonrpc":"2.0","method":"notifications/initialized"}\n')
    check("an unknown version gets one that is known", ask("initialize", {"protocolVersion": "1999-01-01"})["result"]["protocolVersion"] == "2025-11-25")
    r = ask("server/discover", {"_meta": {"io.modelcontextprotocol/protocolVersion": "2026-07-28", "io.modelcontextprotocol/clientCapabilities": {}}})["result"]
    check("discover", "2026-07-28" in r["supportedVersions"] and r["resultType"] == "complete" and r["ttlMs"] > 0 and r["cacheScope"] in ("public", "private"))
    r = ask("tools/list", {"_meta": {"io.modelcontextprotocol/protocolVersion": "2031-01-01"}})
    check("a version of the future", r["error"]["code"] == -32022 and "2026-07-28" in r["error"]["data"]["supported"])
    tools = ask("tools/list")["result"]["tools"]
    check("tools", len(tools) > 20 and all(t["inputSchema"]["type"] == "object" and t["description"] for t in tools))
    check("a method that does not exist", ask("resources/list")["error"]["code"] == -32601)
    check("a tool that does not exist", ask("tools/call", {"name": "rm"})["error"]["code"] == -32602)
    check("no JSON", raw("{nonsense")["error"]["code"] == -32700)
    check("ping", "result" in ask("ping"))

    # ---- nothing outside of the folder
    check("no project yet", "No project is open" in tool("objects_get")[0])
    for path in ("../../etc/passwd", "/etc/passwd", "/tmp/other.vxp", "a/../../b.vxp"):
        check("refused: " + path, "outside" in str(tool("project_open", path=path)[0]))
    if hasattr(os, "symlink") and os.name != "nt":
        os.symlink("/etc", os.path.join(folder, "link"))
        check("refused: through a link", "outside" in str(tool("project_open", path="link/passwd")[0]))
    check("refused: a name with a path", "name" in str(tool("project_new", name="../x")[0]))

    # ---- a small game
    r, _ = tool("project_new", name="Test")
    check("new project", r["ok"] and os.path.exists(r["path"]), r)
    project = r["path"]
    ids = tool("objects_add", objects=[{"shape": "cube", "name": "Box", "pos": [0, 4, 0], "body": "dynamic", "script": "Mover"}, {"shape": "sphere", "name": "Ball", "pos": [2, 6, 0], "body": "dynamic"}])[0]["ids"]
    check("objects", len(ids) == 2)
    r, _ = tool("script_write", file="mover.vx", code="class Mover(Behaviour):\n    def start(self):\n        print('hello from', self.entity.name)\n    def update(self, dt):\n        if key('right'):\n            self.entity.x += 3 * dt\n")
    check("script", "syntax_error" not in r, r)
    check("a mistake in a script is told", "syntax_error" in tool("script_write", file="bad.vx", code="def (:\n")[0])
    check("and it is in the summary", "bad.vx" in tool("project_info")[0].get("mistakes", {}))
    tool("script_write", file="bad.vx", code="pass\n")
    r, images = tool("game_run", seconds=2, keys=["right"], picture=pictures, width=320, height=180)
    box = next(o for o in r["objects"] if o["name"] == "Box")
    check("run", r["ok"] and any("hello from Box" in l for l in r["log"]) and box["pos"][1] < 1 and box["pos"][0] > 3, r)
    if pictures:
        check("with a picture", len(images) == 1 and images[0][:3] == b"\xff\xd8\xff")
        check("picture of the scene", len(tool("picture", **{"from": [5, 5, 5], "to": [0, 0, 0], "width": 320, "height": 180})[1]) == 1)
    r, _ = tool("objects_change", changes=[{"id": ids[0], "color": "#ff0000", "script": None}])
    objects = tool("objects_get", ids=ids)[0]["objects"]
    check("changes", objects[0]["color"] == "#ff0000" and "script" not in objects[0])
    check("a change of nothing that exists", "no object" in str(tool("objects_change", changes=[{"id": 999, "x": 1}])[0]))
    lamp = tool("objects_add", objects=[{"light": "point", "pos": [0, 3, 0]}])[0]["ids"][0]
    check("a light is no cube", tool("objects_get", ids=[lamp])[0]["objects"][0]["visible"] is False)
    tool("script_write", file="main.vx", code="n = 0\ndef update(dt):\n    global n\n    if pressed('space'):\n        n += 1\n        print('pressed', n)\n    if released('space'):\n        print('released')\n")
    r, _ = tool("game_run", seconds=1, timeline=[{"from": 0.2, "to": 0.5, "keys": ["space"]}], picture=False)
    check("pressed() once, released() once", [l for l in r["log"] if "pressed" in l or "released" in l] == ["pressed 1", "released"], r["log"])
    if pictures:
        tool("picture", save="shots/a.png", width=320, height=180)
        with open(os.path.join(os.path.dirname(project), "shots", "a.png"), "rb") as f:
            check("a picture as a file", f.read(8) == b"\x89PNG\r\n\x1a\n")
        check("not outside", "outside" in str(tool("picture", save="../../../a.png", width=320, height=180)[0]))
    check("help", any("spawn(" in f for f in tool("language_help", search="spawn")[0]["functions"]))
    check("nodes", len(tool("blueprint_nodes", search="ragdoll")[0]["nodes"]) >= 1)

    # ---- arranging, taking back
    count = lambda: len(tool("objects_get", fields=["name"])[0]["objects"])
    n = count()
    r, _ = tool("objects_add", objects=[{"shape": "plane", "name": "Floor", "pos": [100, 0, 0]}, {"shape": "cube", "name": "Tree", "pos": [100, 7, 0], "colour": "#00ff00"}])
    tree = r["ids"][1]
    check("a misspelled field is told", "color" in r["unknown_fields"]["colour"], r)
    tool("objects_add", objects=[{"shape": "sphere", "name": "Bird", "parent": tree, "pos": [0, 1, 0]}])
    tool("objects_arrange", ids=[tree], how="ground")
    check("on the ground", abs(tool("objects_get", ids=[tree])[0]["objects"][0]["pos"][1] - 0.5) < 0.01)
    r, _ = tool("objects_arrange", ids=[tree], how="scatter", count=20, radius=8, size=[0.5, 2])
    trees = tool("objects_get", search="Tree")[0]["objects"]
    birds = tool("objects_get", search="Bird")[0]["objects"]
    check("scattered on the ground, with children", len(r["ids"]) == 20 and len(trees) == 21 and all(abs(t["pos"][1] - t["scale"][1] / 2) < 0.02 for t in trees) and {b["parent"] for b in birds} == {t["id"] for t in trees}, trees)
    check("every id once", len({o["id"] for o in tool("objects_get", fields=["name"])[0]["objects"]}) == count())
    check("a grid", len(tool("objects_arrange", ids=[tree], how="grid", count=[4, 3], step=[2, 0, 2])[0]["ids"]) == 11)
    check("a circle", len(tool("objects_arrange", ids=[tree], how="circle", count=8, radius=5)[0]["ids"]) == 7)
    check("too many are refused", "maximum number of objects" in str(tool("objects_arrange", ids=[tree], how="row", count=10000)[0]))
    if pictures:
        check("objects from two sides", len(tool("picture", ids=[tree], sides=["front", "top"], width=160, height=90)[1]) == 2)
    r = tool("undo", steps=6)[0]
    check("six steps back", r["taken_back"] == 6 and count() == n, r)
    r, _ = tool("objects_add", objects=[{"shape": "sphere", "name": "Lens", "pos": [100, 30, 0], "glass": 1, "bend": 1.5, "flakes": 0.2}])
    lens = tool("objects_get", ids=r["ids"])[0]["objects"][0]
    check("glass", "unknown_fields" not in r and lens["glass"] == 1 and lens["bend"] == 1.5, lens)
    tool("objects_remove", ids=r["ids"])
    check("a part of a script", tool("script_edit", file="mover.vx", old="hello from", new="hi from")[0]["replaced"] == 1 and "hi from" in tool("script_read", file="mover.vx")[0]["code"])
    check("a part that is not there", "not in" in str(tool("script_edit", file="mover.vx", old="nonsense", new="")[0]))
    tool("scene_add", name="Second")
    check("a scene removed", tool("remove", kind="scene", name="Second")[0]["ok"] and "Second" not in tool("project_info")[0]["scenes"])
    check("the last scene stays", "at least one" in str(tool("remove", kind="scene", name="main")[0]))
    w = tool("game_run", seconds=1, watch=["Ball"], picture=False)[0]["watched"]["Ball"]
    check("watched", len(w) == 4 and w[0][2] > w[-1][2], w)

    # ---- a file that the editor changes in the meantime
    with open(project) as f:
        p = json.load(f)
    p["scenes"]["main"]["entities"][0]["name"] = "Renamed"
    time.sleep(0.05)
    with open(project, "w") as f:
        json.dump(p, f)
    check("the steps of others are not taken back", "nothing" in str((tool("objects_get"), tool("undo"))[1][0]))
    check("changes of others are seen", tool("objects_get")[0]["objects"][0]["name"] == "Renamed")

    # ---- a film
    r, _ = tool("film_edit", name="Intro", settings={"length": 2, "fps": 24, "size": [320, 180], "samples": 4},
                keys=[{"camera": "A", "property": "pos", "time": 0, "value": [6, 3, 8]}, {"camera": "A", "property": "pos", "time": 2, "value": [3, 2, 6], "ease": "inout"}, {"camera": "A", "property": "fov", "time": 0, "value": 50},
                      {"object": ids[1], "property": "color", "time": 1, "value": "#00ff00"}, {"world": True, "property": "fade", "time": 0, "value": 0}],
                look_at=[{"camera": "A", "object": ids[0]}], cuts=[{"t": 0, "camera": "A"}], texts=[{"t": 0, "len": 1, "text": "Hello"}])
    check("film", isinstance(r, dict) and r["ok"] and "hint" not in r, r)
    check("a key that does not fit", "does not fit" in str(tool("film_edit", name="Intro", keys=[{"camera": "A", "property": "fov", "time": 1, "value": [1, 2]}])[0]))
    check("nothing of it stayed", len(tool("film_get", name="Intro")[0]["film"]["tracks"][0]["curves"]["fov"]) == 1)
    r, _ = tool("film_physics", name="Intro", **{"from": 0, "to": 2})
    film = tool("film_get", name="Intro")[0]["film"]
    fall = next(t for t in film["tracks"] if t.get("object") == ids[0])["curves"]["pos"]
    check("physics became keys", isinstance(r, dict) and 2 < len(fall) < 48 and fall[0]["v"][1] > 3.9 and 0.3 < fall[-1]["v"][1] < 0.7, fall)
    if pictures:
        r, images = tool("film_picture", name="Intro", times=[0, 1], width=160)
        check("frames of the film", len(images) == 2, r)
        check("video outside is refused", "outside" in str(tool("film_video", name="Intro", file="../../../x.avi")[0]))
        r, _ = tool("film_video", name="Intro", file="films/intro.avi", samples=1)
        check("video begins", isinstance(r, dict) and r["ok"], r)
        for _ in range(20):
            r, _ = tool("film_video_status")
            if not isinstance(r, dict) or r["ready"]:
                break
        check("video", isinstance(r, dict) and r["ready"] and r["frames"] == 48 and os.path.getsize(r["file"]) > 20000, r)
finally:
    server.stdin.close()
    server.wait(30)
check("ends by itself", server.returncode == 0)
print("mcp:", "all right" if not failed else f"{failed} failed")
sys.exit(1 if failed else 0)
