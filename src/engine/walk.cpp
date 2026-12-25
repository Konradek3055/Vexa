// Finding the way and walking it: what scripts have of navigation.h.
#include <algorithm>
#include <cmath>

#include "bind.h"
#include "engine.h"
#include "navigation.h"

namespace vxe {


namespace {
/** (x, y, z), a Vec3 or an object of the scene. */
V3 place(VM& vm, Value v, const char* f) {
    if (v.isObj() && v.o()->type == vx::OT::Vec) { const auto* p = (vx::ObjVec*)v.o(); return V3((float)p->x, (float)p->y, (float)p->z); }
    if (v.isObj() && v.o()->type == vx::OT::Inst && ((ObjInst*)v.o())->host) { auto* e = (Entity*)((ObjInst*)v.o())->host; return V3((float)fieldNum(vm, e->inst, "x", 0), (float)fieldNum(vm, e->inst, "y", 0), (float)fieldNum(vm, e->inst, "z", 0)); }
    return point(vm, v, f);
}
}  // namespace

/** Physics has to know where things are before anybody asks it: scripts ask in start(), before the first step. */
void Engine::placeBodies() {
    sync();
    if (placedIn == frameNo) return;
    placedIn = frameNo;
    std::vector<Entity*> all;
    for (auto& e : ents) all.push_back(e.get());
    phys.step(all, gravity, -1);
}

Navigation::Ray Engine::stillRay() {
    return [this](V3 from, V3 dir, float max, float radius, V3& at, V3& normal, float& distance) {
        RayHit h;
        if (!phys.ray(from, dir, max, radius, nullptr, h, true)) return false;
        at = h.at; normal = h.normal; distance = h.distance;
        return true;
    };
}

/** The area of everything that stands still; false: there is nothing. */
bool Engine::wholeArea(Navigation::Settings& s, double cells) {
    placeBodies();
    V3 lo(1e30f, 1e30f, 1e30f), hi(-1e30f, -1e30f, -1e30f);
    for (auto& e : ents) if (!e->dead && e->body == 2 && !e->trigger) {
        const V3 a = e->aabbMin(), b = e->aabbMax();
        lo = V3(std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)); hi = V3(std::max(hi.x, b.x), std::max(hi.y, b.y), std::max(hi.z, b.z));
    }
    if (!(lo.x < hi.x)) return false;
    s.x = std::clamp((lo.x + hi.x) / 2, -1e6f, 1e6f); s.z = std::clamp((lo.z + hi.z) / 2, -1e6f, 1e6f);
    s.width = std::clamp(hi.x - lo.x, 0.5f, 4000.0f); s.depth = std::clamp(hi.z - lo.z, 0.5f, 4000.0f);
    s.top = std::clamp(hi.y + 1, -1e5f, 1e5f); s.bottom = std::clamp(lo.y - 1, -1e5f, 1e5f);
    s.cell = std::max(s.cell, (float)std::sqrt((double)s.width * s.depth / cells));
    return true;
}

/** For the editor: where a figure of the usual size can walk. */
void Engine::showWalkable(bool anew, V3 around, float reach, std::vector<std::pair<V3, V3>>& border, std::vector<std::pair<V3, V3>>& ground) {
    if (anew || navigation->empty()) {
        Navigation::Settings s;
        if (!wholeArea(s, 160000)) { navigation->clear(); return; }
        navigation->build(s, stillRay());
    }
    navigation->outline(around, reach, border, ground, 40000);
}

void Engine::bindWalk() {
    VM& vm = *vmp;
    auto def = [&](const char* n, vx::NativeFn f) { vm.defineNative(n, std::move(f)); };
    auto method = [&](const char* n, vx::NativeFn f) { entityClass->methods[vm.str(n)] = Value::obj(vm.alloc<vx::ObjNative>(n, std::move(f))); };
    const Navigation::Ray still = stillRay();
    def("navigation", [this, still](VM& vm, int argc, Value* a, const KwArgs* k) {
        Navigation::Settings s;
        const auto n = [&](int i, const char* name, double was, double lo, double hi) { const double x = num(vm, argc, a, i, k, name, was); if (!std::isfinite(x)) vm.error(std::string("navigation(): ") + name + " is not a number"); return (float)std::clamp(x, lo, hi); };
        if (!argc && (!k || k->empty())) {                                              // everything there is
            if (!wholeArea(s, 400000)) vm.error("navigation(): nothing in the scene stands still (body=\"static\")");
            navigation->build(s, still);
            return Value::num(navigation->places());
        }
        s.x = n(0, "x", 0, -1e6, 1e6); s.z = n(1, "z", 0, -1e6, 1e6);
        s.width = n(2, "width", 50, 0.5, 4000); s.depth = n(3, "depth", s.width, 0.5, 4000);
        s.cell = n(99, "cell", 0.5, 0.05, 10);
        s.radius = n(99, "radius", 0.4, 0, 20); s.height = n(99, "height", 1.8, 0.1, 50);
        s.step = n(99, "step", 0.45, 0, 20); s.slope = n(99, "slope", 45, 1, 85);
        s.top = n(99, "top", 200, -1e5, 1e5); s.bottom = n(99, "bottom", -200, -1e5, 1e5);
        if ((double)s.width / s.cell * (s.depth / s.cell) > 1048576.0) vm.error("navigation(): more than 1048576 cells: take a larger cell= or a smaller area");
        placeBodies();
        navigation->build(s, still);
        return Value::num(navigation->places());
    });
    def("navigation_changed", [this, still](VM& vm, int argc, Value* a, const KwArgs* k) {
        if (navigation->empty()) return Value::nil();
        placedIn = -1;                                       // whatever was opened or closed has to be there
        placeBodies();
        navigation->change((float)num(vm, argc, a, 0, k, "x", 0), (float)num(vm, argc, a, 1, k, "z", 0), (float)std::clamp(num(vm, argc, a, 2, k, "radius", 3), 0.0, 1000.0), still);
        for (auto& [e, w] : walks) w.again = 0;
        return Value::nil();
    });
    def("navigation_ready", [this](VM&, int, Value*, const KwArgs*) { return Value::boolean(!navigation->empty()); });
    method("exists", [](VM& vm, int, Value* a, const KwArgs*) { const auto* e = a[0].isObj() && a[0].o()->type == vx::OT::Inst ? (Entity*)((ObjInst*)a[0].o())->host : nullptr; (void)vm; return Value::boolean(e && !e->dead); });
    def("find_path", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        if (navigation->empty()) vm.error("find_path(): call navigation(x, z, width, depth) first");
        ObjList* l = vm.list();
        const Value part = kw(k, "partly");
        for (const V3& p : navigation->path(place(vm, argOrKw(argc, a, 0, k, "start"), "find_path"), place(vm, argOrKw(argc, a, 1, k, "goal"), "find_path"), !part.isNil() && vm.truthy(part))) l->v.push_back(tuple(vm, {p.x, p.y, p.z}));
        return Value::obj(l);
    });
    def("nearest_place", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        V3 p;
        if (navigation->empty() || !navigation->nearest(place(vm, argOrKw(argc, a, 0, k, "at"), "nearest_place"), p, (float)std::clamp(num(vm, argc, a, 1, k, "reach", 4), 0.0, 100.0))) return Value::nil();
        return tuple(vm, {p.x, p.y, p.z});
    });
    // e.walk_to(goal, speed=3, stop=0.3, turn=True): the goal is a place or an object, which is followed
    method("walk_to", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        Entity* e = ent(vm, a[0]);
        if (navigation->empty()) vm.error("walk_to(): call navigation(x, z, width, depth) first");
        const Value goal = argOrKw(argc, a, 1, k, "goal"), turn = kw(k, "turn");
        Walk w;
        w.goal = place(vm, goal, "walk_to");
        if (goal.isObj() && goal.o()->type == vx::OT::Inst) w.whom = ent(vm, goal);
        if (w.whom == e) vm.error("walk_to(): an object cannot follow itself");
        w.speed = (float)std::clamp(num(vm, argc, a, 2, k, "speed", 3), 0.0, 1000.0);
        w.stop = (float)std::clamp(num(vm, argc, a, 99, k, "stop", w.whom ? 1.2 : 0.3), 0.01, 1000.0);
        w.turn = turn.isNil() || vm.truthy(turn);
        const V3 at = place(vm, a[0], "walk_to");
        V3 ground;
        w.lift = navigation->nearest(at, ground) ? at.y - ground.y : 0;
        w.way = navigation->path(at, w.goal);
        if (w.way.empty()) { walks.erase(e); return Value::boolean(false); }
        w.again = 0.5f;
        walks[e] = std::move(w);
        return Value::boolean(true);
    });
    method("stop_walking", [this](VM& vm, int, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        if (walks.erase(e)) for (const char* v : {"vx", "vz"}) e->inst->fields[vm.str(v)] = Value::num(0);
        return Value::nil();
    });
    method("is_walking", [this](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(walks.count(ent(vm, a[0])) > 0); });
}

/** One step of all who walk. */
void Engine::walk(float step) {
    if (walks.empty() || step <= 0) return;
    VM& vm = *vmp;
    std::vector<Entity*> there;
    std::vector<std::pair<Entity*, V3>> all;
    for (auto& [e, w] : walks) if (!e->dead) all.push_back({e, V3((float)fieldNum(vm, e->inst, "x", 0), (float)fieldNum(vm, e->inst, "y", 0), (float)fieldNum(vm, e->inst, "z", 0))});
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first->order < b.first->order; });        // the same in every run
    const size_t effort = navigation->effort();                                     // so much searching in one step, the others wait for the next
    for (auto& [e, at] : all) {
        Walk& w = walks[e];
        if (e->limp) continue;                                                      // a figure that lies there does not walk
        if (w.whom && w.whom->dead) { there.push_back(e); continue; }
        const V3 goal = w.whom ? V3((float)fieldNum(vm, w.whom->inst, "x", 0), (float)fieldNum(vm, w.whom->inst, "y", 0), (float)fieldNum(vm, w.whom->inst, "z", 0)) : w.goal;
        // a new way when the goal has moved, when something was changed, or when it does not get on
        w.again -= step;
        const bool moved = w.whom && (goal - w.goal).len() > 0.5f, stuck = w.still > 0.8f;
        if (((moved || stuck) && w.again <= 0) || w.again < -4) {
            if (navigation->effort() - effort < 20000) {
                if (auto way = navigation->path(at, goal, stuck || w.whom); !way.empty()) { w.way = std::move(way); w.next = 1; }
                w.goal = goal;
                w.again = 0.4f;
                w.still = 0;
            }
        }
        const auto flat = [](V3 v) { return std::sqrt(v.x * v.x + v.z * v.z); };
        if (flat((w.whom ? goal : w.way.back()) - at) <= w.stop && std::fabs((w.whom ? goal.y : w.way.back().y + w.lift) - at.y) < 2.5f) { there.push_back(e); continue; }
        const float home = flat(w.way.back() - at);
        if (stuck && home < std::max(w.stop, navigation->settings().radius * 4)) { there.push_back(e); continue; }                 // others stand there: as near as one gets
        const float near = std::max(0.12f, w.speed * step * 1.5f);
        while (w.next + 1 < w.way.size() && flat(w.way[w.next] - at) < near) w.next++;
        const V3 aim = w.way[std::min(w.next, w.way.size() - 1)];
        V3 to(aim.x - at.x, 0, aim.z - at.z);
        const float far = to.len();
        if (far < 1e-4f) { if (w.next + 1 >= w.way.size()) there.push_back(e); else w.next++; continue; }
        V3 go = to * (1 / far);
        // others who walk are passed on the right
        const float mine = navigation->settings().radius;
        for (const auto& [o, p] : all) {
            if (o == e || o == w.whom || std::fabs(p.y - at.y) > navigation->settings().height) continue;
            const V3 off(at.x - p.x, 0, at.z - p.z);
            const float gap = off.len(), wide = mine * 2 + 0.3f;
            if (gap >= wide * 1.6f || gap < 1e-4f) continue;
            const float push = std::clamp((wide * 1.6f - gap) / (wide * 1.6f), 0.0f, 1.0f) * std::clamp(home / 2 - 0.1f, 0.0f, 1.0f);         // at the goal one stands closer
            const V3 away = off * (1 / gap);
            go = go + away * (push * 1.3f) + V3(-go.z, 0, go.x) * (push * (go.dot(away) < 0 ? 0.7f : 0.0f));
        }
        if (go.len() < 1e-4f) go = to * (1 / far);
        go = go.norm();
        const float speed = std::min(w.speed, w.next + 1 >= w.way.size() ? std::max(far / step, 0.0f) : w.speed);
        auto& f = e->inst->fields;
        if (e->body == 1 || e->body == 4) { f[vm.str("vx")] = Value::num(go.x * speed); f[vm.str("vz")] = Value::num(go.z * speed); }
        else {
            // without a body of its own it keeps to the way, also in its height
            const V3 now(at.x + go.x * speed * step, 0, at.z + go.z * speed * step);
            const float left = flat(aim - now), before = at.y - w.lift, y = far > 1e-3f ? before + (aim.y - before) * std::clamp((far - left) / far, 0.0f, 1.0f) : aim.y;
            f[vm.str("x")] = Value::num(now.x); f[vm.str("y")] = Value::num(y + w.lift); f[vm.str("z")] = Value::num(now.z);
        }
        w.still = flat(at - w.last) < w.speed * step * 0.2f ? w.still + step : 0;
        w.last = at;
        if (w.turn) {
            const double has = fieldNum(vm, e->inst, "ry", 0), wants = std::atan2(go.x, go.z) * 57.29578;
            const double way = std::remainder(wants - has, 360.0), most = 540.0 * step;
            f[vm.str("ry")] = Value::num(has + std::clamp(way, -most, most));
        }
    }
    for (Entity* e : there) {
        walks.erase(e);
        for (const char* v : {"vx", "vz"}) if (e->body == 1 || e->body == 4) e->inst->fields[vm.str(v)] = Value::num(0);
    }
    // whoever has arrived hears of it, and may walk on
    for (Entity* e : there) {
        if (e->dead || !err.empty()) continue;
        const auto it = e->inst->fields.find(vm.str("_scripts"));
        if (it == e->inst->fields.end() || !it->second.isObj() || it->second.o()->type != vx::OT::List) continue;
        const auto scripts = ((ObjList*)it->second.o())->v;
        for (Value s : scripts) {
            Value* m = ((ObjInst*)s.o())->cls->lookup(vm.str("on_arrive"));
            if (!m) continue;
            try { vm.call(Value::obj(vm.alloc<vx::ObjBound>(s, *m)), {}); } catch (vx::VxError& er) { scriptError(er.full()); return; }
        }
    }
}

}  // namespace vxe
