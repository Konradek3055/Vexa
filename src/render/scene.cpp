#include "scene.h"

#include <utility>
#include <algorithm>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <cstring>

#include "../core/parallel.h"
#include "../../third_party/meshoptimizer/meshoptimizer.h"
#include "font_atlas.h"
#include "astc.h"
#include "bc7.h"

namespace vxe {

using namespace gpu;

Quality Quality::low() { Quality q; q.level = 0; q.around = 0; q.shadowSize = 1024; q.cascades = 2; q.lampSize = 512; q.lampMaps = 4; q.lodPixels = 2; q.grassNear = 22; q.grassFar = 55; q.grassGap = 0.3f; q.occlusion = q.reflections = q.haze = q.glows = false; return q; }
Quality Quality::medium() { Quality q; q.level = 1; q.around = 128; q.glows = false; q.shadowSize = 1536; q.cascades = 3; q.lampSize = 512; q.lampMaps = 8; q.lodPixels = 1.4f; q.grassNear = 28; q.grassFar = 80; q.grassGap = 0.23f; return q; }

int rayPart(const std::string& name) {
    static const char* const names[RAY_PARTS] = {"sun", "lamps", "reflections", "light", "haze", "mirrors", "glass", "corners", "soft_lamps", "rooms"};
    for (int i = 0; i < RAY_PARTS; i++) if (name == names[i]) return i;
    return -1;
}

Quality Quality::withRays(int n, bool phone, const RayParts& parts) const {
    Quality q = *this;
    n = std::clamp(n, 0, 5);
    // rays to the sun, how rough a mirror may be, a bounced ray for a square of that many pixels, how often it goes on, lamps; then what the level has on by itself
    struct Level { int sun; float mirror; int bounce, bounces, lamps; bool on[4]; };
    static const Level LEVELS[6] = {{1, 0, 4, 1, 0, {}}, {1, 0, 4, 1, 2, {true, false, false, false}}, {1, 0, 3, 1, 4, {true, true, true, false}}, {2, 0.1f, 2, 1, 1000, {true, true, true, true}},
                                    {4, 0.35f, 1, 2, 1000, {true, true, true, true}}, {4, 1, 1, 6, 1000, {true, true, true, true}}};
    Level o = LEVELS[n];
    if (n < RaysPath) for (int i = 0; i < 4; i++) if (parts.on[i] >= 0) o.on[i] = parts.on[i] > 0;
    if (n == RaysOff && o.on[PartLamps]) o.lamps = 4;
    q.rayHaze = parts.on[PartHaze] > 0; q.rayMirrors = parts.on[PartMirrors] > 0; q.rayGlass = parts.on[PartGlass] > 0; q.rayCorners = parts.on[PartCorners] > 0; q.raySoftLamps = parts.on[PartSoftLamps] > 0;
    if (q.rayMirrors) o.on[PartReflections] = true;             // nothing can be mirrored again that is not mirrored once
    if (q.raySoftLamps) { o.on[PartLamps] = true; o.lamps = 1000; }
    if (!o.on[0]) o.sun = 0;
    if (!o.on[1]) o.lamps = 0;
    if (!o.on[2]) o.mirror = -1;
    if (!o.on[3]) o.bounce = 0;
    if (phone) { o.sun = std::min(o.sun, 1); if (o.bounce) o.bounce = n >= RaysUltra ? 2 : 3; o.lamps = std::min(o.lamps, 2); o.mirror = std::min(o.mirror, 0.0f); o.bounces = 1; q.calm = 2; }
    q.rayLevel = n;
    q.raySun = o.sun > 0;
    q.rayMirror = o.mirror >= 0;
    q.rayBounce = o.bounce > 0;
    q.rays = q.raySun || q.rayMirror || q.rayBounce || parts.on[PartRooms] > 0 || o.lamps > 0 || q.rayHaze || q.rayGlass || q.rayCorners;
    q.probeRays = parts.on[PartRooms] == 0 || !q.rays || (n < RaysMedium && parts.on[PartRooms] < 1) ? 0 : phone ? 32 : n >= RaysUltra ? 128 : n >= RaysHigh ? 96 : 64;
    if (q.rayHaze) q.haze = true;
    if (q.rayCorners) q.occlusion = true;
    if (q.rayMirror) q.reflections = true;
    q.rayLamps = q.rays ? o.lamps : 0;
    q.rayWater = q.rayMirror && n >= RaysHigh && parts.on[PartGlass] != 0;
    q.sunRays = std::clamp(o.sun, 1, 16);
    q.raysPart = q.rayBounce ? std::clamp(o.bounce, 1, 4) : phone ? 3 : 2;
    q.bounces = std::clamp(o.bounces, 1, 8);
    q.roughMirror = std::clamp(o.mirror, 0.0f, 1.0f);
    return q;
}

Quality Quality::withAfterglow(const Afterglow& a, bool weak) const {
    Quality q = *this;
    // by the quality of the picture: from High on, and on a phone when its settings have light that bounces
    q.afterglow = a.level >= 0 ? std::min(a.level, 4) : !glows && !rayBounce ? 0 : weak ? 1 : level > 2 ? 4 : 3;
    q.bounce = q.afterglow > 0;
    if (!q.afterglow) q.rayBounce = false;
    static constexpr int PART[5] = {2, 3, 2, 2, 1}, RAYS[5] = {1, 1, 1, 2, 3};
    static constexpr float CELL[5] = {0.5f, 0.75f, 0.5f, 0.5f, 0.4f};
    q.cell = CELL[q.afterglow]; q.cellRays = RAYS[q.afterglow];
    if (q.afterglow && (!q.rayBounce || a.level >= 0) && q.rayLevel != RaysPath) q.raysPart = PART[q.afterglow];
    return q;
}

Quality Quality::forPhone(int tier) const {
    Quality q = *this;
    if (tier >= PhoneFull) return q;
    const bool strong = tier == PhoneAdvanced;
    q.scale = level == 0 ? 0.6f : level == 1 ? 0.66f : level == 2 ? 0.75f : 0.6f;
    if (strong) q.scale = level == 0 ? 0.7f : 0.85f;
    q.shadowSize = std::min(q.shadowSize, strong ? 2048 : 1536);
    q.lampSize = strong && level > 1 ? 1024 : 512;
    q.around = level < (strong ? 1 : 2) ? 0 : strong ? 128 : 96;
    q.lampMaps = std::min(q.lampMaps, strong ? 12 : 8);
    q.cascades = std::min(q.cascades, level < 2 ? 2 : 3);
    q.raysPart = 3; q.calm = 2;
    q.smallMirror = true;
    q.glows = strong && level > 1;                                 // light that bounces, and the memory for it
    q.lodPixels = level < 2 ? 2.5f : strong ? 1.3f : 1.8f;
    q.grassNear = level == 0 ? 11.0f : level == 1 ? 15.0f : strong ? 28.0f : 20.0f; q.grassFar = level == 0 ? 0.0f : level == 1 ? 36.0f : strong ? 80.0f : 50.0f; q.grassGap = level == 0 ? 0.42f : strong ? 0.25f : 0.32f;
    return q;
}

namespace {

constexpr int TILES_X = 16, TILES_Y = 9, SLICES = 24;
constexpr Format COLOR = Format::RGBA16F, GLOW = Format::RG11B10F;

struct F4 { float x = 0, y = 0, z = 0, w = 0; };

struct FrameBlock {                     // the same as Frame in shaders/common.hlsl
    M4 view, viewProj, invViewProj, viewProjStill, prevViewProj, cascade[4];
    float cascadeEnd[4], cascadeTexel[4];
    F4 camPos, screen, proj, sunDir, sunColor, skyTop, skyBottom, ambient, fog, fog2, look, counts, clusterScale, more, air, airSun, world, around, probes[2], puffs, origin, layer, flat;
    M4 flatViewProj;
    F4 flatOn;
    F4 tint[3];
};
struct InstanceData { float now[12], before[12]; F4 color, surface, emissive, pattern, pattern2, extra; uint32_t flags[4]; };
struct LightData { F4 pos, color, dir, cone; };
float lin(float c) {
    if (c <= 0) return 0;
    if (c == 1) return 1;
    // a scene has few colours and asks for them thousands of times in every frame
    struct Known { float of = 0, is = 0; };
    thread_local Known known[1024];
    uint32_t b; std::memcpy(&b, &c, 4);
    Known& k = known[(b * 2654435761u) >> 22];
    if (k.of != c) k = {c, std::pow(c, 2.2f)};
    return k.is;
}

constexpr size_t EMBERS = 63;
/** Particles that shine, as a few small lights: those in one piece of space together. The strongest for where the camera is. */
std::vector<LightData> embersOf(const FrameData& fd) {
    struct Sum { double at[3] = {}, color[3] = {}, power = 0, wide = 0; };
    std::unordered_map<uint64_t, Sum> sums;
    for (const FrameData::Swarm& w : fd.swarms) {
        if (w.lit || !w.count || fd.swarm[(size_t)w.first * 20 + 13] < 0.5f) continue;
        const size_t step = 1 + w.count / 6000;                     // of very many every so many: they are alike
        for (size_t i = 0; i < w.count; i += step) {
            const float* q = &fd.swarm[((size_t)w.first + i) * 20];
            const float area = q[3] * (q[3] + std::sqrt(q[8] * q[8] + q[9] * q[9] + q[10] * q[10])) * 0.5f * q[7] * (float)step;
            const double power = (double)(q[4] * 0.3f + q[5] * 0.6f + q[6] * 0.1f) * area;
            if (power <= 1e-9) continue;
            const float far = (V3(q[0], q[1], q[2]) - fd.camPos).len(), gap = far < 12 ? 1.0f : far < 30 ? 2.0f : 5.0f;
            const auto part = [&](float x, double o) { return (uint64_t)((int64_t)std::floor((x + o) / gap) & 0xfffff); };
            Sum& s = sums[part(q[0], fd.origin[0]) << 44 | part(q[1], 0) << 24 | part(q[2], fd.origin[1]) << 4 | (gap < 1.5f ? 0u : gap < 3 ? 1u : 2u)];
            s.power += power;
            for (int c = 0; c < 3; c++) { s.at[c] += q[c] * power; s.color[c] += (double)q[4 + c] * area; }
        }
    }
    // and liquids that glow: a stream of lava lights the cave
    if (fd.drops) for (size_t i = 0, step = 1 + fd.drops->size() / 12 / 4000; i < fd.drops->size() / 12; i += step) {
        const float* q = fd.drops->data() + i * 12;
        const size_t kind = (size_t)q[7];
        if (kind >= fd.liquids.size() || fd.liquids[kind].glow <= 0) continue;
        const LiquidKind& l = fd.liquids[kind];
        const float skin = l.glow > 1 ? (q[7] - (float)kind) / 0.99f : 0, hot = l.glow * std::max(0.02f, 1 - skin * 1.3f), area = q[3] * q[3] * 0.35f * (float)step;       // most of them lie behind others
        const float c[3] = {lin(l.color.r) * hot, lin(l.color.g) * hot, lin(l.color.b) * hot};
        const double power = (double)(c[0] * 0.3f + c[1] * 0.6f + c[2] * 0.1f) * area;
        const auto part = [&](float x, double o) { return (uint64_t)((int64_t)std::floor(x + o) & 0xfffff); };
        Sum& s = sums[part(q[0], fd.origin[0]) << 44 | part(q[1], 0) << 24 | part(q[2], fd.origin[1]) << 4 | 3u];
        s.power += power;
        for (int k = 0; k < 3; k++) { s.at[k] += (q[k] + (k == 1 ? 0.12f : 0)) * power; s.color[k] += (double)c[k] * area; }
    }
    std::vector<std::pair<double, LightData>> found;
    for (auto& [key, s] : sums) {
        const V3 at((float)(s.at[0] / s.power), (float)(s.at[1] / s.power), (float)(s.at[2] / s.power));
        // sixteen: as the lamps count. Three times as bright as such a small thing would be: the picture shows a spark only as bright as white
        const float k = 3.0f / 16, power = (float)s.power * k;
        if (power < 1e-5f) continue;
        const float d = (at - fd.camPos).len();
        found.push_back({power / (d * d + 9), {{at.x, at.y, at.z, std::clamp(std::sqrt(power * 16 / 0.003f), 0.8f, 25.0f)}, {(float)s.color[0] * k, (float)s.color[1] * k, (float)s.color[2] * k, 0}, {}, {0.03f, 0.05f, 0, 0}}});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    if (found.size() > EMBERS - 15) found.resize(EMBERS - 15);
    std::vector<LightData> out;
    for (auto& f : found) out.push_back(f.second);
    return out;
}

/** What the lamps give to particles on which light falls: the strongest eight near each cloud of them, into the free numbers of every particle. */
void lampsOnSwarms(const FrameData& fd, std::vector<float>& laid) {
    for (const FrameData::Swarm& w : fd.swarms) {
        if (!w.lit || !w.count || fd.lights.empty()) continue;
        const float* from = (laid.empty() ? fd.swarm.data() : laid.data()) + (size_t)w.first * 20;
        V3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
        for (uint32_t i = 0; i < w.count; i++) {
            const float* q = from + (size_t)i * 20;
            lo = V3(std::min(lo.x, q[0]), std::min(lo.y, q[1]), std::min(lo.z, q[2])); hi = V3(std::max(hi.x, q[0]), std::max(hi.y, q[1]), std::max(hi.z, q[2]));
        }
        struct Near { const Light* l; V3 color; float score; };
        std::vector<Near> close;
        for (const Light& l : fd.lights) {
            if (l.type > 1 || l.range <= 0 || l.intensity <= 0) continue;
            const float r = (V3(std::clamp(l.pos.x, lo.x, hi.x), std::clamp(l.pos.y, lo.y, hi.y), std::clamp(l.pos.z, lo.z, hi.z)) - l.pos).len();
            if (r < l.range) close.push_back({&l, V3(lin(l.color.r), lin(l.color.g), lin(l.color.b)) * l.intensity, l.intensity / (r * r + 1)});
        }
        if (close.empty()) continue;
        std::sort(close.begin(), close.end(), [](const Near& a, const Near& b) { return a.score > b.score; });
        if (close.size() > 8) close.resize(8);
        if (laid.empty()) laid = fd.swarm;
        float* to = laid.data() + (size_t)w.first * 20;
        const auto one = [&](size_t i) {
            float* q = to + i * 20;
            V3 sum(0, 0, 0);
            for (const Near& n : close) {
                const V3 d = V3(q[0], q[1], q[2]) - n.l->pos;
                const float rr = d.dot(d), x = rr / (n.l->range * n.l->range);
                if (x >= 1) continue;
                float much = (1 - x * x) * (1 - x * x) / (rr * 0.25f + 0.6f);
                if (n.l->type == 1) { const float c = d.dot(n.l->dir) / std::sqrt(std::max(rr, 1e-6f)), k = std::clamp((c - n.l->outer) / std::max(n.l->inner - n.l->outer, 1e-4f), 0.0f, 1.0f); much *= k * k * (3 - 2 * k); }
                sum = sum + n.color * much;
            }
            q[14] = sum.x; q[15] = sum.y; q[19] = sum.z;
        };
        constexpr size_t PIECE = 4000;
        if (w.count > 12000) parallelFor((w.count + PIECE - 1) / PIECE, [&](size_t m) { for (size_t i = m * PIECE, e = std::min((size_t)w.count, i + PIECE); i < e; i++) one(i); });
        else for (size_t i = 0; i < w.count; i++) one(i);
    }
}
/** Many puffs of smoke or fire as one soft ball. */
struct Cloud { V3 at; float wide, thick; float color[3], shine[3]; };

/** All smoke and fire as a few clouds, for rays: mirrors could not ask every single puff. */
std::vector<Cloud> cloudsOf(const FrameData& fd, const std::vector<LightData>& lamps) {
    struct Heap { double mass = 0, spread = 0, own = 0; V3 at; double color[3] = {}, shine[3] = {}; };
    double wide = 0, n = 0;
    for (const Puff& p : fd.puffs) if (p.sheet != Puff::Spark) { wide += std::fabs(p.size); n++; }
    if (n == 0) return {};
    std::vector<Cloud> out;
    for (float cell = std::max(0.3f, (float)(wide / n) * 0.4f); ; cell *= 1.6f) {
        std::unordered_map<uint64_t, Heap> heaps;
        for (const Puff& p : fd.puffs) {
            if (p.sheet == Puff::Spark || !std::isfinite(p.at.x + p.at.y + p.at.z + p.size)) continue;
            const auto step = [&](float v) { return (uint64_t)(int64_t)std::floor(std::clamp(v / cell, -500000.0f, 500000.0f)) & 0xfffff; };
            Heap& h = heaps[step(p.at.x) | step(p.at.y) << 20 | step(p.at.z) << 40 | (uint64_t)p.sheet << 60];
            const double a = std::fabs(p.size), area = a * a * 0.4 * (p.sheet == Puff::Fire ? p.tall : 1), m = -std::log(1 - 0.75 * std::clamp((double)p.color.a, 0.0, 1.0)) * area;
            const double glow = p.heat * std::pow(std::max(0.0, 1 - 1.3 * (double)p.age), 1.5) * 2.6 * area * std::min(1.0, (double)p.color.a * 1.6), w = m + glow + 1e-9;
            h.mass += w; h.at += p.at * (float)w; h.spread += w * p.at.dot(p.at); h.own += w * a * a * (p.sheet == Puff::Fire ? 0.03 : 0.05);
            for (int c = 0; c < 3; c++) { h.color[c] += m * lin(c == 0 ? p.color.r : c == 1 ? p.color.g : p.color.b); h.shine[c] += glow * (c == 0 ? 1 : c == 1 ? 0.42 : 0.12); }
        }
        if (heaps.size() > 40) continue;
        const V3 sun = fd.sunDir.norm() * -1;
        for (const auto& [k, h] : heaps) {
            Cloud c;
            c.at = h.at * (float)(1 / h.mass);
            const double s2 = std::max(1e-4, (h.spread / h.mass - c.at.dot(c.at)) / 3 + h.own / h.mass), over = 1 / (6.2831853 * s2);
            c.wide = (float)std::sqrt(s2);
            float light[3];
            const float up = std::max(0.0f, sun.y);
            for (int i = 0; i < 3; i++) {
                const Color &a = fd.skyTop, &b = fd.skyBottom, &d = fd.sunColor;
                const float x = i == 0 ? a.r : i == 1 ? a.g : a.b, y = i == 0 ? b.r : i == 1 ? b.g : b.b, z = i == 0 ? d.r : i == 1 ? d.g : d.b;
                light[i] = (fd.panorama ? 0.4f : (lin(x) + lin(y)) * 0.4f) * fd.skyLight + lin(z) * 3 * 0.42f * 0.5f * (0.3f + 0.7f * up);
            }
            for (size_t l = 0; l < std::min<size_t>(lamps.size(), 32); l++) {
                const V3 to = V3(lamps[l].pos.x, lamps[l].pos.y, lamps[l].pos.z) - c.at;
                const float q = to.len(), x = q / std::max(0.01f, lamps[l].pos.w), f = std::max(0.0f, 1 - x * x * x * x), att = f * f / (q * q * 0.25f + 0.6f) * 0.7f;
                light[0] += lamps[l].color.x * att; light[1] += lamps[l].color.y * att; light[2] += lamps[l].color.z * att;
            }
            const double m = std::max(0.0, h.mass - h.shine[0]);                       // what hides, without what only shines
            c.thick = (float)std::max(0.0, m * over);
            for (int i = 0; i < 3; i++) { c.color[i] = m > 1e-9 ? (float)(h.color[i] / m) * light[i] : 0; c.shine[i] = (float)(h.shine[i] * over); }
            out.push_back(c);
        }
        return out;
    }
}

static_assert(sizeof(InstanceData) == 208 && sizeof(LightData) == 64);
constexpr int PHOTO = -2;                  // in the place of a texture: the photograph that is the sky
enum : uint32_t { HAS_COLOR = 1, HAS_NORMAL = 2, HAS_MR = 4, HAS_EMISSIVE = 8, HAS_OCC = 16, UNLIT = 32, CUT = 64, SKINNED = 128, SELECTED = 512, BLENDED = 1024, NEAREST = 2048, MIRRORED = 4096, TERRAIN = 8192, BOX = 16384, CATCHER = 32768, GROUND = 65536, MELTS = 131072, CLEAN = 262144 };

F4 lin(Color c, float w) { return {lin(c.r), lin(c.g), lin(c.b), w}; }
void rows(const M4& m, float* o) { for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) o[r * 4 + c] = m.m[c * 4 + r]; }

/** What finalPs in shaders/screen.hlsl makes of a linear colour. */
void toned(const FrameData& fd, const float in[3], float out[3]) {
    float c[3];
    for (int i = 0; i < 3; i++) c[i] = in[i] * fd.exposure;
    if (!fd.tone) { for (int i = 0; i < 3; i++) { const float x = c[i]; out[i] = std::pow(std::clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f), 1 / 2.2f); } return; }
    static const float A[3][3] = {{0.842479f, 0.0784336f, 0.0792237f}, {0.0423282f, 0.878469f, 0.0791661f}, {0.0423757f, 0.0784336f, 0.879143f}}, B[3][3] = {{1.196879f, -0.0980209f, -0.0990297f}, {-0.0528969f, 1.151903f, -0.0989612f}, {-0.0529716f, -0.0980435f, 1.151074f}};
    float d[3];
    for (int i = 0; i < 3; i++) {
        const float x = std::clamp((std::clamp(std::log2(std::max(A[i][0] * c[0] + A[i][1] * c[1] + A[i][2] * c[2], 1e-10f)), -12.47393f, 4.026069f) + 12.47393f) / 16.5f, 0.0f, 1.0f), x2 = x * x, x4 = x2 * x2;
        d[i] = std::pow(std::max(0.0f, 15.5f * x4 * x2 - 40.14f * x4 * x + 31.96f * x4 - 6.868f * x2 * x + 0.4298f * x2 + 0.1191f * x - 0.00232f), fd.contrast);
    }
    const float l = d[0] * 0.2126f + d[1] * 0.7152f + d[2] * 0.0722f;
    for (float& x : d) x = l + (x - l) * fd.saturation;
    for (int i = 0; i < 3; i++) out[i] = std::clamp(B[i][0] * d[0] + B[i][1] * d[1] + B[i][2] * d[2], 0.0f, 1.0f);
}
/** The light that looks like this colour on the screen: a sky that was asked to be blue is that blue, not a grey one. */
F4 seenAs(const FrameData& fd, Color c, float w) {
    const float want[3] = {std::clamp(c.r, 0.0f, 0.97f), std::clamp(c.g, 0.0f, 0.97f), std::clamp(c.b, 0.0f, 0.97f)}, most = 6 / std::max(fd.exposure, 0.01f);
    float x[3] = {lin(c.r) + 1e-4f, lin(c.g) + 1e-4f, lin(c.b) + 1e-4f}, y[3];
    for (int k = 0; k < 40; k++) {
        toned(fd, x, y);
        for (int i = 0; i < 3; i++) x[i] = std::clamp(x[i] * std::pow((want[i] + 0.004f) / (y[i] + 0.004f), 0.9f), 0.0f, most);
    }
    // a colour that the curve cannot reach would take the others with it
    const float before = 0.2126f * lin(c.r) + 0.7152f * lin(c.g) + 0.0722f * lin(c.b), now = 0.2126f * x[0] + 0.7152f * x[1] + 0.0722f * x[2], k = now > before * 4 && now > 0 ? before * 4 / now : 1;
    return {x[0] * k, x[1] * k, x[2] * k, w};
}

// ---- the air of the earth, the same as airLight() in shaders/common.hlsl: for the colour of the sun, of the fog and of light that comes from everywhere
struct Air {
    static constexpr double EARTH = 6360, AIR_M = 8, AIR_D = 1.2;
    double dust = 1;
    static double mass(double height, double scale, double c) {
        const double X = (EARTH + height) / scale, k = std::sqrt(X);
        if (c >= 0) return k / (k * c + 1);
        const double x0 = std::sqrt(std::max(1 - c * c, 0.0)) * X;
        return 2 * std::sqrt(x0) * std::exp(std::min(X - x0, 60.0)) - k / (1 - k * c);
    }
    static constexpr double BLUE[3] = {5.802e-3, 13.558e-3, 33.1e-3}, OZONE[3] = {0.65e-3, 1.881e-3, 0.085e-3};
    double lost(int i, double h, double c) const { return (BLUE[i] + OZONE[i]) * AIR_M * std::exp(-h / AIR_M) * mass(h, AIR_M, c) + 4.4e-3 * dust * AIR_D * std::exp(-h / AIR_D) * mass(h, AIR_D, c); }
    /** Light from a direction above the horizon, for a sun of strength 1. */
    void light(V3 dir, V3 sun, double out[3]) const {
        const double R = EARTH + 0.15, b = R * dir.y, len = -b + std::sqrt(b * b - R * R + (EARTH + 90) * (EARTH + 90)), c = dir.dot(sun), mie = 0.8, phaseM = 0.0596831 * (1 + c * c);
        const double phaseD = 0.1193662 * (1 - mie * mie) / (2 + mie * mie) * (1 + c * c) / std::pow(std::max(1 + mie * mie - 2 * mie * c, 1e-3), 1.5);
        for (int i = 0; i < 3; i++) out[i] = 0;
        double gone[3] = {}, before = 0;
        for (int k = 0; k < 14; k++) {
            const double f = (k + 1.0) / 14, t = f * f * len, dt = t - before, mid = (t + before) * 0.5;
            before = t;
            const double x = dir.x * mid, y = R + dir.y * mid, z = dir.z * mid, r = std::sqrt(x * x + y * y + z * z), h = std::max(r - EARTH, 0.0), dm = std::exp(-h / AIR_M), dd = std::exp(-h / AIR_D) * dust, up = (x * sun.x + y * sun.y + z * sun.z) / r;
            const double s = std::clamp((up + 0.16) / 0.41, 0.0, 1.0), day = s * s * (3 - 2 * s);
            for (int i = 0; i < 3; i++) {
                const double step = ((BLUE[i] + OZONE[i]) * dm + 4.4e-3 * dd) * dt, again = std::exp(-lost(i, h, std::max(up, 0.12)) * 0.6) * 0.085 * day, arrives = std::exp(-lost(i, h, up));
                out[i] += std::exp(-gone[i] - step * 0.5) * dt * (BLUE[i] * dm * (arrives * phaseM + again) + 3.996e-3 * dd * (arrives * phaseD + again));
                gone[i] += step;
            }
        }
    }
};
constexpr double Air::BLUE[3], Air::OZONE[3];

/** The planes that bound what a matrix shows (without the far one): a point is inside where all are ≥ 0. */
std::vector<float> planesOf(const M4& m, bool nearToo) {
    std::vector<float> p;
    auto add = [&](int row, float sign) {
        float v[4];
        for (int c = 0; c < 4; c++) v[c] = m.m[c * 4 + 3] + sign * m.m[c * 4 + row];
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (l > 1e-12f) for (float f : v) p.push_back(f / l);
    };
    add(0, 1); add(0, -1); add(1, 1); add(1, -1);
    if (nearToo) add(2, -1);
    return p;
}
bool sees(const std::vector<float>& p, V3 c, float r) {
    for (size_t i = 0; i < p.size(); i += 4) if (p[i] * c.x + p[i + 1] * c.y + p[i + 2] * c.z + p[i + 3] < -r) return false;
    return true;
}

constexpr float NEAR = 0.08f;
float halton(int i, int b) { float f = 1, r = 0; while (i > 0) { f /= (float)b; r += f * (float)(i % b); i /= b; } return r; }

/** Noise that repeats, in 64 slices: x billows with holes, y and z cells, finer and finer. For clouds. */
const std::vector<uint8_t>& billows() {
    static const std::vector<uint8_t> made = [] {
        constexpr int N = 64;
        std::vector<uint8_t> px((size_t)N * N * N * 4, 255);
        const auto hash = [](int x, int y, int z, uint32_t s) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u + s * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; h *= 2654435761u; return h ^ (h >> 15); };
        const auto unit = [](uint32_t h) { return (float)(h & 0xFFFFFF) / 16777215.0f; };
        const auto smooth = [&](float x, float y, float z, int n, uint32_t s) {
            const int ix = (int)std::floor(x * (float)n), iy = (int)std::floor(y * (float)n), iz = (int)std::floor(z * (float)n);
            float f[3] = {x * (float)n - (float)ix, y * (float)n - (float)iy, z * (float)n - (float)iz}, v = 0;
            for (float& q : f) q = q * q * q * (q * (q * 6 - 15) + 10);
            for (int k = 0; k < 8; k++) v += unit(hash((ix + (k & 1)) % n, (iy + (k >> 1 & 1)) % n, (iz + (k >> 2)) % n, s)) * (k & 1 ? f[0] : 1 - f[0]) * (k >> 1 & 1 ? f[1] : 1 - f[1]) * (k >> 2 ? f[2] : 1 - f[2]);
            return v;
        };
        const auto cells = [&](float x, float y, float z, int n, uint32_t s) {
            x *= (float)n; y *= (float)n; z *= (float)n;
            const int ix = (int)x, iy = (int)y, iz = (int)z;
            float best = 9;
            for (int c = -1; c <= 1; c++) for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) {
                const uint32_t h = hash((ix + a + n) % n, (iy + b + n) % n, (iz + c + n) % n, s);
                const float dx = (float)(ix + a) + unit(h) - x, dy = (float)(iy + b) + unit(h * 747796405u) - y, dz = (float)(iz + c) + unit(h * 2891336453u) - z;
                best = std::min(best, dx * dx + dy * dy + dz * dz);
            }
            return 1 - std::min(std::sqrt(best), 1.0f);
        };
        parallelFor(N, [&](size_t k) {
            const float z = ((float)k + 0.5f) / N;
            uint8_t* o = &px[k * N * N * 4];
            for (int j = 0; j < N; j++) for (int i = 0; i < N; i++, o += 4) {
                const float x = ((float)i + 0.5f) / N, y = ((float)j + 0.5f) / N;
                const float p = smooth(x, y, z, 4, 1) * 0.53f + smooth(x, y, z, 8, 2) * 0.27f + smooth(x, y, z, 16, 3) * 0.13f + smooth(x, y, z, 32, 4) * 0.07f;
                const float a = cells(x, y, z, 4, 5), b = cells(x, y, z, 8, 6), c = cells(x, y, z, 16, 7);
                const float w = a * 0.62f + b * 0.26f + c * 0.12f;
                o[0] = (uint8_t)std::clamp((w + (p - 0.5f) * 0.75f * (1 - w) + 0.08f) * 255, 0.0f, 255.0f);
                o[1] = (uint8_t)std::clamp(b * 255, 0.0f, 255.0f); o[2] = (uint8_t)std::clamp(c * 255, 0.0f, 255.0f);
            }
        });
        return px;
    }();
    return made;
}

/** All smaller versions of a picture; colours are averaged as light, not as numbers. */
std::vector<uint8_t> withMips(const TextureData& t, int& mips) {
    static const std::vector<float> toLin = [] { std::vector<float> v(256); for (int i = 0; i < 256; i++) { const float c = (float)i / 255; v[(size_t)i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); } return v; }();
    static const std::vector<uint8_t> toByte = [] { std::vector<uint8_t> v(4097); for (int i = 0; i <= 4096; i++) { const float c = (float)i / 4096; v[(size_t)i] = (uint8_t)std::lround(255 * (c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - 0.055f)); } return v; }();
    std::vector<uint8_t> out(t.rgba.begin(), t.rgba.end());
    int w = t.w, h = t.h;
    size_t from = 0;
    for (mips = 1; (w > 1 || h > 1) && !t.nearest; mips++) {
        const int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
        const size_t to = out.size();
        out.resize(to + (size_t)nw * (size_t)nh * 4);
        for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) {
            const uint8_t* s[4];
            for (int k = 0; k < 4; k++) s[k] = &out[from + ((size_t)std::min(y * 2 + (k >> 1), h - 1) * (size_t)w + (size_t)std::min(x * 2 + (k & 1), w - 1)) * 4];
            uint8_t* d = &out[to + ((size_t)y * (size_t)nw + (size_t)x) * 4];
            for (int c = 0; c < 4; c++) {
                if (t.srgb && c < 3) d[c] = toByte[(size_t)((toLin[s[0][c]] + toLin[s[1][c]] + toLin[s[2][c]] + toLin[s[3][c]]) * 1024.0f + 0.5f)];
                else d[c] = (uint8_t)((s[0][c] + s[1][c] + s[2][c] + s[3][c] + 2) / 4);
            }
        }
        from = to; w = nw; h = nh;
    }
    return out;
}

}  // namespace

// ---------------------------------------------------------------------------------------------- resources

void SceneRenderer::init() {
    ready = true;
    if (quality.rayLevel == 0 || !dev.caps().rayQuery) quality = quality.withRays(!dev.caps().rayQuery ? 0 : rayWish >= 0 ? rayWish : quality.level >= 3 ? 3 : 0, weak(), dev.caps().rayQuery ? rayParts : RayParts()).withAfterglow(afterglow, weak());
    std::vector<uint8_t> px(font::atlas, font::atlas + font::ATLAS_W * font::ATLAS_H);
    for (int y = font::ATLAS_H - 3; y < font::ATLAS_H; y++) for (int x = font::ATLAS_W - 3; x < font::ATLAS_W; x++) px[(size_t)(y * font::ATLAS_W + x)] = 255;      // white, for shapes
    atlas = dev.texture({font::ATLAS_W, font::ATLAS_H, Format::R8, 1, 1, SAMPLED, false, "font"}, px.data());
    const uint32_t up = 0xffff8080, none = 0;
    flatNormal = dev.texture({1, 1, Format::RGBA8, 1, 1, SAMPLED, false, "flat normal"}, &up);
    black = dev.texture({1, 1, Format::RGBA8, 1, 1, SAMPLED, false, "black"}, &none);
    sunMap = dev.texture({quality.shadowSize, quality.shadowSize, Format::D32F, 1, 4, SAMPLED | DEPTH, false, "sun shadow"});
    lampMap = dev.texture({quality.lampSize, quality.lampSize, Format::D32F, 1, std::max(2, quality.lampMaps), SAMPLED | DEPTH, false, "lamp shadow"});
    { const uint32_t two[2] = {}; noClouds = dev.texture({1, 1, Format::RGBA8, 1, 2, SAMPLED, false, "no clouds"}, two); }
    sky = dev.texture({128, 128, COLOR, 6, 6, SAMPLED | TARGET, true, "sky"});
    skyBlur = dev.texture({128, 128, COLOR, 6, 6, SAMPLED | TARGET, true, "sky blurred"});
    skyDiffuse = dev.texture({16, 16, COLOR, 1, 6, SAMPLED | TARGET, true, "sky light"});
}

void SceneRenderer::setQuality(const Quality& q) {
    for (Texture** t : {&atlas, &flatNormal, &black, &aroundDepth, &sunMap, &lampMap, &sky, &skyBlur, &skyDiffuse, &cloudNoise, &noClouds, &puffSheets, &puffSun, &puffNone, &photo, &tintMap, &tintDepth, &tintRaw[0], &tintRaw[1], &tintRaw[2]}) if (*t) { dev.destroy(*t); *t = nullptr; }
    for (Texture* t : still.map) if (t) dev.destroy(t);
    still = {};
    tintNow = nullptr;
    skyKey.clear();
    drawnShadows.clear(); kept = {};
    ready = false;
    quality = q.withRays(!dev.caps().rayQuery ? 0 : rayWish >= 0 ? rayWish : q.level >= 3 ? 3 : 0, weak(), dev.caps().rayQuery ? rayParts : RayParts()).withAfterglow(afterglow, weak());
}

SceneRenderer::~SceneRenderer() {
    if (wetWork.valid()) wetWork.get();
    dryRays();
    clearCard(0);
    for (Texture* t : {ripples, atlas, flatNormal, black, aroundDepth, sunMap, lampMap, sky, skyBlur, skyDiffuse, cloudNoise, noClouds, puffSheets, puffSun, puffNone, photo, tintMap, tintDepth, tintRaw[0], tintRaw[1], tintRaw[2], still.map[0], still.map[1], still.map[2], still.map[3]}) if (t) dev.destroy(t);
    for (Grow* g : {&instances, &lights, &clusters, &lightList, &bones, &lampMatrix, &particles, &particles2, &swarm, &drops, &liquidKinds, &flat, &lines, &rayThings}) if (g->b) dev.destroy(g->b);
}

void SceneRenderer::letGo(Mesh& m) {
    for (Buffer* b : {m.verts, m.index, m.skin}) if (b) dev.destroy(b);
    dev.destroy(m.shape);
    m = Mesh();
}

void SceneRenderer::renew(SceneAssets& a) {
    for (auto& [v, m] : a.spare) letGo(m);
    a.spare.clear();
    for (Mesh& m : a.meshes) if (m.verts && !a.spare.count(m.version)) a.spare.emplace(m.version, m); else letGo(m);
    a.meshes.clear();
    for (Tex& t : a.textures) letGo(t);                          // they stay on the card for a while
    a.textures.clear();
    a.prepared.clear();
    a.spareSince = drawn;
}

void SceneRenderer::drop(SceneAssets& a) {
    a.simpler.clear();
    for (Mesh& m : a.meshes) letGo(m);
    for (auto& [v, m] : a.spare) letGo(m);
    a.spare.clear();
    for (auto& [id, x] : a.bent) { dev.destroy(x.shape); if (x.verts) dev.destroy(x.verts); }
    a.bent.clear();
    for (Tex& t : a.textures) letGo(t);
    if (a.rayTriBuf) dev.destroy(a.rayTriBuf);
    if (a.rayColors) dev.destroy(a.rayColors);
    a.rayTriBuf = nullptr; a.rayColors = nullptr; a.rayTris.clear(); a.wetTri = ~0u; a.rayLayers.clear(); a.rayTrisOnCard = 0;
    a.meshes.clear();
    a.textures.clear();
}

void SceneRenderer::drop(ViewState& v) {
    for (Texture* t : {v.depth, v.partDepth, v.manyDepth, v.manyColor, v.normal, v.motion, v.color, v.history[0], v.history[1], v.far[0], v.far[1], v.grown, v.glass, v.smallColor, v.smallDepth, v.smallMotion, v.plain, v.edges, v.edgeWeights, v.moved, v.aoRaw, v.ao, v.reflect, v.haze, v.mask, v.under, v.underDepth, v.dropsAt[0], v.dropsAt[1], v.dropsMove, v.dropsDepth, v.dropsThick, v.dropsWay, v.bounce[0], v.bounce[1], v.bounceMeta[0], v.bounceMeta[1], v.bounceNew, v.bounceCalm, v.bounceFull, v.shade[0], v.shade[1], v.shadeNew, v.shadeCalm, v.lamp[0], v.lamp[1], v.lampNew, v.lampCalm, v.lampMix, v.contact, v.mirrorCalm, v.mirrorLast, v.eye[0], v.eye[1], v.local[0], v.local[1], v.post[0], v.post[1], v.lens[0], v.lens[1], v.lens[2], v.lens[3], v.around[0], v.around[1], v.aroundBlur[0], v.aroundBlur[1], v.aroundMips, v.flat, v.flatDepth, v.probeRays, v.probeLight[0], v.probeLight[1], v.probeFar[0], v.probeFar[1], v.probeAt[0], v.probeAt[1]}) if (t) dev.destroy(t);
    for (Texture* t : {v.memory[0], v.memory[1], v.memoryLooks[0], v.memoryLooks[1], v.memoryFalls[0], v.memoryFalls[1]}) dev.destroy(t);
    for (Texture* t : v.glow) dev.destroy(t);
    v = ViewState();
}

void SceneRenderer::pace(float s, float want) {
    if (want <= 0) { pacing = false; return; }
    static constexpr float steps[] = {1, 0.85f, 0.72f, 0.6f, 0.5f, 0.42f, 0.35f};
    if (!pacing) { pacing = true; paced = quality.scale; for (float x : steps) if (std::fabs(x - paced) < 0.075f) { paced = x; break; } paceFrames = 0; paceSum = 0; paceQuiet = 0; }
    paceSum += std::min(s, 0.5f);
    if (++paceFrames < 24) return;
    const float mean = paceSum / (float)paceFrames;
    paceFrames = 0; paceSum = 0;
    float gpu = 0;
    for (auto& t : dev.times()) gpu += t.second * 0.001f;
    int at = 0;
    for (int i = 0; i < 7; i++) if (std::fabs(steps[i] - paced) < 0.01f) at = i;
    if (paceUseless > 0) paceUseless--;
    if (mean > want * 1.12f) {
        if (paceBefore > 0 && mean > paceBefore * 0.95f && at > 0) { paced = steps[at - 1]; paceBefore = 0; paceUseless = 20; }        // smaller did not help: something else is slow
        else if (at < 6 && !paceUseless) { paceBefore = mean; paced = steps[mean > want * 1.8f && at < 5 ? at + 2 : at + 1]; }
        paceQuiet = 0;
        return;
    }
    paceBefore = 0;
    if (at == 0) return;
    const float more = steps[at - 1] / steps[at];
    // larger again when there is clearly room for it
    if (++paceQuiet >= 4 && (gpu > 0 ? gpu * more * more < want * 0.8f : paceQuiet >= 12)) { paced = steps[at - 1]; paceQuiet = 0; }
}

void SceneRenderer::makeTargets(ViewState& v, int w, int h, int outW, int outH, int keptW, int keptH) {
    if (v.w == w && v.h == h && v.outW == outW && v.outH == outH && v.keptW == keptW && v.keptH == keptH && v.madePart == (quality.rayBounce || quality.bounce || quality.probeRays ? quality.raysPart : 0)) return;
    // only the scene changed its size: the picture so far stays
    Texture *keep[2] = {}, *far[2] = {}, *grown = nullptr;
    const bool same = v.outW == outW && v.outH == outH && v.keptW == keptW && v.keptH == keptH;
    std::vector<Texture*> glow;
    const ViewState before = v;
    if (same) { std::swap(keep[0], v.history[0]); std::swap(keep[1], v.history[1]); std::swap(far[0], v.far[0]); std::swap(far[1], v.far[1]); std::swap(grown, v.grown); glow.swap(v.glow); }
    drop(v);
    v.madePart = quality.rayBounce || quality.bounce || quality.probeRays ? quality.raysPart : 0;
    if (same) { v.now = before.now; v.lastViewProj = before.lastViewProj; v.hasLast = before.hasLast; v.lastModel = before.lastModel; v.last = before.last; v.grown = grown; v.lastAt = before.lastAt; v.lastAhead = before.lastAhead; v.lastTime = before.lastTime; v.lastBones = before.lastBones; v.lastBoneAt = before.lastBoneAt; v.glow = glow; v.fresh = true; }
    v.w = w; v.h = h; v.outW = outW; v.outH = outH; v.keptW = keptW; v.keptH = keptH;
    auto make = [&](Format f, int tw, int th, const char* name, uint8_t use = SAMPLED | TARGET) { return dev.texture({std::max(1, tw), std::max(1, th), f, 1, 1, use, false, name}); };
    const int hw = (w + 1) / 2, hh = (h + 1) / 2;
    v.depth = make(Format::D32F, w, h, "depth", SAMPLED | DEPTH);
    v.normal = make(Format::RGBA16F, w, h, "normals");
    v.motion = make(Format::RG16F, w, h, "motion");
    v.color = make(COLOR, w, h, "light");
    v.history[0] = keep[0] ? keep[0] : make(COLOR, keptW, keptH, "history 0");
    v.history[1] = keep[1] ? keep[1] : make(COLOR, keptW, keptH, "history 1");
    for (int i = 0; i < 2; i++) v.far[i] = far[i] ? far[i] : make(COLOR, keptW, keptH, "distances");
    v.mask = make(Format::R8, w, h, "selection");
    if (quality.occlusion) { v.aoRaw = make(Format::R8, hw, hh, "occlusion raw"); v.ao = make(Format::R8, w, h, "occlusion"); }
    if (quality.reflections) v.reflect = quality.smallMirror ? make(COLOR, hw, hh, "reflections") : make(COLOR, w, h, "reflections");
    if (quality.haze) v.haze = make(COLOR, hw, hh, "haze");
    if (quality.raySun) {
        for (int i = 0; i < 2; i++) v.shade[i] = make(Format::RGBA16F, w, h, "sunlight");
        v.shadeNew = make(Format::RGBA16F, w, h, "sunlight: new");
        v.shadeCalm = make(Format::RGBA16F, w, h, "sunlight: smooth");
    }
    if (quality.rayBounce || quality.bounce || quality.probeRays) {
        const int hw = (w + quality.raysPart - 1) / quality.raysPart, hh = (h + quality.raysPart - 1) / quality.raysPart;
        for (int i = 0; i < 2; i++) { v.bounce[i] = make(COLOR, hw, hh, "bounced light"); v.bounceMeta[i] = make(Format::RGBA16F, hw, hh, "bounced light: where"); }
        v.bounceNew = make(COLOR, hw, hh, "bounced light: new");
        v.bounceCalm = make(COLOR, hw, hh, "bounced light: smooth");
        v.bounceFull = make(COLOR, w, h, "bounced light: full size");
    }
    if (v.glow.empty()) for (int gw = (outW + 1) / 2, gh = (outH + 1) / 2; v.glow.size() < 7 && std::min(gw, gh) >= 4; gw = (gw + 1) / 2, gh = (gh + 1) / 2) v.glow.push_back(make(GLOW, gw, gh, "glow"));
}

void SceneRenderer::fill(Grow& g, BufUse use, const void* data, size_t size, uint32_t stride) {
    static const char zero[256] = {};
    if (!size) { data = zero; size = std::max<size_t>(stride, 16); }                          // a buffer that a shader sees always exists
    if (!g.b || g.cap < size) {
        if (g.b) dev.destroy(g.b);
        size_t cap = std::max<size_t>(4096, size + size / 2);
        cap = (cap + stride - 1) / stride * stride;
        g.b = dev.buffer(use, cap, stride, nullptr, true);
        g.cap = cap;
    }
    dev.update(g.b, data, size);
}

SceneRenderer::Mesh& SceneRenderer::mesh(size_t i, MeshData& md) {
    if (own->meshes.size() <= i) own->meshes.resize(i + 1);
    Mesh& g = own->meshes[i];
    if (g.verts && g.version == md.version) return g;
    letGo(g);
    if (const auto was = own->spare.find(md.version); was != own->spare.end()) { g = was->second; own->spare.erase(was); return g; }
    g.version = md.version;
    if (md.verts.size() < 24 || md.idx.size() < 3) return g;
    g.verts = dev.buffer(BufUse::Vertex, md.verts.size() * 4, 32, md.verts.data());
    const auto known = simple.find(md.version);
    if (known != simple.end()) {
        g.simple = true;
        g.index = dev.buffer(BufUse::Index, known->second->idx.size() * 4, 4, known->second->idx.data());
        for (size_t k = 0; k < known->second->lods.size(); k++) g.lods[k + 1] = known->second->lods[k];
        g.lodCount = (int)known->second->lods.size() + 1;
    } else g.index = dev.buffer(BufUse::Index, md.idx.size() * 4, 4, md.idx.data());
    if (!md.skin.empty() && md.skin.size() / 8 == md.verts.size() / 8) g.skin = dev.buffer(BufUse::Vertex, md.skin.size() * 4, 32, md.skin.data());
    g.count = (int)md.idx.size();
    g.lods[0] = {0, g.count, 0};
    V3 lo(FLT_MAX, FLT_MAX, FLT_MAX), hi(-FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (size_t k = 0; k + 7 < md.verts.size(); k += 8) {
        const float* p = &md.verts[k];
        lo = V3(std::min(lo.x, p[0]), std::min(lo.y, p[1]), std::min(lo.z, p[2]));
        hi = V3(std::max(hi.x, p[0]), std::max(hi.y, p[1]), std::max(hi.z, p[2]));
    }
    g.center = (lo + hi) * 0.5f;
    for (size_t k = 0; k + 7 < md.verts.size(); k += 8) g.radius = std::max(g.radius, (V3(md.verts[k], md.verts[k + 1], md.verts[k + 2]) - g.center).len());
    return g;
}

/** Makes simpler versions of the meshes beside the game, the largest first. */
void SceneRenderer::simplify(std::vector<MeshData>& meshes) {
    auto& jobs = own->simpler;
    for (size_t w = 0; w < jobs.size();) {
        if (jobs[w].work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) { w++; continue; }
        SceneAssets::Simpler job = std::move(jobs[w]);
        jobs.erase(jobs.begin() + (std::ptrdiff_t)w);
        auto [idx, lods] = job.work.get();
        if (lods.empty()) continue;
        if (simpleSize > (64u << 20)) { simple.clear(); simpleSize = 0; }                      // a quarter of a gigabyte
        simpleSize += idx.size();
        simple[job.version] = std::make_shared<const Simple>(Simple{idx, lods});
        // the scene may have been made anew since: the mesh lies somewhere else now
        size_t at = (size_t)job.mesh;
        if (at >= own->meshes.size() || own->meshes[at].version != job.version) for (at = 0; at < own->meshes.size() && own->meshes[at].version != job.version; at++) {}
        if (at >= own->meshes.size() || !own->meshes[at].index || own->meshes[at].lodCount > 1) continue;
        Mesh& g = own->meshes[at];
        dev.destroy(g.index);
        g.index = dev.buffer(BufUse::Index, idx.size() * 4, 4, idx.data());
        for (size_t i = 0; i < lods.size(); i++) g.lods[i + 1] = lods[i];
        g.lodCount = (int)lods.size() + 1;
    }
    const size_t most = std::clamp(std::thread::hardware_concurrency() / 4, 1u, 4u);
    while (jobs.size() < most) {
        size_t best = SIZE_MAX;
        for (size_t i = 0; i < own->meshes.size() && i < meshes.size(); i++) {
            Mesh& g = own->meshes[i];
            if (!g.verts || g.simple || meshes[i].plain || g.version != meshes[i].version) continue;
            if (g.count < 600) g.simple = true;
            else if (best == SIZE_MAX || g.count > own->meshes[best].count) best = i;
        }
        if (best == SIZE_MAX) return;
        const size_t i = best;
        Mesh& g = own->meshes[i];
        g.simple = true;
        SceneAssets::Simpler& job = jobs.emplace_back();
        job.mesh = (int)i;
        job.version = g.version;
        job.work = std::async(std::launch::async, [verts = meshes[i].verts, skin = meshes[i].skin, idx = meshes[i].idx.all(), lock = meshes[i].keepBorder]() mutable {
            std::vector<SceneAssets::Lod> lods;
            const size_t n = verts.size() / 8, all = idx.size();
            const float scale = meshopt_simplifyScale(verts.data(), n, 32);
            // A model with bones is straight at rest and bends later: what hangs on different bones must not become one. Every bone gets a direction
            // of its own, a vertex the mix of them, and corners that differ in it are kept apart like those that differ in their normal.
            const bool bends = skin.size() == n * 8;
            const size_t wide = bends ? 11 : 5;
            std::vector<float> with(n * wide);
            for (size_t v = 0; v < n; v++) {
                std::copy_n(&verts[v * 8 + 3], 5, &with[v * wide]);
                if (const float l = std::sqrt(with[v * wide] * with[v * wide] + with[v * wide + 1] * with[v * wide + 1] + with[v * wide + 2] * with[v * wide + 2]); l > 1.5f) for (size_t a = 0; a < 3; a++) with[v * wide + a] /= l;      // the colour is not a part of the shape
                if (bends) for (int j = 0; j < 4; j++) {
                    uint32_t h = (uint32_t)skin[v * 8 + (size_t)j] * 2654435761u + 12345u;
                    for (size_t a = 5; a < wide; a++) { h ^= h << 13; h ^= h >> 17; h ^= h << 5; with[v * wide + a] += skin[v * 8 + 4 + (size_t)j] * ((float)(h >> 8) / 8388608.0f - 1); }
                }
            }
            const float weights[11] = {0.4f, 0.4f, 0.4f, 0.2f, 0.2f, 1, 1, 1, 1, 1, 1};
            std::vector<uint32_t> out(all), from = idx;
            float before = 0;
            for (int k = 0; k < 3; k++) {
                float error = 0;
                const size_t want = from.size() / 9 * 3;                                      // a third of the last one
                const size_t m = meshopt_simplifyWithAttributes(out.data(), from.data(), from.size(), verts.data(), n, 32, with.data(), wide * 4, weights, wide, nullptr, want, k == 0 ? 0.01f : k == 1 ? 0.03f : 0.08f, lock ? meshopt_SimplifyLockBorder : 0, &error);
                if (m < 36 || m > from.size() * 3 / 4) break;
                before = std::max(before, error * scale);
                lods.push_back({(int)idx.size(), (int)m, before});
                from.assign(out.begin(), out.begin() + (std::ptrdiff_t)m);
                idx.insert(idx.end(), from.begin(), from.end());
            }
            return std::make_pair(std::move(idx), std::move(lods));
        });
    }
}

/** Large pictures in colour are kept in blocks on cards that read them: a quarter of the memory, and faster to look into; what is streamed comes too often for the work. Normals and data stay exact. */
enum Packing { PLAIN, BC, ASTC };
static int packing(const Caps& c) { return c.bc ? BC : c.astc ? ASTC : PLAIN; }
/** The chip of a phone shares its memory with everything else: there data goes into blocks, too, and smaller pictures. */
static bool inBlocks(int how, const TextureData& t) {
    if (how == PLAIN || t.nearest || t.once || t.w % 4 || t.h % 4) return false;
#ifdef __ANDROID__
    how = ASTC;                                                // some chips of phones read the blocks of PCs
#endif
    return how == ASTC ? (size_t)t.w * (size_t)t.h >= 128 * 128 : t.srgb && (size_t)t.w * (size_t)t.h >= 512 * 512;
}
static std::vector<uint8_t> blocksOf(int how, const std::vector<uint8_t>& px, int w, int h, int mips, bool alone) {
    const auto rowsOf = how == ASTC ? astc::rows : bc7::rows;
    size_t size = 0;
    for (int m = 0, a = w, b = h; m < mips; m++, a = std::max(1, a / 2), b = std::max(1, b / 2)) size += (size_t)((a + 3) / 4) * (size_t)((b + 3) / 4) * 16;
    std::vector<uint8_t> out(size);
    size_t from = 0, to = 0;
    for (int m = 0; m < mips; m++, w = std::max(1, w / 2), h = std::max(1, h / 2)) {
        const int rows = (h + 3) / 4;
        if (alone && rows > 16) parallelFor((size_t)(rows + 7) / 8, [&](size_t k) { rowsOf(&px[from], w, h, (int)k * 8, std::min(rows, (int)k * 8 + 8), &out[to]); });
        else rowsOf(&px[from], w, h, 0, rows, &out[to]);
        from += (size_t)w * (size_t)h * 4; to += (size_t)((w + 3) / 4) * (size_t)rows * 16;
    }
    return out;
}

/** A picture that may come in steps: how much of it can be left out, and how much is left out at first. The smallest version is 256 points long. */
static int mostLess(const TextureData& t) {
    if (!t.steps || t.nearest || t.drawn || std::max(t.w, t.h) < 1024) return 0;
    int n = 0;
    while (n < 6 && (std::max(t.w, t.h) >> (n + 1)) >= 256 && (t.w >> n) % 8 == 0 && (t.h >> n) % 8 == 0) n++;
    return n;
}
static int firstLess(const TextureData& t) { int n = 0; while (n < mostLess(t) && (std::max(t.w, t.h) >> n) > 512) n++; return n; }
static long long wantKey(int version, int less) { return (long long)version * 16 + less; }

/** The picture of a canvas: a target of its own size with all its smaller copies. */
Texture* SceneRenderer::canvas(int i, std::vector<TextureData>& t) {
    TextureData& td = t[(size_t)i];
    if ((int)own->textures.size() <= i) own->textures.resize((size_t)i + 1);
    Tex& g = own->textures[(size_t)i];
    if (g.t && g.version == td.version) return g.t;
    letGo(g);
    int mips = 1;
    while (mips < 6 && (std::min(td.w, td.h) >> mips) >= 8) mips++;
    g.t = dev.texture({td.w, td.h, Format::SRGBA8, mips, 1, SAMPLED | TARGET, false, td.name.c_str()});
    g.version = td.version;
    onCard[g.version] = {g.t, 1, 0};
    for (int m = 0; m < mips; m++) { PassDesc p; p.color = {{g.t, m, 0, Load::Clear, {0, 0, 0, 1}}}; p.name = "canvas"; dev.pass(p); dev.endPass(); }
    return g.t;
}

Texture* SceneRenderer::texture(int i, std::vector<TextureData>& t) {
    if (i < 0 || i >= (int)t.size()) return nullptr;
    TextureData& td = t[(size_t)i];
    if (td.drawn) return canvas(i, t);
    if (td.once && td.rgba.empty()) { if (!onCard.count(td.version)) { td.there = false; td.lost = true; return nullptr; } }
    else if (td.w < 1 || td.h < 1 || td.rgba.size() < (size_t)td.w * (size_t)td.h * 4) return nullptr;
    if ((int)own->textures.size() <= i) own->textures.resize((size_t)i + 1);
    Tex& g = own->textures[(size_t)i];
    if (g.t && g.version == td.version && g.turn == cardTurn && !(patient && (g.less || (whole && td.steps)))) return g.t;
    if (const auto it = onCard.find(td.version); it != onCard.end()) {
        if (g.t && g.version == td.version) {}                                      // it was replaced since: the same user
        else { letGo(g); it->second.users++; }
        g.t = it->second.t; g.version = td.version; g.less = it->second.less; g.turn = cardTurn;
        td.there = true;
        own->prepared.erase(i);
        if (whole && it->second.full) it->second.wish = 0;                          // seen as it is
        if (g.less && patient) { refine(i, td); g.t = it->second.t; g.less = it->second.less; g.turn = cardTurn; }
        return g.t;
    }
    int less = 0;
    if (!patient && (size_t)td.w * (size_t)td.h >= 256 * 256) {
        less = std::max(lessFor(i, td), firstLess(td));
        ask(td, less);
        if (spent > 0.008) return nullptr;                                          // enough for this frame
        SceneAssets::Small s;
        if (const auto it = own->prepared.find(i); it == own->prepared.end() || it->second.version != td.version) {
            // the camera may have come nearer since it was asked for: what is there is taken
            bool got = take(td.version, s, less);
            for (int k = mostLess(td); !got && k >= 0; k--) if (k != less && take(td.version, s, k)) got = true, less = k;
            if (!got) return nullptr;
            s.less = less;
            own->prepared[i] = std::move(s);
        } else less = it->second.less;
    }
    const auto began = std::chrono::steady_clock::now();
    const int pack = packing(dev.caps());
    const bool blocks = inBlocks(pack, td);
    const Format f = blocks ? (pack == BC ? (td.srgb ? Format::SBC7 : Format::BC7) : td.srgb ? Format::SASTC4 : Format::ASTC4) : td.srgb ? Format::SRGBA8 : Format::RGBA8;
    int mips = 1;
    std::vector<uint8_t> data;
    if (const auto it = own->prepared.find(i); it != own->prepared.end()) { if (it->second.version == td.version) { data = std::move(it->second.data); mips = it->second.mips; } own->prepared.erase(it); }
    if (data.empty()) { data = withMips(td, mips); if (blocks) data = blocksOf(pack, data, td.w, td.h, mips, true); }
    letGo(g);
    g.t = dev.texture({td.w >> less, td.h >> less, f, mips, 1, SAMPLED, false, td.name.c_str()}, data.data());
    g.version = td.version; g.less = less; g.turn = cardTurn;
    Shared& c = onCard[g.version] = {g.t, 1, 0};
    c.less = less;
    if (mostLess(td)) { c.full = (size_t)td.w * (size_t)td.h * (blocks ? 1 : 4) * 4 / 3; steppedBytes += c.full >> (less * 2); }
    spent += std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    td.there = true;
    if (td.once) td.rgba = std::vector<uint8_t>();
    return g.t;
}

/** Pictures are read a little sharper than a single frame could show: the frames after each other, moved by parts of a point, add up to it. */
static float finer(int w, int outW, bool smooth) { return w < outW ? std::log2((float)w / (float)outW) - (smooth ? 1.0f : 0.0f) : smooth ? -0.8f : 0.0f; }

/** How many of the largest versions nobody would see now. */
int SceneRenderer::lessFor(int i, const TextureData& t) const {
    if (whole || (size_t)i >= enough.size()) return 0;
    return std::min<int>(enough[(size_t)i] + squeeze, mostLess(t));
}

/** A picture that is on the card in a small version gets the one that is wanted: at once when somebody waits for it, else when it is ready. Before anything of the frame is bound. */
void SceneRenderer::refine(int i, const TextureData& td) {
    const auto it = onCard.find(td.version);
    if (it == onCard.end() || !it->second.full) return;
    Shared& c = it->second;
    int want = lessFor(i, td);
    SceneAssets::Small s;
    const bool wait = patient && !whole;
    if (wait) {
        want = 0;
        if (!c.less) return;
        s.data = withMips(td, s.mips);
        if (const int pack = packing(dev.caps()); inBlocks(pack, td)) s.data = blocksOf(pack, s.data, td.w, td.h, s.mips, true);
    } else {
        if (!c.less) return;
        if (want < c.less) ask(td, want);
        if (spent > 0.008 || whole) return;
        bool got = false;
        for (int k = 0; k < c.less && !got; k++) if (take(td.version, s, k)) got = true, want = k;
        if (!got) return;
    }
    if (s.data.empty()) return;
    const auto began = std::chrono::steady_clock::now();
    put(c, td, s, want);
    spent += std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
}

/** One picture of the scene, once a frame: nearer, it gets a larger version; on a crowded card one that is far away a smaller one. */
void SceneRenderer::step(int i, const TextureData& td) {
    const auto it = onCard.find(td.version);
    if (it == onCard.end() || !it->second.full) return;
    Shared& c = it->second;
    refine(i, td);
    const int least = std::min({std::min(c.wish, c.wished) + squeeze, mostLess(td), 6});
    if (!crowded || least <= c.less) return;
    ask(td, least);
    SceneAssets::Small s;
    if (spent < 0.008 && take(td.version, s, least) && !s.data.empty()) put(c, td, s, least);
}

/** Another version of a picture on the card, for all who show it. */
void SceneRenderer::put(Shared& c, const TextureData& td, const SceneAssets::Small& s, int less) {
    Texture* made = dev.texture({td.w >> less, td.h >> less, c.t->d.format, s.mips, 1, SAMPLED, false, td.name.c_str()}, s.data.data());
    steppedBytes -= c.full >> (c.less * 2);
    steppedBytes += c.full >> (less * 2);
    dev.destroy(c.t);
    c.t = made; c.less = less;
    cardTurn++;
}

/** How large every picture of a surface is seen: `pixels` for a metre at a distance of one. */
void SceneRenderer::measure(const FrameData& fd, std::vector<MeshData>& meshes, const std::vector<TextureData>& textures, float pixels, float bias) {
    enough.assign(textures.size(), NONE);
    for (const Item3D& it : fd.items) {
        const Material& m = it.mat;
        const int tex[5] = {m.texAlbedo, m.texNormal, m.texMR, m.texEmissive, m.texOcc};
        bool any = false;
        for (int t : tex) any |= t >= 0 && (size_t)t < textures.size() && textures[(size_t)t].steps && enough[(size_t)t];
        if (!any || it.mesh < 0 || (size_t)it.mesh >= own->meshes.size()) continue;
        Mesh& g = own->meshes[(size_t)it.mesh];
        if (g.perUv < 0) {
            // metres for one length of the picture: nearly all of the surface has less
            const MeshData& md = meshes[(size_t)it.mesh];
            const size_t tris = md.idx.size() / 3, step = std::max<size_t>(1, tris / 4000);
            std::vector<std::pair<float, float>> all;
            float sum = 0;
            for (size_t k = 0; k < tris; k += step) {
                const float *a = &md.verts[(size_t)md.idx[k * 3] * 8], *b = &md.verts[(size_t)md.idx[k * 3 + 1] * 8], *c = &md.verts[(size_t)md.idx[k * 3 + 2] * 8];
                const float area = V3(b[0] - a[0], b[1] - a[1], b[2] - a[2]).cross(V3(c[0] - a[0], c[1] - a[1], c[2] - a[2])).len(), uv = std::fabs((b[6] - a[6]) * (c[7] - a[7]) - (b[7] - a[7]) * (c[6] - a[6]));
                if (!(area > 0) || !(uv > area * 1e-9f)) continue;
                all.push_back({std::sqrt(area / uv), area});
                sum += area;
            }
            std::sort(all.begin(), all.end());
            g.perUv = 1e9f;                                                         // nothing is known: all of it
            float so = 0;
            for (const auto& [per, area] : all) { so += area; if (so >= sum * 0.95f) { g.perUv = per; break; } }
        }
        const float s = std::sqrt(std::max({it.model.dir(V3(1, 0, 0)).dot(it.model.dir(V3(1, 0, 0))), it.model.dir(V3(0, 1, 0)).dot(it.model.dir(V3(0, 1, 0))), it.model.dir(V3(0, 0, 1)).dot(it.model.dir(V3(0, 0, 1)))}));
        const float dist = std::max(NEAR, (it.model.point(g.center) - fd.camPos).len() - g.radius * s), least = std::max(1e-6f, m.uvScale[1] == 0 ? std::fabs(m.uvScale[0]) * std::min(s, 1.0f) : std::min(std::fabs(m.uvScale[0]), std::fabs(m.uvScale[1])));
        const bool simple = m.kind == 0 && it.boneOffset < 0;
        const float seen = simple ? pixels / dist * s * g.perUv / least * std::exp2(-bias) : 1e9f;          // points of the screen along the picture
        for (int t : tex) if (t >= 0 && (size_t)t < textures.size()) {
            const TextureData& td = textures[(size_t)t];
            const float points = (float)std::max(td.w, td.h);
            // one version more than is needed, for surfaces that are stretched and for the next steps of the camera
            const int less = seen > 0 && points > seen * 2 ? std::clamp((int)std::floor(std::log2(points / seen)) - 1, 0, 12) : 0;
            enough[(size_t)t] = (uint8_t)std::min<int>(enough[(size_t)t], less);
        }
    }
    for (size_t t = 0; t < textures.size(); t++) {
        if (enough[t] == NONE || !textures[t].steps) { enough[t] = 0; continue; }
        if (const auto it = onCard.find(textures[t].version); it != onCard.end()) it->second.wish = std::min<int>(it->second.wish, enough[t]);
    }
}

/** Keeps the pictures within the memory that is meant for them. Now and then, for it takes some time until all views have said what they need. */
void SceneRenderer::keepRoom() {
    if (drawn % 240) return;
    const size_t most = room ? room : dev.caps().memory ? std::max<size_t>(dev.caps().memory / 5 * 2, (size_t)256 << 20) : (size_t)1536 << 20;
    const auto need = [&](const Shared& c) { return std::min(c.users > 0 ? std::min(c.wish, c.wished) : NONE, 12); };
    size_t least = 0;
    int more = 0;
    for (; more < 5; more++) { least = 0; for (auto& [v, c] : onCard) if (c.full) least += c.full >> (std::min(need(c) + more, 6) * 2); if (least <= most) break; }
    squeeze = more;
    crowded = steppedBytes > most;
    for (auto& [v, c] : onCard) { c.wished = c.wish; c.wish = NONE; }
}

/** Wants a picture made ready beside the program. */
void SceneRenderer::ask(const TextureData& t, int less) {
    if (!press) {
        press = std::make_unique<Press>();
        press->pack = packing(dev.caps());
        press->t = std::thread([p = press.get()] {
            for (;;) {
                std::vector<std::pair<TextureData, int>> now;
                {
                    std::unique_lock l(p->m);
                    p->wake.wait(l, [&] { return p->stop || !p->wanted.empty(); });
                    p->room.wait(l, [&] { return p->stop || p->bytes < (size_t)(p->pack == ASTC ? 128 : 700) << 20; });     // what waits for the card may not fill the memory
                    if (p->stop) return;
                    const size_t cores = std::clamp(std::thread::hardware_concurrency(), 2u, 16u) - 1;
                    while (!p->wanted.empty() && now.size() < cores) { now.push_back(std::move(p->wanted.front())); p->wanted.pop_front(); }
                }
                const bool few = now.size() < 3;
                parallelFor(now.size(), [&](size_t k) {
                    const auto& [t, less] = now[k];
                    SceneAssets::Small s;
                    try {
                        s.version = t.version; s.less = less;
                        s.data = withMips(t, s.mips);
                        size_t skip = 0;
                        for (int m = 0; m < less; m++) skip += (size_t)(t.w >> m) * (size_t)(t.h >> m) * 4;
                        if (skip) { s.data.erase(s.data.begin(), s.data.begin() + (std::ptrdiff_t)skip); s.data.shrink_to_fit(); s.mips -= less; }
                        if (inBlocks(p->pack, t)) s.data = blocksOf(p->pack, s.data, t.w >> less, t.h >> less, s.mips, few);
                    } catch (const std::bad_alloc&) { s.data.clear(); }                         // then it is made when it is drawn, and that says what is wrong
                    std::lock_guard l(p->m);
                    p->bytes += s.data.size();
                    p->asks[wantKey(t.version, less)] = p->turn;
                    p->made[wantKey(t.version, less)] = std::move(s);
                });
            }
        });
    }
    std::lock_guard l(press->m);
    press->asks[wantKey(t.version, less)] = press->turn;
    if (!press->asked.insert(wantKey(t.version, less)).second) return;
    if (less >= firstLess(t) && less) press->wanted.push_front({t, less}); else press->wanted.push_back({t, less});            // first something of everything
    press->wake.notify_one();
}
bool SceneRenderer::take(int version, SceneAssets::Small& out, int less) {
    if (!press) return false;
    std::lock_guard l(press->m);
    const auto it = press->made.find(wantKey(version, less));
    if (it == press->made.end()) return false;
    out = std::move(it->second);
    press->bytes -= std::min(press->bytes, out.data.size());
    press->made.erase(it);
    press->asked.erase(wantKey(version, less));
    press->asks.erase(wantKey(version, less));
    press->room.notify_one();
    return true;
}
/** What was made ready and nobody has asked for since: a streamed world leaves many such behind, and they may not take the room of what is wanted now. */
void SceneRenderer::forget() {
    if (!press) return;
    std::lock_guard l(press->m);
    press->turn++;
    if (press->turn % 32) return;
    for (auto it = press->made.begin(); it != press->made.end();) {
        const auto a = press->asks.find(it->first);
        if (a != press->asks.end() && press->turn - a->second < 180) { ++it; continue; }
        press->bytes -= std::min(press->bytes, it->second.data.size());
        press->asked.erase(it->first);
        if (a != press->asks.end()) press->asks.erase(a);
        it = press->made.erase(it);
    }
    press->room.notify_one();
}

/** Pictures on the card belong to everybody who shows the same one: the scene of the editor and the game that it starts. Nobody needs it now: it stays a while, for the next. */
void SceneRenderer::letGo(Tex& t) {
    if (!t.t) return;
    if (const auto it = onCard.find(t.version); it != onCard.end() && (it->second.t == t.t || it->second.full)) { if (--it->second.users <= 0) it->second.since = drawn; } else dev.destroy(t.t);
    t.t = nullptr;
}
void SceneRenderer::clearCard(int older) {
    for (auto it = onCard.begin(); it != onCard.end();) if (it->second.users <= 0 && drawn - it->second.since >= older) { if (it->second.full) steppedBytes -= it->second.full >> (it->second.less * 2); dev.destroy(it->second.t); it = onCard.erase(it); } else ++it;
}

/** Brings pictures and meshes to the card before they are seen, for about so many seconds; true: all are there. */
bool SceneRenderer::prepare(SceneAssets& a, std::vector<MeshData>& meshes, std::vector<TextureData>& textures, double seconds, int& done, int& total) {
    if (!ready) init();
    own = &a;
    const auto began = std::chrono::steady_clock::now();
    const auto over = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() > seconds; };
    total = (int)(meshes.size() + textures.size());
    done = 0;
    bool late = false;
    for (size_t i = 0; i < meshes.size(); i++) {
        if (late) break;
        mesh(i, meshes[i]);
        done++;
        late = over();
    }
    std::vector<int> fresh;
    for (size_t i = 0; i < textures.size(); i++) {
        const TextureData& t = textures[i];
        if (t.w < 1 || t.h < 1 || t.rgba.size() < (size_t)t.w * (size_t)t.h * 4 || (i < own->textures.size() && own->textures[i].t && own->textures[i].version == t.version)) { done++; continue; }
        fresh.push_back((int)i);
    }
    if (!patient) {
        for (int i : fresh) ask(textures[(size_t)i], firstLess(textures[(size_t)i]));
        for (int i : fresh) { if (late) break; spent = 0; if (texture(i, textures)) done++; late = over(); }
        return done == total;
    }
    const size_t each = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
    for (size_t from = 0; from < fresh.size() && !late; from += each) {
        const size_t n = std::min(each, fresh.size() - from);
        ready_(std::vector<int>(fresh.begin() + (long)from, fresh.begin() + (long)(from + n)), textures);
        for (size_t k = 0; k < n; k++) texture(fresh[from + k], textures);
        done += (int)n;
        late = over();
    }
    return !late || done == total;
}

/** New pictures: their smaller versions are made by all cores together. */
void SceneRenderer::ready_(const std::vector<int>& fresh, const std::vector<TextureData>& textures) {
    std::vector<SceneAssets::Small> made(fresh.size());
    parallelFor(fresh.size(), [&](size_t k) {
        const TextureData& t = textures[(size_t)fresh[k]];
        if (t.w < 1 || t.h < 1 || t.rgba.size() < (size_t)t.w * (size_t)t.h * 4 || onCard.count(t.version)) return;
        made[k].version = t.version;
        made[k].data = withMips(t, made[k].mips);
        if (const int pack = packing(dev.caps()); inBlocks(pack, t)) made[k].data = blocksOf(pack, made[k].data, t.w, t.h, made[k].mips, fresh.size() < 3);
    });
    for (size_t k = 0; k < fresh.size(); k++) if (made[k].version >= 0) own->prepared[fresh[k]] = std::move(made[k]);
}

// ---------------------------------------------------------------------------------------------- passes

void SceneRenderer::full(const char* ps, const std::vector<View>& in, const void* constants, size_t size, Target out, Format f, Blend blend, const char* name, std::vector<Texture*> reads) {
    PassDesc p;
    p.color = {out};
    const bool whole = !inParts || out.load == Load::Clear;
    if (!whole) p.color[0].load = Load::Keep;
    p.name = name;
    for (const View& v : in) if (v.tex && (v.tex->d.use & (TARGET | DEPTH))) p.reads.push_back(v.tex);
    p.reads.insert(p.reads.end(), reads.begin(), reads.end());
    dev.pass(p);
    PipeDesc d;
    d.ps = ps; d.color = {f}; d.blend = blend;
    dev.bind(dev.set(0, in));
    dev.constants(1, constants, size);
    cover(d, whole);
    dev.endPass();
}

/** The picture, or the parts of it that are wanted. */
void SceneRenderer::cover(PipeDesc d, bool whole) {
    const bool some = inParts && !whole;
    d.vs = some ? "partVs" : "fullVs";
    if (some) d.layout = Layout::Line;
    dev.bind(dev.pipeline(d));
    if (some) dev.vertices(partsBuf.b);
    dev.draw(some ? (int)parts.size() / 7 : 3);
}

void SceneRenderer::onlyParts(const std::vector<uint8_t>& wanted, int across) {
    parts.clear();
    if (wanted.empty() || across <= 0) return;
    const int down = (int)wanted.size() / across;
    for (int y = 0; y < down; y++) for (int x = 0; x < across; x++) {
        if (!wanted[(size_t)(y * across + x)]) continue;
        const int from = x;
        while (x + 1 < across && wanted[(size_t)(y * across + x + 1)]) x++;
        for (const auto& [px, py] : {std::pair{from, y}, {x + 1, y}, {from, y + 1}, {from, y + 1}, {x + 1, y}, {x + 1, y + 1}}) parts.insert(parts.end(), {(float)px * 16, (float)py * 16, 0, 0, 0, 0, 0});
    }
}

/** The photograph that is the sky, on the card. */
void SceneRenderer::readyPhoto(const FrameData& fd) {
    const Panorama* p = fd.panorama.get();
    const int is = p ? p->version : 0;
    const int most = quality.level >= 2 ? 8192 : quality.level == 1 ? 4096 : 2048;
    int first = 0;
    while (p && (p->w >> first) > std::min(most, dev.caps().maxTexture) && first + 1 < p->mips) first++;
    if (is == photoIs && (!photo || !p || photo->d.w == p->w >> first)) return;
    if (photo) { dev.destroy(photo); photo = nullptr; }
    photoIs = is;
    if (!p) return;
    size_t at = 0;
    for (int m = 0; m < first; m++) at += (size_t)(p->w >> m) * (size_t)(p->h >> m) * 4;
    photo = dev.texture({p->w >> first, p->h >> first, Format::RGBA16F, p->mips - first, 1, SAMPLED, false, "photograph of the sky"}, &p->px[at]);
}

/** Puts the puffs of smoke into the order in which they are drawn, and their pictures on the card. false: there are none. */
bool SceneRenderer::readyPuffs(const FrameData& fd, const std::vector<TextureData>& textures, V3 ahead) {
    puffCount = 0;
    std::memset(puffBox, 0, sizeof puffBox);
    if (fd.puffs.empty()) return false;
    for (int i : fd.sheets) if (i < 0 || i >= (int)textures.size() || textures[(size_t)i].w != textures[(size_t)fd.sheets[0]].w || textures[(size_t)i].h != textures[(size_t)i].w || textures[(size_t)i].w % 64) return false;
    const TextureData& first = textures[(size_t)fd.sheets[0]];
    const int half = quality.level < 1 ? 1 : 0, size = first.w >> half;
    if (puffSheets && puffSheets->d.w != size) { dev.destroy(puffSheets); puffSheets = nullptr; }
    if (!puffNone) { const uint8_t none[8] = {}; puffNone = dev.texture({1, 1, Format::RGBA8, 1, 2, SAMPLED, false, "no shadow of smoke"}, none); }
    if (!puffSheets) {
        std::vector<uint8_t> all;
        for (int i : fd.sheets) {
            std::vector<uint8_t> now = textures[(size_t)i].rgba, next;
            for (int m = 0, w = first.w; m < 4 + half; m++, w /= 2) {
                if (m >= half) all.insert(all.end(), now.begin(), now.end());
                next.resize((size_t)(w / 2) * (size_t)(w / 2) * 4);
                for (int y = 0; y < w / 2; y++) for (int x = 0; x < w / 2; x++) for (int c = 0; c < 4; c++) {
                    const size_t a = ((size_t)(y * 2) * (size_t)w + (size_t)(x * 2)) * 4 + (size_t)c, b = a + (size_t)w * 4;
                    next[((size_t)y * (size_t)(w / 2) + (size_t)x) * 4 + (size_t)c] = (uint8_t)((now[a] + now[a + 4] + now[b] + now[b + 4] + 2) / 4);
                }
                now.swap(next);
            }
        }
        puffSheets = dev.texture({size, size, Format::RGBA8, 4, 4, SAMPLED, false, "smoke and fire"}, all.data());
    }
    std::vector<std::pair<float, const Puff*>> order;
    order.reserve(fd.puffs.size());
    for (const Puff& p : fd.puffs) {
        const V3 d = p.at - fd.camPos;
        const float far = d.dot(ahead), wide = std::fabs(p.size);
        if (far < -wide || !(wide > 0) || !std::isfinite(d.x + d.y + d.z)) continue;
        order.push_back({far, &p});
    }
    if (order.empty()) return false;
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<F4> buf;
    buf.reserve(order.size() * 4);
    for (const auto& [far, q] : order) {
        buf.push_back({q->at.x, q->at.y, q->at.z, q->size * 0.5f});
        buf.push_back({q->color.r, q->color.g, q->color.b, std::clamp(q->color.a, 0.0f, 1.0f)});
        buf.push_back({q->turn, std::clamp(q->age, 0.0f, 1.0f) * 63, (float)q->sheet, q->heat});
        buf.push_back({q->along.x, q->along.y, q->along.z, q->tall});
    }
    fill(particles2, BufUse::Storage, buf.data(), buf.size() * 16, 64);
    puffCount = (int)order.size();
    puffBox[13] = (float)(size / 8);
    return true;
}

/** How much sunlight the smoke takes, seen from the sun: into a picture that the shader of the smoke and the ground under it read. */
bool SceneRenderer::shadeOfPuffs(const FrameData& fd) {
    const V3 z = fd.sunDir.norm(), x = (std::fabs(z.y) < 0.99f ? z.cross(V3(0, 1, 0)) : V3(1, 0, 0)).norm(), y = x.cross(z);
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    const V3 axis[3] = {x, y, z};
    for (const Puff& p : fd.puffs) {
        if (p.sheet == Puff::Spark || p.color.a < 0.01f || (p.at - fd.camPos).len() > 150) continue;
        for (int k = 0; k < 3; k++) { const float m = axis[k].dot(p.at), h = std::fabs(p.size) * (k < 2 ? 0.75f : 0.4f); lo[k] = std::min(lo[k], m - h); hi[k] = std::max(hi[k], m + h); }
    }
    if (lo[0] > hi[0]) return false;
    // a little larger and in steps, so that the shadow does not swim while the smoke moves
    for (int k = 0; k < 3; k++) { const float step = std::max(0.25f, (hi[k] - lo[k]) / 16); lo[k] = std::floor(lo[k] / step) * step; hi[k] = std::ceil(hi[k] / step) * step; }
    for (int k = 0; k < 3; k++) { const float s = 1 / std::max(0.01f, hi[k] - lo[k]); puffBox[k * 4] = axis[k].x * s; puffBox[k * 4 + 1] = axis[k].y * s; puffBox[k * 4 + 2] = axis[k].z * s; puffBox[k * 4 + 3] = -lo[k] * s; }
    puffBox[12] = 1;
    if (!puffSun) puffSun = dev.texture({512, 512, Format::RGBA16F, 1, 2, SAMPLED | TARGET, false, "shadow of smoke"});
    PassDesc p;
    p.color = {{puffSun, 0, 0, Load::Clear}, {puffSun, 0, 1, Load::Clear}};
    p.name = "shadow of smoke";
    dev.pass(p);
    PipeDesc d;
    d.vs = "puffShadeVs"; d.ps = "puffShadePs"; d.color = {Format::RGBA16F, Format::RGBA16F}; d.blend = Blend::Add;
    dev.bind(dev.pipeline(d));
    std::vector<View> in(16);
    in[6] = puffSheets; in[10] = particles2.b;
    dev.bind(dev.set(0, in));
    dev.constants(1, puffBox, sizeof puffBox);
    dev.draw(puffCount * 6);
    dev.endPass();
    return true;
}

void SceneRenderer::updateSky(const FrameData& fd) {
    std::vector<float> key = {photo ? (float)photoIs : 0, fd.skyTurn * (photo ? 1 : 0), fd.skyPower * (photo ? 1 : 0), fd.realSky ? 1.0f : 0.0f, fd.dust, fd.skyTop.r, fd.skyTop.g, fd.skyTop.b, fd.skyBottom.r, fd.skyBottom.g, fd.skyBottom.b, fd.sunDir.x, fd.sunDir.y, fd.sunDir.z, fd.sunColor.r, fd.sunColor.g, fd.sunColor.b, fd.clouds};
    skyAge++;
    // a sky that changes all the time (the hour of the day, clouds) is not worth a new light in every frame
    if (skyKey.size() && (key == skyKey ? fd.clouds <= 0 || skyAge < 120 : skyAge < 8 && !exact)) return;
    skyKey = key;
    skyAge = 0;
    // what mirrors in the paint of a car has to be sharper than a sky without a picture
    if (const int size = photo ? quality.level >= 2 ? 512 : 256 : 128; sky->d.w != size) {
        for (Texture** t : {&sky, &skyBlur}) { dev.destroy(*t); *t = dev.texture({size, size, COLOR, 6, 6, SAMPLED | TARGET, true, t == &sky ? "sky" : "sky blurred"}); }
    }
    std::vector<View> noise(8);
    noise[7] = noClouds;
    noise[6] = photo ? photo : black;
    if (fd.realSky) {
        if (!cloudNoise) { const std::vector<uint8_t>& px = billows(); cloudNoise = dev.texture({64, 64, Format::RGBA8, 1, 64, SAMPLED, false, "clouds"}, px.data()); }
        noise[7] = cloudNoise;
    }
    for (int face = 0; face < 6; face++) { const float a[16] = {(float)face, photo ? fd.panorama->aroundSun : 0.0f, 0, photo ? std::max(0.0f, std::log2((float)photo->d.w / (4.0f * (float)sky->d.w))) : 0.0f}; full("envSkyPs", noise, a, sizeof a, {sky, 0, face}, COLOR, Blend::Off, "sky light"); }
    for (int m = 1; m < 6; m++) for (int face = 0; face < 6; face++) { const float a[16] = {(float)face}; full("cubeDownPs", {{}, {}, {}, {}, {}, View(sky, m - 1)}, a, sizeof a, {sky, m, face}, COLOR, Blend::Off, "sky light"); }
    for (int m = 0; m < 6; m++) for (int face = 0; face < 6; face++) { const float a[16] = {(float)face, (float)m / 5, (float)sky->d.w}; full("envSpecularPs", {{}, {}, {}, {}, {}, sky}, a, sizeof a, {skyBlur, m, face}, COLOR, Blend::Off, "sky light"); }
    for (int face = 0; face < 6; face++) { const float a[16] = {(float)face}; full("envDiffusePs", {{}, {}, {}, {}, {}, sky}, a, sizeof a, {skyDiffuse, 0, face}, COLOR, Blend::Off, "sky light"); }
}

// ---------------------------------------------------------------------------------------------- rays

/** Things that glow, as lamps: a ball of light, a line of it for a long one. What has its glow in a picture counts when most of the picture glows. Large areas are left to the rays of the bounced light. */
std::vector<Light> SceneRenderer::glowLamps(const FrameData& fd, std::vector<MeshData>& meshes, std::vector<TextureData>& textures) {
    std::vector<Light> out;
    for (size_t i = 0; i < fd.items.size() && out.size() < 256; i++) {
        const Item3D& it = fd.items[i];
        const Material& m = it.mat;
        if (it.mesh < 0 || (size_t)it.mesh >= own->meshes.size() || it.boneOffset >= 0 || m.kind || !it.lit || m.unlit || it.color.a < 0.5f || (it.emissive <= 0 && m.emissive.r + m.emissive.g + m.emissive.b <= 0)) continue;
        const F4 base = lin(it.color, 1);
        float part[3] = {1, 1, 1}, share = 1;
        if (m.texEmissive >= 0 && (size_t)m.texEmissive < textures.size()) {
            const TextureData& t = textures[(size_t)m.texEmissive];
            auto& known = own->glowOf[m.texEmissive];
            if (known.version != t.version) {
                known = {t.version, {0, 0, 0}, 0};
                const size_t n = (size_t)t.w * (size_t)t.h, step = std::max<size_t>(1, n / 4096);
                size_t count = 0;
                if (t.rgba.size() >= n * 4) for (size_t k = 0; k < n; k += step, count++) { float most = 0; for (size_t c = 0; c < 3; c++) { const float x = lin((float)t.rgba[k * 4 + c] / 255); known.rgb[c] += x; most = std::max(most, x); } known.share += most > 0.05f; }
                if (count) { for (float& c : known.rgb) c /= (float)count; known.share /= (float)count; }
            }
            for (int c = 0; c < 3; c++) part[c] = known.rgb[c];
            share = known.share;
        }
        if (share < 0.3f) continue;                                     // the lights of a car that is one mesh: where they are is not known
        const float L[3] = {(m.emissive.r * part[0] + base.x * it.emissive) * 2, (m.emissive.g * part[1] + base.y * it.emissive) * 2, (m.emissive.b * part[2] + base.z * it.emissive) * 2};
        const float bright = std::max({L[0], L[1], L[2]});
        if (bright < 0.02f) continue;
        Mesh& g = own->meshes[(size_t)it.mesh];
        boundsOf(g, meshes[(size_t)it.mesh]);
        V3 side[3] = {it.model.dir(V3(g.size.x, 0, 0)), it.model.dir(V3(0, g.size.y, 0)), it.model.dir(V3(0, 0, g.size.z))};
        std::sort(side, side + 3, [](const V3& a, const V3& b) { return a.len() > b.len(); });
        const float a = side[0].len(), b = std::max(side[1].len(), 0.002f), c = side[2].len();
        if (b > 2.5f || a > 40) continue;
        const bool tube = a > b * 1.8f;
        // what is seen of it from the side, on the average: never more than it has of a skin. Letters of a sign and small lamps in one mesh shine with what they are, not with the wall they are spread over
        const float wide = (a * b + b * c + c * a) * 0.5f * (g.count > 72 ? 0.8f : 1.0f), full = (g.size.x * g.size.y + g.size.y * g.size.z + g.size.z * g.size.x) * 2;
        const float filled = g.surface > 0 && full > 1e-9f ? std::min(1.0f, g.surface / full * 1.6f) : 1.0f;
        if (filled < 0.02f) continue;                                   // single lights far from each other: where they are is not known
        const float area = wide * filled, power = bright * area / 16;
        if (power < 2e-5f) continue;
        own->glowed[i] = 1;
        const V3 middle = it.model.point(g.mid);
        Light l;
        l.pos = middle;
        for (float* q : {&l.color.r, &l.color.g, &l.color.b}) *q = std::pow(std::max(L[q - &l.color.r], 0.0f) / bright, 1 / 2.2f);
        l.intensity = power;
        l.range = std::clamp(std::sqrt(power * 16 / 0.004f), 0.6f, 30.0f) + (tube ? a * 0.5f : 0);
        l.inner = area * 0.008f / (tube ? a / b : 1) + 0.0002f;
        l.outer = std::clamp(b * 0.5f, 0.004f, 1.2f);
        if (tube) { l.dir = side[0] * (1 / a); l.color.a = a - b * 0.5f; } else { l.dir = V3(0, 1, 0); l.color.a = 0; }        // a: how long the line of light is
        l.type = 2;
        out.push_back(l);
    }
    return out;
}

/** The box around a mesh. */
void SceneRenderer::boundsOf(SceneAssets::Mesh& g, const MeshData& md) {
    if (g.measured) return;
    g.measured = true;
    V3 lo(1e30f, 1e30f, 1e30f), hi(-1e30f, -1e30f, -1e30f);
    for (size_t i = 0; i + 7 < md.verts.size(); i += 8) { const V3 p(md.verts[i], md.verts[i + 1], md.verts[i + 2]); lo = V3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)); hi = V3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)); }
    if (md.verts.size() >= 8) { g.size = hi - lo; g.mid = (hi + lo) * 0.5f; }
    double sum = 0;
    const auto at = [&](uint32_t i) { return V3(md.verts[i * 8], md.verts[i * 8 + 1], md.verts[i * 8 + 2]); };
    const size_t corners = md.verts.size() / 8;
    for (size_t i = 0; i + 2 < md.idx.size(); i += 3) if (md.idx[i] < corners && md.idx[i + 1] < corners && md.idx[i + 2] < corners) { const V3 a = at(md.idx[i]); sum += (at(md.idx[i + 1]) - a).cross(at(md.idx[i + 2]) - a).len(); }
    g.surface = (float)(sum * 0.5);
}

/** Is this mesh a body without holes? Only in one does light that went in come out again. */
bool SceneRenderer::solid(SceneAssets::Mesh& g, const MeshData& md) {
    if (g.closed >= 0) return g.closed > 0;
    std::unordered_map<uint64_t, uint32_t> at;
    std::vector<uint32_t> same(md.verts.size() / 8);
    boundsOf(g, md);
    const V3 lo = g.mid - g.size * 0.5f;
    const float k = 20000 / std::max(1e-9f, std::max({g.size.x, g.size.y, g.size.z}));
    for (size_t i = 0; i < same.size(); i++) {
        uint64_t key = 0;
        for (int c = 0; c < 3; c++) key = key << 21 | (uint64_t)(uint32_t)std::lround((md.verts[i * 8 + (size_t)c] - (c == 0 ? lo.x : c == 1 ? lo.y : lo.z)) * k);
        same[i] = at.emplace(key, (uint32_t)i).first->second;
    }
    // every edge belongs to as many triangles in one direction as in the other
    std::unordered_map<uint64_t, int> edges;
    for (size_t t = 0; t + 2 < md.idx.size(); t += 3) {
        const uint32_t p[3] = {same[(size_t)md.idx[t]], same[(size_t)md.idx[t + 1]], same[(size_t)md.idx[t + 2]]};
        if (p[0] == p[1] || p[1] == p[2] || p[2] == p[0]) continue;
        for (int e = 0; e < 3; e++) { const uint32_t a = p[e], b = p[(e + 1) % 3]; edges[(uint64_t)std::min(a, b) << 32 | std::max(a, b)] += a < b ? 1 : -1; }
    }
    size_t open = 0;
    for (auto& [e, n] : edges) open += n != 0;
    g.closed = !edges.empty() && open * 100 <= edges.size();                    // a small mistake in the model is none
    return g.closed > 0;
}

/** The small copy of a texture for the rays: its layer, -1 = none. */
int SceneRenderer::rayLayer(int tex, std::vector<TextureData>& t) {
    if (tex < 0 || tex >= (int)t.size() || t[(size_t)tex].w < 1 || t[(size_t)tex].once || t[(size_t)tex].rgba.empty()) return -1;
    auto& l = own->rayLayers;
    for (size_t i = 0; i < l.size(); i++) if (l[i].first == tex) { if (l[i].second != t[(size_t)tex].version && own->rayColors) { dev.destroy(own->rayColors); own->rayColors = nullptr; } l[i].second = t[(size_t)tex].version; return (int)i; }
    if (l.size() >= 256) return -1;
    l.push_back({tex, t[(size_t)tex].version});
    if (own->rayColors && own->rayColors->d.layers < (int)l.size()) { dev.destroy(own->rayColors); own->rayColors = nullptr; }
    return (int)l.size() - 1;
}

static float bendOf(const Material& m) { return m.bend > 0 ? std::clamp(m.bend, 1.0f, 4.0f) : 1.5f; }

/** A direction in four bytes, folded to a square: rayNormal in raylib.hlsl. */
static uint32_t foldNormal(const float* n) {
    const float k = std::fabs(n[0]) + std::fabs(n[1]) + std::fabs(n[2]), inv = k > 1e-9f ? 1 / k : 0;
    float x = n[0] * inv, z = n[2] * inv;
    if (n[1] < 0) { const float ox = x; x = (1 - std::fabs(z)) * (ox >= 0 ? 1.0f : -1.0f); z = (1 - std::fabs(ox)) * (z >= 0 ? 1.0f : -1.0f); }
    return (uint32_t)(uint16_t)(int16_t)std::lround(x * 32767) | (uint32_t)(uint16_t)(int16_t)std::lround(z * 32767) << 16;
}

constexpr size_t WET_TRIS = 50000, WET_TURNS = 4;

void SceneRenderer::dryRays() {
    for (Wet& w : wet) { dev.destroy(w.shape); dev.destroy(w.verts); dev.destroy(w.index); }
    wet.clear();
    wetOf = ~0u;
}

void SceneRenderer::wetForRays(const FrameData& fd) {
    const bool any = fd.drops && !fd.drops->empty() && !fd.liquids.empty() && (quality.rayMirror || quality.rayGlass || quality.rayWater || quality.rayBounce);
    if (!any) { if (wetWork.valid()) wetWork.get(); if (!wet.empty()) dryRays(); return; }
    if (wetIn != own) { dryRays(); wetIn = own; }
    if (!wetWork.valid() && wetOf != fd.dropsNow) {
        wetOf = fd.dropsNow;
        wetWork = std::async(std::launch::async, [drops = fd.drops, apart = fd.dropsApart, eye = fd.camPos] {
            std::vector<WetSkin> skins = wetSkins(*drops, apart, eye, 30, WET_TRIS);
            for (WetSkin& s : skins) {
                std::vector<uint32_t> n(s.verts.size() / 8);
                for (size_t i = 0; i < n.size(); i++) n[i] = foldNormal(&s.verts[i * 8 + 3]);
                s.tris.reserve(s.idx.size() / 3 * 7);
                for (size_t k = 0; k + 2 < s.idx.size(); k += 3) { const uint32_t a = n[s.idx[k]]; for (const uint32_t v : {a, n[s.idx[k + 1]], n[s.idx[k + 2]], 0u, 0u, 0u, a & ~1u}) s.tris.push_back(v); }
            }
            return skins;
        });
    }
    if (!wetWork.valid() || (!exact && wetWork.wait_for(std::chrono::seconds(0)) != std::future_status::ready)) return;
    const std::vector<WetSkin> now = wetWork.get();
    for (Wet& w : wet) { dev.destroy(w.shape); dev.destroy(w.verts); dev.destroy(w.index); }
    wet.clear();
    if (own->wetTri == ~0u) { own->wetTri = (uint32_t)(own->rayTris.size() / 7); own->rayTris.resize(own->rayTris.size() + WET_TRIS * WET_TURNS * 7, 0u); }
    uint32_t tri = own->wetTri + (uint32_t)(wetTurn++ % WET_TURNS * WET_TRIS);
    for (const WetSkin& s : now) {
        Wet w;
        w.kind = s.kind; w.tri = tri;
        w.verts = dev.buffer(BufUse::Vertex, s.verts.size() * 4, 32, s.verts.data());
        w.index = dev.buffer(BufUse::Index, s.idx.size() * 4, 4, s.idx.data());
        w.shape = dev.rayShape(w.verts, (int)(s.verts.size() / 8), w.index, (int)s.idx.size());
        if (!w.shape) { dev.destroy(w.verts); dev.destroy(w.index); continue; }
        std::copy(s.tris.begin(), s.tris.end(), own->rayTris.begin() + (ptrdiff_t)((size_t)tri * 7));
        const size_t many = s.idx.size() / 3;
        wetFresh.push_back({tri, (uint32_t)many});
        tri += (uint32_t)many;
        wet.push_back(w);
    }
}

void SceneRenderer::rayLight(ViewState&, const FrameData& fd, std::vector<MeshData>& meshes, std::vector<TextureData>& textures) {
    // numbers in pictures (bumps, roughness) lie among the colours, which the card reads as light
    static const std::vector<uint8_t> asLight = [] { std::vector<uint8_t> t(256); for (int i = 0; i < 256; i++) { const double x = i / 255.0; t[(size_t)i] = (uint8_t)std::lround(255 * (x <= 0.0031308 ? x * 12.92 : 1.055 * std::pow(x, 1 / 2.4) - 0.055)); } return t; }();
    seeThrough = false;
    struct Thing { F4 color, emissive, uv, more, pattern; int32_t at[4], maps[4]; };       // as RayThing in raylib.hlsl
    std::vector<Thing> things;
    std::vector<RayThing> scene;
    for (auto& [id, x] : own->bent) x.used = false;
    size_t bentPoints = 0;
    uint64_t unnamed = 0;
    const size_t layersBefore = own->rayLayers.size();
    if (own->rayTris.size() > (32u << 20)) {                  // is most of it of shapes that no longer exist? Begin again
        size_t live = 0;
        for (const Mesh& m : own->meshes) if (m.hasTris) live += (size_t)m.count / 3 * 7;
        if (live < own->rayTris.size() / 2) {
            own->wetTri = ~0u; dryRays();
            for (Mesh& m : own->meshes) m.hasTris = false;
            own->rayTris.clear();
            own->rayTrisOnCard = 0;
            dev.destroy(own->rayTriBuf);                     // frames that are on their way still read it
            own->rayTriBuf = nullptr;
        }
    }
    for (const Item3D& it : fd.items) {
        const size_t nth = (size_t)(&it - fd.items.data());
        if (!it.rays || it.mesh < 0 || (size_t)it.mesh >= own->meshes.size() || it.mat.kind == 2 || it.mat.kind == 3 || it.color.a <= 0.002f) continue;
        const bool clear = it.color.a < 0.999f || it.mat.alpha == 2 || it.mat.glass > 0.01f;                   // seen by rays that look into mirrors and through glass, and it takes a part of the sun
        const bool bends = it.boneOffset >= 0;
        const bool unlit = !it.lit || it.mat.unlit;
        if (unlit && !it.castShadow) continue;                                                // a painted sky
        Mesh& g = own->meshes[(size_t)it.mesh];
        const MeshData& md = meshes[(size_t)it.mesh];
        if (!g.verts) continue;
        RayShape* bentNow = nullptr;
        if (bends) {
            // a figure: its points are moved by the bones here, and make a new shape
            const size_t n = md.verts.size() / 8;
            if (md.skin.size() < n * 8 || (bentPoints += n) > 250000 || (it.model.point(g.center) - fd.camPos).len() > 60 || (size_t)(it.boneOffset + it.boneCount) * 16 > fd.bones.size()) continue;
            uint64_t key = (it.id ? it.id : ~unnamed++) * 0x9E3779B97F4A7C15ull ^ (uint64_t)it.mesh;
            if (own->bent.count(key) && own->bent[key].used) key = ~unnamed++ * 0x9E3779B97F4A7C15ull;                // the same thing twice in one picture
            SceneAssets::Bent& kept = own->bent[key];
            const float* bones = &fd.bones[(size_t)it.boneOffset * 16];
            const size_t numbers = (size_t)it.boneCount * 16;
            bool still = kept.shape && kept.version == md.version && kept.bones.size() == numbers;
            // less than what a ray starts away from a surface is not seen. Films take every move
            for (size_t i = 0; still && i < numbers; i++) still = std::fabs(kept.bones[i] - bones[i]) <= (exact ? 0.0f : i % 16 < 12 ? 0.0003f : 0.002f);
            kept.used = true;
            if (still) bentNow = kept.shape;
            else {
            std::vector<float> now(n * 8);
            const auto bend = [&](size_t from, size_t to) {
                for (size_t i = from; i < to; i++) {
                    const float *v = &md.verts[i * 8], *w = &md.skin[i * 8];
                    float o[3] = {};
                    for (int k = 0; k < 4; k++) if (w[4 + k] > 0) { const int b = std::clamp((int)w[k], 0, it.boneCount - 1); const float* m = &fd.bones[(size_t)(it.boneOffset + b) * 16]; for (int a = 0; a < 3; a++) o[a] += (m[a] * v[0] + m[4 + a] * v[1] + m[8 + a] * v[2] + m[12 + a]) * w[4 + k]; }
                    for (int a = 0; a < 3; a++) now[i * 8 + (size_t)a] = o[a];
                }
            };
            if (n > 8000) parallelFor(8, [&](size_t k) { bend(n * k / 8, n * (k + 1) / 8); }); else bend(0, n);
            Buffer* b = dev.buffer(BufUse::Vertex, now.size() * 4, 32, now.data());
            bentNow = dev.rayShape(b, (int)n, g.index, g.count);
            dev.destroy(kept.shape);
            if (kept.verts) dev.destroy(kept.verts);
            kept.verts = b; kept.shape = bentNow; kept.version = md.version;
            kept.bones.assign(bones, bones + numbers);
            }
            if (!bentNow) continue;
        }
        if (!g.hasTris || (!bends && !g.shape)) {
            if (!bends && !g.shape) { g.shape = dev.rayShape(g.verts, (int)(md.verts.size() / 8), g.index, g.count); if (!g.shape) continue; }
            if (!g.hasTris) {
            g.hasTris = true;
            g.rayTri = (uint32_t)(own->rayTris.size() / 7);
            const auto normal = foldNormal;
            auto half = [](float f) {
                uint32_t b; std::memcpy(&b, &f, 4);
                const int e = (int)(b >> 23 & 255) - 112;
                return (b >> 16 & 0x8000) | (e <= 0 ? 0 : e >= 31 ? 0x7BFF : (uint32_t)e << 10 | (b >> 13 & 1023));
            };
            for (size_t k = 0; k + 2 < md.idx.size(); k += 3) {
                for (size_t j = 0; j < 3; j++) own->rayTris.push_back(normal(&md.verts[(size_t)md.idx[k + j] * 8 + 3]));
                for (size_t j = 0; j < 3; j++) { const float* q = &md.verts[(size_t)md.idx[k + j] * 8 + 6]; own->rayTris.push_back(half(q[0]) | half(q[1]) << 16); }
                // where the picture's u goes on this triangle; the lowest bit: v goes the other way round
                const float *a = &md.verts[(size_t)md.idx[k] * 8], *b = &md.verts[(size_t)md.idx[k + 1] * 8], *c = &md.verts[(size_t)md.idx[k + 2] * 8];
                const V3 e1(b[0] - a[0], b[1] - a[1], b[2] - a[2]), e2(c[0] - a[0], c[1] - a[1], c[2] - a[2]);
                const float u1 = b[6] - a[6], v1 = b[7] - a[7], u2 = c[6] - a[6], v2 = c[7] - a[7], det = u1 * v2 - u2 * v1;
                const V3 tu = e1 * v2 - e2 * v1;
                const float dir[3] = {det < 0 ? -tu.x : tu.x, det < 0 ? -tu.y : tu.y, det < 0 ? -tu.z : tu.z};
                own->rayTris.push_back((normal(dir) & ~1u) | (det < 0 ? 1u : 0u));
            }
            }
        }
        const Material& m = it.mat;
        Thing t;
        t.color = lin(it.color, it.color.a);
        t.color.x *= md.tint.r; t.color.y *= md.tint.g; t.color.z *= md.tint.b;
        if (m.kind == 4 && fd.panorama) t.color = {fd.panorama->ground[0], fd.panorama->ground[1], fd.panorama->ground[2], 1};
        if (m.pattern > 0) t.pattern = lin(m.patColor, m.patColor.a);
        const int color = rayLayer(m.kind == 1 ? m.texFar : m.texAlbedo, textures), glow = m.kind == 1 ? -1 : rayLayer(m.texEmissive, textures);
        if (color < 0 && m.texAlbedo >= 0 && (size_t)m.texAlbedo < textures.size() && textures[(size_t)m.texAlbedo].once) { const float* c = textures[(size_t)m.texAlbedo].mean; t.color.x *= c[0]; t.color.y *= c[1]; t.color.z *= c[2]; }
        t.emissive = {m.emissive.r * 2 + t.color.x * it.emissive * 2, m.emissive.g * 2 + t.color.y * it.emissive * 2, m.emissive.b * 2 + t.color.z * it.emissive * 2, m.alpha == 1 ? m.cutoff : -1};
        if (unlit) { t.emissive.x += t.color.x; t.emissive.y += t.color.y; t.emissive.z += t.color.z; t.color.x = t.color.y = t.color.z = 0; }
        const int shine = m.kind == 1 ? -1 : rayLayer(m.texMR, textures), bumps = m.kind == 1 ? -1 : rayLayer(m.texNormal, textures);
        t.uv = {m.uvScale[0], m.uvScale[1], m.texMR >= 0 && shine < 0 ? 0 : m.metal, m.texMR >= 0 && shine < 0 ? 1 : m.rough};
        t.more = {m.normalScale, std::clamp(m.coat, 0.0f, 1.0f), m.glass > 0.01f ? std::clamp(m.glass, 0.0f, 1.0f) : clear ? 1 - it.color.a : 0, m.glass > 0.01f && solid(g, md) ? bendOf(m) : 1};
        t.at[0] = (int32_t)g.rayTri; t.at[1] = color; t.at[2] = glow; t.at[3] = bumps;
        t.maps[0] = shine; t.maps[1] = m.pattern; std::memcpy(&t.maps[2], &m.patScale, 4); t.maps[3] = (clear ? 1 : 0) | (nth < own->glowed.size() && own->glowed[nth] ? 2 : 0);
        RayThing r;
        r.shape = bends ? bentNow : g.shape;
        rows(it.model, r.row);
        r.id = (uint32_t)things.size();
        r.mask = clear ? it.castShadow && !unlit ? 12 : 4 : it.castShadow ? (t.maps[3] & 2 ? 3 : 19) : 1;            // 1: seen, 2: throws shadows, 16: and does not glow; what is see-through: 4 seen in mirrors, 8 takes a part of the light
        r.opaque = m.alpha != 1 && !clear;
        seeThrough |= (r.mask & 8) != 0;
        scene.push_back(r);
        things.push_back(t);
    }
    wetForRays(fd);
    for (const Wet& w : wet) {
        if ((size_t)w.kind >= fd.liquids.size()) continue;
        const LiquidKind& l = fd.liquids[(size_t)w.kind];
        const bool clear = l.milky < 0.3f && l.metal < 0.5f && l.glow <= 0 && l.clear > 0.1f;
        Thing t;
        t.color = {lin(l.color.r), lin(l.color.g), lin(l.color.b), 1};
        // a hand wide, as it is looked at here: how much of its colour the light takes on the way
        if (clear) for (float* q : {&t.color.x, &t.color.y, &t.color.z}) *q = std::pow(std::max(*q, 0.004f), std::min(3.0f, 1.2f / l.clear));
        t.emissive = {t.color.x * l.glow, t.color.y * l.glow, t.color.z * l.glow, -1};
        if (l.glow > 1) { t.color.x *= 0.15f; t.color.y *= 0.15f; t.color.z *= 0.15f; }
        t.uv = {1, 1, l.metal, l.rough};
        t.more = {1, 0, clear ? 1.0f : 0.0f, clear ? 1.33f : 1.0f};
        t.at[0] = (int32_t)w.tri; t.at[1] = t.at[2] = t.at[3] = -1;
        t.maps[0] = -1; t.maps[1] = 0; t.maps[2] = 0; t.maps[3] = clear ? 1 : 0;
        RayThing r;
        r.shape = w.shape;
        r.row[0] = r.row[5] = r.row[10] = 1;
        r.id = (uint32_t)things.size();
        r.mask = clear ? 4 : l.glow > 0 ? 3 : 19;                   // what it does to the light of the sun is known already (tint.hlsl)
        r.opaque = true;
        scene.push_back(r);
        things.push_back(t);
    }
    for (auto i = own->bent.begin(); i != own->bent.end();) {
        if (i->second.used) { ++i; continue; }
        dev.destroy(i->second.shape);
        if (i->second.verts) dev.destroy(i->second.verts);
        i = own->bent.erase(i);
    }
    // what is new is written behind the rest: a streamed world brings something every moment
    if (own->rayTriBuf && own->rayTris.size() * 4 > own->rayTriBuf->size) { dev.destroy(own->rayTriBuf); own->rayTriBuf = nullptr; }
    if (!own->rayTriBuf) {
        const size_t room = std::max<size_t>(own->rayTris.size() / 7 * 3 / 2, 4096) * 28;
        own->rayTriBuf = dev.buffer(BufUse::Storage, room, 28);
        own->rayTrisOnCard = 0;
    }
    if (own->rayTrisOnCard < own->rayTris.size()) { dev.fill(own->rayTriBuf, own->rayTrisOnCard * 4, &own->rayTris[own->rayTrisOnCard], (own->rayTris.size() - own->rayTrisOnCard) * 4); own->rayTrisOnCard = own->rayTris.size(); }
    for (const auto& [from, many] : wetFresh) dev.fill(own->rayTriBuf, (size_t)from * 28, &own->rayTris[(size_t)from * 7], (size_t)many * 28);
    wetFresh.clear();
    // what rays see of a texture: as fine as there is room for all of them
    const size_t many = own->rayLayers.size();
    const int size = quality.rayLevel >= RaysUltra ? many <= 40 ? 1024 : many <= 128 ? 512 : 256 : quality.rayLevel >= RaysHigh && many <= 64 ? 512 : 256;
    if (!own->rayColors || own->rayColors->d.w != size || own->rayLayers.size() > layersBefore) {
        const int layers = std::max(2, (int)(own->rayLayers.size() + 7) / 8 * 8);
        if (own->rayColors) dev.destroy(own->rayColors);
        std::vector<uint8_t> px((size_t)size * size * 4 * (size_t)layers, 255);
        for (size_t l = 0; l < own->rayLayers.size(); l++) {
            const TextureData& t = textures[(size_t)own->rayLayers[l].first];
            uint8_t* o = &px[l * (size_t)size * (size_t)size * 4];
            for (int y = 0; y < size; y++) for (int x = 0; x < size; x++, o += 4) {
                // the average of up to 4 × 4 pixels under this one
                const int x0 = x * t.w / size, x1 = std::max(x0 + 1, (x + 1) * t.w / size), y0 = y * t.h / size, y1 = std::max(y0 + 1, (y + 1) * t.h / size), sx = std::max(1, (x1 - x0) / 4), sy = std::max(1, (y1 - y0) / 4);
                int sum[4] = {}, n = 0;
                for (int b = y0; b < y1; b += sy) for (int a = x0; a < x1; a += sx, n++) for (int c = 0; c < 4; c++) sum[c] += t.rgba[((size_t)b * (size_t)t.w + (size_t)a) * 4 + (size_t)c];
                for (int c = 0; c < 4; c++) o[c] = t.srgb || c == 3 ? (uint8_t)(sum[c] / n) : asLight[sum[c] / n];
            }
        }
        own->rayColors = dev.texture({size, size, Format::SRGBA8, 1, layers, SAMPLED, false, "textures for rays"}, px.data());
    }
    fill(rayThings, BufUse::Storage, things.data(), things.size() * sizeof(Thing), sizeof(Thing));
    dev.rayScene(scene, rayThings.b, own->rayTriBuf);
}

/** kind: 0 shadow, 1 depth and normals, 2 light, 3 light of transparent things, 4 mask of the selection, 8 only depth, 9 only depth, but of everything that is not see-through. many: how many points a pixel of the targets has */
void SceneRenderer::drawBatches(const FrameData&, std::vector<TextureData>& textures, const std::vector<float>& planes, int kind, Format color, Format depth) {
    const Pipeline* bound = nullptr;
    const Set* mat = nullptr;
    int lastMesh = -1;
    for (const Batch& b : batches) {
        if (kind >= 10 ? !b.blended || !b.casts : kind == 0 ? !b.casts || b.blended : kind == 8 ? b.blended || b.cut : kind == 3 ? !b.blended || b.glass : kind == 4 ? false : kind == 9 ? b.blended : kind >= 6 ? !b.glass : b.blended) continue;
        const Mesh& m = own->meshes[(size_t)b.mesh];
        PipeDesc d;
        d.samples = many;
        d.layout = b.skinned ? Layout::MeshSkin : Layout::Mesh;
        d.depth = depth;
        d.cull = b.back ? Cull::Back : Cull::None;
        if (kind == 0) { d.vs = b.skinned ? "shadowSkinVs" : "shadowVs"; d.ps = b.cut ? "shadowCutPs" : ""; d.cmp = Cmp::GreaterEqual; d.depthWrite = true; d.cull = Cull::None; d.slopeBias = -1.5f; d.bias = -1; d.clampDepth = !lampShadow; }
        else {
            d.vs = b.skinned ? "meshSkinVs" : "meshVs";
            d.ps = kind == 1 ? bare ? b.cut ? "motionCutPs" : "motionPs" : "prePs" : kind == 5 ? "aroundPs" : kind == 4 ? "maskPs" : quality.rays ? "litRayPs" : "litPs";
            d.color = {color};
            if (kind == 1) { if (bare) d.color = {Format::RG16F}; else d.color = {Format::RGBA16F, Format::RG16F}; d.cmp = Cmp::GreaterEqual; d.depthWrite = true; }
            else if (kind == 2) d.cmp = Cmp::Equal;
            else if (kind == 3) { d.cmp = Cmp::GreaterEqual; d.blend = Blend::Alpha; }
            else if (kind == 7) { d.ps = quality.rays ? "glassRayPs" : "glassPs"; d.cmp = Cmp::Equal; }
            else if (kind == 6) { d.ps = "glassMotionPs"; d.color = {Format::RG16F}; d.cmp = Cmp::GreaterEqual; d.depthWrite = true; }
            else if (kind == 8) { d.ps = ""; d.color = {}; d.cmp = Cmp::GreaterEqual; d.depthWrite = true; }
            else if (kind == 10) { d.vs = b.skinned ? "tintSkinVs" : "tintVs"; d.ps = "tintPs"; d.blend = Blend::Add; d.cull = Cull::None; d.clampDepth = true; }
            else if (kind == 11) { d.vs = b.skinned ? "shadowSkinVs" : "shadowVs"; d.ps = ""; d.color = {}; d.cmp = Cmp::GreaterEqual; d.depthWrite = true; d.cull = Cull::None; d.clampDepth = true; }
            else if (kind == 9) { d.ps = b.cut ? "motionCutPs" : ""; d.color = {}; d.cmp = Cmp::GreaterEqual; d.depthWrite = true; }
            else if (kind == 5) { d.cmp = Cmp::GreaterEqual; d.depthWrite = true; d.cull = Cull::None; }
        }
        bool first = true;
        auto run = [&](int from, int to, int lod) {
            if (first) {
                first = false;
                Pipeline* p = dev.pipeline(d);
                if (p != bound) { dev.bind(p); bound = p; }
                if (kind != 4 && ((kind != 0 && kind != 9) || b.cut)) {
                    std::vector<View> v(8);
                    v[7] = tintNow ? tintNow : noClouds;
                    if (kind == 7) { v[5] = behindGlass; v[6] = depthBehind; }
                    for (int k = 0; k < 5; k++) { Texture* t = k == 0 && b.tex[0] == PHOTO ? photo : texture(b.tex[k], textures); v[(size_t)k] = t ? t : k == 1 ? flatNormal : dev.white(); }
                    Set* s = dev.set(1, v);
                    if (s != mat) { dev.bind(s); mat = s; }
                }
                if (lastMesh != b.mesh) { dev.vertices(m.verts); if (m.skin) dev.vertices(m.skin, 1); dev.indices(m.index); lastMesh = b.mesh; }
            }
            const uint32_t c[4] = {(uint32_t)from};
            dev.constants(2, c, sizeof c);
            const SceneAssets::Lod& l = m.lods[std::min(lod, m.lodCount - 1)];
            dev.drawIndexed(l.count, l.first, 0, to - from);
            stats.draws++;
            stats.instances += to - from;
            stats.triangles += l.count / 3 * (to - from);
        };
        // neighbours that are seen are drawn together, small gaps are drawn too
        int from = -1, last = -1, lod = 0;
        for (int i = b.first; i < b.first + b.count; i++) {
            const Sphere& s = spheres[(size_t)i];
            const bool seen = (s.always || sees(planes, s.c, s.r)) && !(kind != 0 && kind != 4 && kind != 5 && kind < 10 && s.hidden) && (kind != 0 || (s.casts && !(lampShadow && s.glows) && (!castPart || s.moving == (castPart == 2)))) && (kind != 4 || s.selected) && (kind != 5 || ((s.c - aroundAt).len() > s.r * 0.9f || s.r > 4));        // what holds the camera, or is held before it, would fill the cube
            if (!seen) { stats.culled++; if (from >= 0 && (i - last > 3 || kind == 4 || castPart)) { run(from, last + 1, lod); from = -1; } continue; }
            int mine = kind == 0 || kind == 5 || kind >= 10 ? s.shadowLod : s.lod;
            // the far maps are coarse: what is smaller than half of their squares is not seen in them
            if (kind == 0 && shadowTexel > 0) while (mine + 1 < m.lodCount && m.lods[mine + 1].error * s.error < shadowTexel * 0.5f) mine++;
            if (from >= 0 && mine != lod) { run(from, last + 1, lod); from = -1; }
            if (from < 0) from = i;
            lod = mine;
            last = i;
        }
        if (from >= 0) run(from, last + 1, lod);
    }
}

/** The drops of all liquids and what these are like, for the card. */
void SceneRenderer::readyDrops(const FrameData& fd) {
    if (dropsNow == fd.dropsNow && drops.b && kindsOf == fd.liquids.size()) return;
    fill(drops, BufUse::Storage, fd.drops->data(), fd.drops->size() * 4, 48);
    dropsNow = fd.dropsNow; kindsOf = fd.liquids.size();
    std::vector<float> kinds;
    for (const LiquidKind& l : fd.liquids) for (const float x : {lin(l.color.r), lin(l.color.g), lin(l.color.b), l.clear, l.milky, l.rough, l.metal, l.glow, l.foam, 0.0f, 0.0f, 0.0f}) kinds.push_back(x);
    fill(liquidKinds, BufUse::Storage, kinds.data(), kinds.size() * 4, 48);
}

/** What glass and liquids do to the sunlight that goes through them, as a picture from where the sun stands: see shaders/tint.hlsl. */
void SceneRenderer::sunThroughThings(const FrameData& fd, std::vector<TextureData>& textures, bool sunny) {
    tintNow = nullptr;
    std::fill(tintAt, tintAt + 12, 0.0f);
    if (!sunny || weak() || quality.level < 1) return;
    const bool wet = fd.drops && !fd.drops->empty() && !fd.liquids.empty();
    // near the camera, more of it where it looks
    const float across = 26, high = 240;
    const V3 to = V3(-fd.sunDir.x, -fd.sunDir.y, -fd.sunDir.z).norm(), x = (std::fabs(to.y) < 0.95f ? to.cross(V3(0, 1, 0)) : to.cross(V3(1, 0, 0))).norm(), y = x.cross(to), ahead(-fd.view.m[2], -fd.view.m[6], -fd.view.m[10]);
    const V3 mid = fd.camPos + ahead * (across * 0.34f);
    const int n = quality.level >= 3 ? 1536 : quality.level == 2 ? 1024 : 768;
    const float texel = across / (float)n, mx = std::floor(mid.dot(x) / texel) * texel, my = std::floor(mid.dot(y) / texel) * texel, mz = std::floor(mid.dot(to));
    const float at[12] = {x.x / across, x.y / across, x.z / across, 0.5f - mx / across, y.x / across, y.y / across, y.z / across, 0.5f - my / across, 1, 1 / across, -mz, 0};
    M4 m{};
    for (int k = 0; k < 3; k++) { m.m[k * 4] = at[k] * 2; m.m[k * 4 + 1] = -at[4 + k] * 2; m.m[k * 4 + 2] = (&to.x)[k] / high; }
    m.m[12] = at[3] * 2 - 1; m.m[13] = 1 - at[7] * 2; m.m[14] = 0.5f - mz / high; m.m[15] = 1;
    const std::vector<float> planes = planesOf(m, false);
    bool glass = false;
    for (const Batch& b : batches) if (b.blended && b.casts) for (int i = b.first; i < b.first + b.count && !glass; i++) glass = spheres[(size_t)i].always || sees(planes, spheres[(size_t)i].c, spheres[(size_t)i].r);
    if (!glass && !wet) return;
    if (tintMap && tintMap->d.w != n) for (Texture** t : {&tintMap, &tintDepth, &tintRaw[0], &tintRaw[1], &tintRaw[2]}) if (*t) { dev.destroy(*t); *t = nullptr; }
    constexpr int SMALLER = 6;
    const auto make = [&](Texture*& t, int layers, Format f, uint8_t use, const char* name) { if (!t) t = dev.texture({n, n, f, layers > 1 ? SMALLER : 1, layers, use, false, name}); };
    make(tintMap, 2, COLOR, SAMPLED | TARGET, "light through things"); make(tintDepth, 1, Format::D32F, SAMPLED | DEPTH, "light through things: height"); make(tintRaw[0], 1, COLOR, SAMPLED | TARGET, "light through glass");
    if (wet) { readyDrops(fd); make(tintRaw[1], 1, COLOR, SAMPLED | TARGET, "light through liquids"); make(tintRaw[2], 1, COLOR, SAMPLED | TARGET, "light through liquids: smooth"); }
    // the shaders of the drops ask where the picture lies
    std::memcpy(tintAt, at, sizeof at);
    tintSet();
    std::vector<View> none(16), in(16);
    none[10] = instances.b; none[14] = bones.b;
    if (wet) { in[10] = drops.b; in[12] = liquidKinds.b; }
    const float k[20] = {0.95f, 0, 2.0f, 0, high};
    const auto drip = [&](const char* ps, Format color, Format depth) {
        PipeDesc d;
        d.vs = "dropSunVs"; d.ps = ps;
        if (color != Format::None) { d.color = {color}; d.blend = Blend::Add; }
        if (depth != Format::None) { d.depth = depth; d.cmp = Cmp::GreaterEqual; d.depthWrite = true; }
        dev.bind(dev.pipeline(d));
        dev.bind(dev.set(0, in));
        dev.constants(1, k, sizeof k);
        dev.draw((int)(fd.drops->size() / 12) * 6);
        stats.draws++;
    };
    {
        PassDesc p;
        p.depth = {tintDepth, 0, 0, Load::Clear, {0}};
        p.name = "light through things";
        dev.pass(p);
        if (glass) { dev.bind(dev.set(0, none)); dev.constants(1, &m, 64); drawBatches(fd, textures, planes, 11, Format::None, Format::D32F); }
        if (wet) drip("dropSunDepthPs", Format::None, Format::D32F);
        dev.endPass();
    }
    for (int i = 0; i < (wet ? 2 : 1); i++) {
        PassDesc p;
        p.color = {{tintRaw[i], 0, 0, Load::Clear}};
        p.name = "light through things";
        dev.pass(p);
        if (i) drip("dropSunPs", COLOR, Format::None);
        else if (glass) { dev.bind(dev.set(0, none)); dev.constants(1, &m, 64); drawBatches(fd, textures, planes, 10, COLOR, Format::None); }
        dev.endPass();
    }
    const float wide = std::max(1.5f, fd.dropsApart * 1.5f / texel);
    if (wet) for (int i = 0; i < 2; i++) {
        const float b[20] = {i ? 0 : 1 / (float)n, i ? 1 / (float)n : 0, wide};
        full("tintBlurPs", {tintRaw[1 + i]}, b, sizeof b, {tintRaw[2 - i]}, COLOR, Blend::Off, "light through things: smooth");
    }
    const float step = std::max(2.0f, fd.dropsApart / texel);
    for (int i = 0; i < 2; i++) {
        const float b[20] = {step / (float)n, step * texel, (float)i, wet ? 1.0f : 0.0f, high};
        full("sunTintPs", {tintRaw[0], wet ? tintRaw[1] : black, tintDepth}, b, sizeof b, {tintMap, 0, i}, COLOR, Blend::Off, "light through things");
        for (int k = 1; k < SMALLER; k++) full("copyPs", {View(tintMap, k - 1, i)}, nullptr, 0, {tintMap, k, i}, COLOR, Blend::Off, "light through things: smaller");
    }
    tintNow = tintMap;
}

/** Marks the things that nobody can see because something large stands before them. items: which item each sphere is. */
void SceneRenderer::hideThings(const FrameData& fd, const M4& viewProj, std::vector<MeshData>& meshes, const std::vector<int>& items) {
    if (hideRest > 0) { hideRest--; return; }
    const auto began = std::chrono::steady_clock::now();
    const std::vector<float> planes = planesOf(viewProj, false);
    struct Wall { float size; int batch, n, tris; };
    std::vector<Wall> walls;
    std::vector<int> seen;
    size_t work = 0;
    for (size_t i = 0; i < batches.size(); i++) {
        const Batch& b = batches[i];
        const Mesh& g = own->meshes[(size_t)b.mesh];
        for (int n = b.first; n < b.first + b.count; n++) {
            const Sphere& s = spheres[(size_t)n];
            if (!s.always && !sees(planes, s.c, s.r)) continue;
            const int tris = g.lods[std::min((int)s.lod, g.lodCount - 1)].count / 3;
            work += (size_t)tris + 200;
            if (!s.always) seen.push_back(n);
            const Material& m = fd.items[(size_t)items[(size_t)n]].mat;
            const float size = s.r / std::max(0.1f, (s.c - fd.camPos).len());
            if (!b.blended && !b.glass && !b.cut && !b.skinned && m.kind <= 1 && tris <= 6000 && size > 0.06f) walls.push_back({size, (int)i, n, tris});
        }
    }
    if (work < 20000 || walls.empty()) return;                        // so little is drawn faster than it is looked at
    std::sort(walls.begin(), walls.end(), [](const Wall& a, const Wall& b) { return a.size != b.size ? a.size > b.size : a.n < b.n; });
    behind.begin(viewProj, NEAR);
    behind.gather();
    int count = 0;
    for (const Wall& w : walls) {
        if (behind.triangles + (size_t)w.tris > 20000 || count >= 400) continue;
        const Batch& b = batches[(size_t)w.batch];
        const MeshData& md = meshes[(size_t)b.mesh];
        const Mesh& g = own->meshes[(size_t)b.mesh];
        const int lod = std::min((int)spheres[(size_t)w.n].lod, g.lodCount - 1);
        const auto known = lod ? simple.find(g.version) : simple.end();
        if (md.version != g.version || (lod && known == simple.end())) continue;
        const uint32_t* idx = lod ? known->second->idx.data() : &md.idx[0];
        behind.add(fd.items[(size_t)items[(size_t)w.n]].model, &md.verts[0], idx + g.lods[lod].first, (size_t)g.lods[lod].count, b.back);
        count++;
    }
    behind.draw();
    std::atomic<size_t> saved{0};
    std::atomic<int> hidden{0};
    const auto look = [&](size_t from, size_t to) {
        for (size_t i = from; i < to; i++) {
            const int n = seen[i];
            const Item3D& it = fd.items[(size_t)items[(size_t)n]];
            const Mesh& g = own->meshes[(size_t)it.mesh];
            if (!behind.hides(it.model, g.mid - g.size * 0.5f, g.mid + g.size * 0.5f)) continue;
            spheres[(size_t)n].hidden = true;
            hidden++;
            saved += (size_t)g.lods[std::min((int)spheres[(size_t)n].lod, g.lodCount - 1)].count / 3 + 200;
        }
    };
    const size_t parts = seen.size() > 2000 ? 6 : 1;
    parallelFor(parts, [&](size_t k) { look(seen.size() * k / parts, seen.size() * (k + 1) / parts); });
    stats.hidden += hidden;
    // under an open sky there is nothing to find: then it is looked for less and less often
    hideFailed = saved * 20 < work ? std::min(hideFailed + 1, 6) : 0;
    hideRest = hideFailed > 1 ? 1 << hideFailed : 0;
    stats.hideMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - began).count();
}

/** Grass on every terrain near the camera: tiles of blades that the vertex shader makes out of the heights and the paint of the ground. */
void SceneRenderer::drawGrass(const FrameData& fd, std::vector<TextureData>& textures, const std::vector<float>& planes, bool lit) {
    constexpr int SIDE = 32;
    for (const Ground& g : fd.grounds) {
        if (g.grass <= 0 || g.size <= 0) continue;
        Texture *heights = texture(g.heights, textures), *paint = texture(g.paint, textures);
        if (!heights || !paint) continue;
        PipeDesc d;
        d.vs = "grassVs"; d.ps = !lit ? bare ? "grassMotionPs" : "grassPrePs" : quality.rays ? "grassRayPs" : "grassPs"; d.depth = Format::D32F; d.samples = many;
        if (many > 1 && !lit) { d.ps = "grassMotionPs"; d.cmp = Cmp::GreaterEqual; d.depthWrite = true; }
        else if (lit) { d.color = {COLOR}; d.cmp = Cmp::Equal; } else { if (bare) d.color = {Format::RG16F}; else d.color = {Format::RGBA16F, Format::RG16F}; d.cmp = Cmp::GreaterEqual; d.depthWrite = true; }
        dev.bind(dev.pipeline(d));
        dev.bind(dev.set(1, std::vector<View>{heights, paint, {}, {}, {}, {}, {}, tintNow ? tintNow : noClouds}));
        const float scale = std::clamp(g.grassHeight / 0.45f, 0.4f, 4.0f);
        for (int ring = 0; ring < 2; ring++) {
            const float reach = ring ? quality.grassFar : quality.grassNear, gap = quality.grassGap * (ring ? 3.0f : 1.0f) * std::sqrt(scale), tile = gap * SIDE;
            if (reach <= 0) continue;
            const F4 color = lin(g.color, ring ? 2.0f : quality.level > 1 ? 4.0f : 3.0f);
            const int cx = (int)std::floor(fd.camPos.x / tile), cz = (int)std::floor(fd.camPos.z / tile), n = (int)std::ceil(reach / tile);
            for (int z = cz - n; z <= cz + n; z++) for (int x = cx - n; x <= cx + n; x++) {
                const float mx = ((float)x + 0.5f) * tile, mz = ((float)z + 0.5f) * tile, dist = std::hypot(mx - fd.camPos.x, mz - fd.camPos.z);
                if (dist > reach + tile * 0.71f || (ring && dist < quality.grassNear * 0.7f - tile * 0.71f)) continue;
                if (std::fabs(mx - g.at.x) > g.size / 2 + tile / 2 || std::fabs(mz - g.at.z) > g.size / 2 + tile / 2) continue;
                // the height of the ground under the middle of the tile
                const TextureData& t = textures[(size_t)g.heights];
                const int px = std::clamp((int)(((mx - g.at.x) / g.size + 0.5f) * (float)(t.w - 1)), 0, t.w - 1), pz = std::clamp((int)(((mz - g.at.z) / g.size + 0.5f) * (float)(t.h - 1)), 0, t.h - 1);
                const uint8_t* q = &t.rgba[((size_t)pz * (size_t)t.w + (size_t)px) * 4];
                const float y = g.at.y + g.low + (float)(q[0] << 8 | q[1]) / 65535 * g.range;
                if (!sees(planes, V3(mx, y, mz), tile * 1.1f + g.grassHeight * 1.5f)) continue;
                const float w = 0.011f * std::sqrt(scale) * (ring ? 3.2f : std::sqrt(quality.grassGap / 0.17f)), k[24] = {(float)x * SIDE, (float)z * SIDE, (float)SIDE, gap, g.grassHeight, w, reach * (ring ? 0.55f : 0.72f), reach, g.at.x, g.at.y, g.at.z, g.size, g.low, g.range, (float)g.points, g.grass, color.x, color.y, color.z, color.w, ring ? quality.grassNear * 0.9f : 0.0f};
                dev.constants(1, k, sizeof k);
                const int verts = ((int)color.w * 2 - 1) * 3;
                dev.draw(verts, 0, SIDE * SIDE);
                stats.draws++;
                stats.triangles += verts / 3 * SIDE * SIDE;
            }
        }
    }
}

void SceneRenderer::draw2d(const FrameData& fd, std::vector<TextureData>& textures, const std::vector<V2>& v, const std::vector<Batch2D>& list, Format f, const Canvas* on) {
    if (v.empty()) return;
    struct Wait { bool &p, &w; const bool was, had; Wait(bool& x, bool& y) : p(x), w(y), was(std::exchange(x, true)), had(std::exchange(y, !was)) {} ~Wait() { p = was; w = had; } } wait(patient, whole);          // pictures of the interface are small, and no one leaves them out
    static_assert(sizeof(V2) == 20);
    fill(flat, BufUse::Vertex, v.data(), v.size() * sizeof(V2), sizeof(V2));
    PipeDesc d;
    d.vs = "flatVs"; d.ps = "flatPs"; d.layout = Layout::Flat; d.color = {f}; d.blend = Blend::Alpha;
    dev.bind(dev.pipeline(d));
    dev.vertices(flat.b);
    auto run = [&](int tex, size_t start, size_t end) {
        if (end <= start) return;
        Texture* t = texture(tex, textures);
        const float c[8] = {2 / (on ? on->w : fd.virtW), -2 / (on ? on->h : fd.virtH), -1, 1, t ? 1.0f : 0.0f, (t && textures[(size_t)tex].nearest ? 1.0f : 0.0f) + (on ? 2.0f : 0.0f), t && (t->d.format == Format::SRGBA8 || t->d.format == Format::SBC7) ? 1.0f : 0.0f, 0};
        dev.constants(1, c, sizeof c);
        dev.bind(dev.set(1, {t ? t : atlas}));
        dev.draw((int)(end - start), (int)start);
        stats.draws++;
    };
    if (list.empty()) run(-1, 0, v.size());
    for (size_t i = 0; i < list.size(); i++) run(list[i].tex, list[i].start, i + 1 < list.size() ? list[i + 1].start : v.size());
}

/** The inverse, worked out with twice the digits: places far from zero stay where they are. */
static M4 turnedBack(const M4& a) {
    double t[4][8] = {};
    for (int r = 0; r < 4; r++) { for (int c = 0; c < 4; c++) t[r][c] = a.m[c * 4 + r]; t[r][4 + r] = 1; }
    for (int i = 0; i < 4; i++) {
        int p = i;
        for (int r = i + 1; r < 4; r++) if (std::fabs(t[r][i]) > std::fabs(t[p][i])) p = r;
        if (std::fabs(t[p][i]) < 1e-300) return M4::identity();
        for (int c = 0; c < 8; c++) std::swap(t[i][c], t[p][c]);
        const double d = 1 / t[i][i];
        for (int c = 0; c < 8; c++) t[i][c] *= d;
        for (int r = 0; r < 4; r++) if (r != i) { const double f = t[r][i]; for (int c = 0; c < 8; c++) t[r][c] -= f * t[i][c]; }
    }
    M4 o;
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) o.m[c * 4 + r] = (float)t[r][4 + c];
    return o;
}

void SceneRenderer::draw(ViewState& v, SceneAssets& a_, const FrameData& fd, std::vector<MeshData>& meshes, std::vector<TextureData>& textures, Texture* target) {
    if (!ready) init();
    own = &a_;
    {
        const int level = glowWish >= 0 ? glowWish : fd.afterglow.level;
        const bool other = level != afterglow.level;
        afterglow = fd.afterglow;
        afterglow.level = level;
        if (other) quality = quality.withRays(!dev.caps().rayQuery ? 0 : rayWish >= 0 ? rayWish : quality.level >= 3 ? 3 : 0, weak(), dev.caps().rayQuery ? rayParts : RayParts()).withAfterglow(afterglow, weak());
    }
    if (++drawn % 64 == 0) clearCard(600);
    forget();
    if (!own->spare.empty() && drawn - own->spareSince > 600) { for (auto& [n, m] : own->spare) letGo(m); own->spare.clear(); }
    stats = Stats();
    const int outW = target->d.w, outH = target->d.h;
    float part = std::clamp(scale(), 0.25f, 2.0f);
    // more points in a pixel than the card keeps: the rest comes from a larger scene
    const int points = fd.edges == Edges::Shapes ? std::min(fd.level(4), dev.caps().maxSamples) : 1;
    if (!fd.smooth) part = fd.edges == Edges::Off ? 1 : fd.edges == Edges::Many || fd.edges == Edges::Shapes ? std::min((fd.edges == Edges::Many ? std::clamp(part, 0.5f, 1.0f) : std::min(part, 1.0f)) * std::sqrt((float)fd.level(4) / (float)points), std::max(1.0f, 7680.0f / (float)std::max(outW, outH))) : std::min(part, 1.0f);      // one picture alone cannot fill many gaps
    const int W = std::max(8, (int)std::lround((float)outW * part)), H = std::max(8, (int)std::lround((float)outH * part));
    const bool grow = W < outW || H < outH;
    const Format out = target->d.format;
    const float u1 = (font::ATLAS_W - 1.5f) / font::ATLAS_W, v1 = (font::ATLAS_H - 1.5f) / font::ATLAS_H;
    for (const Canvas& c : fd.canvases) {
        if (!c.now || c.tex < 0 || c.tex >= (int)textures.size()) continue;
        Texture* t = canvas(c.tex, textures);
        PassDesc p;
        p.color = {{t, 0, 0, Load::Clear, {0, 0, 0, 1}}};
        p.name = "canvas";
        for (const Batch2D& b : c.batches) if (b.tex >= 0 && b.tex != c.tex && b.tex < (int)textures.size() && textures[(size_t)b.tex].drawn) p.reads.push_back(canvas(b.tex, textures));
        dev.pass(p);
        std::vector<Batch2D> parts = c.batches;
        for (Batch2D& b : parts) if (b.tex == c.tex) b.tex = -1;                    // it cannot show itself
        draw2d(fd, textures, c.tris, parts, Format::SRGBA8, &c);
        dev.endPass();
        for (int m = 1; m < t->d.mips; m++) full("copyPs", {View(t, m - 1)}, nullptr, 0, {t, m, 0}, Format::SRGBA8, Blend::Off, "canvas");
    }
    if (!fd.has3D) {
        const uint32_t t = packColor(fd.skyTop), b = packColor(fd.skyBottom);
        PassDesc p;
        p.color = {{target}};
        p.name = "2D";
        dev.pass(p);
        std::vector<V2> all = {{0, 0, u1, v1, t}, {fd.virtW, 0, u1, v1, t}, {fd.virtW, fd.virtH, u1, v1, b}, {0, 0, u1, v1, t}, {fd.virtW, fd.virtH, u1, v1, b}, {0, fd.virtH, u1, v1, b}};
        draw2d(fd, textures, all, {}, out);
        draw2d(fd, textures, fd.tris2d, fd.batches2d, out);
        dev.endPass();
        return;
    }
    // TSR: what the frames gather is a picture with more points than the screen; those become fewer at the end
    const bool foreign = fd.smooth && upscaler != Upscaler::Own && (upscaler == Upscaler::GSR || dev.can(upscaler));
    const float denser = fd.smooth && fd.finer && !foreign && !exact ? std::min(std::min(2.0f, std::sqrt((float)fd.level(8))), 7680.0f / (float)std::max(outW, outH)) : 1;
    const int keptW = denser > 1.05f ? (int)std::lround((float)outW * denser) : outW, keptH = denser > 1.05f ? (int)std::lround((float)outH * denser) : outH;
    makeTargets(v, W, H, outW, outH, keptW, keptH);
    readyPhoto(fd);
    const bool smooth = fd.smooth;
    // the other ways to smooth edges take the scene without shaking it; light, shadows and reflections still settle over a few frames, or their noise would stand on the picture
    const bool steady = !smooth && !exact && fd.shiftX == 0 && fd.shiftY == 0;
    v.now++;
    if (!v.last) v.last = v.history[(v.now + 1) & 1];
    {
        // a cut: the camera is somewhere else at once, nothing of the last picture fits
        const V3 a(-fd.view.m[2], -fd.view.m[6], -fd.view.m[10]);
        if (v.hasLast && ((fd.camPos - v.lastAt).len() > 6 || a.dot(v.lastAhead) < 0.8f)) v.hasLast = false;
    }

    // ---- camera
    
    const float px = fd.proj.m[0], py = fd.proj.m[5];
    // the smaller the scene, the more places in a pixel have to be seen before every point of the large picture was
    const float gap = (float)outW / (float)W;
    const int places = fd.smooth && !foreign && !exact && (fd.smoothLevel > 0 || fd.finer) ? std::clamp((int)std::ceil((float)fd.level(8) * std::max(1.0f, gap * gap)), 2, 144) : grow ? std::clamp((int)std::ceil(8.0f * (float)outW / (float)W * (float)outW / (float)W), 16, 72) : 16;
    const float jx = smooth ? (halton(v.now % places + 1, 2) - 0.5f) * 2 / (float)std::min(W, outW) : fd.shiftX, jy = smooth ? (halton(v.now % places + 1, 3) - 0.5f) * 2 / (float)std::min(H, outH) : fd.shiftY;
    auto project = [&](float ox, float oy) { M4 p{}; p.m[0] = px; p.m[5] = py; p.m[8] = -ox; p.m[9] = -oy; p.m[11] = -1; p.m[14] = NEAR; return p; };
    FrameBlock fb{};
    fb.view = fd.view;
    fb.viewProj = project(jx, jy) * fd.view;
    fb.viewProjStill = project(0, 0) * fd.view;
    {
        M4 ip{};                        // clip → view, then view → world: exact, where the general inverse loses digits
        ip.m[0] = 1 / px; ip.m[12] = -jx / px; ip.m[5] = 1 / py; ip.m[13] = -jy / py; ip.m[14] = -1; ip.m[11] = 1 / NEAR;
        M4 iv = M4::identity();
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) iv.m[c * 4 + r] = fd.view.m[r * 4 + c];
        iv.m[12] = fd.camPos.x; iv.m[13] = fd.camPos.y; iv.m[14] = fd.camPos.z;
        fb.invViewProj = iv * ip;
    }
    fb.prevViewProj = v.hasLast ? v.lastViewProj : fb.viewProjStill;
    const V3 right(fd.view.m[0], fd.view.m[4], fd.view.m[8]), up(fd.view.m[1], fd.view.m[5], fd.view.m[9]), ahead(-fd.view.m[2], -fd.view.m[6], -fd.view.m[10]);

    simplify(meshes);
    // ---- objects → instances, sorted so that equal ones are drawn together
    struct Order { uint64_t key; int item; float depth; };
    std::vector<Order> order;
    std::vector<int> waters, decals;
    order.reserve(fd.items.size());
    for (size_t i = 0; i < fd.items.size(); i++) {
        const Item3D& it = fd.items[i];
        if (it.mesh < 0 || (size_t)it.mesh >= meshes.size() || it.color.a <= 0.002f || !mesh((size_t)it.mesh, meshes[(size_t)it.mesh]).verts) continue;
        if (it.mat.kind == 2) { waters.push_back((int)i); continue; }
        if (it.mat.kind == 3) { decals.push_back((int)i); continue; }
        const bool glass = it.mat.glass > 0.01f && it.mat.kind == 0, blended = it.mat.alpha == 2 || it.color.a < 0.999f || glass;
        uint64_t k = ((uint64_t)it.mesh + 1) << 32;
        for (int t : {it.mat.texAlbedo, it.mat.texNormal, it.mat.texMR, it.mat.texEmissive, it.mat.texOcc}) k = (k ^ (uint64_t)(t + 2)) * 0x9E3779B97F4A7C15ull, k ^= k >> 31;
        k = k << 4 | (uint64_t)glass << 3 | (uint64_t)(it.boneOffset >= 0) << 2 | (uint64_t)(it.mat.alpha == 1 || it.melts()) << 1 | (uint64_t)!it.mat.doubleSided;
        order.push_back({(k & ~(1ull << 63)) | (uint64_t)blended << 63, (int)i, it.depth});
    }
    std::sort(order.begin(), order.end(), [](const Order& a, const Order& b) {
        if (a.key >> 63 != b.key >> 63) return a.key < b.key;
        if (a.key >> 63 && a.depth != b.depth) return a.depth > b.depth;                      // transparent: the farthest first
        return a.key != b.key ? a.key < b.key : a.item < b.item;
    });
    {   // new pictures: their smaller versions are made by all cores together
        std::vector<int> fresh;
        for (const Order& q : order) { const Material& m = fd.items[(size_t)q.item].mat; for (int t : {m.texAlbedo, m.texNormal, m.texMR, m.texEmissive, m.texOcc}) if (t >= 0 && (size_t)t < textures.size() && ((size_t)t >= own->textures.size() || !own->textures[(size_t)t].t || own->textures[(size_t)t].version != textures[(size_t)t].version)) fresh.push_back(t); }
        std::sort(fresh.begin(), fresh.end());
        fresh.erase(std::unique(fresh.begin(), fresh.end()), fresh.end());
        spent = 0;
        if (!patient) {
            measure(fd, meshes, textures, py * (float)H * 0.5f, finer(W, outW, smooth));
            keepRoom();
            for (size_t t = 0; t < textures.size() && t < own->textures.size(); t++) if (own->textures[t].t && textures[t].steps && own->textures[t].version == textures[t].version) step((int)t, textures[t]);
        } else enough.clear();
        for (int t : fd.wanted) texture(t, textures);
        if (patient) { if (fresh.size() > 1) ready_(fresh, textures); }
        else if (!fresh.empty()) {
            // nothing is shown bare: what wears a picture that is still on its way is left out
            for (int t : fresh) texture(t, textures);
            std::erase_if(order, [&](const Order& q) { const int t = fd.items[(size_t)q.item].mat.texAlbedo; return t >= 0 && (size_t)t < textures.size() && textures[(size_t)t].w > 0 && !textures[(size_t)t].rgba.empty() && !texture(t, textures); });
        }
    }
    // what glows lights what is around it: with rays every such thing is a lamp as large as it is. Rays that are thrown by chance would seldom find a small one
    std::vector<Light> glowing;
    own->glowed.assign(fd.items.size(), 0);
    const bool glowRays = quality.rays && quality.rayLamps > 4;
    if (glowRays || (quality.level >= 2 && fd.shadowMap)) glowing = glowLamps(fd, meshes, textures);
    std::vector<InstanceData> inst(order.size());
    const auto byte = [](float x) { return (uint32_t)(std::clamp(x, 0.0f, 1.0f) * 255 + 0.5f); };
    batches.clear();
    spheres.assign(order.size(), {});
    ModelTable models;
    std::unordered_map<uint64_t, int> boneAt;
    models.reserve(order.size());
    uint64_t lastKey = 0;
    uint32_t pictures = 0;
    bool selection = false;
    for (size_t n = 0; n < order.size(); n++) {
        const Item3D& it = fd.items[(size_t)order[n].item];
        const Mesh& g = own->meshes[(size_t)it.mesh];
        const Material& m = it.mat;
        const M4& w = it.model;
        const bool mirrored = V3(w.m[0], w.m[1], w.m[2]).cross(V3(w.m[4], w.m[5], w.m[6])).dot(V3(w.m[8], w.m[9], w.m[10])) < 0;
        const bool blended = order[n].key >> 63, skinned = it.boneOffset >= 0 && g.skin;
        const int tex[5] = {m.texAlbedo, m.texNormal, m.texMR, m.texEmissive, m.texOcc};
        if (n == 0 || order[n].key != lastKey) {
            batches.push_back({it.mesh, {tex[0], tex[1], tex[2], tex[3], tex[4]}, (int)n, 0, skinned, m.alpha == 1 || it.melts(), !m.doubleSided, false, blended, (order[n].key >> 3 & 1) != 0});
            lastKey = order[n].key;
        }
        Batch& b = batches.back();
        b.count++;
        b.casts |= it.castShadow;
        b.back &= !mirrored;
        InstanceData& o = inst[n];
        rows(it.model, o.now);
        const M4* old = it.id ? v.lastModel.find(it.id) : nullptr;
        if (old && std::memcmp(old->m, it.model.m, sizeof old->m)) rows(*old, o.before); else std::memcpy(o.before, o.now, sizeof o.now);
        if (it.id) models.add(it.id, it.model);
        o.color = lin(it.color, it.color.a);
        o.surface = {std::clamp(m.rough, 0.0f, 1.0f), std::clamp(m.metal, 0.0f, 1.0f), m.normalScale, it.emissive};
        o.emissive = lin(m.emissive, m.cutoff);
        o.emissive.x = m.emissive.r; o.emissive.y = m.emissive.g; o.emissive.z = m.emissive.b;                                  // already light
        o.pattern = lin(m.patColor, m.patColor.a);
        o.pattern2 = {(float)m.pattern, m.patScale, m.uvScale[0], m.uvScale[1]};
        o.extra.w = std::clamp(m.flakes, 0.0f, 1.0f);
        if (b.glass) {
            Mesh& own_ = own->meshes[(size_t)it.mesh];
            const bool whole = solid(own_, meshes[(size_t)it.mesh]);
            const V3 x = it.model.dir(V3(own_.size.x, 0, 0)), y = it.model.dir(V3(0, own_.size.y, 0)), z = it.model.dir(V3(0, 0, own_.size.z));
            o.extra.x = std::clamp(m.glass, 0.0f, 1.0f);
            o.extra.y = whole ? bendOf(m) : 1;
            o.extra.z = std::max(1e-4f, std::min({x.len(), y.len(), z.len()}));
        }
        if (b.count == 1) {                                             // the pictures are the same for all that are drawn together
            const uint32_t bits[5] = {HAS_COLOR, HAS_NORMAL, HAS_MR, HAS_EMISSIVE, HAS_OCC};
            pictures = 0;
            for (int k = 0; k < 5; k++) if (texture(tex[k], textures)) pictures |= bits[k];
            if ((pictures & HAS_COLOR) && textures[(size_t)tex[0]].nearest) pictures |= NEAREST;
        }
        uint32_t f = pictures;
        if (!it.lit || m.unlit) f |= UNLIT;
        if (m.alpha == 1) f |= CUT;
        if (skinned) f |= SKINNED;
        if (m.kind == 1) { f |= TERRAIN; o.pattern = {m.extra[0], m.extra[1], m.extra[2], m.extra[3]}; o.pattern2 = {0, 1, 1, 1}; }
        if (m.kind == 4) f = (f & SKINNED) | CATCHER;
        if (it.mesh == MESH_CUBE && !blended && m.kind != 4) f |= BOX;
        if (it.selected) { f |= SELECTED; selection = true; }
        if (it.clean) f |= CLEAN;
        if (blended) f |= BLENDED;
        if (m.ground > 0 && !b.glass && !blended && !m.kind) { f |= GROUND; o.extra.y = m.ground; o.extra.z = 0; if (tex[2] >= 0 && tex[2] == fd.groundTex) { o.extra.z = (f & HAS_MR) ? fd.groundSize : 0; f &= ~HAS_MR; } }
        if (mirrored) f |= MIRRORED;
        o.flags[0] = f;
        o.flags[1] = o.flags[3] = (uint32_t)std::max(0, it.boneOffset);
        o.flags[2] = byte(m.coat) | byte(m.thin) << 8 | byte(m.velvet) << 16 | byte(m.relief) << 24;
        if (it.melts() && !blended) {
            o.flags[0] |= MELTS;
            std::memcpy(&o.flags[1], &it.shown, 4);
            const auto steps = [](float x) { return (uint32_t)std::clamp(x * 0.5f + 0.5f, 0.0f, 65535.0f); };
            o.flags[3] = steps(it.from) | steps(it.to) << 16;
        }
        if (skinned && it.id) {
            if (const auto was = v.lastBoneAt.find(it.id); was != v.lastBoneAt.end() && v.hasLast && (size_t)(was->second + it.boneCount) * 12 <= v.lastBones.size()) o.flags[3] = (uint32_t)(fd.bones.size() / 16) + (uint32_t)was->second;
            boneAt.emplace(it.id, it.boneOffset);
        }
        const float s = std::sqrt(std::max({it.model.dir(V3(1, 0, 0)).dot(it.model.dir(V3(1, 0, 0))), it.model.dir(V3(0, 1, 0)).dot(it.model.dir(V3(0, 1, 0))), it.model.dir(V3(0, 0, 1)).dot(it.model.dir(V3(0, 0, 1)))}));
        spheres[n] = {it.model.point(g.center), g.radius * s, it.castShadow, it.selected, skinned};
        spheres[n].error = s;
        spheres[n].glows = own->glowed[(size_t)order[n].item] != 0;
        if (g.lodCount > 1) {
            // the error in pixels at the nearest point of the object
            const float dist = std::max(NEAR, (spheres[n].c - fd.camPos).len() - spheres[n].r), px1 = py * (float)H * 0.5f * s / dist;
            for (int k = 1; k < g.lodCount; k++) {
                // rays meet the real shape: a simpler one that lies inside of it would be in its own shadow
                if (g.lods[k].error * px1 < quality.lodPixels && (!quality.rays || g.lods[k].error * s < 0.5f * (0.004f + dist * 0.0009f))) spheres[n].lod = (uint8_t)k;
                if (g.lods[k].error * px1 < quality.lodPixels * 2) spheres[n].shadowLod = (uint8_t)k;
            }
        }
        if (exact) {        // the shape that throws the shadow stays the same within a frame
            if (still.lod.size() != fd.items.size()) still.lod.assign(fd.items.size(), 0);
            uint8_t& l = still.lod[(size_t)order[n].item];
            if (holdShadows) spheres[n].shadowLod = l; else l = spheres[n].shadowLod;
        }
    }
    std::future<void> hiding;                       // what nobody can see is looked for beside the lamps and the shadows, which do not ask for it
    if (hide) {
        std::vector<int> items(order.size());
        for (size_t n = 0; n < order.size(); n++) { items[n] = order[n].item; const int k = fd.items[(size_t)items[n]].mesh; boundsOf(own->meshes[(size_t)k], meshes[(size_t)k]); }
        auto look = [this, &fd, &meshes, at = fb.viewProjStill, items = std::move(items)] { hideThings(fd, at, meshes, items); };
        if (order.size() > 1500 && !exact) hiding = std::async(std::launch::async, std::move(look)); else look();
    }
    std::swap(v.lastModel, models);
    for (int i : waters) {
        const Item3D& it = fd.items[(size_t)i];
        InstanceData o{};
        rows(it.model, o.now);
        rows(it.model, o.before);
        o.color = lin(it.color, it.color.a);
        o.emissive = {0.9f, 0.95f, 1, 0};
        o.pattern = {it.mat.extra[0], it.mat.extra[1], it.mat.extra[2], it.mat.extra[3]};
        inst.push_back(o);
    }
    for (int i : decals) {
        const Item3D& it = fd.items[(size_t)i];
        const Material& m = it.mat;
        InstanceData o{};
        rows(it.model, o.now);
        rows(it.model, o.before);
        o.color = lin(it.color, it.color.a);
        o.surface = {std::clamp(m.rough, 0.0f, 1.0f), std::clamp(m.metal, 0.0f, 1.0f), m.normalScale, it.emissive};
        o.pattern2 = {0, 1, m.uvScale[0], m.uvScale[1]};
        o.flags[0] = (texture(m.texAlbedo, textures) ? HAS_COLOR : 0) | (texture(m.texNormal, textures) ? HAS_NORMAL : 0) | (!it.lit || m.unlit ? UNLIT : 0);
        o.flags[2] = byte(m.coat) | byte(m.thin) << 8 | byte(m.velvet) << 16 | byte(m.relief) << 24;
        inst.push_back(o);
    }
    fill(instances, BufUse::Storage, inst.data(), inst.size() * sizeof(InstanceData), sizeof(InstanceData));
    {
        std::vector<float> b(fd.bones.size() / 16 * 12);
        for (size_t i = 0; i < fd.bones.size() / 16; i++) { M4 m; std::memcpy(m.m, &fd.bones[i * 16], 64); rows(m, &b[i * 12]); }
        const size_t own = b.size();
        if (v.hasLast) b.insert(b.end(), v.lastBones.begin(), v.lastBones.end());                                       // behind them those of the last frame
        fill(bones, BufUse::Storage, b.data(), b.size() * 4, 16);
        b.resize(own);
        v.lastBones.swap(b);
        v.lastBoneAt.swap(boneAt);
    }

    // ---- sun: each cascade covers a part of the view, farther ones more and more
    const V3 sun = fd.sunDir.len() > 1e-4f ? fd.sunDir.norm() : V3(0, -1, 0);
    // the light of the sun: with a real sky the air takes its part, little at noon, nearly all in the evening
    F4 sunNow = {lin(fd.sunColor.r) * 3, lin(fd.sunColor.g) * 3, lin(fd.sunColor.b) * 3, fd.sunDisc ? 1.0f : 0.0f}, airSun = {}, zenith = {}, horizon = {};
    if (fd.realSky) {
        Air a;
        a.dust = fd.dust;
        const V3 to = fd.sunDir.norm() * -1;
        float *now = &sunNow.x, *top = &airSun.x;
        double up[3], low[3] = {};
        a.light(V3(0, 1, 0), to, up);
        for (int k = 0; k < 6; k++) { double l[3]; a.light(V3(std::cos((float)k * 1.0472f) * 0.985f, 0.17f, std::sin((float)k * 1.0472f) * 0.985f).norm(), to, l); for (int i = 0; i < 3; i++) low[i] += l[i] / 6; }
        Air clear;
        for (int i = 0; i < 3; i++) {
            const double full = std::exp(-clear.lost(i, 0.15, 0.866)), arrives = std::exp(-a.lost(i, 0.15, to.y));             // as strong as it was asked for when it stands at 60°
            top[i] = (float)(now[i] * 0.42 * 3.14159265 / full);
            now[i] *= (float)std::min(arrives / full, 1.2);
            (&zenith.x)[i] = (float)(up[i] * top[i]); (&horizon.x)[i] = (float)(low[i] * top[i]);
        }
    }
    const bool sunny = sunNow.x + sunNow.y + sunNow.z > 0.001f;
    const int cascades = fd.shadowMap && sunny ? std::min(4, quality.cascades) : 0;
    const float reach = quality.shadowDistance > 0 ? quality.shadowDistance : std::clamp(fd.shadowSize * 3.0f, 30.0f, 400.0f);
    const float corner = std::sqrt(1 + 1 / (px * px) + 1 / (py * py));
    float begin = 0.1f;
    // the same scene, sun and lens as in the picture before? Then a map may stay where it is
    const bool stays = !exact && kept.of == (const void*)own && kept.view == (const void*)&v && kept.cascades == cascades && kept.reach == reach && std::fabs(kept.corner - corner) < 1e-4f && (kept.sun - sun).len() < 1e-4f;
    if (stays && (kept.origin[0] != fd.origin[0] || kept.origin[1] != fd.origin[1])) {                    // the zero of the scene has moved in its world: the maps go along with the ground
        const V3 by((float)(fd.origin[0] - kept.origin[0]), 0, (float)(fd.origin[1] - kept.origin[1]));
        for (int c = 0; c < 4; c++) { kept.m[c] = kept.m[c] * M4::translate(by); kept.center[c] = kept.center[c] - by; }
    }
    if (!stays) for (int c = 0; c < 4; c++) kept.on[c] = false;
    kept.of = own; kept.view = &v; kept.cascades = cascades; kept.reach = reach; kept.corner = corner; kept.origin[0] = fd.origin[0]; kept.origin[1] = fd.origin[1]; kept.turn++;
    if (!stays) kept.sun = sun;
    for (int c = 0; c < cascades; c++) {
        const float t = (float)(c + 1) / (float)cascades, end = 0.75f * 1.5f * std::pow(reach / 1.5f, t) + 0.25f * reach * t;
        fb.cascadeEnd[c] = end;
        const float d0 = begin * 0.8f / corner, d1 = end;
        // the smallest sphere around this part of the view: its size does not change when the camera turns, so shadows do not swim
        const float k = corner * corner - 1;
        float at = std::min(d1, (d0 + d1) * 0.5f * (1 + k));
        const float needs = std::ceil(std::sqrt((d1 - at) * (d1 - at) + d1 * d1 * k) * 16) / 16;
        const float r = exact || c == 0 ? needs : needs * 1.08f;                    // a little more than is seen, so that the camera can move in it
        const V3 center = fd.camPos + ahead * at;
        kept.again[c] = c > 0 && kept.on[c] && (kept.center[c] - center).len() <= r - needs;
        if (kept.again[c]) { fb.cascade[c] = kept.m[c]; fb.cascadeTexel[c] = 2 * r / (float)quality.shadowSize; begin = end; continue; }
        M4 view = M4::lookAt(V3(0, 0, 0), sun, V3(0, 1, 0));
        const V3 q = view.point(center);
        const float texel = 2 * r / (float)quality.shadowSize, cx = std::floor(q.x / texel) * texel, cy = std::floor(q.y / texel) * texel;
        const float back = r + 150, depth = back + r;                   // things between the sun and the view cast shadows too
        M4 p = M4::identity();
        p.m[0] = 1 / r; p.m[5] = 1 / r; p.m[10] = 1 / depth; p.m[12] = -cx / r; p.m[13] = -cy / r; p.m[14] = (r - q.z) / depth;      // nearer to the sun = greater
        fb.cascade[c] = p * view;
        fb.cascadeTexel[c] = texel;
        kept.center[c] = center; kept.m[c] = fb.cascade[c]; kept.on[c] = !exact;
        begin = end;
    }

    if (holdShadows && held.cascades == cascades) for (int c = 0; c < cascades; c++) { fb.cascade[c] = held.cascade[c]; fb.cascadeEnd[c] = held.end[c]; fb.cascadeTexel[c] = held.texel[c]; }
    else { held.cascades = cascades; for (int c = 0; c < cascades; c++) { held.cascade[c] = fb.cascade[c]; held.end[c] = fb.cascadeEnd[c]; held.texel[c] = fb.cascadeTexel[c]; } }

    // ---- lamps: those that can be seen, the most important ones with shadows
    struct Lamp { const Light* l; float score; int map; };
    std::vector<Lamp> lamps;
    const std::vector<float> camPlanes = planesOf(fb.viewProjStill, false);
    for (const std::vector<Light>* list : {&fd.lights, (const std::vector<Light>*)&glowing}) for (const Light& l : *list) {
        if (l.range <= 0 || l.intensity <= 0 || (!sees(camPlanes, l.pos, l.range) && !(quality.rays && (l.pos - fd.camPos).len() < l.range + 25))) continue;
        const float d = std::max(1.0f, (l.pos - fd.camPos).len());
        lamps.push_back({&l, l.intensity * l.range / d * (l.type == 1 ? 1.5f : 1.0f), -1});
    }
    std::stable_sort(lamps.begin(), lamps.end(), [](const Lamp& a, const Lamp& b) { return a.score > b.score; });
    if (lamps.size() > 1024) lamps.resize(1024);
    std::vector<M4> lampVP;
    std::vector<LightData> ld;
    int smokeForRays = 0, embers = 0;                               // embers: how many and where the first one is, see memory.hlsl
    int rayLamps = quality.rayLamps;
    for (Lamp& l : lamps) {
        const Light& L = *l.l;
        const int need = L.type == 1 ? 1 : 6;
        if (fd.shadowMap && L.shadow && (L.type != 2 || !glowRays) && !quality.raySoftLamps && (int)lampVP.size() + need <= quality.lampMaps) {
            l.map = (int)lampVP.size();
            const V3 dirs[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
            const float n = 0.15f, half = need == 1 ? std::acos(std::clamp(L.outer, 0.05f, 0.9999f)) * 1.04f : 0.7853982f * 1.012f, t = 1 / std::tan(half);
            for (int k = 0; k < need; k++) {
                M4 p{};
                p.m[0] = t; p.m[5] = t; p.m[11] = -1; p.m[14] = n;
                lampVP.push_back(p * M4::lookAt(L.pos, L.pos + (need == 1 ? L.dir : dirs[k]), V3(0, 1, 0)));
            }
        }
        LightData o;
        o.pos = {L.pos.x, L.pos.y, L.pos.z, L.range};
        o.color = {lin(L.color.r) * L.intensity, lin(L.color.g) * L.intensity, lin(L.color.b) * L.intensity, 0};
        const V3 d = L.dir.norm();
        o.dir = {d.x, d.y, d.z, (float)L.type};
        o.cone = {L.inner, L.outer, (float)l.map, L.shadow && l.map < 0 && rayLamps-- > 0 ? quality.raySoftLamps ? 0.14f : 0.06f : 0.0f};
        if (L.type == 2) { o.dir.w = -1; o.color.w = L.color.a; o.cone.x = L.inner; if (o.cone.w > 0) o.cone.w = L.outer; else if (l.map < 0) o.color = {}; }          // a thing that glows; without a ray its light would go through walls
        else if (L.flame > 0 && quality.rays && quality.rayMirror && (l.map >= 0 || o.cone.w > 0)) { o.dir.w = -1; o.color.w = 0; o.cone.x = 0.6f; o.cone.w = o.cone.w > 0 ? L.flame : 0; }          // mirrors see the fire itself, not a point of light
        ld.push_back(o);
    }
    stats.lights = (int)lamps.size();
    const float zNear = 0.3f, zFar = 250.0f, zk = SLICES / std::log(zFar / zNear);
    {
        std::vector<std::vector<uint16_t>> cell((size_t)(TILES_X * TILES_Y * SLICES));
        for (size_t i = 0; i < lamps.size(); i++) {
            const Light& L = *lamps[i].l;
            const V3 p = fd.view.point(L.pos);
            const float z = -p.z, r = L.range;
            const int s0 = std::clamp((int)std::floor(std::log(std::max(z - r, 0.01f) / zNear) * zk), 0, SLICES - 1), s1 = std::clamp((int)std::floor(std::log(std::max(z + r, 0.01f) / zNear) * zk), 0, SLICES - 1);
            for (int s = s0; s <= s1; s++) {
                float a = s ? zNear * std::exp((float)s / zk) : 0.05f, b = s == SLICES - 1 ? 1e6f : zNear * std::exp((float)(s + 1) / zk);
                a = std::max(a, z - r); b = std::min(b, z + r);
                // the disc of the sphere in this slice, seen from the nearer and the farther side
                const float dz = z < a ? a - z : z > b ? z - b : 0, rr = std::sqrt(std::max(0.0f, r * r - dz * dz));
                auto range = [&](float c, float k, int tiles, int& lo, int& hi) {
                    const float l0 = (c - rr) * k, h0 = (c + rr) * k, l = std::min(l0 / a, l0 / b), h = std::max(h0 / a, h0 / b);
                    lo = std::clamp((int)std::floor((l * 0.5f + 0.5f) * (float)tiles), 0, tiles); hi = std::clamp((int)std::floor((h * 0.5f + 0.5f) * (float)tiles), -1, tiles - 1);
                };
                int x0, x1, y0, y1;
                range(p.x, px, TILES_X, x0, x1);
                range(-p.y, py, TILES_Y, y0, y1);
                for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { auto& list = cell[(size_t)(x + y * TILES_X + s * TILES_X * TILES_Y)]; if (list.size() < 255) list.push_back((uint16_t)i); }
            }
        }
        std::vector<uint32_t> head, body;
        for (auto& c : cell) { head.push_back((uint32_t)body.size() << 8 | (uint32_t)c.size()); body.insert(body.end(), c.begin(), c.end()); }
        fill(clusters, BufUse::Storage, head.data(), head.size() * 4, 4);
        fill(lightList, BufUse::Storage, body.data(), body.size() * 4, 4);
        std::vector<LightData> withSmoke;
        if (quality.rays && !fd.puffs.empty()) { withSmoke = ld; for (const Cloud& c : cloudsOf(fd, ld)) withSmoke.push_back({{c.at.x, c.at.y, c.at.z, c.wide}, {c.color[0], c.color[1], c.color[2], c.thick}, {c.shine[0], c.shine[1], c.shine[2], 0}, {}}); }
        smokeForRays = withSmoke.size() > ld.size() ? (int)(withSmoke.size() - ld.size()) : 0;
        if (quality.afterglow > 2) {
            // what shines without being a lamp: things that glow, as far as no ray and no shadow map has them, and the particles
            std::vector<LightData> small = embersOf(fd);
            if (!glowRays) for (const Lamp& l : lamps) if (l.l->type == 2 && l.map < 0 && small.size() < EMBERS) {
                const Light& L = *l.l;
                small.push_back({{L.pos.x, L.pos.y, L.pos.z, L.range}, {lin(L.color.r) * L.intensity, lin(L.color.g) * L.intensity, lin(L.color.b) * L.intensity, 0}, {}, {std::max(L.inner, 0.02f), L.outer, 0, 0}});
            }
            if (!small.empty()) {
                if (withSmoke.empty()) withSmoke = ld;
                embers = (int)small.size() * 4 + (int)withSmoke.size() * 256;
                withSmoke.insert(withSmoke.end(), small.begin(), small.end());
            }
        }
        const std::vector<LightData>& all = withSmoke.size() > ld.size() ? withSmoke : ld;
        fill(lights, BufUse::Storage, all.data(), all.size() * sizeof(LightData), sizeof(LightData));
        fill(lampMatrix, BufUse::Storage, lampVP.data(), lampVP.size() * 64, 64);
    }

    if (quality.rays) rayLight(v, fd, meshes, textures);

    const bool ao = quality.occlusion && fd.ssao > 0, mirror = quality.reflections && fd.reflections > 0 && v.hasLast, air = quality.haze && fd.haze > 0;
    fb.camPos = {fd.camPos.x, fd.camPos.y, fd.camPos.z, NEAR};
    fb.screen = {(float)W, (float)H, 1 / (float)W, 1 / (float)H};
    fb.proj = {px, py, jx, jy};
    fb.sunDir = {sun.x, sun.y, sun.z, fd.time};
    fb.sunColor = sunNow;
    fb.skyTop = seenAs(fd, fd.skyTop, fd.clouds);
    fb.skyBottom = seenAs(fd, fd.skyBottom, 0);
    {   // the light that the sky gives stays what its colours say
        const F4 t = lin(fd.skyTop, 0), b = lin(fd.skyBottom, 0);
        auto l = [](const F4& c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; };
        fb.skyBottom.w = fd.skyLight * std::clamp((l(t) + l(b) + 1e-3f) / (l(fb.skyTop) + l(fb.skyBottom) + 1e-3f), 0.2f, 1.5f);
    }
    // the colour of the ambient light tints what comes from the sky; its default is neutral
    const float a = std::max({fd.ambient.r, fd.ambient.g, fd.ambient.b, 0.01f});
    fb.ambient = {0.6f + 0.4f * fd.ambient.r / a, 0.6f + 0.4f * fd.ambient.g / a, 0.6f + 0.4f * fd.ambient.b / a, 0};
    for (float* c : {&fb.ambient.x, &fb.ambient.y, &fb.ambient.z}) *c *= std::min(a / 0.45f, 2.0f);
    fb.ambient.w = finer(W, outW, smooth);
    fb.fog = seenAs(fd, fd.fogColor, fd.fogNear);
    if (fd.realSky) {
        // a little light is left at night: moon and stars
        for (int i = 0; i < 3; i++) { (&zenith.x)[i] += (i == 2 ? 0.0125f : i ? 0.0072f : 0.005f); (&horizon.x)[i] += (i == 2 ? 0.0125f : i ? 0.0072f : 0.005f); }
        fb.skyTop = {zenith.x, zenith.y, zenith.z, fd.clouds};
        fb.skyBottom = {horizon.x, horizon.y, horizon.z, fd.skyLight};
        fb.ambient = {1, 1, 1, fb.ambient.w};
        fb.fog = {horizon.x, horizon.y, horizon.z, fd.fogNear};
        const float dark = std::clamp(1 - (zenith.x + zenith.y + zenith.z) * 12, 0.0f, 1.0f);
        fb.air = {1, fd.dust, exact ? 40.0f : quality.level == 0 ? 10.0f : quality.level == 1 ? 18.0f : quality.level == 2 ? 32.0f : 52.0f, dark * 0.8f};
        fb.airSun = airSun;
    }
    if (fd.panorama && photo) {
        fb.skyTop.w = 0;
        fb.skyBottom.w = fd.skyLight;
        fb.ambient = {1, 1, 1, fb.ambient.w};
        fb.air = {2, fd.skyTurn, fd.skyPower, fd.skyGround};
        fb.airSun = {std::max(fd.skyGroundSize, fd.skyGround * 1.5f), 0, 0, 0};
    }
    fb.world = {fd.wet, fd.life, fd.rain, quality.level >= 1 && fd.life > 0 ? 1.0f : 0.0f};
    fb.layer = {(float)fd.layer, fd.layerAmount, fd.layerScale, 0};
    fb.airSun.w = quality.rayGlass ? 1.0f : quality.rayWater ? 0.25f : 0.0f;
    fb.fog2 = {fd.fogFar, fd.haze, fd.hazeFalloff, fd.hazeLevel};
    fb.flatOn.y = air && fd.hazeFar ? std::min(120.0f, reach) : 0.0f;
    {
        // where the small things of the ground begin: the same place to a millimetre, which a number of the size of a country is not. Every eight kilometres the pattern begins anew
        const auto part = [](double x) { return (float)(x - std::floor(x / 8192.0) * 8192.0); };
        fb.origin = {(float)fd.origin[0], part(fd.origin[0]), (float)fd.origin[1], part(fd.origin[1])};
    }
    fb.look = {fd.exposure, fd.ssao, mirror ? fd.reflections : 0, exact ? 4096.0f + (float)(v.now % 4096) : (float)(v.now % 64)};       // from 4096 on: a film
    fb.counts = {(float)ld.size(), (float)lampVP.size(), (float)cascades, (float)quality.level};
    const bool rooms = quality.probeRays && quality.rays, bounced = quality.rayBounce || quality.bounce || rooms, sunRays = quality.raySun && sunny && fd.shadowMap;
    fb.more = {bounced ? std::clamp(afterglow.strength, 0.01f, 2.0f) : 0.0f, v.hasLast ? v.lastTime : fd.time, sunRays ? 1.0f : 0.0f, quality.roughMirror};
    // the light of lamps without a map is asked for by rays: how much of it arrives is worked out and smoothed before anything is lit. A film adds up many pictures and needs no smoothing
    bool rayed = false;
    for (const LightData& l : ld) rayed |= l.cone.z < 0 && l.cone.w > 0;
    const bool lampPass = rayed && quality.rays && !exact && !weak();
    fb.puffs = {(float)smokeForRays, (float)ld.size(), lampPass ? 1.0f : 0.0f, 0};
    fb.clusterScale = {(float)TILES_X / (float)W, (float)TILES_Y / (float)H, zk, -std::log(zNear) * zk};
    dev.constants(0, &fb, sizeof fb);
    updateSky(fd);

    // ---- shadows
    std::vector<View> none(16);
    none[10] = instances.b; none[14] = bones.b;
    const auto mix64 = [](uint64_t h, const void* p, size_t n) { const uint8_t* b = (const uint8_t*)p; for (; n >= 4; n -= 4, b += 4) { uint32_t v; std::memcpy(&v, b, 4); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; } return h; };
    std::vector<uint64_t> looks(order.size());
    for (size_t n = 0; n < order.size(); n++) {
        if (!spheres[n].casts) continue;
        const Item3D& it = fd.items[(size_t)order[n].item];
        uint64_t h = mix64(own->meshes[(size_t)it.mesh].index ? (uint64_t)(uintptr_t)own->meshes[(size_t)it.mesh].index : 1, inst[n].now, sizeof inst[n].now);
        const uint32_t more[4] = {(uint32_t)it.mesh, inst[n].flags[0] & ~(SELECTED | MELTS), 0, (uint32_t)own->meshes[(size_t)it.mesh].version};
        h = mix64(h, more, sizeof more);
        if ((inst[n].flags[0] & SKINNED) && it.boneOffset >= 0 && (size_t)(it.boneOffset + it.boneCount) * 16 <= fd.bones.size()) h = mix64(h, &fd.bones[(size_t)it.boneOffset * 16], (size_t)it.boneCount * 64);
        looks[n] = h | 1;
    }
    drawnShadows.resize((size_t)(4 + std::max(2, quality.lampMaps)), 0);
    // films: the many pictures of a frame differ only in what moves while the shutter is open
    const bool apart = exact && !weak() && cascades > 0;
    if (apart) {
        if (still.of != &v || still.look.size() != fd.items.size()) { still.look.assign(fd.items.size(), 0); still.moves.assign(fd.items.size(), 0); still.found = still.moves; still.of = &v; }
        if (!holdShadows) { still.moves = still.found; std::fill(still.found.begin(), still.found.end(), (uint8_t)0); }                  // what has stopped belongs to the rest again
        for (size_t n = 0; n < order.size(); n++) {
            const size_t i = (size_t)order[n].item;
            if (still.look[i] && looks[n] && still.look[i] != looks[n]) still.found[i] = still.moves[i] = 1;
            still.look[i] = looks[n];
            spheres[n].moving = still.moves[i];
        }
    }
    auto shadow = [&](Texture* map, int layer, const M4& m, bool lamp, const char* name) {
        const std::vector<float> planes = planesOf(m, lamp);
        uint64_t h = mix64((uint64_t)(uintptr_t)own, m.m, sizeof m.m);
        uint64_t rest = h;                                  // of what stands still
        bool moved = false;
        for (size_t n = 0; n < order.size(); n++) if (looks[n] && (spheres[n].always || sees(planes, spheres[n].c, spheres[n].r))) {
            const uint64_t l = looks[n] + spheres[n].shadowLod;
            h = (h ^ l) * 0x9E3779B97F4A7C15ull, h ^= h >> 31;
            if (spheres[n].moving) moved = true; else rest = (rest ^ l) * 0x9E3779B97F4A7C15ull, rest ^= rest >> 31;
        }
        uint64_t& drawn = drawnShadows[(size_t)(lamp ? 4 + layer : layer)];
        if (drawn == h) return;
        // far away what moves throws its shadow anew in every second picture
        if (!lamp && layer >= 2 && drawn && kept.again[layer] && (kept.turn + (unsigned)layer) % 2) return;
        if (lamp) {
            // the shadows of a lamp that stands still come anew in every second picture
            if ((size_t)layer >= lampDrawn.size()) lampDrawn.resize((size_t)layer + 1);
            const bool same = !std::memcmp(lampDrawn[(size_t)layer].m, m.m, sizeof m.m);
            if (same && stays && drawn && (kept.turn + (unsigned)layer) % 2) return;
            lampDrawn[(size_t)layer] = m;
        }
        drawn = h;
        stats.shadows++;
        shadowTexel = lamp ? 0 : fb.cascadeTexel[layer];
        const bool two = apart && !lamp && moved;
        if (two && still.shows[layer] != rest) {
            still.shows[layer] = rest;
            Texture*& t = still.map[layer];
            if (!t) t = dev.texture({map->d.w, map->d.h, Format::D32F, 1, 1, SAMPLED | DEPTH, false, "sun shadow: what stands still"});
            PassDesc q;
            q.depth = {t, 0, 0, Load::Clear, {0}};
            q.name = "shadows of the sun: still";
            dev.pass(q);
            dev.bind(dev.set(0, none));
            dev.constants(1, &m, 64);
            lampShadow = false;
            castPart = 1;
            drawBatches(fd, textures, planes, 0, Format::None, Format::D32F);
            castPart = 0;
            dev.endPass();
        }
        PassDesc p;
        p.depth = {map, 0, layer, Load::Clear, {0}};
        if (two) p.reads = {still.map[layer]};
        p.name = name;
        dev.pass(p);
        if (two) {
            PipeDesc d;
            d.vs = "fullVs"; d.ps = "partDepthPs"; d.depth = Format::D32F; d.cmp = Cmp::Always; d.depthWrite = true;
            dev.bind(dev.pipeline(d));
            dev.bind(dev.set(0, {still.map[layer]}));
            dev.draw(3);
        }
        dev.bind(dev.set(0, none));
        dev.constants(1, &m, 64);
        lampShadow = lamp;
        castPart = two ? 2 : 0;
        drawBatches(fd, textures, planes, 0, Format::None, Format::D32F);
        castPart = 0;
        shadowTexel = 0;
        dev.endPass();
    };
    for (int c = 0; c < cascades; c++) shadow(sunMap, c, fb.cascade[c], false, "shadows of the sun");
    tintSet = [&] { std::memcpy(&fb.tint, tintAt, sizeof tintAt); dev.constants(0, &fb, sizeof fb); };
    sunThroughThings(fd, textures, cascades > 0);
    for (size_t i = 0; i < lampVP.size(); i++) shadow(lampMap, (int)i, lampVP[i], true, "shadows of lamps");

    if (hiding.valid()) hiding.get();
    // ---- the two boxes in which light is remembered: their lowest corners, in cells of a world whose zero may move
    float boxes[8];
    const float cells[2] = {quality.cell * afterglow.distance, quality.cell * afterglow.distance * 4};
    if (v.memoryCell != cells[0]) { v.memoryCell = cells[0]; v.memoryKnown = false; }
    for (int b = 0; b < 2; b++) {
        const double gap = cells[b], at[3] = {fd.camPos.x + fd.origin[0], fd.camPos.y, fd.camPos.z + fd.origin[1]}, zero[3] = {fd.origin[0], 0, fd.origin[1]};
        int n[3];
        for (int c = 0; c < 3; c++) {
            const double low = std::floor(at[c] / gap) - 32;
            boxes[b * 4 + c] = (float)(low * gap - zero[c]);
            n[c] = (int)((long long)low & 255);
        }
        boxes[b * 4 + 3] = (float)(n[0] | n[1] << 8 | n[2] << 16);
    }

    // ---- what stands around the camera, for mirrors: one side of a cube in a frame, for films all at once
    fb.around = {};
    if (quality.around && !quality.rays && fd.reflections > 0) {
        const int size = quality.around;
        const auto cube = [&](Texture*& t, int mips, const char* name) { if (t && t->d.w != size) { dev.destroy(t); t = nullptr; v.aroundShown = -1; v.aroundFace = 0; } if (!t) t = dev.texture({size, size, COLOR, mips, 6, SAMPLED | TARGET, true, name}); };
        for (int i = 0; i < 2; i++) { cube(v.around[i], 1, "surroundings"); cube(v.aroundBlur[i], 6, "surroundings, blurred"); }
        cube(v.aroundMips, 6, "surroundings");
        if (aroundDepth && aroundDepth->d.w != size) { dev.destroy(aroundDepth); aroundDepth = nullptr; }
        if (!aroundDepth) aroundDepth = dev.texture({size, size, Format::D32F, 1, 1, DEPTH, false, "surroundings"});
        const bool first = v.aroundShown < 0;
        const float moved = first ? 1e9f : (fd.camPos - v.aroundFrom[v.aroundShown]).len();
        // a picture of its own for every sample of a film would be too much: only when the camera or the time went on
        const bool all = first || moved > 8 || exact, need = !exact || first || moved > 1 || std::fabs(fd.time - v.aroundTime) > 0.03f;
        const int make = v.aroundShown == 0 ? 1 : 0;
        for (int n = 0; need && n < (all ? 6 : 1); n++) {
            if (all && !n) v.aroundFace = 0;
            if (!v.aroundFace) v.aroundFrom[make] = fd.camPos;
            const V3 from = v.aroundFrom[make];
            static const V3 ahead[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}, right[6] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {-1, 0, 0}}, up[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
            const int face = v.aroundFace;
            M4 m{};
            for (int c = 0; c < 3; c++) { m.m[c * 4] = (&right[face].x)[c]; m.m[c * 4 + 1] = (&up[face].x)[c]; m.m[c * 4 + 3] = (&ahead[face].x)[c]; }
            m.m[12] = -right[face].dot(from); m.m[13] = -up[face].dot(from); m.m[14] = 0.1f; m.m[15] = -ahead[face].dot(from);
            auto side = fb;
            side.viewProj = m; side.viewProjStill = m;
            side.camPos = {from.x, from.y, from.z, 0.1f};
            side.ambient.w = 1;                                  // small pictures of the textures will do
            dev.constants(0, &side, sizeof side);
            std::vector<View> in(16);
            in[0] = sunMap; in[1] = lampMap; in[3] = skyBlur; in[4] = skyDiffuse; in[7] = skyBlur; in[8] = skyBlur;
            in[10] = instances.b; in[11] = lights.b; in[12] = clusters.b; in[13] = lightList.b; in[14] = bones.b; in[15] = lampMatrix.b;
            const bool knows = v.memoryKnown && quality.bounce;
            if (knows) { in[5] = v.memoryFalls[(v.now + 1) & 1]; }
            PassDesc p;
            p.color = {{v.around[make], 0, face, Load::Clear}};
            p.depth = {aroundDepth, 0, 0, Load::Clear, {0}};
            p.reads = {sunMap, lampMap, skyBlur, skyDiffuse};
            if (knows) { p.reads.push_back(in[5].tex); }
            p.name = "surroundings";
            dev.pass(p);
            float known[28] = {};
            std::memcpy(known + 16, boxes, sizeof boxes);
            known[24] = knows ? 1.0f : 0.0f; known[25] = cells[0]; known[26] = cells[1];
            dev.constants(1, known, sizeof known);
            dev.bind(dev.set(0, in));
            aroundAt = from;
            drawBatches(fd, textures, planesOf(m, false), 5, COLOR, Format::D32F);
            dev.endPass();
            if (++v.aroundFace < 6) continue;
            v.aroundFace = 0;
            for (int f = 0; f < 6; f++) { const float k[16] = {(float)f}; full("aroundPackPs", {{}, {}, {}, {}, {}, v.around[make]}, k, sizeof k, {v.aroundMips, 0, f}, COLOR, Blend::Off, "surroundings: blur"); }
            for (int l = 1; l < 6; l++) for (int f = 0; f < 6; f++) { const float k[16] = {(float)f}; full("cubeDownPs", {{}, {}, {}, {}, {}, View(v.aroundMips, l - 1)}, k, sizeof k, {v.aroundMips, l, f}, COLOR, Blend::Off, "surroundings: blur"); }
            for (int l = 0; l < 6; l++) for (int f = 0; f < 6; f++) { const float k[16] = {(float)f, (float)l / 5, (float)size}; full("envSpecularPs", {{}, {}, {}, {}, {}, v.aroundMips}, k, sizeof k, {v.aroundBlur[make], l, f}, COLOR, Blend::Off, "surroundings: blur"); }
            v.aroundShown = make;
            v.aroundTime = fd.time;
        }
        if (v.aroundShown >= 0) { const V3 p = v.aroundFrom[v.aroundShown]; fb.around = {p.x, p.y, p.z, 1}; }
        dev.constants(0, &fb, sizeof fb);
    }
    const bool near = fb.around.w > 0;

    // ---- a flat mirror: ice, a polished floor, a wall of glass. The nearest one is drawn from a second camera that stands behind it as far as the eye before it
    fb.flatOn.x = 0;
    if (quality.reflections && !quality.rayMirror && fd.reflections > 0) {
        float best = 1e30f;
        V3 on, up;
        for (const Item3D& it : fd.items) {
            if (!it.flat || it.mesh < 0 || (size_t)it.mesh >= own->meshes.size() || (size_t)it.mesh >= meshes.size()) continue;
            Mesh& g = own->meshes[(size_t)it.mesh];
            boundsOf(g, meshes[(size_t)it.mesh]);
            const float* m = it.model.m;
            V3 axis[3];
            float half[3];
            for (int c = 0; c < 3; c++) { axis[c] = V3(m[c * 4], m[c * 4 + 1], m[c * 4 + 2]); const float l = axis[c].len(); half[c] = l * (&g.size.x)[c] * 0.5f; axis[c] = l > 1e-9f ? axis[c] * (1 / l) : V3(); }
            const V3 mid = V3(m[0] * g.mid.x + m[4] * g.mid.y + m[8] * g.mid.z + m[12], m[1] * g.mid.x + m[5] * g.mid.y + m[9] * g.mid.z + m[13], m[2] * g.mid.x + m[6] * g.mid.y + m[10] * g.mid.z + m[14]);
            const int thin = half[1] <= half[0] && half[1] <= half[2] ? 1 : half[0] <= half[2] ? 0 : 2;
            const V3 eye = fd.camPos - mid;
            const V3 n = axis[thin] * (axis[thin].dot(eye) < 0 ? -1.0f : 1.0f);
            if (n.len() < 0.5f || n.dot(eye) <= half[thin] + 0.005f) continue;               // the eye stands in it
            float away = 0;
            for (int c = 0; c < 3; c++) { const float d = std::max(0.0f, std::fabs(axis[c].dot(eye)) - half[c]); away += d * d; }
            if (away < best) { best = away; up = n; on = mid + n * half[thin]; }
        }
        if (best < 1e30f) {
            const float d = -up.dot(on);
            M4 r{};                                              // p - 2 (n·p + d) n
            const float n[3] = {up.x, up.y, up.z};
            for (int c = 0; c < 3; c++) for (int l = 0; l < 3; l++) r.m[c * 4 + l] = (c == l ? 1.0f : 0.0f) - 2 * n[c] * n[l];
            for (int l = 0; l < 3; l++) r.m[12 + l] = -2 * d * n[l];
            r.m[15] = 1;
            const M4 seen = fb.viewProjStill * r;
            const int part = quality.level > 1 ? 1 : 2, fw = std::max(16, W / part), fh = std::max(16, H / part);
            if (v.flat && (v.flat->d.w != fw || v.flat->d.h != fh)) { dev.destroy(v.flat); dev.destroy(v.flatDepth); v.flat = v.flatDepth = nullptr; }
            if (!v.flat) { v.flat = dev.texture({fw, fh, COLOR, 1, 1, SAMPLED | TARGET, false, "flat mirror"}); v.flatDepth = dev.texture({fw, fh, Format::D32F, 1, 1, DEPTH, false, "flat mirror"}); }
            fb.flat = {up.x, up.y, up.z, d};
            fb.flatViewProj = seen;
            auto side = fb;
            const float off = 2 * (up.dot(fd.camPos) + d);
            const V3 from = fd.camPos - up * off;
            side.viewProj = side.viewProjStill = seen;
            side.camPos = {from.x, from.y, from.z, fb.camPos.w};
            side.flatOn.x = 2;
            dev.constants(0, &side, sizeof side);
            std::vector<View> in(16);
            in[0] = sunMap; in[1] = lampMap; in[3] = skyBlur; in[4] = skyDiffuse; in[7] = skyBlur; in[8] = skyBlur;
            in[10] = instances.b; in[11] = lights.b; in[12] = clusters.b; in[13] = lightList.b; in[14] = bones.b; in[15] = lampMatrix.b;
            PassDesc p;
            p.color = {{v.flat, 0, 0, Load::Clear}};
            p.depth = {v.flatDepth, 0, 0, Load::Clear, {0}};
            p.reads = {sunMap, lampMap, skyBlur, skyDiffuse};
            p.name = "flat mirror";
            dev.pass(p);
            dev.bind(dev.set(0, in));
            aroundAt = from;
            drawBatches(fd, textures, planesOf(seen, false), 5, COLOR, Format::D32F);
            dev.endPass();
            fb.flatOn.x = 1;
            dev.constants(0, &fb, sizeof fb);
        }
    }

    // ---- the light of rooms: points in the air measure what comes from every side
    Texture *roomLight = black, *roomFar = black, *roomAt = black;
    if (rooms) {
        const int nx = 16, ny = 8, nz = 16, points = nx * ny * nz, rays = quality.probeRays;
        static const float GAP[2] = {1.25f, 5};
        if (v.probeRays && v.probeRays->d.w != rays) { dev.destroy(v.probeRays); v.probeRays = nullptr; }
        if (!v.probeRays) v.probeRays = dev.texture({rays, points, COLOR, 1, 1, SAMPLED | TARGET, false, "light of rooms: rays"});
        if (!v.probeLight[0]) {
            for (int i = 0; i < 2; i++) { v.probeLight[i] = dev.texture({nx * ny * 8, nz * 2 * 8, COLOR, 1, 1, SAMPLED | TARGET, false, "light of rooms"}); v.probeFar[i] = dev.texture({nx * ny * 12, nz * 2 * 12, COLOR, 1, 1, SAMPLED | TARGET, false, "light of rooms: distances"}); v.probeAt[i] = dev.texture({nx * ny, nz * 2, COLOR, 1, 1, SAMPLED | TARGET, false, "light of rooms: places"}); }
            v.probeKnown[0] = v.probeKnown[1] = false;
        }
        const bool begin = !v.probeKnown[0] || !v.probeKnown[1] || std::fabs(fd.camPos.x / GAP[0] - (float)(v.probeLow[0][0] + nx / 2)) > 6 || std::fabs(fd.camPos.y / GAP[0] - (float)(v.probeLow[0][1] + ny / 2)) > 4 || std::fabs(fd.camPos.z / GAP[0] - (float)(v.probeLow[0][2] + nz / 2)) > 6;
        // new points know nothing: the first picture asks more often, a film has to be right at once
        const int times = begin ? (exact ? 24 : 6) : exact && holdShadows && v.now % 4 ? 0 : 1;          // within one frame of a film they hardly change, and they cost as much as a whole picture
        if (!times) for (int i = 0; i < 2; i++) fb.probes[i] = {(float)v.probeLow[i][0], (float)v.probeLow[i][1], (float)v.probeLow[i][2], v.probeKnown[i] ? GAP[i] : 0};
        if (!times) dev.constants(0, &fb, sizeof fb);
        for (int n = 0; n < times; n++) {
            const int box = v.probeTurn++ & 1;
            const int c[3] = {(int)std::floor(fd.camPos.x / GAP[box]) - nx / 2, (int)std::floor(fd.camPos.y / GAP[box]) - ny / 2, (int)std::floor(fd.camPos.z / GAP[box]) - nz / 2};
            int old[3];
            for (int i = 0; i < 3; i++) { old[i] = v.probeLow[box][i]; v.probeLow[box][i] = c[i]; }
            const bool fresh = !v.probeKnown[box];
            v.probeKnown[box] = true;
            fb.probes[box] = {(float)c[0], (float)c[1], (float)c[2], GAP[box]};
            fb.probes[!box] = {(float)v.probeLow[!box][0], (float)v.probeLow[!box][1], (float)v.probeLow[!box][2], v.probeKnown[!box] ? GAP[!box] : 0};
            if (!v.probeKnown[0]) fb.probes[0].w = GAP[0];
            dev.constants(0, &fb, sizeof fb);
            Texture *light = v.probeLight[v.probeNow], *far = v.probeFar[v.probeNow], *stand = v.probeAt[v.probeNow];
            const float k[16] = {(float)box, (float)rays, (float)(v.probeTurn % 4096), fresh ? 1.0f : 0.0f, (float)old[0], (float)old[1], (float)old[2], 0.965f};
            std::vector<View> in(16);
            in[3] = far; in[4] = light; in[5] = skyBlur; in[6] = black; in[7] = own->rayColors; in[8] = skyDiffuse; in[9] = stand; in[11] = lights.b;
            full("probeRaysPs", in, k, sizeof k, {v.probeRays}, COLOR, Blend::Off, "light of rooms");
            std::vector<View> g(16);
            g[2] = v.probeRays; g[3] = far; g[4] = light; g[9] = stand;
            v.probeNow ^= 1;
            full("probeLightPs", g, k, sizeof k, {v.probeLight[v.probeNow]}, COLOR, Blend::Off, "light of rooms");
            full("probeFarPs", g, k, sizeof k, {v.probeFar[v.probeNow]}, COLOR, Blend::Off, "light of rooms");
            full("probeAtPs", g, k, sizeof k, {v.probeAt[v.probeNow]}, COLOR, Blend::Off, "light of rooms");
        }
        roomLight = v.probeLight[v.probeNow]; roomFar = v.probeFar[v.probeNow]; roomAt = v.probeAt[v.probeNow];
    }

    // ---- depth, normals, motion
    bare = !exact && !ao && !mirror && !bounced && !sunRays && !quality.rays && quality.level < 2 && decals.empty();
    // phones: first only how far away everything is. The material of what lies behind something else is then never worked out
    const bool depthFirst = phone && !bare && !exact;
    if (depthFirst) {
        PassDesc p;
        p.depth = {v.depth, 0, 0, Load::Clear, {0}};
        p.name = "depth";
        dev.pass(p);
        dev.bind(dev.set(0, none));
        drawBatches(fd, textures, camPlanes, 8, Format::None, Format::D32F);
        dev.endPass();
    }
    {
        PassDesc p;
        if (bare) p.color = {{v.motion, 0, 0, Load::Clear}}; else p.color = {{v.normal, 0, 0, Load::Clear}, {v.motion, 0, 0, Load::Clear}};
        p.depth = {v.depth, 0, 0, depthFirst ? Load::Keep : Load::Clear, {0}};
        p.name = "depth and normals";
        dev.pass(p);
        dev.bind(dev.set(0, none));
        drawBatches(fd, textures, camPlanes, 1, Format::None, Format::D32F);
        drawGrass(fd, textures, camPlanes, false);
        dev.endPass();
    }
    inParts = !parts.empty() && exact;
    if (inParts) {
        std::vector<float> at = parts;
        for (size_t i = 0; i < at.size(); i += 7) { at[i] = std::min(at[i] / (float)W, 1.0f); at[i + 1] = std::min(at[i + 1] / (float)H, 1.0f); }
        fill(partsBuf, BufUse::Vertex, at.data(), at.size() * 4, 28);
    }
    // what the light is drawn against: outside of the parts nothing passes
    Texture* against = v.depth;
    const auto partDepth = [&] {
        if (!inParts) return;
        if (!v.partDepth) v.partDepth = dev.texture({W, H, Format::D32F, 1, 1, SAMPLED | DEPTH, false, "depth of the parts"});
        PassDesc p;
        p.depth = {v.partDepth, 0, 0, Load::Clear, {1}};
        p.reads = {v.depth};
        p.name = "depth of the parts";
        dev.pass(p);
        PipeDesc d;
        d.ps = "partDepthPs"; d.depth = Format::D32F; d.cmp = Cmp::Always; d.depthWrite = true;
        dev.bind(dev.set(0, {v.depth}));
        cover(d);
        dev.endPass();
        against = v.partDepth;
    };
    if (sunRays) {
        Texture *before = v.shade[(v.now + 1) & 1], *now = v.shade[v.now & 1], *far = v.far[(v.now + 1) & 1];
        const float k[16] = {(float)quality.sunRays, v.hasLast && !v.fresh ? 1.0f : 0.0f, seeThrough ? 1.0f : 0.0f, 0, 1 / (float)W, 1 / (float)H};
        std::vector<View> in(16);
        in[0] = v.depth; in[1] = v.normal; in[7] = own->rayColors;
        full("sunRayPs", in, k, sizeof k, {v.shadeNew}, Format::RGBA16F, Blend::Off, "sunlight by rays");
        std::vector<View> g(16);
        g[0] = v.depth; g[1] = v.normal; g[2] = v.shadeNew; g[3] = v.motion; g[6] = before; g[7] = far;
        full("sunGatherPs", g, k, sizeof k, {now}, Format::RGBA16F, Blend::Off, "sunlight by rays: gather");
        for (int i = 0; i < 2; i++) {
            const float c[16] = {1 / (float)W, 1 / (float)H, i ? 2.0f : 1.0f};
            full("sunCalmPs", {v.depth, v.normal, i ? v.shadeCalm : now}, c, sizeof c, {i ? v.shadeNew : v.shadeCalm}, Format::RGBA16F, Blend::Off, "sunlight by rays: smooth");
        }
    }
    // where a thing touches the ground the maps are too coarse: a short way along what is on the screen
    const bool contact = !sunRays && sunny && fd.shadowMap && quality.level >= 2;
    if (contact) {
        if (!v.contact) v.contact = dev.texture({W, H, Format::R8, 1, 1, SAMPLED | TARGET, false, "contact shadows"});
        const float k[16] = {0.35f, 12};
        full("contactPs", {v.depth, v.normal}, k, sizeof k, {v.contact}, Format::R8, Blend::Off, "contact shadows");
    }
    const bool some = std::exchange(inParts, false);
    const bool puffs = readyPuffs(fd, textures, ahead), puffShade = puffs && sunny && fd.shadowMap && quality.level >= 1 && shadeOfPuffs(fd);
    inParts = some;
    if (puffShade) {
        if (!v.contact) v.contact = dev.texture({W, H, Format::R8, 1, 1, SAMPLED | TARGET, false, "contact shadows"});
        Target t{v.contact, 0, 0, contact ? Load::Keep : Load::Clear};
        t.clear[0] = 1;
        std::vector<View> in(16);
        in[2] = v.depth; in[8] = puffSun;
        full("puffOverPs", in, puffBox, sizeof puffBox, t, Format::R8, Blend::Premultiplied, "shadow of smoke");
    }
    const bool touches = contact || puffShade;
    if (lampPass) {
        const auto make = [&](Texture*& t, Format f, const char* name) { if (!t) t = dev.texture({W, H, f, 1, 1, SAMPLED | TARGET, false, name}); };
        const bool first = !v.lampNew;
        make(v.lamp[0], Format::RGBA16F, "light of lamps"); make(v.lamp[1], Format::RGBA16F, "light of lamps"); make(v.lampNew, Format::RGBA16F, "light of lamps: new"); make(v.lampCalm, Format::RGBA16F, "light of lamps: smooth"); make(v.lampMix, Format::RG8, "light of lamps and contact shadows");
        Texture *before = v.lamp[(v.now + 1) & 1], *now = v.lamp[v.now & 1];
        const float k[16] = {1, v.hasLast && !v.fresh && !first && v.lampAt + 1 == v.now ? 1.0f : 0.0f, 0, 0, 1 / (float)W, 1 / (float)H};
        v.lampAt = v.now;
        std::vector<View> in(16);
        in[0] = v.depth; in[1] = v.normal; in[7] = own->rayColors; in[11] = lights.b; in[12] = clusters.b; in[13] = lightList.b;
        full("lampRayPs", in, k, sizeof k, {v.lampNew}, Format::RGBA16F, Blend::Off, "lamps by rays");
        std::vector<View> g(16);
        g[0] = v.depth; g[1] = v.normal; g[2] = v.lampNew; g[3] = v.motion; g[6] = before; g[7] = v.far[(v.now + 1) & 1];
        full("sunGatherPs", g, k, sizeof k, {now}, Format::RGBA16F, Blend::Off, "lamps by rays: gather");
        for (int i = 0; i < 3; i++) {
            const float c[16] = {1 / (float)W, 1 / (float)H, i == 1 ? 2.5f : 1.0f};
            full("lampCalmPs", {v.depth, v.normal, i == 0 ? now : i == 1 ? v.lampCalm : v.lampNew}, c, sizeof c, {i == 1 ? v.lampNew : v.lampCalm}, Format::RGBA16F, Blend::Off, "lamps by rays: smooth");
        }
        const float m[16] = {touches ? 1.0f : 0.0f};
        full("lampMixPs", {touches ? v.contact : dev.white(), v.lampCalm}, m, sizeof m, {v.lampMix}, Format::RG8, Blend::Off, "lamps by rays: mix");
    }
    if (rooms && !quality.rayBounce) {
        std::vector<View> in(16);
        in[0] = v.depth; in[1] = v.normal; in[3] = roomFar; in[4] = roomLight; in[9] = roomAt; in[8] = skyDiffuse;
        const float k[16] = {};
        full("probeSeenPs", in, k, sizeof k, {v.bounceFull}, COLOR, Blend::Off, "light of rooms");
    } else if (bounced) {
        Texture *before = v.bounce[(v.now + 1) & 1], *beforeMeta = v.bounceMeta[(v.now + 1) & 1], *now = v.bounce[v.now & 1], *meta = v.bounceMeta[v.now & 1];
        const float bw = (float)now->d.w, bh = (float)now->d.h;
        float k[20] = {v.hasLast && !v.fresh ? 1.0f : 0.0f, (float)quality.bounces, quality.rayLevel == RaysPath ? 72.0f : 40.0f - 28.0f * afterglow.speed, exact ? 1.0f : 0.0f, bw, bh, glowing.empty() ? 5.0f : sunny ? 1.0f : 0.25f};
        k[16] = cells[0]; k[17] = cells[1]; k[18] = std::clamp(afterglow.speed, 0.0f, 1.0f); k[19] = (float)((quality.cellRays & 3) + embers);
        std::vector<View> in(16);
        in[0] = v.depth; in[1] = v.normal; in[5] = skyBlur; in[6] = before; in[8] = skyDiffuse;
        const bool remembers = quality.afterglow > 0 && (quality.rayBounce ? !weak() : quality.bounce);
        if (remembers) {
            std::memcpy(k + 8, boxes, sizeof boxes);
            for (int i = 0; i < 2; i++) {
                if (!v.memory[i]) { v.memory[i] = dev.texture({1024, 512, COLOR, 1, 1, SAMPLED | TARGET, false, "light that is remembered"}); v.memoryKnown = false; }
                if (!v.memoryLooks[i]) v.memoryLooks[i] = dev.texture({1024, 512, Format::RGBA16F, 1, 1, SAMPLED | TARGET, false, "light that is remembered: where it looks"});
                if (!v.memoryFalls[i]) v.memoryFalls[i] = dev.texture({1024, 512, Format::RGBA32F, 1, 1, SAMPLED | TARGET, false, "light that is remembered: what falls there"});
            }
            float m[20];
            std::memcpy(m, k, sizeof m);
            m[0] = v.hasLast && !v.fresh && v.last ? 1.0f : 0.0f; m[1] = near ? 1.0f : 0.0f; m[2] = v.memoryKnown ? 0.0f : 1.0f; m[3] = quality.afterglow > 1 ? 1.0f : 0.0f;
            std::vector<View> q(16);
            const int old = (v.now + 1) & 1, fresh = v.now & 1;
            if (quality.rays) { q[2] = v.memoryFalls[old]; q[3] = v.memory[old]; q[5] = skyBlur; q[7] = own->rayColors; q[8] = skyDiffuse; q[9] = v.memoryLooks[old]; q[11] = lights.b; }
            else {
                q[11] = lights.b; q[0] = v.depth; q[1] = v.normal; q[2] = m[0] > 0 ? v.last : black; q[3] = v.memory[old]; q[7] = v.memoryLooks[old]; q[5] = near ? v.around[v.aroundShown] : skyBlur; q[8] = skyBlur; q[9] = v.memoryFalls[old];
            }
            PassDesc p;
            p.color = {{v.memory[fresh]}, {v.memoryLooks[fresh]}, {v.memoryFalls[fresh]}};
            for (const View& x : q) if (x.tex) p.reads.push_back(x.tex);
            p.name = "light that is remembered";
            dev.pass(p);
            PipeDesc d;
            d.vs = "fullVs"; d.ps = quality.rays ? "rememberRayPs" : "rememberPs"; d.color = {COLOR, Format::RGBA16F, Format::RGBA32F};
            dev.bind(dev.pipeline(d));
            dev.bind(dev.set(0, q));
            dev.constants(1, m, sizeof m);
            dev.draw(3);
            dev.endPass();
            v.memoryKnown = true;
            k[7] = 1;
        } else v.memoryKnown = false;
        if (quality.rayBounce) { in[2] = remembers ? v.memoryFalls[v.now & 1] : black; in[3] = roomFar; in[4] = roomLight; in[9] = roomAt; in[7] = own->rayColors; in[11] = lights.b; }
        else {
            in[2] = v.last; in[11] = lights.b;
            if (remembers) { in[3] = v.memory[v.now & 1]; in[7] = v.memoryLooks[v.now & 1]; in[9] = v.memoryFalls[v.now & 1]; }
        }
        full(quality.rayBounce ? "bouncePs" : "bounceScreenPs", in, k, sizeof k, {v.bounceNew}, COLOR, Blend::Off, "bounced light");
        {
            PassDesc p;
            p.color = {{now}, {meta}};
            if (inParts) for (Target& t : p.color) t.load = Load::Keep;
            p.reads = {v.depth, v.normal, v.motion, v.bounceNew, before, beforeMeta};
            p.name = "bounced light: gather";
            dev.pass(p);
            PipeDesc d;
            d.ps = "gatherPs"; d.color = {COLOR, Format::RGBA16F};
            std::vector<View> g(16);
            g[0] = v.depth; g[1] = v.normal; g[2] = v.bounceNew; g[3] = v.motion; g[6] = before; g[9] = beforeMeta;
            dev.bind(dev.set(0, g));
            dev.constants(1, k, sizeof k);
            cover(d);
            dev.endPass();
        }
        std::vector<View> c(16);
        c[0] = v.depth; c[1] = v.normal; c[9] = meta;
        k[0] = 1 / bw; k[1] = 1 / bh;
        Texture* chain[4] = {now, v.bounceCalm, v.bounceNew, v.bounceCalm};
        const int calm = std::clamp(quality.calm, 1, 3);
        for (int i = 0; i < calm; i++) { c[2] = chain[i]; k[2] = (float)(1 << i); full("calmPs", c, k, sizeof k, {chain[i + 1]}, COLOR, Blend::Off, "bounced light: smooth"); }
        c[2] = chain[calm];
        full("widenPs", c, k, sizeof k, {v.bounceFull}, COLOR, Blend::Off, "bounced light: full size");
    }
    if (ao) {
        const float radius = 1.1f, k[16] = {radius, 1.0f + fd.ssao * 0.8f, quality.level > 1 ? 3.0f : 2.0f, quality.level > 1 ? 5.0f : 4.0f};
        if (quality.rayCorners) {
            const float r[16] = {1.6f, 1.0f + fd.ssao * 0.5f, exact ? 1.0f : quality.level > 1 ? 4.0f : 2.0f};
            std::vector<View> in(16);
            in[0] = v.depth; in[1] = v.normal; in[7] = own->rayColors;
            full("aoRayPs", in, r, sizeof r, {v.aoRaw}, Format::R8, Blend::Off, "ambient occlusion by rays");
        } else full("aoPs", {v.depth, v.normal}, k, sizeof k, {v.aoRaw}, Format::R8, Blend::Off, "ambient occlusion");
        const float b[16] = {1 / (float)v.aoRaw->d.w, 1 / (float)v.aoRaw->d.h, 0.02f};
        full("edgeBlurPs", {v.depth, v.aoRaw}, b, sizeof b, {v.ao}, Format::R8, Blend::Off, "ambient occlusion");
    }
    if (mirror) {
        const float k[16] = {weak() ? 20.0f : quality.level > 1 ? 40.0f : 24.0f, quality.rayBounce || (bounced && !rooms) ? 1.0f : 0.0f, quality.rayMirrors ? 4.0f : 0.0f};
        if (quality.rayMirror) {
            std::vector<View> in(16);
            in[0] = v.depth; in[1] = v.normal; in[2] = v.last; in[5] = skyBlur; in[6] = quality.rayBounce || (bounced && !rooms) ? v.bounce[(v.now + 1) & 1] : black; in[7] = own->rayColors; in[3] = roomFar; in[4] = roomLight; in[9] = roomAt; in[8] = skyDiffuse; in[11] = lights.b;
            full("reflectRayPs", in, k, sizeof k, {v.reflect}, COLOR, Blend::Off, "reflections");
        } else full("reflectPs", {v.depth, v.normal, v.last, fb.flatOn.x > 0 ? v.flat : black}, k, sizeof k, {v.reflect}, COLOR, Blend::Off, "reflections");
        // rough surfaces have one ray for a pixel: neighbours help
        const auto& m = v.reflect->d;
        std::swap(v.mirrorCalm, v.mirrorLast);
        const bool kept = v.mirrorLast && !exact;
        if (!v.mirrorCalm) v.mirrorCalm = dev.texture({m.w, m.h, COLOR, 1, 1, SAMPLED | TARGET, false, "reflections: smooth"});
        const float c[16] = {1 / (float)m.w, 1 / (float)m.h, exact ? 2.2f : 1.6f, kept ? 0.88f : 0.0f};
        std::vector<View> in(16);
        in[0] = v.depth; in[1] = v.normal; in[2] = v.reflect; in[3] = v.motion; in[7] = kept ? v.mirrorLast : black;
        full("mirrorCalmPs", in, c, sizeof c, {v.mirrorCalm}, COLOR, Blend::Off, "reflections: smooth");
    }

    // ---- light
    const std::vector<View> lit = {sunMap, lampMap, ao ? v.ao : dev.white(), skyBlur, skyDiffuse, mirror ? v.mirrorCalm : black, bounced ? v.bounceFull : black, quality.rays ? View(own->rayColors) : View(near ? v.aroundBlur[v.aroundShown] : skyBlur), quality.rays ? sunRays ? View(v.shadeNew) : View() : View(near ? v.around[v.aroundShown] : skyBlur), lampPass ? v.lampMix : touches ? v.contact : dev.white(), instances.b, lights.b, clusters.b, lightList.b, bones.b, lampMatrix.b};
    std::vector<Texture*> litReads = {sunMap, lampMap, skyBlur, skyDiffuse};
    if (ao) litReads.push_back(v.ao);
    if (mirror) litReads.push_back(v.mirrorCalm);
    if (bounced) litReads.push_back(v.bounceFull);
    if (sunRays) litReads.push_back(v.shadeNew);
    if (lampPass) litReads.push_back(v.lampMix); else if (touches) litReads.push_back(v.contact);
    if (near) { litReads.push_back(v.aroundBlur[v.aroundShown]); litReads.push_back(v.around[v.aroundShown]); }
    partDepth();
    // several points in each pixel: the shapes once more, with a depth for every point. The light then falls once on each thing that a pixel holds a part of
    const bool shapes = steady && fd.edges == Edges::Shapes && !inParts;
    if (shapes) {
        if (v.manyDepth && v.manyDepth->d.samples != points) { dev.destroy(v.manyDepth); dev.destroy(v.manyColor); v.manyDepth = v.manyColor = nullptr; }
        if (!v.manyDepth) {
            v.manyDepth = dev.texture({W, H, Format::D32F, 1, 1, DEPTH, false, "depth of many points", points});
            v.manyColor = dev.texture({W, H, COLOR, 1, 1, SAMPLED | TARGET, false, "scene of many points", points});
        }
        many = points;
        PassDesc p;
        p.depth = {v.manyDepth, 0, 0, Load::Clear, {0}};
        p.name = "depth of many points";
        dev.pass(p);
        dev.bind(dev.set(0, none));
        drawBatches(fd, textures, camPlanes, 9, Format::None, Format::D32F);
        drawGrass(fd, textures, camPlanes, false);
        dev.endPass();
    }
    {
        PassDesc p;
        p.color = {{shapes ? v.manyColor : v.color, 0, 0, inParts ? Load::Keep : Load::Clear}};
        p.depth = {shapes ? v.manyDepth : against, 0, 0, Load::Keep};
        p.depthReadOnly = true;
        p.reads = litReads;
        p.name = "light";
        dev.pass(p);
        dev.bind(dev.set(0, lit));
        drawBatches(fd, textures, camPlanes, 2, COLOR, Format::D32F);
        drawGrass(fd, textures, camPlanes, true);
        PipeDesc d;
        d.vs = "fullVs"; d.ps = "skyPs"; d.color = {COLOR}; d.depth = Format::D32F; d.cmp = Cmp::GreaterEqual; d.samples = many;
        dev.bind(dev.pipeline(d));
        std::vector<View> behind(16);
        behind[7] = fd.realSky && cloudNoise ? cloudNoise : noClouds;
        behind[6] = photo ? photo : black;
        dev.bind(dev.set(0, behind));
        dev.draw(3);
        dev.endPass();
    }
    many = 1;
    if (shapes) { const float k[16] = {fd.exposure}; full("pointsPs", {v.manyColor}, k, sizeof k, {v.color}, COLOR, Blend::Off, "many points become a pixel"); }
    if (!decals.empty()) {                                  // pictures on whatever is in their boxes, with the light that is there
        PassDesc p;
        p.color = {{v.color, 0, 0, Load::Keep}};
        p.reads = litReads;
        p.reads.push_back(against);
        p.reads.push_back(v.normal);
        p.name = "decals";
        dev.pass(p);
        dev.bind(dev.set(0, lit));
        PipeDesc d;
        d.vs = "meshVs"; d.ps = quality.rays ? "decalRayPs" : "decalPs"; d.layout = Layout::Mesh; d.color = {COLOR}; d.cull = Cull::Front; d.blend = Blend::KeepAlpha;
        dev.bind(dev.pipeline(d));
        for (size_t i = 0; i < decals.size(); i++) {
            const Item3D& it = fd.items[(size_t)decals[i]];
            const V3 x = it.model.dir(V3(0.5f, 0, 0)), y = it.model.dir(V3(0, 0.5f, 0)), z = it.model.dir(V3(0, 0, 0.5f));
            if (!sees(camPlanes, it.model.point(V3(0, 0, 0)), std::sqrt(x.dot(x) + y.dot(y) + z.dot(z)))) { stats.culled++; continue; }
            std::vector<View> s(8);
            Texture *t = texture(it.mat.texAlbedo, textures), *n = texture(it.mat.texNormal, textures);
            s[0] = t ? t : dev.white(); s[1] = n ? n : flatNormal; s[5] = v.normal; s[6] = against; s[7] = tintNow ? tintNow : noClouds;
            dev.bind(dev.set(1, s));
            const Mesh& g = own->meshes[(size_t)it.mesh];
            dev.vertices(g.verts);
            dev.indices(g.index);
            const uint32_t c[4] = {(uint32_t)(order.size() + waters.size() + i)};
            dev.constants(2, c, sizeof c);
            dev.drawIndexed(g.lods[0].count, 0);
            stats.draws++;
        }
        dev.endPass();
    }
    if (air) {
        float k[20] = {quality.level > 1 && !weak() ? 24.0f : 12.0f, std::min(120.0f, reach), quality.level > 1 ? weak() ? 12.0f : 24.0f : quality.level ? 8.0f : 0.0f};
        const bool shows = v.memoryKnown && quality.afterglow > 1;
        Texture* inAir = shows ? v.memoryFalls[v.now & 1] : black;
        k[4] = shows ? 1.0f : 0.0f; k[5] = afterglow.strength; k[16] = cells[0]; k[17] = cells[1];
        std::memcpy(k + 8, boxes, sizeof boxes);
        if (quality.rayHaze) {
            std::vector<View> in(16);
            in[0] = v.depth; in[2] = inAir; in[3] = roomFar; in[4] = roomLight; in[9] = roomAt; in[7] = own->rayColors; in[11] = lights.b; in[6] = tintNow ? tintNow : noClouds;
            full("hazeRayPs", in, k, sizeof k, {v.haze}, COLOR, Blend::Off, "haze by rays");
        } else { std::vector<View> in(16); in[0] = v.depth; in[1] = lampMap; in[2] = inAir; in[4] = sunMap; in[11] = lights.b; in[15] = lampMatrix.b; in[6] = tintNow ? tintNow : noClouds; full("hazePs", in, k, sizeof k, {v.haze}, COLOR, Blend::Off, "haze"); }
        const float b[16] = {1 / (float)v.haze->d.w, 1 / (float)v.haze->d.h, 0, fd.hazeFar ? std::min(120.0f, reach) : 0.0f};
        full("hazeOverPs", {v.depth, v.haze}, b, sizeof b, {v.color, 0, 0, Load::Keep}, COLOR, Blend::KeepPremultiplied, "haze");
    }
    if (fd.realSky && fd.clouds > 0 && cloudNoise && !photo) {
        // a camera or a thing up where the clouds are: they hide what is behind them
        bool high = fd.camPos.y > 900;
        for (size_t i = 0; i < fd.items.size() && !high; i++) high = fd.items[i].model.m[13] > 1000;
        if (high) {
            std::vector<View> in(16);
            in[0] = v.depth; in[7] = cloudNoise;
            full("cloudsOverPs", in, nullptr, 0, {v.color, 0, 0, Load::Keep}, COLOR, Blend::KeepPremultiplied, "clouds");
        }
    }
    if (fd.drops && !fd.drops->empty() && !fd.liquids.empty()) {
        // Undertow: how near the drops are, how thick what they make is, both made smooth, and then the light
        const int count = (int)(fd.drops->size() / 12), hw = std::max(1, v.w / 2), hh = std::max(1, v.h / 2);
        const float apart = fd.dropsApart;
        const auto make = [&](Texture*& t, int w, int h, Format f, uint8_t use, const char* name) { if (!t) t = dev.texture({w, h, f, 1, 1, use, false, name}); };
        make(v.dropsAt[0], v.w, v.h, Format::RGBA16F, SAMPLED | TARGET, "drops"); make(v.dropsAt[1], v.w, v.h, Format::RGBA16F, SAMPLED | TARGET, "drops: smooth");
        make(v.dropsMove, v.w, v.h, Format::RG16F, SAMPLED | TARGET, "drops: motion"); make(v.dropsDepth, v.w, v.h, Format::D32F, DEPTH, "drops: depth"); make(v.dropsThick, hw, hh, Format::RGBA16F, SAMPLED | TARGET, "drops: thickness"); make(v.dropsWay, hw, hh, Format::RGBA16F, SAMPLED | TARGET, "drops: skin");
        make(v.under, v.w, v.h, COLOR, SAMPLED | TARGET, "under water");
        readyDrops(fd);
        std::vector<View> in(16);
        in[0] = v.depth; in[10] = drops.b; in[12] = liquidKinds.b;
        float k[20] = {0.95f, (float)v.w / (float)hw, 2.0f};
        for (const bool thick : {false, true}) {
            PassDesc p;
            if (thick) { p.color = {{v.dropsThick, 0, 0, Load::Clear}, {v.dropsWay, 0, 0, Load::Clear}}; p.name = "liquid: thickness"; in[1] = v.dropsAt[0]; }
            else { p.color = {{v.dropsAt[0], 0, 0, Load::Clear}, {v.dropsMove, 0, 0, Load::Clear}}; p.depth = {v.dropsDepth, 0, 0, Load::Clear}; p.name = "liquid: drops"; }
            p.reads = {v.depth};
            if (thick) p.reads.push_back(v.dropsAt[0]);
            dev.pass(p);
            PipeDesc d;
            d.vs = "dropVs"; d.ps = thick ? "thickPs" : "dropPs";
            if (thick) { d.color = {Format::RGBA16F, Format::RGBA16F}; d.blend = Blend::Add; } else { d.color = {Format::RGBA16F, Format::RG16F}; d.depth = Format::D32F; d.cmp = Cmp::GreaterEqual; d.depthWrite = true; }
            dev.bind(dev.pipeline(d));
            dev.bind(dev.set(0, in));
            dev.constants(1, k, sizeof k);
            dev.draw(count * 6);
            stats.draws++;
            dev.endPass();
        }
        const int rounds = weak() ? 1 : 2;
        for (int i = 0; i < rounds * 2; i++) {
            const float c[16] = {i & 1 ? 0.0f : 1.0f, i & 1 ? 1.0f : 0.0f, apart * (i < 2 ? 2.6f : 1.3f), apart * 1.1f};
            full("calmDropsPs", {v.depth, v.dropsAt[i & 1]}, c, sizeof c, {v.dropsAt[~i & 1]}, Format::RGBA16F, Blend::Off, "liquid: smooth");
        }
        full("copyPs", {v.color}, nullptr, 0, {v.under}, COLOR, Blend::Off, "liquid");
        k[0] = apart; k[4] = v.memoryKnown ? 1.0f : 0.0f; k[16] = cells[0]; k[17] = cells[1];
        std::memcpy(k + 8, boxes, sizeof boxes);
        in[1] = v.dropsAt[0]; in[2] = v.under; in[3] = v.dropsThick; in[4] = sunMap; in[5] = skyBlur; in[6] = skyDiffuse; in[7] = v.memoryKnown ? v.memoryFalls[v.now & 1] : black; in[11] = lights.b;
        if (near) in[8] = v.aroundBlur[v.aroundShown];
        in[9] = v.dropsWay;
        full("liquidPs", in, k, sizeof k, {v.color, 0, 0, Load::Keep}, COLOR, Blend::KeepAlpha, "liquid: light");
        {
            PassDesc p;
            p.color = {{v.motion, 0, 0, Load::Keep}};
            p.depth = {v.depth, 0, 0, Load::Keep};
            p.reads = {v.dropsAt[0], v.dropsMove};
            p.name = "liquid: depth";
            dev.pass(p);
            PipeDesc d;
            d.vs = "fullVs"; d.ps = "dropsDepthPs"; d.color = {Format::RG16F}; d.depth = Format::D32F; d.cmp = Cmp::GreaterEqual; d.depthWrite = true;
            dev.bind(dev.pipeline(d));
            std::vector<View> q(16);
            q[1] = v.dropsAt[0]; q[2] = v.dropsMove;
            dev.bind(dev.set(0, q));
            dev.draw(3);
            dev.endPass();
        }
    }
    if (!waters.empty()) {
        const bool rippled = fd.ripples && fd.ripples->size() == (size_t)Ripples::N * Ripples::N * 2;
        if (rippled) {
            if (!ripples) ripples = dev.texture({Ripples::N, Ripples::N, Format::RG16F, 1, 1, SAMPLED, false, "small waves"}, fd.ripples->data());
            else if (ripplesNow != fd.ripplesNow) dev.update(ripples, 0, 0, 0, 0, Ripples::N, Ripples::N, fd.ripples->data());
            ripplesNow = fd.ripplesNow;
        }
        if (!v.under) v.under = dev.texture({v.w, v.h, COLOR, 1, 1, SAMPLED | TARGET, false, "under water"});
        full("copyPs", {v.color}, nullptr, 0, {v.under}, COLOR, Blend::Off, "water");
        // seen from below the sheet is drawn too; its own waves do not hide each other much, so it needs no depth of its own
        PassDesc p;
        p.color = {{v.color, 0, 0, Load::Keep}};
        p.depth = {against, 0, 0, Load::Keep};
        p.depthReadOnly = true;
        p.reads = litReads;
        p.reads.push_back(v.depth);
        p.reads.push_back(v.under);
        p.name = "water";
        dev.pass(p);
        dev.bind(dev.set(0, lit));
        PipeDesc d;
        d.vs = "waterVs"; d.ps = quality.rayGlass || quality.rayWater ? "waterRayPs" : "waterPs"; d.layout = Layout::Mesh; d.color = {COLOR}; d.depth = Format::D32F; d.cmp = Cmp::GreaterEqual; d.blend = Blend::KeepAlpha;
        dev.bind(dev.pipeline(d));
        std::vector<View> s(8);
        s[4] = rippled ? ripples : black; s[5] = v.under; s[6] = v.depth; s[7] = tintNow ? tintNow : noClouds;
        dev.bind(dev.set(1, s));
        float rk[32] = {};
        rk[28] = fd.ripplesAt[0]; rk[29] = fd.ripplesAt[1]; rk[30] = 1 / (Ripples::N * Ripples::CELL); rk[31] = rippled ? 1.0f : 0.0f;
        dev.constants(1, rk, sizeof rk);
        for (size_t i = 0; i < waters.size(); i++) {
            const Mesh& g = own->meshes[(size_t)fd.items[(size_t)waters[i]].mesh];
            dev.vertices(g.verts);
            dev.indices(g.index);
            const uint32_t c[4] = {(uint32_t)(order.size() + i)};
            dev.constants(2, c, sizeof c);
            dev.drawIndexed(g.lods[0].count, 0);
            stats.draws++;
        }
        dev.endPass();
    }
    const bool blended = std::any_of(batches.begin(), batches.end(), [](const Batch& b) { return b.blended && !b.glass; }), glasses = std::any_of(batches.begin(), batches.end(), [](const Batch& b) { return b.glass; });
    const auto clearPass = [&](const char* name, bool under) {
        PassDesc p;
        p.color = {{v.color, 0, 0, Load::Keep}};
        p.depth = {against, 0, 0, Load::Keep};
        p.depthReadOnly = true;
        p.reads = litReads;
        p.reads.push_back(v.depth);
        if (under) { p.reads.push_back(v.under); p.reads.push_back(v.underDepth); }
        p.name = name;
        dev.pass(p);
        dev.bind(dev.set(0, lit));
    };
    if (blended) {
        clearPass("transparent", false);
        drawBatches(fd, textures, camPlanes, 3, COLOR, Format::D32F);
        dev.endPass();
    }
    if (glasses) {
        // bodies of glass: the picture so far is what is seen through them. First how near they are, so that of two sides of a bottle the nearer one is drawn
        if (!v.under) v.under = dev.texture({v.w, v.h, COLOR, 1, 1, SAMPLED | TARGET, false, "under water"});
        if (!v.underDepth) v.underDepth = dev.texture({v.w, v.h, Format::R32F, 1, 1, SAMPLED | TARGET, false, "behind glass"});
        full("copyPs", {v.color}, nullptr, 0, {v.under}, COLOR, Blend::Off, "glass");
        full("copyDepthPs", {v.depth}, nullptr, 0, {v.underDepth}, Format::R32F, Blend::Off, "glass");
        PassDesc p;
        p.color = {{v.motion, 0, 0, Load::Keep}};
        p.depth = {v.depth, 0, 0, Load::Keep};
        p.name = "glass";
        dev.pass(p);
        dev.bind(dev.set(0, lit));
        drawBatches(fd, textures, camPlanes, 6, Format::RG16F, Format::D32F);
        dev.endPass();
        partDepth();
        behindGlass = v.under; depthBehind = v.underDepth;
        clearPass("glass", true);
        drawBatches(fd, textures, camPlanes, 7, COLOR, Format::D32F);
        dev.endPass();
    }
    if (!fd.particles.empty()) {
        clearPass("particles", false);
        if (!fd.particles.empty()) {
            struct P { V3 at; float size; F4 c; float far; };
            std::vector<P> ps;
            for (size_t i = 0; i + 7 < fd.particles.size(); i += 8) {
                const float* q = &fd.particles[i];
                const V3 at(q[0], q[1], q[2]);
                ps.push_back({at, q[3], {lin(q[4]) * 1.6f, lin(q[5]) * 1.6f, lin(q[6]) * 1.6f, q[7]}, (at - fd.camPos).dot(ahead)});
            }
            std::stable_sort(ps.begin(), ps.end(), [](const P& x, const P& y) { return x.far > y.far; });
            std::vector<F4> buf;
            for (const P& q : ps) { buf.push_back({q.at.x, q.at.y, q.at.z, q.size}); buf.push_back(q.c); }
            fill(particles, BufUse::Storage, buf.data(), buf.size() * 16, 32);
            PipeDesc d;
            d.vs = "particleVs"; d.ps = "particlePs"; d.color = {COLOR}; d.depth = Format::D32F; d.cmp = Cmp::GreaterEqual; d.blend = Blend::Premultiplied;
            dev.bind(dev.pipeline(d));
            std::vector<View> s(16);
            s[0] = v.depth; s[10] = particles.b;
            dev.bind(dev.set(0, s));
            dev.draw((int)ps.size() * 6);
            stats.draws++;
        }
        dev.endPass();
    }

    if (!fd.swarms.empty()) {
        std::vector<uint32_t> turn;
        std::vector<std::pair<float, uint32_t>> far;
        std::vector<float> laid;
        for (const FrameData::Swarm& w : fd.swarms) if (w.sorted && w.count > 1) {
            if (laid.empty()) laid = fd.swarm;
            far.resize(w.count);
            for (uint32_t i = 0; i < w.count; i++) { const float* q = &fd.swarm[(size_t)(w.first + i) * 20]; far[i] = {-(V3(q[0], q[1], q[2]) - fd.camPos).dot(ahead), i}; }
            std::sort(far.begin(), far.end());
            for (uint32_t i = 0; i < w.count; i++) std::memcpy(&laid[(size_t)(w.first + i) * 20], &fd.swarm[(size_t)(w.first + far[i].second) * 20], 80);
        }
        lampsOnSwarms(fd, laid);
        const std::vector<float>& all = laid.empty() ? fd.swarm : laid;
        fill(swarm, BufUse::Storage, all.data(), all.size() * 4, 80);
        for (const bool moves : {false, true}) {                    // and how they move, so that what gathers the frames follows them
        if (moves && (!v.motion || !v.hasLast)) break;
        PipeDesc d;
        d.vs = "swarmVs"; d.depth = Format::D32F; d.cmp = Cmp::GreaterEqual;
        if (moves) {
            PassDesc p;
            p.color = {{v.motion, 0, 0, Load::Keep}};
            p.depth = {v.depth, 0, 0, Load::Keep};
            p.depthReadOnly = true;
            p.name = "particles: motion";
            dev.pass(p);
            d.ps = "swarmMotionPs"; d.color = {Format::RG16F};
        } else { clearPass("particles", false); d.ps = "swarmPs"; d.color = {COLOR}; d.blend = Blend::Premultiplied; }
        dev.bind(dev.pipeline(d));
        std::vector<View> s(16);
        s[0] = v.depth; s[3] = v.memoryKnown ? v.memoryFalls[v.now & 1] : black; s[11] = swarm.b;
        dev.bind(dev.set(0, s));
        for (const FrameData::Swarm& w : fd.swarms) {
            Texture* t = w.tex >= 0 ? texture(w.tex, textures) : nullptr;
            dev.bind(dev.set(1, {t ? t : dev.white()}));
            float k[20] = {(float)w.columns, (float)w.rows, t ? 1.0f : 0.0f, w.lit ? 1.0f : 0.0f, (float)w.first, 1 / (py * (float)H * 0.5f)};
            std::memcpy(k + 8, boxes, sizeof boxes);
            k[16] = cells[0]; k[17] = cells[1]; k[18] = v.memoryKnown && quality.afterglow > 1 ? 1.0f : 0.0f;
            dev.constants(1, k, sizeof k);
            dev.draw((int)w.count * 6);
            stats.draws++;
        }
        dev.endPass();
        }
    }

    if (puffs) {
        PassDesc p;
        p.color = {{v.color, 0, 0, Load::Keep}};
        p.depth = {against, 0, 0, Load::Keep};
        p.depthReadOnly = true;
        p.reads = {against, sunMap, lampMap, skyDiffuse};
        if (puffShade) p.reads.push_back(puffSun);
        if (quality.rays) for (Texture* t : {roomFar, roomLight, roomAt}) if (t != black) p.reads.push_back(t);
        p.name = "smoke";
        dev.pass(p);
        PipeDesc d;
        d.vs = quality.rays ? "puffRayVs" : "puffVs"; d.ps = quality.rays ? "puffRayPs" : "puffPs"; d.color = {COLOR}; d.depth = Format::D32F; d.cmp = Cmp::Always; d.blend = Blend::Premultiplied;
        dev.bind(dev.pipeline(d));
        std::vector<View> in(16);
        in[0] = sunMap; in[1] = lampMap; in[2] = against; in[5] = skyDiffuse; in[6] = puffSheets; in[8] = puffShade ? puffSun : puffNone; in[10] = particles2.b; in[11] = lights.b; in[15] = lampMatrix.b;
        if (quality.rays) { in[3] = roomFar; in[4] = roomLight; in[9] = roomAt; in[7] = own->rayColors; } else in[3] = v.memoryKnown ? v.memoryFalls[v.now & 1] : black;
        dev.bind(dev.set(0, in));
        float pk[28] = {};
        std::memcpy(pk, puffBox, sizeof puffBox);
        std::memcpy(pk + 16, boxes, sizeof boxes);
        pk[24] = cells[0]; pk[25] = cells[1]; pk[26] = v.memoryKnown && quality.afterglow > 1 ? 1.0f : 0.0f;
        dev.constants(1, pk, sizeof pk);
        dev.draw(puffCount * 54);
        stats.draws++;
        dev.endPass();
    }

    if (fd.rain > 0) {
        // drops fall with 9.5 m/s; who moves meets them from ahead
        const double at[3] = {fd.camPos.x + fd.origin[0], fd.camPos.y, fd.camPos.z + fd.origin[1]}, gap = (double)fd.time - v.rainWhen;
        V3 go((float)((at[0] - v.rainFrom[0]) / std::max(gap, 1e-4)), (float)((at[1] - v.rainFrom[1]) / std::max(gap, 1e-4)), (float)((at[2] - v.rainFrom[2]) / std::max(gap, 1e-4)));
        if (gap > 0 && gap < 0.5 && go.len() < 400) v.rainGo = v.rainGo + (go - v.rainGo) * (1 - std::exp(-(float)gap * 6)); else if (gap != 0) v.rainGo = V3();
        V3 up = V3(v.rainGo.x, std::max(v.rainGo.y + 9.5f, 2.0f), v.rainGo.z);
        const float fast = up.len();
        up = up * (1 / fast);
        if (gap > 0 && gap < 0.5) v.rainFell = std::fmod(v.rainFell + gap * std::min(fast, 60.0f), 4000.0);
        for (int i = 0; i < 3; i++) v.rainFrom[i] = at[i];
        v.rainWhen = fd.time;
        const float k[16] = {fd.rain, 0, 0, 0, up.x, up.y, up.z, (float)v.rainFell};
        full("rainPs", {v.depth}, k, sizeof k, {v.color, 0, 0, Load::Keep}, COLOR, Blend::Premultiplied, "rain");
    }

    if (!waters.empty() && (smooth || steady)) {
        PassDesc p;
        p.color = {{v.motion, 0, 0, Load::Keep}};
        p.depth = {v.depth, 0, 0, Load::Keep};
        p.name = "water";
        dev.pass(p);
        dev.bind(dev.set(0, none));
        PipeDesc d;
        d.vs = "waterVs"; d.ps = "waterMotionPs"; d.layout = Layout::Mesh; d.color = {Format::RG16F}; d.depth = Format::D32F; d.cmp = Cmp::GreaterEqual; d.depthWrite = true;
        dev.bind(dev.pipeline(d));
        for (size_t i = 0; i < waters.size(); i++) {
            const Mesh& g = own->meshes[(size_t)fd.items[(size_t)waters[i]].mesh];
            dev.vertices(g.verts);
            dev.indices(g.index);
            const uint32_t c[4] = {(uint32_t)(order.size() + i)};
            dev.constants(2, c, sizeof c);
            dev.drawIndexed(g.lods[0].count, 0);
        }
        dev.endPass();
    }

    // ---- the picture becomes smooth, glows, gets its tones
    Texture *result = v.history[v.now & 1], *kept = nullptr;
    bool grown = false;
    if (smooth && upscaler == Upscaler::GSR && W <= outW) {
        if (!v.moved) v.moved = dev.texture({W, H, Format::RGBA16F, 1, 1, SAMPLED | TARGET, false, "movement"});
        const float m[16] = {2 * std::atan((float)W / (float)H / py)};
        full("gsrMovePs", {v.depth, v.motion}, m, sizeof m, {v.moved}, Format::RGBA16F, Blend::Off, "upscaling");
        const float k[16] = {v.hasLast && v.last != v.grown && v.grownLast == (int)upscaler ? 1.0f : 0.0f, (float)outW / (float)W, jx * 0.5f * (float)W, -jy * 0.5f * (float)H, (float)outW, (float)outH, 0.3f};
        full("gsrPs", {v.color, v.history[(v.now + 1) & 1], v.moved}, k, sizeof k, {result}, COLOR, Blend::Off, "upscaling");
        v.grownLast = (int)upscaler;
        grown = true;
    } else if (smooth && upscaler != Upscaler::Own && upscaler != Upscaler::GSR && dev.can(upscaler)) {                    // what this API cannot do stays chosen for one that can
        // more points than the screen has: they become fewer first. An upscaler takes no larger scene than its result, and a result of 200% would cost it four times the time
        const bool fewer = W > outW;
        const int sw = fewer ? outW : W, sh = fewer ? outH : H;
        if (!v.grown) v.grown = dev.texture({outW, outH, COLOR, 1, 1, (uint8_t)(SAMPLED | TARGET | WRITTEN), false, "upscaled"});
        if (!v.glass) v.glass = dev.texture({sw, sh, Format::R8, 1, 1, SAMPLED | TARGET, false, "see-through"});
        Upscale u;
        u.color = v.color; u.depth = v.depth; u.motion = v.motion;
        if (fewer) {
            if (!v.smallColor) {
                v.smallColor = dev.texture({sw, sh, COLOR, 1, 1, SAMPLED | TARGET, false, "scene of the screen's size"});
                v.smallDepth = dev.texture({sw, sh, Format::R32F, 1, 1, SAMPLED | TARGET, false, "its depth"});
                v.smallMotion = dev.texture({sw, sh, Format::RG16F, 1, 1, SAMPLED | TARGET, false, "its movement"});
            }
            PassDesc p;
            p.color = {{v.smallColor}, {v.smallDepth}, {v.smallMotion}, {v.glass}};
            p.reads = {v.color, v.depth, v.motion};
            p.name = "many points for a pixel";
            dev.pass(p);
            PipeDesc d;
            d.vs = "fullVs"; d.ps = "smallerPs"; d.color = {COLOR, Format::R32F, Format::RG16F, Format::R8};
            dev.bind(dev.pipeline(d));
            const float k[16] = {1 / (float)outW, 1 / (float)outH, 1 / (float)W, 1 / (float)H};
            dev.constants(1, k, sizeof k);
            std::vector<View> in(16);
            in[0] = v.color; in[1] = v.depth; in[2] = v.motion;
            dev.bind(dev.set(0, in));
            dev.draw(3);
            dev.endPass();
            u.color = v.smallColor; u.depth = v.smallDepth; u.motion = v.smallMotion;
        } else full("maskOfPs", {v.color}, nullptr, 0, {v.glass}, Format::R8, Blend::Off, "upscaling");
        u.mask = v.glass; u.out = v.grown;
        u.w = sw; u.h = sh;
        // where in its pixel this picture was taken: at most half a pixel to each side, they refuse more
        u.jitterX = std::clamp(jx * 0.5f * (float)sw, -0.5f, 0.5f); u.jitterY = std::clamp(-jy * 0.5f * (float)sh, -0.5f, 0.5f);
        u.seconds = fd.time - v.lastTime; u.nearPlane = NEAR; u.fov = 2 * std::atan(1 / py);
        u.reset = !v.hasLast || v.grownLast != (int)upscaler;
        grown = dev.upscale(upscaler, u);
        if (grown) {
            v.grownLast = (int)upscaler;
            result = v.grown;
        } else v.grownLast = -1;
    }
    if (!grown) v.grownLast = -1;
    if (grown) {}
    else if (steady && fd.edges == Edges::Many && W > outW * 2) {                    // so many points speak for themselves, no frames before are needed
        const float k[16] = {1 / (float)outW, 1 / (float)outH, 1 / (float)W, 1 / (float)H, fd.exposure};
        full("fewerPs", {v.color}, k, sizeof k, {result}, COLOR, Blend::Off, "many points for a pixel");
    }
    else if (!smooth && !steady) full("copyPs", {v.color}, nullptr, 0, {result}, COLOR, Blend::Off, "picture");        // a film gathers many pictures itself: every pixel as it was drawn
    else {
        const float k[16] = {(smooth || steady) && v.hasLast && v.last != v.grown ? 1.0f : 0.0f, (float)keptW / (float)W, jx * 0.5f * (float)W, -jy * 0.5f * (float)H, (float)keptW, (float)keptH, 1 / (float)keptW, 1 / (float)keptH, steady ? 1.0f : 0.0f, sunRays && v.hasLast && !v.fresh ? 1.0f : 0.0f, smooth && !exact && fd.smoothLevel > 0 && !fd.finer ? (float)fd.smoothLevel * 2 : 32.0f};
        Texture *before = v.history[(v.now + 1) & 1], *beforeFar = v.far[(v.now + 1) & 1];
        PassDesc p;
        p.color = {{result}, {v.far[v.now & 1]}};
        p.reads = {v.color, before, v.motion, v.depth, beforeFar};
        if (sunRays) for (Texture* t : v.shade) p.reads.push_back(t);
        p.name = "anti-aliasing";
        dev.pass(p);
        PipeDesc d;
        d.vs = "fullVs"; d.ps = "taaPs"; d.color = {COLOR, COLOR};
        dev.bind(dev.pipeline(d));
        dev.constants(1, k, sizeof k);
        std::vector<View> in(16);
        in[0] = v.color; in[1] = before; in[2] = v.motion; in[3] = v.depth; in[7] = beforeFar;
        if (sunRays) { in[8] = v.shade[v.now & 1]; in[9] = v.shade[(v.now + 1) & 1]; }
        dev.bind(dev.set(0, in));
        dev.draw(3);
        dev.endPass();
    }
    if (result->d.w != outW || result->d.h != outH) {
        if (!v.plain) v.plain = dev.texture({outW, outH, COLOR, 1, 1, SAMPLED | TARGET, false, "picture with smooth edges"});
        const float k[16] = {1 / (float)outW, 1 / (float)outH, 1 / (float)keptW, 1 / (float)keptH, fd.exposure};
        full("fewerPs", {result}, k, sizeof k, {v.plain}, COLOR, Blend::Off, "anti-aliasing");
        kept = result;
        result = v.plain;
    }
    if (steady && (fd.edges == Edges::Fast || fd.edges == Edges::Good || fd.edges == Edges::Shapes)) {      // holes of leaves, letters and panes have no points of their own: they are looked for
        // edges out of this picture alone. What was gathered stays as it is for the next frame
        const int far = fd.edges == Edges::Shapes ? 8 : fd.level(8);
        const float k[16] = {(float)W, (float)H, (float)far, 0, (float)outW, (float)outH, 1 / (float)outW, 1 / (float)outH};
        if (!v.plain) v.plain = dev.texture({outW, outH, COLOR, 1, 1, SAMPLED | TARGET, false, "picture with smooth edges"});
        if (fd.edges == Edges::Fast) full("edgeFastPs", {result}, k, sizeof k, {v.plain}, COLOR, Blend::Off, "anti-aliasing");
        else {
            if (!v.edges) {
                v.edges = dev.texture({outW, outH, Format::RG8, 1, 1, SAMPLED | TARGET, false, "edges"});
                v.edgeWeights = dev.texture({outW, outH, Format::RGBA8, 1, 1, SAMPLED | TARGET, false, "sides of edges"});
            }
            full("edgeFindPs", {result}, k, sizeof k, {v.edges}, Format::RG8, Blend::Off, "anti-aliasing");
            full("edgeWeightPs", {result, v.edges}, k, sizeof k, {v.edgeWeights}, Format::RGBA8, Blend::Off, "anti-aliasing");
            full("edgeMixPs", {result, v.edgeWeights}, k, sizeof k, {v.plain}, COLOR, Blend::Off, "anti-aliasing");
        }
        kept = result;
        result = v.plain;
    }
    inParts = false;
    // ---- the lens and the shutter of a game; films gather many pictures instead
    Texture* shown = result;
    int posts = 0;
    auto post = [&](const char* ps, const float (&k)[16], const char* name) {
        Texture*& t = v.post[posts++];
        if (!t) t = dev.texture({outW, outH, COLOR, 1, 1, SAMPLED | TARGET, false, "lens"});
        full(ps, {shown, v.depth, v.motion}, k, sizeof k, {t}, COLOR, Blend::Off, name);
        shown = t;
    };
    if (!exact && fd.motionBlur > 0 && v.hasLast) { const float k[16] = {fd.motionBlur / (float)(target == dev.backbuffer() && dev.betweens() ? std::max(1, fd.betweenTimes) : 1), 0, 0, 0, (float)outW, (float)outH, 1 / (float)outW, 1 / (float)outH}; post("motionBlurPs", k, "motion blur"); }
    if (!exact && fd.focusBlur > 0 && fd.focus > 0) { const float k[16] = {fd.focus, fd.focusBlur * 0.022f * (float)outH, 0, 0, (float)outW, (float)outH, 1 / (float)outW, 1 / (float)outH}; post("lensPs", k, "depth of field"); }
    // ---- the eye gets used to the light
    Texture* eye = nullptr;
    if (fd.eye > 0) {
        const bool known = v.eye[0] != nullptr;
        if (!known) for (Texture*& t : v.eye) t = dev.texture({1, 1, Format::RGBA16F, 1, 1, SAMPLED | TARGET, false, "eye"});
        Texture *was = v.eye[(v.now + 1) & 1];
        eye = v.eye[v.now & 1];
        const float dt = std::clamp(fd.time - v.lastTime, 0.0f, 0.2f), k[16] = {exact ? 0.12f : std::max(1 - std::exp(-dt * 2.2f), 0.02f), known && v.hasLast ? 1.0f : 0.0f, fd.eye};
        full("adaptPs", {shown, was}, k, sizeof k, {eye}, Format::RGBA16F, Blend::Off, "exposure");
    }
    const bool local = fd.localLight > 0 && quality.level > 0;
    if (local) {
        const int lw = std::max(8, outW / 14), lh = std::max(8, outH / 14);
        for (Texture*& t : v.local) if (!t) t = dev.texture({lw, lh, Format::RG16F, 1, 1, SAMPLED | TARGET, false, "light around"});
        const float k[16] = {0.25f / (float)lw, 0.25f / (float)lh};
        full("localPs", {shown}, k, sizeof k, {v.local[0]}, Format::RG16F, Blend::Off, "light around");
        for (int i = 0; i < 2; i++) { const float b[16] = {i ? 0.0f : 1 / (float)lw, i ? 1 / (float)lh : 0.0f}; full("localBlurPs", {v.local[i]}, b, sizeof b, {v.local[1 - i]}, Format::RG16F, Blend::Off, "light around"); }
    }
    const bool glow = (fd.bloom > 0 || fd.halation > 0 || fd.signature > 0) && !v.glow.empty();
    if (glow) {
        for (size_t i = 0; i < v.glow.size(); i++) {
            Texture* src = i ? v.glow[i - 1] : shown;
            const float k[16] = {1 / (float)src->d.w, 1 / (float)src->d.h, i ? 0.0f : 1.0f, fd.bloomThreshold};
            full("bloomDownPs", {src}, k, sizeof k, {v.glow[i]}, GLOW, Blend::Off, "glow");
        }
        for (size_t i = v.glow.size() - 1; i > 0; i--) {
            const float k[16] = {1 / (float)v.glow[i]->d.w, 1 / (float)v.glow[i]->d.h, 0.85f};
            full("bloomUpPs", {v.glow[i]}, k, sizeof k, {v.glow[i - 1], 0, 0, Load::Keep}, GLOW, Blend::Add, "glow");
        }
    }
    // ---- the glasses of the lens
    const bool glass = fd.flare > 0 || fd.streaks > 0;
    if (glass) {
        const int gw = std::max(8, outW / 4), gh = std::max(8, outH / 4);
        const auto make = [&](Texture*& t, int d) { if (!t) t = dev.texture({std::max(4, gw / d), std::max(4, gh / d), GLOW, 1, 1, SAMPLED | TARGET, false, "lens"}); };
        for (int i = 0; i < 4; i++) make(v.lens[i], i == 1 ? 2 : 1);
        const float k[16] = {1 / (float)outW, 1 / (float)outH, 2.2f};
        full("lensBrightPs", {shown, {}, {}, eye ? eye : dev.white()}, k, sizeof k, {v.lens[0]}, GLOW, Blend::Off, "lens: light");
        if (fd.streaks > 0) for (int i = 0; i < 4; i++) {
            const float s[16] = {1 / (float)gw, std::pow(4.0f, (float)i), 0.962f};
            full("streakPs", {i ? v.lens[i & 1 ? 2 : 3] : v.lens[0]}, s, sizeof s, {v.lens[i & 1 ? 3 : 2]}, GLOW, Blend::Off, "lens: lines");
        }
        const float d[16] = {1 / (float)gw, 1 / (float)gh};
        full("bloomDownPs", {v.lens[0]}, d, sizeof d, {v.lens[1]}, GLOW, Blend::Off, "lens: light");
        const float g[16] = {fd.flare, fd.streaks, (float)outW / (float)outH};
        full("lensGlassPs", {v.lens[1], v.lens[3]}, g, sizeof g, {v.lens[2]}, GLOW, Blend::Off, "lens: ghosts");
    }
    if (selection) {
        PassDesc p;
        p.color = {{v.mask, 0, 0, Load::Clear}};
        p.name = "selection";
        dev.pass(p);
        dev.bind(dev.set(0, none));
        drawBatches(fd, textures, camPlanes, 4, Format::R8, Format::None);
        dev.endPass();
    }
    {
        Texture* look = fd.lookPower > 0 ? texture(fd.look, textures) : nullptr;
        const float k[20] = {glow ? fd.bloom * 0.22f : 0, fd.vignette, (float)fd.tone, smooth ? fd.sharpness : 0, 1.0f, 0.54f, 0.24f, selection ? 1.0f : 0.0f, fd.contrast, fd.saturation, fd.grain, local ? fd.localLight : 0, 1 / (float)outW, 1 / (float)outH, glow ? fd.halation : 0, fd.fringe, look ? fd.lookPower : 0, glass ? 1.0f : 0.0f, glow ? fd.signature : 0};
        full("finalPs", {shown, glow ? v.glow[0] : black, selection ? v.mask : black, eye ? eye : dev.white(), {}, {}, local ? v.local[0] : black, {}, look ? look : black, glass ? v.lens[2] : black}, k, sizeof k, {target}, out, Blend::Off, "final picture");
    }

    if (target == dev.backbuffer() && dev.betweens()) {     // letters and signs come afterwards: they stay where they are when a picture is moved on
        Betweens b;
        b.depth = v.depth; b.motion = v.motion; b.w = W; b.h = H;
        b.jitterX = std::clamp(jx * 0.5f * (float)W, -0.5f, 0.5f); b.jitterY = std::clamp(-jy * 0.5f * (float)H, -0.5f, 0.5f);
        b.seconds = fd.time - v.lastTime; b.nearPlane = NEAR; b.fov = 2 * std::atan(1 / py); b.aspect = (float)outW / (float)outH;
        b.reset = !v.hasLast;
        M4 back{};
        back.m[0] = 1 / px; back.m[5] = 1 / py; back.m[14] = -1; back.m[11] = 1 / NEAR;
        const M4 toLast = fb.prevViewProj * turnedBack(fb.viewProjStill), fromLast = fb.viewProjStill * turnedBack(fb.prevViewProj);
        memcpy(b.viewToClip, project(0, 0).m, 64); memcpy(b.clipToView, back.m, 64); memcpy(b.clipToLast, toLast.m, 64); memcpy(b.lastToClip, fromLast.m, 64);
        const V3 of[4] = {fd.camPos, up, right, ahead};
        float* to[4] = {b.at, b.up, b.right, b.ahead};
        for (int i = 0; i < 4; i++) { to[i][0] = of[i].x; to[i][1] = of[i].y; to[i][2] = of[i].z; }
        dev.between(b);
    }

    // ---- lines of the editor and 2D
    std::vector<float> lv;
    auto add = [&](V3 p, V3 q, Color c) { lv.insert(lv.end(), {p.x, p.y, p.z, c.r, c.g, c.b, c.a, q.x, q.y, q.z, c.r, c.g, c.b, c.a}); };
    float fade = 0;
    if (fd.grid) {
        const float h = std::max(2.0f, std::fabs(fd.camPos.y)), step = h > 60 ? 10.0f : 1.0f, cx = std::round(fd.camPos.x / step) * step, cz = std::round(fd.camPos.z / step) * step;
        const int n = 60;
        fade = std::max(30.0f, h * 4);
        for (int i = -n; i <= n; i++) {
            const float x = cx + (float)i * step, z = cz + (float)i * step;
            const bool mx = std::fmod(std::fabs(x), step * 10) < 0.01f, mz = std::fmod(std::fabs(z), step * 10) < 0.01f;
            add(V3(x, 0.002f, cz - (float)n * step), V3(x, 0.002f, cz + (float)n * step), std::fabs(x) < 0.001f ? Color{0.25f, 0.45f, 1, 0.9f} : Color{1, 1, 1, mx ? 0.2f : 0.07f});
            add(V3(cx - (float)n * step, 0.002f, z), V3(cx + (float)n * step, 0.002f, z), std::fabs(z) < 0.001f ? Color{1, 0.3f, 0.3f, 0.9f} : Color{1, 1, 1, mz ? 0.2f : 0.07f});
        }
    }
    const int gridVerts = (int)lv.size() / 7;
    for (size_t i = 0; i < fd.lines.size(); i++) add(fd.lines[i].first, fd.lines[i].second, i < fd.lineColors.size() ? fd.lineColors[i] : Color{});
    const int allVerts = (int)lv.size() / 7;
    if (allVerts || !fd.tris2d.empty()) {
        PassDesc p;
        p.color = {{target, 0, 0, Load::Keep}};
        p.reads = {v.depth};
        p.name = "2D";
        dev.pass(p);
        dev.bind(dev.set(0, {v.depth}));
        if (allVerts) {
            fill(lines, BufUse::Vertex, lv.data(), lv.size() * 4, 28);
            PipeDesc d;
            d.vs = "lineVs"; d.ps = "linePs"; d.layout = Layout::Line; d.color = {out}; d.blend = Blend::Alpha; d.topology = Topology::Lines;
            float k[8] = {1 / (float)outW, 1 / (float)outH, 0, 0, fade, 1};
            if (gridVerts) { dev.bind(dev.pipeline(d)); dev.vertices(lines.b); dev.constants(1, k, sizeof k); dev.draw(gridVerts); }
            k[5] = 0;                                                                         // colliders and icons are seen through walls
            k[4] = 0;
            if (allVerts > gridVerts) { dev.bind(dev.pipeline(d)); dev.vertices(lines.b); dev.constants(1, k, sizeof k); dev.draw(allVerts - gridVerts, gridVerts); }
        }
        dev.endPass();
    }
    if (!fd.tris2d.empty()) {
        PassDesc p;
        p.color = {{target, 0, 0, Load::Keep}};
        p.name = "2D";
        dev.pass(p);
        draw2d(fd, textures, fd.tris2d, fd.batches2d, out);
        dev.endPass();
    }
    v.last = kept ? kept : result;
    v.lastViewProj = fb.viewProjStill;
    v.lastAt = fd.camPos;
    v.lastAhead = ahead;
    v.lastTime = fd.time;
    v.hasLast = true;
    v.fresh = false;
    (void)right; (void)up;
}

void SceneRenderer::gather(Texture* sum, Texture* from, float weight, bool first) {
    if (!ready) init();
    const float k[16] = {weight};
    inParts = !first && !parts.empty();
    full("gatherFramePs", {from}, k, sizeof k, {sum, 0, 0, first ? Load::Clear : Load::Keep}, sum->d.format, Blend::Add, "film: gather");
    inParts = false;
}

void SceneRenderer::compare(Texture* sum, Texture* half, Texture* to) {
    if (!ready) init();
    const float k[16] = {(float)sum->d.w, (float)sum->d.h};
    full("doubtPs", {sum, half}, k, sizeof k, {to}, to->d.format, Blend::Off, "film: how sure");
}

void SceneRenderer::develop(Texture* sum, Texture* to, float grain, int frame) {
    if (!ready) init();
    const float k[16] = {grain, (float)(frame % 64)};
    full("developPs", {sum}, k, sizeof k, {to}, to->d.format, Blend::Off, "film: develop");
}

}  // namespace vxe
