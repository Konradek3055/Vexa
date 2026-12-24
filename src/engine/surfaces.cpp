// Textures that the engine makes itself: grass, rock, dirt, sand, snow, gravel, moss, bricks, planks, concrete, metal, tiles, fabric, bark.
// They repeat without a seam. The alpha channel holds the height of the surface: terrain mixes its layers by it and gets its bumps from it.
#include <algorithm>
#include <cmath>
#include <functional>

#include "engine.h"

namespace vxe {

namespace {

constexpr int N = 512;

uint32_t hash(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float unit(uint32_t h) { return (float)(h & 0xFFFFFF) / 16777215.0f; }
float smooth(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3 - 2 * x); }
float mix(float a, float b, float t) { return a + (b - a) * t; }

/** Smooth noise of `cells` × `cells` that repeats; u, v in 0 … 1. */
float noise(float u, float v, int cx, int cy, uint32_t seed) {
    const float x = u * (float)cx, y = v * (float)cy;
    const int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float fx = x - (float)ix, fy = y - (float)iy;
    fx = fx * fx * fx * (fx * (fx * 6 - 15) + 10); fy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    auto at = [&](int i, int j) { return unit(hash(((ix + i) % cx + cx) % cx, ((iy + j) % cy + cy) % cy, seed)); };
    return mix(mix(at(0, 0), at(1, 0), fx), mix(at(0, 1), at(1, 1), fx), fy);
}
float fbm(float u, float v, int cells, int octaves, uint32_t seed, float keep = 0.5f) {
    float s = 0, a = 1, n = 0;
    for (int i = 0; i < octaves; i++) { s += a * noise(u, v, cells, cells, seed + (uint32_t)i * 17); n += a; a *= keep; cells *= 2; }
    return s / n;
}
/** Distances to the nearest and to the second point, and the number of the nearest. */
struct Cell { float a, b; uint32_t id; };
Cell cells(float u, float v, int n, uint32_t seed) {
    const float x = u * (float)n, y = v * (float)n;
    const int ix = (int)std::floor(x), iy = (int)std::floor(y);
    Cell c{9, 9, 0};
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        const uint32_t h = hash(((ix + i) % n + n) % n, ((iy + j) % n + n) % n, seed);
        const float dx = (float)(ix + i) + unit(h) - x, dy = (float)(iy + j) + unit(h * 2654435761u >> 3) - y, d = std::sqrt(dx * dx + dy * dy);
        if (d < c.a) { c.b = c.a; c.a = d; c.id = h; } else c.b = std::min(c.b, d);
    }
    return c;
}

struct Px { float r, g, b, h; };
Px blend(Px a, Px b, float t) { return {mix(a.r, b.r, t), mix(a.g, b.g, t), mix(a.b, b.b, t), mix(a.h, b.h, t)}; }
Px times(Px a, float k) { return {a.r * k, a.g * k, a.b * k, a.h}; }

using Maker = std::function<Px(float, float)>;

const std::pair<const char*, Maker> SURFACES[] = {
    {"grass", [](float u, float v) {
        // many short strokes in all directions over dark ground
        const float big = fbm(u, v, 4, 4, 1);
        float h = 0;
        for (int k = 0; k < 4; k++) {
            const float a = (float)k * 0.785f + 0.3f, s = noise(u + noise(u, v, 16, 16, 7) * 0.02f, v, k % 2 ? 128 : 24, k % 2 ? 24 : 128, 20u + (uint32_t)k) * 0.7f + noise(u + v * std::round(std::tan(a) * 0), v, 96, 96, 30u + (uint32_t)k) * 0.3f;
            h = std::max(h, s);
        }
        h = std::clamp(h * 1.15f - 0.15f, 0.0f, 1.0f);
        const Px dark{0.13f, 0.17f, 0.06f, h}, light{0.36f, 0.45f, 0.17f, h}, dry{0.48f, 0.47f, 0.24f, h};
        return blend(blend(dark, light, h * h), dry, smooth(0.5f, 0.85f, big) * 0.2f);
    }},
    {"rock", [](float u, float v) {
        const float w = fbm(u, v, 4, 5, 3), ridge = 1 - std::fabs(fbm(u + w * 0.12f, v, 6, 6, 5, 0.55f) * 2 - 1), crack = cells(u + w * 0.05f, v + w * 0.07f, 5, 9).b - cells(u + w * 0.05f, v + w * 0.07f, 5, 9).a;
        const float fine = fbm(u, v, 32, 4, 6), h = std::clamp(ridge * 0.55f + fine * 0.3f + smooth(0, 0.12f, crack) * 0.25f - 0.1f, 0.0f, 1.0f);
        const Px a{0.30f, 0.28f, 0.26f, h}, b{0.56f, 0.53f, 0.49f, h}, c{0.45f, 0.38f, 0.30f, h};
        return times(blend(blend(a, b, h), c, smooth(0.5f, 0.75f, w) * 0.5f), 0.75f + 0.25f * smooth(0, 0.08f, crack));
    }},
    {"dirt", [](float u, float v) {
        const float big = fbm(u, v, 5, 5, 11), fine = fbm(u, v, 40, 4, 12);
        const Cell s = cells(u, v, 22, 13);
        const float stone = unit(s.id) > 0.72f ? smooth(0.42f, 0.25f, s.a) : 0, h = std::clamp(big * 0.45f + fine * 0.35f + stone * 0.35f, 0.0f, 1.0f);
        const Px a{0.24f, 0.17f, 0.11f, h}, b{0.45f, 0.34f, 0.23f, h}, c{0.50f, 0.46f, 0.40f, h};
        return blend(blend(a, b, big * 0.5f + fine * 0.5f), c, stone * 0.8f);
    }},
    {"sand", [](float u, float v) {
        const float w = fbm(u, v, 3, 3, 15), wave = 0.5f + 0.5f * std::sin((v * 14 + w * 2.2f) * 6.2831853f), fine = noise(u, v, 256, 256, 16);
        const float h = std::clamp(wave * 0.55f + fbm(u, v, 8, 4, 17) * 0.3f + fine * 0.15f, 0.0f, 1.0f);
        return blend(Px{0.66f, 0.54f, 0.37f, h}, Px{0.86f, 0.76f, 0.57f, h}, h * 0.7f + fine * 0.3f);
    }},
    {"snow", [](float u, float v) {
        const float h = std::clamp(fbm(u, v, 4, 6, 19) * 0.9f + noise(u, v, 256, 256, 21) * 0.1f, 0.0f, 1.0f);
        return blend(Px{0.80f, 0.85f, 0.92f, h}, Px{0.96f, 0.97f, 0.99f, h}, smooth(0.25f, 0.65f, h));
    }},
    {"gravel", [](float u, float v) {
        const Cell a = cells(u, v, 18, 23), b = cells(u + 0.31f, v + 0.17f, 34, 24);
        const float ha = smooth(0.0f, 0.35f, a.b - a.a), hb = smooth(0.0f, 0.3f, b.b - b.a) * 0.6f, h = std::max(ha, hb);
        const float t = unit(ha > hb ? a.id : b.id), f = fbm(u, v, 48, 3, 25);
        return times(blend(Px{0.34f, 0.32f, 0.30f, h}, Px{0.64f, 0.60f, 0.54f, h}, t), (0.35f + 0.65f * h) * (0.8f + 0.4f * f));
    }},
    {"moss", [](float u, float v) {
        const float big = fbm(u, v, 6, 5, 27), fine = fbm(u, v, 64, 3, 28), h = std::clamp(big * 0.6f + fine * 0.5f - 0.05f, 0.0f, 1.0f);
        return blend(Px{0.12f, 0.17f, 0.06f, h}, Px{0.40f, 0.50f, 0.16f, h}, smooth(0.25f, 0.8f, h));
    }},
    {"bricks", [](float u, float v) {
        const float rows = 12, y = v * rows, row = std::floor(y), x = u * 6 + (std::fmod(row, 2.0f) < 0.5f ? 0.0f : 0.5f), wob = (fbm(u, v, 24, 3, 31) - 0.5f) * 0.06f;
        const float fx = std::fabs(x - std::floor(x) - 0.5f) * 2, fy = std::fabs(y - row - 0.5f) * 2, in = smooth(0.98f, 0.91f, fx + wob) * smooth(0.93f, 0.80f, fy + wob);
        const uint32_t id = hash(((int)std::floor(x) % 6 + 6) % 6, (int)row, 33);
        const float f = fbm(u, v, 40, 4, 32), h = std::clamp(in * (0.7f + f * 0.3f), 0.0f, 1.0f);
        return blend(times(Px{0.62f, 0.59f, 0.54f, h}, 0.7f + 0.4f * f), times(blend(Px{0.42f, 0.17f, 0.11f, h}, Px{0.62f, 0.30f, 0.19f, h}, unit(id)), 0.75f + 0.5f * f), in);
    }},
    {"planks", [](float u, float v) {
        const float n = 6, x = u * n, i = std::floor(x), fx = x - i, shift = unit(hash((int)i, 3, 41));
        const float grain = fbm(u * 1.0f + noise(u, v, 6, 4, 43) * 0.03f, v * 1.0f, 1, 1, 42) * 0 + noise(u + noise(u, v, 8, 6, 44) * 0.02f, v, 96, 4, 45) * 0.6f + noise(u, v, 220, 10, 46) * 0.4f;
        const float gap = smooth(0.0f, 0.03f, fx) * smooth(1.0f, 0.97f, fx) * smooth(0.0f, 0.006f, std::fabs(v - shift)), h = std::clamp(gap * (0.75f + grain * 0.25f), 0.0f, 1.0f);
        return times(blend(Px{0.33f, 0.21f, 0.12f, h}, Px{0.62f, 0.44f, 0.27f, h}, grain * 0.65f + shift * 0.35f), 0.35f + 0.65f * gap);
    }},
    {"concrete", [](float u, float v) {
        const float big = fbm(u, v, 3, 5, 51), fine = fbm(u, v, 64, 3, 52);
        const Cell p = cells(u, v, 30, 53);
        const float pit = unit(p.id) > 0.85f ? smooth(0.18f, 0.05f, p.a) : 0, h = std::clamp(0.7f + fine * 0.3f - pit * 0.6f, 0.0f, 1.0f);
        return times(blend(Px{0.46f, 0.46f, 0.45f, h}, Px{0.66f, 0.65f, 0.63f, h}, big * 0.7f + fine * 0.3f), 1 - pit * 0.4f);
    }},
    {"metal", [](float u, float v) {
        const float brush = noise(u, v, 4, 256, 61) * 0.6f + noise(u, v, 8, 128, 62) * 0.4f, rust = smooth(0.56f, 0.72f, fbm(u, v, 5, 6, 63)), h = std::clamp(0.6f + brush * 0.15f + rust * 0.25f * fbm(u, v, 60, 2, 64), 0.0f, 1.0f);
        return blend(times(Px{0.60f, 0.61f, 0.63f, h}, 0.85f + brush * 0.25f), times(Px{0.42f, 0.22f, 0.11f, h}, 0.6f + fbm(u, v, 40, 3, 65) * 0.8f), rust);
    }},
    {"tiles", [](float u, float v) {
        const float n = 6, x = u * n, y = v * n, fx = std::fabs(x - std::floor(x) - 0.5f) * 2, fy = std::fabs(y - std::floor(y) - 0.5f) * 2, in = smooth(0.97f, 0.93f, std::max(fx, fy)), f = fbm(u, v, 12, 5, 71);
        const float t = unit(hash((int)x, (int)y, 72)), h = std::clamp(in * 0.95f + 0.05f * f, 0.0f, 1.0f);
        return blend(Px{0.45f, 0.44f, 0.42f, h}, times(Px{0.80f, 0.77f, 0.71f, h}, 0.82f + 0.13f * t + 0.12f * f), in);
    }},
    {"fabric", [](float u, float v) {
        const float a = 0.5f + 0.5f * std::sin(u * 6.2831853f * 64), b = 0.5f + 0.5f * std::sin(v * 6.2831853f * 64), over = std::fmod(std::floor(u * 64) + std::floor(v * 64), 2.0f) < 0.5f ? a : b;
        const float f = fbm(u, v, 24, 3, 81), h = std::clamp(over * 0.8f + f * 0.2f, 0.0f, 1.0f);
        return times(Px{0.78f, 0.76f, 0.72f, h}, 0.55f + 0.45f * h);
    }},
    {"bark", [](float u, float v) {
        const float w = fbm(u, v, 4, 3, 91), r = 1 - std::fabs(noise(u + w * 0.08f, v, 26, 9, 92) * 2 - 1), f = fbm(u, v, 48, 3, 93), h = std::clamp(smooth(0.2f, 0.9f, r) * 0.8f + f * 0.25f, 0.0f, 1.0f);
        return blend(Px{0.13f, 0.09f, 0.06f, h}, Px{0.46f, 0.36f, 0.27f, h}, h);
    }},
};

}  // namespace

const std::vector<std::string>& surfaceNames() {
    static const std::vector<std::string> n = [] { std::vector<std::string> v; for (auto& [k, f] : SURFACES) { (void)f; v.push_back(k); } return v; }();
    return n;
}

bool makeSurface(const std::string& name, bool normals, TextureData& out) {
    for (auto& [k, make] : SURFACES) {
        if (name != k) continue;
        out.w = out.h = N;
        out.name = name;
        out.rgba.resize((size_t)N * N * 4);
        std::vector<float> h(normals ? (size_t)N * N : 0);
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            const Px p = make(((float)x + 0.5f) / N, ((float)y + 0.5f) / N);
            const size_t i = (size_t)y * N + (size_t)x;
            if (normals) { h[i] = p.h; continue; }
            const float c[4] = {p.r, p.g, p.b, p.h};
            for (size_t j = 0; j < 4; j++) out.rgba.own()[i * 4 + j] = (uint8_t)(std::clamp(c[j], 0.0f, 1.0f) * 255 + 0.5f);
        }
        if (normals) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            auto at = [&](int i, int j) { return h[(size_t)((y + j) & (N - 1)) * N + (size_t)((x + i) & (N - 1))]; };
            const V3 n = V3((at(-1, 0) - at(1, 0)) * 3, (at(0, 1) - at(0, -1)) * 3, 1).norm();
            uint8_t* o = &out.rgba.own()[((size_t)y * N + (size_t)x) * 4];
            o[0] = (uint8_t)((n.x * 0.5f + 0.5f) * 255 + 0.5f); o[1] = (uint8_t)((n.y * 0.5f + 0.5f) * 255 + 0.5f); o[2] = (uint8_t)((n.z * 0.5f + 0.5f) * 255 + 0.5f); o[3] = (uint8_t)(h[(size_t)y * N + (size_t)x] * 255 + 0.5f);
        }
        out.srgb = !normals; out.deep = normals;
        return true;
    }
    return false;
}

}  // namespace vxe
