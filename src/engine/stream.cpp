// Whole countries: a folder of small files that is far larger than the memory. Pictures of the ground in several sizes and the houses that stand on it are read beside the game,
// the nearest first; a large picture is shown until the finer ones over it are on the card, and what the camera has left is given back. The game never waits for a file.
#include "engine.h"
#include "bind.h"
#include "../core/json.h"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <functional>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace vxe {

/*  <folder>/map.json        {"x": west edge, "z": north edge, "width": metres, "height": metres, "tile": metres of the finest picture, "levels": how many sizes, "border": points round every picture}
    <folder>/g0/12_34.jpg    the finest pictures: 12th column from the west, 34th row from the north; g1 has pictures of four times the area, and so on (.png is read too)
    <folder>/h/12_34.vxb     houses on the same tile as g0/12_34: "VXB1", uint32 count, then for each uint8 corners, uint8 kind (0 flat roof, 1 pitched), uint16 decimetres of height, corners × (uint16 x, uint16 z) in decimetres from the corner of the tile */
struct Engine::Stream {
    enum State { ASKED, READING, READ, LIVE, NONE };
    struct Tile : StreamTile {
        std::atomic<int> state{ASKED};
        TextureData picture, night;          // night: the lamps along its streets
        MeshData part[3];                    // walls, roofs, walls of towers
        bool holes = false;                  // parts of the picture show nothing: outside the country
        std::vector<uint8_t> woods;          // of a picture: which of its 16 × 16 parts is wood
        size_t bytes = 0;
        int tex = -1, lamps = -1, mesh[3] = {-1, -1, -1};
        uint64_t seen = 0;
        float shown = 0;                     // how much of it has come into the picture: 0 … 1
        uint64_t drawn = 0;
        float far = 1e9f;                    // how soon it is wanted
        bool turn = false;                   // it gets its place in this frame
    };
    using Key = uint64_t;
    static Key key(int kind, int level, int x, int z) { return (Key)kind << 60 | (Key)level << 56 | (Key)(uint32_t)x << 28 | (Key)(uint32_t)z; }

    std::string folder;
    AssetReader read;
    double x = 0, z = 0, width = 0, height = 0, tile = 2048;
    int levels = 1, blank = -1;
    float points = 1024, y = 0, border = 0, reach = 60000, houses = 6000, detail = 1, wallSize = 12;
    bool woods = false, lamps = false, wait = false, shadow = true;
    Material wallMat, roofMat, towerMat;
    float light = 1;                         // how bright the pictures are shown
    Color tint{1, 1, 1, 1};                  // and in which light: photographs from the air are bluish
    struct Hole { double x, z, half; };
    std::vector<Hole> holes;
    int quad[5] = {-1, -1, -1, -1, -1};

    std::unordered_map<Key, std::shared_ptr<Tile>> tiles;
    uint64_t now = 0;
    V3 wasAt, speed;                         // where the camera was, and how it moves, smoothed: what it will need is read before it is there
    bool moved = false;
    int waiting = 0, live = 0, fresh = 0, coarse = 0;       // coarse: where a larger picture stands in for one that is not there yet, in tiles of the finest
    size_t held = 0;                         // bytes of all that is there
    std::vector<std::pair<float, Key>> wish;
    std::vector<Key> mapAsked;               // what stream_map() showed in this frame

    std::mutex m;
    std::condition_variable wake, done;
    struct Job { float far; Key key; std::shared_ptr<Tile> t; };
    std::vector<Job> jobs;                   // the farthest first: the next one is taken from the end
    std::vector<std::thread> threads;
    bool stop = false;

    ~Stream() { { const std::lock_guard<std::mutex> l(m); stop = true; } wake.notify_all(); for (std::thread& t : threads) t.join(); }
    void start() {
        const unsigned n = std::clamp(std::thread::hardware_concurrency() / 3, 1u, 8u);
        for (unsigned i = 0; i < n; i++) threads.emplace_back([this] {
            for (;;) {
                Job j;
                {
                    std::unique_lock<std::mutex> l(m);
                    wake.wait(l, [&] { return stop || !jobs.empty(); });
                    if (stop) return;
                    j = std::move(jobs.back());
                    jobs.pop_back();
                    j.t->state = READING;
                }
                bool good = false;
                try { good = make(j.key, *j.t); } catch (const std::exception&) {}
                { const std::lock_guard<std::mutex> l(m); j.t->state = good ? READ : NONE; }
                done.notify_all();
            }
        });
    }
    bool make(Key k, Tile& t) const {
        const int kind = (int)(k >> 60), level = (int)(k >> 56) & 15, tx = (int)(k >> 28) & 0xFFFFFFF, tz = (int)k & 0xFFFFFFF;
        const std::string at = std::to_string(tx) + "_" + std::to_string(tz);
        std::vector<uint8_t> file;
        if (kind == 1) return read(folder + "/h/" + at + ".vxb", file) && raise(file, tx, tz, t, level > 0);
        std::string e;
        const std::string name = folder + "/g" + std::to_string(level) + "/" + at;
        if (!read(name + ".jpg", file) && !read(name + ".png", file)) return false;
        if (!assets::decodeImage(file, t.picture, e) || t.picture.w < 8 || t.picture.h < 8 || t.picture.w > 8192 || t.picture.h > 8192) return false;
        t.picture.name = name; t.picture.once = true; t.picture.srgb = true;
        t.bytes = (size_t)t.picture.w * (size_t)t.picture.h * 4 / 3;
        double sum[3] = {};
        const size_t count = (size_t)t.picture.w * (size_t)t.picture.h, step = std::max<size_t>(1, count / 4096);
        size_t n = 0;
        for (size_t i = 0; i < count; i += step, n++) for (size_t c = 0; c < 3; c++) sum[c] += std::pow(t.picture.rgba.data()[i * 4 + c] / 255.0, 2.2);
        for (size_t c = 0; c < 3; c++) t.picture.mean[c] = (float)(sum[c] / (double)n);
        if (blank >= 0) {
            // white and black blocks lie outside of what was photographed: there the ground below is seen
            const int w = t.picture.w, h = t.picture.h;
            uint8_t* p = t.picture.rgba.own().data();
            for (int by = 0; by < h; by += 8) for (int bx = 0; bx < w; bx += 8) {
                bool none = true;
                for (int y = by; y < std::min(h, by + 8) && none; y++) for (int x = bx; x < std::min(w, bx + 8) && none; x++) for (size_t c = 0; c < 3; c++) { const int q = p[((size_t)y * (size_t)w + (size_t)x) * 4 + c]; none &= std::abs(q - blank) < 5 || q < 3; }
                if (!none) continue;
                t.holes = true;
                for (int y = by; y < std::min(h, by + 8); y++) for (int x = bx; x < std::min(w, bx + 8); x++) p[((size_t)y * (size_t)w + (size_t)x) * 4 + 3] = 0;
            }
        }
        if (woods && level <= 2) grow(t);
        if (lamps) shine(t, (uint32_t)tx * 7919u + (uint32_t)tz * 104729u + (uint32_t)level, 1.0f / (1.0f + 0.45f * (float)level));
        return true;
    }
    /** Lamps at night: where the picture is grey and grey around, there are streets and roofs. One lamp in each cell, at its greyest place */
    void shine(Tile& t, uint32_t seed, float strength) const {
        const int n = 256, cell = 6, w = t.picture.w, h = t.picture.h;
        if (w < n || h < n) return;
        const uint8_t* p = t.picture.rgba.data();
        std::vector<uint8_t> grey((size_t)n * n);                                  // 0 not a street, else the better the higher
        std::vector<int> sum((size_t)(n + 1) * (n + 1));
        for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) {
            int c[3] = {}, all = 0;
            for (int j = z * h / n; j < (z + 1) * h / n; j += 2) for (int i = x * w / n; i < (x + 1) * w / n; i += 2, all++) for (size_t k = 0; k < 3; k++) c[k] += p[((size_t)j * (size_t)w + (size_t)i) * 4 + k];
            for (int& q : c) q /= std::max(1, all);
            const int most = std::max({c[0], c[1], c[2]}), least = std::min({c[0], c[1], c[2]}), l = (c[0] + c[1] + c[2]) / 3;
            const bool on = l > 72 && l < 236 && (most - least) * 100 < l * 17;
            grey[(size_t)(z * n + x)] = on ? (uint8_t)(255 - (most - least) * 4) : 0;
            sum[(size_t)((z + 1) * (n + 1) + x + 1)] = on + sum[(size_t)(z * (n + 1) + x + 1)] + sum[(size_t)((z + 1) * (n + 1) + x)] - sum[(size_t)(z * (n + 1) + x)];
        }
        std::vector<uint8_t> out((size_t)n * n * 4, 0);
        for (size_t i = 3; i < out.size(); i += 4) out[i] = 255;
        bool any = false;
        for (int cz = 0; cz + cell <= n; cz += cell) for (int cx = 0; cx + cell <= n; cx += cell) {
            int best = 0, bx = 0, bz = 0;
            const uint32_t r = hash(seed + (uint32_t)cx, (uint32_t)cz);
            for (int z = cz; z < cz + cell; z++) for (int x = cx; x < cx + cell; x++) { const int g = grey[(size_t)(z * n + x)] ? grey[(size_t)(z * n + x)] + (int)(hash((uint32_t)x + seed, (uint32_t)z) & 255) : 0; if (g > best) { best = g; bx = x; bz = z; } }
            if (!best) continue;
            const int x0 = std::max(0, bx - 9), x1 = std::min(n, bx + 10), z0 = std::max(0, bz - 9), z1 = std::min(n, bz + 10);
            const auto s = [&](int x, int z) { return sum[(size_t)(z * (n + 1) + x)]; };
            const int part = (s(x1, z1) - s(x0, z1) - s(x1, z0) + s(x0, z0)) * 100 / ((x1 - x0) * (z1 - z0));
            if (part < 24 + (int)(r & 31)) continue;                              // a lonely road has none
            any = true;
            const float k = strength * (0.04f + (float)((r >> 8 & 63) * (r >> 8 & 63)) / 14000.0f);
            const float* c = (r >> 16 & 7) < 6 ? SODIUM : LED;
            for (int z = -2; z <= 2; z++) for (int x = -2; x <= 2; x++) {
                const int px = bx + x, pz = bz + z;
                if (px < 0 || pz < 0 || px >= n || pz >= n) continue;
                const float f = k * std::exp(-(float)(x * x + z * z) * 1.25f);
                uint8_t* q = &out[((size_t)pz * (size_t)n + (size_t)px) * 4];
                for (size_t i = 0; i < 3; i++) q[i] = (uint8_t)std::min(255.0f, (float)q[i] + 255 * std::pow(f * c[i], 1 / 2.2f));
            }
        }
        if (!any) return;
        t.night.w = t.night.h = n;
        t.night.rgba = std::move(out);
        t.night.name = t.picture.name + "*"; t.night.once = true; t.night.srgb = true;
        t.bytes += (size_t)n * n * 4 * 4 / 3;
    }
    static constexpr float SODIUM[3] = {1.0f, 0.60f, 0.22f}, LED[3] = {0.95f, 0.92f, 0.82f};
    /** Dark and green: woods */
    void grow(Tile& t) const {
        const int n = 16, w = t.picture.w, h = t.picture.h, b = (int)border;
        t.woods.assign((size_t)n * n, 0);
        const uint8_t* p = t.picture.rgba.data();
        for (int cz = 0; cz < n; cz++) for (int cx = 0; cx < n; cx++) {
            int dark = 0, all = 0;
            const int x0 = b + (w - 2 * b) * cx / n, x1 = b + (w - 2 * b) * (cx + 1) / n, y0 = b + (h - 2 * b) * cz / n, y1 = b + (h - 2 * b) * (cz + 1) / n;
            for (int py = y0; py + 3 < y1; py += 4) for (int px = x0; px + 3 < x1; px += 4) {
                int r = 0, g = 0, l = 0;
                for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { const uint8_t* q = p + ((size_t)(py + j) * (size_t)w + (size_t)(px + i)) * 4; r += q[0]; g += q[1]; l += q[0] + q[1] + q[2]; }
                all++;
                dark += l < 56 * 48 && g > r;
            }
            t.woods[(size_t)(cz * n + cx)] = all && dark * 100 > all * 55;
        }
    }
    static uint32_t hash(uint32_t a, uint32_t b) { uint32_t h = a * 374761393u + b * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
    struct P2 { float x, z; };
    /** Triangles of a polygon without holes: ears are cut off */
    static void fillFlat(const std::vector<P2>& p, std::vector<uint32_t>& out) {
        std::vector<int> l(p.size());
        for (size_t i = 0; i < l.size(); i++) l[i] = (int)i;
        const auto turn = [&](int a, int b, int c) { return (p[(size_t)b].x - p[(size_t)a].x) * (p[(size_t)c].z - p[(size_t)a].z) - (p[(size_t)b].z - p[(size_t)a].z) * (p[(size_t)c].x - p[(size_t)a].x); };
        while (l.size() > 3) {
            bool cut = false;
            for (size_t i = 0; i < l.size() && !cut; i++) {
                const int a = l[(i + l.size() - 1) % l.size()], b = l[i], c = l[(i + 1) % l.size()];
                if (turn(a, b, c) <= 0) continue;
                bool in = false;
                for (int q : l) if (q != a && q != b && q != c && turn(a, b, q) >= 0 && turn(b, c, q) >= 0 && turn(c, a, q) >= 0) { in = true; break; }
                if (in) continue;
                out.insert(out.end(), {(uint32_t)a, (uint32_t)b, (uint32_t)c});
                l.erase(l.begin() + (std::ptrdiff_t)i);
                cut = true;
            }
            if (!cut) break;                                                        // it crosses itself: the rest as a fan
        }
        for (size_t i = 1; i + 1 < l.size(); i++) out.insert(out.end(), {(uint32_t)l[0], (uint32_t)l[i], (uint32_t)l[i + 1]});
    }
    /** large: only what is still seen from afar */
    bool raise(const std::vector<uint8_t>& f, int tx, int tz, Tile& t, bool large) const {
        if (f.size() < 8 || memcmp(f.data(), "VXB1", 4)) return false;
        const auto u16 = [&](size_t at) { return (uint32_t)f[at] | (uint32_t)f[at + 1] << 8; };
        const uint32_t count = u16(4) | u16(6) << 16;
        size_t at = 8;
        std::vector<float> v[3];
        std::vector<uint32_t> idx[3];
        const float side = (float)tile;
        const auto put = [&](int k, float px, float py, float pz, V3 n, float u, float w, const float* tint) {
            if (tint) cornerColor(&n.x, tint[0], tint[1], tint[2]);
            v[k].insert(v[k].end(), {px, py, pz, n.x, n.y, n.z, u, w});
            return (uint32_t)(v[k].size() / 8 - 1);
        };
        for (uint32_t i = 0; i < count && at + 4 <= f.size(); i++) {
            const size_t n = f[at];
            const int kind = f[at + 1];
            const float high = std::clamp((float)u16(at + 2) * 0.1f, 2.0f, 400.0f);
            at += 4;
            if (n < 3 || at + n * 4 > f.size()) break;
            std::vector<P2> p;
            P2 mid{0, 0};
            for (size_t c = 0; c < n; c++, at += 4) { const P2 q{(float)u16(at) * 0.1f, (float)u16(at + 2) * 0.1f}; if (p.empty() || std::fabs(q.x - p.back().x) + std::fabs(q.z - p.back().z) > 0.15f) p.push_back(q); }
            if (p.size() > 1 && std::fabs(p[0].x - p.back().x) + std::fabs(p[0].z - p.back().z) < 0.15f) p.pop_back();
            if (p.size() < 3) continue;
            for (const P2& q : p) { mid.x += q.x / (float)p.size(); mid.z += q.z / (float)p.size(); }
            if (inHole(x + (tx * tile) + (double)mid.x, z + (tz * tile) + (double)mid.z)) continue;
            float area = 0;
            for (size_t c = 0; c < p.size(); c++) { const P2 &a = p[c], &b = p[(c + 1) % p.size()]; area += a.x * b.z - b.x * a.z; }
            if (area < 0) std::reverse(p.begin(), p.end());
            if (large && high < 14 && std::fabs(area) < (high < 9 ? 1300.0f : 700.0f)) continue;                        // twice its square metres
            const uint32_t h = hash((uint32_t)(mid.x * 10) + (uint32_t)tx * 7919u, (uint32_t)(mid.z * 10) + (uint32_t)tz * 104729u);
            // plaster in quiet colours, some brick
            static const float PLASTER[8][3] = {{.90f, .87f, .80f}, {.84f, .82f, .78f}, {.92f, .84f, .66f}, {.86f, .76f, .66f}, {.78f, .80f, .80f}, {.93f, .91f, .88f}, {.72f, .52f, .42f}, {.80f, .84f, .76f}};
            const float* tint = PLASTER[h & 7];
            const bool pitched = kind == 1 && p.size() == 4;
            const int skin = high >= 42 && towerMat.texAlbedo >= 0 ? 2 : 0;
            static const float GLASS[3] = {1, 1, 1};
            if (skin) tint = GLASS;
            const float ab = std::hypot(p[1].x - p[0].x, p[1].z - p[0].z), bc = std::hypot(p[2].x - p[1].x, p[2].z - p[1].z);
            const float rise = pitched ? std::min(std::min(ab, bc) * 0.38f, high * 0.45f) : 0, eaves = high - rise;
            float along = (float)(h >> 8 & 15) * 3.0f;
            for (size_t c = 0; c < p.size(); c++) {
                const P2 &a = p[c], &b = p[(c + 1) % p.size()];
                const float l = std::hypot(b.x - a.x, b.z - a.z);
                const V3 out((b.z - a.z) / l, 0, -(b.x - a.x) / l);
                const float u0 = along / wallSize, u1 = (along + l) / wallSize, top = eaves / wallSize;
                const uint32_t q = put(skin, a.x, 0, a.z, out, u0, 0, tint);
                put(skin, b.x, 0, b.z, out, u1, 0, tint); put(skin, b.x, eaves, b.z, out, u1, -top, tint); put(skin, a.x, eaves, a.z, out, u0, -top, tint);
                idx[skin].insert(idx[skin].end(), {q, q + 2, q + 1, q, q + 3, q + 2});
                along += l;
            }
            const auto roof = [&](float px, float py, float pz, V3 nn) { return put(1, px, py, pz, nn, px / side, pz / side, nullptr); };
            if (pitched) {
                // the ridge runs along the longer side
                const size_t s = ab >= bc ? 0 : 1;
                const P2 a = p[s], b = p[(s + 1) % 4], c = p[(s + 2) % 4], d = p[(s + 3) % 4], r0{(a.x + d.x) / 2, (a.z + d.z) / 2}, r1{(b.x + c.x) / 2, (b.z + c.z) / 2};
                const auto plane = [&](P2 e, P2 g, P2 g1, P2 e1) {
                    const V3 nn = [&] { V3 o = V3(e1.x - e.x, 0, e1.z - e.z).cross(V3(g.x - e.x, rise, g.z - e.z)).norm(); return o.y < 0 ? o * -1.0f : o; }();
                    const uint32_t q = roof(e.x, eaves, e.z, nn);
                    roof(e1.x, eaves, e1.z, nn); roof(g1.x, high, g1.z, nn); roof(g.x, high, g.z, nn);
                    const bool other = V3(e1.x - e.x, 0, e1.z - e.z).cross(V3(g1.x - e.x, rise, g1.z - e.z)).dot(nn) < 0;        // its front is above
                    if (other) idx[1].insert(idx[1].end(), {q, q + 2, q + 1, q, q + 3, q + 2}); else idx[1].insert(idx[1].end(), {q, q + 1, q + 2, q, q + 2, q + 3});
                };
                plane(a, r0, r1, b); plane(c, r1, r0, d);
                const auto gable = [&](P2 e, P2 g, P2 top) {
                    const float l = std::max(0.1f, std::hypot(g.x - e.x, g.z - e.z));
                    const V3 out((g.z - e.z) / l, 0, -(g.x - e.x) / l);
                    const uint32_t q = put(0, e.x, eaves, e.z, out, 0.02f, 0.02f, tint);
                    put(0, g.x, eaves, g.z, out, 0.03f, 0.02f, tint); put(0, top.x, high, top.z, out, 0.025f, 0.03f, tint);
                    idx[0].insert(idx[0].end(), {q, q + 2, q + 1});
                };
                gable(b, c, r1); gable(d, a, r0);
            } else {
                std::vector<uint32_t> tri;
                fillFlat(p, tri);
                const uint32_t q = (uint32_t)(v[1].size() / 8);
                for (const P2& c : p) roof(c.x, high, c.z, V3(0, 1, 0));
                for (size_t c = 0; c + 2 < tri.size(); c += 3) idx[1].insert(idx[1].end(), {q + tri[c], q + tri[c + 2], q + tri[c + 1]});
            }
        }
        if (idx[0].empty() && idx[2].empty()) return false;
        for (int k = 0; k < 3; k++) { t.bytes += v[k].size() * 4 + idx[k].size() * 4; t.part[k].verts = std::move(v[k]); t.part[k].idx = std::move(idx[k]); t.part[k].plain = true; t.part[k].bmin = V3(0, 0, 0); t.part[k].bmax = V3(side, 400, side); }
        return true;
    }
    bool inHole(double px, double pz) const { for (const Hole& h : holes) if (std::fabs(px - h.x) < h.half && std::fabs(pz - h.z) < h.half) return true; return false; }
    Tile* want(Key k, float far) {
        auto& t = tiles[k];
        if (!t) t = std::make_shared<Tile>();
        t->far = t->seen == now ? std::min(t->far, far) : far;
        t->seen = now;
        if (t->state == ASKED) wish.push_back({far, k});
        return t.get();
    }
    Tile* known(Key k) { const auto it = tiles.find(k); return it == tiles.end() ? nullptr : it->second.get(); }
};

/** What a picture of the ground says about a place: 1 wood, 0 none, -1 nothing is known. */
int Engine::streamWood(double x, double z) const {
    if (!world_ || !world_->woods) return -1;
    Stream& s = *world_;
    const double dx = x - s.x, dz = z - s.z;
    if (dx < 0 || dz < 0 || dx >= s.width || dz >= s.height || s.inHole(x, z)) return -1;
    for (int l = 0; l < std::min(3, s.levels); l++) {
        const double size = s.tile * (1 << l);
        const int tx = (int)(dx / size), tz = (int)(dz / size);
        const Stream::Tile* t = s.known(Stream::key(0, l, tx, tz));
        if (!t || (t->state != Stream::LIVE && t->state != Stream::READ) || t->woods.empty()) continue;
        return t->woods[(size_t)std::min(15, (int)((dz / size - tz) * 16)) * 16 + (size_t)std::min(15, (int)((dx / size - tx) * 16))];
    }
    return -1;
}

float Engine::streamHeight() const { return world_ ? world_->y : 0; }

void Engine::defineStream() {
    downloadApi(vmp.get());
    // stream_world(folder, y=0, reach=60000, detail=1, houses=6000, walls=None, windows=None, towers=None, tower_windows=None, wall_size=12, light=1, color=None, lamps=False, woods=False, keep_out=[], shadow=True, wait=False) -> bool; stream_world(None) ends it
    vmp->defineNative("stream_world", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value where = argOrKw(argc, a, 0, k, "folder");
        if (world_) { for (auto& [key, t] : world_->tiles) giveBack(*t); world_.reset(); }
        if (where.isNil()) return Value::boolean(false);
        auto s = std::make_shared<Stream>();
        s->folder = vm.toStr(where);
        s->read = files();
        std::vector<uint8_t> file;
        if (!assets::safeName(s->folder + "/map.json") || !s->read || !s->read(s->folder + "/map.json", file)) return Value::boolean(false);        // the game goes on without it
        try {
            const Json j = Json::parse(std::string(file.begin(), file.end()));
            s->x = finite(j["x"].num(0)); s->z = finite(j["z"].num(0));
            s->tile = std::clamp(finite(j["tile"].num(2048)), 16.0, 6500.0);
            s->width = std::clamp(finite(j["width"].num(0)), s->tile, 4e7); s->height = std::clamp(finite(j["height"].num(0)), s->tile, 4e7);
            s->blank = (int)std::clamp(finite(j["blank"].num(-1)), -1.0, 255.0);
            s->levels = (int)std::clamp(finite(j["levels"].num(1)), 1.0, 12.0);
            s->border = (float)std::clamp(finite(j["border"].num(0)), 0.0, 256.0);
            s->points = (float)std::clamp(finite(j["points"].num(1024)), 16.0, 8192.0);
        } catch (const std::exception&) { vm.fail("ValueError", "stream_world(): " + s->folder + "/map.json cannot be read"); }
        const auto number = [&](const char* n, double d, double lo, double hi) { return (float)std::clamp(finite(num(vm, 0, a, 0, k, n, d)), lo, hi); };
        const auto yes = [&](const char* n, bool d) { const Value v = kw(k, n); return v.isNil() ? d : vm.truthy(v); };
        s->y = number("y", 0, -1e5, 1e5);
        s->reach = number("reach", 60000, 100, 1e6);
        s->detail = number("detail", 1, 0.1, 4);
        s->houses = number("houses", 6000, 0, 30000);
        s->wallSize = number("wall_size", 12, 0.5, 200);
        s->woods = yes("woods", false); s->lamps = yes("lamps", false); s->shadow = yes("shadow", true); s->wait = yes("wait", false);
        const auto picture = [&](const char* n, bool srgb = true) { const Value v = kw(k, n); if (v.isNil()) return -1; const int t = textureIndex(vm.toStr(v), srgb); if (t < 0) vm.fail("FileNotFoundError", "stream_world(): there is no picture " + vm.toStr(v)); return t; };
        s->wallMat.rough = 0.85f; s->wallMat.texAlbedo = picture("walls"); s->wallMat.texEmissive = picture("windows");
        if (s->wallMat.texEmissive >= 0) s->wallMat.emissive = Color{1, 1, 1, 1};
        s->towerMat.rough = 0.22f; s->towerMat.metal = 0.35f; s->towerMat.texAlbedo = picture("towers"); s->towerMat.texEmissive = picture("tower_windows");
        if (s->towerMat.texEmissive >= 0) s->towerMat.emissive = Color{1, 1, 1, 1};
        s->light = number("light", 1, 0.05, 4);
        if (const Value v = kw(k, "color"); !v.isNil()) s->tint = parseColor(vm, v);
        s->roofMat.rough = 0.9f; s->roofMat.base = Color{0.42f, 0.36f, 0.33f, 1};
        if (const Value v = kw(k, "keep_out"); v.isObj() && v.o()->type == vx::OT::List) for (const Value& h : ((vx::ObjList*)v.o())->v) {
            if (!h.isObj() || h.o()->type != vx::OT::List || ((vx::ObjList*)h.o())->v.size() != 3) vm.fail("ValueError", "stream_world(): keep_out is a list of [x, z, half of its side]");
            const auto& q = ((vx::ObjList*)h.o())->v;
            s->holes.push_back({finite(vm.numArg(q[0], "keep_out")), finite(vm.numArg(q[1], "keep_out")), finite(vm.numArg(q[2], "keep_out"))});
        }
        // one square of a metre, and its four quarters; the pictures have a border, so that no seam is seen
        const float b = s->border / s->points;
        for (int i = 0; i < 5; i++) {
            if (streamQuads.size() < 5) { streamQuads.push_back((int)meshList.size()); meshList.emplace_back(); }
            const float x0 = i == 0 ? 0.0f : (float)((i - 1) & 1) * 0.5f, z0 = i == 0 ? 0.0f : (float)((i - 1) >> 1) * 0.5f, w = i == 0 ? 1.0f : 0.5f;
            MeshData m;
            std::vector<float> v;
            for (int c = 0; c < 4; c++) { const float px = x0 + (c & 1 ? w : 0), pz = z0 + (c & 2 ? w : 0); v.insert(v.end(), {px, 0, pz, 0, 1, 0, b + px * (1 - 2 * b), b + pz * (1 - 2 * b)}); }
            m.verts = std::move(v); m.idx = std::vector<uint32_t>{0, 2, 1, 1, 2, 3}; m.plain = true; m.bmin = V3(0, 0, 0); m.bmax = V3(1, 0.01f, 1);
            meshList[(size_t)streamQuads[(size_t)i]] = std::move(m);
            s->quad[i] = streamQuads[(size_t)i];
        }
        s->start();
        world_ = std::move(s);
        return Value::boolean(true);
    });
    // stream_map(x, y, w, h, at_x, at_z, metres) -> bool: the pictures of the ground as a map, north above; at_x, at_z: what lies in the middle, metres: how wide it is
    vmp->defineNative("stream_map", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        if (!world_) return Value::boolean(false);
        Stream& s = *world_;
        const auto n = [&](int i, const char* name, double d) { return finite(num(vm, argc, a, i, k, name, d)); };
        const double x = n(0, "x", 0), y = n(1, "y", 0), w = n(2, "w", 100), h = n(3, "h", 100), metres = std::clamp(n(6, "metres", 20000), 50.0, 4e7);
        if (w < 1 || h < 1) return Value::boolean(false);
        const double scale = w / metres, x0 = n(4, "at_x", 0) - s.x - metres / 2, z0 = n(5, "at_z", 0) - s.z - h / scale / 2, x1 = x0 + metres, z1 = z0 + h / scale;
        const uint32_t white = packColor(Color{std::min(s.light * s.tint.r, 1.0f), std::min(s.light * s.tint.g, 1.0f), std::min(s.light * s.tint.b, 1.0f), 1});
        const double dots = metres / w * (double)fd.virtW / std::max(1, fd.width);                       // metres of one point of the screen
        int level = 0;
        while (level < s.levels - 1 && s.tile * (double)(1 << level) / (double)s.points < dots * 0.75) level++;
        const float b = s.border / s.points;
        const auto draw = [&](int l, int tx, int tz, bool ask) {
            const double size = s.tile * (double)(1 << l);
            if (ask) s.mapAsked.push_back(Stream::key(0, l, tx, tz));
            const Stream::Tile* t = ask ? s.want(Stream::key(0, l, tx, tz), 0.5f) : s.known(Stream::key(0, l, tx, tz));
            if (!t || t->state != Stream::LIVE || t->tex < 0) return false;
            if (!texList[(size_t)t->tex].there) { mapWanted.push_back(t->tex); return false; }
            const double ax = std::max(x0, tx * size), az = std::max(z0, tz * size), bx = std::min(x1, (tx + 1) * size), bz = std::min(z1, (tz + 1) * size);
            if (bx <= ax || bz <= az) return true;
            const auto uv = [&](double v, int i) { return b + (float)(v / size - i) * (1 - 2 * b); };
            sprite(t->tex, (float)(x + (ax - x0) * scale), (float)(y + (az - z0) * scale), (float)((bx - ax) * scale) + 0.02f, (float)((bz - az) * scale) + 0.02f, 0, white, uv(ax, tx), uv(az, tz), uv(bx, tx), uv(bz, tz));
            return true;
        };
        const auto each = [&](int l, bool ask) {
            const double size = s.tile * (double)(1 << l);
            bool all = true;
            const int ax = std::max(0, (int)std::floor(x0 / size)), az = std::max(0, (int)std::floor(z0 / size)), bx = (int)std::floor(std::min(x1, s.width - 1) / size), bz = (int)std::floor(std::min(z1, s.height - 1) / size);
            if ((double)(bx - ax + 1) * (double)(bz - az + 1) > 400) return false;
            for (int tz = az; tz <= bz; tz++) for (int tx = ax; tx <= bx; tx++) all &= draw(l, tx, tz, ask);
            return all;
        };
        // the coarse ones first, the finer ones over them
        for (int l = s.levels - 1; l > level; l--) each(l, l == s.levels - 1 || l == level + 1 || l == level + 2);
        each(level, true);
        return Value::boolean(true);
    });
    // stream_state() → {"ready": tiles that are there, "waiting": tiles that are still read, "memory": megabytes, "coarse": places that show a coarser picture for now}
    vmp->defineNative("stream_state", [this](VM& vm, int, Value*, const KwArgs*) {
        vx::ObjDict* d = vm.alloc<vx::ObjDict>();
        const Value v = Value::obj(d);
        const VM::RootScope keep(vm);
        vm.roots.push_back(v);
        double bytes = 0;
        if (world_) for (auto& [k, t] : world_->tiles) if (t->state == Stream::LIVE) bytes += (double)t->bytes;
        const auto set = [&](const char* n, double x) { const Value key = Value::obj(vm.str(n)); vm.roots.push_back(key); d->set(key, Value::num(x)); };
        set("ready", world_ ? world_->live : 0); set("waiting", world_ ? world_->waiting : 0); set("memory", bytes / 1048576); set("coarse", world_ ? world_->coarse : 0);
        return v;
    });
}

/** The places among pictures and meshes are used again. */
void Engine::giveBack(StreamTile& any) {
    Stream::Tile& t = static_cast<Stream::Tile&>(any);
    if (t.tex >= 0) { texList[(size_t)t.tex] = TextureData(); streamTex.push_back(t.tex); t.tex = -1; }
    if (t.lamps >= 0) { texList[(size_t)t.lamps] = TextureData(); streamTex.push_back(t.lamps); t.lamps = -1; }
    for (int& m : t.mesh) if (m >= 0) { meshList[(size_t)m] = MeshData(); streamMesh.push_back(m); m = -1; }
}

void Engine::buildStream() {
    if (!world_) return;
    Stream& s = *world_;
    s.now++;
    s.coarse = 0;
    s.wish.clear();
    if (s.now % 90 == 0 && s.fresh != cameIn()) {                       // files came in while the game runs: what was missing may be there
        s.fresh = cameIn();
        for (auto& [k, t] : s.tiles) if (t->state == Stream::NONE) t->state = Stream::ASKED;
    }
    for (int t : mapWanted) if (t < (int)texList.size() && texList[(size_t)t].once) fd.wanted.push_back(t);
    mapWanted.clear();
    for (const Stream::Key k : s.mapAsked) if (const auto it = s.tiles.find(k); it != s.tiles.end() && it->second->state == Stream::ASKED) s.wish.push_back({0.5f, k});
    s.mapAsked.clear();
    const double cx = (double)camPos.x + fd.origin[0] - s.x, cz = (double)camPos.z + fd.origin[1] - s.z;
    const float above = std::fabs(camPos.y - s.y);
    // from here one point of the finest picture is as large as one of the screen
    const float sharp = (float)std::max(1, fd.height) / (2 * std::tan(fov * 0.5f * 0.0174533f)) * s.detail / s.points;
    const auto place = [&](double x, double z) { return V3((float)(x + s.x - fd.origin[0]), s.y, (float)(z + s.z - fd.origin[1])); };
    const auto farTo = [&](double x, double z, double size) {
        const double dx = std::max({x - cx, cx - x - size, 0.0}), dz = std::max({z - cz, cz - z - size, 0.0});
        return (float)std::sqrt(dx * dx + dz * dz + (double)above * (double)above);
    };
    // ---- where the camera will be in some seconds: as far ahead as reading takes, no farther than what is seen
    {
        const V3 at((float)(cx + s.x), camPos.y, (float)(cz + s.z));
        if (s.moved && dt > 1e-4f) {
            const V3 v = (at - s.wasAt) * (1 / dt);
            if (v.len() > 4000) s.speed = V3(); else s.speed = s.speed + (v - s.speed) * std::min(1.0f, dt * 4);      // faster is no flight, that is another place
        }
        s.wasAt = at; s.moved = true;
    }
    V3 way(s.speed.x * 4, 0, s.speed.z * 4);
    if (const float l = way.len(); l > s.reach * 0.3f) way = way * (s.reach * 0.3f / l);
    const V3 look = (camTarget - camPos).norm();
    const auto soonTo = [&](double x, double z, double size) {
        const double px = cx + way.x, pz = cz + way.z, dx = std::max({x - px, px - x - size, 0.0}), dz = std::max({z - pz, pz - z - size, 0.0});
        return (float)std::sqrt(dx * dx + dz * dz + (double)above * (double)above);
    };
    // what is asked for first: the near, and what is behind the camera last
    const auto turn = [&](double x, double z, double size, float far) {
        const double mx = x + size / 2 - cx, mz = z + size / 2 - cz, l = std::sqrt(mx * mx + mz * mz);
        const float side = l > size ? (float)((mx * look.x + mz * look.z) / l) : 1;
        return far * (side < 0.2f ? 1.0f + (0.2f - side) * 0.6f : 1.0f);
    };
    const auto ready = [&](const Stream::Tile* t) { return t && t->state == Stream::LIVE && t->tex >= 0 && texList[(size_t)t->tex].there; };
    int live = 0;
    const float step = std::clamp(dt, 0.0f, 0.1f) / 0.8f;
    const auto show = [&](const Stream::Tile& t, int quarter, double x, double z, double size, uint64_t id, float shown = 1) {
        Item3D it{s.quad[quarter], M4::translate(place(x, z)) * M4::scale(V3((float)size, 1, (float)size)), Color{s.light * s.tint.r, s.light * s.tint.g, s.light * s.tint.b, 1}};
        it.mat.base = it.color; it.mat.texAlbedo = t.tex; it.mat.rough = 0.95f; it.mat.ground = (float)(size / (double)s.points);
        if (it.mat.ground < 9) it.mat.texMR = fd.groundTex;                              // what it is made of, seen from near: ground_look()
        if (t.holes) it.mat.alpha = 1;
        if (coverGlow > 0.01f && t.lamps >= 0 && texList[(size_t)t.lamps].there) { it.mat.texEmissive = t.lamps; it.mat.emissive = Color{coverGlow, coverGlow, coverGlow, 1}; }
        it.castShadow = false;
        it.shown = shown;
        it.id = 3ull << 61 | id;
        fd.items.push_back(it);
    };
    // from the large pictures to the fine ones; a quarter whose finer picture is not there yet shows the coarse one. up: what is drawn if this tile has nothing
    struct Up { const Stream::Tile* t; int quarter; double x, z, size; uint64_t id; };
    const std::function<void(int, int, int, Up)> visit = [&](int level, int tx, int tz, Up up) {
        const double size = s.tile * (double)(1 << level), x = tx * size, z = tz * size;
        if (x >= s.width || z >= s.height) return;
        const float far = farTo(x, z, size);
        if (far > s.reach) return;
        const Stream::Key k = Stream::key(0, level, tx, tz);
        Stream::Tile* t = s.want(k, turn(x, z, size, far) / (float)size);
        const float full = (float)size * sharp;
        const bool here = ready(t), finer = level > 0 && far < full && (here || t->state == Stream::NONE);
        if (t->tex >= 0 && !here) fd.wanted.push_back(t->tex);
        const uint64_t id = (uint64_t)level << 56 | (uint64_t)(uint32_t)tx << 30 | (uint64_t)(uint32_t)tz << 3;
        // what lies under a finer picture, a little deeper than that one
        const auto under = [&] { if (!up.t) return; show(*up.t, up.quarter, up.x, up.z, up.size, up.id); fd.items.back().model.m[13] -= 0.3f * (float)(level + 1) + far * 0.00003f; };
        if (finer) {
            for (int q = 0; q < 4; q++) visit(level - 1, tx * 2 + (q & 1), tz * 2 + (q >> 1), here ? Up{t, q + 1, x, z, size, id | (uint64_t)(q + 1)} : Up{});
            // without a picture of its own the coarser one lies under all of it
            if (!here) under();
            return;
        }
        if (level > 0 && (far < full * 1.5f || soonTo(x, z, size) < full) && here) for (int q = 0; q < 4; q++) {           // soon the finer ones: they are read before they are needed
            const double cx_ = (tx * 2 + (q & 1)) * size / 2, cz_ = (tz * 2 + (q >> 1)) * size / 2;
            if (cx_ >= s.width || cz_ >= s.height) continue;
            const Stream::Tile* c = s.want(Stream::key(0, level - 1, tx * 2 + (q & 1), tz * 2 + (q >> 1)), turn(cx_, cz_, size / 2, farTo(cx_, cz_, size / 2)) / (float)size * 2 + 1);
            if (c->tex >= 0 && !ready(c)) fd.wanted.push_back(c->tex);
        }
        if (here) {
            // it comes into the picture softly over the one that was there
            if (t->drawn + 1 < s.now) t->shown = up.t && !s.wait ? 0.0f : 1.0f;
            t->drawn = s.now;
            t->shown = std::min(1.0f, t->shown + step);
            if (t->shown < 1) under();
            show(*t, 0, x, z, size, id, t->shown);
        } else if (up.t) { if (t->state != Stream::NONE) s.coarse += 1 << level * 2; show(*up.t, up.quarter, up.x, up.z, up.size, up.id); }
    };
    const int top = s.levels - 1;
    const double size = s.tile * (double)(1 << top);
    const auto cell = [&](double v, double most) { return (int)std::clamp(std::floor(v / size), 0.0, std::max(0.0, std::ceil(most / size) - 1)); };
    for (int tz = cell(cz - (double)s.reach, s.height); tz <= cell(cz + (double)s.reach, s.height); tz++) for (int tx = cell(cx - (double)s.reach, s.width); tx <= cell(cx + (double)s.reach, s.width); tx++) visit(top, tx, tz, Up{});
    // the houses
    if (s.houses > 0) {
        const int r = (int)std::ceil((double)s.houses / s.tile), hx = (int)std::floor(cx / s.tile), hz = (int)std::floor(cz / s.tile);
        for (int tz = std::max(0, hz - r); tz <= hz + r && tz * s.tile < s.height; tz++) for (int tx = std::max(0, hx - r); tx <= hx + r && tx * s.tile < s.width; tx++) {
            const float far = farTo(tx * s.tile, tz * s.tile, s.tile), end = far + (float)s.tile * 1.45f;
            if (far > s.houses * 1.2f) continue;
            // all houses near the camera, the large ones farther away: there a village is a part of the picture of the ground
            const float meet = std::max(1500.0f, s.houses * 0.3f);
            Stream::Tile* all = far < meet * 1.2f ? s.want(Stream::key(1, 0, tx, tz), turn(tx * s.tile, tz * s.tile, s.tile, far) / (float)s.tile * 0.8f) : nullptr;
            Stream::Tile* large = end > meet * 0.86f || (all && all->shown < 1) ? s.want(Stream::key(1, 1, tx, tz), turn(tx * s.tile, tz * s.tile, s.tile, far) / (float)s.tile * 0.8f + 0.2f) : nullptr;
            const Stream::Tile* ground = s.known(Stream::key(0, 0, tx, tz));
            const bool there = all && all->state == Stream::LIVE && far < meet;
            for (Stream::Tile* t : {all, large}) {
                if (!t || t->state != Stream::LIVE || far > s.houses || (t == all && !there)) continue;
                if (t->drawn + 1 < s.now) t->shown = s.wait ? 1.0f : 0.0f;
                t->drawn = s.now;
                t->shown = std::min(1.0f, t->shown + step);
                if (t == large && there && all->shown >= 1 && end < meet * 0.86f) continue;
                for (int i = 0; i < 3; i++) {
                    if (t->mesh[i] < 0) continue;
                    const float up = t->shown * t->shown * (3 - 2 * t->shown);                    // they rise out of the ground
                    Item3D it{t->mesh[i], M4::translate(place(tx * s.tile, tz * s.tile)) * M4::scale(V3(1, std::max(0.01f, up), 1)), Color{1, 1, 1, 1}};
                    it.mat = i == 1 ? s.roofMat : i ? s.towerMat : s.wallMat;
                    if (i == 1 && ready(ground)) {                                            // a roof looks as the picture shows it from above
                        it.mat = Material(); it.mat.rough = 0.88f; it.mat.texAlbedo = ground->tex; it.mat.base = Color{s.light * s.tint.r, s.light * s.tint.g, s.light * s.tint.b, 1};
                    }
                    it.color = it.mat.base;
                    it.mat.emissive.r *= coverGlow; it.mat.emissive.g *= coverGlow; it.mat.emissive.b *= coverGlow;
                    it.castShadow = s.shadow && far < 1500 && t == all;
                    it.rays = far < 1200 && t == all;
                    if (t == all) { if (end > meet * 0.86f) it.to = meet; }
                    else {
                        if (there && all->shown >= 1 && far < meet) it.from = meet;
                        if (end > s.houses * 0.86f) it.to = s.houses;
                    }
                    it.id = 7ull << 60 | (uint64_t)(t == large) << 58 | (uint64_t)(uint32_t)tx << 30 | (uint64_t)(uint32_t)tz << 2 | (uint64_t)i;
                    fd.items.push_back(it);
                }
            }
        }
    }
    std::sort(s.wish.begin(), s.wish.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    {
        std::unique_lock<std::mutex> l(s.m);
        s.jobs.clear();
        for (const auto& [far, k] : s.wish) if (s.tiles[k]->state == Stream::ASKED) s.jobs.push_back({far, k, s.tiles[k]});
        if (!s.jobs.empty()) s.wake.notify_all();
        if (s.wait) s.done.wait_for(l, std::chrono::seconds(20), [&] { return s.jobs.empty() && std::none_of(s.tiles.begin(), s.tiles.end(), [](const auto& t) { return t.second->state == Stream::READING; }); });
    }
    const size_t bytes_ = s.held;
    size_t bytes = 0;
    // what was read since the last frame gets its place: a few at a time, meshes go to the card at once
    s.waiting = 0;
    {
        // the nearest first. After a jump to another place more at once: nobody sees a stutter in a picture that is new
        std::vector<Stream::Tile*> pictures, meshes;
        for (auto& [k, t] : s.tiles) if (t->state == Stream::READ) (t->picture.w > 0 ? pictures : meshes).push_back(t.get());
        const auto first = [&](std::vector<Stream::Tile*>& l, size_t most) { most = s.wait ? l.size() : std::min(most, l.size()); std::partial_sort(l.begin(), l.begin() + (long)most, l.end(), [](const Stream::Tile* a, const Stream::Tile* b) { return a->far < b->far; }); for (size_t i = 0; i < most; i++) l[i]->turn = true; };
        first(pictures, s.coarse > 60 ? 6 : 3); first(meshes, 1);
    }
    for (auto it = s.tiles.begin(); it != s.tiles.end();) {
        Stream::Tile& t = *it->second;
        const int state = t.state;
        if (state == Stream::READ && std::exchange(t.turn, false)) {
            if (t.picture.w > 0) {
                if (streamTex.empty()) { streamTex.push_back((int)texList.size()); texList.emplace_back(); }
                t.tex = streamTex.back(); streamTex.pop_back();
                texList[(size_t)t.tex] = std::move(t.picture);
                fd.wanted.push_back(t.tex);
            }
            if (t.night.w > 0) {
                if (streamTex.empty()) { streamTex.push_back((int)texList.size()); texList.emplace_back(); }
                t.lamps = streamTex.back(); streamTex.pop_back();
                texList[(size_t)t.lamps] = std::move(t.night);
                fd.wanted.push_back(t.lamps);
            }
            for (int i = 0; i < 3; i++) if (!t.part[i].idx.empty()) {
                if (streamMesh.empty()) { streamMesh.push_back((int)meshList.size()); meshList.emplace_back(); }
                t.mesh[i] = streamMesh.back(); streamMesh.pop_back();
                meshList[(size_t)t.mesh[i]] = std::move(t.part[i]);
            }
            t.state = Stream::LIVE;
        }
        if (state == Stream::LIVE && t.tex >= 0 && texList[(size_t)t.tex].lost) { giveBack(t); t.state = Stream::ASKED; }      // the card had to forget it
        if (t.state == Stream::LIVE) live++, bytes += t.bytes; else if (t.state != Stream::NONE && t.seen == s.now) s.waiting++;
        // nobody looked at it for some seconds: given back; that a file is missing is remembered longer
        if (t.state != Stream::READING && s.now - t.seen > (t.state == Stream::NONE ? 3000u : bytes_ > (900u << 20) ? 200u : 1800u)) { giveBack(t); it = s.tiles.erase(it); } else ++it;
    }
    s.live = live;
    s.held = bytes;
}

}  // namespace vxe
