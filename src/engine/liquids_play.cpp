// Undertow in a game: the liquids that a script describes and pours, objects that are full of one or that one runs out of, and what of it the renderer gets to see.
#include <algorithm>
#include <cmath>

#include "bind.h"
#include "engine.h"

namespace vxe {

using namespace vx;

static std::vector<LiquidKind> usual() {
    std::vector<LiquidKind> k(8);
    const auto set = [&](int i, const char* name, float density, float thick, float cling, float pull, Color c, float clear, float milky, float rough, float metal, float glow, float foam) {
        LiquidKind& l = k[(size_t)i];
        l.name = name; l.density = density; l.thick = thick; l.cling = cling; l.pull = pull; l.color = c; l.clear = clear; l.milky = milky; l.rough = rough; l.metal = metal; l.glow = glow; l.foam = foam;
    };
    set(0, "water", 1000, 0.01f, 0.05f, 0.25f, {0.55f, 0.82f, 0.86f, 1}, 6.5f, 0.015f, 0.02f, 0, 0, 1);
    set(1, "oil", 880, 0.22f, 0.3f, 0.4f, {0.86f, 0.62f, 0.12f, 1}, 0.35f, 0.05f, 0.03f, 0, 0, 0.1f);
    set(2, "honey", 1400, 0.85f, 0.7f, 0.6f, {1.0f, 0.74f, 0.24f, 1}, 0.16f, 0.35f, 0.04f, 0, 0, 0);
    set(3, "milk", 1030, 0.03f, 0.1f, 0.3f, {0.95f, 0.93f, 0.88f, 1}, 0.01f, 1, 0.08f, 0, 0, 0.3f);
    set(4, "lava", 2700, 0.72f, 0.6f, 0.5f, {1.0f, 0.42f, 0.06f, 1}, 0.03f, 1, 0.55f, 0, 2.6f, 0);
    set(5, "mercury", 13500, 0.01f, 0, 0.9f, {0.80f, 0.81f, 0.83f, 1}, 0.001f, 1, 0.05f, 1, 0, 0);
    set(6, "blood", 1060, 0.12f, 0.3f, 0.4f, {0.42f, 0.01f, 0.02f, 1}, 0.02f, 0.7f, 0.05f, 0, 0, 0.1f);
    set(7, "slime", 1200, 0.55f, 0.6f, 0.9f, {0.25f, 0.85f, 0.15f, 1}, 0.15f, 0.45f, 0.06f, 0, 0.15f, 0);
    return k;
}

void Engine::bindLiquids() {
    liquids.kinds = usual();
    liquids.still = [this](V3 lo, V3 hi, std::vector<LiquidWall>& out) { phys.walls(lo, hi, false, out); };
    liquids.moving = [this](V3 lo, V3 hi, std::vector<LiquidWall>& out) { phys.walls(lo, hi, true, out); };
    liquids.push = [this](Entity* e, V3 at, V3 impulse) { phys.pushAt(e, at, impulse); };
    phys.changes = [this] { liquids.finish(); };
    auto def = [this](const char* n, std::function<Value(VM&, int, Value*, const KwArgs*)> f) { vmp->defineNative(n, [this, f](VM& vm, int argc, Value* a, const KwArgs* k) { liquids.finish(); return f(vm, argc, a, k); }); };
    const auto at = [this](VM& vm, int argc, Value* a, int i, const KwArgs* k, const char* name, double d) { return (float)std::clamp(finite(num(vm, argc, a, i, k, name, d)), -1e6, 1e6); };
    const auto which = [this](VM& vm, Value v, const char* f) {
        const std::string name = v.isNil() ? "water" : vm.toStr(v);
        const int k = liquids.kind(name);
        if (k < 0) { std::string all; for (const LiquidKind& q : liquids.kinds) all += (all.empty() ? "" : ", ") + q.name; vm.error(std::string(f) + "(): there is no liquid '" + name + "' (" + all + ")"); }
        return k;
    };
    // liquid("paint", density=1300, thick=.4, color="#2040ff", clear=.02, milky=1): another name, or another look for one that is there
    def("liquid", [this](VM& vm, int argc, Value* a, const KwArgs* kws) {
        static const std::vector<std::string> known = {"name", "density", "thick", "cling", "pull", "color", "clear", "milky", "rough", "metal", "glow", "foam"};
        if (kws) for (auto& [n, v] : *kws) if (std::find(known.begin(), known.end(), n->s) == known.end()) vm.error("liquid(): unknown argument '" + n->s + "'");
        const std::string name = vm.toStr(argOrKw(argc, a, 0, kws, "name"));
        if (name.empty() || name.size() > 60) vm.error("liquid(): a liquid needs a name");
        const int old = liquids.kind(name);
        if (old < 0 && liquids.kinds.size() >= 64) vm.error("liquid(): at most 64 liquids");
        LiquidKind k = old < 0 ? LiquidKind() : liquids.kinds[(size_t)old];
        k.name = name;
        const auto n = [&](const char* what, float& to, double lo, double hi) { to = (float)std::clamp(finite(num(vm, 0, a, 99, kws, what, (double)to)), lo, hi); };
        n("density", k.density, 20, 30000); n("thick", k.thick, 0, 1); n("cling", k.cling, 0, 1); n("pull", k.pull, 0, 1);
        n("clear", k.clear, 0.0005, 1000); n("milky", k.milky, 0, 1); n("rough", k.rough, 0.01, 1); n("metal", k.metal, 0, 1); n("glow", k.glow, 0, 1000); n("foam", k.foam, 0, 4);
        if (const Value c = kw(kws, "color"); !c.isNil()) k.color = parseColor(vm, c);
        if (old < 0) liquids.kinds.push_back(k); else liquids.kinds[(size_t)old] = k;
        liquids.wake();
        return Value::nil();
    });
    def("liquid_detail", [this, at](VM& vm, int argc, Value* a, const KwArgs* k) {
        float apart = at(vm, argc, a, 0, k, "apart", 0.07);
        int most = (int)at(vm, argc, a, 1, k, "most", 40000);
        if (touchUi) { apart *= 1.4f; most = std::min(most, 10000); }
        liquids.detail(apart, most);
        return Value::num(liquids.apart());
    });
    def("liquid_fill", [this, at, which](VM& vm, int argc, Value* a, const KwArgs* k) {
        const int kind = which(vm, argOrKw(argc, a, 0, k, "liquid"), "liquid_fill");
        const V3 p(at(vm, argc, a, 1, k, "x", 0), at(vm, argc, a, 2, k, "y", 0), at(vm, argc, a, 3, k, "z", 0)), s(std::fabs(at(vm, argc, a, 4, k, "width", 1)), std::fabs(at(vm, argc, a, 5, k, "height", 1)), std::fabs(at(vm, argc, a, 6, k, "depth", 1)));
        const int n = liquids.fill(kind, p, s);
        return Value::num((double)n * std::pow((double)liquids.apart(), 3) * 1000);
    });
    // in every frame: a stream with `flow` litres in a second
    def("liquid_pour", [this, at, which](VM& vm, int argc, Value* a, const KwArgs* k) {
        const int kind = which(vm, argOrKw(argc, a, 0, k, "liquid"), "liquid_pour");
        const V3 p(at(vm, argc, a, 1, k, "x", 0), at(vm, argc, a, 2, k, "y", 0), at(vm, argc, a, 3, k, "z", 0)), way(at(vm, argc, a, 5, k, "dx", 0), at(vm, argc, a, 6, k, "dy", -1), at(vm, argc, a, 7, k, "dz", 0));
        const float flow = std::clamp(at(vm, argc, a, 4, k, "flow", 5), 0.0f, 20000.0f), wide = std::clamp(at(vm, argc, a, 9, k, "wide", 0.1), 0.01f, 100.0f);
        // what comes through an opening comes as fast as it must
        liquids.pour(kind, p, way, std::clamp(std::max(at(vm, argc, a, 8, k, "speed", 1), flow * 0.001f / (wide * wide * 0.7854f)), 0.0f, 60.0f), flow * dt, wide);
        return Value::nil();
    });
    const auto box = [this, at, which](bool away) {
        return [this, at, which, away](VM& vm, int argc, Value* a, const KwArgs* k) {
            const V3 p(at(vm, argc, a, 0, k, "x", 0), at(vm, argc, a, 1, k, "y", 0), at(vm, argc, a, 2, k, "z", 0)), s(std::fabs(at(vm, argc, a, 3, k, "width", 1)), std::fabs(at(vm, argc, a, 4, k, "height", 1)), std::fabs(at(vm, argc, a, 5, k, "depth", 1)));
            const Value v = argOrKw(argc, a, 6, k, "liquid");
            const int kind = v.isNil() ? -1 : which(vm, v, away ? "liquid_drain" : "liquid_amount");
            return Value::num(away ? liquids.drain(p, s * 0.5f, false, kind) : liquids.litres(p, s * 0.5f, kind));
        };
    };
    def("liquid_drain", box(true));
    def("liquid_amount", box(false));
}

/** Objects with the field `liquid`: a tank that is full at the start, or with `flow` a tap. Then a step of all that flows. */
void Engine::flowLiquids(float step) {
    liquids.finish();
    if (editMode) return;
    if (liquidsNamed != liquids.kinds.size()) {                     // a script has given a name to one that an object was waiting for
        liquidsNamed = liquids.kinds.size();
        for (auto& e : ents) if (const auto it = e->inst->fields.find(vmp->str("liquid")); it != e->inst->fields.end() && it->second.isObj() && it->second.o()->type == OT::Str) e->liquid = liquids.kind(((ObjStr*)it->second.o())->s);
    }
    for (auto& up : ents) {
        Entity* e = up.get();
        if (e->dead || e->liquid < 0) continue;
        M4 w = M4::translate(e->pos) * M4::rotate(e->rot);           // the matrices of this frame are not made yet
        int depth = 0;
        for (const Entity* p = e->parent; p && depth < 32; p = p->parent, depth++) w = M4::translate(p->pos) * M4::rotate(p->rot) * w;
        const V3 at(w.m[12], w.m[13], w.m[14]), down = w.dir(V3(0, -1, 0)).norm(), h = e->halfExt();
        if (e->flow > 0) liquids.pour(e->liquid, at, down, std::max(0.5f, std::min(20.0f, e->flow * 0.001f / std::max(1e-4f, h.x * h.z * 3.14159f))), e->flow * step, std::min(h.x, h.z) * 2);
        else if (!e->poured) liquids.fill(e->liquid, at, h * 2);
        e->poured = true;
    }
    if (!liquids.count()) { drops.reset(); return; }
    if (const unsigned b = phys.built(); b != liquidsBuilt) { liquidsBuilt = b; liquids.walls(); }
    // with many frames in a second it goes its own pace, and is shown between two of its steps: as smooth as the picture is, and no dearer than with 60
    constexpr float PACE = 1 / 60.0f;
    liquidsClock += step;
    const bool own = step < 0.0125f;
    showLiquids(own ? std::clamp(PACE - liquidsClock, -step, PACE) : 0);
    if (own && liquidsClock < PACE) return;
    const float go = own ? PACE : step;
    liquidsClock = own ? std::min(liquidsClock - PACE, PACE) : 0;
    liquids.start(go, gravity);                                     // the next frame has what comes out of it
}

/** Keeps what the renderer needs, while the next step is being worked out. */
void Engine::showLiquids(float behind) {
    if (!liquids.count()) { drops.reset(); dropsShown = ~0u; return; }
    if (drops && dropsShown == liquids.changed && (behind == dropsBehind || !liquids.awake())) return;
    dropsBehind = behind;
    dropsShown = liquids.changed;
    auto d = std::make_shared<std::vector<float>>(liquids.count() * 12);
    for (size_t i = 0; i < liquids.count(); i++) {
        float* o = d->data() + i * 12;
        const Liquids::Skin& k = liquids.skin[i];
        const V3 v = liquids.vel[i], p = liquids.pos[i] + k.by - v * behind;
        // one on its own is a small drop, not a ball as wide as its share of a pool
        o[0] = p.x; o[1] = p.y; o[2] = p.z; o[3] = liquids.apart() * (0.5f + 0.5f * std::clamp((liquids.filled(i) - 0.25f) * 2.2f, 0.0f, 1.0f));
        o[4] = v.x * dt; o[5] = v.y * dt; o[6] = v.z * dt; o[7] = (float)liquids.what[i] + std::clamp(liquids.foam[i], 0.0f, 1.0f) * 0.99f;
        o[8] = k.n.x; o[9] = k.n.y; o[10] = k.n.z; o[11] = k.flat > 0 ? k.flat : 1;
    }
    drops = std::move(d);
    fd.dropsNow++;
    fd.dropsApart = liquids.apart();
}

void Engine::buildLiquids() {
    fd.drops = drops;
    if (drops) fd.liquids = liquids.kinds;
}

}  // namespace vxe
