#include "particles.h"

#include <algorithm>
#include <cmath>

#include "../core/parallel.h"

namespace vxe {

namespace {
struct Dice {
    uint32_t s;
    explicit Dice(uint32_t seed) : s(seed * 2654435761u ^ 0x9E3779B9u) { next(); next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float operator()() { return (float)(next() >> 8) / 16777216.0f; }
    float among(const float (&r)[2]) { return r[0] + (r[1] - r[0]) * (*this)(); }
    V3 ball() { for (int i = 0; i < 16; i++) { const V3 v((*this)() * 2 - 1, (*this)() * 2 - 1, (*this)() * 2 - 1); if (const float l = v.dot(v); l <= 1 && l > 1e-4f) return v; } return V3(0, 1, 0); }
};

/** A wind that turns everywhere and gathers nowhere (Arnold, Beltrami and Childress), in two sizes. */
V3 eddies(V3 p, float t) {
    // bows of parabolas for the sine: nobody sees the difference in a wind, and there are twelve of them for every particle
    const auto wave = [](float x) { x *= 0.15915494f; x -= std::floor(x + 0.5f); return 8 * x - 16 * x * std::fabs(x); };
    const auto flow = [&](V3 q) { constexpr float QUARTER = 1.5707963f; return V3(wave(q.z) + wave(q.y + QUARTER), wave(q.x) + wave(q.z + QUARTER), wave(q.y) + wave(q.x + QUARTER)); };
    const V3 a = flow(p * 2.1f + V3(t * 0.31f, t * 0.23f, -t * 0.27f));
    const V3 r(p.x * 0.8f + p.z * 0.6f, p.y, p.z * 0.8f - p.x * 0.6f);
    return (a + flow(r * 4.7f + V3(-t * 0.61f, t * 0.53f, t * 0.47f)) * 0.55f) * 0.6f;
}
}  // namespace

void ParticleCloud::run(const ParticleKind& k, const Source& s, double now, bool warm, const std::function<bool(V3, V3, float, V3&, V3&)>& meets) {
    const double gap = now - at;
    if (at < 0 || gap < 0 || gap > 0.5) {
        all.clear();
        carry = 0; born = 0; given = false; over = false;
        last = s;
        at = now;
        if (!warm) return;
        const double before = std::min((double)k.life[1], 12.0);
        const int steps = (int)std::ceil(before * 20);
        for (int i = 0; i < steps; i++) step(k, s, s, (float)(before / steps), now - before + before * (i + 1) / steps, meets);
        return;
    }
    if (gap <= 0) return;
    const int steps = std::max(1, (int)std::ceil(gap * 30));
    for (int i = 0; i < steps; i++) {
        const auto mix = [&](float u) { Source m = s; m.pos = last.pos + (s.pos - last.pos) * u; return m; };
        step(k, mix((float)i / (float)steps), mix((float)(i + 1) / (float)steps), (float)(gap / steps), at + gap * (i + 1) / steps, meets);
    }
    last = s;
    at = now;
}

void ParticleCloud::step(const ParticleKind& k, const Source& from, const Source& to, float dt, double now, const std::function<bool(V3, V3, float, V3&, V3&)>& meets) {
    const V3 moved = to.pos - from.pos;
    const float slow = std::exp(-k.drag * dt);
    const auto one = [&](size_t i) {
        One& p = all[i];
        p.age += dt;
        if (p.age >= p.life) return;
        V3 a(0, -k.gravity, 0);
        if (k.turbulence > 0) a = a + eddies(p.pos * (1 / k.scale), (float)now) * k.turbulence;
        if (k.swirl != 0 || k.pull != 0) {
            const V3 d = p.pos - to.pos, flat = d - to.up * d.dot(to.up);
            a = a + to.up.cross(flat) * k.swirl - d * k.pull;
        }
        p.vel = (p.vel + a * dt - k.wind) * slow + k.wind;
        p.pos = p.pos + p.vel * dt + (k.follow ? moved : V3());
        p.turn += p.spin * dt;
    };
    if (all.size() > 12000) {
        constexpr size_t PIECE = 4000;
        parallelFor((all.size() + PIECE - 1) / PIECE, [&](size_t c) { for (size_t i = c * PIECE, e = std::min(all.size(), i + PIECE); i < e; i++) one(i); });
    } else for (size_t i = 0; i < all.size(); i++) one(i);
    all.erase(std::remove_if(all.begin(), all.end(), [](const One& p) { return p.age >= p.life; }), all.end());
    if (k.collide && !all.empty()) {
        // each is asked for the way it takes until its next turn comes: a few thousand questions in a frame, however many there are
        const size_t ask = std::min<size_t>(all.size(), 2500);
        const float ahead = std::ceil((float)all.size() / (float)ask) * dt;
        for (size_t i = 0; i < ask; i++) {
            One& p = all[turn++ % all.size()];
            const float v = p.vel.len();
            V3 hit, n;
            if (v < 0.05f || !meets(p.pos - p.vel * (0.02f / v), p.vel * (1 / v), v * ahead + 0.04f, hit, n)) continue;
            const float in = p.vel.dot(n);
            if (in >= 0) continue;
            const V3 along = p.vel - n * in;
            p.vel = along * (1 - k.grip) - n * (in * k.bounce);
            p.pos = hit + n * 0.01f;
            p.spin *= 1 - k.grip;
        }
        if (turn > (1u << 30)) turn = 0;
    }
    // ---- new ones
    int fresh = 0;
    if (k.once()) {
        if (!given && to.amount > 0) { fresh = (int)((float)k.count * to.amount); given = true; }
        if (to.amount <= 0) given = false;
        over = given && all.empty() && !fresh;
    } else {
        carry += k.rate * to.amount * dt;
        fresh = (int)carry;
        carry -= (float)fresh;
    }
    fresh = std::min(fresh, std::max(0, k.most - (int)all.size()));
    const V3 up = to.up, right = to.right, front = right.cross(up);
    const auto turned = [&](V3 v) { return right * v.x + up * v.y + front * v.z; };
    for (int i = 0; i < fresh; i++) {
        Dice d(seed * 7919u + born++);
        One p;
        p.seed = d.next();
        const V3 b = d.ball(), e = k.extent * to.size;
        V3 o, go = k.way.norm();
        switch (k.shape) {
            case ParticleKind::Sphere: o = V3(b.x * e.x, b.y * e.y, b.z * e.z); break;
            case ParticleKind::Box: o = V3((d() - 0.5f) * e.x, (d() - 0.5f) * e.y, (d() - 0.5f) * e.z); break;
            case ParticleKind::Disc: case ParticleKind::Ring: { const float a = d() * 6.2831853f, r = k.shape == ParticleKind::Ring ? 1 : std::sqrt(d()); o = V3(std::cos(a) * r * e.x, 0, std::sin(a) * r * e.z); break; }
            case ParticleKind::Cone: { const float a = d() * 6.2831853f, r = std::sqrt(d()); o = V3(std::cos(a) * r * e.x, 0, std::sin(a) * r * e.z); go = (go + V3(std::cos(a) * r, 0, std::sin(a) * r) * k.spread).norm(); break; }
            default: break;
        }
        if (k.shape != ParticleKind::Cone) go = (go * (1 - k.spread) + b.norm() * k.spread).norm();
        const float u = d();                                    // somewhere on the way of the source, and some time of this step ago
        p.vel = turned(go) * (d.among(k.speed) * to.speed);
        p.pos = from.pos + moved * u + turned(o) + p.vel * (dt * (1 - u));
        p.life = std::max(0.02f, d.among(k.life));
        p.age = dt * (1 - u);
        p.turn = d() * 6.2831853f;
        p.spin = d.among(k.spin) * (d() < 0.5f ? -1.0f : 1.0f);
        p.size = (0.75f + 0.5f * d()) * to.size;
        all.push_back(p);
    }
}

}  // namespace vxe
