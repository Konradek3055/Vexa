// Smoke, fire and sparks inside the engine: where every object with an effect was, and burst() for scripts.
#include <algorithm>
#include <cmath>

#include "bind.h"
#include "effects.h"
#include "film.h"

namespace vxe {

namespace effects {
#define SHEET(n) extern const unsigned char n[]; extern const size_t n##Size;
SHEET(smoke0) SHEET(smoke1) SHEET(smoke2) SHEET(fire0) SHEET(fire1) SHEET(fire2)
#undef SHEET
}  // namespace effects

namespace {
/** Where an object is, with its parents; `look` gives the place and the turn of one of them. */
template <class F> void placeOf(Entity* e, const F& look, V3& at, V3& up) {
    V3 pos, rot;
    look(e, pos, rot);
    M4 w = M4::translate(pos) * M4::rotate(rot);
    int depth = 0;
    for (Entity* p = e->parent; p && depth < 32; p = p->parent, depth++) { look(p, pos, rot); w = M4::translate(pos) * M4::rotate(rot) * w; }
    at = V3(w.m[12], w.m[13], w.m[14]);
    up = w.dir(V3(0, 1, 0));
}
}  // namespace

/** Where the film had the objects with an effect in the seconds before t. */
void Engine::filmEffects(const film::Film& f, double t) {
    VM& vm = *vmp;
    bool any = false;
    for (auto& e : ents) { e->effectFilmed = false; any |= e->effect >= 0 && !e->dead; }
    if (!any) return;
    std::map<const Entity*, const film::Track*> tracks;
    for (const film::Track& k : f.tracks) if (k.kind == film::Track::Object && !k.mute && !k.curves.empty()) if (Entity* e = findById(k.object)) tracks[e] = &k;
    std::vector<double> v;
    for (auto& up : ents) {
        Entity* e = up.get();
        if (e->dead || e->effect < 0) continue;
        const film::Track* own = tracks.count(e) ? tracks[e] : nullptr;
        const auto number = [&](const char* name, double at, float still) { if (own) if (const auto c = own->curves.find(name); c != own->curves.end()) { c->second.at(at, v); if (!v.empty()) return (float)finite(v[0]); } return still; };
        const auto look = [&](double at) {
            return [&, at](Entity* o, V3& pos, V3& rot) {
                pos = o->pos; rot = o->rot;
                const auto k = tracks.find(o);
                if (k == tracks.end()) return;
                if (const auto c = k->second->curves.find("pos"); c != k->second->curves.end()) { c->second.at(at, v); if (v.size() > 2) pos = V3((float)v[0], (float)v[1], (float)v[2]); }
                if (const auto c = k->second->curves.find("rot"); c != k->second->curves.end()) { c->second.at(at, v); if (v.size() > 2) rot = V3((float)v[0], (float)v[1], (float)v[2]); }
            };
        };
        float large = 0.01f, slow = 20;                                     // over the whole film, so that nothing is cut off
        for (int i = 0; i <= 8; i++) { const double at = f.length * i / 8; large = std::max(large, number("effect_size", at, e->effectSize)); slow = std::min(slow, number("effect_speed", at, e->effectSpeed)); }
        const double window = std::min(effects::lasts(e->effect, large, slow) + 0.2, 60.0), start = fieldNum(vm, e->inst, "effect_start", 0);
        e->been.clear();
        constexpr double RATE = 30;
        for (long k = (long)std::floor((t - window) * RATE), n = (long)std::ceil(t * RATE); k <= n; k++) {
            const double at = (double)k / RATE;
            effects::Sample s;
            s.t = at;
            placeOf(e, look(std::max(0.0, at)), s.pos, s.up);
            s.size = number("effect_size", std::max(0.0, at), e->effectSize); s.speed = number("effect_speed", std::max(0.0, at), e->effectSpeed);
            s.amount = at < start || (at < 0 && effects::once(e->effect)) ? 0 : number("effect_amount", std::max(0.0, at), e->effectAmount);
            e->been.push_back(s);
        }
        e->effectFilmed = true;
    }
}

/** What is under a point, for dust that lies on the ground; asked again only when the point has moved. */
float Engine::effectGround(Entity* e, V3 at) {
    std::vector<V3>& known = e ? e->grounds : burstGrounds;
    for (const V3& k : known) if (std::fabs(k.x - at.x) + std::fabs(k.z - at.z) < 0.3f && k.y < at.y + 0.3f) return k.y;
    std::set<int> own;
    for (Entity* p = e; p; p = p->parent) own.insert((int)fieldNum(*vmp, p->inst, "_id", 0));
    if (e) for (auto& o : ents) if (o->parent) { Entity* p = o->parent; int depth = 0; while (p && depth++ < 32) { if (own.count((int)fieldNum(*vmp, p->inst, "_id", 0))) { own.insert((int)fieldNum(*vmp, o->inst, "_id", 0)); break; } p = p->parent; } }
    V3 hit, normal;
    const float y = surface(at + V3(0, 0.25f, 0), V3(0, -1, 0), own, hit, normal, 200) ? hit.y : -1e9f;
    if (known.size() > 64) known.erase(known.begin(), known.begin() + 32);
    known.push_back({at.x, y, at.z});
    return y;
}

void Engine::buildEffects() {
    fd.puffs.clear();
    VM& vm = *vmp;
    const auto shine = [&](V3 at, float light, Color c, float size, bool shadow) {
        if (light <= 0.01f) return;
        Light l;
        l.pos = at;
        l.color = c;
        l.intensity = 2.4f * light;
        l.range = std::clamp(7 * std::sqrt(light) + size, 1.0f, 60.0f);
        l.shadow = shadow;
        l.flame = 0.22f * size;
        fd.lights.push_back(l);
    };
    for (auto& up : ents) {
        Entity* e = up.get();
        if (e->dead) continue;
        if (e->effect < 0) { if (!e->been.empty()) e->been.clear(); continue; }
        if (frameNo % 64 == 0) e->grounds.clear();                          // the ground may have moved
        effects::Order o;
        o.kind = e->effect;
        o.seed = (int)fieldNum(vm, e->inst, "_id", 0);
        o.now = time;
        o.tinted = e->effectTinted;
        o.tint = e->effectColor;
        if (e->effectFilmed) { o.been = e->been; e->effectFilmed = false; }
        else {
            effects::Sample s;
            s.t = time;
            s.pos = V3(e->world.m[12], e->world.m[13], e->world.m[14]);
            s.up = e->world.dir(V3(0, 1, 0)).norm();
            s.amount = e->effectAmount; s.size = e->effectSize; s.speed = e->effectSpeed;
            if (editMode) { o.been = {s}; o.loops = true; }
            else {
                if (e->been.empty()) e->effectSince = time;
                if (time - e->effectSince < fieldNum(vm, e->inst, "effect_start", 0)) s.amount = 0;
                if (e->been.size() > 1 && time - e->been[e->been.size() - 2].t < 1 / 60.0) e->been.back() = s; else e->been.push_back(s);
                const double old = time - effects::lasts(e->effect, e->effectSize, e->effectSpeed) - 1;
                size_t gone = 0;
                while (gone + 1 < e->been.size() && e->been[gone + 1].t < old) gone++;
                if (gone > 60) e->been.erase(e->been.begin(), e->been.begin() + (long)gone);
                o.been = e->been;
                o.began = effects::once(e->effect) || e->effectSince > sceneSince + 0.5;       // what burns from the beginning of the scene has its smoke already
            }
        }
        o.ground = [this, e](V3 at) { return effectGround(e, at); };
        float light = 0;
        Color c;
        effects::puffs(o, fd.puffs, light, c);
        const effects::Sample& now = o.been.back();
        shine(now.pos + V3(0, 0.75f * now.size, 0), light, c, now.size, e->shadow);
        if (overlay) {
            const V3 at(e->world.m[12], e->world.m[13], e->world.m[14]);
            for (int ax = 0; ax < 3; ax++) { const V3 d(ax == 0 ? 0.22f : 0, ax == 1 ? 0.22f : 0, ax == 2 ? 0.22f : 0); fd.lines.push_back({at - d, at + d}); fd.lineColors.push_back({0.62f, 0.8f, 1, 1}); }
        }
    }
    if (frameNo % 64 == 0) burstGrounds.clear();
    for (const Burst& b : bursts) {
        effects::Order o;
        o.kind = b.kind; o.seed = b.seed; o.now = time; o.tinted = b.tinted; o.tint = b.tint; o.began = true;
        effects::Sample s = b.at, end = b.at;
        s.t = b.from; end.t = b.from + b.length; o.been.push_back(s); o.been.push_back(end);
        end.t += 0.001; end.amount = 0; o.been.push_back(end);
        o.ground = [this](V3 at) { return effectGround(nullptr, at); };
        float light = 0;
        Color c;
        effects::puffs(o, fd.puffs, light, c);
        shine(b.at.pos + V3(0, 0.75f * b.at.size, 0), light, c, b.at.size, true);
    }
    bursts.erase(std::remove_if(bursts.begin(), bursts.end(), [&](const Burst& b) { return time > b.from + b.length + effects::lasts(b.kind, b.at.size, b.at.speed) || time < b.from; }), bursts.end());
    if (!fd.puffs.empty() && fd.sheets[0] < 0) {
        using namespace effects;
        const std::vector<uint8_t> files[2][3] = {{{smoke0, smoke0 + smoke0Size}, {smoke1, smoke1 + smoke1Size}, {smoke2, smoke2 + smoke2Size}}, {{fire0, fire0 + fire0Size}, {fire1, fire1 + fire1Size}, {fire2, fire2 + fire2Size}}};
        for (int i = 0; i < 2; i++) {
            TextureData a, b;
            if (!sheets(files[i], a, b)) continue;
            a.name = i ? "fire a" : "smoke a"; b.name = i ? "fire b" : "smoke b";
            texList.push_back(std::move(a)); fd.sheets[i * 2] = (int)texList.size() - 1;
            texList.push_back(std::move(b)); fd.sheets[i * 2 + 1] = (int)texList.size() - 1;
        }
    }
}

void Engine::bindEffects() {
    // burst("explosion", x, y, z, size=1, amount=1, speed=1, seconds=0.3, color=None): smoke, fire, dust or sparks at a place, once
    vmp->defineNative("burst", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const std::string name = vm.toStr(argOrKw(argc, a, 0, k, "effect"));
        Burst b;
        b.kind = effects::find(name);
        if (b.kind < 0) { std::string all; for (const std::string& n : effects::names()) all += (all.empty() ? "" : ", ") + n; vm.error("burst(): there is no effect '" + name + "' (" + all + ")"); }
        b.at.pos = V3((float)finite(num(vm, argc, a, 1, k, "x", 0)), (float)finite(num(vm, argc, a, 2, k, "y", 0)), (float)finite(num(vm, argc, a, 3, k, "z", 0)));
        b.at.size = (float)std::clamp(finite(num(vm, argc, a, 4, k, "size", 1)), 0.01, 100.0);
        b.at.amount = (float)std::clamp(finite(num(vm, 0, a, 9, k, "amount", 1)), 0.0, 10.0);
        b.at.speed = (float)std::clamp(finite(num(vm, 0, a, 9, k, "speed", 1)), 0.05, 20.0);
        b.length = std::clamp(finite(num(vm, 0, a, 9, k, "seconds", 0.3)), 0.01, 60.0);
        if (const Value c = kw(k, "color"); !c.isNil()) { b.tint = parseColor(vm, c); b.tinted = true; }
        b.from = time;
        b.seed = ++burstSeed;
        if (bursts.size() >= 64) bursts.erase(bursts.begin());
        bursts.push_back(b);
        return Value::nil();
    });
}

}  // namespace vxe
