// Pictures for the graphics chips of phones in a quarter of the memory: blocks of 4 × 4 points in the format ASTC. One line through the colours of a block with ends of
// 8 bits, 8 steps on it when nothing can be seen through, 4 steps with a fourth channel. Written from the description of the format.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace vxe::astc {

/** The nearest of the steps for every point; returns how wrong it all is. */
inline int choose(const uint8_t* px, const int (&e)[2][4], int steps, uint8_t* index) {
    static const int W8[8] = {0, 9, 18, 27, 37, 46, 55, 64}, W4[4] = {0, 21, 43, 64};
    const int* W = steps == 8 ? W8 : W4;
    int step[8][4], d[4], len = 0;
    for (int i = 0; i < 4; i++) { d[i] = e[1][i] - e[0][i]; len += d[i] * d[i]; for (int k = 0; k < steps; k++) step[k][i] = ((64 - W[k]) * e[0][i] + W[k] * e[1][i] + 32) >> 6; }
    int sum = 0;
    for (int n = 0; n < 16; n++, px += 4) {
        int dot = 0;
        for (int i = 0; i < 4; i++) dot += (px[i] - e[0][i]) * d[i];
        const int k = len ? std::clamp((dot * (steps - 1) + len / 2) / len, 0, steps - 1) : 0;
        int best = 1 << 30, at = k;
        for (int t = std::max(0, k - 1); t <= std::min(steps - 1, k + 1); t++) { int s = 0; for (int i = 0; i < 4; i++) { const int x = px[i] - step[t][i]; s += x * x; } if (s < best) { best = s; at = t; } }
        index[n] = (uint8_t)at;
        sum += best;
    }
    return sum;
}

/** 16 points RGBA → 16 bytes. */
inline void block(const uint8_t* px, uint8_t* out) {
    int seen = 255, unseen = 0;
    for (int n = 0; n < 16; n++) { seen = std::min(seen, (int)px[n * 4 + 3]); unseen += px[n * 4 + 3] == 0; }
    const bool full = seen == 255;
    const int steps = full ? 8 : 4, bits = full ? 3 : 2, parts = full ? 3 : 4;
    float mean[4] = {}, cov[4][4] = {}, axis[4] = {1, 1, 1, 0.5f};
    for (int n = 0; n < 16; n++) for (int i = 0; i < 4; i++) mean[i] += px[n * 4 + i] / 16.0f;
    for (int n = 0; n < 16; n++) { float d[4]; for (int i = 0; i < 4; i++) d[i] = (float)px[n * 4 + i] - mean[i]; for (int i = 0; i < 4; i++) for (int j = i; j < 4; j++) cov[i][j] += d[i] * d[j]; }
    for (int i = 0; i < 4; i++) for (int j = 0; j < i; j++) cov[i][j] = cov[j][i];
    for (int k = 0; k < 6; k++) {                               // the direction in which the colours are spread
        float v[4], most = 0;
        for (int i = 0; i < 4; i++) { v[i] = 0; for (int j = 0; j < 4; j++) v[i] += cov[i][j] * axis[j]; most = std::max(most, std::fabs(v[i])); }
        if (most < 1e-6f) break;
        for (int i = 0; i < 4; i++) axis[i] = v[i] / most;
    }
    float len = 0, lo = 1e30f, hi = -1e30f;
    for (float a : axis) len += a * a;
    for (int n = 0; n < 16; n++) { float t = 0; for (int i = 0; i < 4; i++) t += ((float)px[n * 4 + i] - mean[i]) * axis[i]; lo = std::min(lo, t / len); hi = std::max(hi, t / len); }
    const auto byte = [](float v) { return std::clamp((int)std::lround(v), 0, 255); };
    int e[2][4];
    for (int i = 0; i < 4; i++) { e[0][i] = byte(mean[i] + axis[i] * lo); e[1][i] = byte(mean[i] + axis[i] * hi); }
    uint8_t index[16];
    int err = choose(px, e, steps, index);
    if (err > 16) {                                             // better ends for these steps (least squares)
        float aa = 0, ab = 0, bb = 0, ax[4] = {}, bx[4] = {};
        for (int n = 0; n < 16; n++) { const float w = (float)index[n] / (float)(steps - 1), u = 1 - w; aa += u * u; ab += u * w; bb += w * w; for (int i = 0; i < 4; i++) { ax[i] += u * px[n * 4 + i]; bx[i] += w * px[n * 4 + i]; } }
        const float det = aa * bb - ab * ab;
        if (std::fabs(det) > 1e-4f) {
            int r[2][4];
            uint8_t other[16];
            for (int i = 0; i < 4; i++) { r[0][i] = byte((ax[i] * bb - bx[i] * ab) / det); r[1][i] = byte((bx[i] * aa - ax[i] * ab) / det); }
            if (choose(px, r, steps, other) < err) { std::memcpy(e, r, sizeof e); std::memcpy(index, other, 16); }
        }
    }
    if (unseen && unseen < 16) {                                // points that are not there at all beside others: one end is nothing, the other the mean of what is there
        int sum[4] = {};
        for (int n = 0; n < 16; n++) if (px[n * 4 + 3]) for (int i = 0; i < 4; i++) sum[i] += px[n * 4 + i];
        for (int i = 0; i < 4; i++) { e[1][i] = (sum[i] + (16 - unseen) / 2) / (16 - unseen); e[0][i] = i == 3 ? 0 : e[1][i]; }
        choose(px, e, steps, index);
        for (int n = 0; n < 16; n++) index[n] = px[n * 4 + 3] == 0 ? (uint8_t)0 : std::max(index[n], (uint8_t)1);
    }
    if (e[0][0] + e[0][1] + e[0][2] > e[1][0] + e[1][1] + e[1][2]) {      // the darker end comes first: the other order means something else
        for (int i = 0; i < 4; i++) std::swap(e[0][i], e[1][i]);
        for (uint8_t& i : index) i = (uint8_t)(steps - 1 - i);
    }
    uint64_t b[2] = {};
    const auto put = [&](int at, uint64_t v, int n) { for (int k = 0; k < n; k++) if (v >> k & 1) b[(at + k) >> 6] |= 1ull << ((at + k) & 63); };
    put(0, full ? 0x53 : 0x42, 11);                             // 4 × 4 steps of 3 or 2 bits
    put(13, full ? 8 : 12, 4);                                  // the ends as they are, RGB or RGBA
    for (int i = 0; i < parts; i++) for (int k = 0; k < 2; k++) put(17 + (i * 2 + k) * 8, (uint64_t)e[k][i], 8);
    for (int n = 0; n < 16; n++) for (int k = 0; k < bits; k++) if (index[n] >> k & 1) put(127 - (n * bits + k), 1, 1);      // from the end, back to front
    std::memcpy(out, b, 16);
}

/** A picture of w × h points RGBA into blocks at `out` (((w + 3) / 4) × ((h + 3) / 4) × 16 bytes), rows of blocks from `first` to `last`. */
inline void rows(const uint8_t* px, int w, int h, int first, int last, uint8_t* out) {
    const int bw = (w + 3) / 4;
    for (int y = first; y < last; y++) for (int x = 0; x < bw; x++) {
        uint8_t p[64];
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) std::memcpy(p + (j * 4 + i) * 4, px + ((size_t)std::min(y * 4 + j, h - 1) * (size_t)w + (size_t)std::min(x * 4 + i, w - 1)) * 4, 4);
        block(p, out + ((size_t)y * (size_t)bw + (size_t)x) * 16);
    }
}

}  // namespace vxe::astc
