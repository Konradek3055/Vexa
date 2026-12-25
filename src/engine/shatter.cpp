#include "shatter.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <unordered_map>

#include "../core/parallel.h"
#include "bind.h"

namespace vxe {

// ---------------------------------------------------------------------------------------------- geometry

namespace {
struct D3 { double x, y, z; };
double operator*(D3 a, D3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
D3 cross(D3 a, D3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

/** While it is cut a body knows which corners its triangles share, so that every cut closes exactly. */
struct Work {
    struct Look { float n[3], uv[2]; };
    struct Tri { int v[3]; Look look[3]; int part; };
    std::vector<D3> at;
    std::vector<Tri> tris;
};

Work::Look between(const Work::Look& a, const Work::Look& b, double t) {
    Work::Look r;
    for (int i = 0; i < 3; i++) r.n[i] = (float)(a.n[i] + (b.n[i] - a.n[i]) * t);
    for (int i = 0; i < 2; i++) r.uv[i] = (float)(a.uv[i] + (b.uv[i] - a.uv[i]) * t);
    // the length of a normal carries the colour of its corner, see cornerColor(): it is that of the nearer one
    const float* n = t < 0.5 ? a.n : b.n;
    const float want = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), is = std::sqrt(r.n[0] * r.n[0] + r.n[1] * r.n[1] + r.n[2] * r.n[2]);
    if (is > 1e-6f) for (float& q : r.n) q *= want / is;
    return r;
}

/** Fills the closed loops of a plane with triangles. The edges run against the clock, seen from outside. */
void close(const std::set<std::pair<int, int>>& cuts, D3 n, int part, Work& out) {
    D3 u = cross(std::fabs(n.y) < 0.9 ? D3{0, 1, 0} : D3{1, 0, 0}, n);
    const double l = std::sqrt(u * u);
    u = {u.x / l, u.y / l, u.z / l};
    const D3 v = cross(n, u);
    std::multimap<int, int> next(cuts.begin(), cuts.end());
    const auto X = [&](int i) { return out.at[(size_t)i] * u; };
    const auto Y = [&](int i) { return out.at[(size_t)i] * v; };
    const auto turn = [&](int a, int b, int c) { return (X(b) - X(a)) * (Y(c) - Y(a)) - (Y(b) - Y(a)) * (X(c) - X(a)); };
    const auto put = [&](int a, int b, int c) {
        Work::Tri t{{a, b, c}, {}, part};
        for (int i = 0; i < 3; i++) t.look[i] = {{(float)n.x, (float)n.y, (float)n.z}, {(float)X(t.v[i]) + 0.5f, 0.5f - (float)Y(t.v[i])}};
        out.tris.push_back(t);
    };
    while (!next.empty()) {
        std::vector<int> loop{next.begin()->first};
        int at = next.begin()->second;
        next.erase(next.begin());
        while (at != loop[0]) {
            const auto i = next.find(at);
            if (i == next.end()) { loop.clear(); break; }                     // the body has a hole here: nothing to close
            loop.push_back(at);
            at = i->second;
            next.erase(i);
        }
        // cut off one ear after another
        while (loop.size() > 3) {
            const size_t k = loop.size();
            size_t ear = k, flat = 0;
            double least = 1e300;
            for (size_t i = 0; i < k; i++) {
                const int a = loop[(i + k - 1) % k], b = loop[i], c = loop[(i + 1) % k];
                const double t = turn(a, b, c);
                if (std::fabs(t) < least) { least = std::fabs(t); flat = i; }
                if (t <= 0) continue;
                bool free = true;
                for (int q : loop) if (q != a && q != b && q != c && turn(a, b, q) >= 0 && turn(b, c, q) >= 0 && turn(c, a, q) >= 0) { free = false; break; }
                if (free) { ear = i; break; }
            }
            if (ear == k) ear = flat;                                         // the flattest corner: it changes the least
            put(loop[(ear + k - 1) % k], loop[ear], loop[(ear + 1) % k]);
            loop.erase(loop.begin() + (long)ear);
        }
        if (loop.size() == 3) put(loop[0], loop[1], loop[2]);
    }
}

/** What of the body lies behind the plane n·p = d. */
void cut(Work& body, D3 n, double d, double small_, int inner) {
    std::vector<double> h(body.at.size());
    bool any = false;
    for (size_t i = 0; i < h.size(); i++) { h[i] = body.at[i] * n - d; if (std::fabs(h[i]) < small_) h[i] = 0; }
    for (const Work::Tri& t : body.tris) for (int v : t.v) any |= h[(size_t)v] > 0;
    if (!any) return;
    std::vector<Work::Tri> old;
    old.swap(body.tris);
    std::unordered_map<uint64_t, int> made;                                  // the corner on an edge that is cut
    const auto corner = [&](int a, int b) {
        if (a > b) std::swap(a, b);
        const auto [i, fresh] = made.try_emplace((uint64_t)a << 32 | (uint32_t)b, (int)body.at.size());
        if (fresh) {
            const D3 p = body.at[(size_t)a], q = body.at[(size_t)b];
            const double t = h[(size_t)a] / (h[(size_t)a] - h[(size_t)b]);
            body.at.push_back({p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.z + (q.z - p.z) * t});
        }
        return i->second;
    };
    std::set<std::pair<int, int>> cuts;
    const auto edge = [&](int a, int b) { if (a != b && !cuts.erase({b, a})) cuts.insert({a, b}); };        // there and back again is nothing
    for (const Work::Tri& t : old) {
        const double g[3] = {h[(size_t)t.v[0]], h[(size_t)t.v[1]], h[(size_t)t.v[2]]};
        if (g[0] >= 0 && g[1] >= 0 && g[2] >= 0) continue;                    // beyond, or in the plane: that face is made anew
        if (g[0] <= 0 && g[1] <= 0 && g[2] <= 0) {
            for (int k = 0; k < 3; k++) if (g[k] == 0 && g[(k + 1) % 3] == 0) edge(t.v[(k + 1) % 3], t.v[k]);
            body.tris.push_back(t);
            continue;
        }
        int q[4], m = 0, in = -1, out = -1;
        Work::Look look[4];
        for (int k = 0; k < 3; k++) {
            const int j = (k + 1) % 3, i = (k + 2) % 3;
            if (g[k] <= 0) { look[m] = t.look[k]; q[m++] = t.v[k]; }
            if (g[k] == 0) { if (g[i] < 0 && g[j] > 0) out = t.v[k]; if (g[i] > 0 && g[j] < 0) in = t.v[k]; }
            if ((g[k] < 0 && g[j] > 0) || (g[k] > 0 && g[j] < 0)) {
                const int c = corner(t.v[k], t.v[j]);
                look[m] = between(t.look[k], t.look[j], g[k] / (g[k] - g[j]));
                q[m++] = c;
                (g[k] > 0 ? in : out) = c;
            }
        }
        for (int k = 2; k < m; k++) body.tris.push_back({{q[0], q[k - 1], q[k]}, {look[0], look[k - 1], look[k]}, t.part});
        if (in >= 0 && out >= 0) edge(in, out);
    }
    close(cuts, n, inner, body);
}
}  // namespace

double Chunk::volume() const {
    double v = 0;
    for (size_t i = 0; i + 23 < verts.size(); i += 24) {
        const V3 a(verts[i], verts[i + 1], verts[i + 2]), b(verts[i + 8], verts[i + 9], verts[i + 10]), c(verts[i + 16], verts[i + 17], verts[i + 18]);
        v += (double)a.dot(b.cross(c)) / 6;
    }
    return v;
}
void Chunk::bounds(V3& lo, V3& hi) const {
    lo = V3(1e30f, 1e30f, 1e30f); hi = V3(-1e30f, -1e30f, -1e30f);
    for (size_t i = 0; i + 7 < verts.size(); i += 8) { lo = V3(std::min(lo.x, verts[i]), std::min(lo.y, verts[i + 1]), std::min(lo.z, verts[i + 2])); hi = V3(std::max(hi.x, verts[i]), std::max(hi.y, verts[i + 1]), std::max(hi.z, verts[i + 2])); }
}

std::vector<V3> shatterSeeds(V3 lo, V3 hi, V3 size, int n, uint32_t seed, const V3* hit) {
    std::vector<V3> r;
    uint32_t s = seed * 2654435761u + 12345;
    const auto rnd = [&] { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) / 16777216.0f; };
    const auto far = [&](V3 a, V3 b) { return V3((a.x - b.x) * size.x, (a.y - b.y) * size.y, (a.z - b.z) * size.z).len(); };
    for (int i = 0; i < n; i++) {
        // the best of a few tries: far from the others, so that no piece is a splinter without reason
        V3 best;
        float most = -1;
        for (int t = 0; t < 6; t++) {
            V3 p(lo.x + (hi.x - lo.x) * rnd(), lo.y + (hi.y - lo.y) * rnd(), lo.z + (hi.z - lo.z) * rnd());
            if (hit) { const float k = std::pow(rnd(), 1.5f); p = *hit + (p - *hit) * k; }
            float least = 1e30f;
            for (const V3& q : r) least = std::min(least, far(p, q));
            if (hit) least /= 0.15f + far(p, *hit);
            if (least > most) { most = least; best = p; }
        }
        r.push_back(best);
    }
    return r;
}

std::vector<Chunk> shatter(const Chunk& body, const std::vector<V3>& seeds, V3 size, int inner) {
    std::vector<Chunk> r;
    V3 lo, hi;
    body.bounds(lo, hi);
    const double all = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z}), small_ = all * 1e-9;
    // corners at one place are one corner
    Work whole;
    std::unordered_map<uint64_t, int> number;
    whole.tris.resize(body.triangles());
    const double grid = 1000000 / std::max(1e-12, all);
    for (size_t t = 0; t < whole.tris.size(); t++) {
        whole.tris[t].part = body.part[t];
        for (int k = 0; k < 3; k++) {
            const float* f = &body.verts[(t * 3 + (size_t)k) * 8];
            const uint64_t key = (uint64_t)std::llround((f[0] - lo.x) * grid) << 42 ^ (uint64_t)std::llround((f[1] - lo.y) * grid) << 21 ^ (uint64_t)std::llround((f[2] - lo.z) * grid);
            const auto [i, fresh] = number.try_emplace(key, (int)whole.at.size());
            if (fresh) whole.at.push_back({f[0], f[1], f[2]});
            whole.tris[t].v[k] = i->second;
            whole.tris[t].look[k] = {{f[3], f[4], f[5]}, {f[6], f[7]}};
        }
    }
    std::erase_if(whole.tris, [](const Work::Tri& t) { return t.v[0] == t.v[1] || t.v[1] == t.v[2] || t.v[2] == t.v[0]; });
    const D3 w{(double)size.x * size.x, (double)size.y * size.y, (double)size.z * size.z};
    r.resize(seeds.size());
    parallelFor(seeds.size(), [&](size_t i) {
        Work c = whole;
        // the nearest neighbours first: they take most of it away
        std::vector<std::pair<double, size_t>> near;
        for (size_t j = 0; j < seeds.size(); j++) if (j != i) { const V3 q = seeds[i] - seeds[j]; near.push_back({q.x * q.x * w.x + q.y * q.y * w.y + q.z * q.z * w.z, j}); }
        std::sort(near.begin(), near.end());
        for (const auto& [f, j] : near) {
            if (c.tris.empty()) return;
            const D3 n{((double)seeds[j].x - seeds[i].x) * w.x, ((double)seeds[j].y - seeds[i].y) * w.y, ((double)seeds[j].z - seeds[i].z) * w.z}, m{((double)seeds[j].x + seeds[i].x) / 2, ((double)seeds[j].y + seeds[i].y) / 2, ((double)seeds[j].z + seeds[i].z) / 2};
            const double l = std::sqrt(n * n);
            if (l < 1e-20) { if (j < i) return; continue; }
            cut(c, {n.x / l, n.y / l, n.z / l}, n * m / l, small_, inner);
        }
        for (const Work::Tri& t : c.tris) {
            for (int k = 0; k < 3; k++) { const D3 p = c.at[(size_t)t.v[k]]; const Work::Look& q = t.look[k]; const float f[8] = {(float)p.x, (float)p.y, (float)p.z, q.n[0], q.n[1], q.n[2], q.uv[0], q.uv[1]}; r[i].verts.insert(r[i].verts.end(), f, f + 8); }
            r[i].part.push_back(t.part);
        }
    });
    std::erase_if(r, [](const Chunk& c) { return c.part.empty(); });
    return r;
}

// ---------------------------------------------------------------------------------------------- the engine

/** The models of the pieces of what an object looks like; made once for equal objects. */
const std::vector<Engine::Piece>& Engine::piecesOf(Entity& e, int n, int variant, const V3* hit) {
    static const std::vector<Piece> none;
    const ModelAsset* a = model(e.model);
    if (!a && (e.mesh == MESH_WATER || e.mesh == MESH_DECAL || e.mesh < 0)) return none;
    if (lands.count(e.model)) return none;
    char key[200];
    const auto share = [&](float s) { return std::lround(std::log2(std::max(1e-3f, std::fabs(s)) / std::max({1e-3f, std::fabs(e.scale.x), std::fabs(e.scale.y), std::fabs(e.scale.z)})) * 2); };
    V3 lo = e.lmin, hi = e.lmax, at;
    int cell[3] = {-1, -1, -1};
    if (hit) for (int k = 0; k < 3; k++) {
        const float l = k == 0 ? lo.x : k == 1 ? lo.y : lo.z, h = k == 0 ? hi.x : k == 1 ? hi.y : hi.z, p = k == 0 ? hit->x : k == 1 ? hit->y : hit->z;
        cell[k] = std::clamp((int)((p - l) / std::max(1e-6f, h - l) * 6), 0, 5);
        (k == 0 ? at.x : k == 1 ? at.y : at.z) = l + (h - l) * ((float)cell[k] + 0.5f) / 6;
    }
    snprintf(key, sizeof key, "%d %d %ld %ld %ld %d %d %d %d %d %.3g %.3g %.3g", a ? e.model : -1, a ? 0 : e.mesh, share(e.scale.x), share(e.scale.y), share(e.scale.z), n, variant, cell[0], cell[1], cell[2], a ? 0.0 : (double)e.mat.rough, a ? 0.0 : (double)e.mat.metal, a ? 0.0 : (double)e.uvScale);
    if (const auto was = broken.find(key); was != broken.end()) return was->second;
    if (shards > 4000) { if (!hit && !variant) return none; return piecesOf(e, n, 0, nullptr); }
    // everything the object is made of, in its own space
    Chunk body;
    std::vector<int> mats;
    const auto add = [&](const MeshData& m, const M4& t, int mat) {
        size_t k = 0;
        while (k < mats.size() && mats[k] != mat) k++;
        if (k == mats.size()) mats.push_back(mat);
        for (size_t i = 0; i + 2 < m.idx.size(); i += 3) {
            for (int c = 0; c < 3; c++) {
                const float* v = &m.verts[(size_t)m.idx[i + (size_t)c] * 8];
                const V3 p = t.point(V3(v[0], v[1], v[2])), q(v[3], v[4], v[5]), d = t.dir(q).norm() * q.len();
                const float f[8] = {p.x, p.y, p.z, d.x, d.y, d.z, v[6], v[7]};
                body.verts.insert(body.verts.end(), f, f + 8);
            }
            body.part.push_back((int)k);
        }
    };
    if (a) {
        std::vector<M4> world(a->nodes.size());
        for (size_t i = 0; i < a->nodes.size(); i++) {
            const ModelNode& q = a->nodes[i];
            world[i] = trs(q.t, q.r, q.s);
            if (q.parent >= 0 && (size_t)q.parent < i) world[i] = world[(size_t)q.parent] * world[i];
            if (q.group >= 0 && q.group < (int)a->groups.size()) for (const ModelPrim& p : a->groups[(size_t)q.group]) if (p.mesh >= 0) add(meshList[(size_t)p.mesh], world[i], p.mat);
        }
    } else {
        Material m = e.mat;
        e.uvOf(m);
        if (m.uvScale[1] == 0) { const float k = m.uvScale[0]; m.uvScale[0] = std::max(0.01f, k * std::max(e.scale.x, e.scale.z)); m.uvScale[1] = std::max(0.01f, k * e.scale.y); }        // pieces have no sides to measure
        m.base = Color{1, 1, 1, 1};
        matList.push_back(m);
        add(meshList[(size_t)e.mesh], M4::identity(), (int)matList.size() - 1);
    }
    std::vector<Piece>& r = broken[key];
    if (body.part.empty() || body.triangles() > 60000) return r;
    body.bounds(lo, hi);
    const std::vector<Chunk> parts = vxe::shatter(body, shatterSeeds(lo, hi, e.scale, n, (uint32_t)variant + 1, hit ? &at : nullptr), e.scale, 0);
    double sum = 0;
    for (const Chunk& c : parts) sum += std::fabs(c.volume());
    for (const Chunk& c : parts) {
        V3 l, h;
        c.bounds(l, h);
        if (std::max({h.x - l.x, h.y - l.y, h.z - l.z}) < 1e-4f) continue;
        Piece p;
        p.at = (l + h) * 0.5f;
        p.share = sum > 1e-12 ? (float)(std::fabs(c.volume()) / sum) : 1.0f / (float)parts.size();
        ModelAsset s;
        s.name = p.name = std::string("piece ") + std::to_string(++shards) + ".glb";
        s.nodes.emplace_back();
        s.nodes[0].name = "piece";
        s.nodes[0].group = 0;
        s.groups.emplace_back();
        for (size_t k = 0; k < mats.size(); k++) {
            MeshData d;
            auto& v = d.verts.own();
            auto& i = d.idx.own();
            for (size_t t = 0; t < c.triangles(); t++) if (c.part[t] == (int)k) for (int q = 0; q < 3; q++) {
                const float* f = &c.verts[(t * 3 + (size_t)q) * 8];
                i.push_back((uint32_t)(v.size() / 8));
                v.insert(v.end(), {f[0] - p.at.x, f[1] - p.at.y, f[2] - p.at.z, f[3], f[4], f[5], f[6], f[7]});
            }
            if (i.empty()) continue;
            d.bmin = l - p.at; d.bmax = h - p.at;
            meshList.push_back(std::move(d));
            s.groups[0].push_back({(int)meshList.size() - 1, mats[k]});
        }
        s.bmin = l - p.at; s.bmax = h - p.at;
        models.push_back(std::move(s));
        modelByName[p.name] = (int)models.size() - 1;
        r.push_back(p);
    }
    return r;
}

void Engine::bindShatter() {
    VM& vm = *vmp;
    // e.shatter(pieces=12, at=None, force=3, life=0) → list of the pieces; e is gone
    entityClass->methods[vm.str("shatter")] = Value::obj(vm.alloc<vx::ObjNative>("shatter", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        Entity* e = ent(vm, a[0]);
        const int n = (int)std::clamp(finite(num(vm, argc, a, 1, k, "pieces", 12)), 2.0, 64.0);
        const Value hitAt = argOrKw(argc, a, 2, k, "at");
        const double force = finite(num(vm, argc, a, 3, k, "force", 3)), life = finite(num(vm, argc, a, 4, k, "life", 0));
        sync();
        const M4 turned = whereIs(*e);
        const M4 w = turned * M4::scale(e->scale);
        V3 hit, local;
        if (!hitAt.isNil()) {
            hit = point(vm, hitAt, "shatter");
            const V3 q = hit - V3(w.m[12], w.m[13], w.m[14]);
            const V3 cx(w.m[0], w.m[1], w.m[2]), cy(w.m[4], w.m[5], w.m[6]), cz(w.m[8], w.m[9], w.m[10]);
            local = V3(q.dot(cx) / std::max(1e-9f, cx.dot(cx)), q.dot(cy) / std::max(1e-9f, cy.dot(cy)), q.dot(cz) / std::max(1e-9f, cz.dot(cz)));
        }
        const std::vector<Piece> parts = piecesOf(*e, n, (int)(e->order % 3), hitAt.isNil() ? nullptr : &local);
        ObjList* l = vm.list();
        vm.roots.push_back(Value::obj(l));
        const Value* spawn = vm.module("engine")->look(vm.strv("spawn"));
        const V3 middle = hitAt.isNil() ? w.point((e->lmin + e->lmax) * 0.5f) : hit;
        const V3 vel = e->vel;
        const double mass = fieldNum(vm, e->inst, "mass", 1);
        // what the object looks like and how it feels goes on to its pieces
        static const char* const LIKE[] = {"color", "texture", "normal_map", "height_map", "surface_map", "uv_size", "emissive", "bounce", "friction", "pattern", "pattern_color", "pattern_scale", "coat", "light_through", "velvet", "glass", "bend", "shadow", "tag", "gravity", "relief"};
        for (const Piece& p : parts) {
            if (!spawn || ents.size() >= 20000) break;
            const V3 at = w.point(p.at);
            Value args[4] = {vm.strv(p.name), Value::num(at.x), Value::num(at.y), Value::num(at.z)};
            const Value made = vm.callValue(*spawn, 4, args);
            l->v.push_back(made);
            auto& f = ((ObjInst*)made.o())->fields;
            for (const char* q : LIKE) if (const auto i = e->inst->fields.find(vm.str(q)); i != e->inst->fields.end()) f[vm.str(q)] = i->second;
            const V3 turn = !e->parent ? e->rot : V3(std::asin(std::clamp(-turned.m[9], -1.0f, 1.0f)), std::atan2(turned.m[8], turned.m[10]), std::atan2(turned.m[1], turned.m[5])) * 57.29578f;
            const V3 away = at - middle;
            const float far = away.len();
            const V3 v = vel + (far > 1e-4f ? away * ((float)force / far) : V3(0, (float)force, 0));
            const std::pair<const char*, double> nums[] = {{"rx", turn.x}, {"ry", turn.y}, {"rz", turn.z}, {"sx", e->scale.x}, {"sy", e->scale.y}, {"sz", e->scale.z}, {"vx", v.x}, {"vy", v.y}, {"vz", v.z}, {"mass", std::max(0.01, mass * p.share)},
                                                           {"spin_x", v.z * 0.4}, {"spin_z", -v.x * 0.4}};
            for (const auto& [q, x] : nums) f[vm.str(q)] = Value::num(x);
            f[vm.str("body")] = vm.strv("dynamic");
            f[vm.str("collider")] = vm.strv("hull");
            if (life > 0) mortal.push_back({ents.back()->order, time + life});
        }
        vm.roots.pop_back();
        if (!l->v.empty()) e->dead = true;
        return Value::obj(l);
    }));
}

void Engine::buryPieces() {
    if (mortal.empty()) return;
    std::set<unsigned long long> gone;
    std::erase_if(mortal, [&](const auto& m) { if (m.second > time) return false; gone.insert((unsigned long long)m.first); return true; });
    if (!gone.empty()) for (auto& e : ents) if (gone.count((unsigned long long)e->order)) e->dead = true;
}

}  // namespace vxe
