// Smoke, fire and sparks inside the engine: where every object with an effect was, and burst() for scripts.
#include <algorithm>
#include <cmath>

#include "../core/parallel.h"
#include "bind.h"
#include "effects.h"
#include "film.h"
#include "particles.h"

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
        if (e->dead || e->effect < 0 || e->effect >= OWN_EFFECTS) continue;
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

int Engine::effectIndex(const std::string& name) const {
    for (size_t i = 0; i < particleKinds.size(); i++) if (particleKinds[i].name == name) return OWN_EFFECTS + (int)i;
    return effects::find(name);
}

void Engine::runCloud(ParticleCloud& c, const ParticleKind& k, const M4& world, V3 at, float amount, float size, float speed, bool warm, const Entity* own) {
    ParticleCloud::Source s;
    s.pos = at;
    s.up = world.dir(V3(0, 1, 0)).norm(); s.right = world.dir(V3(1, 0, 0)).norm();
    s.amount = amount; s.size = size; s.speed = speed;
    c.run(k, s, time, warm, [this, own](V3 from, V3 dir, float far, V3& hit, V3& n) {
        RayHit h;
        if (!phys.ray(from, dir, far, 0, own, h)) return false;
        hit = h.at; n = h.normal;
        return true;
    });
}

void Engine::buildSwarm(ParticleCloud& c, const ParticleKind& k, bool tinted, Color tint) {
    if (c.all.empty()) return;
    FrameData::Swarm w;
    w.tex = k.tex; w.columns = k.columns; w.rows = k.rows; w.lit = k.lit; w.sorted = !k.add && c.all.size() <= 60000;
    w.first = (uint32_t)(fd.swarm.size() / 20);
    w.count = (uint32_t)c.all.size();
    fd.swarm.resize(fd.swarm.size() + c.all.size() * 20);
    float* o = &fd.swarm[(size_t)w.first * 20];
    const auto lin = [](float x) { return std::pow(std::max(x, 0.0f), 2.2f); };
    // the curves as a table: a colour needs powers, and there are many particles
    constexpr int FINE = 64;
    struct Look { float size, r, g, b, a; } look[FINE + 1];
    for (int i = 0; i <= FINE; i++) {
        const float t = (float)i / FINE, u = t * (float)(k.size.size() - 1), q = t * (float)(k.color.size() - 1);
        const size_t m = std::min((size_t)u, k.size.size() - 1), n = std::min((size_t)q, k.color.size() - 1);
        const Color &x = k.color[n], &y = k.color[std::min(n + 1, k.color.size() - 1)];
        const float f = q - (float)n, bright = 1 + k.glow;
        const auto mix = [&](float p, float r, float over) { return (lin(p) + (lin(r) - lin(p)) * f) * bright * (tinted ? lin(over) : 1); };
        look[i] = {k.size[m] + (k.size[std::min(m + 1, k.size.size() - 1)] - k.size[m]) * (u - (float)m), mix(x.r, y.r, tint.r), mix(x.g, y.g, tint.g), mix(x.b, y.b, tint.b), (x.a + (y.a - x.a) * f) * (tinted ? tint.a : 1)};
    }
    const int frames = k.columns * k.rows;
    const auto one = [&](size_t i) {
        const ParticleCloud::One& p = c.all[i];
        const float t = std::clamp(p.age / p.life, 0.0f, 1.0f), s = t * FINE;
        const int n = std::min((int)s, FINE - 1);
        const Look &a = look[n], &b = look[n + 1];
        const float f = s - (float)n;
        float* q = o + i * 20;
        q[0] = p.pos.x; q[1] = p.pos.y; q[2] = p.pos.z; q[3] = (a.size + (b.size - a.size) * f) * p.size;
        q[4] = a.r + (b.r - a.r) * f; q[5] = a.g + (b.g - a.g) * f; q[6] = a.b + (b.b - a.b) * f; q[7] = a.a + (b.a - a.a) * f;
        const V3 along = p.vel * k.stretch;
        q[8] = along.x; q[9] = along.y; q[10] = along.z; q[11] = p.turn;
        q[12] = frames > 1 ? std::min((float)frames - 1.001f, t * (float)frames) : 0; q[13] = k.add ? 1.0f : 0.0f; q[14] = q[15] = 0;
        q[16] = p.vel.x * dt; q[17] = p.vel.y * dt; q[18] = p.vel.z * dt; q[19] = 0;
    };
    constexpr size_t PIECE = 4000;
    if (c.all.size() > 12000) parallelFor((c.all.size() + PIECE - 1) / PIECE, [&](size_t m) { for (size_t i = m * PIECE, e = std::min(c.all.size(), i + PIECE); i < e; i++) one(i); });
    else for (size_t i = 0; i < c.all.size(); i++) one(i);
    fd.swarms.push_back(w);
}

void Engine::buildEffects() {
    fd.puffs.clear();
    fd.swarms.clear();
    fd.swarm.clear();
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
        if (e->effect >= OWN_EFFECTS) {
            if ((size_t)(e->effect - OWN_EFFECTS) >= particleKinds.size()) continue;
            const ParticleKind& k = particleKinds[(size_t)(e->effect - OWN_EFFECTS)];
            const V3 at(e->world.m[12], e->world.m[13], e->world.m[14]);
            if (!e->cloud) { e->cloud = std::make_shared<ParticleCloud>(); e->cloud->seed = (uint32_t)fieldNum(vm, e->inst, "_id", 0) + 1; e->effectSince = time; }
            const bool waits = !editMode && time - e->effectSince < fieldNum(vm, e->inst, "effect_start", 0);
            if (editMode && e->cloud->over) e->cloud->at = -1;                // the editor shows it again and again
            runCloud(*e->cloud, k, e->world, at, waits ? 0 : e->effectAmount, e->effectSize, e->effectSpeed, !k.once() && !waits && e->effectSince < sceneSince + 0.5, e);
            buildSwarm(*e->cloud, k, e->effectTinted, e->effectColor);
            if (k.light > 0) shine(at, k.light * e->effectAmount * std::min(1.0f, (float)e->cloud->all.size() / std::max(1.0f, (k.once() ? (float)k.count : k.rate * k.life[0]) * 0.5f)), k.color.front(), e->effectSize, e->shadow);
            continue;
        }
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
    for (Burst& b : bursts) {
        if (b.kind >= OWN_EFFECTS) {
            if ((size_t)(b.kind - OWN_EFFECTS) >= particleKinds.size()) continue;
            const ParticleKind& k = particleKinds[(size_t)(b.kind - OWN_EFFECTS)];
            if (!b.cloud) { b.cloud = std::make_shared<ParticleCloud>(); b.cloud->seed = (uint32_t)b.seed + 100000; }
            runCloud(*b.cloud, k, M4::identity(), b.at.pos, k.once() || time < b.from + b.length ? b.at.amount : 0, b.at.size, b.at.speed, false, nullptr);
            buildSwarm(*b.cloud, k, b.tinted, b.tint);
            if (k.light > 0) shine(b.at.pos, k.light * b.at.amount * std::max(0.0f, 1 - (float)(time - b.from) / std::max(0.05f, k.life[0] + (k.once() ? 0 : (float)b.length))), k.color.front(), b.at.size, true);
            continue;
        }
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
    bursts.erase(std::remove_if(bursts.begin(), bursts.end(), [&](const Burst& b) { return time > b.from + b.length + (b.kind >= OWN_EFFECTS ? (size_t)(b.kind - OWN_EFFECTS) < particleKinds.size() ? (double)particleKinds[(size_t)(b.kind - OWN_EFFECTS)].life[1] + 0.1 : 0 : effects::lasts(b.kind, b.at.size, b.at.speed)) || time < b.from; }), bursts.end());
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
    // particle_effect("snow", rate=400, life=(6, 9), shape="box", extent=(40, 1, 40), …): from now on it is an effect like "smoke"
    vmp->defineNative("particle_effect", [this](VM& vm, int argc, Value* a, const KwArgs* kws) {
        static const std::vector<std::string> known = {"name", "rate", "count", "life", "shape", "extent", "speed", "way", "spread", "gravity", "drag", "wind", "turbulence", "scale", "swirl", "pull", "collide", "bounce", "grip", "follow", "size", "color", "stretch", "spin", "glow", "lit", "add", "light", "picture", "columns", "rows", "most"};
        if (kws) for (auto& [n, v] : *kws) if (std::find(known.begin(), known.end(), n->s) == known.end()) vm.error("particle_effect(): unknown argument '" + n->s + "'");
        ParticleKind k;
        k.name = vm.toStr(argOrKw(argc, a, 0, kws, "name"));
        if (k.name.empty() || k.name.size() > 60 || effects::find(k.name) >= 0 || k.name == "light" || k.name == "effect") vm.error("particle_effect(): the name '" + k.name + "' is taken or is no name");
        for (const char* s : SHAPES) if (k.name == s) vm.error("particle_effect(): the name '" + k.name + "' is taken");
        const auto n = [&](const char* name, double def, double lo, double hi) { return (float)std::clamp(finite(num(vm, 0, a, 99, kws, name, def)), lo, hi); };
        const auto many = [&](const char* name, std::vector<float> def, size_t most) {
            const Value v = kw(kws, name);
            if (v.isNil()) return def;
            if (v.isNum()) return std::vector<float>{(float)finite(v.n())};
            std::vector<float> r;
            if (v.isObj() && (v.o()->type == vx::OT::List)) for (const Value& q : ((ObjList*)v.o())->v) if (r.size() < most) r.push_back((float)finite(vm.numArg(q, name)));
            if (r.empty()) vm.error(std::string("particle_effect(): ") + name + " is a number or several: (a, b)");
            return r;
        };
        const auto pair = [&](const char* name, float (&to)[2], float lo, float hi) { const auto r = many(name, {to[0], to[1]}, 2); to[0] = std::clamp(r[0], lo, hi); to[1] = std::clamp(r.back(), lo, hi); };
        const auto three = [&](const char* name, V3 def) { const auto r = many(name, {def.x, def.y, def.z}, 3); return r.size() == 3 ? V3(r[0], r[1], r[2]) : V3(r[0], r[0], r[0]); };
        const auto yes = [&](const char* name) { return vm.truthy(kw(kws, name)); };
        k.rate = n("rate", 50, 0, 200000); k.count = (int)n("count", 0, 0, 200000);
        pair("life", k.life, 0.02f, 60); pair("speed", k.speed, -500, 500); pair("spin", k.spin, -100, 100);
        k.extent = three("extent", k.extent); k.way = three("way", k.way); k.wind = three("wind", k.wind);
        if (const Value v = kw(kws, "shape"); !v.isNil()) {
            static const char* const forms[] = {"point", "sphere", "box", "disc", "ring", "cone"};
            const std::string s = vm.toStr(v);
            k.shape = -1;
            for (int i = 0; i < 6; i++) if (s == forms[i]) k.shape = i;
            if (k.shape < 0) vm.error("particle_effect(): shape is point, sphere, box, disc, ring or cone");
        }
        k.spread = n("spread", 0.2, 0, 1); k.gravity = n("gravity", 0, -1000, 1000); k.drag = n("drag", 0, 0, 100);
        k.turbulence = n("turbulence", 0, 0, 1000); k.scale = n("scale", 1, 0.01, 1000); k.swirl = n("swirl", 0, -1000, 1000); k.pull = n("pull", 0, -1000, 1000);
        k.collide = yes("collide"); k.follow = yes("follow"); k.lit = yes("lit"); k.add = yes("add");
        k.bounce = n("bounce", 0.3, 0, 1); k.grip = n("grip", 0.3, 0, 1);
        k.size = many("size", k.size, 16);
        for (float& s : k.size) s = std::clamp(s, 0.0f, 1000.0f);
        if (const Value v = kw(kws, "color"); !v.isNil()) {
            k.color.clear();
            const bool list = v.isObj() && v.o()->type == vx::OT::List && !((ObjList*)v.o())->v.empty() && !((ObjList*)v.o())->v[0].isNum();
            if (list) { for (const Value& q : ((ObjList*)v.o())->v) if (k.color.size() < 16) k.color.push_back(parseColor(vm, q)); } else k.color.push_back(parseColor(vm, v));
        }
        k.stretch = n("stretch", 0, 0, 10); k.glow = n("glow", 0, 0, 1000); k.light = n("light", 0, 0, 100);
        if (const Value v = kw(kws, "picture"); !v.isNil()) { k.picture = vm.toStr(v); k.tex = textureIndex(k.picture, true); }
        k.columns = (int)n("columns", 1, 1, 64); k.rows = (int)n("rows", 1, 1, 64);
        k.most = (int)n("most", 20000, 1, 200000);
        for (ParticleKind& q : particleKinds) if (q.name == k.name) { q = k; return Value::nil(); }
        if (particleKinds.size() >= 1000) vm.error("particle_effect(): at most 1000 effects");
        particleKinds.push_back(k);
        return Value::nil();
    });
    // burst("explosion", x, y, z, size=1, amount=1, speed=1, seconds=0.3, color=None): smoke, fire, dust or sparks at a place, once
    vmp->defineNative("burst", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const std::string name = vm.toStr(argOrKw(argc, a, 0, k, "effect"));
        Burst b;
        b.kind = effectIndex(name);
        if (b.kind < 0) { std::string all; for (const std::string& n : effects::names()) all += (all.empty() ? "" : ", ") + n; for (const ParticleKind& q : particleKinds) all += ", " + q.name; vm.error("burst(): there is no effect '" + name + "' (" + all + ")"); }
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
