#include "liquids.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>

#if defined(__SSE2__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace vxe {

/** Numbers too small to matter are nothing: with them a processor is ten times slower. For one thread, and as it was afterwards. */
struct NoCrumbs {
#if defined(__SSE2__) || defined(_M_X64)
    unsigned was = _mm_getcsr();
    NoCrumbs() { _mm_setcsr(was | 0x8040); }
    ~NoCrumbs() { _mm_setcsr(was); }
#elif defined(__aarch64__)
    uint64_t was = 0;
    NoCrumbs() { __asm__ volatile("mrs %0, fpcr" : "=r"(was)); const uint64_t now = was | (1ull << 24); __asm__ volatile("msr fpcr, %0" : : "r"(now)); }
    ~NoCrumbs() { __asm__ volatile("msr fpcr, %0" : : "r"(was)); }
#endif
};

constexpr float SLEEP = 0.7f;               // seconds of rest after which a drop sleeps
constexpr size_t NEAR = 64;                 // at most so many neighbours
constexpr uint32_t UNKNOWN = ~0u;
constexpr float REACH = 1.8f;              // how far a drop feels the others, in distances between drops

/** Threads that go through the parts of a step together. They stay, and sleep between two steps: making new ones for every picture would take as long as a small pool. */
class Crew {
public:
    explicit Crew(int n) { for (int i = 0; i < n; i++) hands.emplace_back([this, i] { live(i); }); }
    ~Crew() { { const std::lock_guard<std::mutex> g(door); quit = true; } bell.notify_all(); for (std::thread& t : hands) t.join(); }
    int size() const { return (int)hands.size(); }
    int many = 1;
    /** This one and n - 1 of the others do the same. */
    void go(int n, const std::function<void()>& f) {
        many = std::min(n, size() + 1);
        if (many > 1) { { const std::lock_guard<std::mutex> g(door); job = &f; left = many - 1; turn++; } bell.notify_all(); }
        f();
        if (many > 1) { std::unique_lock<std::mutex> g(door); home.wait(g, [&] { return left == 0; }); job = nullptr; }
    }
    /** Everyone calls it with the same numbers; comes back when all pieces are done. */
    template <class F> void all(size_t n, size_t piece, F&& f) {
        for (size_t i; (i = next.fetch_add(piece, std::memory_order_relaxed)) < n;) for (size_t k = i, e = std::min(n, i + piece); k < e; k++) f(k);
        meet([&] { next.store(0, std::memory_order_relaxed); });
    }
    /** One does it while the others wait. */
    template <class F> void one(F&& f) { meet(f); }

private:
    void live(int i) {
        unsigned seen = 0;
        for (;;) {
            const std::function<void()>* f;
            {
                std::unique_lock<std::mutex> g(door);
                bell.wait(g, [&] { return quit || (turn != seen && job); });
                if (quit) return;
                seen = turn;
                if (i + 1 >= many) continue;
                f = job;
            }
            (*f)();
            bool last;
            { const std::lock_guard<std::mutex> g(door); last = --left == 0; }
            if (last) home.notify_one();
        }
    }
    template <class F> void meet(F&& last) {
        const unsigned now = round.load(std::memory_order_acquire);
        if (came.fetch_add(1, std::memory_order_acq_rel) + 1 == many) { last(); came.store(0, std::memory_order_relaxed); round.fetch_add(1, std::memory_order_release); return; }
        for (int k = 0; round.load(std::memory_order_acquire) == now; k++) if (k > 2000) std::this_thread::yield();
    }
    std::vector<std::thread> hands;
    std::mutex door;
    std::condition_variable bell, home;
    const std::function<void()>* job = nullptr;
    int left = 0;
    unsigned turn = 0;
    bool quit = false;
    std::atomic<size_t> next{0};
    std::atomic<int> came{0};
    std::atomic<unsigned> round{0};
};

/** Out of drops side by side in the memory those that are near. xs, ys, zs: where they are. */
static inline uint32_t nearOf(const float* xs, const float* ys, const float* zs, uint32_t from, uint32_t to, V3 p, float far2, uint32_t i, uint32_t* list, uint32_t m) {
    uint32_t j = from;
#if defined(__SSE2__) || defined(_M_X64)
    const __m128 x = _mm_set1_ps(p.x), y = _mm_set1_ps(p.y), z = _mm_set1_ps(p.z), f = _mm_set1_ps(far2);
    for (; j + 4 <= to; j += 4) {
        const __m128 a = _mm_sub_ps(_mm_loadu_ps(xs + j), x), b = _mm_sub_ps(_mm_loadu_ps(ys + j), y), c = _mm_sub_ps(_mm_loadu_ps(zs + j), z);
        const int in = _mm_movemask_ps(_mm_cmplt_ps(_mm_add_ps(_mm_add_ps(_mm_mul_ps(a, a), _mm_mul_ps(b, b)), _mm_mul_ps(c, c)), f));
        if (!in) continue;
        if (m + 4 > NEAR) return m;
        for (uint32_t k = 0; k < 4; k++) { list[m] = j + k; m += (uint32_t)(in >> k & 1) & (uint32_t)(j + k != i); }
    }
#endif
    for (; j < to && m < NEAR; j++) { const float a = xs[j] - p.x, b = ys[j] - p.y, c = zs[j] - p.z; list[m] = j; m += (uint32_t)(a * a + b * b + c * c < far2) & (uint32_t)(j != i); }
    return m;
}

int Liquids::kind(const std::string& name) const { for (size_t i = 0; i < kinds.size(); i++) if (kinds[i].name == name) return (int)i; return -1; }

void Liquids::clear() { pos.clear(); vel.clear(); what.clear(); foam.clear(); calm.clear(); skin.clear(); blocks.clear(); carry = 0; rest = 0; changed++; }

void Liquids::detail(float apart, int most) {
    limit = std::clamp(most, 100, 200000);
    const float g = std::clamp(apart, 0.01f, 1.0f);
    if (g != gap) { clear(); gap = g; }
}

void Liquids::move(V3 by) { for (V3& p : pos) p = p - by; blocks.clear(); changed++; }

static float chance(uint32_t& s) { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; }

int Liquids::fill(int kind, V3 middle, V3 size, V3 v) {
    if (kind < 0 || (size_t)kind >= kinds.size()) return 0;
    const int nx = std::max(1, (int)std::lround(size.x / gap)), ny = std::max(1, (int)std::lround(size.y / gap)), nz = std::max(1, (int)std::lround(size.z / gap));
    const V3 low = middle - V3((float)nx, (float)ny, (float)nz) * (gap * 0.5f);
    int made = 0;
    std::vector<LiquidWall> in;
    if (still) still(middle - size * 0.5f, middle + size * 0.5f, in);
    for (int y = 0; y < ny; y++) for (int z = 0; z < nz; z++) for (int x = 0; x < nx; x++) {
        if ((int)pos.size() >= limit) return made;
        const V3 p = low + V3((float)x + 0.5f + (chance(dice) - 0.5f) * 0.1f, (float)y + 0.5f, (float)z + 0.5f + (chance(dice) - 0.5f) * 0.1f) * gap;
        bool free = true;
        for (const LiquidWall& w : in) {                            // nothing inside of a pillar
            V3 to, n;
            if (w.type != LiquidWall::Triangle && p.x > w.lo.x && p.x < w.hi.x && p.y > w.lo.y && p.y < w.hi.y && p.z > w.lo.z && p.z < w.hi.z && outOfWall(w, p, p, 0, to, n)) { free = false; break; }
        }
        if (!free) continue;
        pos.push_back(p); vel.push_back(v); what.push_back((uint8_t)kind); foam.push_back(0); calm.push_back(0); skin.push_back({});
        made++;
    }
    if (made) rest = 0;
    return made;
}

void Liquids::pour(int kind, V3 at, V3 way, float speed, float litres, float wide) {
    if (kind < 0 || (size_t)kind >= kinds.size() || litres <= 0) return;
    way = way.len() > 1e-6f ? way.norm() : V3(0, -1, 0);
    carry += (double)litres * 0.001 / ((double)gap * gap * gap);
    int n = std::min((int)carry, 2000);
    carry -= n;
    const V3 a = (std::abs(way.y) < 0.9f ? way.cross(V3(0, 1, 0)) : way.cross(V3(1, 0, 0))).norm(), b = way.cross(a);
    const int all = n;
    const float thin = std::clamp(std::sqrt((float)all * gap * gap * gap / std::max(1e-6f, speed * 0.0167f * wide * wide * 0.7854f)), 0.3f, 1.0f);          // a fast stream is thinner than its opening, but never so thin that the drops lie in each other
    const float turn = chance(dice) * 6.2831853f;
    for (; n > 0 && (int)pos.size() < limit; n--) {
        const float r = wide * 0.5f * thin * std::sqrt(chance(dice)), t = turn + (float)n * 2.39996f;
        pos.push_back(at + a * (r * std::cos(t)) + b * (r * std::sin(t)) + way * (((float)n - chance(dice) * 0.3f) / (float)all * speed * 0.0167f));
        vel.push_back(way * speed + (a * (chance(dice) - 0.5f) + b * (chance(dice) - 0.5f)) * (speed * 0.04f));
        what.push_back((uint8_t)kind); foam.push_back(0); calm.push_back(0); skin.push_back({});
    }
    rest = 0;
}

static bool within(V3 p, V3 m, V3 h, bool ball) {
    const V3 d = p - m;
    return ball ? d.dot(d) < h.x * h.x : std::abs(d.x) < h.x && std::abs(d.y) < h.y && std::abs(d.z) < h.z;
}

float Liquids::drain(V3 middle, V3 half, bool ball, int kind) {
    size_t n = 0, gone = 0;
    for (size_t i = 0; i < pos.size(); i++) {
        if ((kind < 0 || what[i] == kind) && within(pos[i], middle, half, ball)) { gone++; continue; }
        pos[n] = pos[i]; vel[n] = vel[i]; what[n] = what[i]; foam[n] = foam[i]; calm[n] = calm[i]; skin[n] = skin[i]; n++;
    }
    pos.resize(n); vel.resize(n); what.resize(n); foam.resize(n); calm.resize(n); skin.resize(n);
    if (gone) { rest = 0; changed++; const V3 near = half + V3(gap, gap, gap) * 3; for (size_t i = 0; i < pos.size(); i++) if (within(pos[i], middle, near, ball)) calm[i] = 0; }
    return (float)gone * gap * gap * gap * 1000;
}

float Liquids::litres(V3 middle, V3 half, int kind) const {
    size_t n = 0;
    for (size_t i = 0; i < pos.size(); i++) n += (kind < 0 || what[i] == kind) && within(pos[i], middle, half, false);
    return (float)n * gap * gap * gap * 1000;
}

static V3 own(const LiquidWall& w, V3 d) { const auto& t = w.turn; return {d.x * t[0] + d.y * t[1] + d.z * t[2], d.x * t[3] + d.y * t[4] + d.z * t[5], d.x * t[6] + d.y * t[7] + d.z * t[8]}; }
static V3 world(const LiquidWall& w, V3 d) { const auto& t = w.turn; return V3(t[0], t[1], t[2]) * d.x + V3(t[3], t[4], t[5]) * d.y + V3(t[6], t[7], t[8]) * d.z; }

static V3 onTriangle(V3 p, V3 a, V3 b, V3 c) {
    const V3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = ab.dot(ap), d2 = ac.dot(ap);
    if (d1 <= 0 && d2 <= 0) return a;
    const V3 bp = p - b;
    const float d3 = ab.dot(bp), d4 = ac.dot(bp);
    if (d3 >= 0 && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
    const V3 cp = p - c;
    const float d5 = ab.dot(cp), d6 = ac.dot(cp);
    if (d6 >= 0 && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const float k = 1 / (va + vb + vc);
    return a + ab * (vb * k) + ac * (vc * k);
}

bool outOfWall(const LiquidWall& w, V3 from, V3 p, float r, V3& to, V3& n) {
    switch (w.type) {
    case LiquidWall::Ball: {
        const V3 d = p - w.at;
        const float l = d.len();
        if (l >= w.half.x + r) return false;
        n = l > 1e-6f ? d * (1 / l) : V3(0, 1, 0);
        to = w.at + n * (w.half.x + r);
        return true;
    }
    case LiquidWall::Pill: {
        const V3 axis(w.turn[0], w.turn[1], w.turn[2]), d = p - w.at, on = w.at + axis * std::clamp(d.dot(axis), -w.half.y, w.half.y), e = p - on;
        const float l = e.len();
        if (l >= w.half.x + r) return false;
        n = l > 1e-6f ? e * (1 / l) : V3(0, 1, 0);
        to = on + n * (w.half.x + r);
        return true;
    }
    case LiquidWall::Box: {
        const V3 d = own(w, p - w.at), h = w.half, q(std::abs(d.x) - h.x, std::abs(d.y) - h.y, std::abs(d.z) - h.z);
        if (q.x >= r || q.y >= r || q.z >= r) return false;
        V3 m;
        if (q.x > 0 || q.y > 0 || q.z > 0) {                         // beside it: the nearest place on it
            const V3 c(std::clamp(d.x, -h.x, h.x), std::clamp(d.y, -h.y, h.y), std::clamp(d.z, -h.z, h.z)), e = d - c;
            const float l = e.len();
            if (l >= r || l < 1e-7f) return false;
            m = e * (1 / l);
            to = w.at + world(w, c + m * r);
        } else {
            V3 c = d;
            // back to the side from which it came: in a thin wall the nearest one may be the other
            const V3 o = own(w, from - w.at), b(std::abs(o.x) - h.x, std::abs(o.y) - h.y, std::abs(o.z) - h.z);
            if (b.x > 0 || b.y > 0 || b.z > 0) {
                if (b.x > b.y && b.x > b.z) { m = V3(o.x < 0 ? -1.0f : 1.0f, 0, 0); c.x = m.x * (h.x + r); }
                else if (b.y > b.z) { m = V3(0, o.y < 0 ? -1.0f : 1.0f, 0); c.y = m.y * (h.y + r); }
                else { m = V3(0, 0, o.z < 0 ? -1.0f : 1.0f); c.z = m.z * (h.z + r); }
            } else if (q.x > q.y && q.x > q.z) { m = V3(d.x < 0 ? -1.0f : 1.0f, 0, 0); c.x = m.x * (h.x + r); }
            else if (q.y > q.z) { m = V3(0, d.y < 0 ? -1.0f : 1.0f, 0); c.y = m.y * (h.y + r); }
            else { m = V3(0, 0, d.z < 0 ? -1.0f : 1.0f); c.z = m.z * (h.z + r); }
            to = w.at + world(w, c);
        }
        n = world(w, m);
        return true;
    }
    case LiquidWall::Hull: {
        const V3 d = own(w, p - w.at);
        float most = -1e9f;
        V3 m(0, 1, 0);
        for (const auto& k : w.planes) { const float s = d.x * k[0] + d.y * k[1] + d.z * k[2] + k[3]; if (s >= r) return false; if (s > most) { most = s; m = V3(k[0], k[1], k[2]); } }
        if (w.planes.empty()) return false;
        n = world(w, m);
        to = p + n * (r - most);
        return true;
    }
    case LiquidWall::Triangle: {
        const V3 face = (w.half - w.at).cross(w.b - w.at);
        const float big = face.len();
        if (big < 1e-9f) return false;
        const V3 f = face * (1 / big);
        const float a = (from - w.at).dot(f), b = (p - w.at).dot(f);
        // gone through it
        if (a * b < 0 && std::abs(a) + std::abs(b) > 1e-7f) {
            const V3 x = from + (p - from) * (a / (a - b)), c = onTriangle(x, w.at, w.half, w.b);
            if ((c - x).dot(c - x) < 1e-8f) { n = f * (a > 0 ? 1.0f : -1.0f); to = p + n * (std::abs(b) + r); return true; }
        }
        if (std::abs(b) >= r) return false;
        const V3 c = onTriangle(p, w.at, w.half, w.b), e = p - c;
        const float l = e.len();
        if (l >= r) return false;
        n = l > 1e-5f ? e * (1 / l) : f * (a < 0 ? -1.0f : 1.0f);
        to = c + n * r;
        return true;
    }
    }
    return false;
}

static uint64_t keyOf(int x, int y, int z) { return (uint64_t)((uint32_t)x & 0x1fffff) << 42 | (uint64_t)((uint32_t)y & 0x1fffff) << 21 | (uint64_t)((uint32_t)z & 0x1fffff); }

void Liquids::finish() { if (working.joinable()) working.join(); for (const Push& p : pushes) if (push) push(p.body, p.at, p.impulse); pushes.clear(); }

Liquids::Liquids() = default;

Liquids::~Liquids() { if (working.joinable()) working.join(); }

void Liquids::start(float seconds, float gravity) {
    finish();
    if (pos.empty()) { ms = 0; return; }
    seconds = std::min(seconds, 0.034f);
    if (seconds <= 0) return;
    // what moves near it
    V3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
    size_t n = 0;
    for (size_t i = 0; i < pos.size(); i++) {
        const V3 p = pos[i];
        if (!(std::abs(p.x) < 1e5f && std::abs(p.z) < 1e5f && p.y > -500 && p.y < 1e4f && vel[i].y > -45)) continue;           // it fell out of the world
        lo = V3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)); hi = V3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
        if (n != i) { pos[n] = pos[i]; vel[n] = vel[i]; what[n] = what[i]; foam[n] = foam[i]; calm[n] = calm[i]; skin[n] = skin[i]; }
        n++;
    }
    if (n != pos.size()) { pos.resize(n); vel.resize(n); what.resize(n); foam.resize(n); calm.resize(n); skin.resize(n); if (!n) return; }
    going.clear();
    const V3 wide(gap * 2, gap * 2, gap * 2);
    if (moving) moving(lo - wide, hi + wide, going);
    for (const LiquidWall& w : going) if (w.vel.len() + w.spin.len() * w.half.len() > 0.05f) { rest = 0; break; }
    if (rest >= 0.8f) { ms = 0; return; }                           // it lies still, and nothing stirs it
    working = std::thread([this, seconds, gravity] { run(seconds, gravity); });
}

void Liquids::run(float seconds, float gravity) {
    const auto t0 = std::chrono::steady_clock::now();
    double speeds = 0;                                              // how fast most of it is: one drop on its own needs no care
    for (const V3& v : vel) speeds += (double)std::min(v.dot(v), 400.0f);
    const float fast = 2 * (float)std::sqrt(speeds / (double)pos.size());
    const int steps = std::clamp((int)std::ceil(std::max(seconds / (fast * seconds < gap * 0.3f ? 0.017f : 0.0084f), seconds * fast / (gap * 1.5f))), 1, 3);
    const int many = pos.size() < 1500 ? 1 : (int)std::clamp(std::thread::hardware_concurrency() * 5 / 12, 1u, 10u);
    if (!crew || crew->size() + 1 < many) crew = std::make_unique<Crew>(many - 1);
    census = ++turns % 12 == 0;
    crew->go(many, [&] { const NoCrumbs quick; (void)quick; for (int i = 0; i < steps; i++) small(seconds / (float)steps, gravity, *crew, i == 0, i + 1 == steps); });
    if (census) {
        // what hangs together comes to rest together: one pool sleeps while another is filled
        std::vector<uint32_t> of(pos.size(), ~0u), todo;
        size_t asleep = 0;
        for (uint32_t i = 0; i < pos.size(); i++) {
            if (of[i] != ~0u) continue;
            todo.assign(1, i);
            of[i] = i;
            double moved = 0;
            bool mixed = false;
            for (size_t k = 0; k < todo.size(); k++) {
                const uint32_t a = todo[k];
                moved += (double)std::min(vel[a].dot(vel[a]), 1.0f);
                mixed |= what[a] != what[i];
                for (uint32_t m = 0; nearCount[a] != UNKNOWN && m < nearCount[a]; m++) if (const uint32_t b = nearList[a * NEAR + m]; of[b] == ~0u) { of[b] = i; todo.push_back(b); }
            }
            const bool slow = moved / (double)todo.size() < (double)(gap * gap) * (mixed ? 0.004 : 0.35);        // different ones take long to part
            for (const uint32_t a : todo) calm[a] = slow ? calm[a] + 12 * seconds : 0;
            if (slow && calm[i] >= SLEEP) asleep += todo.size();
        }
        rest = asleep == pos.size() ? 1 : 0;
    }
    if (blocks.size() > 60000) blocks.clear();
    changed++;
    ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

/** Everyone in the crew goes through this at the same time. */
void Liquids::small(float dt, float gravity, Crew& crew, bool sort, bool last) {
    const size_t N = pos.size();
    const float h = gap * REACH, h2 = h * h, r = gap * 0.5f, inv = 1 / h, block = gap * 4;
    const float vol = gap * gap * gap, poly = 315.0f / (64.0f * 3.14159265f) / (h * h * h) * vol, spiky = -45.0f / 3.14159265f / (h * h * h * h) * vol;      // times the volume of a drop: the sum is 1 at rest
    constexpr size_t PIECE = 256;
    static const float full = [] {                                  // what the sum is when every drop has its place, as in a pile of cubes
        float sum = 0;
        for (int x = -2; x <= 2; x++) for (int y = -2; y <= 2; y++) for (int z = -2; z <= 2; z++) { const float q = 1 - (float)(x * x + y * y + z * z) / (REACH * REACH); if (q > 0) sum += q * q * q; }
        return sum * 315.0f / (64.0f * 3.14159265f) / (REACH * REACH * REACH);
    }();
    size_t slots = 1;
    while (slots < N * 2) slots <<= 1;
    // cells above each other in z lie side by side in the list, so that three of them are one piece
    const auto slotOf = [&](int x, int y, int z) { return (((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u) + (uint32_t)z) & (uint32_t)(slots - 1); };
    const auto cell = [&](float x) { return (int)std::floor(x * inv); };

    crew.one([&] {
        next.resize(N); px.resize(N); py.resize(N); pz.resize(N); shift.resize(N); skin2.resize(N); light.resize(N); heavier.resize(N); lambda.resize(N); curl.resize(N); touched.resize(N); whirl.resize(N); dense.resize(N); foam2.resize(N); calm2.resize(N); stirred.assign(N, 0);
        if (!sort) return;
        what2.resize(N); cellOf.resize(N); order.resize(N); around.resize(N); nearCount.resize(N); nearList.resize(N * NEAR);
        first.assign(slots + 1, 0);
        each.resize(kinds.size());
        keeps.resize(kinds.size()); alongs.resize(kinds.size());
        for (size_t i = 0; i < kinds.size(); i++) {
            const LiquidKind& k = kinds[i];
            each[i] = 1000 / k.density;
            keeps[i] = std::pow(1 - std::clamp(k.cling * 0.35f + k.thick * 0.5f, 0.0f, 0.98f), dt * 60);
            alongs[i] = 1 - std::pow(1 - std::min(0.9f, 0.10f + k.cling * 0.5f + k.thick * 0.5f), dt * 60);
        }
    });
    // side by side in the memory what is side by side in the world
    crew.all(N, 1024, [&](size_t i) { if (calm[i] < SLEEP) vel[i].y -= gravity * dt; else vel[i] = V3(); if (!sort) return; const V3 p = pos[i] + vel[i] * dt; cellOf[i] = slotOf(cell(p.x), cell(p.y), cell(p.z)); });
    if (sort) {
        crew.one([&] {
            for (size_t i = 0; i < N; i++) first[cellOf[i] + 1]++;
            for (size_t i = 0; i < slots; i++) first[i + 1] += first[i];
            for (size_t i = 0; i < N; i++) order[first[cellOf[i]]++] = (uint32_t)i;
            for (size_t i = slots; i > 0; i--) first[i] = first[i - 1];
            first[0] = 0;
        });
        crew.all(N, 1024, [&](size_t i) { const uint32_t k = order[i]; next[i] = pos[k]; shift[i] = vel[k]; what2[i] = what[k]; foam2[i] = foam[k]; calm2[i] = calm[k]; skin2[i] = skin[k]; light[i] = each[what[k]]; heavier[i] = kinds[what[k]].density; });
        crew.one([&] { pos.swap(next); vel.swap(shift); what.swap(what2); foam.swap(foam2); calm.swap(calm2); skin.swap(skin2); });
    }
    // the walls of each place, looked up once for as long as nothing is built
    const auto blockOf = [&](V3 p, int& x, int& y, int& z) { const float ib = 1 / block; x = (int)std::floor(p.x * ib); y = (int)std::floor(p.y * ib); z = (int)std::floor(p.z * ib); return keyOf(x, y, z); };
    const auto placeOf = [](int x, int y, int z) { return ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) >> 7 & 4095u; };
    const auto met = [&](size_t i) { int x, y, z; (void)blockOf(pos[i], x, y, z); return beside[placeOf(x, y, z)] != 0; };
    crew.all(N, 1024, [&](size_t i) { const V3 to = next[i] = pos[i] + vel[i] * dt; if (sort) { px[i] = to.x; py[i] = to.y; pz[i] = to.z; } int x, y, z; const auto f = blocks.find(blockOf(pos[i], x, y, z)); around[i] = f == blocks.end() ? nullptr : &f->second; });
    crew.one([&] { for (size_t i = 0; i < N; i++) if (!around[i]) { int x, y, z; const uint64_t key = blockOf(pos[i], x, y, z); around[i] = &blockAt(key, x, y, z); } });
    // which places have something moving in or beside them: most drops need not ask every body
    crew.one([&] {
        beside.assign(4096, going.size() > 256);
        if (going.size() > 256) return;
        const float ib = 1 / block, e = h * 2;
        for (const LiquidWall& w : going) {
            const V3 a = (w.lo - V3(e, e, e)) * ib, b = (w.hi + V3(e, e, e)) * ib;
            if (!((b.x - a.x + 2) * (b.y - a.y + 2) * (b.z - a.z + 2) < 8192)) { beside.assign(4096, 1); return; }
            for (int x = (int)std::floor(a.x); x <= (int)std::floor(b.x); x++) for (int y = (int)std::floor(a.y); y <= (int)std::floor(b.y); y++) for (int z = (int)std::floor(a.z); z <= (int)std::floor(b.z); z++) beside[placeOf(x, y, z)] = 1;
        }
    });
    // what has lain still for a while sleeps until something near it moves: a full pool costs next to nothing
    crew.all(N, 1024, [&](size_t i) {
        const bool near = touched[i] = met(i);
        if (calm[i] < SLEEP || !near) return;
        for (const LiquidWall& w : going) if (w.vel.dot(w.vel) + w.spin.dot(w.spin) * w.half.dot(w.half) > 0.01f) { const V3 p = pos[i]; const float e = h; if (p.x + e > w.lo.x && p.x - e < w.hi.x && p.y + e > w.lo.y && p.y - e < w.hi.y && p.z + e > w.lo.z && p.z - e < w.hi.z) { calm[i] = 0; return; } }
    });
    std::vector<Hit> hits;
    const auto outside = [&](size_t i) {                            // out of every wall
        V3 p = next[i], from = pos[i];
        const V3 whole = p - from;
        const float long_ = whole.len();
        const int parts = long_ > r * 1.5f ? std::min(8, (int)(long_ / r) + 1) : 1;
        for (int again = 0; again < parts + 1; again++) {
            if (again < parts && parts > 1) { from = again ? p : pos[i]; p = from + whole * (1 / (float)parts); }
            bool any = false;
            V3 to, n;
            for (const LiquidWall& w : *around[i]) {
const V3 o = from;
                if ((p.x + r < w.lo.x && o.x + r < w.lo.x) || (p.x - r > w.hi.x && o.x - r > w.hi.x) || (p.y + r < w.lo.y && o.y + r < w.lo.y) || (p.y - r > w.hi.y && o.y - r > w.hi.y) || (p.z + r < w.lo.z && o.z + r < w.lo.z) || (p.z - r > w.hi.z && o.z - r > w.hi.z)) continue;
                if (outOfWall(w, from, p, r, to, n)) { p = to; any = true; }
            }
            if (touched[i]) for (size_t k = 0; k < going.size(); k++) {
                const LiquidWall& w = going[k];
                if (p.x + r < w.lo.x || p.x - r > w.hi.x || p.y + r < w.lo.y || p.y - r > w.hi.y || p.z + r < w.lo.z || p.z - r > w.hi.z) continue;
                if (outOfWall(w, from, p, r, to, n)) {
                    const V3 d = to - p;
                    V3 j = d * (-kinds[what[i]].density * vol / dt);
                    j.y *= 1.2f;                                    // two rounds do not carry the whole weight of what lies above: measured against Archimedes
                    hits.push_back({(uint32_t)k, j, p});
                    p = to; any = true;
                }
            }
            if (!any && again >= parts - 1) break;
        }
        next[i] = p;
    };
    const float wide2 = h2 * (sort && !last ? 1.2f : 1.06f);
    crew.all(N, PIECE, [&](size_t i) {
        if (calm[i] >= SLEEP) { lambda[i] = 0; dense[i] = 1; if (!census) { nearCount[i] = UNKNOWN; return; } }
        if (!sort && nearCount[i] != UNKNOWN) return;          // the same ones as in the step before, which looked a little farther than needed
        const V3 p = next[i];
        const int x = cell(p.x), y = cell(p.y), z = cell(p.z);
        uint32_t m = 0, seen[9], *const list = &nearList[i * NEAR];
        int s = 0;
        for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++) {
            const uint32_t k = slotOf(x + a, y + b, z - 1);
            bool twice = false;
            for (int q = 0; q < s; q++) twice |= seen[q] == k || seen[q] == ((k + 1) & (slots - 1)) || seen[q] == ((k - 1) & (slots - 1)) || seen[q] == ((k + 2) & (slots - 1)) || seen[q] == ((k - 2) & (slots - 1));
            if (twice || k + 3 > slots) {                           // rare: two pieces share a place, or one goes over the end
                for (uint32_t c = 0; c < 3; c++) { const uint32_t e = (k + c) & (uint32_t)(slots - 1); for (uint32_t j = first[e]; j < first[e + 1] && m < NEAR; j++) { const V3 d = V3(px[j], py[j], pz[j]) - p; if (j != i && d.dot(d) < wide2 && std::find(list, list + m, j) == list + m) list[m++] = j; } }
            } else m = nearOf(px.data(), py.data(), pz.data(), first[k], first[k + 3], p, wide2, (uint32_t)i, list, m);
            seen[s++] = k;
        }
        nearCount[i] = m;
        if (vel[i].dot(vel[i]) > 0.09f) for (uint32_t k = 0; k < m; k++) if (calm[list[k]] >= SLEEP) stirred[list[k]] = 1;
    });
    for (int turn = 0; turn < 2; turn++) {
        crew.all(N, PIECE, [&](size_t i) {
            if (calm[i] >= SLEEP) return;
            const V3 p = next[i];
            const uint32_t m = nearCount[i];
            float x[NEAR], y[NEAR], z[NEAR], g[NEAR];
            for (uint32_t k = 0; k < m; k++) { const uint32_t j = nearList[i * NEAR + k]; x[k] = p.x - next[j].x; y[k] = p.y - next[j].y; z[k] = p.z - next[j].z; g[k] = light[j]; }
            float sum = 0, squares = 0, ax = 0, ay = 0, az = 0;
            for (uint32_t k = 0; k < m; k++) {
                const float rr = x[k] * x[k] + y[k] * y[k] + z[k] * z[k], e = std::max(0.0f, 1 - rr * inv * inv), l = std::sqrt(rr) + 1e-6f, q = std::max(0.0f, 1 - l * inv), f = q * q / l;
                sum += e * e * e;
                ax += x[k] * f; ay += y[k] * f; az += z[k] * f;
                squares += q * q * q * q * g[k];
            }
            sum = poly * (1 + sum);
            dense[i] = sum;
            const float c = sum / full - 1;
            lambda[i] = c > 0 ? -c / (spiky * spiky * (squares + (ax * ax + ay * ay + az * az) * light[i]) + 0.5f * inv * inv) : 0;
        });
        crew.all(N, PIECE, [&](size_t i) {
            if (calm[i] >= SLEEP) { shift[i] = V3(); return; }
            const V3 p = next[i];
            const uint32_t m = nearCount[i];
            const float own = lambda[i], press = 1 / (0.96f * 0.96f * 0.96f);
            float x[NEAR], y[NEAR], z[NEAR], g[NEAR];
            for (uint32_t k = 0; k < m; k++) { const uint32_t j = nearList[i * NEAR + k]; x[k] = p.x - next[j].x; y[k] = p.y - next[j].y; z[k] = p.z - next[j].z; g[k] = lambda[j]; }
            float ax = 0, ay = 0, az = 0;
            for (uint32_t k = 0; k < m; k++) {
                const float rr = x[k] * x[k] + y[k] * y[k] + z[k] * z[k], e = std::max(0.0f, 1 - rr * inv * inv), e3 = e * e * e * press, e6 = e3 * e3, l = std::sqrt(rr) + 1e-6f, q = std::max(0.0f, 1 - l * inv), f = q * q / l * (own + g[k] - 0.00012f * h2 * e6 * e6);
                ax += x[k] * f; ay += y[k] * f; az += z[k] * f;
            }
            const V3 move = V3(ax, ay, az) * (spiky * light[i]);
            const float l = move.len(), most = gap * 0.4f;
            shift[i] = l > most ? move * (most / l) : move;
        });
        crew.all(N, PIECE, [&](size_t i) { if (calm[i] >= SLEEP) return; next[i] = next[i] + shift[i]; outside(i); });
    }
    // how fast they are now; what is thick goes along with its neighbours
    const float top = 0.9f * h / dt;
    crew.all(N, PIECE, [&](size_t i) {
        V3 v = (next[i] - pos[i]) * (1 / dt);
        const float l = v.len();
        if (l > top) v = v * (top / l);
        else if (l < 0.12f) v = v * (1 - 4 * dt * (1 - l / 0.12f));       // or a full glass would tremble for ever
        vel[i] = v;
    });
    int rounds = 1;
    for (const LiquidKind& k : kinds) if (k.thick > 0.3f) rounds = 4;
    bool thin = false;
    for (const LiquidKind& k : kinds) thin |= k.thick < 0.06f;
    for (int q = 0; q < rounds; q++) {
        crew.all(N, PIECE, [&](size_t i) {
            if (calm[i] >= SLEEP) { shift[i] = V3(); foam2[i] = foam[i]; return; }
            const LiquidKind& kind = kinds[what[i]];
            const uint32_t m = nearCount[i];
            const V3 p = next[i], own = vel[i];
            float x[NEAR], y[NEAR], z[NEAR], a[NEAR], b[NEAR], d[NEAR], g[NEAR];
            for (uint32_t k = 0; k < m; k++) { const uint32_t j = nearList[i * NEAR + k]; x[k] = p.x - next[j].x; y[k] = p.y - next[j].y; z[k] = p.z - next[j].z; a[k] = vel[j].x - own.x; b[k] = vel[j].y - own.y; d[k] = vel[j].z - own.z; g[k] = heavier[j]; }
            const float mine = heavier[i];
            float weight = 0, apart = 0, heavy = 0, cx = 0, cy = 0, cz = 0, vx = 0, vy = 0, vz = 0, px = 0, py = 0, pz = 0;
            for (uint32_t k = 0; k < m; k++) {
                const float rr = x[k] * x[k] + y[k] * y[k] + z[k] * z[k], e = std::max(0.0f, 1 - rr * inv * inv), w = e * e * e;
                vx += a[k] * w; vy += b[k] * w; vz += d[k] * w; weight += w; heavy += g[k] * w;
                apart += std::sqrt(a[k] * a[k] + b[k] * b[k] + d[k] * d[k]) * w;
                const float s = g[k] == mine ? w : w * -3;              // drops of another liquid are not wanted near
                px -= x[k] * s; py -= y[k] * s; pz -= z[k] * s;
                const float t = e * e;
                cx += (b[k] * z[k] - d[k] * y[k]) * t; cy += (d[k] * x[k] - a[k] * z[k]) * t; cz += (a[k] * y[k] - b[k] * x[k]) * t;
            }
            if (!q) { curl[i] = kind.thick < 0.06f ? V3(cx, cy, cz) * (6 * inv * inv * poly) : V3(); whirl[i] = curl[i].len(); }
            weight *= poly; apart *= poly; heavy *= poly;
            const V3 drift = V3(vx, vy, vz) * poly, pull = V3(px, py, pz) * poly;
            const float c = std::min(0.97f, (q && kind.thick <= 0.3f ? 0.0f : 0.025f + kind.thick * kind.thick * 1.2f) * std::min(1.0f, dt * 120)) / std::max(weight, 0.3f);
            V3 v = vel[i] + drift * c;
            if (!q) {
                v = v + pull * (kind.pull * 9 * dt * inv / gap * 0.1f);
                // among heavier ones it is lifted, among lighter ones it goes down, faster than in truth: drops this large get in each other's way
                if (weight > 0.05f) v.y += 15 * gravity * dt * std::clamp((heavy / weight - kind.density) / kind.density, -1.0f, 2.0f);
                // air comes in where it is torn apart
                const float speed = vel[i].len(), torn = weight > 0 ? apart / std::max(weight, 0.2f) : speed * 0.3f;
                const float gain = kind.foam * std::clamp(torn - 0.9f, 0.0f, 3.0f) * std::clamp(speed * 0.5f - 0.5f, 0.0f, 2.0f) * (dense[i] < 0.9f ? 1.6f : 0.5f);
// and what glows grows a skin where it meets the air
                if (kind.glow > 1) foam2[i] = std::clamp(foam[i] + (dense[i] < 0.94f ? 0.14f : -0.25f) * dt, 0.0f, 1.0f);
                else foam2[i] = std::clamp(foam[i] + (gain - foam[i] * (dense[i] > 0.95f ? 1.1f : 0.5f)) * dt, 0.0f, 1.0f);
            }
            shift[i] = v;
        });
        crew.one([&] { vel.swap(shift); if (!q) foam.swap(foam2); });
    }
    // steps in time eat up the small whirls behind what moves through it: thin liquids get them back (after Fedkiw and others, 2001)
    if (thin) crew.all(N, PIECE, [&](size_t i) {
        const float own = whirl[i];
        if (calm[i] >= SLEEP || own < 1.5f) return;
        const V3 p = next[i];
        const uint32_t m = nearCount[i];
        float x[NEAR], y[NEAR], z[NEAR], g[NEAR];
        for (uint32_t k = 0; k < m; k++) { const uint32_t j = nearList[i * NEAR + k]; x[k] = next[j].x - p.x; y[k] = next[j].y - p.y; z[k] = next[j].z - p.z; g[k] = whirl[j] - own; }
        float ax = 0, ay = 0, az = 0;
        for (uint32_t k = 0; k < m; k++) { const float e = std::max(0.0f, 1 - (x[k] * x[k] + y[k] * y[k] + z[k] * z[k]) * inv * inv), t = e * e * g[k]; ax += x[k] * t; ay += y[k] * t; az += z[k] * t; }
        const V3 n(ax, ay, az);
        const float l = n.len();
        if (l < 1e-9f) return;
        V3 f = n.cross(curl[i]) * (0.9f * h / l);
        if (const float s = f.len(); s > 12) f = f * (12 / s);
        vel[i] = vel[i] + f * dt;
    });
    crew.all(N, PIECE, [&](size_t i) {                              // along a wall it is slower
        if (calm[i] >= SLEEP) { if (stirred[i]) calm[i] = 0; else foam[i] *= 1 - dt; return; }
        const LiquidKind& kind = kinds[what[i]];
        const float keep = keeps[what[i]], along = alongs[what[i]];
        V3 to, n;
        for (const LiquidWall& w : *around[i]) {
            const V3 p = next[i];
            if (p.x + r * 1.3f < w.lo.x || p.x - r * 1.3f > w.hi.x || p.y + r * 1.3f < w.lo.y || p.y - r * 1.3f > w.hi.y || p.z + r * 1.3f < w.lo.z || p.z - r * 1.3f > w.hi.z) continue;
            if (outOfWall(w, p, p, r * 1.3f, to, n)) { const V3 in = n * std::min(0.0f, vel[i].dot(n)); vel[i] = (vel[i] - in) * keep; }
        }
        // what moves takes along what touches it, and is held back by as much
        if (touched[i]) for (size_t k = 0; k < going.size(); k++) {
            const LiquidWall& w = going[k];
            const V3 p = next[i];
            const float e = r * 1.6f;
            if (p.x + e < w.lo.x || p.x - e > w.hi.x || p.y + e < w.lo.y || p.y - e > w.hi.y || p.z + e < w.lo.z || p.z - e > w.hi.z) continue;
            if (!outOfWall(w, p, p, e, to, n)) continue;
            const V3 there = w.vel + w.spin.cross(p - w.at), d = there - vel[i];
            const float towards = d.dot(n);
            const V3 side = d - n * towards;
            V3 add = side * along;
            if (towards > 0) add = add + n * towards;                       // and never stays behind inside it
            vel[i] = vel[i] + add;
            hits.push_back({(uint32_t)k, add * (-kind.density * vol), p});
            const float rush = d.len();
            if (rush > 1.2f) foam[i] = std::min(1.0f, foam[i] + kind.foam * (rush - 1.2f) * (dense[i] < 0.97f ? 1.6f : 0.3f) * dt);
        }
    });
    // how it is seen: each drop is drawn towards the middle of its neighbours and made flat where these lie in a sheet, so that together they are a skin and not a heap of balls (after Yu and Turk, 2013)
    if (last) crew.all(N, PIECE, [&](size_t i) {
        if (calm[i] >= SLEEP && skin[i].flat > 0) return;
        const uint32_t m = nearCount[i] == UNKNOWN ? 0 : nearCount[i];
        const auto alone = [&](float how) { const float v = vel[i].len(); return Skin{V3(), v > 0.3f ? vel[i] * (1 / v) : V3(0, 1, 0), 1 + how * std::clamp((v - 0.3f) * 0.6f, 0.0f, 2.2f)}; };      // one that falls is long, so that a stream is a thread and not a row of pearls
        if (m < 5) { skin[i] = alone(1); return; }
        if (dense[i] > 0.99f && m > 24) { skin[i] = {V3(), skin[i].flat > 0 ? skin[i].n : V3(0, 1, 0), 1}; return; }             // deep inside, where nobody sees it
        const V3 p = next[i];
        float a[NEAR], b[NEAR], c[NEAR], g[NEAR];
        for (uint32_t k = 0; k < m; k++) { const uint32_t j = nearList[i * NEAR + k]; a[k] = next[j].x - p.x; b[k] = next[j].y - p.y; c[k] = next[j].z - p.z; g[k] = what[j] == what[i] ? 1.0f : 0.0f; }
        float w = 1, x = 0, y = 0, z = 0, xx = 0, yy = 0, zz = 0, xy = 0, xz = 0, yz = 0;
        for (uint32_t k = 0; k < m; k++) {
            const float q = g[k] * std::max(0.0f, 1 - (a[k] * a[k] + b[k] * b[k] + c[k] * c[k]) * inv * inv);
            w += q; x += a[k] * q; y += b[k] * q; z += c[k] * q;
            xx += a[k] * a[k] * q; yy += b[k] * b[k] * q; zz += c[k] * c[k] * q; xy += a[k] * b[k] * q; xz += a[k] * c[k] * q; yz += b[k] * c[k] * q;
        }
        w = 1 / w;
        x *= w; y *= w; z *= w;
        xx = xx * w - x * x; yy = yy * w - y * y; zz = zz * w - z * z; xy = xy * w - x * y; xz = xz * w - x * z; yz = yz * w - y * z;
        // the direction in which they are spread least
        const float all = xx + yy + zz;
        V3 n = skin[i].n + V3(0.02f, 0.05f, 0.03f);
        for (int k = 0; k < 4; k++) { n = V3((all - xx) * n.x - xy * n.y - xz * n.z, -xy * n.x + (all - yy) * n.y - yz * n.z, -xz * n.x - yz * n.y + (all - zz) * n.z); const float l = n.len(); if (l < 1e-20f) { n = V3(0, 1, 0); break; } n = n * (1 / l); }
        const float least = std::max(0.0f, n.x * (xx * n.x + 2 * (xy * n.y + xz * n.z)) + n.y * (yy * n.y + 2 * yz * n.z) + n.z * n.z * zz), flat = std::sqrt(least / std::max(1e-12f, (all - least) * 0.5f));
        const float few = std::min(1.0f, (float)(m - 4) / 6.0f);     // at a torn edge it goes over into single drops
        if (few < 0.5f) { skin[i] = alone(1 - 2 * few); return; }
        skin[i] = {V3(x, y, z) * (1.5f * (few - 0.5f)), n, 1 + (std::clamp(flat * 0.95f, 0.22f, 1.0f) - 1) * (2 * few - 1)};
    });
    crew.one([&] { pos.swap(next); });
    // what was pushed: every thread has some of it
    static std::atomic_flag door = ATOMIC_FLAG_INIT;
    if (!hits.empty()) {
        std::unordered_map<uint32_t, std::pair<V3, V3>> sum;
        std::unordered_map<uint32_t, float> mass;
        for (const Hit& q : hits) { auto& s = sum[q.wall]; const float l = q.impulse.len(); s.first = s.first + q.impulse; s.second = s.second + q.at * l; mass[q.wall] += l; }
        while (door.test_and_set(std::memory_order_acquire)) std::this_thread::yield();
        for (auto& [k, s] : sum) if (going[k].body && mass[k] > 0) pushes.push_back({going[k].body, s.second * (1 / mass[k]), s.first});
        door.clear(std::memory_order_release);
    }
    // where they are for the next of the small steps
    crew.one([&] {
        for (LiquidWall& w : going) {
            const V3 d = w.vel * dt;
            w.at = w.at + d; w.lo = w.lo + d; w.hi = w.hi + d;
        }
    });
}

const std::vector<LiquidWall>& Liquids::blockAt(uint64_t key, int x, int y, int z) {
    const auto f = blocks.find(key);
    if (f != blocks.end()) return f->second;
    auto& b = blocks[key];
    const float e = gap * 4, far = gap * 1.6f;
    const V3 lo((float)x * e - far, (float)y * e - far, (float)z * e - far), hi((float)(x + 1) * e + far, (float)(y + 1) * e + far, (float)(z + 1) * e + far);
    if (still) still(lo, hi, b);
    return b;
}

}  // namespace vxe
