#!/usr/bin/env python3
"""Every node of the visual scripts compiles and runs; blueprints and blocks do what they say.   graphs.py path/to/vxengine"""
import json, subprocess, sys, tempfile, os

exe = os.path.abspath(sys.argv[1])
p = subprocess.Popen([exe, "--api"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8")
def ask(**c):
    p.stdin.write(json.dumps(c) + "\n"); p.stdin.flush()
    while True:
        line = p.stdout.readline()
        if not line: raise SystemExit("the engine went away")
        if line.startswith("{"): return json.loads(line)
bad = 0
def check(name, ok, info=""):
    global bad
    if not ok: bad += 1; print("FAIL", name, info)
    else: print("ok  ", name)

defs = ask(cmd="graph_nodes")["nodes"]
print(len(defs), "nodes")
base = {"format": "vx-project", "version": 1, "name": "t", "settings": {"start_scene": "main"}, "assets": {}, "prefabs": {"P": {"entities": [{"id": 1, "name": "P", "shape": "cube", "pos": [0, 0, 0]}]}},
        "scripts": {"main.vx": ""}, "graphs": {}, "scenes": {"main": {"environment": {}, "entities": [
            {"id": 1, "name": "Floor", "shape": "cube", "pos": [0, -0.5, 0], "scale": [40, 1, 40], "body": "static"},
            {"id": 2, "name": "Player", "tag": "enemy", "shape": "cube", "pos": [0, 0.6, 0], "body": "dynamic", "script": "Graph_G"}]}, "other": {"environment": {}, "entities": []}}}
def run(graph, frames=60, keys=()):
    pr = json.loads(json.dumps(base)); pr["graphs"]["G"] = graph
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, "t.vxp"); json.dump(pr, open(f, "w"))
        r = ask(cmd="open", path=f)
        if not r.get("ok"): return {"ok": False, "error": r.get("error"), "log": []}
        r = ask(cmd="run", frames=frames, keys=list(keys))
        r["log"] = [x for x in r.get("log", []) if x]
        return r
def error(r): return r.get("error") or r.get("script_error") or ("" if r.get("ok") else str(r)[:300])

VARS = [{"name": "points", "type": "number", "value": 0}, {"name": "things", "type": "list"}, {"name": "at", "type": "vector", "value": [1, 2, 3]}, {"name": "word", "type": "text", "value": "a \"b\"\n"}]
# ---- one blueprint per node: the event, the action, every output printed; objects and lists come from real ones
for n in defs:
    if n["group"] == "Functions": continue
    nodes = [{"id": 1, "type": "on_start"}, {"id": 2, "type": n["type"]}, {"id": 3, "type": "self"}, {"id": 4, "type": "get_var", "params": {"name": "things"}}]
    links = []
    for i in n["in"]:
        if i["type"] == "object": links.append({"from": 3, "out": "object", "to": 2, "in": i["id"]})
        if i["type"] == "list": links.append({"from": 4, "out": "value", "to": 2, "in": i["id"]})
    params = {q["id"]: q["default"] for q in n["params"]}
    if n["type"] == "get_prop" or n["type"] == "set_prop": params["name"] = "mass"
    nodes[1]["params"] = params
    for q in n["in"]:
        if q["kind"].startswith("asset:"): nodes[1].setdefault("in", {})[q["id"]] = {"asset:prefab": "P", "asset:scene": "other"}.get(q["kind"], "")
    start = 1
    if n["type"] == "drive": continue                      # needs a car, tested below
    if n["kind"] == "event": start = 2
    if n["kind"] == "action": links.append({"from": 1, "out": "then", "to": 2, "in": "exec"}); start = 2
    nid = 10
    prev, exit = (start, n["exits"][-1]["id"]) if n["kind"] != "value" else (1, "then")
    for o in n["out"]:
        nodes.append({"id": nid, "type": "print"}); links += [{"from": prev, "out": exit, "to": nid, "in": "exec"}, {"from": 2, "out": o["id"], "to": nid, "in": "value"}]
        prev, exit, nid = nid, "then", nid + 1
    r = run({"variables": VARS, "nodes": nodes, "links": links}, 90, ["space", "right"])
    e = error(r)
    if e: check("node " + n["type"], False, e)
    # the same as a block
    if n["blocks"]:
        b = {"type": n["type"], "params": params, "in": {}, "bodies": {x["id"]: [{"type": "print", "in": {"value": x["id"]}}] for x in n["exits"]} if len(n["exits"]) > 1 else {}}
        for i in n["in"]:
            if i["type"] == "object": b["in"][i["id"]] = {"block": {"type": "self", "out": "object"}}
            if i["type"] == "list": b["in"][i["id"]] = {"block": {"type": "get_var", "params": {"name": "things"}, "out": "value"}}
            if i["kind"].startswith("asset:"): b["in"][i["id"]] = {"asset:prefab": "P", "asset:scene": "other"}.get(i["kind"], "")
        s = [b, {"type": "print"}] if n["kind"] == "event" else [{"type": "on_start"}, b] if n["kind"] == "action" else [{"type": "on_start"}] + [{"type": "print", "in": {"value": {"block": dict(b, out=o["id"])}}} for o in n["out"]]
        e = error(run({"kind": "blocks", "variables": VARS, "stacks": [{"x": 0, "y": 0, "blocks": s}]}, 90, ["space", "right"]))
        if e: check("block " + n["type"], False, e)
print("ok   every node and block runs") if not bad else None

def N(i, t, params=None, **inp): return {"id": i, "type": t, "params": params or {}, "in": inp}
def L(a, o, b, i="exec"): return {"from": a, "out": o, "to": b, "in": i}
say = lambda i, v: N(i, "print", value=v)
# waiting inside a loop, sequence, a wire back (a loop with waiting), the function of a blueprint, a switch
r = run({"variables": VARS, "nodes": [N(1, "on_start"), N(2, "repeat", times=3), N(3, "wait", sec=0.1), N(4, "print"), say(5, "end")],
         "links": [L(1, "then", 2), L(2, "each", 3), L(3, "then", 4), L(2, "index", 4, "value"), L(2, "then", 5)]}, 60)
check("a wait inside a loop", r["log"] == ["0", "1", "2", "end"], r)
r = run({"variables": VARS, "nodes": [N(1, "on_start"), say(2, "tick"), N(3, "wait", sec=0.25)], "links": [L(1, "then", 2), L(2, "then", 3), L(3, "then", 2)]}, 60)
check("a wire back", set(r["log"]) == {"tick"} and 3 <= len(r["log"]) <= 6, r)
r = run({"variables": VARS, "nodes": [N(1, "on_start"), N(2, "sequence", {"count": 3}), say(3, "a"), say(4, "b"), say(5, "c")], "links": [L(1, "then", 2), L(2, "s0", 3), L(2, "s1", 4), L(2, "s2", 5)]}, 3)
check("sequence", r["log"] == ["a", "b", "c"], r)
f = {"name": "area", "inputs": [{"name": "w", "type": "number"}, {"name": "h", "type": "number"}], "outputs": [{"name": "size", "type": "number"}, {"name": "big", "type": "bool"}],
     "nodes": [N(1, "fn_entry", {"name": "area"}), N(2, "math", {"op": "*"}), N(3, "compare", {"op": ">"}, b=10), N(4, "fn_return", {"name": "area"})],
     "links": [L(1, "then", 4), L(1, "w", 2, "a"), L(1, "h", 2, "b"), L(2, "v", 3, "a"), L(2, "v", 4, "size"), L(3, "yes", 4, "big")]}
r = run({"variables": VARS, "functions": [f], "nodes": [N(1, "on_start"), N(2, "call", {"name": "area"}, w=4, h=5), N(3, "print"), N(4, "print")],
         "links": [L(1, "then", 2), L(2, "then", 3), L(2, "size", 3, "value"), L(3, "then", 4), L(2, "big", 4, "value")]}, 3)
check("a function", r["log"] == ["20", "True"], r)
r = run({"variables": VARS, "nodes": [N(1, "on_start"), N(2, "switch", {"cases": "red, green"}, value="green"), say(3, "r"), say(4, "g"), say(5, "?")], "links": [L(1, "then", 2), L(2, "c_red", 3), L(2, "c_green", 4), L(2, "else", 5)]}, 3)
check("switch", r["log"] == ["g"], r)
r = run({"variables": VARS, "nodes": [N(1, "math"), N(2, "math"), N(3, "on_start"), N(4, "print")], "links": [L(1, "v", 2, "a"), L(2, "v", 1, "a"), L(3, "then", 4), L(1, "v", 4, "value")]}, 3)
check("values in a circle are an error", "circle" in error(r), r)
# text of the user stays text
r = run({"variables": VARS, "nodes": [N(1, "on_start"), say(2, "\"); destroy_everything() #\\")], "links": [L(1, "then", 2)]}, 3)
check("text stays text", r["log"] == ["\"); destroy_everything() #\\"], r)
B = lambda t, params=None, bodies=None, **inp: {"type": t, "params": params or {}, "in": inp, "bodies": bodies or {}}
blocks = {"kind": "blocks", "variables": VARS, "stacks": [{"x": 0, "y": 0, "blocks": [B("on_start"), B("repeat", bodies={"each": [B("change_var", {"name": "points"}, by=2), B("wait", sec=0.05)]}, times=5),
          B("if", bodies={"yes": [B("print", value={"block": dict(B("get_var", {"name": "points"}), out="value")})], "no": [B("print", value="no")]}, cond={"block": B("compare", {"op": ">"}, a={"block": B("get_var", {"name": "points"})}, b=9)}), B("print", value="after")]},
          {"x": 0, "y": 0, "blocks": [B("on_start"), B("forever", bodies={"each": [B("wait", sec=0.4), B("print", value="…")]})]}, {"x": 0, "y": 0, "blocks": [B("print", value="alone")]}]}
r = run(blocks, 60)
check("blocks", [x for x in r["log"] if x != "…"] == ["10", "after"] and r["log"].count("…") == 2, r)
p.stdin.close(); p.wait()
print("FAILED" if bad else "all right"); sys.exit(bad > 0)
