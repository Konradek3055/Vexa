#include "hidden.h"

#include <algorithm>
#include <cmath>

#include "../core/parallel.h"

namespace vxe {

namespace {
struct Clip { float x, y, w; };
Clip through(const M4& m, V3 p) { return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12], m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13], m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15]}; }
}  // namespace

void Hidden::begin(const M4& viewProj, float near_) {
    vp = viewProj;
    nearest = std::max(near_, 1e-3f);
    squares.assign((size_t)(W * H), {0, 0, 0});
    triangles = 0;
    waiting.clear();
    later = false;
}

void Hidden::draw() {
    const size_t parts = waiting.size() > 1000 ? 9 : 1;
    parallelFor(parts, [&](size_t k) {
        const int top = (int)((size_t)H * k / parts), end = (int)((size_t)H * (k + 1) / parts);
        for (const Waiting& t : waiting) if (std::max({t.a.y, t.b.y, t.c.y}) >= top * 8.0 && std::min({t.a.y, t.b.y, t.c.y}) < end * 8.0) triangle(t.a, t.b, t.c, t.oneSided, top, end);
    });
    waiting.clear();
    later = false;
}

void Hidden::add(const M4& model, const float* verts, const uint32_t* idx, size_t count, bool oneSided) {
    const M4 m = vp * model;
    triangles += count / 3;
    const auto on = [&](const Clip& c) { return P{((double)c.x / c.w * 0.5 + 0.5) * SW, (0.5 - (double)c.y / c.w * 0.5) * SH, nearest / c.w}; };
    const auto put = [&](P a, P b, P c) { if (later) waiting.push_back({a, b, c, oneSided}); else triangle(a, b, c, oneSided); };
    for (size_t i = 0; i + 2 < count; i += 3) {
        Clip c[3];
        int in = 0;
        for (int k = 0; k < 3; k++) { const float* v = verts + (size_t)idx[i + (size_t)k] * 8; c[k] = through(m, V3(v[0], v[1], v[2])); in += c[k].w > nearest; }
        if (!in) continue;
        // outside of one side of the picture
        if ((c[0].x > c[0].w && c[1].x > c[1].w && c[2].x > c[2].w) || (c[0].x < -c[0].w && c[1].x < -c[1].w && c[2].x < -c[2].w) || (c[0].y > c[0].w && c[1].y > c[1].w && c[2].y > c[2].w) || (c[0].y < -c[0].w && c[1].y < -c[1].w && c[2].y < -c[2].w)) continue;
        if (in == 3) { put(on(c[0]), on(c[1]), on(c[2])); continue; }
        // a part of it is beside or behind the camera
        Clip q[4];
        int n = 0;
        for (int k = 0; k < 3; k++) {
            const Clip &a = c[k], &b = c[(k + 1) % 3];
            if (a.w > nearest) q[n++] = a;
            if ((a.w > nearest) != (b.w > nearest)) { const float t = (nearest - a.w) / (b.w - a.w); q[n++] = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, nearest}; }
        }
        for (int k = 2; k < n; k++) put(on(q[0]), on(q[k - 1]), on(q[k]));
    }
}

void Hidden::triangle(P a, P b, P c, bool oneSided, int top, int end) {
    double area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (!(std::fabs(area) > 1e-6)) return;
    if (area > 0) { if (oneSided) return; } else { std::swap(b, c); area = -area; }                 // y goes down here: the front goes round the other way
    const double lx = std::min({a.x, b.x, c.x}), hx = std::max({a.x, b.x, c.x}), ly = std::min({a.y, b.y, c.y}), hy = std::max({a.y, b.y, c.y});
    if (!(hx >= 0 && hy >= 0 && lx < SW && ly < SH)) return;
    const int x0 = (int)std::max(0.0, lx) / 8, x1 = (int)std::min(hx, SW - 1.0) / 8, y0 = std::max(top, (int)std::max(0.0, ly) / 8), y1 = std::min(end - 1, (int)std::min(hy, SH - 1.0) / 8);
    // inside is where all three are ≥ 0
    struct Edge { double x, y, c; } e[3];
    const P p[3] = {a, b, c};
    for (int k = 0; k < 3; k++) { const P &s = p[k], &t = p[(k + 1) % 3]; e[k].x = s.y - t.y; e[k].y = t.x - s.x; e[k].c = -(e[k].x * s.x + e[k].y * s.y); }
    const double gx = ((b.d - a.d) * (c.y - a.y) - (c.d - a.d) * (b.y - a.y)) / area, gy = ((c.d - a.d) * (b.x - a.x) - (b.d - a.d) * (c.x - a.x)) / area;
    const float least = std::min({a.d, b.d, c.d});
    for (int y = y0; y <= y1; y++) {
        // which squares of this row the triangle can reach at all, and between which of them it covers everything
        const double sy = y * 8 + 0.5;
        double lo = x0, hi = x1, wholeLo = x0, wholeHi = x1;
        for (const Edge& q : e) {
            const double v = q.y * sy + q.c + q.x * 0.5, dy = q.y * 7, dx = q.x * 7, up = v + std::max(dy, 0.0) + std::max(dx, 0.0), down = v + std::min(dy, 0.0) + std::min(dx, 0.0), k = q.x * 8;
            if (k > 0) { lo = std::max(lo, std::floor(-up / k)); wholeLo = std::max(wholeLo, std::ceil(-down / k) + 1); }
            else if (k < 0) { hi = std::min(hi, std::ceil(-up / k)); wholeHi = std::min(wholeHi, std::floor(-down / k) - 1); }
            else if (up < 0) hi = -1;
            else if (down < 0) wholeHi = -1;
        }
        const double rowD = a.d + gy * ((gy > 0 ? y * 8.0 : y * 8.0 + 8) - a.y) + gx * ((gx > 0 ? 0.0 : 8.0) - a.x);
        Square* row = &squares[(size_t)(y * W)];
        for (int x = (int)lo; x <= (int)hi; x++) {
            Square& s = row[x];
            const double sx = x * 8 + 0.5;
            // the farthest it gets in this square
            const float d = std::max(least, (float)(rowD + gx * (x * 8.0)));
            if (d <= s.full) continue;
            uint64_t bits = ~0ull;
            if (!(x >= wholeLo && x <= wholeHi)) for (int k = 0; k < 3 && bits; k++) {
                const double v = e[k].x * sx + e[k].y * sy + e[k].c, dx = e[k].x * 7, dy = e[k].y * 7;
                if (v + std::max(dx, 0.0) + std::max(dy, 0.0) < 0) { bits = 0; break; }
                if (v + std::min(dx, 0.0) + std::min(dy, 0.0) >= 0) continue;
                uint64_t mine = 0;
                for (int j = 0; j < 8; j++) { double w = v + e[k].y * j; for (int i = 0; i < 8; i++, w += e[k].x) mine |= (uint64_t)(w >= 0) << (j * 8 + i); }
                bits &= mine;
            }
            if (!bits) continue;
            if (bits == ~0ull) { s.full = d; if (s.some && s.part <= d) s.some = 0; continue; }
            s.part = s.some ? std::min(s.part, d) : d;
            s.some |= bits;
            if (s.some == ~0ull) { s.full = std::max(s.full, s.part); s.some = 0; }
        }
    }
}

bool Hidden::hides(const M4& model, V3 lo, V3 hi) const {
    const M4 m = vp * model;
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f, w = 1e30f;
    for (int k = 0; k < 8; k++) {
        const Clip c = through(m, V3(k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z));
        if (!(c.w > nearest * 1.01f)) return false;
        x0 = std::min(x0, c.x / c.w); x1 = std::max(x1, c.x / c.w); y0 = std::min(y0, c.y / c.w); y1 = std::max(y1, c.y / c.w); w = std::min(w, c.w);
    }
    if (!(x0 < 1 && x1 > -1 && y0 < 1 && y1 > -1)) return false;                       // beside the picture: others look after that
    // a little larger than it is: the picture is shaken a little from frame to frame
    const auto at = [](float v, int n) { return (int)std::floor(std::clamp(v, 0.0f, (float)n - 1) / 8); };
    const int ax = at((x0 * 0.5f + 0.5f) * SW - 2, SW), bx = at((x1 * 0.5f + 0.5f) * SW + 2, SW), ay = at((0.5f - y1 * 0.5f) * SH - 2, SH), by = at((0.5f - y0 * 0.5f) * SH + 2, SH);
    const float d = nearest / w * 1.003f;
    for (int y = ay; y <= by; y++) for (int x = ax; x <= bx; x++) if (d >= squares[(size_t)(y * W + x)].full) return false;
    return true;
}

}  // namespace vxe
