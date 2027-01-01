#include "wetskin.h"

#include <algorithm>
#include <cmath>

namespace vxe {

/** How much of a liquid there is around the corners of a grid, and where that is just enough lies its surface ("surface nets", Gibson 1998). */
static void skinOf(WetSkin& out, const std::vector<V3>& at, float apart, size_t most) {
    V3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
    for (const V3& p : at) { lo = V3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)); hi = V3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)); }
    const float r = apart * 2;
    float gap = apart * 1.3f;
    // so wide apart that they would need a huge grid: a coarser one
    const V3 size = hi - lo + V3(r, r, r) * 2 + V3(gap, gap, gap) * 3;
    while ((double)(size.x / gap + 2) * (double)(size.y / gap + 2) * (double)(size.z / gap + 2) > 3e6) gap *= 1.2f;
    const float wide = std::max(r, gap * 1.5f), inv = 1 / gap;
    lo = lo - V3(wide, wide, wide) - V3(gap, gap, gap);
    const int nx = (int)((hi.x - lo.x + wide) * inv) + 3, ny = (int)((hi.y - lo.y + wide) * inv) + 3, nz = (int)((hi.z - lo.z + wide) * inv) + 3;
    std::vector<float> f((size_t)nx * (size_t)ny * (size_t)nz, 0.0f);
    const auto id = [&](int x, int y, int z) { return ((size_t)z * (size_t)ny + (size_t)y) * (size_t)nx + (size_t)x; };
    const float w2 = 1 / (wide * wide), share = (r * r * r) / (wide * wide * wide);
    for (const V3& p : at) {
        const V3 q = (p - lo) * inv;
        const float e = wide * inv;
        const int x0 = (int)std::ceil(q.x - e), x1 = (int)(q.x + e), y0 = (int)std::ceil(q.y - e), y1 = (int)(q.y + e), z0 = (int)std::ceil(q.z - e), z1 = (int)(q.z + e);
        for (int z = z0; z <= z1; z++) for (int y = y0; y <= y1; y++) {
            const float dz = ((float)z - q.z) * gap, dy = ((float)y - q.y) * gap, d = dz * dz + dy * dy;
            float* o = &f[id(0, y, z)];
            for (int x = x0; x <= x1; x++) { const float dx = ((float)x - q.x) * gap, k = std::max(0.0f, 1 - (d + dx * dx) * w2); o[x] += k * k * k * share; }
        }
    }
    constexpr float ENOUGH = 1.5f;                                  // in the middle of a pool it is about 5, in a sheet of single drops 3
    std::vector<int32_t> cell((size_t)nx * (size_t)ny * (size_t)nz, -1);
    for (int z = 0; z + 1 < nz; z++) for (int y = 0; y + 1 < ny; y++) {
        const float *a = &f[id(0, y, z)], *b = a + nx, *c = a + (size_t)nx * (size_t)ny, *d = c + nx;
        for (int x = 0; x + 1 < nx; x++) {
            const float v[8] = {a[x], a[x + 1], b[x], b[x + 1], c[x], c[x + 1], d[x], d[x + 1]};
            int in = 0;
            for (int k = 0; k < 8; k++) in |= (v[k] > ENOUGH) << k;
            if (in == 0 || in == 255) continue;
            static const uint8_t edge[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
            V3 sum;
            int n = 0;
            for (const auto& e : edge) {
                if ((in >> e[0] & 1) == (in >> e[1] & 1)) continue;
                const float t = (ENOUGH - v[e[0]]) / (v[e[1]] - v[e[0]]);
                const V3 p((float)(e[0] & 1), (float)(e[0] >> 1 & 1), (float)(e[0] >> 2)), q((float)(e[1] & 1), (float)(e[1] >> 1 & 1), (float)(e[1] >> 2));
                sum = sum + p + (q - p) * t;
                n++;
            }
            const V3 m = sum * (1 / (float)n);
            // out of it: to where there is less
            const auto side = [&](int bit) { float less = 0, more = 0; for (int k = 0; k < 8; k++) (k & bit ? more : less) += v[k]; return less - more; };
            V3 g(side(1), side(2), side(4));
            const float l = g.len();
            g = l > 1e-9f ? g * (1 / l) : V3(0, 1, 0);
            cell[id(x, y, z)] = (int32_t)(out.verts.size() / 8);
            const V3 p = lo + (V3((float)x, (float)y, (float)z) + m) * gap;
            out.verts.insert(out.verts.end(), {p.x, p.y, p.z, g.x, g.y, g.z, 0, 0});
        }
    }
    const size_t step[3] = {1, (size_t)nx, (size_t)nx * (size_t)ny};
    for (int z = 1; z + 1 < nz; z++) for (int y = 1; y + 1 < ny; y++) for (int x = 1; x + 1 < nx; x++) {
        const size_t i = id(x, y, z);
        const bool in = f[i] > ENOUGH;
        for (int k = 0; k < 3; k++) {
            if (in == (f[i + step[k]] > ENOUGH)) continue;
            if (out.idx.size() / 3 + 2 > most) return;
            const size_t u = step[(k + 1) % 3], v = step[(k + 2) % 3];
            const int32_t q[4] = {cell[i - u - v], cell[i - v], cell[i], cell[i - u]};
            if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
            for (const int j : {0, 1, 2, 0, 2, 3}) out.idx.push_back((uint32_t)q[in ? j : (j ? 4 - j : 0)]);
        }
    }
}

std::vector<WetSkin> wetSkins(const std::vector<float>& drops, float apart, V3 eye, float far, size_t most) {
    std::vector<std::vector<V3>> of;
    for (size_t i = 0; i + 11 < drops.size(); i += 12) {
        const V3 p(drops[i], drops[i + 1], drops[i + 2]);
        const size_t kind = (size_t)std::max(0.0f, drops[i + 7]);
        if ((p - eye).len() > far || kind > 255) continue;
        if (kind >= of.size()) of.resize(kind + 1);
        of[kind].push_back(p);
    }
    std::vector<WetSkin> out;
    for (size_t k = 0; k < of.size(); k++) {
        if (of[k].size() < 8 || !most) continue;
        WetSkin s;
        s.kind = (int)k;
        skinOf(s, of[k], apart, most);
        if (s.idx.empty()) continue;
        most -= std::min(most, s.idx.size() / 3);
        out.push_back(std::move(s));
    }
    return out;
}

}  // namespace vxe
