// The sign of Vexa as a drawing of the interface and as pixels for the window. Its corners come from tools/make_logo.py.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include <imgui.h>

#include "logo_shape.h"

namespace vxe {

inline float logoEase(float t) { t = std::clamp(t, 0.0f, 1.0f); return 1 - (1 - t) * (1 - t) * (1 - t); }

/** The sign in a square. `t`: seconds since it began to come together (four blades fly in, done after 0.8), alpha 0 … 1. */
inline void drawLogo(ImDrawList* d, float x, float y, float size, float t = 10, float alpha = 1) {
    const float k = size / 100;
    static constexpr float from[4][2] = {{-1, -1.09f}, {1, -1.09f}, {-1, 1.09f}, {1, 1.09f}};
    for (int i = 0; i < 4; i++) {
        const float in = logoEase((t - 0.06f * (float)i) / 0.55f), away = (1 - in) * 90;
        if (in <= 0) continue;
        const LogoPart& p = LOGO[i];
        for (int ghost = in < 0.98f ? 3 : 0; ghost >= 0; ghost--) {                      // a blade leaves a trail while it is fast
            const float more = away * (1 + 0.22f * (float)ghost), a = alpha * in * (ghost ? 0.16f / (float)ghost : 1.0f);
            for (int c = 0; c < p.count; c++) d->PathLineTo(ImVec2(x + (p.at[c * 2] + from[i][0] * more) * k, y + (p.at[c * 2 + 1] + from[i][1] * more) * k));
            d->PathFillConcave(IM_COL32(p.color >> 16 & 255, p.color >> 8 & 255, p.color & 255, (int)(255 * std::clamp(a, 0.0f, 1.0f))));
        }
    }
    const float hit = t - 0.52f;
    if (hit > 0 && hit < 0.5f) {                                                         // where they meet
        const float f = 1 - hit / 0.5f, r = (8 + 90 * logoEase(hit / 0.5f)) * k;
        d->AddCircle(ImVec2(x + 50 * k, y + 60 * k), r, IM_COL32(255, 190, 140, (int)(150 * f * f * alpha)), 64, 3 * k * f + 1);
    }
}

/** RGBA pixels of the sign on nothing. */
inline std::vector<uint8_t> logoPixels(int n) {
    std::vector<uint8_t> px((size_t)(n * n) * 4, 0);
    constexpr int FINE = 6;
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        float sum[4] = {};
        for (int s = 0; s < FINE * FINE; s++) {
            const float u = ((float)x + ((float)(s % FINE) + 0.5f) / FINE) * 100 / (float)n, v = ((float)y + ((float)(s / FINE) + 0.5f) / FINE) * 100 / (float)n;
            for (const LogoPart& p : LOGO) {
                bool in = false;
                for (int a = 0, b = p.count - 1; a < p.count; b = a++)
                    if ((p.at[a * 2 + 1] > v) != (p.at[b * 2 + 1] > v) && u < (p.at[b * 2] - p.at[a * 2]) * (v - p.at[a * 2 + 1]) / (p.at[b * 2 + 1] - p.at[a * 2 + 1]) + p.at[a * 2]) in = !in;
                if (!in) continue;
                for (int c = 0; c < 3; c++) sum[c] += (float)(p.color >> (16 - 8 * c) & 255);
                sum[3] += 1;
                break;
            }
        }
        uint8_t* o = &px[(size_t)(y * n + x) * 4];
        for (int c = 0; c < 3; c++) o[c] = (uint8_t)(sum[3] > 0 ? sum[c] / sum[3] : 0);
        o[3] = (uint8_t)std::lround(sum[3] * 255 / (FINE * FINE));
    }
    return px;
}

}  // namespace vxe
