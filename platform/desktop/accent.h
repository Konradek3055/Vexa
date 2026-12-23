// The one warm colour of the interface, as its user chose it (settings: accent).
#pragma once

#include <imgui.h>

namespace vxe {

struct Accent { const char* name; float r, g, b; };
inline constexpr Accent ACCENTS[] = {{"Orange", 1.0f, 0.541f, 0.239f}, {"Blue", 0.30f, 0.62f, 1.0f}, {"Green", 0.36f, 0.80f, 0.50f}, {"Violet", 0.66f, 0.52f, 1.0f},
                                     {"Pink", 1.0f, 0.47f, 0.66f}, {"Red", 1.0f, 0.38f, 0.34f}, {"Yellow", 0.98f, 0.78f, 0.26f}, {"White", 0.86f, 0.88f, 0.92f}};
inline Accent accentNow = ACCENTS[0];
inline ImVec4 accentVec(float a = 1, float light = 0) { const auto f = [&](float v) { return v + (1 - v) * light; }; return ImVec4(f(accentNow.r), f(accentNow.g), f(accentNow.b), a); }
inline ImU32 accent32(int a = 255, float light = 0) { const ImVec4 c = accentVec(1, light); return IM_COL32((int)(c.x * 255 + 0.5f), (int)(c.y * 255 + 0.5f), (int)(c.z * 255 + 0.5f), a); }

}  // namespace vxe
