#include "shape.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace vxe::convert {

static V3 faceNormal(const Shape& s, size_t f) {
    V3 n;
    const uint32_t a = s.start[f], b = s.start[f + 1];
    for (uint32_t c = a; c < b; c++) { const V3 p = s.pos[s.vert[c]], q = s.pos[s.vert[c + 1 < b ? c + 1 : a]]; n += V3((p.y - q.y) * (p.z + q.z), (p.z - q.z) * (p.x + q.x), (p.x - q.x) * (p.y + q.y)); }
    return n.norm();
}

static uint64_t key(uint32_t a, uint32_t b) { return a < b ? (uint64_t)a << 32 | b : (uint64_t)b << 32 | a; }

std::vector<V3> Shape::normals() const {
    const size_t nl = vert.size(), nf = faces();
    std::vector<V3> face(nf), sum(nl), out(nl);
    std::vector<uint32_t> owner(nl), with(nl);
    for (size_t f = 0; f < nf; f++) { face[f] = faceNormal(*this, f); for (uint32_t c = start[f]; c < start[f + 1]; c++) owner[c] = (uint32_t)f; }
    for (size_t i = 0; i < nl; i++) with[i] = (uint32_t)i;
    const auto root = [&](uint32_t i) { while (with[i] != i) i = with[i] = with[with[i]]; return i; };
    const auto next = [&](uint32_t c) { const uint32_t f = owner[c]; return c + 1 < start[f + 1] ? c + 1 : start[f]; };
    std::unordered_map<uint64_t, uint32_t> seen;
    seen.reserve(nl);
    for (uint32_t c = 0; c < nl; c++) {
        const uint32_t a = vert[c], b = vert[next(c)];
        const auto [i, fresh] = seen.emplace(key(a, b), c);
        if (fresh) continue;
        const uint32_t o = i->second, fa = owner[c], fb = owner[o];
        if (!smooth[fa] || !smooth[fb] || (limit > -1.5f && face[fa].dot(face[fb]) < limit) || (!sharp.empty() && sharp.count(edge(a, b)))) continue;
        const uint32_t c1 = next(c), o1 = next(o);
        for (const auto& [x, y] : {std::pair{c, o}, {c, o1}, {c1, o}, {c1, o1}}) if (vert[x] == vert[y]) with[root(x)] = root(y);
    }
    for (size_t f = 0; f < nf; f++) for (uint32_t c = start[f]; c < start[f + 1]; c++) {
        const V3 p = pos[vert[c]], a = (pos[vert[next(c)]] - p).norm(), b = (pos[vert[c > start[f] ? c - 1 : start[f + 1] - 1]] - p).norm();
        sum[root(c)] += face[f] * std::acos(std::clamp(a.dot(b), -1.0f, 1.0f));
    }
    for (uint32_t c = 0; c < nl; c++) { const V3 n = sum[root(c)].norm(); out[c] = n.len() > 0.5f ? n : face[owner[c]]; }
    return out;
}

/** Vertices take the numbers in `to`; what is not used any more goes, and faces that lost their corners. */
static void renumber(Shape& s, const std::vector<uint32_t>& to) {
    std::vector<uint32_t> fresh(s.pos.size(), UINT32_MAX);
    Shape o;
    o.limit = s.limit;
    const bool uv = !s.uv.empty(), w = !s.weights.empty();
    const auto number = [&](uint32_t v) {
        v = to[v];
        if (fresh[v] == UINT32_MAX) { fresh[v] = (uint32_t)o.pos.size(); o.pos.push_back(s.pos[v]); if (w) o.weights.push_back(s.weights[v]); }
        return fresh[v];
    };
    for (size_t f = 0; f < s.faces(); f++) {
        const size_t from = o.vert.size();
        for (uint32_t c = s.start[f]; c < s.start[f + 1]; c++) {
            const uint32_t v = number(s.vert[c]);
            if (o.vert.size() > from && o.vert.back() == v) continue;
            o.vert.push_back(v);
            if (uv) { o.uv.push_back(s.uv[c * 2]); o.uv.push_back(s.uv[c * 2 + 1]); }
        }
        while (o.vert.size() > from + 1 && o.vert.back() == o.vert[from]) { o.vert.pop_back(); if (uv) o.uv.resize(o.uv.size() - 2); }
        if (o.vert.size() < from + 3) { o.vert.resize(from); if (uv) o.uv.resize(from * 2); continue; }
        o.start.push_back((uint32_t)o.vert.size());
        o.material.push_back(s.material[f]);
        o.smooth.push_back(s.smooth[f]);
    }
    const auto edges = [&](const auto& in, auto& out) { for (const auto& [e, v] : in) { const uint32_t a = fresh[to[e.first]], b = fresh[to[e.second]]; if (a != b && a != UINT32_MAX && b != UINT32_MAX) { auto& x = out[Shape::edge(a, b)]; x = std::max(x, v); } } };
    edges(s.crease, o.crease);
    edges(s.sharp, o.sharp);
    s = std::move(o);
}

void Shape::mirror(const M4& m, float merge, bool flipU, bool flipV, const std::vector<int>& other) {
    const uint32_t nv = (uint32_t)pos.size(), nf = (uint32_t)faces();
    std::vector<uint32_t> to(nv * 2);
    for (uint32_t i = 0; i < nv; i++) {
        const V3 q = m.point(pos[i]);
        pos.push_back(q);
        to[i] = i; to[nv + i] = nv + i;
        if (merge > 0 && (q - pos[i]).len() <= merge) { pos[i] = (pos[i] + q) * 0.5f; to[nv + i] = i; }
        if (!weights.empty()) {
            auto w = weights[i];
            for (auto& [g, x] : w) if (g >= 0 && g < (int)other.size()) g = other[(size_t)g];
            if (to[nv + i] == i) { std::map<int, float> both; for (const auto& [g, x] : weights[i]) both[g] += x / 2; for (const auto& [g, x] : w) both[g] += x / 2; weights[i].assign(both.begin(), both.end()); }
            weights.push_back(std::move(w));
        }
    }
    for (uint32_t f = 0; f < nf; f++) {
        bool flat = true;                                       // a face that lies in the mirror has no image
        for (uint32_t c = start[f]; c < start[f + 1]; c++) flat &= to[nv + vert[c]] == vert[c];
        if (flat && merge > 0) continue;
        for (uint32_t c = start[f + 1]; c-- > start[f];) {
            vert.push_back(nv + vert[c]);
            if (!uv.empty()) { const float u = uv[c * 2], v = uv[c * 2 + 1]; uv.push_back(flipU ? 1 - u : u); uv.push_back(flipV ? 1 - v : v); }
        }
        start.push_back((uint32_t)vert.size());
        material.push_back(material[f]);
        smooth.push_back(smooth[f]);
    }
    for (const auto& [e, v] : std::map(crease)) crease[edge(e.first + nv, e.second + nv)] = v;
    for (const auto& [e, v] : std::map(sharp)) sharp[edge(e.first + nv, e.second + nv)] = v;
    renumber(*this, to);
}

void Shape::slice(V3 n, float d) {
    std::vector<float> side(pos.size());
    float big = 0;
    for (const V3& p : pos) big = std::max(big, p.len());
    for (size_t i = 0; i < pos.size(); i++) { side[i] = n.dot(pos[i]) - d; if (std::fabs(side[i]) < 1e-5f * std::max(1.0f, big)) side[i] = 0; }
    std::unordered_map<uint64_t, uint32_t> cuts;
    const bool uvs = !uv.empty(), w = !weights.empty();
    Shape o;
    o.limit = limit; o.crease = crease; o.sharp = sharp;
    for (size_t f = 0; f < faces(); f++) {
        const size_t from = o.vert.size();
        const uint32_t a = start[f], b = start[f + 1];
        for (uint32_t c = a; c < b; c++) {
            const uint32_t e = c + 1 < b ? c + 1 : a, p = vert[c], q = vert[e];
            if (side[p] >= 0) { o.vert.push_back(p); if (uvs) { o.uv.push_back(uv[c * 2]); o.uv.push_back(uv[c * 2 + 1]); } }
            if (side[p] * side[q] < 0) {
                const uint32_t lo = std::min(p, q), hi = std::max(p, q);
                const float t = side[lo] / (side[lo] - side[hi]), k = side[p] / (side[p] - side[q]);
                const auto [i, fresh] = cuts.emplace(key(p, q), (uint32_t)pos.size());
                if (fresh) { pos.push_back(pos[lo] + (pos[hi] - pos[lo]) * t); side.push_back(0); if (w) weights.push_back(weights[t < 0.5f ? lo : hi]); }
                o.vert.push_back(i->second);
                if (uvs) for (int j = 0; j < 2; j++) o.uv.push_back(uv[c * 2 + (uint32_t)j] + (uv[e * 2 + (uint32_t)j] - uv[c * 2 + (uint32_t)j]) * k);
            }
        }
        if (o.vert.size() < from + 3) { o.vert.resize(from); if (uvs) o.uv.resize(from * 2); continue; }
        o.start.push_back((uint32_t)o.vert.size());
        o.material.push_back(material[f]); o.smooth.push_back(smooth[f]);
    }
    o.pos = std::move(pos); o.weights = std::move(weights);
    *this = std::move(o);
    std::vector<uint32_t> same(this->pos.size());
    for (size_t i = 0; i < same.size(); i++) same[i] = (uint32_t)i;
    renumber(*this, same);
}

void Shape::copies(const std::vector<M4>& at, float merge) {
    const Shape one = *this;
    *this = Shape{};
    limit = one.limit;
    for (const M4& m : at) {
        const uint32_t base = (uint32_t)pos.size(), c0 = (uint32_t)vert.size();
        const V3 x(m.m[0], m.m[1], m.m[2]), y(m.m[4], m.m[5], m.m[6]), z(m.m[8], m.m[9], m.m[10]);
        const bool turned = x.cross(y).dot(z) < 0;
        for (const V3& p : one.pos) pos.push_back(m.point(p));
        weights.insert(weights.end(), one.weights.begin(), one.weights.end());
        for (size_t f = 0; f < one.faces(); f++) {
            const uint32_t a = one.start[f], b = one.start[f + 1];
            for (uint32_t i = a; i < b; i++) { const uint32_t c = turned ? b - 1 - (i - a) : i; vert.push_back(base + one.vert[c]); if (!one.uv.empty()) { uv.push_back(one.uv[c * 2]); uv.push_back(one.uv[c * 2 + 1]); } }
            start.push_back(c0 + b);
            material.push_back(one.material[f]); smooth.push_back(one.smooth[f]);
        }
        for (const auto& [e, v] : one.crease) crease[edge(e.first + base, e.second + base)] = v;
        for (const auto& [e, v] : one.sharp) sharp[edge(e.first + base, e.second + base)] = v;
    }
    if (merge > 0) join(merge);
}

void Shape::join(float distance) {
    if (distance <= 0) return;
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
    std::vector<uint32_t> to(pos.size());
    const auto cell = [&](int64_t x, int64_t y, int64_t z) { return (uint64_t)x * 73856093u ^ (uint64_t)y * 19349663u ^ (uint64_t)z * 83492791u; };
    for (uint32_t i = 0; i < pos.size(); i++) {
        const V3 p = pos[i];
        const int64_t x = (int64_t)std::floor(p.x / distance), y = (int64_t)std::floor(p.y / distance), z = (int64_t)std::floor(p.z / distance);
        to[i] = i;
        for (int k = 0; k < 27 && to[i] == i; k++) if (const auto g = grid.find(cell(x + k % 3 - 1, y + k / 3 % 3 - 1, z + k / 9 - 1)); g != grid.end()) for (uint32_t o : g->second) if ((pos[o] - p).len() <= distance) { to[i] = o; break; }
        if (to[i] == i) grid[cell(x, y, z)].push_back(i);
    }
    renumber(*this, to);
}

void Shape::subdivide(int levels, bool simple, bool limitSurface, bool corners) {
    if (levels < 1) return;
    // a crease lasts for some rounds: its strength loses one with each
    for (auto& [e, c] : crease) c = c > 0.999f ? 1e6f : c * c * 10;
    hold.clear();
    if (!crease.empty()) {                                      // the corner of a single face stays as long as both of its edges do
        std::vector<int> n(pos.size(), 0);
        for (uint32_t v : vert) n[v]++;
        for (size_t f = 0; f < faces(); f++) for (uint32_t c = start[f]; c < start[f + 1]; c++) {
            if (n[vert[c]] != 1) continue;
            const auto a = crease.find(edge(vert[c], vert[c + 1 < start[f + 1] ? c + 1 : start[f]])), b = crease.find(edge(vert[c], vert[c > start[f] ? c - 1 : start[f + 1] - 1]));
            if (a != crease.end() && b != crease.end() && std::min(a->second, b->second) > 0) hold[vert[c]] = std::min(a->second, b->second);
        }
    }
    for (int round = 0; round < levels; round++) if (!refine(simple, corners)) break;
    if (limitSurface && !simple) {                              // where the points would come to lie after rounds without end
        const uint32_t n = (uint32_t)pos.size();
        float last = 0;
        for (const auto& [e, c] : crease) if (c < 3) last = std::max(last, c); else if (c < 1e5f) last = std::max(last, 3.0f);
        if (last > 0 && vert.size() < 60000) {
            Shape t;
            t.pos = pos; t.start = start; t.vert = vert; t.crease = crease; t.hold = hold;
            t.material.assign(faces(), 0); t.smooth.assign(faces(), 1);
            for (int k = 0; k < (int)std::ceil(last) && t.vert.size() < 1000000; k++) t.refine(false, corners);
            t.settle(corners);
            std::copy(t.pos.begin(), t.pos.begin() + n, pos.begin());
        } else settle(corners);
    }
    crease.clear(); hold.clear();
}

/** Every point goes to its place on the smooth surface. Faces have four corners here. */
void Shape::settle(bool corners) {
    std::vector<V3> near(pos.size()), across(pos.size()), along(pos.size());
    std::vector<int> n(pos.size(), 0), hard(pos.size(), 0), faces_(pos.size(), 0);
    std::unordered_map<uint64_t, int> used;
    for (size_t f = 0; f < faces(); f++) for (uint32_t c = start[f]; c < start[f + 1]; c++) {
        const uint32_t k = c - start[f], size = start[f + 1] - start[f], a = vert[c];
        faces_[a]++;
        across[a] += pos[vert[start[f] + (k + 2) % size]];
        used[key(a, vert[start[f] + (k + 1) % size])]++;
    }
    for (const auto& [k, count] : used) {
        const uint32_t a = (uint32_t)(k >> 32), b = (uint32_t)k;
        const auto c = crease.find(edge(a, b));
        const bool sharpEdge = count != 2 || (c != crease.end() && c->second >= 1);
        for (const auto& [v, w] : {std::pair{a, b}, std::pair{b, a}}) { near[v] += pos[w]; n[v]++; if (sharpEdge) { along[v] += pos[w]; hard[v]++; } }
    }
    std::vector<V3> to = pos;
    for (size_t v = 0; v < pos.size(); v++) {
        const float k = (float)n[v];
        if (!n[v] || hard[v] > 2 || (corners && faces_[v] == 1) || hold.count((uint32_t)v)) continue;
        if (hard[v] == 2) to[v] = (pos[v] * 4 + along[v]) * (1 / 6.0f);
        else if (faces_[v] == n[v]) to[v] = (pos[v] * (k * k) + near[v] * 4 + across[v]) * (1 / (k * (k + 5)));
    }
    pos = std::move(to);
}

bool Shape::refine(bool simple, bool corners) {
    {
        const uint32_t nv = (uint32_t)pos.size(), nf = (uint32_t)faces(), nl = (uint32_t)vert.size();
        if ((size_t)nl * 4 > 4000000) return false;             // enough
        struct Edge { uint32_t a, b, f[2]; int faces; float crease; };
        std::vector<Edge> edges;
        std::unordered_map<uint64_t, uint32_t> at;
        std::vector<uint32_t> of(nl);
        for (uint32_t f = 0; f < nf; f++) for (uint32_t c = start[f]; c < start[f + 1]; c++) {
            const uint32_t a = vert[c], b = vert[c + 1 < start[f + 1] ? c + 1 : start[f]];
            const auto [i, fresh] = at.emplace(key(a, b), (uint32_t)edges.size());
            if (fresh) { float s = 0; if (!crease.empty()) if (const auto k = crease.find(edge(a, b)); k != crease.end()) s = k->second; edges.push_back({a, b, {f, f}, 1, s}); }
            else { Edge& e = edges[i->second]; if (e.faces < 2) e.f[1] = f; e.faces++; }
            of[c] = i->second;
        }
        std::vector<V3> middle(nf), half(edges.size()), moved(nv), sumF(nv), sumE(nv), sumS(nv);
        std::vector<int> count(nv, 0), hard(nv, 0);
        std::vector<float> hardest(nv, 0);
        for (uint32_t f = 0; f < nf; f++) { V3 m; for (uint32_t c = start[f]; c < start[f + 1]; c++) m += pos[vert[c]]; middle[f] = m * (1.0f / (float)(start[f + 1] - start[f])); for (uint32_t c = start[f]; c < start[f + 1]; c++) sumF[vert[c]] += middle[f]; }
        std::vector<int> facesOf(nv, 0);
        for (uint32_t v : vert) facesOf[v]++;
        for (size_t i = 0; i < edges.size(); i++) {
            const Edge& e = edges[i];
            const V3 m = (pos[e.a] + pos[e.b]) * 0.5f;
            const float s = simple || e.faces != 2 ? 1 : std::clamp(e.crease, 0.0f, 1.0f);
            const V3 soft = e.faces == 2 ? (pos[e.a] + pos[e.b] + middle[e.f[0]] + middle[e.f[1]]) * 0.25f : m;
            half[i] = soft + (m - soft) * s;
            for (uint32_t v : {e.a, e.b}) { sumE[v] += m; count[v]++; if (s > 0.01f) { hard[v]++; hardest[v] = std::max(hardest[v], s); sumS[v] += pos[v == e.a ? e.b : e.a]; } }
        }
        for (uint32_t v = 0; v < nv; v++) {
            const float n = (float)count[v];
            if (simple || !count[v] || hard[v] > 2 || (corners && facesOf[v] == 1)) { moved[v] = pos[v]; if (simple || !count[v] || hardest[v] >= 1 || facesOf[v] == 1) continue; }
            V3 soft = pos[v];
            if (facesOf[v] == count[v] && n > 0) soft = (sumF[v] * (1 / n) + sumE[v] * (2 / n) + pos[v] * (n - 3)) * (1 / n);
            else if (hard[v] == 2) soft = pos[v] * 0.75f + sumS[v] * 0.125f;
            V3 fixed = hard[v] > 2 ? pos[v] : hard[v] == 2 ? pos[v] * 0.75f + sumS[v] * 0.125f : soft;
            moved[v] = soft + (fixed - soft) * (hard[v] >= 2 ? hardest[v] : 0.0f);
        }
        for (const auto& [v, h] : hold) moved[v] = moved[v] + (pos[v] - moved[v]) * std::min(1.0f, h);
        Shape o;
        o.limit = limit;
        o.pos = moved;
        o.pos.insert(o.pos.end(), half.begin(), half.end());
        o.pos.insert(o.pos.end(), middle.begin(), middle.end());
        const uint32_t e0 = nv, f0 = nv + (uint32_t)edges.size();
        if (!weights.empty()) {
            const auto blend = [](std::vector<const std::vector<std::pair<int, float>>*> l) {
                std::map<int, float> m;
                for (const auto* w : l) for (const auto& [g, x] : *w) m[g] += x / (float)l.size();
                return std::vector<std::pair<int, float>>(m.begin(), m.end());
            };
            o.weights = weights;
            for (const Edge& e : edges) o.weights.push_back(blend({&weights[e.a], &weights[e.b]}));
            for (uint32_t f = 0; f < nf; f++) { std::vector<const std::vector<std::pair<int, float>>*> l; for (uint32_t c = start[f]; c < start[f + 1]; c++) l.push_back(&weights[vert[c]]); o.weights.push_back(blend(l)); }
        }
        o.vert.reserve((size_t)nl * 4);
        for (uint32_t f = 0; f < nf; f++) {
            const uint32_t a = start[f], b = start[f + 1], n = b - a;
            float u = 0, v = 0;
            if (!uv.empty()) for (uint32_t c = a; c < b; c++) { u += uv[c * 2] / (float)n; v += uv[c * 2 + 1] / (float)n; }
            for (uint32_t c = a; c < b; c++) {
                const uint32_t p = c > a ? c - 1 : b - 1, q = c + 1 < b ? c + 1 : a;
                o.vert.insert(o.vert.end(), {vert[c], e0 + of[c], f0 + f, e0 + of[p]});
                if (!uv.empty()) o.uv.insert(o.uv.end(), {uv[c * 2], uv[c * 2 + 1], (uv[c * 2] + uv[q * 2]) / 2, (uv[c * 2 + 1] + uv[q * 2 + 1]) / 2, u, v, (uv[c * 2] + uv[p * 2]) / 2, (uv[c * 2 + 1] + uv[p * 2 + 1]) / 2});
                o.start.push_back((uint32_t)o.vert.size());
                o.material.push_back(material[f]); o.smooth.push_back(smooth[f]);
            }
        }
        const auto halves = [&](const auto& in, auto& to) { for (const auto& [e, x] : in) if (const auto i = at.find(key(e.first, e.second)); i != at.end()) { to[edge(e.first, e0 + i->second)] = x; to[edge(e.second, e0 + i->second)] = x; } };
        o.hold = hold;
        for (auto i = o.hold.begin(); i != o.hold.end();) if (i->second < 1e5f && (i->second -= 1) <= 0) i = o.hold.erase(i); else ++i;
        halves(crease, o.crease);
        for (auto i = o.crease.begin(); i != o.crease.end();) if (i->second < 1e5f && (i->second -= 1) <= 0) i = o.crease.erase(i); else ++i;
        halves(sharp, o.sharp);
        *this = std::move(o);
    }
    return true;
}

void Shape::thicken(float width, float where, bool rim, bool flip, int materialMove, int rimMove) {
    const uint32_t nv = (uint32_t)pos.size(), nf = (uint32_t)faces(), nl = (uint32_t)vert.size();
    std::vector<V3> n(nv);
    std::vector<float> even(nv, 0);
    std::vector<V3> face(nf);
    for (uint32_t f = 0; f < nf; f++) {
        face[f] = faceNormal(*this, f);
        for (uint32_t c = start[f]; c < start[f + 1]; c++) {
            const V3 p = pos[vert[c]], a = (pos[vert[c + 1 < start[f + 1] ? c + 1 : start[f]]] - p).norm(), b = (pos[vert[c > start[f] ? c - 1 : start[f + 1] - 1]] - p).norm();
            n[vert[c]] += face[f] * std::acos(std::clamp(a.dot(b), -1.0f, 1.0f));
        }
    }
    for (V3& x : n) x = x.norm();
    const float out = width * (1 + where) / 2 * (flip ? -1.0f : 1.0f), in = out - width * (flip ? -1.0f : 1.0f);
    const std::vector<V3> was = pos;
    for (uint32_t i = 0; i < nv; i++) pos[i] = was[i] + n[i] * out;
    for (uint32_t i = 0; i < nv; i++) pos.push_back(was[i] + n[i] * in);
    if (!weights.empty()) { const auto w = weights; weights.insert(weights.end(), w.begin(), w.end()); }
    std::unordered_map<uint64_t, std::pair<uint32_t, int>> edges;
    std::vector<uint32_t> owner(nl);
    for (uint32_t f = 0; f < nf; f++) for (uint32_t c = start[f]; c < start[f + 1]; c++) { owner[c] = f; auto& e = edges[key(vert[c], vert[c + 1 < start[f + 1] ? c + 1 : start[f]])]; if (!e.second++) e.first = c; }
    for (uint32_t f = 0; f < nf; f++) {
        for (uint32_t c = start[f + 1]; c-- > start[f];) { vert.push_back(nv + vert[c]); if (!uv.empty()) { const float u = uv[c * 2], v = uv[c * 2 + 1]; uv.push_back(u); uv.push_back(v); } }
        start.push_back((uint32_t)vert.size());
        material.push_back(material[f] + materialMove); smooth.push_back(smooth[f]);
    }
    if (rim) for (uint32_t c = 0; c < nl; c++) {
        const uint32_t f = owner[c], q = c + 1 < start[f + 1] ? c + 1 : start[f], a = vert[c], b = vert[q];
        const auto& e = edges[key(a, b)];
        if (e.second != 1 || e.first != c) continue;
        vert.insert(vert.end(), {b, a, nv + a, nv + b});
        if (!uv.empty()) { const float w[8] = {uv[q * 2], uv[q * 2 + 1], uv[c * 2], uv[c * 2 + 1], uv[c * 2], uv[c * 2 + 1], uv[q * 2], uv[q * 2 + 1]}; uv.insert(uv.end(), w, w + 8); }
        start.push_back((uint32_t)vert.size());
        material.push_back(material[f] + rimMove); smooth.push_back(smooth[f]);
        sharp[edge(a, b)] = true; sharp[edge(nv + a, nv + b)] = true;
    }
    if ((out < in) != flip) {}
}

}  // namespace vxe::convert
