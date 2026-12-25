#include "navigation.h"

#include <algorithm>
#include <cmath>
#include <queue>

#include "../core/parallel.h"

namespace vxe {

namespace {
constexpr int DX[8] = {1, 0, -1, 0, 1, -1, -1, 1}, DZ[8] = {0, 1, 0, -1, 1, 1, -1, -1};
constexpr size_t FLOORS = 8;
}  // namespace

void Navigation::build(const Settings& wish, const Ray& ray) {
    s = wish;
    w = std::max(1, (int)std::ceil(s.width / s.cell));
    d = std::max(1, (int)std::ceil(s.depth / s.cell));
    floors.assign((size_t)w * (size_t)d, {});
    nodes.clear();
    look(0, 0, w - 1, d - 1, ray);
    join(ray, 0, 0, w - 1, d - 1);
}

void Navigation::change(float x, float z, float radius, const Ray& ray) {
    if (!w) return;
    const auto col = [&](float v, float mid, float size, int n) { return std::clamp((int)std::floor((v - mid + size / 2) / s.cell), 0, n - 1); };
    const float r = radius + s.radius + s.cell;
    const int x0 = col(x - r, s.x, s.width, w), z0 = col(z - r, s.z, s.depth, d), x1 = col(x + r, s.x, s.width, w), z1 = col(z + r, s.z, s.depth, d);
    look(x0, z0, x1, z1, ray);
    join(ray, x0, z0, x1, z1);
}

/** The floors of some cells: from above down through everything. */
void Navigation::look(int x0, int z0, int x1, int z1, const Ray& ray) {
    const float flat = std::cos(s.slope * 0.0174533f);
    parallelFor((size_t)(z1 - z0 + 1), [&](size_t row) {
        for (int x = x0; x <= x1; x++) {
            const int cell = (z0 + (int)row) * w + x;
            std::vector<float>& f = floors[(size_t)cell];
            f.clear();
            const V3 c = middle(cell);
            float y = s.top;
            for (int tries = 0; tries < 64 && y > s.bottom && f.size() < FLOORS; tries++) {
                V3 at, n, up;
                float far, room;
                if (!ray(V3(c.x, y, c.z), V3(0, -1, 0), y - s.bottom, 0, at, n, far)) break;
                if (far < 1e-4f) { y -= 0.25f; continue; }                       // it began inside of something
                y = at.y - 0.02f;
                if (n.y < flat) continue;
                if (ray(V3(c.x, at.y + 0.05f, c.z), V3(0, 1, 0), s.height, 0, up, n, room)) continue;       // too low to stand
                f.push_back(at.y);
            }
        }
    });
}

/** Neighbours, and how far the next edge is. Rays are only thrown between cells of which one lies in the given part; the rest is as it was. */
void Navigation::join(const Ray& ray, int x0, int z0, int x1, int z1) {
    const std::vector<Node> had = std::move(nodes);
    const std::vector<int> hadFirst = std::move(first);
    nodes.clear();
    nodes.reserve(had.size() + 64);
    first.assign(floors.size() + 1, 0);
    for (size_t c = 0; c < floors.size(); c++) {
        first[c] = (int)nodes.size();
        for (float y : floors[c]) { Node n; n.y = y; n.cell = (int)c; nodes.push_back(n); }
    }
    first[floors.size()] = (int)nodes.size();
    // a slope rises over a cell, a step does it at once: both are allowed
    const float rise = std::max(s.step, std::tan(std::min(s.slope, 80.0f) * 0.0174533f) * s.cell);
    const auto next = [&](const Node& n, int dir, float most) {
        const int x = n.cell % w + DX[dir], z = n.cell / w + DZ[dir];
        if (x < 0 || z < 0 || x >= w || z >= d) return -1;
        int best = -1;
        float least = most;
        for (int i = first[(size_t)(z * w + x)]; i < first[(size_t)(z * w + x) + 1]; i++) if (const float h = std::fabs(nodes[(size_t)i].y - n.y); h <= least) { least = h; best = i; }
        return best;
    };
    parallelFor((nodes.size() + 255) / 256, [&](size_t part) {
        for (size_t i = part * 256; i < std::min(nodes.size(), part * 256 + 256); i++) {
            Node& n = nodes[i];
            const V3 a = middle(n.cell);
            for (int k = 0; k < 2; k++) {                                       // the other two ways are those of the neighbours
                const int to = next(n, k, rise);
                if (to < 0) continue;
                const int cx = n.cell % w, cz = n.cell / w, ox = cx + DX[k], oz = cz + DZ[k];
                const auto in = [&](int x, int z) { return x >= x0 && x <= x1 && z >= z0 && z <= z1; };
                if (!had.empty() && !in(cx, cz) && !in(ox, oz)) {
                    if (had[(size_t)(hadFirst[(size_t)n.cell] + (int)i - first[(size_t)n.cell])].link[k] >= 0) n.link[k] = to;
                    continue;
                }
                // thin walls stand between the cells: something as thick as a hand goes over from one to the other, above what one can step on
                const V3 b = middle(nodes[(size_t)to].cell);
                const float thick = std::min(0.08f, s.cell * 0.2f), high = std::max(n.y, nodes[(size_t)to].y);
                bool wall = false;
                for (float up : {s.step + thick + 0.03f, s.height * 0.75f}) {
                    V3 at, normal;
                    float far;
                    const V3 from(a.x, high + up, a.z), way = V3(b.x, high + up, b.z) - from;
                    wall |= ray(from, way.norm(), way.len(), thick, at, normal, far);
                }
                if (!wall) n.link[k] = to;
            }
        }
    });
    for (size_t i = 0; i < nodes.size(); i++) for (int k = 0; k < 2; k++) if (const int t = nodes[i].link[k]; t >= 0) {
        if (nodes[(size_t)t].link[k + 2] < 0) nodes[(size_t)t].link[k + 2] = (int)i; else nodes[i].link[k] = -1;        // two floors that lead to the same: one of them does
    }
    // across a corner only when both ways round it are free
    for (Node& n : nodes) for (int k = 4; k < 8; k++) {
        const int a = k == 4 || k == 7 ? 0 : 2, b = k < 6 ? 1 : 3, p = n.link[a], q = n.link[b];
        if (p < 0 || q < 0) continue;
        const int x = nodes[(size_t)p].link[b], y = nodes[(size_t)q].link[a];
        if (x >= 0 && x == y) n.link[k] = x;
    }
    // distances from the edges, spreading inwards
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> todo;
    for (size_t i = 0; i < nodes.size(); i++) {
        nodes[i].room = 1e9f;
        const int x = nodes[i].cell % w, z = nodes[i].cell / w;
        bool edge = false;
        for (int k = 0; k < 8; k++) edge |= nodes[i].link[k] < 0 && x + DX[k] >= 0 && z + DZ[k] >= 0 && x + DX[k] < w && z + DZ[k] < d;       // the border of the area is no wall
        if (edge) { nodes[i].room = s.cell * 0.5f; todo.push({nodes[i].room, (int)i}); }
    }
    while (!todo.empty()) {
        const auto [r, i] = todo.top();
        todo.pop();
        if (r > nodes[(size_t)i].room || r > s.radius + s.cell * 3) continue;
        for (int k = 0; k < 8; k++) if (const int t = nodes[(size_t)i].link[k]; t >= 0) {
            const float now = r + s.cell * (k < 4 ? 1.0f : 1.41421356f);
            if (now < nodes[(size_t)t].room) { nodes[(size_t)t].room = now; todo.push({now, t}); }
        }
    }
}

void Navigation::outline(V3 around, float reach, std::vector<std::pair<V3, V3>>& border, std::vector<std::pair<V3, V3>>& ground, size_t most) const {
    const float h = s.cell / 2;
    for (const Node& n : nodes) {
        if (!stands(n)) continue;
        V3 p = middle(n.cell);
        p.y = n.y + 0.05f;
        if ((p - around).len() > reach) continue;
        for (int k = 0; k < 4; k++) if (n.link[k] < 0 || !stands(nodes[(size_t)n.link[k]])) {
            const V3 to((float)DX[k] * h, 0, (float)DZ[k] * h), side((float)DZ[k] * h, 0, (float)DX[k] * h);
            border.push_back({p + to - side, p + to + side});
        }
        if ((n.cell % w + n.cell / w) % 2 == 0) ground.push_back({p + V3(-h * 0.5f, 0, -h * 0.5f), p + V3(h * 0.5f, 0, h * 0.5f)});
        if (border.size() + ground.size() >= most) return;
    }
}

int Navigation::places() const { return (int)std::count_if(nodes.begin(), nodes.end(), [&](const Node& n) { return stands(n); }); }

int Navigation::find(V3 at, float reach) const {
    if (nodes.empty() || !std::isfinite(at.x + at.y + at.z)) return -1;
    const int cx = (int)std::floor((at.x - s.x + s.width / 2) / s.cell), cz = (int)std::floor((at.z - s.z + s.depth / 2) / s.cell), n = std::max(1, (int)std::ceil(reach / s.cell));
    int best = -1;
    float least = reach * reach;
    for (int z = std::max(0, cz - n); z <= std::min(d - 1, cz + n); z++) for (int x = std::max(0, cx - n); x <= std::min(w - 1, cx + n); x++) {
        const V3 m = middle(z * w + x);
        const float flat = (m.x - at.x) * (m.x - at.x) + (m.z - at.z) * (m.z - at.z);
        if (flat >= least) continue;
        for (int i = first[(size_t)(z * w + x)]; i < first[(size_t)(z * w + x) + 1]; i++) {
            const Node& q = nodes[(size_t)i];
            // who asks stands on the ground or has his middle above it: down costs less than up
            const float h = q.y - at.y, far = flat + (h > 0 ? h * h * 2 : std::max(0.0f, -h - s.height) * std::max(0.0f, -h - s.height) + h * h * 0.05f);
            if (far < least && stands(q)) { least = far; best = i; }
        }
    }
    return best;
}

bool Navigation::nearest(V3 at, V3& out, float reach) const {
    const int i = find(at, reach);
    if (i < 0) return false;
    out = middle(nodes[(size_t)i].cell);
    out.y = nodes[(size_t)i].y;
    return true;
}

/** Can one walk straight from one place to the other? Goes from cell to cell along the line. */
bool Navigation::straight(int from, int to) const {
    const int ax = nodes[(size_t)from].cell % w, az = nodes[(size_t)from].cell / w, bx = nodes[(size_t)to].cell % w, bz = nodes[(size_t)to].cell / w;
    const int dx = std::abs(bx - ax), dz = std::abs(bz - az), sx = bx > ax ? 1 : -1, sz = bz > az ? 1 : -1;
    int at = from, e = dx - dz;
    for (int x = ax, z = az; x != bx || z != bz;) {
        const int e2 = 2 * e;
        int mx = 0, mz = 0;
        if (e2 > -dz) { e -= dz; mx = sx; }
        if (e2 < dx) { e += dx; mz = sz; }
        int k = 0;
        while (k < 8 && (DX[k] != mx || DZ[k] != mz)) k++;
        const int t = k < 8 ? nodes[(size_t)at].link[k] : -1;
        if (t < 0 || !stands(nodes[(size_t)t])) return false;
        at = t;
        x += mx; z += mz;
    }
    return at == to;
}

std::vector<V3> Navigation::path(V3 from, V3 to, bool partly) const {
    const int a = find(from, 4), b = find(to, partly ? 12 : 4);
    if (a < 0 || b < 0) return {};
    if (seen.size() != nodes.size()) { seen.assign(nodes.size(), 0); shut.assign(nodes.size(), 0); cost.resize(nodes.size()); back.resize(nodes.size()); search = 0; }
    if (++search == 0) { std::fill(seen.begin(), seen.end(), 0u); std::fill(shut.begin(), shut.end(), 0u); search = 1; }
    const auto costOf = [&](int i) { return seen[(size_t)i] == search ? cost[(size_t)i] : 1e30f; };
    const auto reach_ = [&](int i, float c, int from_) { seen[(size_t)i] = search; cost[(size_t)i] = c; back[(size_t)i] = from_; };
    const V3 goal = middle(nodes[(size_t)b].cell);
    const float goalY = nodes[(size_t)b].y;
    const auto guess = [&](int i) {
        const V3 m = middle(nodes[(size_t)i].cell);
        const float x = std::fabs(m.x - goal.x), z = std::fabs(m.z - goal.z), lo = std::min(x, z);
        return std::max(x, z) + lo * 0.41421356f;
    };
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> todo;
    // the guess counts a little more than it should: far fewer places are looked at, and the way is pulled straight anyway
    constexpr float EAGER = 1.25f;
    reach_(a, 0, -1);
    todo.push({guess(a) * EAGER, a});
    int near = a;
    float nearness = guess(a) + std::fabs(nodes[(size_t)a].y - goalY);
    bool there = false;
    while (!todo.empty()) {
        const int i = todo.top().second;
        todo.pop();
        if (i == b) { there = true; break; }
        // every place once: with an eager guess, going back to places already done could take for ever
        if (shut[(size_t)i] == search) continue;
        shut[(size_t)i] = search;
        looked++;
        const float c = costOf(i);
        if (const float q = guess(i) + std::fabs(nodes[(size_t)i].y - goalY); q < nearness) { nearness = q; near = i; }
        for (int k = 0; k < 8; k++) {
            const int t = nodes[(size_t)i].link[k];
            if (t < 0 || shut[(size_t)t] == search || !stands(nodes[(size_t)t])) continue;
            const Node& n = nodes[(size_t)t];
            // close to an edge costs a little more: one walks in the middle of a corridor
            const float now = c + s.cell * (k < 4 ? 1.0f : 1.41421356f) * (1 + 0.35f * std::max(0.0f, 1 - (n.room - s.radius) / (s.cell * 2))) + std::fabs(n.y - nodes[(size_t)i].y) * 0.5f;
            if (now < costOf(t) - 1e-5f) { reach_(t, now, i); todo.push({now + guess(t) * EAGER, t}); }
        }
    }
    if (!there && !partly) return {};
    std::vector<int> way;
    for (int i = there ? b : near; i >= 0; i = back[(size_t)i]) way.push_back(i);
    std::reverse(way.begin(), way.end());
    // straight on as far as one can; where the ground rises or falls in between, its points stay
    std::vector<V3> out{from};
    const auto place = [&](int i) { V3 m = middle(nodes[(size_t)i].cell); m.y = nodes[(size_t)i].y; return m; };
    for (size_t i = 0; i + 1 < way.size();) {
        size_t j = i + 1;
        for (size_t reach = 2; i + reach < way.size(); reach = reach * 2) { if (!straight(way[i], way[i + reach])) break; j = i + reach; }
        for (size_t step = std::max<size_t>(1, (j - i) / 2); step; step /= 2) while (j + step < way.size() && straight(way[i], way[j + step])) j += step;
        const float ya = nodes[(size_t)way[i]].y, yb = nodes[(size_t)way[j]].y;
        for (size_t k = i + 1; k < j; k++) if (std::fabs(nodes[(size_t)way[k]].y - (ya + (yb - ya) * (float)(k - i) / (float)(j - i))) > 0.25f) { j = k; break; }
        out.push_back(place(way[j]));
        i = j;
    }
    if (there && out.size() > 1) { to.y = nodes[(size_t)b].y; const V3 l = to - out.back(); if (l.x * l.x + l.z * l.z <= s.cell * s.cell * 1.01f) out.back() = to; }
    if (out.size() == 1) out.push_back(there ? to : place(near));
    return out;
}

}  // namespace vxe
