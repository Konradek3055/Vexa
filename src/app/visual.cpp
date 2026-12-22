// Visual scripts: definitions of the nodes, and compiling a graph into a VX behaviour class.
//
// Pins: inputs of a node = [execution (if execIn)] + data; outputs = execution outputs + data.
// A link {from, out, to, in} uses these indices. A data input without a link takes the value of the parameter.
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
    auto ev = [&](std::string t, std::string title, std::string help, std::vector<Pin> outs = {}, std::vector<Param> params = {}) {
        d.push_back({t, title, "event", help, false, {"Then"}, {}, outs, params});
    };
    auto act = [&](std::string t, std::string title, std::string help, std::vector<Pin> ins, std::vector<Param> params, std::vector<std::string> outs = {"Next"}) {
        d.push_back({t, title, "action", help, true, outs, ins, {}, params});
    };
    auto data = [&](std::string t, std::string title, std::string help, std::vector<Pin> ins, std::vector<Pin> outs, std::vector<Param> params) {
        d.push_back({t, title, "data", help, false, {}, ins, outs, params});
    };
    // ---- events
    ev("on_start", "On start", "Once, when the game starts or the object is made");
    ev("on_update", "Every frame", "Many times a second", {{"dt (s)", P::Number, ""}});
    ev("on_key", "While a key is held", "Every frame as long as the key is down", {}, {{"key", "Key", "key", "right"}});
    ev("on_key_press", "When a key is pressed", "Once, at the moment of the press", {}, {{"key", "Key", "key", "space"}});
    ev("on_tap", "When the screen is touched", "Once for every touch / click");
    ev("on_collision", "On collision", "When it hits another object", {{"Other object", P::Object, ""}});
    ev("on_trigger_enter", "When something enters the zone", "The object must be a trigger", {{"Other object", P::Object, ""}});
    ev("on_trigger_exit", "When something leaves the zone", "The object must be a trigger", {{"Other object", P::Object, ""}});
    ev("on_timer", "Every few seconds", "Repeats without end", {}, {{"sec", "Every (s)", "number", "1"}});
    // ---- actions
    act("move", "Move", "Moves the object (per second, smoothly)",
        {{"X", P::Number, "x"}, {"Y", P::Number, "y"}, {"Z", P::Number, "z"}}, {{"x", "X", "number", "0"}, {"y", "Y", "number", "0"}, {"z", "Z", "number", "0"}, {"per_sec", "Per second", "bool", "true"}});
    act("rotate", "Rotate", "Rotates by degrees (per second)",
        {{"X°", P::Number, "x"}, {"Y°", P::Number, "y"}, {"Z°", P::Number, "z"}}, {{"x", "X°", "number", "0"}, {"y", "Y°", "number", "90"}, {"z", "Z°", "number", "0"}, {"per_sec", "Per second", "bool", "true"}});
    act("set_pos", "Set position", "Puts the object at a point",
        {{"X", P::Number, "x"}, {"Y", P::Number, "y"}, {"Z", P::Number, "z"}}, {{"x", "X", "number", "0"}, {"y", "Y", "number", "1"}, {"z", "Z", "number", "0"}});
    act("jump", "Jump", "Jumps when the object stands on the ground (dynamic body)", {{"Force", P::Number, "force"}}, {{"force", "Force", "number", "8"}});
    act("push", "Push", "Adds velocity (dynamic body)",
        {{"X", P::Number, "x"}, {"Y", P::Number, "y"}, {"Z", P::Number, "z"}}, {{"x", "X", "number", "0"}, {"y", "Y", "number", "5"}, {"z", "Z", "number", "0"}});
    act("set_var", "Set variable", "A variable of the object (e.g. points, lives)", {{"Value", P::Any, "value"}}, {{"name", "Variable", "text", "points"}, {"value", "Value", "number", "0"}});
    act("add_var", "Change variable", "Adds to a variable (negative: subtracts)", {{"By", P::Number, "value"}}, {{"name", "Variable", "text", "points"}, {"value", "By", "number", "1"}});
    act("set_field", "Set property", "Color, visibility, glow…", {{"Value", P::Any, "value"}},
        {{"field", "Property", "choice:color|visible|emissive|roughness|metal|gravity|bounce|texture|name|tag", "color"}, {"value", "Value", "text", "#ff5500"}});
    act("play_anim", "Play animation", "Animation of a 3D model", {}, {{"clip", "Animation", "text", "Walk"}, {"fade", "Fade (s)", "number", "0.25"}});
    act("play_sound", "Play sound", "A sound file of the project", {}, {{"file", "File", "asset:sound", ""}, {"volume", "Volume", "number", "1"}});
    act("sfx", "Sound effect", "Built-in 8-bit effects", {}, {{"name", "Effect", "choice:jump|coin|hit|boom|win|lose|pew|power", "coin"}});
    act("spawn_prefab", "Spawn prefab", "A copy of the prefab beside the object", {}, {{"prefab", "Prefab", "asset:prefab", ""}, {"dx", "Offset X", "number", "0"}, {"dy", "Offset Y", "number", "1"}, {"dz", "Offset Z", "number", "0"}});
    act("destroy", "Destroy object", "This object, or the one it has hit", {{"Object", P::Object, ""}}, {{"who", "Which", "choice:this|other", "this"}});
    act("emit", "Particles", "A burst of particles at the object", {}, {{"count", "Count", "number", "30"}, {"color", "Color", "text", "#ffcc33"}});
    act("print", "Print", "Text in the console", {{"Value", P::Any, "text"}}, {{"text", "Text", "text", "Hello!"}});
    act("load_scene", "Load scene", "Go to another scene", {}, {{"scene", "Scene", "asset:scene", ""}});
    act("camera_follow", "Camera follows", "The camera follows this object", {}, {{"dist", "Distance", "number", "8"}, {"height", "Height", "number", "4"}});
    act("wait", "Wait", "The next steps come later", {}, {{"sec", "Seconds", "number", "1"}});
    act("if", "If", "Two ways", {{"Condition", P::Bool, "cond"}}, {{"cond", "Condition", "bool", "true"}}, {"Yes", "No"});
    act("repeat", "Repeat", "Repeats the steps N times", {{"Times", P::Number, "n"}}, {{"n", "Times", "number", "3"}}, {"Each time", "Then"});
    // ---- data
    data("number", "Number", "", {}, {{"", P::Number, ""}}, {{"v", "", "number", "1"}});
    data("text", "Text", "", {}, {{"", P::Text, ""}}, {{"v", "", "text", ""}});
    data("get_var", "Variable", "Value of a variable of the object", {}, {{"", P::Any, ""}}, {{"name", "Variable", "text", "points"}});
    data("get_field", "Property", "Position, speed, on the ground…", {}, {{"", P::Any, ""}},
        {{"field", "Property", "choice:x|y|z|vx|vy|vz|rx|ry|rz|on_ground|name|tag|visible", "y"}});
    data("math", "Math", "", {{"A", P::Number, "a"}, {"B", P::Number, "b"}}, {{"", P::Number, ""}}, {{"op", "", "choice:+|-|*|/|%|min|max", "+"}, {"a", "A", "number", "0"}, {"b", "B", "number", "1"}});
    data("compare", "Compare", "", {{"A", P::Any, "a"}, {"B", P::Any, "b"}}, {{"", P::Bool, ""}}, {{"op", "", "choice:>|<|==|!=|>=|<=", ">"}, {"a", "A", "number", "0"}, {"b", "B", "number", "0"}});
    data("logic", "And / Or", "", {{"A", P::Bool, "a"}, {"B", P::Bool, "b"}}, {{"", P::Bool, ""}}, {{"op", "", "choice:and|or", "and"}, {"a", "A", "bool", "true"}, {"b", "B", "bool", "true"}});
    data("not", "Not", "", {{"", P::Bool, "a"}}, {{"", P::Bool, ""}}, {{"a", "", "bool", "false"}});
    data("random", "Random number", "", {{"From", P::Number, "lo"}, {"To", P::Number, "hi"}}, {{"", P::Number, ""}}, {{"lo", "From", "number", "0"}, {"hi", "To", "number", "10"}});
    data("key_held", "Key held?", "", {}, {{"", P::Bool, ""}}, {{"key", "Key", "key", "space"}});
    data("other_name", "Name of the other", "Name of the object it has hit", {{"Object", P::Object, ""}}, {{"", P::Text, ""}}, {});
    data("distance", "Distance to", "To the object with this name", {}, {{"", P::Number, ""}}, {{"name", "Object", "text", "Player"}});
    return d;
}

std::string lit(const Param& p, const Json& params) {
    const Json& v = params[p.key];
    std::string kind = p.kind;
    if (kind == "number") {
        double x = v.isNum() ? v.num() : (v.isStr() ? std::atof(v.str().c_str()) : std::atof(p.def.c_str()));
        std::ostringstream o;
        o << x;
        return o.str();
    }
    if (kind == "bool") {
        bool b = v.isBool() ? v.boolean() : (v.isStr() ? v.str() == "true" : p.def == "true");
        return b ? "True" : "False";
    }
    std::string s = v.isStr() ? v.str() : v.isNum() ? std::to_string(v.num()) : p.def;
    std::string out = "\"";
    for (char c : s) { if (c == '"' || c == '\\') out += '\\'; if (c == '\n') { out += "\\n"; continue; } out += c; }
    return out + "\"";
}

std::string ident(const std::string& s) {
    std::string o;
    for (unsigned char c : s) o += (std::isalnum(c) || c == '_') ? (char)c : '_';
    if (o.empty() || std::isdigit((unsigned char)o[0])) o = "v_" + o;
    return o;
}

}  // namespace

const std::vector<NodeDef>& nodeDefs() {
    static std::vector<NodeDef> d = build();
    return d;
}

const NodeDef* def(const std::string& type) {
    for (auto& n : nodeDefs()) if (n.type == type) return &n;
    return nullptr;
}

std::string className(const std::string& g) {
    std::string n = ident(g);
    if (!n.empty()) n[0] = (char)std::toupper((unsigned char)n[0]);
    return "Graf_" + n;
}

Json defsJson() {
    Json arr = Json::array();
    auto pt = [](PinType t) { return t == P::Exec ? "exec" : t == P::Number ? "number" : t == P::Bool ? "bool" : t == P::Text ? "text" : t == P::Object ? "object" : "any"; };
    for (auto& n : nodeDefs()) {
        Json o = Json::object();
        o.set("type", n.type); o.set("title", n.title); o.set("category", n.category); o.set("help", n.help); o.set("exec_in", n.execIn);
        Json eo = Json::array(); for (auto& e : n.execOuts) eo.push(e); o.set("exec_outs", eo);
        Json ins = Json::array(); for (auto& p : n.ins) { Json x = Json::object(); x.set("name", p.name); x.set("type", pt(p.type)); x.set("param", p.param); ins.push(x); } o.set("ins", ins);
        Json outs = Json::array(); for (auto& p : n.outs) { Json x = Json::object(); x.set("name", p.name); x.set("type", pt(p.type)); outs.push(x); } o.set("outs", outs);
        Json ps = Json::array(); for (auto& p : n.params) { Json x = Json::object(); x.set("key", p.key); x.set("label", p.label); x.set("kind", p.kind); x.set("def", p.def); ps.push(x); } o.set("params", ps);
        arr.push(o);
    }
    return arr;
}

std::string compile(const std::string& graphName, const Json& graph, std::string& err) {
    std::map<int, const Json*> nodes;
    for (auto& n : graph["nodes"].items()) nodes[(int)n["id"].num()] = &n;
    // links: output (node, pin) → list of inputs; input (node, pin) → source
    std::map<std::pair<int, int>, std::vector<std::pair<int, int>>> fromOut;
    std::map<std::pair<int, int>, std::pair<int, int>> toIn;
    for (auto& l : graph["links"].items()) {
        int f = (int)l["from"].num(), o = (int)l["out"].num(), t = (int)l["to"].num(), i = (int)l["in"].num();
        if (!nodes.count(f) || !nodes.count(t)) continue;
        fromOut[{f, o}].push_back({t, i});
        toIn[{t, i}] = {f, o};
    }
    std::map<std::string, std::vector<std::string>> methods;   // method name → lines (indented by 2 levels)
    std::vector<std::string> startInit;
    std::set<std::string> vars;
    std::vector<std::string> extra;                          // additional methods (wait, every few seconds)
    int depthGuard = 0;

    std::function<std::string(int, int)> expr;   // expression for a data input (node, index of the input)
    std::function<std::string(int, int)> outExpr = [&](int id, int outIdx) -> std::string {
        const Json& n = *nodes[id];
        const NodeDef* d = def(n["type"].str());
        if (!d) return "None";
        int dataIdx = outIdx - (int)d->execOuts.size();
        std::string t = d->type;
        const Json& p = n["params"];
        auto param = [&](const char* k) { for (auto& pp : d->params) if (pp.key == k) return lit(pp, p); return std::string("None"); };
        if (++depthGuard > 400) { err = "A loop in the data links"; return "0"; }
        std::string r;
        if (d->category == "event") r = dataIdx == 0 && (t == "on_update") ? "self._dt" : "other";
        else if (t == "number" || t == "text") r = param("v");
        else if (t == "get_var") { std::string v = ident(p["name"].str("points")); vars.insert(v); r = "self.v_" + v; }
        else if (t == "get_field") r = "self.entity." + ident(p["field"].str("y"));
        else if (t == "math") {
            std::string op = p["op"].str("+"), a = expr(id, 0), b = expr(id, 1);
            r = op == "min" || op == "max" ? op + "(" + a + ", " + b + ")" : "(" + a + " " + op + " " + b + ")";
        } else if (t == "compare") r = "(" + expr(id, 0) + " " + p["op"].str(">") + " " + expr(id, 1) + ")";
        else if (t == "logic") r = "(" + expr(id, 0) + " " + p["op"].str("and") + " " + expr(id, 1) + ")";
        else if (t == "not") r = "(not " + expr(id, 0) + ")";
        else if (t == "random") r = "random.uniform(" + expr(id, 0) + ", " + expr(id, 1) + ")";
        else if (t == "key_held") r = "key(" + param("key") + ")";
        else if (t == "other_name") r = "(" + expr(id, 0) + ").name";
        else if (t == "distance") r = "self._dist(" + param("name") + ")";
        else r = "None";
        depthGuard--;
        return r;
    };
    expr = [&](int id, int dataIn) -> std::string {
        const Json& n = *nodes[id];
        const NodeDef* d = def(n["type"].str());
        int pin = dataIn + (d && d->execIn ? 1 : 0);
        auto it = toIn.find({id, pin});
        if (it != toIn.end()) return outExpr(it->second.first, it->second.second);
        if (!d || dataIn >= (int)d->ins.size()) return "None";
        const Pin& pn = d->ins[dataIn];
        if (pn.type == P::Object) return "other";
        for (auto& pp : d->params) if (pp.key == pn.param) return lit(pp, n["params"]);
        return "None";
    };

    std::function<void(int, int, std::vector<std::string>&, int, std::set<int>&)> chain;
    // the steps from an execution output (id, out) with the indent ind
    auto follow = [&](int id, int out, std::vector<std::string>& L, int ind, std::set<int>& seen) {
        auto it = fromOut.find({id, out});
        if (it == fromOut.end()) return;
        for (auto& [to, in] : it->second) chain(to, in, L, ind, seen);
    };
    chain = [&](int id, int, std::vector<std::string>& L, int ind, std::set<int>& seen) {
        if (seen.count(id) || seen.size() > 300) return;   // guards against an execution loop
        seen.insert(id);
        const Json& n = *nodes[id];
        const NodeDef* d = def(n["type"].str());
        if (!d || !d->execIn) { seen.erase(id); return; }
        std::string pad(ind * 4, ' ');
        const Json& p = n["params"];
        auto param = [&](const char* k) { for (auto& pp : d->params) if (pp.key == k) return lit(pp, p); return std::string("None"); };
        std::string t = d->type;
        bool perSec = p["per_sec"].isBool() ? p["per_sec"].boolean() : true;
        std::string k = perSec ? " * self._dt" : "";
        if (t == "move") { L.push_back(pad + "self.entity.x += " + expr(id, 0) + k); L.push_back(pad + "self.entity.y += " + expr(id, 1) + k); L.push_back(pad + "self.entity.z += " + expr(id, 2) + k); }
        else if (t == "rotate") { L.push_back(pad + "self.entity.rx += " + expr(id, 0) + k); L.push_back(pad + "self.entity.ry += " + expr(id, 1) + k); L.push_back(pad + "self.entity.rz += " + expr(id, 2) + k); }
        else if (t == "set_pos") { L.push_back(pad + "self.entity.x = " + expr(id, 0)); L.push_back(pad + "self.entity.y = " + expr(id, 1)); L.push_back(pad + "self.entity.z = " + expr(id, 2)); }
        else if (t == "jump") { L.push_back(pad + "if self.entity.on_ground:"); L.push_back(pad + "    self.entity.vy = " + expr(id, 0)); }
        else if (t == "push") { L.push_back(pad + "self.entity.vx += " + expr(id, 0)); L.push_back(pad + "self.entity.vy += " + expr(id, 1)); L.push_back(pad + "self.entity.vz += " + expr(id, 2)); }
        else if (t == "set_var") { std::string v = ident(p["name"].str("points")); vars.insert(v); L.push_back(pad + "self.v_" + v + " = " + expr(id, 0)); }
        else if (t == "add_var") { std::string v = ident(p["name"].str("points")); vars.insert(v); L.push_back(pad + "self.v_" + v + " += " + expr(id, 0)); }
        else if (t == "set_field") {
            std::string f = ident(p["field"].str("color"));
            std::string val = expr(id, 0);
            // for numbers and true/false – without the quotes of the text field
            if (!toIn.count({id, 1}) && (f == "emissive" || f == "roughness" || f == "metal" || f == "gravity" || f == "bounce")) val = std::to_string(std::atof(p["value"].str("0").c_str()));
            if (!toIn.count({id, 1}) && f == "visible") val = (p["value"].str("true") == "false" || p["value"].str() == "0") ? "False" : "True";
            L.push_back(pad + "self.entity." + f + " = " + val);
        }
        else if (t == "play_anim") L.push_back(pad + "self.entity.play(" + param("clip") + ", fade=" + param("fade") + ")");
        else if (t == "play_sound") L.push_back(pad + "play_sound(" + param("file") + ", volume=" + param("volume") + ")");
        else if (t == "sfx") L.push_back(pad + "sfx(" + param("name") + ")");
        else if (t == "spawn_prefab") L.push_back(pad + "spawn_prefab(" + param("prefab") + ", self.entity.x + " + param("dx") + ", self.entity.y + " + param("dy") + ", self.entity.z + " + param("dz") + ")");
        else if (t == "destroy") L.push_back(pad + (toIn.count({id, 1}) ? "(" + expr(id, 0) + ").destroy()" : p["who"].str("this") == "other" || p["who"].str("this") == "inny" ? "other.destroy()" : "self.entity.destroy()"));
        else if (t == "emit") L.push_back(pad + "emit(self.entity.x, self.entity.y, self.entity.z, count=" + param("count") + ", color=" + param("color") + ")");
        else if (t == "print") L.push_back(pad + "print(" + expr(id, 0) + ")");
        else if (t == "load_scene") L.push_back(pad + "load_scene(" + param("scene") + ")");
        else if (t == "camera_follow") L.push_back(pad + "camera_follow(self.entity, distance=" + param("dist") + ", height=" + param("height") + ")");
        else if (t == "wait") {
            std::string m = "_po_" + std::to_string(id);
            L.push_back(pad + "after(" + param("sec") + ", self." + m + ")");
            std::vector<std::string> body;
            std::set<int> s2;
            follow(id, 0, body, 2, s2);
            extra.push_back("    def " + m + "(self):");
            if (body.empty()) body.push_back("        pass");
            for (auto& b : body) extra.push_back(b);
            seen.erase(id);
            return;
        }
        else if (t == "if") {
            L.push_back(pad + "if " + expr(id, 0) + ":");
            size_t before = L.size();
            follow(id, 0, L, ind + 1, seen);
            if (L.size() == before) L.push_back(pad + "    pass");
            auto it = fromOut.find({id, 1});
            if (it != fromOut.end()) {
                L.push_back(pad + "else:");
                size_t b2 = L.size();
                follow(id, 1, L, ind + 1, seen);
                if (L.size() == b2) L.push_back(pad + "    pass");
            }
            seen.erase(id);
            return;
        }
        else if (t == "repeat") {
            L.push_back(pad + "for _i in range(int(" + expr(id, 0) + ")):");
            size_t before = L.size();
            follow(id, 0, L, ind + 1, seen);
            if (L.size() == before) L.push_back(pad + "    pass");
            follow(id, 1, L, ind, seen);
            seen.erase(id);
            return;
        }
        follow(id, 0, L, ind, seen);
        seen.erase(id);
    };

    std::vector<std::string> start, update, draw;
    std::map<std::string, std::vector<std::string>> handlers;   // on_collision itd.
    for (auto& [id, np] : nodes) {
        const Json& n = *np;
        std::string t = n["type"].str();
        const NodeDef* d = def(t);
        if (!d || d->category != "event") continue;
        std::vector<std::string> body;
        std::set<int> seen;
        if (t == "on_start") { follow(id, 0, body, 2, seen); start.insert(start.end(), body.begin(), body.end()); }
        else if (t == "on_update") { follow(id, 0, body, 2, seen); update.insert(update.end(), body.begin(), body.end()); }
        else if (t == "on_key" || t == "on_key_press" || t == "on_tap") {
            follow(id, 0, body, 3, seen);
            if (body.empty()) continue;
            std::string k = lit(d->params.empty() ? Param{"key", "", "key", "space"} : d->params[0], n["params"]);
            std::string flag = "self._k" + std::to_string(id);
            if (t == "on_key") update.push_back("        if key(" + k + "):");
            else if (t == "on_key_press") { startInit.push_back("        " + flag + " = False"); update.push_back("        if key(" + k + ") and not " + flag + ":"); }
            else { startInit.push_back("        " + flag + " = False"); update.push_back("        if len(touches()) > 0 and not " + flag + ":"); }
            update.insert(update.end(), body.begin(), body.end());
            if (t == "on_key_press") update.push_back("        " + flag + " = key(" + k + ")");
            if (t == "on_tap") update.push_back("        " + flag + " = len(touches()) > 0");
        } else if (t == "on_timer") {
            std::string m = "_co_" + std::to_string(id);
            follow(id, 0, body, 2, seen);
            startInit.push_back("        every(" + lit(d->params[0], n["params"]) + ", self." + m + ")");
            extra.push_back("    def " + m + "(self):");
            if (body.empty()) body.push_back("        pass");
            for (auto& b : body) extra.push_back(b);
        } else {
            follow(id, 0, body, 2, seen);
            auto& h = handlers[t];
            h.insert(h.end(), body.begin(), body.end());
        }
    }
    std::ostringstream o;
    std::string cls = className(graphName);
    o << "# Made from the graph \"" << graphName << "\" – change the graph, not this code.\nimport random\n\n";
    o << "class " << cls << "(Behaviour):\n";
    o << "    def start(self):\n        self._dt = 0.016\n";
    for (auto& v : vars) o << "        self.v_" << v << " = 0\n";
    for (auto& l : startInit) o << l << "\n";
    for (auto& l : start) o << l << "\n";
    o << "\n    def update(self, dt):\n        self._dt = dt\n";
    for (auto& l : update) o << l << "\n";
    for (auto& [h, body] : handlers) {
        o << "\n    def " << h << "(self, other):\n";
        if (body.empty()) o << "        pass\n";
        for (auto& l : body) o << l << "\n";
    }
    if (!extra.empty()) { o << "\n"; for (auto& l : extra) o << l << "\n"; }
    o << "\n    def _dist(self, name):\n        t = find(name)\n        if t == None:\n            return 9999\n        return self.entity.distance(t)\n";
    return o.str();
}

}  // namespace visual
}  // namespace vxe
