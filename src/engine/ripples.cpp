#include "ripples.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vxe {

void Ripples::clear() { h.clear(); v.clear(); f.clear(); alive = placed = false; }

void Ripples::follow(double x, double z) {
    if (!std::isfinite(x) || !std::isfinite(z)) return;
    const long long nx = (long long)std::floor(x / CELL) - N / 2, nz = (long long)std::floor(z / CELL) - N / 2;
    if (!placed || std::llabs(nx - ox) >= N || std::llabs(nz - oz) >= N) {
        if (!h.empty()) { std::fill(h.begin(), h.end(), 0.0f); std::fill(v.begin(), v.end(), 0.0f); std::fill(f.begin(), f.end(), 0.0f); }
        alive = false;
        ox = nx; oz = nz; placed = true;
        return;
    }
    if (!h.empty()) {
        const auto wipe = [&](long long cx, long long cz) { const size_t k = cell(cx, cz); h[k] = v[k] = f[k] = 0; };
        // the columns and rows that come in new: they lie where the old ones lay
        for (long long k = std::min(ox, nx); k < std::max(ox, nx); k++) for (long long q = 0; q < N; q++) wipe(k, q);
        for (long long k = std::min(oz, nz); k < std::max(oz, nz); k++) for (long long q = 0; q < N; q++) wipe(q, k);
    }
    ox = nx; oz = nz;
}

void Ripples::press(float x, float z, float radius, float deep, float foam) {
    if (!placed || !std::isfinite(x + z + radius + deep + foam)) return;
    radius = std::clamp(radius, CELL * 0.8f, 20.0f);
    const float cx = x / CELL, cz = z / CELL, r = radius / CELL;
    const long long x0 = (long long)std::floor(cx - r), x1 = (long long)std::ceil(cx + r), z0 = (long long)std::floor(cz - r), z1 = (long long)std::ceil(cz + r);
    if (x1 <= ox || z1 <= oz || x0 >= ox + N || z0 >= oz + N) return;
    if (h.empty()) { h.assign((size_t)N * N, 0); v = f = next = h; }
    for (long long q = z0; q <= z1; q++) for (long long p = x0; p <= x1; p++) {
        if (!inside(p, q)) continue;
        const float dx = ((float)p + 0.5f - cx) / r, dz = ((float)q + 0.5f - cz) / r, d = dx * dx + dz * dz;
        if (d >= 1) continue;
        const float k = (1 - d) * (1 - d);
        const size_t i = cell(p, q);
        h[i] = std::clamp(h[i] - deep * k, -1.5f, 1.5f);
        f[i] = std::min(1.0f, f[i] + foam * k);
    }
    alive = true; still = 0;
}

void Ripples::step(float seconds) {
    if (!alive) return;
    // 3.6 m/s, about what waves of some metres have; the step is short enough that they cannot grow by themselves
    constexpr float DT = 1.0f / 60, C = 3.6f, K = C * C / (CELL * CELL) * DT;
    rest = std::min(rest + seconds, 0.1f);
    for (; rest >= DT; rest -= DT) {
        float most = 0;
        for (int z = 0; z < N; z++) {
            const size_t row = (size_t)z * N, up = (size_t)((z + N - 1) & (N - 1)) * N, down = (size_t)((z + 1) & (N - 1)) * N;
            const auto one = [&](int x, int l, int r) { const float a = h[row + (size_t)l] + h[row + (size_t)r] + h[up + (size_t)x] + h[down + (size_t)x]; v[row + (size_t)x] = (v[row + (size_t)x] + (a - 4 * h[row + (size_t)x]) * K) * 0.992f; };
            one(0, N - 1, 1);
            for (int x = 1; x < N - 1; x++) one(x, x - 1, x + 1);
            one(N - 1, N - 2, 0);
        }
        for (size_t i = 0; i < h.size(); i++) { h[i] = (h[i] + v[i] * DT) * 0.9985f; f[i] *= 0.988f; most = std::max(most, std::max(std::fabs(h[i]), f[i] * 0.1f)); }
        // at the border waves run out instead of coming back
        for (int q = 0; q < N; q++) for (int k = 0; k < 10; k++) {
            const float s = 0.75f + 0.025f * (float)k;
            for (const size_t i : {cell(ox + k, oz + q), cell(ox + N - 1 - k, oz + q), cell(ox + q, oz + k), cell(ox + q, oz + N - 1 - k)}) { h[i] *= s; v[i] *= s; if (k < 2) f[i] = 0; }
        }
        changed++;
        still = most < 0.002f ? still + DT : 0;
        if (still > 1) { std::fill(h.begin(), h.end(), 0.0f); std::fill(v.begin(), v.end(), 0.0f); std::fill(f.begin(), f.end(), 0.0f); alive = false; return; }
    }
}

float Ripples::at(float x, float z) const {
    if (!alive) return 0;
    const float p = x / CELL - 0.5f, q = z / CELL - 0.5f;
    const long long i = (long long)std::floor(p), j = (long long)std::floor(q);
    if (!inside(i, j) || !inside(i + 1, j + 1)) return 0;
    const float a = p - (float)i, b = q - (float)j;
    return (h[cell(i, j)] * (1 - a) + h[cell(i + 1, j)] * a) * (1 - b) + (h[cell(i, j + 1)] * (1 - a) + h[cell(i + 1, j + 1)] * a) * b;
}

void Ripples::picture(std::vector<uint16_t>& out, float& x0, float& z0) const {
    const auto half = [](float x) -> uint16_t {
        uint32_t b;
        std::memcpy(&b, &x, 4);
        const int e = (int)(b >> 23 & 255) - 112;
        return (uint16_t)((b >> 16 & 0x8000) | (e <= 0 ? 0 : e > 30 ? 0x7BFF : (uint32_t)e << 10 | (b >> 13 & 1023)));
    };
    out.resize((size_t)N * N * 2);
    for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) { const size_t i = cell(ox + x, oz + z), o = ((size_t)z * N + (size_t)x) * 2; out[o] = half(h[i]); out[o + 1] = half(f[i]); }
    x0 = (float)((double)ox * CELL); z0 = (float)((double)oz * CELL);
}

}  // namespace vxe
