// Looks: what a film stock and a colourist do to a picture after it was developed. A look is a table of 32 × 32 × 32 colours, made here by name or read from a .cube
// file (the format every editing program writes).
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "engine.h"

namespace vxe {

namespace {

constexpr int N = 32;

float luma(V3 c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; }
V3 mix(V3 a, V3 b, float t) { return a + (b - a) * t; }
V3 each(V3 c, float (*f)(float, float), float k) { return {f(c.x, k), f(c.y, k), f(c.z, k)}; }
/** A soft S: k 0 leaves it, 1 is strong. */
float bend(float x, float k) { const float s = x * x * (3 - 2 * x); return x + (s - x) * k; }
float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
V3 rich(V3 c, float k) { const float l = luma(c); return V3(l, l, l) + (c - V3(l, l, l)) * k; }
/** Colours the dark and the bright parts differently, without changing how bright they are. */
V3 split(V3 c, V3 dark, V3 light, float k) {
    const float l = luma(c), d = (1 - smooth(0.0f, 0.55f, l)) * k, h = smooth(0.4f, 1.0f, l) * k;
    const V3 o = c + (dark - V3(1, 1, 1) * luma(dark)) * (d * (0.25f + l)) + (light - V3(1, 1, 1) * luma(light)) * (h * 0.6f);
    return o + V3(1, 1, 1) * (l - luma(o));
}
/** The black of a print is not black, its white not white. */
V3 print(V3 c, float lift, float top) { return c * (top - lift) + V3(lift, lift, lift); }
/** How much a colour is like the one of a face in the sun. */
float skin(V3 c) { const float m = std::max({c.x, c.y, c.z}), d = m - std::min({c.x, c.y, c.z}); return d < 1e-4f || c.x < m ? 0 : std::clamp(1 - std::fabs((c.y - c.z) / d - 0.45f) * 2.2f, 0.0f, 1.0f) * std::min(1.0f, d * 4); }

struct Look { const char* name; V3 (*make)(V3); };
const Look LOOKS[] = {
    {"cinema", [](V3 c) { c = split(c, {0.10f, 0.42f, 0.62f}, {1.0f, 0.70f, 0.42f}, 0.22f); c = each(c, bend, 0.28f); return print(rich(c, 0.94f), 0.018f, 0.985f); }},
    {"blockbuster", [](V3 c) { const float s = skin(c); V3 o = split(c, {0.0f, 0.45f, 0.75f}, {1.0f, 0.62f, 0.25f}, 0.5f); o = mix(o, c * V3(1.06f, 1.0f, 0.92f), s * 0.7f); return print(rich(each(o, bend, 0.5f), 1.02f), 0.01f, 1); }},
    {"golden", [](V3 c) { c = c * V3(1.07f, 1.01f, 0.86f); c = split(c, {0.55f, 0.32f, 0.30f}, {1.0f, 0.82f, 0.45f}, 0.3f); return print(each(c, bend, 0.15f), 0.03f, 0.99f); }},
    {"nordic", [](V3 c) { c = rich(c, 0.62f) * V3(0.95f, 1.0f, 1.06f); c = split(c, {0.25f, 0.42f, 0.62f}, {0.85f, 0.95f, 1.0f}, 0.3f); return each(c, bend, 0.35f); }},
    {"faded", [](V3 c) { c = split(rich(c, 0.78f), {0.18f, 0.40f, 0.36f}, {1.0f, 0.88f, 0.62f}, 0.4f); return print(each(c, bend, 0.1f), 0.075f, 0.94f); }},
    {"bleach", [](V3 c) { const float l = luma(c); c = mix(c, V3(l, l, l), 0.55f); return each(c, bend, 0.85f); }},
    {"noir", [](V3 c) { const float l = std::clamp(c.x * 0.34f + c.y * 0.56f + c.z * 0.10f, 0.0f, 1.0f), v = bend(l, 0.75f); return print(V3(v, v, v) * V3(1.0f, 0.995f, 0.98f), 0.008f, 1); }},
    {"night", [](V3 c) { c = rich(c, 0.5f) * V3(0.52f, 0.68f, 0.98f); return each(c, bend, 0.2f); }},
    {"vivid", [](V3 c) { return each(rich(c, 1.28f), bend, 0.25f); }},
};

}  // namespace

const std::vector<std::string>& lookNames() {
    static const std::vector<std::string> n = [] { std::vector<std::string> v; for (const Look& l : LOOKS) v.push_back(l.name); return v; }();
    return n;
}

static void write(TextureData& out, const std::string& name, const std::function<V3(V3)>& f) {
    out.w = N * N; out.h = N; out.name = name; out.srgb = false;
    out.rgba.assign((size_t)N * N * N * 4, 255);
    for (int b = 0; b < N; b++) for (int g = 0; g < N; g++) for (int r = 0; r < N; r++) {
        const V3 c = f({(float)r / (N - 1), (float)g / (N - 1), (float)b / (N - 1)});
        uint8_t* p = &out.rgba.own()[((size_t)g * N * N + (size_t)b * N + (size_t)r) * 4];
        const float v[3] = {c.x, c.y, c.z};
        for (int i = 0; i < 3; i++) p[i] = (uint8_t)(std::clamp(v[i], 0.0f, 1.0f) * 255 + 0.5f);
    }
}

bool makeLook(const std::string& name, TextureData& out) {
    for (const Look& l : LOOKS) if (name == l.name) { write(out, name, l.make); return true; }
    return false;
}

bool readLook(const std::vector<uint8_t>& file, TextureData& out, std::string& err) {
    const std::string s(file.begin(), file.end());
    int size = 0;
    float lo[3] = {0, 0, 0}, hi[3] = {1, 1, 1};
    std::vector<V3> t;
    for (size_t i = 0; i < s.size();) {
        size_t e = s.find('\n', i);
        if (e == std::string::npos) e = s.size();
        const std::string line = s.substr(i, e - i);
        i = e + 1;
        const size_t a = line.find_first_not_of(" \t\r");
        if (a == std::string::npos || line[a] == '#') continue;
        const auto numbers = [&](size_t from, float* v) { const char* p = line.c_str() + from; for (int k = 0; k < 3; k++) { char* q = nullptr; v[k] = std::strtof(p, &q); if (q == p || !std::isfinite(v[k])) return false; p = q; } return true; };
        if (line.compare(a, 11, "LUT_3D_SIZE") == 0) { size = std::atoi(line.c_str() + a + 11); if (size < 2 || size > 128) { err = "a table of this size cannot be read"; return false; } }
        else if (line.compare(a, 11, "LUT_1D_SIZE") == 0) { err = "this .cube file has only curves (1D), a 3D table is needed"; return false; }
        else if (line.compare(a, 10, "DOMAIN_MIN") == 0) numbers(a + 10, lo);
        else if (line.compare(a, 10, "DOMAIN_MAX") == 0) numbers(a + 10, hi);
        else if (float v[3]; numbers(a, v)) { if (t.size() < (size_t)128 * 128 * 128) t.push_back({v[0], v[1], v[2]}); }
    }
    if (!size || t.size() != (size_t)size * (size_t)size * (size_t)size) { err = "this is not a whole .cube table"; return false; }
    write(out, "look", [&](V3 c) {
        const float v[3] = {c.x, c.y, c.z};
        int at[3];
        float part[3];
        for (int k = 0; k < 3; k++) { const float x = std::clamp((v[k] - lo[k]) / std::max(hi[k] - lo[k], 1e-6f), 0.0f, 1.0f) * (float)(size - 1); at[k] = std::min((int)x, size - 2); part[k] = x - (float)at[k]; }
        V3 o;
        for (int k = 0; k < 8; k++) {
            const int r = at[0] + (k & 1), g = at[1] + (k >> 1 & 1), b = at[2] + (k >> 2);
            o += t[(size_t)(b * size + g) * (size_t)size + (size_t)r] * ((k & 1 ? part[0] : 1 - part[0]) * (k >> 1 & 1 ? part[1] : 1 - part[1]) * (k >> 2 ? part[2] : 1 - part[2]));
        }
        return o;
    });
    return true;
}

}  // namespace vxe
