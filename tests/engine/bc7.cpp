// The BC7 encoder: g++ -std=c++20 -O2 tests/engine/bc7.cpp -o bc7 && ./bc7. What is not there at all and what cannot be seen through must stay exactly so.
#include "../../src/render/bc7.h"

#include <cstdio>
#include <random>

static uint32_t bits(const uint8_t* b, int& at, int n) { uint32_t v = 0; for (int i = 0; i < n; i++, at++) v |= (uint32_t)(b[at / 8] >> (at % 8) & 1) << i; return v; }

/** Mode 6 back into points. */
static void decode(const uint8_t* b, uint8_t* px) {
    static const int W[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    int at = 7, c[2][4], p[2];
    for (int i = 0; i < 4; i++) for (int k = 0; k < 2; k++) c[k][i] = (int)bits(b, at, 7);
    for (int& k : p) k = (int)bits(b, at, 1);
    for (int n = 0; n < 16; n++) { const int w = W[bits(b, at, n ? 4 : 3)]; for (int i = 0; i < 4; i++) px[n * 4 + i] = (uint8_t)(((64 - w) * (c[0][i] * 2 + p[0]) + w * (c[1][i] * 2 + p[1]) + 32) >> 6); }
}

int main() {
    std::mt19937 r(7);
    int bad = 0;
    double worst = 0;
    for (int t = 0; t < 200000; t++) {
        uint8_t px[64], out[16], back[64];
        const int kind = t % 5;
        const int base[4] = {(int)(r() % 256), (int)(r() % 256), (int)(r() % 256), (int)(r() % 256)};
        for (int n = 0; n < 16; n++) {
            for (int i = 0; i < 4; i++) px[n * 4 + i] = (uint8_t)std::clamp(base[i] + (int)(r() % 41) - 20, 0, 255);
            if (kind == 0) px[n * 4 + 3] = 0;                                     // nothing there, whatever colour it has
            if (kind == 1) px[n * 4 + 3] = 255;
            if (kind == 2 && n % 4 < 2) px[n * 4 + 3] = 0;
            if (kind == 3) { px[n * 4] = px[n * 4 + 1] = px[n * 4 + 2] = 255; px[n * 4 + 3] = n < 9 ? 0 : (uint8_t)(n * 3); }
        }
        vxe::bc7::block(px, out);
        decode(out, back);
        double err = 0;
        for (int n = 0; n < 16; n++) {
            if (px[n * 4 + 3] == 0 && back[n * 4 + 3] != 0) bad++;
            if (kind == 1 && back[n * 4 + 3] != 255) bad++;
            for (int i = 0; i < 4; i++) err += (px[n * 4 + i] - back[n * 4 + i]) * (px[n * 4 + i] - back[n * 4 + i]);
        }
        if (kind == 1 || kind == 4) worst = std::max(worst, std::sqrt(err / 64));
    }
    std::printf("bc7: %d points wrong, worst block %.1f\n", bad, worst);
    return bad || worst > 20;
}
