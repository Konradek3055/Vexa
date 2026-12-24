// Is a thing that Hidden calls hidden really hidden? Random rooms full of boxes, and for every hidden box rays from the camera to its surface: each has to meet a wall before.
//   g++ -std=c++20 -O2 -Isrc tests/engine/hidden.cpp src/render/hidden.cpp -o hidden && ./hidden
#include <cstdio>
#include <random>

#include "render/hidden.h"

using namespace vxe;

int main() {
    std::vector<float> verts;
    std::vector<uint32_t> idx;
    for (int f = 0; f < 6; f++) {                                       // a cube, its faces going round against the clock seen from outside
        const int a = f / 2, b = (a + 1) % 3, c = (a + 2) % 3;
        const float s = f & 1 ? 0.5f : -0.5f;
        const uint32_t n = (uint32_t)verts.size() / 8;
        for (int k = 0; k < 4; k++) { float p[8] = {}; p[a] = s; p[b] = (k == 1 || k == 2 ? 0.5f : -0.5f) * (f & 1 ? 1.0f : -1.0f); p[c] = k >= 2 ? 0.5f : -0.5f; verts.insert(verts.end(), p, p + 8); }
        for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) idx.push_back(n + k);
    }
    std::mt19937 r(7);
    const auto rnd = [&](float a, float b) { return a + (b - a) * (float)(r() >> 8) / 16777216.0f; };
    struct Box { V3 at, size; };
    const auto model = [](const Box& b) { M4 m = M4::identity(); m.m[0] = b.size.x; m.m[5] = b.size.y; m.m[10] = b.size.z; m.m[12] = b.at.x; m.m[13] = b.at.y; m.m[14] = b.at.z; return m; };
    const auto meets = [](const Box& b, V3 from, V3 way, float& t) {                 // where a ray goes into it
        float lo = 0, hi = 1e30f;
        const float f[3] = {from.x - b.at.x, from.y - b.at.y, from.z - b.at.z}, w[3] = {way.x, way.y, way.z}, s[3] = {b.size.x / 2, b.size.y / 2, b.size.z / 2};
        for (int k = 0; k < 3; k++) {
            if (std::fabs(w[k]) < 1e-9f) { if (std::fabs(f[k]) > s[k]) return false; continue; }
            const float p = (-s[k] - f[k]) / w[k], q = (s[k] - f[k]) / w[k];
            lo = std::max(lo, std::min(p, q)); hi = std::min(hi, std::max(p, q));
        }
        t = lo;
        return lo <= hi && lo > 0;
    };
    long hiddenOnes = 0, reallyHidden = 0, wrong = 0, rays = 0, inside = 0;
    Hidden h;
    for (int scene = 0; scene < 400; scene++) {
        std::vector<Box> walls, things;
        const int count = 1 + (int)(r() % 40);
        for (int i = 0; i < count; i++) walls.push_back({V3(rnd(-30, 30), rnd(-4, 8), rnd(-30, 30)), V3(rnd(0.05f, 25), rnd(0.1f, 20), rnd(0.05f, 12))});
        for (int i = 0; i < 120; i++) things.push_back({V3(rnd(-60, 60), rnd(-5, 12), rnd(-60, 60)), V3(rnd(0.05f, 5), rnd(0.05f, 5), rnd(0.05f, 5))});
        const V3 eye(rnd(-35, 35), rnd(-2, 8), rnd(-35, 35));
        const float k = rnd(0.7f, 2.5f);
        M4 p{};
        p.m[0] = k; p.m[5] = k * 1.7778f; p.m[11] = -1; p.m[14] = 0.08f;
        const M4 vp = p * M4::lookAt(eye, eye + V3(rnd(-1, 1), rnd(-0.4f, 0.4f), rnd(-1, 1) + 0.01f), V3(0, 1, 0));
        h.begin(vp, 0.08f);
        for (const Box& b : walls) h.add(model(b), verts.data(), idx.data(), idx.size(), true);
        for (const Box& b : walls) inside += std::fabs(eye.x - b.at.x) < b.size.x / 2 && std::fabs(eye.y - b.at.y) < b.size.y / 2 && std::fabs(eye.z - b.at.z) < b.size.z / 2;
        for (const Box& b : things) {
            const bool said = h.hides(model(b), V3(-0.5f, -0.5f, -0.5f), V3(0.5f, 0.5f, 0.5f));
            bool all = true, any = false;
            for (int i = 0; i < 300 && all; i++) {
                V3 q(rnd(-0.5f, 0.5f), rnd(-0.5f, 0.5f), rnd(-0.5f, 0.5f));
                (i % 3 == 0 ? q.x : i % 3 == 1 ? q.y : q.z) = r() & 1 ? 0.5f : -0.5f;
                const V3 to = b.at + V3(q.x * b.size.x, q.y * b.size.y, q.z * b.size.z), way = to - eye;
                const float w_ = vp.m[3] * to.x + vp.m[7] * to.y + vp.m[11] * to.z + vp.m[15], x_ = vp.m[0] * to.x + vp.m[4] * to.y + vp.m[8] * to.z + vp.m[12], y_ = vp.m[1] * to.x + vp.m[5] * to.y + vp.m[9] * to.z + vp.m[13];
                if (w_ < 0.08f || std::fabs(x_) > w_ || std::fabs(y_) > w_) continue;             // beside the picture
                any = true;
                bool blocked = false;
                float t;
                for (const Box& w : walls) if (meets(w, eye, way, t) && t < 1) { blocked = true; break; }
                all &= blocked;
                rays++;
            }
            hiddenOnes += said;
            reallyHidden += all && any;
            wrong += said && !all;
        }
    }
    printf("hidden: %ld of %ld found, %ld wrong, %ld rays, camera in a wall %ld times\n", hiddenOnes, reallyHidden, wrong, rays, inside);
    if (wrong || hiddenOnes < reallyHidden / 2) return 1;
    puts("hidden ok");
}
