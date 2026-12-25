#!/usr/bin/env python3
"""The plugins of assets/vx/plugins: every one is put into a project and played.   plugins.py path/to/vxengine [id …]"""
import json, os, shutil, subprocess, sys, tempfile
exe = os.path.abspath(sys.argv[1]); only = sys.argv[2:]
here = os.path.dirname(os.path.abspath(__file__)); shelf = os.path.join(here, "../../assets/vx/plugins")
OK = "def ok(c, what):\n    print(('ok ' if c else 'FAIL ') + what)\nn = 0\n"
FLOOR = {"id": 1, "name": "Floor", "shape": "cube", "pos": [0, -0.5, 0], "scale": [40, 1, 40], "body": "static"}

def component(plugin, name, id, called, pos, shape="cube", props=None, **more):
    c = next(c for c in json.load(open(f"{shelf}/{plugin}/plugin.json", encoding="utf-8"))["components"] if c["name"] == name)
    return {"id": id, "name": called, "shape": shape, "pos": pos, "scale": [1, 1, 1], **c.get("set", {}), "script": c["class"], "props": {**c.get("props", {}), **(props or {})}, **more}
def cube(id, name, pos, scale=(1, 1, 1), **more): return {"id": id, "name": name, "shape": "cube", "pos": pos, "scale": list(scale), **more}
def keys(a, b, *k): return {"from": a, "to": b, "keys": list(k)}
def click(at, x, y): return [{"from": at, "to": at + 3, "mouse": [x, y]}, {"from": at + 3, "to": at + 6, "mouse": [x, y], "click": True}, {"from": at + 6, "to": at + 9, "mouse": [x, y]}]

# id: (objects, main.vx, frames, what the hands do); the picture is 1280 × 720: a unit of the interface has 2 pixels
T = {}
T["ui"] = ([component("ui", "Main menu", 2, "Menu", [0, 0, 0], props={"title": "Test"}), component("ui", "Pause menu", 3, "Pause", [0, 0, 0])], OK + '''
begun = []
pauses = []
on("game_started", lambda: begun.append(1))
on("game_paused", lambda o: pauses.append(o))
speed_was = game_speed()
state = {"v": 0.2, "s": False, "c": 0}
def draw():
    global n
    n += 1
    if n == 5: ok(game_speed() == 0 and not begun, "the menu holds the game")
    if n == 30: ok(game_speed() == 1 and begun == [1], "Play begins it")
    if n == 50: ok(game_speed() == 0 and pauses == [True], "Esc stops it")
    if n == 75: ok(game_speed() == 1 and pauses == [True, False], "Continue with the key Enter " + str(pauses))
    if n >= 80:
        state["v"] = ui_slider("Slider", 20, 20, 200, state["v"])
        state["s"] = ui_switch("Switch", 20, 70, 200, state["s"])
        state["c"] = ui_choice("Choice", 20, 110, 200, ["a", "b", "c"], state["c"])
    if n == 130: ok(abs(state["v"] - 0.75) < 0.01, "slider " + str(state["v"]))
    if n == 131: ok(state["s"] and state["c"] == 1, "switch and choice")
    if n == 132:
        l = ui_wrap("one two three four five", 60, 14)
        ok(len(l) > 1 and " ".join(l) == "one two three four five", "wrapped text " + str(l))
''', 140, click(10, 640, 0.44 * 720 + 30) + [keys(40, 43, "escape"), keys(55, 57, "down"), keys(60, 63, "enter")] + click(90, 40 + 0.75 * 400, 90) + click(105, 400, 165) + click(117, 420, 240))
T["health"] = ([component("health", "Health", 2, "Player", [0, 1, 6], "capsule", {"armour": 50, "show": True}, body="character", tag="Player"),
    component("health", "Health", 3, "Enemy", [0, 1, -6], "capsule", {"team": "red"}, body="static"), component("health", "Health", 4, "Friend", [4, 1, -6], "capsule", {"team": "red"}, body="static"),
    component("health", "Health pack", 5, "Pack", [0, 1, 12], props={"returns_after": 1})], OK + '''
died = []
on("died", lambda e, by: died.append((e.name, by.name if by else None)))
def update(dt):
    global n
    n += 1
    p, e, f = find("Player"), find("Enemy"), find("Friend")
    camera(0, 1, 5, 0, 1, 0)
    if n == 1:
        w = Weapon()
        p.spread = 0
        p.weapon_damage = 30
        p.add(w)
    if n == 2:
        hurt(p, 30)
        ok(p.armour > 0 and 89 < p.health < 90, "armour takes a part " + str((p.armour, p.health)))
        heal(p, 500)
        ok(p.health == 100, "healed, not more than there may be")
        ok(not hurt(e, 50, f) and e.health == 100, "no harm among friends")
    if n == 60:
        w = p.behaviour("Weapon")
        ok(e.health == 0 and died == [("Enemy", "Player")], "shot " + str((e.health, w.loaded, died)))
        ok(w.loaded < 24, "cartridges are used")
        w.loaded = 0
        w.reload()
        shoot_projectile(4, 1, 2, (0, 0, -1), speed=40, damage=300, radius=3, by=p)
    if n == 180:
        ok(p.behaviour("Weapon").loaded == 24 and p.ammo == 72, "reloaded " + str((p.behaviour("Weapon").loaded, p.ammo)))
        ok(("Friend", "Player") in died, "the explosion " + str(died))
        p.health = 20
        p.z = 12
    if n == 190:
        ok(p.health == 60 and not find("Pack").visible, "health pack " + str(p.health))
        p.z = 6
    if n == 270: ok(find("Pack").visible, "it comes back")
''', 275, [{"from": 5, "to": 55, "mouse": [640, 360], "click": True}])
T["controllers"] = ([component("controllers", "Third-person player", 2, "Player", [0, 1.05, 0], "capsule", scale=[1, 2, 1], rot=[0, 180, 0]), cube(3, "Wall", [0, 2, 3], [10, 6, 0.4], body="static")], OK + '''
top = 0
def update(dt):
    global n, top
    n += 1
    p = find("Player")
    if p: top = max(top, p.y)
    if n == 30: ok(p.on_ground and abs(p.vx) + abs(p.vz) < 0.01, "stands")
    if n == 40: ok(camera_view()["z"] < 2.9, "the camera stays before the wall " + str(camera_view()["z"]))
    if n == 100: ok(-4 < p.z < -2 and abs(p.x) < 0.1, "walks forwards " + str(p.z))
    if n == 101: globals()["z0"] = p.z
    if n == 160: ok(z0 - p.z > 4.5, "runs " + str(z0 - p.z))
    if n == 200:
        ok(top > 1.8, "jumps " + str(top))
        p.destroy()
        q = spawn("capsule", 0, 1.05, 0, size=[1, 2, 1], body="character", tag="Player")
        q.name = "Two"
        q.add(FirstPerson())
    if n == 230: ok(mouse_lock() and abs(camera_view()["y"] - find("Two").y - 0.7) < 0.1, "first person")
    if n == 290: ok(find("Two").x < -2, "steps to the right " + str(find("Two").x))
''', 295, [keys(40, 100, "w"), keys(100, 200, "w", "shift"), keys(165, 168, "w", "shift", "space"), keys(230, 290, "d")])
T["cameras"] = ([cube(2, "Player", [0, 1, 0], body="character"), component("cameras", "Follow camera", 3, "Follow", [0, 0, 0], props={"distance": 6, "height": 3}),
    component("cameras", "Fixed camera", 4, "Tower", [10, 8, 10], props={"target": "Player"}), component("cameras", "Camera zone", 5, "Zone", [8, 1, 0], scale=[3, 3, 3], props={"camera_name": "Tower"})], OK + '''
import math
steps = []
last = None
def update(dt):
    global n, last
    n += 1
    p, v = find("Player"), camera_view()
    now = (v["x"], v["y"], v["z"])
    if last and n > 3: steps.append(math.dist(now, last))
    last = now
    if n == 20: ok(abs(v["z"] - 6) < 0.6 and abs(v["y"] - 4) < 0.6, "follows " + str(now))
    if n == 21: camera_use("Tower")
    if n == 90: ok(math.dist(now, (10, 8, 10)) < 0.01, "the tower")
    if n == 91: ok(max(steps) < 1, "it travels there, without a jump " + str(max(steps)))
    if n == 92:
        camera_use(None)
        p.x = 8
    if n == 180: ok(CAMERAS["use"] == "Tower" and math.dist(now, (10, 8, 10)) < 0.01, "the zone " + str(now))
    if n == 181: p.x = 0
    if n == 260: ok(CAMERAS["use"] is None and v["z"] < 7, "and out again " + str(now))
    if n == 261: camera_shake(1)
    if n == 265: globals()["s"] = now
    if n == 267: ok(math.dist(now, s) > 0.005, "shakes")
''', 270, [])
T["inventory"] = ([component("inventory", "Inventory", 2, "Player", [0, 1, 0], props={"slots": 4, "max_weight": 10}, body="character", tag="Player"), component("inventory", "Item", 3, "Coins", [4, 0.6, 0], props={"item": "coin", "count": 7}),
    component("inventory", "Chest", 4, "Chest", [-4, 0.5, 0], props={"contents": "potion 3, stone 9"})], OK + '''
drunk = []
item_type("potion", stack=2, about="Heals", use=lambda who: drunk.append(who.name))
item_type("stone", weight=2)
item_type("wood"); item_type("torch")
recipe("torch", 2, {"wood": 1})
got = []
on("item_added", lambda who, i, c: got.append((i, c)))
def update(dt):
    global n
    n += 1
    p = find("Player")
    b = p.behaviour("Inventory")
    if n == 10: p.x = 4
    if n == 20:
        ok(b.count("coin") == 7 and find("Coins") is None, "taken " + str(p.bag))
        p.x = -2.4
    if n == 40:
        ok(b.count("potion") == 3 and [i for i, c in p.bag].count("potion") == 2, "stacks " + str(p.bag))
        ok(b.count("stone") == 5, "as much as one can carry " + str(p.bag))
        ok(got[0] == ("coin", 7), "events")
        ok(not b.take("coin", 8) and b.take("coin", 7) and b.count("coin") == 0, "take")
        b.use([i for i, c in p.bag].index("potion"))
        ok(drunk == ["Player"] and b.count("potion") == 2, "use")
        b.add("wood"); ok(b.make(RECIPES[0]) and b.count("torch") == 2 and b.count("wood") == 0, "make")
        k = len(p.bag)
        b.drop(0)
        ok(len(p.bag) == k - 1, "drop")
    if n == 60: ok(b.open, "I opens the bag")
    if n == 70: ok(not b.open, "and closes it")
''', 80, [keys(25, 28, "e"), keys(50, 53, "i"), keys(63, 66, "i")])
T["dialogue"] = ([cube(2, "Player", [0, 1, 0], body="character", tag="Player"), component("dialogue", "Talks", 3, "Smith", [2, 1, 0], props={"dialogue": "ore"}), component("dialogue", "Quest list", 4, "List", [0, 0, 0])], OK + '''
gave = []
dialogue("ore", """
Smith: Good day.
Smith: Have you the ore?
> Here it is. [has_ore] -> thanks
> Not yet. [not has_ore] -> later
== later
Smith: Then come back.
-> end
== thanks
! give_sword
Smith: Thank you!
""")
dialogue_do("give_sword", lambda: gave.append(1))
try:
    dialogue("bad", "A: x\\n> b -> nowhere")
    ok(False, "a way to nowhere")
except ValueError as e: ok("nowhere" in str(e), "a way to nowhere is found")
quest("ore", "Ore", {"ore": 3}, reward=lambda: gave.append(2))
def draw():
    global n
    n += 1
    t = _talk
    if n == 20: ok(talking() and t["speaker"] == "Smith" and t["words"] == "Good day.", "it begins " + str(t["words"]))
    if n == 50: ok(t["words"] == "Have you the ore?" and [c[0] for c in t["choices"]] == ["Not yet."], "one answer is hidden " + str(t["choices"]))
    if n == 70: ok(t["words"] == "Then come back.", "the answer leads on " + str(t["words"]))
    if n == 100:
        ok(not talking(), "the end")
        send("item_added", find("Player"), "ore", 2)
        ok(quest_state("ore") == "open", "not all yet")
        quest_step("ore", "ore")
        ok(quest_state("ore") == "done" and gave == [2], "quest and reward")
        FACTS["has_ore"] = True
        talk("ore")
        _next()
        _go("thanks")
        ok(gave == [2, 1] and t["words"] == "Thank you!", "does something " + str(gave))
''', 105, [keys(5, 8, "e"), keys(25, 28, "space"), keys(32, 35, "space"), keys(60, 63, "1"), keys(75, 78, "space"), keys(82, 85, "space")])
T["interact"] = ([cube(2, "Player", [0, 1, 0], body="character", tag="Player"), component("interact", "Door", 3, "Door", [0, 1, 6], scale=[2, 2, 0.2]), component("interact", "Door", 4, "Gate", [10, 1, 0], props={"near": 0, "opens": "swing"}, scale=[2, 2, 0.2]),
    component("interact", "Moving platform", 5, "Lift", [-6, 0.1, 0], scale=[3, 0.2, 3], props={"travel": 1, "rest": 0.5}), component("interact", "Switch", 6, "Switch", [1.5, 1, 0], props={"controls": "Gate"}),
    component("interact", "Turning", 7, "Fan", [0, 5, 0]), component("interact", "Checkpoint", 8, "Point", [5, 1, 5]), component("interact", "Pressure plate", 9, "Plate", [-10, 0.5, 8], props={"controls": "Gate"}), component("interact", "Danger", 10, "Fire", [10, 1, 10])], OK + '''
def update(dt):
    global n
    n += 1
    p, d, g, l = find("Player"), find("Door"), find("Gate"), find("Lift")
    if n == 5:
        ok(d.x == 0, "shut")
        p.z = 4
    if n == 70:
        ok(abs(d.x - 2.2) < 0.01, "slides " + str(d.x))
        p.z = 0
    if n == 80: ok(find("Fan").ry > 40, "turns")
    if n == 150: ok(d.x == 0, "shuts")
    if n == 220:
        ok(abs(g.ry - 95) < 0.1 and abs(g.x - 9) < 0.2, "the switch, a door that swings " + str((g.x, g.z, g.ry)))
        p.x, p.y = -6, l.y + 0.62
        globals()["high"] = 0
    if n > 225: globals()["high"] = max(high, p.y)
    if n == 420:
        ok(high > 3.4, "the lift carries " + str(high))
        p.x, p.y, p.z = 5, 1, 5
    if n == 425:
        ok(CHECKPOINT["at"] is not None, "checkpoint")
        p.y = -30
    if n == 428:
        ok(p.y > 0, "back again " + str(p.y))
        p.health = 100
        p.x, p.y, p.z = 10, 1, 10
    if n == 480: ok(0 < p.health < 80, "danger " + str(p.health))
''', 485, [keys(152, 155, "e")])
T["behaviour-trees"] = ([cube(2, "Player", [0, 1, -8], body="character"), component("behaviour-trees", "Thinker", 3, "Guard", [0, 1, 8], "capsule", {"tree": "mine", "sight": 30}), component("behaviour-trees", "Thinker", 4, "Hare", [15, 1, 15], "capsule", {"tree": "coward", "sight": 30})], OK + '''
hits = []
log = []
tree("mine", choose(sequence(sees_target, go_to_target(4, 1.6), cooldown(1, lambda me: hits.append(time()))), sequence(lambda me: log.append("idle"), wait(0.5))))
def flow(me): return DONE
def update(dt):
    global n
    n += 1
    g, p = find("Guard"), find("Player")
    if n == 2:
        me = g.behaviour("Thinker")
        r = []
        s = sequence(lambda me: r.append(1), invert(lambda me: False), lambda me: r.append(2) or False, lambda me: r.append(3))
        ok(s.run(me) == FAILED and r == [1, 2], "sequence " + str(r))
        ok(choose(lambda me: False, lambda me: r.append(4)).run(me) == DONE and r[-1] == 4, "choose")
        k = repeat(lambda me: None, 3)
        ok([k.run(me), k.run(me), k.run(me)] == [GOING, GOING, DONE], "repeat")
        ok(together(flow, flow).run(me) == DONE, "together")
    if n == 60: ok(log and g.z > 7.5, "it has not seen anybody " + str((len(log), g.z, g.ry, g.forward())))
    if n == 61: g.ry = 180
    if n == 400:
        ok(g.distance(p) < 2.2, "goes there " + str(g.distance(p)))
        ok(1 <= len(hits) <= 5, "strikes, not too often " + str(len(hits)))
        h = find("Hare")
        h.x, h.z, h.ry = 4, -8, 90
    if n == 700: ok(find("Hare").distance(p) > 7, "the hare flees " + str(find("Hare").distance(p)))
''', 705, [])
T["weather"] = ([component("weather", "Day and weather", 2, "Sky", [0, 0, 0], props={"hour": 18, "day_minutes": 1, "changes": False}), component("weather", "Evening lamp", 3, "Lamp", [0, 2, 0], light="point", intensity=2)], OK + '''
told = []
on("evening", lambda: told.append("evening"))
on("weather", lambda w: told.append(w))
def update(dt):
    global n
    n += 1
    l = find("Lamp")
    if n == 5: ok(l.intensity == 0 and not is_dark(), "by day " + str(l.intensity))
    if n == 200:
        ok(told == ["evening"] and is_dark() and l.intensity == 2, "evening " + str((told, l.intensity, day_hour())))
        weather_set("storm", 1)
    if n == 230: ok(0 < DAY["now"][3] < 1, "it comes slowly")
    if n == 280: ok(DAY["now"][3] == 1 and weather_now() == "storm", "storm")
    if n == 281: weather_set("snow", 0)
    if n == 400:
        ok(DAY["now"][5] == 1, "snow")
        try: weather_set("hot")
        except ValueError as e: ok("snow" in str(e), "says what there is")
''', 405, [])
T["spawner"] = ([component("spawner", "Spawner", 2, "Nest", [0, 0.5, 0], props={"prefab": "Rat", "waves": 2, "at_once": 2, "more_each_wave": 1, "every": 0.5}), component("spawner", "Spawner", 3, "Rain", [12, 0.5, 0], props={"prefab": "Rat", "every": 0.1, "most": 3, "radius": 3})], OK + '''
waves = []
born = []
on("wave", lambda w, s: waves.append(w))
on("waves_done", lambda s: waves.append("done"))
on("spawned", lambda o, s: born.append((o, s.name)))
def update(dt):
    global n
    n += 1
    if n in (100, 220):
        mine = [o for o, s in born if s == "Nest" and o.exists()]
        ok(len(mine) == (2 if n == 100 else 3), "wave " + str((waves, len(mine))))
        ok(all(abs(o.y - 0.25) < 0.1 for o in mine), "they stand on the ground " + str([o.y for o in mine]))
        for o in mine: o.destroy()
    if n == 300:
        ok(waves == [1, 2, "done"], "all waves " + str(waves))
        ok(len([o for o, s in born if s == "Rain" and o.exists()]) == 3, "never too many")
''', 305, [])
T["localization"] = ([], OK + '''
language("en", {"hi": "Hello, {name}!", "coins": ["{n} coin", "{n} coins"], "only": "Only here"})
language("pl", {"hi": "Cześć, {name}!", "coins": ["{n} moneta", "{n} monety", "{n} monet"]})
def update(dt):
    global n
    n += 1
    if n > 1: return
    language_use("en")
    ok(T("hi", name="Ola") == "Hello, Ola!" and T("coins", n=1) == "1 coin" and T("coins", n=0) == "0 coins", "English")
    language_use("pl")
    ok([T("coins", n=k) for k in (1, 3, 5, 12, 22, 112)] == ["1 moneta", "3 monety", "5 monet", "12 monet", "22 monety", "112 monet"], "Polish plurals")
    ok(T("only") == "Only here" and T("nothing") == "nothing" and missing_texts() == {"pl": ["only"]}, "what is missing")
''', 3, [])

bad = 0
missing = set(os.listdir(shelf)) - set(T)
if missing: print("without a test:", missing); bad += 1
for id, (objects, code, frames, hands) in T.items():
    if only and id not in only: continue
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, "t.vxp")
        rat = {"entities": [{"id": 1, "name": "Rat", "shape": "cube", "pos": [0, 0, 0], "scale": [0.5, 0.5, 0.5], "body": "dynamic"}]}
        project = {"format": "vx-project", "version": 1, "name": "t", "settings": {"start_scene": "main"}, "assets": {}, "graphs": {}, "prefabs": {"Rat": rat}, "scripts": {"main.vx": code}, "scenes": {"main": {"environment": {}, "entities": [FLOOR] + objects}}}
        before = json.dumps(project, sort_keys=True); json.dump(project, open(f, "w"))
        plug = lambda *a: subprocess.run([exe, "--plugin", *a], capture_output=True, text=True)
        r = plug("add", f, id)
        if r.returncode: print(id, "add:", r.stderr); bad += 1; continue
        env = dict(os.environ, VXE_SAVES=os.path.join(d, "saves"))
        run = subprocess.run([exe, "--api", f], input=json.dumps({"cmd": "run", "frames": frames, "timeline": hands, "width": 1280, "height": 720}) + "\n", capture_output=True, text=True, env=env, timeout=200)
        a = json.loads(run.stdout.strip().split("\n")[-1]); log = a.get("log", [])
        wrong = [l for l in log if l.startswith("FAIL")]
        if not a["ok"] or wrong or not any(l.startswith("ok") for l in log): bad += 1; print(f"{id}: BAD", a.get("error", ""), *wrong, sep="\n    ")
        else: print(f"{id}: {sum(l.startswith('ok') for l in log)} ok")
        # and out again: nothing of it stays
        now = json.load(open(f, encoding="utf-8"))
        for i in reversed(list(now["plugins"])):
            r = plug("remove", f, i)
            if r.returncode or r.stdout: print(id, "remove:", r.stdout, r.stderr); bad += 1
        now = json.load(open(f, encoding="utf-8"))
        if "plugins" in now or list(now["scripts"]) != ["main.vx"]: print(id, "leaves something behind"); bad += 1
# a newer version, a script that the user has changed, a package, and what must not be taken
with tempfile.TemporaryDirectory() as d:
    def expect(c, what):
        global bad
        if not c: bad += 1; print("BAD:", what)
    f = os.path.join(d, "t.vxp"); mine = os.path.join(d, "mine")
    load = lambda: json.load(open(f, encoding="utf-8"))
    plug = lambda *a: subprocess.run([exe, "--plugin", *a], capture_output=True, text=True, encoding="utf-8")
    json.dump({"format": "vx-project", "version": 1, "name": "t", "settings": {"start_scene": "main"}, "scripts": {"main.vx": "pass\n"}, "scenes": {"main": {"environment": {}, "entities": []}}}, open(f, "w"))
    def make(version, code, extra={}):
        shutil.rmtree(mine, ignore_errors=True); os.makedirs(mine + "/scripts"); os.makedirs(mine + "/sounds")
        json.dump({"id": "mine", "name": "Mine", "version": version, "scripts": ["mine.vx"], **extra}, open(mine + "/plugin.json", "w"))
        open(mine + "/scripts/mine.vx", "w").write(code); open(mine + "/sounds/a.wav", "wb").write(b"RIFF")
        json.dump({"materials": {"Mine": {"texture": "@/a.png"}}}, open(mine + "/library.json", "w"))
    make("1.0", "a = 1\n")
    r = plug("pack", mine, os.path.join(d, "mine.vxplugin")); expect(r.returncode == 0, "pack " + r.stderr)
    r = plug("add", f, os.path.join(d, "mine.vxplugin")); expect(r.returncode == 0, "add a package " + r.stderr)
    p = load(); expect(p["materials"]["Mine"]["texture"] == "plugins/mine/a.png" and os.path.exists(d + "/plugins/mine/sounds/a.wav"), "files and materials")
    p["scripts"]["mine.vx"] = "a = 77\n"; json.dump(p, open(f, "w"))
    make("1.1", "a = 2\n")
    r = plug("add", f, mine); expect(r.returncode == 0 and load()["scripts"]["mine.vx"] == "a = 2\n", "a newer version " + r.stderr)
    expect(open(d + "/plugins/mine/changed/mine.vx.txt").read() == "a = 77\n", "the changes of the user are kept")
    r = plug("remove", f, "mine"); p = load(); expect("plugins" not in p and "mine.vx" not in p["scripts"] and not p.get("materials") and not os.path.exists(d + "/plugins/mine/sounds"), "removed")
    expect(os.path.exists(d + "/plugins/mine/changed/mine.vx.txt"), "and still kept")
    for what, change in (("a broken script", lambda: open(mine + "/scripts/mine.vx", "w").write("def (\n")), ("a program", lambda: open(mine + "/tool.exe", "wb").write(b"MZ")), ("main.vx", lambda: json.dump({"id": "mine", "name": "M", "version": "1", "scripts": ["main.vx"]}, open(mine + "/plugin.json", "w"))),
                         ("an id with a way out", lambda: json.dump({"id": "../x", "name": "M", "version": "1"}, open(mine + "/plugin.json", "w")))):
        make("2.0", "a = 3\n"); change(); r = plug("add", f, mine); expect(r.returncode != 0 and "plugins" not in load(), "refused: " + what)
    import zipfile
    with zipfile.ZipFile(d + "/evil.vxplugin", "w") as z: z.writestr("plugin.json", json.dumps({"id": "evil", "name": "E", "version": "1"})); z.writestr("../../out.png", "x")
    r = plug("add", f, d + "/evil.vxplugin"); expect(r.returncode != 0 and not os.path.exists(os.path.join(d, "..", "..", "out.png")), "a way out of the folder")
print("plugins: all right" if not bad else f"plugins: {bad} bad"); sys.exit(bad > 0)
