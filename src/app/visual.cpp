// The library of nodes and the compiler of visual scripts.
//
// The code of an action is a few lines of VX with places to fill in:
//   {pin}     the expression of an input            {=param}   a parameter as a VX value
//   {@param}  a parameter as a name                 {.out}     where the output `out` is kept
//   {#}       the number of the node                {>exit}    alone in a line: the steps after this exit, indented like the line
// Without a {>…} line the steps after the first exit follow the code. `yield seconds` waits: chains with a waiting node run as
// generators which update() wakes up, so a wait inside a loop really waits, in blueprints and in blocks.
#include "visual.h"

#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <sstream>

namespace vxe {
namespace visual {

namespace {

using P = PinType;

std::vector<NodeDef> build() {
    std::vector<NodeDef> d;
    const Pin next{"then", "", P::Exec, "", ""};
    auto num = [](const char* id, const char* name, const char* def) { return Pin{id, name, P::Number, def, ""}; };
    auto text = [](const char* id, const char* name, const char* def, const char* kind = "") { return Pin{id, name, P::Text, def, kind}; };
    auto yes = [](const char* id, const char* name, const char* def) { return Pin{id, name, P::Bool, def, ""}; };
    auto vec = [](const char* id, const char* name, const char* def = "0, 0, 0") { return Pin{id, name, P::Vector, def, ""}; };
    auto any = [](const char* id, const char* name, const char* def) { return Pin{id, name, P::Any, def, ""}; };
    auto list = [](const char* id, const char* name) { return Pin{id, name, P::List, "", ""}; };
    auto obj = [](const char* id = "target", const char* name = "Target") { return Pin{id, name, P::Object, "self", ""}; };
    auto out = [](const char* id, const char* name, PinType t, const char* expr = "") { return Pin{id, name, t, expr, ""}; };
    auto exit = [](const char* id, const char* name) { return Pin{id, name, P::Exec, "", ""}; };
    auto ev = [&](const char* t, const char* title, const char* help, std::vector<Pin> outs = {}, std::vector<Param> params = {}) { d.push_back({t, title, "Events", help, NodeDef::Event, {next}, {}, std::move(outs), std::move(params), "", false, true}); };
    std::string group;
    auto act = [&](const char* t, const char* title, const char* help, std::vector<Pin> ins, const char* code, std::vector<Param> params = {}, std::vector<Pin> outs = {}, std::vector<Pin> exits = {}, bool waits = false) {
        if (exits.empty()) exits = {next};
        d.push_back({t, title, group, help, NodeDef::Action, std::move(exits), std::move(ins), std::move(outs), std::move(params), code, waits, true});
    };
    auto val = [&](const char* t, const char* title, const char* help, std::vector<Pin> ins, std::vector<Pin> outs, std::vector<Param> params = {}) {
        d.push_back({t, title, group, help, NodeDef::Value, {}, std::move(ins), std::move(outs), std::move(params), "", false, true});
    };

    ev("on_start", "On start", "Once, when the game starts or the object is made");
    ev("on_update", "Every frame", "Many times a second", {out("dt", "Seconds", P::Number)});
    ev("on_key", "While a key is held", "Every frame as long as the key is down", {}, {{"key", "Key", "key", "right"}});
    ev("on_key_press", "When a key is pressed", "Once, at the moment of the press", {}, {{"key", "Key", "key", "space"}});
    ev("on_key_release", "When a key is released", "Once, at the moment of letting go", {}, {{"key", "Key", "key", "space"}});
    ev("on_tap", "On click or touch", "Once for every touch of the screen or click", {out("x", "X", P::Number), out("y", "Y", P::Number)});
    ev("on_collision_enter", "On hit", "When it begins to touch another object", {out("other", "Other", P::Object)});
    ev("on_collision_exit", "On contact end", "When it stops touching another object", {out("other", "Other", P::Object)});
    ev("on_trigger_enter", "On zone enter", "When something comes into this trigger", {out("other", "Other", P::Object)});
    ev("on_trigger_exit", "On zone leave", "When something leaves this trigger", {out("other", "Other", P::Object)});
    ev("on_arrive", "On arrival", "When it has walked to where it was sent (Walk to)");
    ev("on_timer", "Every few seconds", "Again and again", {}, {{"sec", "Seconds", "number", "1"}});
    ev("on_message", "On message", "When somebody sends this message (Send message)", {out("value", "Value", P::Any)}, {{"name", "Message", "text", "go"}});

    group = "Movement";
    act("move", "Move", "Moves the object; metres per second", {obj(), num("x", "X", "0"), num("y", "Y", "0"), num("z", "Z", "0")}, "{target}.x += {x} * self._dt\n{target}.y += {y} * self._dt\n{target}.z += {z} * self._dt");
    act("move_forward", "Move forward", "Where the object looks; metres per second", {obj(), num("speed", "Speed", "3")}, "_f = {target}.forward()\n_s = {speed} * self._dt\n{target}.x += _f[0] * _s\n{target}.y += _f[1] * _s\n{target}.z += _f[2] * _s");
    act("offset", "Change position", "At once, by this much", {obj(), vec("by", "By", "0, 1, 0")}, "_v = {by}\n{target}.x += _v[0]\n{target}.y += _v[1]\n{target}.z += _v[2]");
    act("set_position", "Set position", "Puts the object at a point", {obj(), vec("at", "At", "0, 1, 0")}, "_v = {at}\n{target}.x = _v[0]\n{target}.y = _v[1]\n{target}.z = _v[2]");
    act("glide_to", "Glide to", "Moves there smoothly, then goes on", {obj(), vec("to", "To", "0, 1, 0"), num("sec", "Seconds", "1")},
        "_g{#} = {target}\n_a{#} = (_g{#}.x, _g{#}.y, _g{#}.z)\n_b{#} = {to}\n_l{#} = max(0.001, {sec})\n_t{#} = 0.0\nwhile _t{#} < 1:\n    yield 0\n    _t{#} = min(1, _t{#} + self._dt / _l{#})\n    _k{#} = _t{#} * _t{#} * (3 - 2 * _t{#})\n"
        "    _g{#}.x = _a{#}[0] + (_b{#}[0] - _a{#}[0]) * _k{#}\n    _g{#}.y = _a{#}[1] + (_b{#}[1] - _a{#}[1]) * _k{#}\n    _g{#}.z = _a{#}[2] + (_b{#}[2] - _a{#}[2]) * _k{#}", {}, {}, {}, true);
    act("rotate", "Rotate", "Degrees per second", {obj(), num("x", "X", "0"), num("y", "Y", "90"), num("z", "Z", "0")}, "{target}.rx += {x} * self._dt\n{target}.ry += {y} * self._dt\n{target}.rz += {z} * self._dt");
    act("turn", "Turn", "At once, by degrees around the vertical axis", {obj(), num("by", "By", "15")}, "{target}.ry += {by}");
    act("set_rotation", "Set rotation", "Degrees", {obj(), vec("to", "To")}, "_v = {to}\n{target}.rx = _v[0]\n{target}.ry = _v[1]\n{target}.rz = _v[2]");
    act("look_at", "Look at", "Turns towards another object", {obj(), Pin{"at", "At", P::Object, "", ""}}, "_o = {at}\nif _o:\n    {target}.look_at(_o.x, _o.y, _o.z)");
    act("set_scale", "Set size", "", {obj(), vec("to", "To", "1, 1, 1")}, "_v = {to}\n{target}.sx = _v[0]\n{target}.sy = _v[1]\n{target}.sz = _v[2]");

    group = "Physics";
    act("jump", "Jump", "Only when it stands on the ground (dynamic body or character)", {obj(), num("speed", "Speed", "6")}, "if {target}.on_ground:\n    {target}.vy = {speed}");
    act("push", "Push", "Adds speed", {obj(), vec("by", "By", "0, 5, 0")}, "_v = {by}\n{target}.push(_v[0], _v[1], _v[2])");
    act("impulse", "Impulse", "A push that depends on the mass", {obj(), vec("by", "By", "0, 5, 0")}, "_v = {by}\n{target}.impulse(_v[0], _v[1], _v[2])");
    act("force", "Force", "Pushes as long as it runs every frame", {obj(), vec("by", "By", "0, 20, 0")}, "_v = {by}\n{target}.force(_v[0], _v[1], _v[2])");
    act("set_velocity", "Set velocity", "", {obj(), vec("to", "To")}, "_v = {to}\n{target}.vx = _v[0]\n{target}.vy = _v[1]\n{target}.vz = _v[2]");
    act("walk", "Walk", "Speed over the ground, keeps falling and jumping (character)", {obj(), num("x", "X", "0"), num("z", "Z", "0")}, "{target}.vx = {x}\n{target}.vz = {z}");
    act("explode", "Explosion", "Throws everything around away from a point", {vec("at", "At"), num("radius", "Radius", "6"), num("speed", "Speed", "12")}, "_v = {at}\nexplode(_v[0], _v[1], _v[2], radius={radius}, speed={speed})");
    act("shatter", "Break into pieces", "Its pieces fall as bodies of their own", {obj(), num("pieces", "Pieces", "12"), num("force", "Force", "3"), num("life", "Gone after (s), 0 never", "5")}, "_o = {target}\nif _o:\n    _o.shatter(int({pieces}), force={force}, life={life})");
    act("raycast", "Ray", "What is in this direction?", {vec("from", "From"), vec("dir", "Direction", "0, -1, 0"), num("max", "Length", "100")},
        "_v = {from}\n_w = {dir}\n_h = raycast(_v[0], _v[1], _v[2], _w[0], _w[1], _w[2], {max}, ignore=self.entity)\n{.hit} = _h is not None\n{.object} = _h[\"entity\"] if _h else None\n{.point} = (_h[\"x\"], _h[\"y\"], _h[\"z\"]) if _h else _v\n{.distance} = _h[\"distance\"] if _h else {max}",
        {}, {out("hit", "Hit", P::Bool), out("object", "Object", P::Object), out("point", "Point", P::Vector), out("distance", "Distance", P::Number)});
    act("ragdoll", "Ragdoll", "A figure falls: physics moves its bones", {obj(), num("strength", "Muscles 0–1", "0"), vec("push", "Push", "0, 0, 0")}, "if getattr({target}, \"model\", None):\n    {target}.ragdoll(strength={strength}, push={push})");
    act("get_up", "Get up", "The figure goes back to its animation", {obj(), num("fade", "Blend (s)", "0.5")}, "if getattr({target}, \"model\", None):\n    {target}.get_up(fade={fade})");
    act("drive", "Drive", "A car made with car() in a script", {obj(), num("throttle", "Gas", "1"), num("steer", "Steer", "0"), num("brake", "Brake", "0")}, "{target}.drive({throttle}, {steer}, {brake})");
    act("set_gravity", "World gravity", "", {num("g", "Metres per second²", "9.81")}, "gravity({g})");

    group = "Finding the way";
    act("navigation", "Prepare paths", "Looks where one can walk in the whole scene; once at the start, again after walls have changed", {}, "navigation()");
    act("walk_to", "Walk to point", "Finds the way around walls; On arrival comes when it is there", {obj(), vec("to", "To"), num("speed", "Speed", "3")}, "if not navigation_ready():\n    navigation()\n{.found} = {target}.walk_to({to}, {speed})", {}, {out("found", "There is a way", P::Bool)});
    act("follow", "Walk to object", "Follows it around walls until it is there", {obj(), Pin{"at", "Object", P::Object, "", ""}, num("speed", "Speed", "3"), num("stop", "Distance", "1.2")},
        "if not navigation_ready():\n    navigation()\n_o = {at}\n{.found} = False\nif _o and _o is not {target}:\n    {.found} = {target}.walk_to(_o, {speed}, stop={stop})", {}, {out("found", "There is a way", P::Bool)});
    act("stop_walking", "Stop walking", "", {obj()}, "{target}.stop_walking()");
    val("is_walking", "Is walking", "", {obj()}, {out("yes", "Yes", P::Bool, "{target}.is_walking()")});

    group = "Saved games";
    act("save_value", "Save value", "Kept until the next start of the game", {text("name", "Name", "best"), any("value", "Value", "0")}, "save_game({name}, {value})");
    act("load_value", "Load value", "", {text("name", "Name", "best"), any("default", "If there is none", "0")}, "{.value} = load_game({name}, {default})", {}, {out("value", "Value", P::Any)});
    act("save_scene", "Save scene state", "All objects as they are now", {text("name", "Name", "slot 1")}, "save_game({name}, scene_state())");
    act("load_scene_state", "Restore scene state", "All objects as they were saved", {text("name", "Name", "slot 1")}, "_v = load_game({name})\nif _v:\n    restore_scene(_v)");

    group = "Appearance";
    act("set_color", "Set color", "", {obj(), text("color", "Color", "#ff8a3d", "color")}, "{target}.color = {color}");
    act("set_visible", "Show or hide", "", {obj(), yes("on", "Visible", "true")}, "{target}.visible = {on}");
    act("set_glow", "Set glow", "", {obj(), num("power", "Strength", "2")}, "{target}.emissive = {power}");
    act("set_texture", "Set texture", "", {obj(), text("file", "Picture", "", "asset:image")}, "{target}.texture = {file}");
    act("reach", "Reach", "The hand of a figure goes to an object; without one it lets go", {obj(), text("bone", "Bone", ""), Pin{"at", "Object", P::Object, "", ""}, num("weight", "Weight 0–1", "1")}, "_o = {at}\nif {bone} in ({target}.bones() if getattr({target}, \"model\", None) else []) and _o is not {target}:\n    {target}.reach({bone}, _o, {weight})");
    act("look_with", "Turn head", "The head of a figure looks at an object; without one it lets go", {obj(), text("bone", "Bone", ""), Pin{"at", "Object", P::Object, "", ""}}, "_o = {at}\nif {bone} in ({target}.bones() if getattr({target}, \"model\", None) else []) and _o is not {target}:\n    {target}.look_with({bone}, _o)");
    act("play_anim", "Play animation", "Of a 3D model", {obj(), text("clip", "Animation", "Walk"), num("fade", "Blend (s)", "0.25")}, "if getattr({target}, \"model\", None):\n    {target}.play({clip}, fade={fade})");
    act("burst", "Smoke, fire, explosion", "An effect at a point, once", {vec("at", "At"), text("kind", "Effect", "explosion"), num("size", "Size", "1")}, "_v = {at}\nburst({kind}, _v[0], _v[1], _v[2], size={size})");
    act("emit", "Particles", "A burst at a point", {vec("at", "At"), num("count", "Count", "30"), text("color", "Color", "#ffcc33", "color"), num("speed", "Speed", "3")}, "_v = {at}\nemit(_v[0], _v[1], _v[2], count=int({count}), color={color}, speed={speed})");
    act("label", "Screen text", "Text on the screen that stays until it is changed; an empty one goes away", {text("name", "Which", "score"), any("text", "Text", "Hello!"), num("x", "X", "14"), num("y", "Y", "14"), num("size", "Size", "20"), text("color", "Color", "#ffffff", "color")}, "label({name}, str({text}), {x}, {y}, {size}, {color})");
    act("camera_follow", "Camera follows", "", {obj(), num("distance", "Distance", "8"), num("height", "Height", "4")}, "camera_follow({target}, distance={distance}, height={height})");
    act("camera", "Camera", "Where it is and what it looks at", {vec("at", "At", "0, 5, 10"), vec("to", "Looks at"), num("fov", "Angle", "60")}, "_v = {at}\n_w = {to}\ncamera(_v[0], _v[1], _v[2], _w[0], _w[1], _w[2], fov={fov})");

    group = "Sound";
    act("play_sound", "Play sound", "A file of the project", {text("file", "File", "", "asset:sound"), num("volume", "Volume", "1")}, "play_sound({file}, volume={volume})");
    act("sfx", "Sound effect", "Built in", {text("name", "Effect", "coin", "choice:jump|coin|hit|boom|win|lose|pew|power")}, "sfx({name})");
    act("play_music", "Play music", "A file, again and again", {text("file", "File", "", "asset:sound"), num("volume", "Volume", "0.6")}, "play_music({file}, volume={volume})");

    group = "World";
    act("spawn_shape", "Make object", "", {text("shape", "Shape", "cube", "choice:cube|sphere|cylinder|cone|capsule|torus|pyramid|plane"), vec("at", "At", "0, 3, 0"), num("size", "Size", "1"), text("color", "Color", "#ff8a3d", "color"), text("body", "Body", "dynamic", "choice:none|static|dynamic|kinematic")},
        "_v = {at}\n{.object} = spawn({shape}, _v[0], _v[1], _v[2], size={size}, color={color}, body={body})", {}, {out("object", "Object", P::Object)});
    act("spawn_prefab", "Make prefab", "", {text("prefab", "Prefab", "", "asset:prefab"), vec("at", "At", "0, 1, 0")}, "_v = {at}\n{.object} = spawn_prefab({prefab}, _v[0], _v[1], _v[2])", {}, {out("object", "Object", P::Object)});
    act("destroy", "Destroy", "Takes the object away", {obj()}, "_o = {target}\nif _o:\n    _o.destroy()");
    act("send_message", "Send message", "Every object hears it (On message)", {text("name", "Message", "go"), any("value", "Value", "0")}, "broadcast({name}, {value})");
    act("load_scene", "Load scene", "", {text("scene", "Scene", "", "asset:scene")}, "load_scene({scene})");
    act("print", "Print", "In the console", {any("value", "Value", "Hello!")}, "print({value})");

    group = "Flow control";
    act("if", "If", "One of two ways", {yes("cond", "Condition", "true")}, "if {cond}:\n    {>yes}\nelse:\n    {>no}", {}, {}, {exit("yes", "Yes"), exit("no", "No")});
    act("wait", "Wait", "The next steps come later", {num("sec", "Seconds", "1")}, "yield max(0, {sec})", {}, {}, {}, true);
    act("wait_until", "Wait until", "", {yes("cond", "Condition", "true")}, "while not ({cond}):\n    yield 0", {}, {}, {}, true);
    act("repeat", "Repeat", "", {num("times", "Times", "10")}, "for _i{#} in range(int({times})):\n    {.index} = _i{#}\n    {>each}", {}, {out("index", "Index", P::Number)}, {exit("each", "Each time"), exit("then", "Then")});
    act("for", "Count", "From one number to another", {num("from", "From", "1"), num("to", "To", "10"), num("step", "Step", "1")}, "for _i{#} in range(int({from}), int({to}) + 1, max(1, int({step}))):\n    {.index} = _i{#}\n    {>each}", {}, {out("index", "Number", P::Number)}, {exit("each", "Each time"), exit("then", "Then")});
    act("for_each", "For each", "Everything in a list", {list("list", "List")}, "for _i{#} in list({list}):\n    {.item} = _i{#}\n    {>each}", {}, {out("item", "Item", P::Any)}, {exit("each", "Each time"), exit("then", "Then")});
    act("while", "Repeat while", "One round per frame", {yes("cond", "Condition", "true")}, "while {cond}:\n    {>each}\n    yield 0", {}, {}, {exit("each", "Each time"), exit("then", "Then")}, true);
    act("forever", "Forever", "One round per frame", {}, "while True:\n    {>each}\n    yield 0", {}, {}, {exit("each", "Each time")}, true);
    act("sequence", "Sequence", "One after another", {}, "{>*}", {{"count", "Exits", "number", "2"}});
    act("switch", "Switch", "The exit with the same name", {any("value", "Value", "")}, "_s{#} = str({value})\n{>?}", {{"cases", "Cases (a, b, c)", "text", "a, b"}});
    act("do_once", "Do once", "Only the first time", {}, "if not self._once{#}:\n    self._once{#} = True\n    {>then}");
    act("flip_flop", "Flip flop", "The first way, then the second, then the first…", {}, "self._flip{#} = not self._flip{#}\nif self._flip{#}:\n    {>a}\nelse:\n    {>b}", {}, {}, {exit("a", "A"), exit("b", "B")});
    act("random_way", "Random way", "", {}, "if random.random() < 0.5:\n    {>a}\nelse:\n    {>b}", {}, {}, {exit("a", "A"), exit("b", "B")});
    act("timeline", "Timeline", "A number that goes from 0 to 1 in this time, for smooth changes", {num("sec", "Seconds", "1")},
        "_l{#} = max(0.001, {sec})\n_t{#} = 0.0\nwhile _t{#} < 1:\n    _t{#} = min(1, _t{#} + self._dt / _l{#})\n    {.value} = {=curve} and _t{#} * _t{#} * (3 - 2 * _t{#}) or _t{#}\n    {>each}\n    yield 0", {{"curve", "Soft start and end", "bool", "true"}}, {out("value", "Value", P::Number)}, {exit("each", "Every frame"), exit("then", "Finished")}, true);

    group = "Variables";
    act("set_var", "Set variable", "", {any("value", "Value", "0")}, "self.v_{@name} = {value}", {{"name", "Variable", "var", "points"}});
    act("change_var", "Change variable", "Adds; a negative number takes away", {num("by", "By", "1")}, "self.v_{@name} += {by}", {{"name", "Variable", "var", "points"}});
    val("get_var", "Variable", "", {}, {out("value", "", P::Any, "self.v_{@name}")}, {{"name", "Variable", "var", "points"}});
    act("set_prop", "Set property", "Any field of an object", {obj(), any("value", "Value", "0")}, "{target}.{@name} = {value}", {{"name", "Property", "text", "health"}});
    val("get_prop", "Property", "Any field of an object", {obj()}, {out("value", "", P::Any, "getattr({target}, {=name}, 0)")}, {{"name", "Property", "text", "health"}});

    group = "Lists";
    val("list_new", "Empty list", "", {}, {out("list", "", P::List, "[]")});
    act("list_add", "Add to list", "", {list("list", "List"), any("item", "Item", "0")}, "{list}.append({item})");
    act("list_remove", "Remove from list", "", {list("list", "List"), any("item", "Item", "0")}, "if {item} in {list}:\n    {list}.remove({item})");
    act("list_clear", "Clear list", "", {list("list", "List")}, "{list}.clear()");
    val("list_item", "Item of list", "The first one is 0", {list("list", "List"), num("index", "Index", "0")}, {out("item", "", P::Any, "_item({list}, {index})")});
    val("list_len", "Length of list", "", {list("list", "List")}, {out("n", "", P::Number, "len({list})")});
    val("list_has", "Is in list", "", {list("list", "List"), any("item", "Item", "0")}, {out("yes", "", P::Bool, "({item} in {list})")});
    val("list_pick", "Random item", "", {list("list", "List")}, {out("item", "", P::Any, "_pick({list})")});

    group = "Numbers";
    val("number", "Number", "", {}, {out("v", "", P::Number, "{=v}")}, {{"v", "", "number", "1"}});
    val("math", "Calculate", "", {num("a", "A", "0"), num("b", "B", "1")}, {out("v", "", P::Number, "_math({=op}, {a}, {b})")}, {{"op", "", "choice:+|-|*|/|%|^|min|max", "+"}});
    val("function", "Function", "", {num("a", "", "0")}, {out("v", "", P::Number, "_fn({=fn}, {a})")}, {{"fn", "", "choice:round|floor|ceil|abs|sqrt|sin|cos|negative|sign", "round"}});
    val("clamp", "Keep between", "", {num("a", "Value", "0"), num("lo", "Low", "0"), num("hi", "High", "1")}, {out("v", "", P::Number, "max({lo}, min({hi}, {a}))")});
    val("lerp", "Between", "A when T is 0, B when T is 1", {num("a", "A", "0"), num("b", "B", "1"), num("t", "T", "0.5")}, {out("v", "", P::Number, "_lerp({a}, {b}, {t})")});
    val("random", "Random number", "", {num("lo", "From", "0"), num("hi", "To", "10")}, {out("v", "", P::Number, "random.uniform({lo}, {hi})")});
    val("random_int", "Random whole number", "Both ends included", {num("lo", "From", "1"), num("hi", "To", "6")}, {out("v", "", P::Number, "random.randint(int({lo}), int({hi}))")});
    val("time", "Time", "Seconds since the start, and of the last frame", {}, {out("now", "Now", P::Number, "time()"), out("dt", "Frame", P::Number, "self._dt")});

    group = "Logic";
    val("compare", "Compare", "", {any("a", "A", "0"), any("b", "B", "0")}, {out("yes", "", P::Bool, "({a} {@@op} {b})")}, {{"op", "", "choice:==|!=|<|>|<=|>=", ">"}});
    val("logic", "And / or", "", {yes("a", "A", "true"), yes("b", "B", "true")}, {out("yes", "", P::Bool, "({a} {@@op} {b})")}, {{"op", "", "choice:and|or", "and"}});
    val("not", "Not", "", {yes("a", "", "false")}, {out("yes", "", P::Bool, "(not {a})")});
    val("bool", "Boolean", "", {}, {out("v", "", P::Bool, "{=v}")}, {{"v", "", "bool", "true"}});
    val("choose", "Choose", "A when the condition is true, otherwise B", {yes("cond", "Condition", "true"), any("a", "A", "1"), any("b", "B", "0")}, {out("v", "", P::Any, "({a} if {cond} else {b})")});

    group = "Vectors";
    val("vec", "Vector", "", {num("x", "X", "0"), num("y", "Y", "0"), num("z", "Z", "0")}, {out("v", "", P::Vector, "({x}, {y}, {z})")});
    val("vec_parts", "Parts of vector", "", {vec("v", "")}, {out("x", "X", P::Number, "{v}[0]"), out("y", "Y", P::Number, "{v}[1]"), out("z", "Z", P::Number, "{v}[2]")});
    val("vec_math", "Add vectors", "", {vec("a", "A"), vec("b", "B")}, {out("v", "", P::Vector, "_vec({=op}, {a}, {b})")}, {{"op", "", "choice:+|-", "+"}});
    val("vec_scale", "Scale vector", "", {vec("a", ""), num("k", "By", "2")}, {out("v", "", P::Vector, "_scaled({a}, {k})")});
    val("vec_length", "Length of vector", "", {vec("a", "")}, {out("v", "", P::Number, "_length({a})")});
    val("vec_dir", "Direction", "From A to B, length 1", {vec("a", "A"), vec("b", "B")}, {out("v", "", P::Vector, "_direction({a}, {b})")});

    group = "Text";
    val("text", "Text", "", {}, {out("v", "", P::Text, "{=v}")}, {{"v", "", "text", ""}});
    val("join", "Join texts", "", {any("a", "A", "Points: "), any("b", "B", "")}, {out("v", "", P::Text, "(str({a}) + str({b}))")});
    val("text_length", "Length of text", "", {text("a", "", "")}, {out("v", "", P::Number, "len(str({a}))")});
    val("text_has", "Text contains", "", {text("a", "Text", ""), text("b", "Contains", "")}, {out("v", "", P::Bool, "(str({b}) in str({a}))")});
    val("to_number", "Text to number", "0 when it is not a number", {text("a", "", "0")}, {out("v", "", P::Number, "_number({a})")});

    group = "Objects";
    val("self", "This object", "", {}, {out("object", "", P::Object, "self.entity")});
    val("find", "Find object", "By its name", {text("name", "Name", "Player")}, {out("object", "", P::Object, "find({name})")});
    val("with_tag", "Objects with tag", "", {text("tag", "Tag", "enemy")}, {out("list", "", P::List, "with_tag({tag})")});
    val("nearest", "Nearest with tag", "", {text("tag", "Tag", "enemy")}, {out("object", "", P::Object, "_nearest(self.entity, {tag})")});
    val("exists", "Exists?", "", {Pin{"object", "", P::Object, "", ""}}, {out("yes", "", P::Bool, "({object} is not None)")});
    val("position", "Position of", "", {obj("object", "")}, {out("v", "", P::Vector, "_position({object})")});
    val("rotation", "Rotation of", "", {obj("object", "")}, {out("v", "", P::Vector, "_rotation({object})")});
    val("velocity", "Velocity of", "", {obj("object", "")}, {out("v", "", P::Vector, "_velocity({object})")});
    val("forward", "Forward of", "The direction it looks", {obj("object", "")}, {out("v", "", P::Vector, "{object}.forward()")});
    val("distance", "Distance", "Between two objects", {obj("a", "A"), Pin{"b", "B", P::Object, "", ""}}, {out("v", "", P::Number, "_distance({a}, {b})")});
    val("on_ground", "On the ground?", "", {obj("object", "")}, {out("yes", "", P::Bool, "bool({object}.on_ground)")});
    val("touching", "Touching?", "", {obj("a", "A"), Pin{"b", "B", P::Object, "", ""}}, {out("yes", "", P::Bool, "_touching({a}, {b})")});
    val("name_of", "Name of", "And its tag", {obj("object", "")}, {out("name", "Name", P::Text, "{object}.name"), out("tag", "Tag", P::Text, "{object}.tag")});

    group = "Input";
    val("key_held", "Key held?", "", {text("key", "", "space", "key")}, {out("yes", "", P::Bool, "bool(key({key}))")});
    val("axis", "Arrows or stick", "-1 to 1, also WASD and the touch pad", {}, {out("x", "X", P::Number, "_axis()[0]"), out("y", "Y", P::Number, "_axis()[1]")});
    val("pointer", "Finger or mouse", "Where the screen is touched", {}, {out("down", "Down", P::Bool, "(len(touches()) > 0)"), out("x", "X", P::Number, "_pointer(0)"), out("y", "Y", P::Number, "_pointer(1)")});

    group = "Code";
    act("code", "VX code", "Lines of VX; a, b and c are the inputs, set result for the output", {any("a", "a", "0"), any("b", "b", "0"), any("c", "c", "0")}, "a, b, c, result = {a}, {b}, {c}, None\n{!code}\n{.result} = result", {{"code", "", "code", "result = a + b"}}, {out("result", "result", P::Any)});
    val("expression", "Expression", "One line of VX with a, b and c", {any("a", "a", "0"), any("b", "b", "0"), any("c", "c", "0")}, {out("v", "", P::Any, "(lambda a, b, c: ({!code}))({a}, {b}, {c})")}, {{"code", "", "text", "a * b + c"}});

    group = "Functions";
    d.push_back({"call", "Call", group, "Runs a function of this blueprint", NodeDef::Action, {next}, {}, {}, {{"name", "Function", "function", ""}}, "", false, false});
    d.push_back({"fn_entry", "Function", group, "", NodeDef::Event, {next}, {}, {}, {}, "", false, false});
    d.push_back({"fn_return", "Return", group, "The end of the function and its results", NodeDef::Action, {}, {}, {}, {}, "", false, false});
    return d;
}

/** Small helpers in VX; a class gets those that it uses. */
const std::pair<const char*, const char*> HELPERS[] = {
    {"_item(", "def _item(l, i):\n    i = int(i)\n    return l[i] if l and -len(l) <= i < len(l) else None\n"},
    {"_pick(", "def _pick(l):\n    return random.choice(l) if l else None\n"},
    {"_math(", "def _math(op, a, b):\n    if op == \"+\": return a + b\n    if op == \"-\": return a - b\n    if op == \"*\": return a * b\n    if op == \"/\": return a / b if b != 0 else 0\n    if op == \"%\": return a % b if b != 0 else 0\n    if op == \"^\": return a ** b\n    return min(a, b) if op == \"min\" else max(a, b)\n"},
    {"_fn(", "def _fn(f, a):\n    if f == \"sin\": return math.sin(math.radians(a))\n    if f == \"cos\": return math.cos(math.radians(a))\n    if f == \"sqrt\": return math.sqrt(max(0, a))\n    if f == \"negative\": return -a\n    if f == \"sign\": return (a > 0) - (a < 0)\n    return {\"round\": round, \"floor\": math.floor, \"ceil\": math.ceil, \"abs\": abs}[f](a)\n"},
    {"_lerp(", "def _lerp(a, b, t):\n    return a + (b - a) * t\n"},
    {"_vec(", "def _vec(op, a, b):\n    k = 1 if op == \"+\" else -1\n    return (a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k)\n"},
    {"_scaled(", "def _scaled(a, k):\n    return (a[0] * k, a[1] * k, a[2] * k)\n"},
    {"_length(", "def _length(a):\n    return math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])\n"},
    {"_direction(", "def _direction(a, b):\n    d = (b[0] - a[0], b[1] - a[1], b[2] - a[2])\n    l = math.sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2])\n    return (d[0] / l, d[1] / l, d[2] / l) if l > 0 else (0, 0, 0)\n"},
    {"_number(", "def _number(s):\n    try:\n        return float(s)\n    except (ValueError, TypeError):\n        return 0\n"},
    {"_position(", "def _position(o):\n    return (o.x, o.y, o.z) if o else (0, 0, 0)\n"},
    {"_rotation(", "def _rotation(o):\n    return (o.rx, o.ry, o.rz) if o else (0, 0, 0)\n"},
    {"_velocity(", "def _velocity(o):\n    return (o.vx, o.vy, o.vz) if o else (0, 0, 0)\n"},
    {"_distance(", "def _distance(a, b):\n    return a.distance(b) if a and b else 1000000\n"},
    {"_touching(", "def _touching(a, b):\n    return bool(a and b and a.touching(b))\n"},
    {"_nearest(", "def _nearest(me, tag):\n    best = None\n    for o in with_tag(tag):\n        if o is not me and (best is None or me.distance(o) < me.distance(best)):\n            best = o\n    return best\n"},
    {"_axis(", "def _axis():\n    p = pad()\n    x = (1 if key(\"right\") or key(\"d\") else 0) - (1 if key(\"left\") or key(\"a\") else 0)\n    y = (1 if key(\"up\") or key(\"w\") else 0) - (1 if key(\"down\") or key(\"s\") else 0)\n    return (max(-1, min(1, x + p[\"x\"])), max(-1, min(1, y + p[\"y\"])))\n"},
    {"_pointer(", "def _pointer(i):\n    t = touches()\n    return t[0][i] if t else 0\n"},
};

std::string quoted(const std::string& s) {
    std::string out = "\"";
    for (char c : s) { if (c == '"' || c == '\\') out += '\\'; if (c == '\n') { out += "\\n"; continue; } if (c == '\r') continue; out += c; }
    return out + "\"";
}
std::string number(double x) {
    if (!std::isfinite(x)) return "0";
    if (x == std::floor(x) && std::fabs(x) < 1e15) return std::to_string((long long)x);
    std::ostringstream o;
    o.precision(12);
    o << x;
    return o.str();
}
bool numeric(const std::string& s, double& v) {
    if (s.empty()) return false;
    size_t used = 0;
    try { v = std::stod(s, &used); } catch (...) { return false; }
    while (used < s.size() && s[used] == ' ') used++;
    return used == s.size() && std::isfinite(v);
}
std::string ident(const std::string& s) {
    std::string o;
    for (unsigned char c : s) o += (std::isalnum(c) && c < 128) || c == '_' ? (char)c : '_';
    if (o.empty() || std::isdigit((unsigned char)o[0])) o = "v_" + o;
    return o;
}
/** A value typed into a field as a VX expression of this type. */
std::string literal(PinType t, const std::string& kind, const Json& v, const std::string& def) {
    double x = 0;
    if (t == P::Number || kind == "number") return v.isNum() ? number(v.num()) : numeric(v.isStr() ? v.str() : def, x) ? number(x) : "0";
    if (t == P::Bool || kind == "bool") return (v.isBool() ? v.boolean() : (v.isStr() ? v.str() : def) == "true") ? "True" : "False";
    if (t == P::Vector) {
        double p[3] = {0, 0, 0};
        if (v.isArr() && v.size() == 3) for (size_t i = 0; i < 3; i++) p[i] = v[i].num();
        else { std::stringstream s(v.isStr() ? v.str() : def); for (double& q : p) { std::string w; if (!std::getline(s, w, ',')) break; if (numeric(w, x)) q = x; } }
        return "(" + number(p[0]) + ", " + number(p[1]) + ", " + number(p[2]) + ")";
    }
    if (t == P::Object) return def == "self" ? "self.entity" : "None";
    if (t == P::List) return "[]";
    if (v.isNum()) return number(v.num());
    if (v.isBool()) return v.boolean() ? "True" : "False";
    const std::string s = v.isStr() ? v.str() : def;
    if (t == P::Any && numeric(s, x)) return number(x);                    // a number typed into a field for anything is a number
    return quoted(s);
}
bool allowed(const std::string& kind, const std::string& v) {            // is it one of the choices?
    if (kind.rfind("choice:", 0) != 0) return true;
    return ("|" + kind.substr(7) + "|").find("|" + v + "|") != std::string::npos;
}

struct Failed { std::string why; };

/** What the two shapes of programs give to the common part: expressions of inputs and the steps after an exit. */
struct Step {
    const NodeDef& d;
    const Json& node;                                       // "in", "params"
    std::string id;
    bool local = false;                                     // inside a function: outputs are local variables
    std::function<std::string(const Pin&)> input;
    std::function<void(const std::string& exit, int indent, std::vector<std::string>& lines)> body;
};

std::string store(const std::string& id, const std::string& out, bool local) { return (local ? "_o" : "self._o") + id + "_" + ident(out); }

std::string fill(const std::string& code, const Step& s) {
    std::string r;
    for (size_t i = 0; i < code.size();) {
        if (code[i] != '{') { r += code[i++]; continue; }
        const size_t e = code.find('}', i);
        const std::string k = e == std::string::npos ? "" : code.substr(i + 1, e - i - 1);
        // braces of VX itself (dictionaries in helpers) are not used in the codes of nodes
        i = e == std::string::npos ? code.size() : e + 1;
        if (k == "#") { r += s.id; continue; }
        if (k[0] == '.') { r += store(s.id, k.substr(1), s.local); continue; }
        if (k[0] == '=' || k[0] == '@' || k[0] == '!') {
            const bool raw = k.rfind("@@", 0) == 0;
            const std::string name = k.substr(raw ? 2 : 1);
            for (const Param& p : s.d.params) if (p.id == name) {
                const Json& v = s.node["params"][name];
                std::string t = v.isStr() ? v.str() : p.def;
                if (!allowed(p.kind, t)) t = p.def;
                r += k[0] == '!' ? t : raw ? t : k[0] == '@' ? ident(t) : literal(P::Text, p.kind, p.kind.rfind("choice:", 0) == 0 ? Json(t) : v, p.def);
            }
            continue;
        }
        for (const Pin& p : s.d.ins) if (p.id == k) r += s.input(p);
    }
    return r;
}

/** The lines of one action with everything that belongs to it. */
void emitStep(const Step& s, int indent, std::vector<std::string>& L) {
    const std::string pad((size_t)indent * 4, ' ');
    bool bodies = false;
    std::set<std::string> used;
    std::stringstream code(s.d.code);
    for (std::string line; std::getline(code, line);) {
        size_t sp = line.find_first_not_of(' ');
        if (sp == std::string::npos) continue;
        const int in = indent + (int)sp / 4;
        if (line.compare(sp, 2, "{>") == 0) {
            bodies = true;
            const std::string x = line.substr(sp + 2, line.size() - sp - 3);
            if (x == "*") { for (const Pin& p : s.d.execOuts) s.body(p.id, in, L); used.insert("*"); continue; }
            if (x == "?") {                                 // the exits of a switch
                bool first = true;
                for (const Pin& p : s.d.execOuts) {
                    if (p.id == "else") continue;
                    L.push_back(std::string((size_t)in * 4, ' ') + (first ? "if" : "elif") + " _s" + s.id + " == " + quoted(p.name) + ":");
                    const size_t n = L.size();
                    s.body(p.id, in + 1, L);
                    if (L.size() == n) L.push_back(std::string((size_t)(in + 1) * 4, ' ') + "pass");
                    first = false;
                }
                if (!first) L.push_back(std::string((size_t)in * 4, ' ') + "else:");
                const size_t n = L.size();
                s.body("else", first ? in : in + 1, L);
                if (L.size() == n && !first) L.push_back(std::string((size_t)(in + 1) * 4, ' ') + "pass");
                used.insert("*");
                continue;
            }
            used.insert(x);
            const size_t n = L.size();
            s.body(x, in, L);
            if (L.size() == n) L.push_back(std::string((size_t)in * 4, ' ') + "pass");
            continue;
        }
        if (line.compare(sp, 2, "{!") == 0) {               // lines written by the user
            std::stringstream own(fill(line, s));
            for (std::string l; std::getline(own, l);) if (l.find_first_not_of(" \t\r") != std::string::npos) L.push_back(pad + l);
            continue;
        }
        L.push_back(pad + fill(line, s));
    }
    if (!s.d.execOuts.empty() && !used.count("*")) {
        const std::string last = s.d.execOuts.back().id;    // the exit that goes on after loops
        if (!bodies) s.body(s.d.execOuts[0].id, indent, L);
        else if (!used.count(last)) s.body(last, indent, L);
    }
}

/** The class around the steps: the same for both shapes. */
struct Program {
    std::vector<std::string> init, start, update, methods;
    std::map<std::string, std::vector<std::string>> handlers;
    std::set<std::string> onceNames;
    bool coroutines = false;

    void event(const std::string& type, const std::string& id, const Json& params, const NodeDef& d, std::vector<std::string> body, bool waits, bool trace) {
        std::string pre = trace ? "        _trace(" + id + ")" : "";
        if (body.empty() && !trace) return;
        const std::string m = "_e" + id;
        methods.push_back("    def " + m + "(self):");
        if (trace) methods.push_back(pre);
        for (auto& l : body) methods.push_back(l);
        if (body.empty()) methods.push_back("        pass");
        methods.push_back("");
        std::string go = "self." + m + "()";
        if (waits) { go = "self._run(" + go + ")"; coroutines = true; }
        auto param = [&](const char* k) { for (const Param& p : d.params) if (p.id == k) return literal(P::Text, p.kind, params[k], p.def); return std::string("None"); };
        auto keep = [&](const char* out, const std::string& v) { return "        " + store(id, out, false) + " = " + v; };
        const std::string flag = "self._k" + id;
        if (type == "on_start") { start.push_back("        " + go); return; }
        if (type == "on_update") {
            update.push_back(keep("dt", "dt"));
            if (waits) {                                    // not again while the last one still waits
                init.push_back("        self._busy" + id + " = None");
                update.push_back("        if self._busy" + id + " not in self._live:");
                update.push_back("            self._busy" + id + " = self." + m + "()");
                update.push_back("            self._run(self._busy" + id + ")");
            } else update.push_back("        " + go);
            return;
        }
        if (type == "on_key") { update.push_back("        if key(" + param("key") + "):"); update.push_back("            " + go); return; }
        if (type == "on_key_press" || type == "on_key_release") {
            init.push_back("        " + flag + " = False");
            update.push_back("        _k = bool(key(" + param("key") + "))");
            update.push_back(std::string("        if ") + (type == "on_key_press" ? "_k and not " + flag : flag + " and not _k") + ":");
            update.push_back("            " + go);
            update.push_back("        " + flag + " = _k");
            return;
        }
        if (type == "on_tap") {
            update.push_back("        for _p in taps():");
            update.push_back("    " + keep("x", "_p[0]"));
            update.push_back("    " + keep("y", "_p[1]"));
            update.push_back("            " + go);
            return;
        }
        if (type == "on_timer") {
            init.push_back("        " + flag + " = 0.0");
            update.push_back("        " + flag + " += dt");
            update.push_back("        if " + flag + " >= max(0.001, " + param("sec") + "):");
            update.push_back("            " + flag + " = 0.0");
            update.push_back("            " + go);
            return;
        }
        if (type == "on_message") {
            auto& h = handlers["on_message(self, name, value)"];
            h.push_back("        if name == " + param("name") + ":");
            h.push_back("    " + keep("value", "value"));
            h.push_back("            " + go);
            return;
        }
        if (type == "on_arrive") { handlers["on_arrive(self)"].push_back("        " + go); return; }
        auto& h = handlers[type + "(self, other)"];
        h.push_back(keep("other", "other"));
        h.push_back("        " + go);
    }

    std::string text(const std::string& name, const Json& variables) {
        std::ostringstream o;
        std::ostringstream c;
        c << "class " << className(name) << "(Behaviour):\n    def start(self):\n        self._dt = 0.016\n";
        if (coroutines) c << "        self._live = []\n        self._sleep = []\n";
        std::set<std::string> have;
        for (const Json& v : variables.items()) {
            const std::string n = ident(v["name"].str("points"));
            if (!have.insert(n).second) continue;
            const P t = typeFrom(v["type"].str("number"));
            const std::string value = literal(t, "", v["value"], t == P::Number ? "0" : t == P::Bool ? "false" : "");
            c << "        self.v_" << n << " = " << (v["public"].boolean(false) ? "getattr(self.entity, " + quoted(v["name"].str()) + ", " + value + ")" : value) << "\n";
        }
        for (const std::string& l : init) c << l << "\n";
        for (const std::string& l : start) c << l << "\n";
        c << "\n    def update(self, dt):\n        self._dt = dt\n";
        if (coroutines) c << "        if self._live:\n            self._wake(dt)\n";
        for (const std::string& l : update) c << l << "\n";
        c << "\n";
        for (auto& [h, body] : handlers) { c << "    def " << h << ":\n"; for (const std::string& l : body) c << l << "\n"; c << "\n"; }
        for (const std::string& l : methods) c << l << "\n";
        if (coroutines) c << "    def _run(self, steps):\n        try:\n            wait = next(steps)\n        except StopIteration:\n            return\n        self._live.append(steps)\n        self._sleep.append(wait)\n\n"
                             "    def _wake(self, dt):\n        live, sleep = self._live, self._sleep\n        self._live, self._sleep = [], []\n        for i in range(len(live)):\n            if sleep[i] - dt > 0:\n                self._live.append(live[i])\n                self._sleep.append(sleep[i] - dt)\n            else:\n                self._run(live[i])\n";
        const std::string cls = c.str();
        o << "# Made from \"" << ident(name) << "\": change the picture, not this code.\nimport math\nimport random\n\n";
        std::string help;
        // helpers may use other helpers: look until nothing new comes
        std::set<std::string> in;
        for (bool more = true; more;) {
            more = false;
            for (auto& [call, text] : HELPERS) if (!in.count(call) && (cls.find(call) != std::string::npos || help.find(call) != std::string::npos)) { in.insert(call); help += std::string(text) + "\n"; more = true; }
        }
        o << help << cls;
        return o.str();
    }
};

// ---------------------------------------------------------------------------------------------- blueprints

struct Graph {
    const Json& whole;                                      // with variables and functions
    const Json& g;
    bool trace;
    bool local = false;                                     // a function
    std::map<int, const Json*> nodes;
    std::map<int, NodeDef> defs;
    std::map<std::pair<int, std::string>, std::pair<int, std::string>> to;          // exit → node, and its entry
    std::map<std::pair<int, std::string>, std::pair<int, std::string>> from;        // input → node, and its output
    std::map<int, int> arrivals;                            // wires of execution that come in
    std::set<int> latent;                                   // nodes from which a waiting one can be reached
    std::set<int> apart;                                    // nodes that got a method of their own
    std::vector<int> todo;
    int depth = 0;

    Graph(const Json& w, const Json& gg, bool tr) : whole(w), g(gg), trace(tr) {
        for (const Json& n : g["nodes"].items()) { const int id = (int)n["id"].num(); if (id < 0 || nodes.count(id)) continue; nodes[id] = &n; defs.emplace(id, defOf(whole, n)); }
        for (const Json& l : g["links"].items()) {
            const int f = (int)l["from"].num(-1), t = (int)l["to"].num(-1);
            const std::string o = l["out"].str(), i = l["in"].str();
            if (!nodes.count(f) || !nodes.count(t)) continue;
            bool exec = false;
            for (const Pin& p : defs.at(f).execOuts) exec |= p.id == o;
            if (exec) { if (defs.at(t).kind == NodeDef::Action) { to[{f, o}] = {t, i}; arrivals[t]++; } }
            else from[{t, i}] = {f, o};
        }
        // which chains wait: go backwards from the waiting nodes until nothing changes
        for (auto& [id, d] : defs) if (d.waits) latent.insert(id);
        for (bool more = true; more;) { more = false; for (auto& [e, t] : to) if (latent.count(t.first) && latent.insert(e.first).second) more = true; }
    }
    std::string nid(int id) const { return std::to_string(id); }

    std::string input(int id, const Pin& p) {
        auto it = from.find({id, p.id});
        if (it == from.end()) return literal(p.type, p.kind, (*nodes.at(id))["in"][p.id], p.def);
        return output(it->second.first, it->second.second, p.type);
    }
    std::string output(int id, const std::string& pin, PinType want) {
        const NodeDef& d = defs.at(id);
        const Pin* o = nullptr;
        for (const Pin& p : d.outs) if (p.id == pin) o = &p;
        if (!o) return "None";
        std::string r;
        if (d.kind == NodeDef::Value) {
            if (++depth > 200) throw Failed{"The values of \"" + d.title + "\" go in a circle"};
            const Step s{d, *nodes.at(id), nid(id), local, [&](const Pin& p) { return input(id, p); }, nullptr};
            r = fill(o->def, s);
            depth--;
        } else if (d.type == "fn_entry") r = "p_" + ident(pin);
        else r = store(nid(id), pin, local);
        return want == P::Text && o->type != P::Text && o->type != P::Any ? "str(" + r + ")" : r;
    }

    void go(int id, const std::string& exit, int indent, std::vector<std::string>& L, std::set<int>& way) {
        auto it = to.find({id, exit});
        if (it == to.end()) return;
        const int t = it->second.first;
        const std::string pad((size_t)indent * 4, ' ');
        if (local) {
            if (way.count(t)) throw Failed{"The steps of a function go in a circle"};
        } else if (way.count(t) || arrivals[t] > 1) {       // reached from several places, or from itself: a method of its own
            if (apart.insert(t).second) todo.push_back(t);
            const std::string call = "self._n" + nid(t) + "()";
            if (!latent.count(t)) L.push_back(pad + call);
            else if (way.count(t)) L.push_back(pad + "self._run(" + call + ")");
            else L.push_back(pad + "yield from " + call);
            return;
        }
        step(t, indent, L, way);
    }
    void step(int id, int indent, std::vector<std::string>& L, std::set<int>& way) {
        const NodeDef& d = defs.at(id);
        const Json& n = *nodes.at(id);
        const std::string pad((size_t)indent * 4, ' ');
        if (way.size() > 400) throw Failed{"The blueprint is too long in one piece"};
        way.insert(id);
        if (trace) L.push_back(pad + "_trace(" + nid(id) + ")");
        auto in = [&](const Pin& p) { return input(id, p); };
        if (d.type == "call") {
            std::string args;
            for (const Pin& p : d.ins) args += (args.empty() ? "" : ", ") + in(p);
            const std::string call = "self.f_" + ident(n["params"]["name"].str()) + "(" + args + ")";
            if (d.outs.empty()) L.push_back(pad + call);
            else { std::string left; for (const Pin& p : d.outs) left += store(nid(id), p.id, local) + ", "; L.push_back(pad + left.substr(0, left.size() - (d.outs.size() > 1 ? 2 : 0)) + "= " + call); }
            go(id, "then", indent, L, way);
        } else if (d.type == "fn_return") {
            std::string r;
            for (const Pin& p : d.ins) r += in(p) + ", ";
            L.push_back(pad + (r.empty() ? "return" : "return (" + r.substr(0, r.size() - (d.ins.size() > 1 ? 2 : 0)) + ")"));
        } else {
            const Step s{d, n, nid(id), local, in, [&](const std::string& exit, int ind, std::vector<std::string>& to_) { go(id, exit, ind, to_, way); }};
            emitStep(s, indent, L);
        }
        way.erase(id);
    }
};

void nodeState(const Json& g, std::vector<std::string>& init) {
    for (const Json& n : g["nodes"].items()) {
        const std::string t = n["type"].str(), id = std::to_string((int)n["id"].num());
        if (t == "do_once") init.push_back("        self._once" + id + " = False");
        if (t == "flip_flop") init.push_back("        self._flip" + id + " = False");
        if (const NodeDef* d = def(t)) if (d->kind != NodeDef::Value) for (const Pin& p : d->outs) init.push_back("        " + store(id, p.id, false) + " = None");
    }
}

std::string compileGraph(const std::string& name, const Json& g, bool trace) {
    Program prog;
    nodeState(g, prog.init);
    Graph gr(g, g, trace);
    for (auto& [id, d] : gr.defs) {
        if (d.kind != NodeDef::Event || d.type == "fn_entry") continue;
        std::vector<std::string> body;
        std::set<int> way{id};
        gr.go(id, "then", 2, body, way);
        prog.event(d.type, gr.nid(id), (*gr.nodes.at(id))["params"], d, std::move(body), gr.latent.count(id) > 0, trace);
    }
    while (!gr.todo.empty()) {
        const int id = gr.todo.back();
        gr.todo.pop_back();
        std::vector<std::string> body;
        std::set<int> way;
        gr.step(id, 2, body, way);
        prog.methods.push_back("    def _n" + gr.nid(id) + "(self):");
        prog.methods.insert(prog.methods.end(), body.begin(), body.end());
        prog.methods.push_back("");
        prog.coroutines |= gr.latent.count(id) > 0;
    }
    for (const Json& f : g["functions"].items()) {
        Graph fg(g, f, trace);
        fg.local = true;
        const std::string fn = f["name"].str("function");
        if (!fg.latent.empty()) throw Failed{"Function \"" + fn + "\": a function cannot wait"};
        std::string args, back;
        for (const Json& p : f["inputs"].items()) args += ", p_" + ident(p["name"].str());
        std::vector<std::string> body;
        for (auto& [id, d] : fg.defs) if (d.type == "fn_entry") { std::set<int> way{id}; fg.go(id, "then", 2, body, way); break; }
        for (size_t i = 0; i < f["outputs"].size(); i++) back += "None, ";
        prog.methods.push_back("    def f_" + ident(fn) + "(self" + args + "):");
        prog.methods.insert(prog.methods.end(), body.begin(), body.end());
        prog.methods.push_back(back.empty() ? "        return None" : "        return (" + back + ")");
        prog.methods.push_back("");
    }
    return prog.text(name, g["variables"]);
}

// ---------------------------------------------------------------------------------------------- blocks

struct Blocks {
    int next = 1;
    bool trace;
    Program& prog;

    bool waits(const Json& list) const {
        for (const Json& b : list.items()) {
            const NodeDef* d = def(b["type"].str());
            if (d && (d->waits || d->type == "repeat" || d->type == "for" || d->type == "for_each")) return true;             // loops let the picture be drawn between two rounds
            for (auto& [k, v] : b["bodies"].fields()) if (waits(v)) return true;
        }
        return false;
    }
    std::string value(const NodeDef& d, const Json& b, const std::string& id, int depth) {
        if (depth > 60) throw Failed{"The blocks are nested too deeply"};
        const Step s{d, b, id, false, [&](const Pin& p) { return input(b, p, depth); }, nullptr};
        const std::string which = b["out"].str();
        for (const Pin& o : d.outs) if (o.id == which) return fill(o.def, s);
        return d.outs.empty() ? "None" : fill(d.outs[0].def, s);
    }
    std::string input(const Json& b, const Pin& p, int depth) {
        const Json& v = b["in"][p.id];
        if (!v.isObj() || !v["block"].isObj()) return literal(p.type, p.kind, v, p.def);
        const Json& r = v["block"];
        if (r["type"].str() == "event_value") return "self._ev_" + ident(r["out"].str("other"));
        const NodeDef* d = def(r["type"].str());
        if (!d || d->kind != NodeDef::Value) return "None";
        const std::string e = value(*d, r, "0", depth + 1);
        return p.type == P::Text ? "str(" + e + ")" : e;
    }
    void list(const Json& blocks, size_t at, int indent, std::vector<std::string>& L, bool coroutine, int depth) {
        if (depth > 60) throw Failed{"The blocks are nested too deeply"};
        for (size_t i = at; i < blocks.size(); i++) {
            const Json& b = blocks[i];
            const NodeDef* d = def(b["type"].str());
            if (!d || d->kind != NodeDef::Action || !d->blocks) continue;
            const std::string id = std::to_string(next++);
            if (d->type == "do_once") prog.init.push_back("        self._once" + id + " = False");
            if (d->type == "flip_flop") prog.init.push_back("        self._flip" + id + " = False");
            NodeDef e = defOf(Json(), b);
            if (e.type == "repeat" || e.type == "for" || e.type == "for_each") if (coroutine) e.code += "\n    yield 0";
            const std::string keep = b["keep"].str();        // the result goes into a variable
            const Step s{e, b, id, false, [&](const Pin& p) { return input(b, p, 0); }, [&](const std::string& exit, int ind, std::vector<std::string>& to) {
                const Json& in = b["bodies"][exit];
                if (in.isArr()) list(in, 0, ind, to, coroutine, depth + 1);
            }};
            emitStep(s, indent, L);
            if (!keep.empty() && !e.outs.empty()) L.push_back(std::string((size_t)indent * 4, ' ') + "self.v_" + ident(keep) + " = " + store(id, e.outs[0].id, false));
            if (e.type == "forever") return;                // nothing comes after it
        }
    }
};

std::string compileBlocks(const std::string& name, const Json& g, bool trace) {
    Program prog;
    Blocks b{1, trace, prog};
    prog.init.push_back("        self._ev_other = None");
    for (const Json& s : g["stacks"].items()) {
        const Json& list = s["blocks"];
        if (!list.size()) continue;
        const NodeDef* d = def(list[0]["type"].str());
        if (!d || d->kind != NodeDef::Event || d->type == "fn_entry") continue;                                                // pieces lying around do nothing
        const std::string id = std::to_string(b.next++);
        const bool waits = b.waits(list);
        std::vector<std::string> body;
        for (const Pin& o : d->outs) body.push_back("        self._ev_" + ident(o.id) + " = " + store(id, o.id, false));
        b.list(list, 1, 2, body, waits, 0);
        prog.event(d->type, id, list[0]["params"], *d, std::move(body), waits, trace);
    }
    return prog.text(name, g["variables"]);
}

}  // namespace

const char* typeName(PinType t) {
    static const char* n[] = {"exec", "number", "bool", "text", "vector", "object", "list", "any"};
    return n[(int)t];
}
PinType typeFrom(const std::string& s) {
    for (int i = 0; i < 8; i++) if (s == typeName((PinType)i)) return (PinType)i;
    return P::Any;
}
bool fits(PinType a, PinType b) {
    if ((a == P::Exec) != (b == P::Exec)) return false;
    return a == b || a == P::Any || b == P::Any || b == P::Text || (a == P::Bool && b == P::Number) || b == P::Bool;
}

const std::vector<NodeDef>& nodeDefs() { static const std::vector<NodeDef> d = build(); return d; }
const std::vector<std::string>& groups() {
    static const std::vector<std::string> g = [] { std::vector<std::string> v; for (const NodeDef& d : nodeDefs()) if (v.empty() || v.back() != d.group) v.push_back(d.group); return v; }();
    return g;
}
const NodeDef* def(const std::string& type) {
    static const std::map<std::string, const NodeDef*> m = [] { std::map<std::string, const NodeDef*> r; for (const NodeDef& d : nodeDefs()) r[d.type] = &d; return r; }();
    auto it = m.find(type);
    return it == m.end() ? nullptr : it->second;
}

NodeDef defOf(const Json& graph, const Json& node) {
    const std::string type = node["type"].str();
    const NodeDef* base = def(type);
    if (!base) { NodeDef d; d.type = type; d.title = "Unknown: " + type; d.kind = NodeDef::Value; return d; }
    NodeDef d = *base;
    const Json& p = node["params"];
    if (type == "set_var" || type == "get_var") {
        for (const Json& v : graph["variables"].items()) if (v["name"].str() == p["name"].str("points")) {
            const P t = typeFrom(v["type"].str("number"));
            for (Pin& x : d.ins) { x.type = t; if (t == P::Vector) x.def = "0, 0, 0"; if (t == P::Text) x.def = ""; if (t == P::Bool) x.def = "false"; }
            for (Pin& x : d.outs) x.type = t;
        }
    } else if (type == "sequence") {
        d.execOuts.clear();
        double n = 2;
        if (p["count"].isNum()) n = p["count"].num(); else if (p["count"].isStr()) numeric(p["count"].str(), n);
        for (int i = 0; i < std::max(1, std::min(20, (int)n)); i++) d.execOuts.push_back({"s" + std::to_string(i), std::to_string(i + 1), P::Exec, "", ""});
    } else if (type == "switch") {
        d.execOuts.clear();
        std::stringstream s(p["cases"].str("a, b"));
        std::set<std::string> have;
        for (std::string w; std::getline(s, w, ',') && d.execOuts.size() < 30;) {
            const size_t a = w.find_first_not_of(' '), b = w.find_last_not_of(' ');
            if (a == std::string::npos) continue;
            w = w.substr(a, b - a + 1);
            if (have.insert(w).second) d.execOuts.push_back({"c_" + ident(w), w, P::Exec, "", ""});
        }
        d.execOuts.push_back({"else", "Otherwise", P::Exec, "", ""});
    } else if (type == "call" || type == "fn_entry" || type == "fn_return") {
        const std::string name = p["name"].str();
        for (const Json& f : graph["functions"].items()) if (f["name"].str() == name) {
            auto pins = [&](const char* k) { std::vector<Pin> v; for (const Json& x : f[k].items()) { const P t = typeFrom(x["type"].str("number")); v.push_back({x["name"].str(), x["name"].str(), t, t == P::Vector ? "0, 0, 0" : t == P::Bool ? "false" : t == P::Number ? "0" : "", ""}); } return v; };
            if (type != "fn_return") (type == "call" ? d.ins : d.outs) = pins("inputs");
            if (type != "fn_entry") (type == "call" ? d.outs : d.ins) = pins("outputs");
            d.title = type == "fn_return" ? "Return" : name;
        }
    }
    return d;
}

std::string className(const std::string& g) {
    std::string n = ident(g);
    n[0] = (char)std::toupper((unsigned char)n[0]);
    return "Graph_" + n;
}

Json defsJson() {
    Json arr = Json::array();
    for (const NodeDef& n : nodeDefs()) {
        Json o = Json::object();
        o.set("type", n.type); o.set("title", n.title); o.set("group", n.group); o.set("help", n.help); o.set("kind", n.kind == NodeDef::Event ? "event" : n.kind == NodeDef::Action ? "action" : "value"); o.set("blocks", n.blocks);
        auto pins = [](const std::vector<Pin>& v, bool in) { Json a = Json::array(); for (const Pin& p : v) { Json x = Json::object(); x.set("id", p.id); x.set("name", p.name); x.set("type", typeName(p.type)); if (in) { x.set("default", p.def); x.set("kind", p.kind); } a.push(x); } return a; };
        o.set("exits", pins(n.execOuts, false)); o.set("in", pins(n.ins, true)); o.set("out", pins(n.outs, false));
        Json ps = Json::array();
        for (const Param& p : n.params) { Json x = Json::object(); x.set("id", p.id); x.set("name", p.name); x.set("kind", p.kind); x.set("default", p.def); ps.push(x); }
        o.set("params", ps);
        arr.push(o);
    }
    return arr;
}

std::string compile(const std::string& name, const Json& g, std::string& err, bool trace) {
    err.clear();
    try { return g["kind"].str() == "blocks" ? compileBlocks(name, g, trace) : compileGraph(name, g, trace); }
    catch (const Failed& f) { err = f.why; return ""; }
}

Json newBlueprint() {
    // to begin with: the arrows walk, space jumps
    return Json::parse(R"({"variables":[{"name":"speed","type":"number","value":4,"public":true}],"functions":[],"notes":[{"x":20,"y":10,"w":860,"h":330,"text":"Walk with the arrows"},{"x":20,"y":360,"w":560,"h":150,"text":"Jump"}],
"nodes":[{"id":1,"type":"on_update","x":50,"y":60,"params":{}},{"id":2,"type":"walk","x":690,"y":60,"params":{}},{"id":3,"type":"axis","x":50,"y":170,"params":{}},{"id":4,"type":"get_var","x":230,"y":240,"params":{"name":"speed"}},
{"id":5,"type":"math","x":460,"y":75,"params":{"op":"*"}},{"id":6,"type":"math","x":460,"y":205,"params":{"op":"*"},"in":{"b":-4}},{"id":7,"type":"on_key_press","x":50,"y":410,"params":{"key":"space"}},{"id":8,"type":"jump","x":330,"y":410,"params":{}}],
"links":[{"from":1,"out":"then","to":2,"in":"exec"},{"from":3,"out":"x","to":5,"in":"a"},{"from":4,"out":"value","to":5,"in":"b"},{"from":3,"out":"y","to":6,"in":"a"},{"from":5,"out":"v","to":2,"in":"x"},{"from":6,"out":"v","to":2,"in":"z"},{"from":7,"out":"then","to":8,"in":"exec"}]})");
}
Json newBlocks() {
    return Json::parse(R"({"kind":"blocks","variables":[{"name":"points","type":"number","value":0}],"stacks":[
{"x":40,"y":40,"blocks":[{"type":"on_start","params":{}},{"type":"forever","in":{},"bodies":{"each":[{"type":"glide_to","in":{"to":[2,1,0],"sec":1}},{"type":"glide_to","in":{"to":[-2,1,0],"sec":1}}]}}]},
{"x":40,"y":300,"blocks":[{"type":"on_key_press","params":{"key":"space"}},{"type":"repeat","in":{"times":10},"bodies":{"each":[{"type":"turn","in":{"by":18}},{"type":"wait","in":{"sec":0.02}}]}}]}]})");
}

Json blueprintFrom(const Json& blocks) {
    Json g = Json::object(), nodes = Json::array(), links = Json::array();
    int next = 1;
    std::map<int, std::pair<double, double>> at;
    auto add = [&](const std::string& type, double x, double y, const Json& params) { const int id = next++; Json n = Json::object(); n.set("id", id); n.set("type", type); n.set("x", x); n.set("y", y); n.set("params", params.isObj() ? params : Json::object()); n.set("in", Json::object()); nodes.push(n); return id; };
    auto node = [&](int id) -> Json& { return nodes.items()[(size_t)id - 1]; };
    auto wire = [&](int f, const std::string& o, int t, const std::string& i) { Json l = Json::object(); l.set("from", f); l.set("out", o); l.set("to", t); l.set("in", i); links.push(l); };
    double low = 40;
    int event = 0;
    std::function<void(int, const Json&, double, double, int)> inputs = [&](int id, const Json& b, double x, double y, int depth) {
        if (depth > 40) return;
        for (auto& [k, v] : b["in"].fields()) {
            if (!v.isObj() || !v["block"].isObj()) { node(id).ref("in").set(k, v); continue; }
            const Json& r = v["block"];
            if (r["type"].str() == "event_value") { wire(event, r["out"].str("other"), id, k); continue; }
            const NodeDef* d = def(r["type"].str());
            if (!d || d->outs.empty()) continue;
            y += 95;
            const int q = add(r["type"].str(), x - 240, y, r["params"]);
            low = std::max(low, y + 90);
            wire(q, r["out"].str(d->outs[0].id), id, k);
            inputs(q, r, x - 240, y, depth + 1);
        }
    };
    std::function<void(const Json&, size_t, int, std::string, double, double, int)> chain = [&](const Json& list, size_t i, int from, std::string exit, double x, double y, int depth) {
        for (; i < list.size() && depth < 60; i++) {
            const Json& b = list[i];
            const NodeDef* d = def(b["type"].str());
            if (!d || d->kind != NodeDef::Action) continue;
            const NodeDef e = defOf(blocks, b);
            const std::string last = e.execOuts.empty() ? "" : e.execOuts.back().id;
            const bool goesOn = e.execOuts.size() == 1 ? e.type != "forever" : last == "then";
            const bool more = i + 1 < list.size();
            if (!goesOn && more && e.type != "forever") {    // the steps after an If: a sequence
                Json p = Json::object();
                p.set("count", 2);
                const int s = add("sequence", x, y, p);
                wire(from, exit, s, "exec");
                chain(list, i + 1, s, "s1", x + 250, y + 260, depth + 1);
                from = s; exit = "s0"; x += 190;
                const int id = add(b["type"].str(), x, y, b["params"]);
                wire(from, exit, id, "exec");
                inputs(id, b, x, y + 60, 0);
                double yy = y;
                for (const Pin& o : e.execOuts) { if (b["bodies"][o.id].size()) chain(b["bodies"][o.id], 0, id, o.id, x + 260, yy, depth + 1); yy += 150; }
                return;
            }
            const int id = add(b["type"].str(), x, y, b["params"]);
            wire(from, exit, id, "exec");
            inputs(id, b, x, y + 60, 0);
            double yy = y;
            for (const Pin& o : e.execOuts) {
                if (e.execOuts.size() == 1 && e.type != "forever" && e.type != "do_once") break;
                if (o.id == "then" && goesOn && e.execOuts.size() > 1) continue;
                if (b["bodies"][o.id].size()) { chain(b["bodies"][o.id], 0, id, o.id, x + 260, yy + 180, depth + 1); yy += 180; }
            }
            low = std::max(low, yy + 160);
            from = id; exit = last; x += 260;
        }
    };
    for (const Json& s : blocks["stacks"].items()) {
        const Json& list = s["blocks"];
        const NodeDef* d = list.size() ? def(list[0]["type"].str()) : nullptr;
        if (!d || d->kind != NodeDef::Event) continue;
        const double y = low + 40;
        low = y + 120;
        event = add(d->type, 60, y, list[0]["params"]);
        chain(list, 1, event, "then", 320, y, 0);
    }
    g.set("variables", blocks["variables"].isArr() ? blocks["variables"] : Json::array());
    g.set("functions", Json::array());
    g.set("notes", Json::array());
    g.set("nodes", nodes);
    g.set("links", links);
    return g;
}

}  // namespace visual
}  // namespace vxe
