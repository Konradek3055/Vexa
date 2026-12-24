#include "terrain.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "engine.h"

namespace vx {
std::string deflateRaw(const std::string& d, int level);
bool inflateRaw(const char* data, size_t n, size_t size, std::string& out);
}

namespace vxe {

namespace {
uint32_t hash(int x, int y, uint32_t seed) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
/** Gradient noise, about -1 … 1. */
float noise(float x, float y, uint32_t seed) {
    const float fx0 = std::floor(x), fy0 = std::floor(y);
    const int ix = (int)fx0, iy = (int)fy0;
    const float fx = x - fx0, fy = y - fy0, u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    auto g = [&](int i, int j) { const float a = (float)(hash(ix + i, iy + j, seed) & 1023) * 0.00613592f; return std::cos(a) * (fx - (float)i) + std::sin(a) * (fy - (float)j); };
    const float a = g(0, 0) + (g(1, 0) - g(0, 0)) * u, b = g(0, 1) + (g(1, 1) - g(0, 1)) * u;
    return (a + (b - a) * v) * 1.5f;
}
float step3(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3 - 2 * x); }
}  // namespace

void Terrain::reset(int points, float metres) {
    n = std::clamp((points - 1 + PATCH / 2) / PATCH, 1, 32) * PATCH + 1;
    size = std::clamp(metres, 4.0f, 8000.0f);
    h.assign((size_t)n * (size_t)n, 0.0f);
    paint.assign((size_t)n * (size_t)n * 4, 0);
    for (size_t i = 0; i < paint.size(); i += 4) paint[i] = 255;
}

float Terrain::height(float x, float z) const {
    if (!std::isfinite(x + z)) return 0;
    const float k = (float)(n - 1) / size, fx = std::clamp((x + size / 2) * k, 0.0f, (float)(n - 1)), fz = std::clamp((z + size / 2) * k, 0.0f, (float)(n - 1));
    const int ix = std::min((int)fx, n - 2), iz = std::min((int)fz, n - 2);
    const float u = fx - (float)ix, v = fz - (float)iz, a = at(ix, iz), b = at(ix + 1, iz), c = at(ix, iz + 1), d = at(ix + 1, iz + 1);
    // the same two triangles that are drawn
    return u + v <= 1 ? a + (b - a) * u + (c - a) * v : d + (c - d) * (1 - u) + (b - d) * (1 - v);
}

V3 Terrain::normalAt(int x, int z) const {
    const float s = size / (float)(n - 1);
    const int x0 = std::max(0, x - 1), x1 = std::min(n - 1, x + 1), z0 = std::max(0, z - 1), z1 = std::min(n - 1, z + 1);
    return V3((at(x0, z) - at(x1, z)) / ((float)(x1 - x0) * s), 1, (at(x, z0) - at(x, z1)) / ((float)(z1 - z0) * s)).norm();
}
V3 Terrain::normal(float x, float z) const {
    const float e = size / (float)(n - 1);
    return V3((height(x - e, z) - height(x + e, z)) / (2 * e), 1, (height(x, z - e) - height(x, z + e)) / (2 * e)).norm();
}
float Terrain::lowest() const { return h.empty() ? 0 : *std::min_element(h.begin(), h.end()); }
float Terrain::highest() const { return h.empty() ? 0 : *std::max_element(h.begin(), h.end()); }

void Terrain::generate(uint32_t seed, float top, float rough, bool island, float sea, bool erode) {
    rough = std::clamp(rough, 0.0f, 1.0f);
    const float hill = std::clamp(size / 90, 1.5f, 14.0f);                            // about one hill for 90 metres
    for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) {
        const float u = (float)x / (float)(n - 1), v = (float)z / (float)(n - 1);
        const float wx = noise(u * hill + 3.1f, v * hill, seed + 1) * 0.35f, wy = noise(u * hill, v * hill + 7.7f, seed + 2) * 0.35f;
        float s = 0, a = 1, f = hill, sum = 0, ridge = 0, ra = 1;
        for (int k = 0; k < 7; k++) {
            const float q = noise((u + wx * 0.2f) * f, (v + wy * 0.2f) * f, seed + 10 + (uint32_t)k);
            s += q * a;
            const float r = 1 - std::fabs(noise((u + wx * 0.1f) * f * 0.8f + 5, (v + wy * 0.1f) * f * 0.8f, seed + 30 + (uint32_t)k));
            ridge += r * r * a * ra;
            ra = std::clamp(r * 1.6f, 0.0f, 1.0f);
            sum += a;
            a *= 0.38f + 0.14f * rough;
            f *= 2;
        }
        const float soft = std::clamp(s / sum * 0.75f + 0.5f, 0.0f, 1.0f), sharp = std::clamp(ridge / sum, 0.0f, 1.0f);
        float y = soft * soft * (3 - 2 * soft) * (1 - rough * 0.65f) + sharp * sharp * soft * rough * 1.15f;
        if (island) {
            const float dx = u * 2 - 1, dz = v * 2 - 1, d = std::sqrt(dx * dx + dz * dz) + wx * 0.25f;
            const float land = step3(0.98f, 0.45f, d);
            float o = (-top * 0.35f - 2) * (1 - step3(0.0f, 0.45f, land)) + land * land * (0.08f + y * 0.92f) * top;
            // beaches: near the water the ground is flat, more so in some places than in others
            const float beach = std::clamp(0.75f + noise(u * 5, v * 5, seed + 5) * 0.8f, 0.1f, 1.0f), d2 = std::fabs(o) / 5;
            o *= 1 - beach * 0.86f * (1 - step3(0.0f, 1.0f, d2));
            h[(size_t)z * (size_t)n + (size_t)x] = sea + o;
        } else h[(size_t)z * (size_t)n + (size_t)x] = y * top;
    }
    if (erode && top > 1) {
        // drops of water run down, take ground along where they are fast and leave it where they are slow
        const float cell = size / (float)(n - 1);
        const int drops = n * n / 2;
        std::vector<float> g = h;
        for (int i = 0; i < drops; i++) {
            float x = (float)(hash(i, 1, seed) % 65536) / 65536.0f * (float)(n - 3) + 1, z = (float)(hash(i, 2, seed) % 65536) / 65536.0f * (float)(n - 3) + 1, dx = 0, dz = 0, speed = 1, water = 1, load = 0;
            for (int life = 0; life < 40; life++) {
                const int ix = (int)x, iz = (int)z;
                const float u = x - (float)ix, v = z - (float)iz;
                float* p = &g[(size_t)iz * (size_t)n + (size_t)ix];
                const float a = p[0], b = p[1], c = p[n], d = p[n + 1], y = a * (1 - u) * (1 - v) + b * u * (1 - v) + c * (1 - u) * v + d * u * v;
                const float gx = (b - a) * (1 - v) + (d - c) * v, gz = (c - a) * (1 - u) + (d - b) * u;
                dx = dx * 0.3f - gx * 0.7f; dz = dz * 0.3f - gz * 0.7f;
                const float l = std::sqrt(dx * dx + dz * dz);
                if (l < 1e-6f) break;
                dx /= l; dz /= l;
                x += dx; z += dz;
                if (x < 1 || z < 1 || x >= (float)(n - 2) || z >= (float)(n - 2)) break;
                const int jx = (int)x, jz = (int)z;
                const float s = x - (float)jx, t = z - (float)jz;
                const float* q = &g[(size_t)jz * (size_t)n + (size_t)jx];
                const float down = q[0] * (1 - s) * (1 - t) + q[1] * s * (1 - t) + q[n] * (1 - s) * t + q[n + 1] * s * t - y;
                const float most = std::max(-down / cell, 0.02f) * speed * water * cell * 0.9f;
                float give;
                if (down > 0) give = std::min(down, load); else if (load > most) give = (load - most) * 0.3f; else give = -std::min((most - load) * 0.3f, -down * 0.5f);
                load -= give;
                p[0] += give * (1 - u) * (1 - v); p[1] += give * u * (1 - v); p[n] += give * (1 - u) * v; p[n + 1] += give * u * v;
                speed = std::sqrt(std::max(0.0f, speed * speed - down / cell * 1.5f)) * 0.95f + 0.05f;
                water *= 0.97f;
            }
        }
        // single points that stick out are not hills
        for (int z = 1; z < n - 1; z++) for (int x = 1; x < n - 1; x++) {
            const size_t i = (size_t)z * (size_t)n + (size_t)x;
            const float around = (g[i - 1] + g[i + 1] + g[i - (size_t)n] + g[i + (size_t)n]) / 4;
            h[i] = g[i] + (around - g[i]) * 0.55f;
        }
    }
    paintBySlope(sea);
}

void Terrain::paintBySlope(float sea) {
    const float hi = highest();
    for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) {
        const size_t i = (size_t)z * (size_t)n + (size_t)x;
        const float slope = 1 - normalAt(x, z).y, y = h[i], r = noise((float)x * 0.21f, (float)z * 0.21f, 5) * 0.5f + noise((float)x * 0.06f, (float)z * 0.06f, 6) * 0.5f;
        float w[4];
        w[1] = step3(0.13f, 0.24f, slope + r * 0.05f + std::max(0.0f, y / std::max(hi, 1.0f) - 0.75f) * 0.2f);
        w[3] = (1 - w[1]) * step3(1.9f, 0.7f, y - sea + r * 0.9f) * (hi > sea ? 1.0f : 0.0f);
        w[2] = (1 - w[1] - w[3]) * step3(0.22f, 0.5f, r + slope * 1.6f);
        w[0] = std::max(0.0f, 1 - w[1] - w[2] - w[3]);
        const float sum = w[0] + w[1] + w[2] + w[3];
        for (size_t k = 0; k < 4; k++) paint[i * 4 + k] = (uint8_t)(w[k] / sum * 255 + 0.5f);
    }
}

Terrain::Area Terrain::brush(Tool t, float px, float pz, float radius, float strength, float value, int layer) {
    const float cell = size / (float)(n - 1);
    if (!std::isfinite(px + pz + radius + strength + value) || std::fabs(px) + std::fabs(pz) + radius > 1e8f) return {};
    Area a;
    a.x0 = std::max(0, (int)std::ceil((px - radius + size / 2) / cell)); a.x1 = std::min(n - 1, (int)std::floor((px + radius + size / 2) / cell));
    a.z0 = std::max(0, (int)std::ceil((pz - radius + size / 2) / cell)); a.z1 = std::min(n - 1, (int)std::floor((pz + radius + size / 2) / cell));
    if (a.x1 < a.x0 || a.z1 < a.z0) return {};
    std::vector<float> before;
    if (t == Tool::Smooth) before = h;
    for (int z = a.z0; z <= a.z1; z++) for (int x = a.x0; x <= a.x1; x++) {
        const float dx = (float)x * cell - size / 2 - px, dz = (float)z * cell - size / 2 - pz, d = std::sqrt(dx * dx + dz * dz) / radius;
        if (d >= 1) continue;
        const float w = (1 - d * d) * (1 - d * d) * strength;
        const size_t i = (size_t)z * (size_t)n + (size_t)x;
        switch (t) {
            case Tool::Raise: h[i] += w; break;
            case Tool::Lower: h[i] -= w; break;
            case Tool::Roughen: h[i] += w * (noise((float)x * 0.45f, (float)z * 0.45f, 77) + noise((float)x * 0.17f, (float)z * 0.17f, 78)); break;
            case Tool::Flatten: h[i] += (value - h[i]) * std::min(1.0f, w); break;
            case Tool::Smooth: {
                float s = 0; int c = 0;
                for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) if (x + k >= 0 && x + k < n && z + j >= 0 && z + j < n) { s += before[(size_t)(z + j) * (size_t)n + (size_t)(x + k)]; c++; }
                h[i] += (s / (float)c - h[i]) * std::min(1.0f, w);
                break;
            }
            case Tool::Paint: {
                const float k = std::min(1.0f, w);
                int sum = 0;
                for (int c = 0; c < 4; c++) if (c != layer) { uint8_t& p = paint[i * 4 + (size_t)c]; p = (uint8_t)((float)p * (1 - k)); sum += p; }
                paint[i * 4 + (size_t)std::clamp(layer, 0, 3)] = (uint8_t)std::max(0, 255 - sum);
                break;
            }
        }
        h[i] = std::clamp(h[i], -5000.0f, 5000.0f);
    }
    return a;
}

void Terrain::patch(int px, int pz, MeshData& m) const {
    m.verts.clear(); m.idx.clear(); m.skin.clear();
    m.version = nextVersion();
    m.keepBorder = true;
    const float cell = size / (float)(n - 1);
    m.verts.own().reserve((PATCH + 1) * (PATCH + 1) * 8);
    m.bmin = V3(1e9f, 1e9f, 1e9f); m.bmax = V3(-1e9f, -1e9f, -1e9f);
    for (int z = 0; z <= PATCH; z++) for (int x = 0; x <= PATCH; x++) {
        const int gx = px * PATCH + x, gz = pz * PATCH + z;
        const V3 q = normalAt(gx, gz), p((float)gx * cell - size / 2, at(gx, gz), (float)gz * cell - size / 2);
        m.verts.own().insert(m.verts.own().end(), {p.x, p.y, p.z, q.x, q.y, q.z, ((float)gx + 0.5f) / (float)n, ((float)gz + 0.5f) / (float)n});
        m.bmin = V3(std::min(m.bmin.x, p.x), std::min(m.bmin.y, p.y), std::min(m.bmin.z, p.z));
        m.bmax = V3(std::max(m.bmax.x, p.x), std::max(m.bmax.y, p.y), std::max(m.bmax.z, p.z));
    }
    for (int z = 0; z < PATCH; z++) for (int x = 0; x < PATCH; x++) {
        const auto a = (uint32_t)(z * (PATCH + 1) + x), b = a + 1, c = a + PATCH + 1, d = c + 1;
        for (uint32_t i : {a, c, b, b, c, d}) m.idx.own().push_back(i);
    }
}

void Terrain::paintPicture(TextureData& t) const { t.w = t.h = n; t.rgba = paint; t.srgb = false; t.version = nextVersion(); t.name = "layers of a terrain"; }

void Terrain::heightPicture(TextureData& t) const {
    t.w = t.h = n; t.srgb = false; t.version = nextVersion(); t.name = "heights of a terrain";
    t.rgba.resize((size_t)n * (size_t)n * 4);
    const float lo = lowest(), k = 65535 / std::max(1e-3f, highest() - lo);
    for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) {
        const auto v = (uint32_t)std::clamp((at(x, z) - lo) * k + 0.5f, 0.0f, 65535.0f);
        const V3 q = normalAt(x, z);
        uint8_t* o = &t.rgba.own()[((size_t)z * (size_t)n + (size_t)x) * 4];
        o[0] = (uint8_t)(v >> 8); o[1] = (uint8_t)v; o[2] = (uint8_t)((q.x * 0.5f + 0.5f) * 255 + 0.5f); o[3] = (uint8_t)((q.z * 0.5f + 0.5f) * 255 + 0.5f);
    }
}

// ---- file: "VXTERRA1", length of the JSON, the JSON, then packed: heights as differences of 16 bits (high bytes, low bytes), paint by layers
std::vector<uint8_t> Terrain::save() const {
    const float lo = lowest(), range = std::max(1e-3f, highest() - lo);
    const size_t all = (size_t)n * (size_t)n;
    std::string raw(all * 6, 0);
    uint16_t last = 0;
    for (size_t i = 0; i < all; i++) {
        const auto v = (uint16_t)std::clamp((h[i] - lo) / range * 65535 + 0.5f, 0.0f, 65535.0f), d = (uint16_t)(v - last);
        last = v;
        raw[i] = (char)(d >> 8); raw[all + i] = (char)d;
        for (size_t k = 0; k < 4; k++) raw[all * (2 + k) + i] = (char)paint[i * 4 + k];
    }
    const std::string z = vx::deflateRaw(raw, 6);
    Json j = Json::object();
    j.set("points", n); j.set("size", (double)size); j.set("low", (double)lo); j.set("range", (double)range); j.set("packed", (double)z.size());
    Json l = Json::array(), r = Json::array();
    for (int i = 0; i < 4; i++) { l.push(layers[i]); r.push((double)repeat[i]); }
    j.set("layers", l); j.set("repeat", r);
    j.set("grass", (double)grass); j.set("grass_height", (double)grassHeight);
    char c[8];
    const uint32_t q = packColor(grassColor);
    snprintf(c, sizeof c, "#%02x%02x%02x", q & 255, q >> 8 & 255, q >> 16 & 255);
    j.set("grass_color", std::string(c));
    const std::string head = j.dump();
    std::vector<uint8_t> o;
    const char magic[] = "VXTERRA1";
    o.insert(o.end(), magic, magic + 8);
    for (int i = 0; i < 4; i++) o.push_back((uint8_t)(head.size() >> (i * 8)));
    o.insert(o.end(), head.begin(), head.end());
    o.insert(o.end(), z.begin(), z.end());
    return o;
}

bool Terrain::load(const uint8_t* d, size_t len, std::string& err) {
    err = "This is not a terrain";
    if (len < 12 || std::memcmp(d, "VXTERRA1", 8) != 0) return false;
    const size_t head = (size_t)d[8] | (size_t)d[9] << 8 | (size_t)d[10] << 16 | (size_t)d[11] << 24;
    if (head > len - 12) return false;
    Json j;
    try { j = Json::parse(std::string((const char*)d + 12, head)); } catch (std::exception& e) { err = e.what(); return false; }
    const int points = (int)j["points"].num();
    if (points < PATCH + 1 || points > 32 * PATCH + 1 || (points - 1) % PATCH) return false;
    reset(points, (float)j["size"].num(100));
    const size_t all = (size_t)n * (size_t)n, packed = len - 12 - head;
    std::string raw;
    if (!vx::inflateRaw((const char*)d + 12 + head, packed, all * 6, raw)) { err = "The terrain is damaged"; return false; }
    const float lo = (float)j["low"].num(), range = (float)j["range"].num(1);
    if (!std::isfinite(lo) || !std::isfinite(range) || std::fabs(lo) > 1e5f || std::fabs(range) > 1e5f) return false;
    uint16_t v = 0;
    for (size_t i = 0; i < all; i++) {
        v = (uint16_t)(v + ((uint16_t)(uint8_t)raw[i] << 8 | (uint8_t)raw[all + i]));
        h[i] = lo + (float)v / 65535 * range;
        for (size_t k = 0; k < 4; k++) paint[i * 4 + k] = (uint8_t)raw[all * (2 + k) + i];
    }
    for (int i = 0; i < 4; i++) { layers[i] = j["layers"][(size_t)i].str(layers[i]); repeat[i] = std::clamp((float)j["repeat"][(size_t)i].num(4), 0.1f, 1000.0f); }
    grass = std::clamp((float)j["grass"].num(1), 0.0f, 2.0f);
    grassHeight = std::clamp((float)j["grass_height"].num(0.45), 0.02f, 5.0f);
    if (const std::string c = j["grass_color"].str(); c.size() == 7) { const auto q = (uint32_t)std::strtoul(c.c_str() + 1, nullptr, 16); grassColor = {(float)(q >> 16) / 255, (float)(q >> 8 & 255) / 255, (float)(q & 255) / 255, 1}; }
    err.clear();
    return true;
}

}  // namespace vxe
