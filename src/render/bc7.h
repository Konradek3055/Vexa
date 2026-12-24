// Pictures for the graphics card in a quarter of the memory: blocks of 4 × 4 points in the format BC7, all in its mode 6 (one line through the colours of a block, 16
// steps on it, 8 bits for its ends). Written from the description of the format.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace vxe::bc7 {

struct Ends { int c[2][4]; int p[2]; };                       // 7 bits and the last one, that a whole end shares

inline void put(uint64_t (&b)[2], int& at, uint64_t v, int n) {
    if (at < 64) { b[0] |= v << at; if (at + n > 64) b[1] |= v >> (64 - at); } else b[1] |= v << (at - 64);
    at += n;
}

/** only: 0 or 1 for the last bit that all four numbers of an end share, −1: the better one. What cannot be seen at all, and what cannot be seen through, must stay so:
    a last bit of the wrong kind would make 1 or 254 of it, and a picture that glows shows its square. */
inline void quantise(const float (&e)[2][4], Ends& q, int only = -1) {
    for (int k = 0; k < 2; k++) {
        float best = 1e30f;
        for (int p = 0; p < 2; p++) {
            if (only >= 0 && p != only) continue;
            int c[4];
            float err = 0;
            for (int i = 0; i < 4; i++) { c[i] = std::clamp((int)std::lround((e[k][i] - (float)p) * 0.5f), 0, 127); const float d = e[k][i] - (float)(c[i] * 2 + p); err += d * d; }
            if (err < best) { best = err; q.p[k] = p; for (int i = 0; i < 4; i++) q.c[k][i] = c[i]; }
        }
    }
}

/** The nearest of the 16 steps for every point; returns how wrong it all is. */
inline int choose(const uint8_t* px, const Ends& q, uint8_t* index) {
    static const int W[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    int step[16][4], a[4], d[4], len = 0;
    for (int i = 0; i < 4; i++) {
        a[i] = q.c[0][i] * 2 + q.p[0];
        const int b = q.c[1][i] * 2 + q.p[1];
        d[i] = b - a[i];
        len += d[i] * d[i];
        for (int k = 0; k < 16; k++) step[k][i] = ((64 - W[k]) * a[i] + W[k] * b + 32) >> 6;
    }
    int sum = 0;
    for (int n = 0; n < 16; n++, px += 4) {
        int dot = 0;
        for (int i = 0; i < 4; i++) dot += (px[i] - a[i]) * d[i];
        int k = len ? std::clamp((dot * 15 + len / 2) / len, 0, 15) : 0, best = 1 << 30, at = k;
        for (int t = std::max(0, k - 1); t <= std::min(15, k + 1); t++) { int e = 0; for (int i = 0; i < 4; i++) { const int x = px[i] - step[t][i]; e += x * x; } if (e < best) { best = e; at = t; } }
        index[n] = (uint8_t)at;
        sum += best;
    }
    return sum;
}

/** 16 points RGBA → 16 bytes. */
inline void block(const uint8_t* px, uint8_t* out) {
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
    float e[2][4];
    for (int i = 0; i < 4; i++) { e[0][i] = std::clamp(mean[i] + axis[i] * lo, 0.0f, 255.0f); e[1][i] = std::clamp(mean[i] + axis[i] * hi, 0.0f, 255.0f); }
    Ends q;
    uint8_t index[16];
    int unseen = 0, full = 0;
    for (int n = 0; n < 16; n++) { unseen += px[n * 4 + 3] == 0; full += px[n * 4 + 3] == 255; }
    const int only = unseen == 16 ? 0 : full == 16 ? 1 : -1;
    quantise(e, q, only);
    int err = choose(px, q, index);
    if (err > 16) {                                             // better ends for these steps (least squares)
        float aa = 0, ab = 0, bb = 0, ax[4] = {}, bx[4] = {};
        for (int n = 0; n < 16; n++) { const float w = (float)index[n] / 15, u = 1 - w; aa += u * u; ab += u * w; bb += w * w; for (int i = 0; i < 4; i++) { ax[i] += u * px[n * 4 + i]; bx[i] += w * px[n * 4 + i]; } }
        const float det = aa * bb - ab * ab;
        if (std::fabs(det) > 1e-4f) {
            for (int i = 0; i < 4; i++) { e[0][i] = std::clamp((ax[i] * bb - bx[i] * ab) / det, 0.0f, 255.0f); e[1][i] = std::clamp((bx[i] * aa - ax[i] * ab) / det, 0.0f, 255.0f); }
            Ends r;
            uint8_t other[16];
            quantise(e, r, only);
            if (choose(px, r, other) < err) { q = r; std::memcpy(index, other, 16); }
        }
    }
    if (unseen && unseen < 16) {                                // points that are not there at all beside others: one end is nothing, and they take it
        const int k = q.c[0][3] * 2 + q.p[0] <= q.c[1][3] * 2 + q.p[1] ? 0 : 1;
        for (int i = 0; i < 4; i++) q.c[k][i] = i == 3 ? 0 : std::min(127, (q.c[k][i] * 2 + q.p[k] + 1) / 2);
        q.p[k] = 0;
        choose(px, q, index);
        for (int n = 0; n < 16; n++) if (px[n * 4 + 3] == 0) index[n] = (uint8_t)(k ? 15 : 0);
    }
    if (index[0] & 8) { std::swap(q.p[0], q.p[1]); for (int i = 0; i < 4; i++) std::swap(q.c[0][i], q.c[1][i]); for (uint8_t& i : index) i = (uint8_t)(15 - i); }      // the first step has only three bits
    uint64_t b[2] = {};
    int at = 0;
    put(b, at, 64, 7);
    for (int i = 0; i < 4; i++) for (int k = 0; k < 2; k++) put(b, at, (uint64_t)q.c[k][i], 7);
    put(b, at, (uint64_t)q.p[0], 1); put(b, at, (uint64_t)q.p[1], 1);
    for (int n = 0; n < 16; n++) put(b, at, index[n], n ? 4 : 3);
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

}  // namespace vxe::bc7
