// Arms that reach for a place, heads that turn to somebody, feet that stand on the ground as it is: the pose of the animation is bent afterwards, every frame anew.
#include <algorithm>
#include <cmath>

#include "bind.h"
#include "engine.h"

namespace vxe {

namespace {
/** The shortest turn that takes one direction to another. */
Quat arc(V3 a, V3 b) {
    a = a.norm(); b = b.norm();
    const float d = a.dot(b);
    if (d < -0.99999f) { const V3 x = (std::fabs(a.x) < 0.9f ? V3(1, 0, 0) : V3(0, 1, 0)).cross(a).norm(); return Quat(x.x, x.y, x.z, 0); }
    const V3 c = a.cross(b);
    return Quat(c.x, c.y, c.z, 1 + d).norm();
}
V3 turn(const Quat& q, V3 v) { const V3 u(q.x, q.y, q.z), t = u.cross(v) * 2; return v + t * q.w + u.cross(t); }
Quat part(const Quat& q, float w) { return Quat::slerp(Quat(), q, w); }
V3 at(const M4& m) { return V3(m.m[12], m.m[13], m.m[14]); }
float towards(float is, float to, float most) { return is + std::clamp(to - is, -most, most); }
}  // namespace

M4 Engine::whereIs(const Entity& e) const {
    M4 r = M4::translate(e.pos) * M4::rotate(e.rot);
    int depth = 0;
    for (const Entity* p = e.parent; p && depth < 32; p = p->parent, depth++) r = M4::translate(p->pos) * M4::rotate(p->rot) * r;
    return r;
}

/** Bends what animate() has made. */
void Engine::bendLimbs(Entity* e, const ModelAsset& m, float step) {
    Entity::Limbs& l = *e->limbs;
    const size_t n = m.nodes.size();
    const M4 own = whereIs(*e) * M4::scale(e->scale);
    std::vector<M4> w(n);
    for (size_t i = 0; i < n; i++) w[i] = own * e->nodeWorld[i];
    const auto node = [&](const std::string& name) { for (size_t i = 0; i < n; i++) if (m.nodes[i].name == name) return (int)i; return -1; };
    const auto parent = [&](int i) { return i >= 0 && m.nodes[(size_t)i].parent < (int)n ? m.nodes[(size_t)i].parent : -1; };
    // turns a bone and all that hangs on it around a place
    const auto rotate = [&](int bone, V3 pivot, const Quat& q) {
        const M4 t = M4::translate(pivot) * trs(V3(), q, V3(1, 1, 1)) * M4::translate(pivot * -1);
        for (size_t i = 0; i < n; i++) { int p = (int)i, depth = 0; while (p >= 0 && p != bone && depth++ < 128) p = parent(p); if (p == bone) w[i] = t * w[i]; }
    };
    // the bone above, not one that lies in the same place
    const auto above = [&](int i) { for (int p = parent(i), depth = 0; p >= 0 && depth < 128; p = parent(p), depth++) if ((at(w[(size_t)p]) - at(w[(size_t)i])).len() > 1e-4f) return p; return -1; };
    // the end of two bones goes to `to`; the end keeps the direction that the animation gave it
    const auto reach = [&](int c, V3 to, float weight, const V3* pole) {
        const int b = above(c), a = above(b);
        if (a < 0 || weight <= 0) return;
        const V3 A = at(w[(size_t)a]), B = at(w[(size_t)b]), C = at(w[(size_t)c]);
        const float upper = (B - A).len(), lower = (C - B).len();
        V3 way = C + (to - C) * weight - A;
        const float far = std::clamp(way.len(), std::fabs(upper - lower) + 1e-3f * (upper + lower), (upper + lower) * 0.9995f);
        way = way.len() > 1e-5f ? way.norm() : (C - A).norm();
        // to which side the joint bends: as it does now, or to the pole
        V3 side = pole ? *pole - A : turn(arc(C - A, way), B - A);
        side = side - way * side.dot(way);
        if (side.len() < 1e-4f * upper) side = turn(arc(V3(0, 1, 0), way), V3(0, 0, 1));
        side = side.norm();
        const float k = std::clamp((upper * upper + far * far - lower * lower) / (2 * upper * far), -1.0f, 1.0f);
        const V3 elbow = A + way * (upper * k) + side * (upper * std::sqrt(1 - k * k)), end = A + way * far;
        const Quat first = arc(B - A, elbow - A);
        rotate(a, A, first);
        const V3 now = at(w[(size_t)c]);
        const Quat second = arc(now - elbow, end - elbow);
        rotate(b, elbow, second);
        const Quat all = second * first;
        rotate(c, end, Quat(-all.x, -all.y, -all.z, all.w));
    };
    // ---- feet first: they move the hips, and with them all the rest
    if (!l.feet.empty()) {
        const float base = own.m[13], up = std::max(0.05f, l.high);
        float lowest = 0;
        for (Entity::Limbs::Foot& f : l.feet) {
            const int i = node(f.bone);
            if (i < 0) continue;
            const V3 c = at(w[(size_t)i]);
            RayHit h;
            float want = 0;
            V3 normal(0, 1, 0);
            if (l.stand && phys.ray(V3(c.x, base + up, c.z), V3(0, -1, 0), up * 2, 0, e, h, true) && h.normal.y > 0.5f) { want = h.at.y - base; normal = h.normal; }
            const float quick = 1 - std::exp(-step * 14);
            f.lift += (want - f.lift) * quick;
            f.normal = (f.normal + (normal - f.normal) * quick).norm();
            lowest = std::min(lowest, f.lift);
        }
        l.sink += (lowest - l.sink) * (1 - std::exp(-step * 10));
        if (!l.stand && std::fabs(l.sink) < 1e-3f && std::all_of(l.feet.begin(), l.feet.end(), [](const auto& f) { return std::fabs(f.lift) < 1e-3f; })) l.feet.clear();
        std::vector<std::pair<int, V3>> goals;
        for (const Entity::Limbs::Foot& f : l.feet) if (const int i = node(f.bone); i >= 0) goals.push_back({i, at(w[(size_t)i]) + V3(0, f.lift, 0)});
        for (M4& x : w) x.m[13] += l.sink;
        for (size_t k = 0, g = 0; k < l.feet.size() && g < goals.size(); k++) if (node(l.feet[k].bone) == goals[g].first) {
            reach(goals[g].first, goals[g].second, 1, nullptr);
            rotate(goals[g].first, at(w[(size_t)goals[g].first]), arc(V3(0, 1, 0), l.feet[k].normal));
            g++;
        }
    }
    const auto place = [&](const Entity::Limbs::Goal& g) { return g.whom ? at(whereIs(*g.whom)) + g.at : g.at; };
    for (Entity::Limbs::Goal& g : l.goals) {
        g.now = towards(g.now, g.away ? 0 : g.weight, step * g.speed);
        const int i = node(g.bone);
        if (i < 0 || g.now <= 0) continue;
        const float soft = g.now * g.now * (3 - 2 * g.now);
        if (!g.look) { reach(i, place(g), soft, g.hasPole ? &g.pole : nullptr); continue; }
        // a head: turned from where the figure looks to the goal, a part of it by the neck
        const V3 ahead = V3(own.m[8], own.m[9], own.m[10]).norm(), eye = at(w[(size_t)i]), to = place(g) - eye;
        if (to.len() < 1e-3f) continue;
        Quat q = arc(ahead, to);
        const float angle = 2 * std::acos(std::clamp(q.w, -1.0f, 1.0f)), most = g.limit * 0.0174533f;
        q = part(q, soft * (angle > most ? most / angle : 1));
        // it turns to a new goal, it does not jump
        g.turned = Quat::slerp(g.turned, q, 1 - std::exp(-step * g.speed * 2));
        const int neck = above(i);
        if (neck >= 0) rotate(neck, at(w[(size_t)neck]), part(g.turned, 0.35f));
        rotate(i, at(w[(size_t)i]), part(g.turned, neck >= 0 ? 0.65f : 1.0f));
    }
    std::erase_if(l.goals, [](const Entity::Limbs::Goal& g) { return g.away && g.now <= 0; });
    const M4 back = inverse(own);
    for (size_t i = 0; i < n; i++) e->nodeWorld[i] = back * w[i];
    if (l.goals.empty() && l.feet.empty()) e->limbs.reset();
}

void Engine::bindLimbs() {
    VM& vm = *vmp;
    auto method = [&](const char* n, vx::NativeFn f) { entityClass->methods[vm.str(n)] = Value::obj(vm.alloc<vx::ObjNative>(n, std::move(f))); };
    const auto bone = [this](VM& vm, Entity* e, Value v, const char* f) {
        const std::string n = v.isNil() ? "" : vm.toStr(v);
        sync();
        const ModelAsset* m = model(e->model);
        if (m) for (const ModelNode& q : m->nodes) if (q.name == n) return n;
        vm.error(std::string(f) + "(): the object has no bone '" + n + "' (see e.bones())");
    };
    const auto goal = [bone](VM& vm, int argc, Value* a, const KwArgs* k, bool look) {
        const char* f = look ? "look_with" : "reach";
        Entity* e = ent(vm, a[0]);
        const std::string name = bone(vm, e, argOrKw(argc, a, 1, k, "bone"), f);
        const Value to = argOrKw(argc, a, 2, k, "target");
        if (!e->limbs) { if (to.isNil()) return Value::nil(); e->limbs = std::make_unique<Entity::Limbs>(); }
        auto& all = e->limbs->goals;
        auto g = std::find_if(all.begin(), all.end(), [&](const auto& x) { return x.bone == name && x.look == look; });
        if (to.isNil()) { if (g != all.end()) { g->away = true; if (g->whom) { g->at = V3((float)fieldNum(vm, g->whom->inst, "x", 0), (float)fieldNum(vm, g->whom->inst, "y", 0), (float)fieldNum(vm, g->whom->inst, "z", 0)) + g->at; g->whom = nullptr; } } return Value::nil(); }
        Entity::Limbs::Goal n;
        n.bone = name; n.look = look;
        if (to.isObj() && to.o()->type == vx::OT::Inst && ((ObjInst*)to.o())->host) { n.whom = ent(vm, to); if (n.whom == e) vm.error(std::string(f) + "(): the target is the object itself"); }
        else n.at = to.isObj() && to.o()->type == vx::OT::Vec ? V3((float)((vx::ObjVec*)to.o())->x, (float)((vx::ObjVec*)to.o())->y, (float)((vx::ObjVec*)to.o())->z) : point(vm, to, f);
        n.weight = (float)std::clamp(finite(num(vm, argc, a, 3, k, "weight", 1)), 0.0, 1.0);
        n.speed = (float)std::clamp(finite(num(vm, argc, a, 99, k, "speed", 5)), 0.01, 1000.0);
        n.limit = (float)std::clamp(finite(num(vm, argc, a, 99, k, "limit", 75)), 0.0, 180.0);
        if (const Value p = kw(k, "pole"); !p.isNil()) { n.pole = point(vm, p, f); n.hasPole = true; }
        if (g != all.end()) { n.now = g->now; n.turned = g->turned; *g = n; }
        else all.push_back(n);
        return Value::nil();
    };
    // e.reach("hand", target, weight=1, pole=None, speed=5); target None: lets go
    method("reach", [goal](VM& vm, int argc, Value* a, const KwArgs* k) { return goal(vm, argc, a, k, false); });
    method("look_with", [goal](VM& vm, int argc, Value* a, const KwArgs* k) { return goal(vm, argc, a, k, true); });
    // e.feet("left foot", "right foot", …, height=0.5): they stand on what is still below them; e.feet(): as the animation has it
    method("feet", [bone](VM& vm, int argc, Value* a, const KwArgs* k) {
        Entity* e = ent(vm, a[0]);
        if (argc < 2) { if (e->limbs) e->limbs->stand = false; return Value::nil(); }
        std::vector<Entity::Limbs::Foot> feet;
        for (int i = 1; i < std::min(argc, 9); i++) { Entity::Limbs::Foot f; f.bone = bone(vm, e, a[i], "feet"); feet.push_back(f); }
        if (!e->limbs) e->limbs = std::make_unique<Entity::Limbs>();
        e->limbs->feet = std::move(feet);
        e->limbs->stand = true;
        e->limbs->high = (float)std::clamp(finite(num(vm, 0, a, 99, k, "height", 0.5)), 0.01, 100.0);
        return Value::nil();
    });
}

}  // namespace vxe
