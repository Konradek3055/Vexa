#include "effects.h"

#include <algorithm>
#include <cmath>

#include "assets.h"

namespace vxe::effects {

namespace {

/** One kind of thing that comes out of an effect. Metres and seconds, for the size 1. */
struct Layer {
    int sheet;
    float rate;                             // per second; of what happens once: how many
    float delay, during;                    // what happens once: when they come
    float life, small, large;               // seconds; size at the beginning and at the end
    float speed, spread;                    // 0: straight up … 1: to all sides; 2: flat along the ground
    float drag, rise, gravity, swirl;       // how fast the air stops it; how fast it goes up in the end; how far the air carries it around
    float inherit, radius, lift;            // of the speed of the object; where it begins: how far around, how high
    Color color;
    float opacity, heat;
    bool tint;                              // takes the colour that was set
};
struct Kind { const char* name; bool once; float light; Color lightColor; std::vector<Layer> layers; };

const std::vector<Kind>& kinds() {
    static const std::vector<Kind> all = {
        {"smoke", false, 0, {}, {
            {Puff::Smoke, 7, 0, 0, 6.5f, 0.55f, 3.2f, 1.1f, 0.16f, 0.5f, 0.75f, 0, 0.5f, 0.1f, 0.1f, 0.1f, {0.42f, 0.42f, 0.43f, 1}, 0.55f, 0, true}}},
        {"steam", false, 0, {}, {
            {Puff::Smoke, 11, 0, 0, 2.4f, 0.25f, 1.6f, 2.2f, 0.14f, 1.2f, 0.5f, 0, 0.25f, 0.1f, 0.05f, 0.05f, {0.94f, 0.95f, 0.97f, 1}, 0.36f, 0, true}}},
        {"fire", false, 1, {1, 0.56f, 0.24f, 1}, {
            {Puff::Fire, 19, 0, 0, 1.25f, 0.55f, 1.1f, 0.9f, 0.14f, 1.2f, 2.3f, 0, 0.14f, 0.1f, 0.26f, 0.2f, {0.2f, 0.19f, 0.18f, 1}, 0.85f, 1, false},
            {Puff::Smoke, 4.5f, 0, 0, 5, 0.9f, 3.4f, 1.3f, 0.12f, 0.6f, 1.1f, 0, 0.45f, 0.1f, 0.15f, 1.9f, {0.24f, 0.235f, 0.23f, 1}, 0.36f, 0, true},
            {Puff::Spark, 8, 0, 0, 2.2f, 0.022f, 0.012f, 1.5f, 0.5f, 0.8f, 1.5f, 0, 0.4f, 0, 0.25f, 0.4f, {1, 0.62f, 0.25f, 1}, 1, 0.9f, false}}},
        {"dust", false, 0, {}, {
            {Puff::Smoke, 9, 0, 0, 3.6f, 0.5f, 2.8f, 0.6f, 0.9f, 1.5f, 0.12f, 0, 0.35f, 0.15f, 0.3f, 0.15f, {0.68f, 0.6f, 0.49f, 1}, 0.34f, 0, true}}},
        {"burnout", false, 0, {}, {
            {Puff::Smoke, 20, 0, 0, 3.6f, 0.35f, 2.9f, 1.5f, 1.2f, 1.9f, 0.3f, 0, 0.4f, 0.12f, 0.12f, 0.12f, {0.9f, 0.9f, 0.92f, 1}, 0.44f, 0, true}}},
        {"sparks", false, 0.12f, {1, 0.7f, 0.35f, 1}, {
            {Puff::Spark, 130, 0, 0, 0.85f, 0.016f, 0.01f, 5.5f, 0.5f, 0.35f, 0, 1, 0, 0.3f, 0.02f, 0, {1, 0.75f, 0.4f, 1}, 1, 1, false}}},
        {"embers", false, 0, {}, {
            {Puff::Spark, 14, 0, 0, 4.5f, 0.02f, 0.012f, 0.5f, 1, 1, 0.55f, 0, 0.9f, 0, 0.8f, 0.1f, {1, 0.55f, 0.2f, 1}, 1, 0.8f, false}}},
        {"explosion", true, 14, {1, 0.62f, 0.3f, 1}, {
            {Puff::Fire, 24, 0, 0.07f, 1.15f, 1, 3, 8, 1, 4.6f, 1.3f, 0, 0.1f, 0, 0.35f, 0.4f, {0.2f, 0.18f, 0.16f, 1}, 0.9f, 1.3f, false},
            {Puff::Smoke, 20, 0.16f, 0.5f, 5.5f, 1.5f, 4.4f, 3.6f, 0.9f, 2, 0.95f, 0, 0.5f, 0, 0.8f, 0.7f, {0.2f, 0.19f, 0.18f, 1}, 0.62f, 0, true},
            {Puff::Smoke, 18, 0.02f, 0.1f, 3, 0.8f, 3, 10, 2, 3.2f, 0.1f, 0, 0.2f, 0, 0.3f, 0.2f, {0.62f, 0.56f, 0.48f, 1}, 0.36f, 0, false},
            {Puff::Spark, 90, 0, 0.05f, 1.5f, 0.03f, 0.014f, 13, 1, 0.5f, 0, 1, 0, 0, 0.2f, 0.3f, {1, 0.7f, 0.35f, 1}, 1, 1.2f, false}}},
        {"impact", true, 0, {}, {
            {Puff::Smoke, 36, 0, 0.1f, 3.3f, 0.5f, 2.7f, 7, 2, 3, 0.12f, 0, 0.3f, 0, 0.5f, 0.12f, {0.68f, 0.6f, 0.49f, 1}, 0.42f, 0, true},
            {Puff::Smoke, 10, 0, 0.16f, 2.8f, 0.5f, 2.2f, 2.8f, 0.4f, 1.8f, 0.1f, 0, 0.3f, 0, 0.5f, 0.1f, {0.68f, 0.6f, 0.49f, 1}, 0.34f, 0, true},
            {Puff::Spark, 45, 0, 0.05f, 0.7f, 0.016f, 0.01f, 6, 1.4f, 0.5f, 0, 1, 0, 0, 0.6f, 0.06f, {1, 0.75f, 0.4f, 1}, 1, 0.9f, false}}},
    };
    return all;
}

/** A number 0 … 1 that belongs to a puff. */
float luck(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 374761393u + b * 668265263u + c * 3266489917u + 0x9E3779B9u;
    h = (h ^ (h >> 15)) * 2246822519u; h = (h ^ (h >> 13)) * 3266489917u; h ^= h >> 16;
    return (float)(h >> 8) / 16777216.0f;
}

Sample at(const Order& o, double t) {
    const std::vector<Sample>& b = o.been;
    if (t <= b.front().t) { Sample s = b.front(); if (o.began && t < b.front().t) s.amount = 0; return s; }
    if (t >= b.back().t) return b.back();
    const auto n = std::upper_bound(b.begin(), b.end(), t, [](double x, const Sample& s) { return x < s.t; });
    const Sample &p = *(n - 1), &q = *n;
    const float x = (float)((t - p.t) / std::max(1e-9, q.t - p.t));
    Sample s;
    s.t = t;
    s.pos = p.pos + (q.pos - p.pos) * x; s.up = p.up + (q.up - p.up) * x;
    s.amount = p.amount + (q.amount - p.amount) * x; s.size = p.size + (q.size - p.size) * x; s.speed = p.speed + (q.speed - p.speed) * x;
    return s;
}

V3 across(V3 a) { return (std::fabs(a.y) < 0.9f ? a.cross(V3(0, 1, 0)) : a.cross(V3(1, 0, 0))).norm(); }

/** Where a puff that began at `born` is now, if it still is. */
void one(const Order& o, const Layer& l, uint32_t id, double born, const Sample& s, std::vector<Puff>& out) {
    const auto r = [&](uint32_t k) { return luck((uint32_t)o.seed, id, k); };
    const float size = std::clamp(s.size, 0.01f, 100.0f), slow = std::sqrt(size) / std::clamp(s.speed, 0.05f, 20.0f);        // large flames move more slowly for their size
    const float life = l.life * slow * (0.75f + 0.5f * r(0)), age = (float)(o.now - born);
    if (age < 0 || age >= life) return;
    const float a = age / slow, x = age / life;               // its own clock
    const V3 up = s.up.len() > 0.01f ? s.up.norm() : V3(0, 1, 0), side = across(up), front = up.cross(side);
    const float turn = r(1) * 6.2831853f;
    const V3 out2 = side * std::cos(turn) + front * std::sin(turn);
    V3 dir;
    if (l.spread <= 1) { const float c = 1 - (1 - std::cos(l.spread * 3.14159265f)) * r(2), q = std::sqrt(std::max(0.0f, 1 - c * c)); dir = up * c + out2 * q; }
    else { const V3 flat(std::cos(turn), 0, std::sin(turn)); const float high = (2.02f - l.spread) * r(2); dir = (flat + V3(0, high, 0)).norm(); }          // along the ground, whatever is up for the object
    const V3 v = dir * (l.speed * (0.55f + 0.9f * r(3)));
    Puff p;
    p.at = s.pos + (side * (r(4) - 0.5f) + front * (r(5) - 0.5f)) * (2 * l.radius * size) + up * (l.lift * size * (l.spread >= 2 ? 0 : 1)) + (l.spread >= 2 ? V3(0, l.lift * size, 0) : V3());
    V3 carried;
    if (l.inherit > 0) { const Sample b = at(o, born - 0.03); carried = (s.pos - b.pos) * (l.inherit / 0.03f); if (carried.len() > 60) carried = V3(); }
    const float ground = o.ground && (l.gravity > 0 || l.spread > 1 || l.rise < 0.2f) ? o.ground(s.pos) : -1e9f;
    if (l.gravity > 0) {                                      // it flies and bounces
        V3 w = v * std::sqrt(size) + carried;
        const float step = 1 / 60.0f;
        for (float t = 0; t < a; t += step) {
            const float d = std::min(step, a - t);
            w.y -= 9.8f * l.gravity * d; w = w * (1 - l.drag * d);
            p.at += w * d;
            if (p.at.y < ground + 0.01f && w.y < 0) { p.at.y = ground + 0.01f; w.y *= -0.3f; w.x *= 0.6f; w.z *= 0.6f; }
        }
        p.along = w * 0.018f;
    } else {
        const float held = (1 - std::exp(-l.drag * a)) / l.drag;
        p.at += v * (held * size) + carried * held + V3(0, l.rise * (a - held) * size, 0);
        if (l.swirl > 0) {
            const float far = l.swirl * size * std::pow(x, 0.75f) * std::min(1.0f, 0.4f + life * 0.15f);
            const auto wave = [&](uint32_t k) { return std::sin(a * (0.7f + 0.9f * r(k)) + r(k + 1) * 6.28f) * 0.65f + std::sin(a * (1.9f + 1.6f * r(k + 2)) + r(k + 3) * 6.28f) * 0.35f - std::sin(r(k + 1) * 6.28f) * 0.65f - std::sin(r(k + 3) * 6.28f) * 0.35f; };
            p.at += V3(wave(10), wave(14) * 0.6f, wave(18)) * far;
        }
        if (l.sheet == Puff::Spark) p.along = (v * (std::exp(-l.drag * a) * size) + V3(0, l.rise * size, 0)) * 0.014f;
    }
    const float grown = (1 - std::exp(-2.6f * x)) / 0.926f;
    p.size = (l.small + (l.large - l.small) * grown) * size * (0.8f + 0.45f * r(6));
    if (l.sheet != Puff::Spark && ground > -1e8f) p.at.y = std::max(p.at.y, ground + p.size * 0.28f);
    p.sheet = l.sheet;
    p.turn = r(7) * 6.2831853f + (r(8) - 0.5f) * 0.5f * a;
    if (l.sheet == Puff::Fire) { p.turn = (r(7) - 0.5f) * 0.7f; p.tall = l.gravity == 0 && l.rise > 1.5f ? 1.25f + 0.5f * r(11) : 1; }          // flames stand upright
    p.age = x;
    p.color = l.color;
    if (l.tint && o.tinted) p.color = {o.tint.r, o.tint.g, o.tint.b, 1};
    const float in = std::min(1.0f, x / (l.sheet == Puff::Smoke ? 0.07f : 0.03f)), gone = std::clamp((1 - x) / (l.sheet == Puff::Spark ? 0.4f : 0.45f), 0.0f, 1.0f);
    p.color.a = l.opacity * in * gone * (o.tinted && l.tint ? o.tint.a : 1);
    p.heat = l.heat * (l.sheet == Puff::Spark ? gone * (0.5f + r(9)) : 1);
    if (r(8) < 0.5f && l.sheet != Puff::Spark) p.size = -p.size;                     // the mirrored picture
    out.push_back(p);
}

}  // namespace

const std::vector<std::string>& names() { static const std::vector<std::string> n = [] { std::vector<std::string> v; for (const Kind& k : kinds()) v.push_back(k.name); return v; }(); return n; }
int find(const std::string& name) { const auto& n = names(); const auto i = std::find(n.begin(), n.end(), name); return i == n.end() ? -1 : (int)(i - n.begin()); }
bool once(int kind) { return kinds()[(size_t)kind].once; }
double lasts(int kind, float size, float speed) {
    double most = 0;
    for (const Layer& l : kinds()[(size_t)kind].layers) most = std::max(most, (double)(l.life * 1.25f * std::sqrt(std::clamp(size, 0.01f, 100.0f)) / std::clamp(speed, 0.05f, 20.0f) + (l.delay + l.during)));
    return most;
}

void puffs(const Order& o, std::vector<Puff>& out, float& light, Color& lightColor) {
    light = 0;
    if (o.been.empty() || o.kind < 0 || o.kind >= (int)kinds().size()) return;
    const Kind& kind = kinds()[(size_t)o.kind];
    lightColor = kind.lightColor;
    float largest = 0.01f, slowest = 20;
    float most = 0;
    bool moves = false;
    for (const Sample& s : o.been) { most = std::max(most, s.amount); moves |= (s.pos - o.been.front().pos).dot(s.pos - o.been.front().pos) > 1e-6f; }
    for (const Sample& s : o.been) { largest = std::max(largest, s.size); slowest = std::min(slowest, s.speed); }
    const double window = lasts(o.kind, largest, slowest);
    const size_t before = out.size();
    if (kind.once) {
        // the moments at which the amount left zero
        std::vector<double> starts;
        if (o.loops) starts.push_back(std::floor(o.now / (window + 0.6)) * (window + 0.6));
        else {
            const std::vector<Sample>& b = o.been;
            if (b.front().amount > 0.001f && b.front().t > o.now - window) starts.push_back(b.front().t);
            for (size_t i = 1; i < b.size(); i++) if (b[i - 1].amount <= 0.001f && b[i].amount > 0.001f && b[i].t > o.now - window && b[i].t <= o.now) starts.push_back(b[i].t);
        }
        for (double t : starts) {
            Sample s = at(o, t);
            s.amount = std::max(at(o, t + 0.2).amount, s.amount);
            const uint32_t which = (uint32_t)std::llround(t * 50) * 4096u;
            uint32_t base = 0;
            for (const Layer& l : kind.layers) {
                const int n = std::min(600, (int)std::lround(l.rate * std::clamp(o.loops ? 1.0f : s.amount, 0.0f, 6.0f)));
                for (int i = 0; i < n && out.size() - before < o.most; i++) one(o, l, which + base + (uint32_t)i, t + (l.delay + l.during * luck((uint32_t)o.seed, base + (uint32_t)i, 77)) * std::sqrt(s.size), s, out);
                base += 1000;
            }
            const float age = (float)(o.now - t) / std::sqrt(std::max(0.05f, s.size));
            if (kind.light > 0 && age >= 0) light += kind.light * s.size * std::min(1.0f, age * 30) * std::exp(-age * 4.2f);
        }
        return;
    }
    // many moments could give a puff; more of them do when more comes out, or when the object is fast and leaves a long trail
    constexpr double ROOM = 30;
    uint32_t base = 0;
    for (const Layer& l : kind.layers) {
        base += 1u << 24;
        const double every = 1 / (l.rate * ROOM);
        const double from = o.now - l.life * 1.25 * std::sqrt(largest) / std::max(0.05f, slowest);
        for (long long i = (long long)std::ceil(from / every); (double)i * every <= o.now && out.size() - before < o.most; i++) {
            const uint32_t id = base + (uint32_t)(i & 0xffffff);
            const float turn = (float)((id * 2654435769u) >> 8) / 16777216.0f;          // evenly spread, without clumps and gaps
            if (turn >= most * (moves ? 26.0f : 1.0f) / (float)ROOM) continue;
            const double born = ((double)i + luck((uint32_t)o.seed, id, 70)) * every;
            if (born > o.now) continue;
            const Sample s = at(o, born);
            if (s.amount <= 0) continue;
            const Sample b = at(o, born - 0.05);
            const float fast = l.sheet == Puff::Spark ? 0 : (s.pos - b.pos).len() / 0.05f / std::max(0.05f, l.small * s.size);
            const float share = s.amount * (1 + std::min(25.0f, fast * 2.2f / l.rate)) / (float)ROOM;
            if (turn < share) one(o, l, id, born, s, out);
        }
    }
    if (kind.light > 0) {
        const Sample s = at(o, o.now);
        const float t = (float)std::fmod(o.now, 1000.0) + (float)(o.seed % 97);
        light = kind.light * std::min(s.amount, 3.0f) * s.size * (0.82f + 0.1f * std::sin(t * 11.3f) + 0.07f * std::sin(t * 23.7f + 1) + 0.05f * std::sin(t * 37.1f + 2));
    }
}

bool sheets(const std::vector<uint8_t> (&files)[3], TextureData& a, TextureData& b) {
    TextureData in[3];
    std::string e;
    for (int i = 0; i < 3; i++) if (!assets::decodeImage(files[i], in[i], e) || in[i].w != in[0].w || in[i].h != in[0].h) return false;
    a.w = b.w = in[0].w; a.h = b.h = in[0].h;
    a.srgb = b.srgb = false;
    a.rgba.resize(in[0].rgba.size()); b.rgba.resize(in[0].rgba.size());
    for (size_t i = 0; i < a.rgba.size(); i += 4) {
        for (size_t k = 0; k < 3; k++) { a.rgba.own()[i + k] = in[0].rgba.own()[i + k]; b.rgba.own()[i + k] = in[1].rgba.own()[i + k]; }
        a.rgba.own()[i + 3] = in[2].rgba.own()[i]; b.rgba.own()[i + 3] = in[2].rgba.own()[i + 1];
    }
    return true;
}

}  // namespace vxe::effects
