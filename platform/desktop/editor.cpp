// Editor of VX Engine – core: main window, menu, toolbar, hierarchy, dialogs, status bar,
// undo/redo, Play/Pause/Step, scenes, prefabs, vector icons.
#include "editor.h"
#include "net.h"
#include "editor_rows.h"
#include "editor_film.h"
#include "editor_settings.h"
#include "settings.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

#include "../../src/core/png.h"
#include "../../src/app/visual.h"
#include "TextEditor.h"
#include "vx_lang.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifdef APIENTRY
#undef APIENTRY        // defined by glfw3.h; windows.h defines it again (warning C4005)
#endif
#include <windows.h>
#include <commdlg.h>
#endif

#include "lang.h"
#include "shortcuts.h"

namespace fs = std::filesystem;

namespace vxe {

// ====================================================================== file dialogs of the system

std::string openFileDialog(const char* filter, bool save, const std::string& def) {
#ifdef _WIN32
    wchar_t buf[2048] = {0};
    if (!def.empty()) {
        int n = MultiByteToWideChar(CP_UTF8, 0, def.c_str(), -1, buf, 2047);
        if (n <= 0) buf[0] = 0;
    }
    // filter: "Description|*.a;*.b|Description2|*.c" → a text that ends with two zeros
    std::wstring wf;
    {
        int n = MultiByteToWideChar(CP_UTF8, 0, filter, -1, nullptr, 0);
        std::wstring tmp(n, 0);
        MultiByteToWideChar(CP_UTF8, 0, filter, -1, tmp.data(), n);
        for (wchar_t c : tmp) wf += c == L'|' ? L'\0' : c;
        wf += L'\0';
    }
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = wf.c_str();
    ofn.lpstrFile = buf;
    ofn.nMaxFile = 2048;
    ofn.Flags = OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    if (!ok) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n - 1 : 0, 0);
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, out.data(), n, nullptr, nullptr);
    return out;
#else
    (void)filter; (void)save; (void)def;
    return "";
#endif
}

// ====================================================================== vector icons

namespace icons {

void draw(const char* k, float x, float y, float s, unsigned col) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    std::string n = k;
    float cx = x + s * 0.5f, cy = y + s * 0.5f, r = s * 0.36f;
    ImU32 c = col;
    if (n == "play") d->AddTriangleFilled(ImVec2(x + s * 0.3f, y + s * 0.2f), ImVec2(x + s * 0.3f, y + s * 0.8f), ImVec2(x + s * 0.8f, cy), c);
    else if (n == "pause") { d->AddRectFilled(ImVec2(x + s * 0.28f, y + s * 0.22f), ImVec2(x + s * 0.43f, y + s * 0.78f), c); d->AddRectFilled(ImVec2(x + s * 0.57f, y + s * 0.22f), ImVec2(x + s * 0.72f, y + s * 0.78f), c); }
    else if (n == "step") { d->AddTriangleFilled(ImVec2(x + s * 0.22f, y + s * 0.22f), ImVec2(x + s * 0.22f, y + s * 0.78f), ImVec2(x + s * 0.62f, cy), c); d->AddRectFilled(ImVec2(x + s * 0.64f, y + s * 0.22f), ImVec2(x + s * 0.76f, y + s * 0.78f), c); }
    else if (n == "stop") d->AddRectFilled(ImVec2(x + s * 0.26f, y + s * 0.26f), ImVec2(x + s * 0.74f, y + s * 0.74f), c, 2);
    else if (n == "hand") {
        for (int i = 0; i < 4; i++) d->AddRectFilled(ImVec2(x + s * (0.25f + i * 0.13f), y + s * (i == 0 ? 0.35f : 0.18f)), ImVec2(x + s * (0.34f + i * 0.13f), y + s * 0.6f), c, 2);
        d->AddRectFilled(ImVec2(x + s * 0.25f, y + s * 0.5f), ImVec2(x + s * 0.73f, y + s * 0.82f), c, 4);
    } else if (n == "move") {
        float a = s * 0.38f, h = s * 0.12f;
        d->AddLine(ImVec2(cx - a, cy), ImVec2(cx + a, cy), c, 2); d->AddLine(ImVec2(cx, cy - a), ImVec2(cx, cy + a), c, 2);
        d->AddTriangleFilled(ImVec2(cx + a + 2, cy), ImVec2(cx + a - h, cy - h), ImVec2(cx + a - h, cy + h), c);
        d->AddTriangleFilled(ImVec2(cx - a - 2, cy), ImVec2(cx - a + h, cy - h), ImVec2(cx - a + h, cy + h), c);
        d->AddTriangleFilled(ImVec2(cx, cy - a - 2), ImVec2(cx - h, cy - a + h), ImVec2(cx + h, cy - a + h), c);
        d->AddTriangleFilled(ImVec2(cx, cy + a + 2), ImVec2(cx - h, cy + a - h), ImVec2(cx + h, cy + a - h), c);
    } else if (n == "rotate") {
        d->PathArcTo(ImVec2(cx, cy), r, 0.6f, 5.6f, 20); d->PathStroke(c, 0, 2.2f);
        ImVec2 e(cx + std::cos(0.6f) * r, cy + std::sin(0.6f) * r);
        d->AddTriangleFilled(ImVec2(e.x + 4, e.y - 1), ImVec2(e.x - 4, e.y - 1), ImVec2(e.x, e.y + 5), c);
    } else if (n == "all") {
        d->AddCircle(ImVec2(cx, cy), r * 0.78f, c, 0, 1.6f);
        for (int k = 0; k < 4; k++) {
            const float a = 1.5707963f * (float)k, dx = std::cos(a), dy = std::sin(a);
            d->AddTriangleFilled(ImVec2(cx + dx * r * 1.35f, cy + dy * r * 1.35f), ImVec2(cx + dx * r * 0.95f - dy * r * 0.3f, cy + dy * r * 0.95f + dx * r * 0.3f), ImVec2(cx + dx * r * 0.95f + dy * r * 0.3f, cy + dy * r * 0.95f - dx * r * 0.3f), c);
        }
        d->AddRectFilled(ImVec2(cx - 2, cy - 2), ImVec2(cx + 2, cy + 2), c);
    } else if (n == "scale") {
        d->AddRect(ImVec2(x + s * 0.2f, y + s * 0.42f), ImVec2(x + s * 0.58f, y + s * 0.8f), c, 0.0f, 0, 2.0f);
        d->AddLine(ImVec2(x + s * 0.45f, y + s * 0.55f), ImVec2(x + s * 0.8f, y + s * 0.2f), c, 2);
        d->AddTriangleFilled(ImVec2(x + s * 0.82f, y + s * 0.18f), ImVec2(x + s * 0.6f, y + s * 0.22f), ImVec2(x + s * 0.78f, y + s * 0.4f), c);
    } else if (n == "cube" || n == "shape") {
        ImVec2 p[6] = {{cx, cy - r}, {cx + r, cy - r * 0.5f}, {cx + r, cy + r * 0.5f}, {cx, cy + r}, {cx - r, cy + r * 0.5f}, {cx - r, cy - r * 0.5f}};
        d->AddPolyline(p, 6, c, ImDrawFlags_Closed, 1.6f);
        d->AddLine(ImVec2(cx, cy), p[0], c, 1.2f); d->AddLine(ImVec2(cx, cy), p[2], c, 1.2f); d->AddLine(ImVec2(cx, cy), p[4], c, 1.2f);
    } else if (n == "sphere") { d->AddCircle(ImVec2(cx, cy), r, c, 20, 1.6f); d->AddEllipse(ImVec2(cx, cy), ImVec2(r, r * 0.35f), c, 0, 20, 1.2f); }
    else if (n == "plane") { ImVec2 p[4] = {{x + s * 0.1f, y + s * 0.62f}, {x + s * 0.38f, y + s * 0.38f}, {x + s * 0.9f, y + s * 0.38f}, {x + s * 0.62f, y + s * 0.62f}}; d->AddPolyline(p, 4, c, ImDrawFlags_Closed, 1.6f); }
    else if (n == "light" || n == "spot") {
        d->AddCircleFilled(ImVec2(cx, cy - s * 0.05f), r * 0.55f, c);
        for (int i = 0; i < 8; i++) { float a = i * 0.785f; d->AddLine(ImVec2(cx + std::cos(a) * r * 0.8f, cy - s * 0.05f + std::sin(a) * r * 0.8f), ImVec2(cx + std::cos(a) * r * 1.15f, cy - s * 0.05f + std::sin(a) * r * 1.15f), c, 1.4f); }
    } else if (n == "effect") {                                 // a flame
        const ImVec2 p[] = {{cx, cy - r}, {cx + r * 0.35f, cy - r * 0.35f}, {cx + r * 0.62f, cy - r * 0.05f}, {cx + r * 0.68f, cy + r * 0.4f}, {cx + r * 0.4f, cy + r * 0.85f}, {cx, cy + r}, {cx - r * 0.4f, cy + r * 0.85f}, {cx - r * 0.68f, cy + r * 0.4f}, {cx - r * 0.5f, cy}, {cx - r * 0.15f, cy - r * 0.3f}};
        d->AddPolyline(p, 10, c, ImDrawFlags_Closed, 1.6f);
        d->AddCircleFilled(ImVec2(cx, cy + r * 0.45f), r * 0.25f, c);
    } else if (n == "model") {
        d->AddCircleFilled(ImVec2(cx, y + s * 0.26f), s * 0.11f, c);
        d->AddLine(ImVec2(cx, y + s * 0.36f), ImVec2(cx, y + s * 0.62f), c, 2);
        d->AddLine(ImVec2(cx - s * 0.2f, y + s * 0.44f), ImVec2(cx + s * 0.2f, y + s * 0.44f), c, 2);
        d->AddLine(ImVec2(cx, y + s * 0.62f), ImVec2(cx - s * 0.14f, y + s * 0.86f), c, 2);
        d->AddLine(ImVec2(cx, y + s * 0.62f), ImVec2(cx + s * 0.14f, y + s * 0.86f), c, 2);
    } else if (n == "folder") {
        d->AddRectFilled(ImVec2(x + s * 0.1f, y + s * 0.26f), ImVec2(x + s * 0.45f, y + s * 0.4f), c, 2);
        d->AddRectFilled(ImVec2(x + s * 0.1f, y + s * 0.34f), ImVec2(x + s * 0.9f, y + s * 0.8f), c, 3);
    } else if (n == "image") {
        d->AddRect(ImVec2(x + s * 0.14f, y + s * 0.2f), ImVec2(x + s * 0.86f, y + s * 0.8f), c, 2.0f, 0, 1.6f);
        d->AddTriangleFilled(ImVec2(x + s * 0.2f, y + s * 0.74f), ImVec2(x + s * 0.42f, y + s * 0.45f), ImVec2(x + s * 0.62f, y + s * 0.74f), c);
        d->AddCircleFilled(ImVec2(x + s * 0.66f, y + s * 0.36f), s * 0.07f, c);
    } else if (n == "sound") {
        d->AddRectFilled(ImVec2(x + s * 0.18f, y + s * 0.4f), ImVec2(x + s * 0.34f, y + s * 0.6f), c);
        d->AddTriangleFilled(ImVec2(x + s * 0.3f, cy), ImVec2(x + s * 0.52f, y + s * 0.2f), ImVec2(x + s * 0.52f, y + s * 0.8f), c);
        d->PathArcTo(ImVec2(x + s * 0.5f, cy), s * 0.2f, -0.8f, 0.8f, 8); d->PathStroke(c, 0, 1.6f);
        d->PathArcTo(ImVec2(x + s * 0.5f, cy), s * 0.32f, -0.8f, 0.8f, 8); d->PathStroke(c, 0, 1.6f);
    } else if (n == "script") {
        d->AddRect(ImVec2(x + s * 0.2f, y + s * 0.12f), ImVec2(x + s * 0.8f, y + s * 0.88f), c, 2.0f, 0, 1.6f);
        for (int i = 0; i < 4; i++) d->AddLine(ImVec2(x + s * (0.3f + (i % 2) * 0.08f), y + s * (0.3f + i * 0.13f)), ImVec2(x + s * 0.7f, y + s * (0.3f + i * 0.13f)), c, 1.4f);
    } else if (n == "prefab") {
        ImVec2 p[6] = {{cx, cy - r}, {cx + r, cy - r * 0.5f}, {cx + r, cy + r * 0.5f}, {cx, cy + r}, {cx - r, cy + r * 0.5f}, {cx - r, cy - r * 0.5f}};
        d->AddConvexPolyFilled(p, 6, c);
        d->AddLine(ImVec2(cx, cy), p[0], IM_COL32(20, 20, 20, 160), 1.2f); d->AddLine(ImVec2(cx, cy), p[2], IM_COL32(20, 20, 20, 160), 1.2f); d->AddLine(ImVec2(cx, cy), p[4], IM_COL32(20, 20, 20, 160), 1.2f);
    } else if (n == "scene") {
        d->AddRect(ImVec2(x + s * 0.12f, y + s * 0.18f), ImVec2(x + s * 0.88f, y + s * 0.82f), c, 3.0f, 0, 1.6f);
        d->AddTriangleFilled(ImVec2(x + s * 0.18f, y + s * 0.76f), ImVec2(x + s * 0.4f, y + s * 0.46f), ImVec2(x + s * 0.58f, y + s * 0.76f), c);
        d->AddTriangleFilled(ImVec2(x + s * 0.46f, y + s * 0.76f), ImVec2(x + s * 0.64f, y + s * 0.52f), ImVec2(x + s * 0.82f, y + s * 0.76f), c);
    } else if (n == "graph") {
        ImVec2 a(x + s * 0.24f, y + s * 0.3f), b(x + s * 0.76f, y + s * 0.5f), e(x + s * 0.3f, y + s * 0.74f);
        d->AddLine(a, b, c, 1.6f); d->AddLine(e, b, c, 1.6f);
        d->AddRectFilled(ImVec2(a.x - 5, a.y - 4), ImVec2(a.x + 5, a.y + 4), c, 2); d->AddRectFilled(ImVec2(b.x - 5, b.y - 4), ImVec2(b.x + 5, b.y + 4), c, 2);
        d->AddRectFilled(ImVec2(e.x - 5, e.y - 4), ImVec2(e.x + 5, e.y + 4), c, 2);
    } else if (n == "eye" || n == "eye_off") {
        d->AddEllipse(ImVec2(cx, cy), ImVec2(r, r * 0.55f), c, 0, 20, 1.5f);
        d->AddCircleFilled(ImVec2(cx, cy), r * 0.3f, c);
        if (n == "eye_off") d->AddLine(ImVec2(x + s * 0.15f, y + s * 0.85f), ImVec2(x + s * 0.85f, y + s * 0.15f), c, 1.8f);
    } else if (n == "magnet") {
        d->PathArcTo(ImVec2(cx, cy), r * 0.8f, 0, 3.14159f, 12); d->PathStroke(c, 0, s * 0.16f);
        d->AddLine(ImVec2(cx - r * 0.8f, cy), ImVec2(cx - r * 0.8f, cy - r * 0.7f), c, s * 0.16f);
        d->AddLine(ImVec2(cx + r * 0.8f, cy), ImVec2(cx + r * 0.8f, cy - r * 0.7f), c, s * 0.16f);
    } else if (n == "globe" || n == "local") {
        d->AddCircle(ImVec2(cx, cy), r, c, 20, 1.5f);
        if (n == "globe") { d->AddEllipse(ImVec2(cx, cy), ImVec2(r * 0.45f, r), c, 0, 16, 1.2f); d->AddLine(ImVec2(cx - r, cy), ImVec2(cx + r, cy), c, 1.2f); }
        else { d->AddLine(ImVec2(cx, cy), ImVec2(cx + r * 0.7f, cy - r * 0.7f), c, 1.6f); d->AddLine(ImVec2(cx, cy), ImVec2(cx, cy - r), c, 1.6f); d->AddLine(ImVec2(cx, cy), ImVec2(cx - r * 0.8f, cy + r * 0.4f), c, 1.6f); }
    } else if (n == "plus") { d->AddLine(ImVec2(cx - r, cy), ImVec2(cx + r, cy), c, 2); d->AddLine(ImVec2(cx, cy - r), ImVec2(cx, cy + r), c, 2); }
    else if (n == "grid") { for (int i = 0; i < 4; i++) { float t = 0.2f + i * 0.2f; d->AddLine(ImVec2(x + s * t, y + s * 0.2f), ImVec2(x + s * t, y + s * 0.8f), c, 1.2f); d->AddLine(ImVec2(x + s * 0.2f, y + s * t), ImVec2(x + s * 0.8f, y + s * t), c, 1.2f); } }
    else if (n == "menu") { for (int i = 0; i < 3; i++) d->AddLine(ImVec2(x + s * 0.12f, y + s * (0.25f + 0.25f * i)), ImVec2(x + s * 0.88f, y + s * (0.25f + 0.25f * i)), c, s * 0.09f); }
    else if (n == "tree") { d->AddLine(ImVec2(x + s * 0.2f, y + s * 0.15f), ImVec2(x + s * 0.2f, y + s * 0.82f), c, s * 0.07f); for (int i = 0; i < 3; i++) { const float t = y + s * (0.22f + 0.3f * i); d->AddLine(ImVec2(x + s * 0.2f, t), ImVec2(x + s * 0.4f, t), c, s * 0.07f); d->AddRectFilled(ImVec2(x + s * 0.46f, t - s * 0.08f), ImVec2(x + s * 0.9f, t + s * 0.08f), c, 1); } }
    else if (n == "undo" || n == "redo") {
        const float m = n == "undo" ? 1.0f : -1.0f;
        d->PathArcTo(ImVec2(cx, cy + s * 0.1f), s * 0.28f, m > 0 ? -2.4f : -0.74f, m > 0 ? 1.3f : -4.44f, 14); d->PathStroke(c, 0, s * 0.09f);
        const ImVec2 e(cx - m * s * 0.21f, cy - s * 0.09f);
        d->AddTriangleFilled(ImVec2(e.x - m * s * 0.2f, e.y + s * 0.02f), ImVec2(e.x + m * s * 0.12f, e.y - s * 0.24f), ImVec2(e.x + m * s * 0.12f, e.y + s * 0.18f), c);
    }
    else if (n == "sliders") { const float k[3] = {0.65f, 0.35f, 0.6f}; for (int i = 0; i < 3; i++) { const float t = y + s * (0.22f + 0.28f * i); d->AddLine(ImVec2(x + s * 0.1f, t), ImVec2(x + s * 0.9f, t), c, s * 0.07f); d->AddCircleFilled(ImVec2(x + s * k[i], t), s * 0.11f, c); } }
    else if (n == "bin") { d->AddLine(ImVec2(x + s * 0.15f, y + s * 0.26f), ImVec2(x + s * 0.85f, y + s * 0.26f), c, s * 0.08f); d->AddLine(ImVec2(x + s * 0.4f, y + s * 0.14f), ImVec2(x + s * 0.6f, y + s * 0.14f), c, s * 0.08f); d->AddRect(ImVec2(x + s * 0.25f, y + s * 0.3f), ImVec2(x + s * 0.75f, y + s * 0.88f), c, 2, 0, s * 0.08f); }
    else if (n == "search") { d->AddCircle(ImVec2(cx - s * 0.08f, cy - s * 0.08f), s * 0.25f, c, 20, s * 0.09f); d->AddLine(ImVec2(cx + s * 0.11f, cy + s * 0.11f), ImVec2(cx + s * 0.34f, cy + s * 0.34f), c, s * 0.11f); }
    else if (n == "copy") { d->AddRect(ImVec2(x + s * 0.32f, y + s * 0.32f), ImVec2(x + s * 0.86f, y + s * 0.86f), c, 2.0f, 0, s * 0.085f); d->AddLine(ImVec2(x + s * 0.15f, y + s * 0.68f), ImVec2(x + s * 0.15f, y + s * 0.15f), c, s * 0.085f); d->AddLine(ImVec2(x + s * 0.11f, y + s * 0.15f), ImVec2(x + s * 0.68f, y + s * 0.15f), c, s * 0.085f); }
    else if (n == "focus") {
        for (int i = 0; i < 4; i++) { const float h = i % 2 ? 1.0f : -1.0f, v = i / 2 ? 1.0f : -1.0f, o = s * 0.36f, l = s * 0.2f; const ImVec2 p[] = {{cx + h * o, cy + v * (o - l)}, {cx + h * o, cy + v * o}, {cx + h * (o - l), cy + v * o}}; d->AddPolyline(p, 3, c, 0, s * 0.09f); }
        d->AddCircleFilled(ImVec2(cx, cy), s * 0.11f, c);
    }
    else if (n == "gear") {
        d->AddCircle(ImVec2(cx, cy), s * 0.22f, c, 20, s * 0.12f);
        for (int i = 0; i < 8; i++) { const float a = 0.785398f * (float)i, u = std::cos(a), v = std::sin(a); d->AddLine(ImVec2(cx + u * s * 0.27f, cy + v * s * 0.27f), ImVec2(cx + u * s * 0.4f, cy + v * s * 0.4f), c, s * 0.12f); }
    }
    else if (n == "close") { d->AddLine(ImVec2(x + s * 0.22f, y + s * 0.22f), ImVec2(x + s * 0.78f, y + s * 0.78f), c, s * 0.1f); d->AddLine(ImVec2(x + s * 0.78f, y + s * 0.22f), ImVec2(x + s * 0.22f, y + s * 0.78f), c, s * 0.1f); }
    else if (n == "back") { d->AddLine(ImVec2(x + s * 0.65f, y + s * 0.18f), ImVec2(x + s * 0.32f, y + s * 0.5f), c, s * 0.1f); d->AddLine(ImVec2(x + s * 0.32f, y + s * 0.5f), ImVec2(x + s * 0.65f, y + s * 0.82f), c, s * 0.1f); }
    else if (n == "save") { d->AddRect(ImVec2(x + s * 0.15f, y + s * 0.15f), ImVec2(x + s * 0.85f, y + s * 0.85f), c, 2, 0, s * 0.08f); d->AddRectFilled(ImVec2(x + s * 0.32f, y + s * 0.15f), ImVec2(x + s * 0.68f, y + s * 0.38f), c); d->AddRectFilled(ImVec2(x + s * 0.3f, y + s * 0.55f), ImVec2(x + s * 0.7f, y + s * 0.85f), c); }
    else if (n == "import") { d->AddLine(ImVec2(cx, y + s * 0.1f), ImVec2(cx, y + s * 0.55f), c, s * 0.09f); d->AddTriangleFilled(ImVec2(cx - s * 0.2f, y + s * 0.42f), ImVec2(cx + s * 0.2f, y + s * 0.42f), ImVec2(cx, y + s * 0.68f), c); d->AddLine(ImVec2(x + s * 0.15f, y + s * 0.86f), ImVec2(x + s * 0.85f, y + s * 0.86f), c, s * 0.09f); }
    else if (n == "console") { d->AddRect(ImVec2(x + s * 0.08f, y + s * 0.16f), ImVec2(x + s * 0.92f, y + s * 0.84f), c, 3, 0, s * 0.07f); d->AddLine(ImVec2(x + s * 0.24f, y + s * 0.36f), ImVec2(x + s * 0.42f, y + s * 0.5f), c, s * 0.08f); d->AddLine(ImVec2(x + s * 0.42f, y + s * 0.5f), ImVec2(x + s * 0.24f, y + s * 0.64f), c, s * 0.08f); d->AddLine(ImVec2(x + s * 0.5f, y + s * 0.66f), ImVec2(x + s * 0.74f, y + s * 0.66f), c, s * 0.08f); }
    else if (n == "camera") { d->AddRectFilled(ImVec2(x + s * 0.1f, y + s * 0.3f), ImVec2(x + s * 0.64f, y + s * 0.74f), c, 3); d->AddTriangleFilled(ImVec2(x + s * 0.66f, y + s * 0.52f), ImVec2(x + s * 0.9f, y + s * 0.34f), ImVec2(x + s * 0.9f, y + s * 0.7f), c); }
    else if (n == "film") { d->AddRect(ImVec2(x + s * 0.14f, y + s * 0.2f), ImVec2(x + s * 0.86f, y + s * 0.8f), c, 2, 0, s * 0.07f); for (int i = 0; i < 4; i++) for (int k = 0; k < 2; k++) { const ImVec2 q(x + s * (0.24f + 0.17f * i), y + s * (k ? 0.68f : 0.32f)); d->AddRectFilled(ImVec2(q.x - s * 0.04f, q.y - s * 0.04f), ImVec2(q.x + s * 0.04f, q.y + s * 0.04f), c); } }
    else if (n == "key") d->AddQuadFilled(ImVec2(cx, cy - r * 0.8f), ImVec2(cx + r * 0.8f, cy), ImVec2(cx, cy + r * 0.8f), ImVec2(cx - r * 0.8f, cy), c);
    else if (n == "record") d->AddCircleFilled(ImVec2(cx, cy), r * 0.72f, IM_COL32(236, 66, 60, 255));
    else if (n == "first") { d->AddRectFilled(ImVec2(x + s * 0.24f, y + s * 0.24f), ImVec2(x + s * 0.34f, y + s * 0.76f), c); d->AddTriangleFilled(ImVec2(x + s * 0.78f, y + s * 0.22f), ImVec2(x + s * 0.78f, y + s * 0.78f), ImVec2(x + s * 0.38f, cy), c); }
    else if (n == "keyback" || n == "keynext") { const float m = n == "keynext" ? 1.0f : -1.0f; d->AddQuadFilled(ImVec2(cx + m * r * 0.55f, cy - r * 0.5f), ImVec2(cx + m * r * 0.55f + r * 0.5f, cy), ImVec2(cx + m * r * 0.55f, cy + r * 0.5f), ImVec2(cx + m * r * 0.55f - r * 0.5f, cy), c); d->AddTriangleFilled(ImVec2(cx - m * r * 0.9f, cy - r * 0.65f), ImVec2(cx - m * r * 0.9f, cy + r * 0.65f), ImVec2(cx - m * r * 0.05f, cy), c); }
    else if (n == "loop") { d->PathArcTo(ImVec2(cx, cy), r * 0.8f, -0.4f, 4.9f, 20); d->PathStroke(c, 0, s * 0.08f); const ImVec2 e(cx + std::cos(-0.4f) * r * 0.8f, cy + std::sin(-0.4f) * r * 0.8f); d->AddTriangleFilled(ImVec2(e.x - s * 0.14f, e.y + s * 0.02f), ImVec2(e.x + s * 0.12f, e.y + s * 0.02f), ImVec2(e.x + s * 0.01f, e.y - s * 0.18f), c); }
    else if (n == "curve") { d->AddBezierCubic(ImVec2(x + s * 0.12f, y + s * 0.8f), ImVec2(x + s * 0.55f, y + s * 0.8f), ImVec2(x + s * 0.45f, y + s * 0.2f), ImVec2(x + s * 0.88f, y + s * 0.2f), c, s * 0.08f); d->AddCircleFilled(ImVec2(x + s * 0.12f, y + s * 0.8f), s * 0.09f, c); d->AddCircleFilled(ImVec2(x + s * 0.88f, y + s * 0.2f), s * 0.09f, c); }
    else if (n == "lock") { d->AddRectFilled(ImVec2(x + s * 0.22f, y + s * 0.46f), ImVec2(x + s * 0.78f, y + s * 0.86f), c, 2); d->PathArcTo(ImVec2(cx, y + s * 0.44f), s * 0.18f, -3.1415927f, 0, 10); d->PathStroke(c, 0, s * 0.09f); }
    else if (n == "empty") d->AddCircle(ImVec2(cx, cy), r * 0.5f, c, 12, 1.4f);
    else d->AddCircleFilled(ImVec2(cx, cy), r * 0.4f, c);
}

bool button(const char* id, const char* kind, bool active, const char* tip, float size) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(id, ImVec2(size, size));
    bool hov = ImGui::IsItemHovered();
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (active) d->AddRectFilled(p, ImVec2(p.x + size, p.y + size), accent32(hov ? 70 : 50), 5);
    else if (hov) d->AddRectFilled(p, ImVec2(p.x + size, p.y + size), IM_COL32(255, 255, 255, 28), 4);
    draw(kind, p.x + size * 0.12f, p.y + size * 0.12f, size * 0.76f, active ? accent32(255, 0.2f) : IM_COL32(210, 214, 220, 255));
    if (hov && tip && *tip) ImGui::SetTooltip("%s", T(tip));
    return pressed;
}

}  // namespace icons

// ====================================================================== core

void applyTheme(bool phone) {
    fingers = phone;
    // Graphite panels with one warm accent, close to the layout people know from Unity
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowPadding = ImVec2(10, 8);
    st.FramePadding = ImVec2(8, 5);
    st.ItemSpacing = ImVec2(8, 6);
    st.ItemInnerSpacing = ImVec2(6, 4);
    st.IndentSpacing = 16;
    st.ScrollbarSize = 11;
    st.GrabMinSize = 5;
    st.WindowRounding = 0; st.ChildRounding = 6; st.FrameRounding = 5; st.PopupRounding = 8;
    st.ScrollbarRounding = 6; st.GrabRounding = 3; st.TabRounding = 5;
    st.WindowBorderSize = 0; st.FrameBorderSize = 0; st.TabBorderSize = 0; st.PopupBorderSize = 1;
    st.TabBarOverlineSize = 2;
    st.WindowMenuButtonPosition = ImGuiDir_None;
    st.DockingSeparatorSize = 3;
    if (phone) { st.WindowPadding = ImVec2(12, 10); st.FramePadding = ImVec2(9, 8); st.ItemSpacing = ImVec2(8, 8); st.ScrollbarSize = 5; st.GrabMinSize = 16; st.FrameRounding = 7; st.ChildRounding = 8; st.TouchExtraPadding = ImVec2(3, 3); }
    ImVec4* c = st.Colors;
    auto g = [](float v, float a = 1) { return ImVec4(v * 0.93f, v, v * 1.13f, a); };
    for (const Accent& a : ACCENTS) if (settings()["accent"].str("Orange") == a.name) accentNow = a;
    const ImVec4 accent = accentVec(), accentHi = accentVec(1, 0.18f);
    c[ImGuiCol_Text] = ImVec4(0.88f, 0.89f, 0.91f, 1);
    c[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.52f, 0.55f, 1);
    c[ImGuiCol_WindowBg] = g(0.128f);
    c[ImGuiCol_ChildBg] = g(0.128f, 0);
    c[ImGuiCol_PopupBg] = g(0.115f, 0.99f);
    c[ImGuiCol_Border] = g(0.2f);
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = g(0.072f);
    c[ImGuiCol_FrameBgHovered] = g(0.115f);
    c[ImGuiCol_FrameBgActive] = g(0.14f);
    c[ImGuiCol_TitleBg] = g(0.095f);
    c[ImGuiCol_TitleBgActive] = g(0.095f);
    c[ImGuiCol_TitleBgCollapsed] = g(0.095f);
    c[ImGuiCol_MenuBarBg] = g(0.095f);
    c[ImGuiCol_ScrollbarBg] = g(0.09f, 0.6f);
    c[ImGuiCol_ScrollbarGrab] = g(0.26f);
    c[ImGuiCol_ScrollbarGrabHovered] = g(0.33f);
    c[ImGuiCol_ScrollbarGrabActive] = g(0.40f);
    c[ImGuiCol_CheckMark] = accentHi;
    c[ImGuiCol_SliderGrab] = accent;
    c[ImGuiCol_SliderGrabActive] = accentHi;
    c[ImGuiCol_Button] = g(0.185f);
    c[ImGuiCol_ButtonHovered] = g(0.24f);
    c[ImGuiCol_ButtonActive] = ImVec4(accent.x, accent.y, accent.z, 0.75f);
    c[ImGuiCol_Header] = g(0.2f);
    c[ImGuiCol_HeaderHovered] = g(0.2f);
    c[ImGuiCol_HeaderActive] = g(0.26f);
    c[ImGuiCol_Separator] = g(0.095f);
    c[ImGuiCol_SeparatorHovered] = accent;
    c[ImGuiCol_SeparatorActive] = accentHi;
    c[ImGuiCol_ResizeGrip] = g(0.2f, 0.4f);
    c[ImGuiCol_ResizeGripHovered] = accent;
    c[ImGuiCol_ResizeGripActive] = accentHi;
    c[ImGuiCol_Tab] = g(0.095f);
    c[ImGuiCol_TabHovered] = g(0.18f);
    c[ImGuiCol_TabSelected] = g(0.128f);
    c[ImGuiCol_TabSelectedOverline] = accent;
    c[ImGuiCol_TabDimmed] = g(0.095f);
    c[ImGuiCol_TabDimmedSelected] = g(0.128f);
    c[ImGuiCol_TabDimmedSelectedOverline] = ImVec4(accent.x, accent.y, accent.z, 0.45f);
    c[ImGuiCol_DockingPreview] = ImVec4(accent.x, accent.y, accent.z, 0.6f);
    c[ImGuiCol_DockingEmptyBg] = g(0.08f);
    c[ImGuiCol_TableHeaderBg] = g(0.17f);
    c[ImGuiCol_TableBorderStrong] = g(0.095f);
    c[ImGuiCol_TableBorderLight] = g(0.12f);
    c[ImGuiCol_TableRowBgAlt] = g(1, 0.025f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(accent.x, accent.y, accent.z, 0.45f);
    c[ImGuiCol_DragDropTarget] = ImVec4(1, 0.7f, 0.1f, 1);
    c[ImGuiCol_NavCursor] = accent;
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.55f);
}

namespace {

const char* SHAPES[] = {"cube", "sphere", "plane", "cylinder", "cone", "pyramid", "disc", "torus", "capsule", "water", "decal"};
const char* SHAPE_NAMES[] = {"Cube", "Sphere", "Plane", "Cylinder", "Cone", "Pyramid", "Disc", "Torus", "Capsule"};             // water has a menu item of its own

}  // namespace

static TextEditor::AutoCompleteConfig* suggestions = nullptr;

Editor::Editor(Shell& sh, gpu::Device& d, std::string p) : shell(sh), dev(d), path(std::move(p)), renderer(d) {
    if (shell.phone) { gizmoMode = 1; renderer.phone = true; }
    applyTheme(shell.phone);
    loadSettings();
    std::string err;
    if (!path.empty() && !project::load(path, proj, err)) { log("Error: " + err); path.clear(); }
    settingsPage = std::make_unique<SettingsPage>();
    if (path.empty() && proj.isNull()) proj = project::create("New project");
    sceneName = proj["settings"]["start_scene"].str("main");
    code = std::make_unique<TextEditor>();
    TextEditor::RegisterLanguage("VX", [] { return vxlang::definition(); }, {".vx"});
    code->SetLanguage(TextEditor::LookupLanguage("VX"));
    code->SetInsertSpacesOnTabs(true);
    code->SetShowMatchingBrackets(true);
    static TextEditor::AutoCompleteConfig ac;
    suggestions = &ac;
    ac.triggerDelay = std::chrono::milliseconds(120);
    ac.triggerOnTyping = true;
    ac.triggerCodePoints = ".";
    ac.suggestionWidth = 64;
    ac.noSuggestionsLabel = T("No suggestions");
    ac.userData = code.get();
    ac.callback = [](TextEditor::AutoCompleteState& st) { vxlang::complete(st, (TextEditor*)st.userData); };
    code->SetAutoCompleteConfig(&ac);
    loadSettings();
    edit = std::make_unique<Engine>();
    stampFile();
    findCopy();
    setUndoBase();
    openScript(proj["scripts"].has("main.vx") ? "main.vx" : (proj["scripts"].size() ? proj["scripts"].fields()[0].first : "main.vx"));
    setTitle();
    sound = std::make_unique<audio::Device>();
    renderer.patient = false;
    load([this] { enter(); });
    if (!shell.phone) log(T("VX Engine is ready. All shortcuts are listed in Help → Keyboard and mouse."));
}

Editor::~Editor() {
    loading.reset();
    saveSettings();
    dev.wait();
    filmDrop();
    dropThumbs();
    for (Target* t : {&sceneRT, &gameRT, &filmRT}) { renderer.drop(t->view); if (t->color) dev.destroy(t->color); }
    for (gpu::Texture* t : old) dev.destroy(t);
    renderer.drop(editAssets);
    renderer.drop(playAssets);
}

void Editor::dropThumbs() {
    for (auto& [k, t] : thumbs) if (t.tex) old.push_back(t.tex);
    thumbs.clear();
}

void Editor::between() {
    for (gpu::Texture* t : old) dev.destroy(t);
    old.clear();
    if (loading) return;
    keepThumbs();
    filmWork();
    if (wantPicture && !play && !scriptOnly()) makePicture(sceneRT);
    wantPicture = false;
    if (gamePicture > 0 && play && --gamePicture == 0 && scriptOnly()) makePicture(gameRT);
    if (wantShot && sceneRT.color) {
        std::vector<uint8_t> px;
        const std::string n = "screenshot_" + std::to_string(std::time(nullptr)) + ".png";
        if (dev.read(sceneRT.color, px) && writePng(n, sceneRT.w, sceneRT.h, px.data(), false)) status(T("Saved ") + n);
    }
    wantShot = false;
    if (!dev.instead.empty()) { log("Graphics: " + std::string(gpu::apiName(dev.api())) + " (" + dev.instead + ")"); dev.instead.clear(); }
    for (auto& m : dev.messages) log("Graphics: " + m);
    dev.messages.clear();
}

/** The picture of the project for the first screen, 960 pixels wide: the scene view, or the game when a script builds everything. */
void Editor::makePicture(const Target& from) {
    std::vector<uint8_t> px;
    if (path.empty() || !from.color || !dev.read(from.color, px)) return;
    const int w = 960, h = 540, sw = std::min(from.w, from.h * 16 / 9), sh = sw * 9 / 16, x0 = (from.w - sw) / 2, y0 = (from.h - sh) / 2;
    if (sw < 16 || sh < 9) return;
    std::vector<uint8_t> out((size_t)w * h * 4, 255);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const int ax = x0 + x * sw / w, bx = std::max(ax + 1, x0 + (x + 1) * sw / w), ay = y0 + y * sh / h, by = std::max(ay + 1, y0 + (y + 1) * sh / h);
        int sum[3] = {}, n = 0;
        for (int v = ay; v < by; v++) for (int u = ax; u < bx; u++, n++) for (int c = 0; c < 3; c++) sum[c] += px[((size_t)v * (size_t)from.w + (size_t)u) * 4 + (size_t)c];
        for (int c = 0; c < 3; c++) out[((size_t)y * w + (size_t)x) * 4 + (size_t)c] = (uint8_t)(sum[c] / n);
    }
    std::error_code ec;
    const fs::path p = fs::u8path(path), dir = p.parent_path() / ".vx";
    fs::create_directories(dir, ec);
    writePng(utf8(dir / (utf8(p.stem()) + ".png")), w, h, out.data(), false);
}

void Editor::log(const std::string& s) {
    console.push_back(s);
    fprintf(stderr, "%s\n", s.c_str());
    if (console.size() > 1000) console.erase(console.begin());
}

void Editor::status(const std::string& s) {
    statusMsg = s;
    statusTime = 4;
    log(s);
}

void Editor::setTitle() {
    std::string t = "VX Engine – " + proj["name"].str("project") + " – " + sceneName + (path.empty() ? "" : " (" + fs::path(path).filename().string() + ")") + (dirty ? " *" : "");
    shell.title(t);
}

AssetReader Editor::reader() const {
    if (path.empty()) return {};
    return project::folderReader(path);
}

Json& Editor::sceneJson() { return project::scene(proj, sceneName); }

Json* Editor::selEntity() { return project::entity(proj, selected, sceneName); }

/** The view begins where the camera of the game is. */
void Editor::viewFromGame() {
    const Json& c = sceneJson()["environment"]["camera"];
    if (c["pos"].size() != 3 || c["target"].size() != 3) return;
    const V3 p((float)c["pos"][0].num(), (float)c["pos"][1].num(), (float)c["pos"][2].num()), t((float)c["target"][0].num(), (float)c["target"][1].num(), (float)c["target"][2].num());
    const V3 d = (t - p).norm();
    if (d.len() < 0.5f) return;
    camEye = p;
    yaw = std::atan2(d.x, d.z);
    pitch = std::asin(std::clamp(d.y, -1.0f, 1.0f));
    pivotDist = std::clamp((t - p).len(), 2.0f, 40.0f);
}

void Editor::rebuild() {
    changes++;
    renderer.renew(editAssets);
    const auto before = std::move(edit);                    // what it has read stays until the new one took it over
    edit = std::make_unique<Engine>();
    edit->setAssetReader(reader());
    edit->setEditorOverlay(true);
    std::string e = edit->loadProject(proj, true, sceneName);
    if (!e.empty()) log("Scene: " + e);
    for (auto& l : edit->log()) log(l);
    edit->setSelected(selected, also);
}

void Editor::snapshot() {
    // in the section "Film" the scene shows a moment of the film: that is not what the project says
    const bool posed = filmUnpose();
    if (posed && room->stale) { room->film = film::Film::parse(filmJson()); room->stale = false; }
    keepStep();
    if (posed) filmPose();
}

void Editor::keepStep() {
    if (proj.same(undoTree)) return;
    std::string now = proj.dump();
    changes++;
    undo.push_back(stepTo(now, undoBase()));
    while (undo.size() > undoSteps) undo.erase(undo.begin());
    redo.clear();
    undoTree = proj;
    undoText = std::move(now); undoWritten = true;
    dirty = true;
    setTitle();
}

void Editor::keepWhenIdle(bool changed) {
    touched |= changed;
    if (ImGui::IsAnyItemActive() || (!touched && ImGui::GetTime() - lookedAt < 1)) return;
    touched = false;
    lookedAt = ImGui::GetTime();
    snapshot();
}

void Editor::doUndo() { stepBack(undo, redo, T("Undone")); }
void Editor::doRedo() { stepBack(redo, undo, T("Redone")); }

void Editor::stepBack(std::vector<Change>& from, std::vector<Change>& to, const char* say) {
    if (from.empty() || play) return;
    if (&from == &undo) snapshot();                               // what was not a step yet becomes one
    if (from.empty()) return;
    const std::string then = taken(undoBase(), from.back());
    from.pop_back();
    to.push_back(stepTo(then, undoBase()));
    const Json was = std::move(proj);
    proj = Json::parse(then);
    if (room) filmChanged();
    undoTree = proj;
    undoText = then; undoWritten = true;
    dirty = true;
    const bool sceneGone = !proj["scenes"].has(sceneName);
    if (sceneGone) sceneName = proj["settings"]["start_scene"].str("main");
    if (sceneGone || filmOn()) rebuild(); else refresh(was);
    if (selected && !selEntity()) select(0);
    if (!was["scripts"].same(proj["scripts"]) || !proj["scripts"].has(codeFile)) openScript(codeFile);
    setTitle();
    status(say);
}

void Editor::saveProject(const std::string& p) {
    std::string err;
    if (project::kind(proj).empty()) { const bool same = proj.same(undoTree); project::setKind(proj, filmOn() ? "film" : "game"); if (same) setUndoBase(); }          // an undo went back to before it was asked
    if (project::save(p, proj, err)) {
        bool moved = p != path;
        dropCopy();
        path = p;
        stampFile();
        dirty = false;
        wantPicture = true;
        status(T("Saved ") + fs::path(p).filename().string());
        setTitle();
        if (moved) { rebuild(); assetScanAt = -10; }
    } else status(T("Error while saving: ") + err);
}

void Editor::openProject(const std::string& p) {
    Json np;
    std::string err;
    if (!project::load(p, np, err)) { status(T("Error: ") + err); return; }
    stopPlay();
    filmUnpose();
    if (filmOn()) showFilm(false);
    filmDrop();
    proj = np;
    path = p;
    stampFile();
    sceneName = proj["settings"]["start_scene"].str("main");
    selected = 0;
    undo.clear(); redo.clear();
    setUndoBase();
    dirty = false;
    dropThumbs();
    assetScanAt = -10;
    openScript(proj["scripts"].has("main.vx") ? "main.vx" : (proj["scripts"].size() ? proj["scripts"].fields()[0].first : "main.vx"));
    setTitle();
    findCopy();
    status(T("Opened ") + fs::path(p).filename().string());
    load([this] { enter(); });
}

/** The scene is made for what the project is, a game or a film; the other half of the editor is not even there. One without a kind is asked for it. */
void Editor::enter() {
    viewFromGame();
    const std::string k = project::kind(proj);
    if (k == "film") showFilm(true); else rebuild();
    askKind = k.empty();
}

/** From now on it is this. Nothing is taken out of the project. */
void Editor::becomes(const std::string& kind) {
    if (play) stopPlay();
    project::setKind(proj, kind);
    snapshot();
    if (kind == "film") {
        renderer.drop(gameRT.view);                                          // the memory of the game window
        if (gameRT.color) dev.destroy(gameRT.color);
        gameRT.color = nullptr;
        gameRT.w = gameRT.h = 0;
        showFilm(true);
    } else {
        if (filmOn()) showFilm(false);
        filmDrop();
        renderer.drop(filmRT.view);
        if (filmRT.color) dev.destroy(filmRT.color);
        filmRT.color = nullptr;
        filmRT.w = filmRT.h = 0;
    }
    status(kind == "film" ? T("Project type changed to film") : T("Project type changed to game"));
}

void Editor::kindDialog() {
    if (askKind) { askKind = false; if (project::kind(proj).empty()) ImGui::OpenPopup("Select project type"); }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Select project type", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const float w = std::min(460.0f, ImGui::GetMainViewport()->Size.x - 60);
        const bool film = project::likelyKind(proj) == "film";
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
        ImGui::TextUnformatted("Each project is either a game or a film, and only the required components are loaded. Select the type of this project.");
        ImGui::Dummy(ImVec2(0, 6));
        for (int i = 0; i < 2; i++) {
            const bool f = (i == 0) == film;                                 // what it looks like comes first
            if (i == 0) ImGui::PushStyleColor(ImGuiCol_Button, accentVec(0.55f));
            if (ImGui::Button(f ? L("Film or animation project") : L("Game project"), ImVec2(w, shell.phone ? 46 : 36))) { becomes(f ? "film" : "game"); ImGui::CloseCurrentPopup(); }
            if (i == 0) ImGui::PopStyleColor();
            ImGui::TextDisabled("%s", f ? T("Cameras, timeline and video rendering") : T("Scripts, physics and export of the finished game"));
            ImGui::Dummy(ImVec2(0, 4));
        }
        ImGui::TextDisabled("%s", T("No data is lost. The type can be changed later in the File menu."));
        ImGui::PopTextWrapPos();
        ImGui::EndPopup();
    }
    if (askOtherKind) { askOtherKind = false; ImGui::OpenPopup("Change project type"); }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Change project type", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const float w = std::min(460.0f, ImGui::GetMainViewport()->Size.x - 60);
        const bool toFilm = !filmOn();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
        ImGui::TextUnformatted(toFilm ? T("A film project provides cameras and a timeline. Scripts and blueprints remain in the file, but are hidden and do not run.")
                                      : T("A game project provides scripts, game execution and export. Films remain in the file and can be played with play_film()."));
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, 6));
        if (ImGui::Button(toFilm ? L("Convert to film") : L("Convert to game"), ImVec2(200, 0))) { becomes(toFilm ? "film" : "game"); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Editor::stampFile() {
    std::error_code ec;
    fileSeen = path.empty() ? fs::file_time_type{} : fs::last_write_time(fs::u8path(path), ec);
}

/** Once in a second: did somebody else write the project? What is not changed here is simply read again. */
void Editor::lookAtFile() {
    if (path.empty() || ImGui::GetTime() - fileLooked < 1 || (room && room->maker)) return;
    fileLooked = ImGui::GetTime();
    std::error_code ec;
    const auto now = fs::last_write_time(fs::u8path(path), ec);
    if (ec || now == fileSeen) return;
    if (ImGui::IsAnyItemActive() || play) return;                 // not in the middle of something
    fileSeen = now;
    if (dirty) { askOther = true; return; }
    Json np;
    std::string err;
    if (!project::load(path, np, err)) return;                    // it is being written: the next time
    if (np.same(undoTree)) return;
    // a step that can be undone
    const int keep = selected;
    proj = np;
    if (!proj["scenes"].has(sceneName)) sceneName = proj["settings"]["start_scene"].str("main");
    if (room) filmChanged();
    keepStep();
    dirty = false;
    assetScanAt = -10;
    rebuild();
    select(project::entity(proj, keep, sceneName) ? keep : 0);
    openScript(proj["scripts"].has(codeFile) ? codeFile : "main.vx");
    setTitle();
    status(T("The project was changed by another program and has been reloaded"));
}

/** Does it now, or after the question whether to save. */
void Editor::ask(std::function<void()> then) {
    stopPlay();
    if (dirty && shell.phone && !path.empty()) saveProject(path);
    if (!dirty) { then(); return; }
    afterAsk = std::move(then);
    askLeave = true;
}
void Editor::leave() { ask([this] { toHub = true; }); }

std::string Editor::copyFile() const {
    if (path.empty()) return "";
    const fs::path p = fs::u8path(path);
    return utf8(p.parent_path() / ".vx" / (utf8(p.stem()) + ".autosave.vxp"));
}

/** From time to time what is not saved goes into a copy beside the project; the file of the user is never touched. */
void Editor::keepCopy() {
    const double every = settings()["autosave"].num(3) * 60, now = ImGui::GetTime();
    if (every <= 0 || !dirty || path.empty() || now - copiedAt < every) return;
    if (copying.valid() && copying.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    copiedAt = now;
    if (copied == undoBase()) return;
    copied = undoBase();
    copying = std::async(std::launch::async, [to = copyFile(), text = undoBase()] {
        std::error_code ec;
        const fs::path p = fs::u8path(to), part = fs::u8path(to + ".part");
        fs::create_directories(p.parent_path(), ec);
        std::ofstream f(part, std::ios::binary | std::ios::trunc);
        f << text;
        f.close();
        if (f) fs::rename(part, p, ec); else fs::remove(part, ec);
    });
}
void Editor::dropCopy() {
    if (copying.valid()) copying.wait();
    std::error_code ec;
    if (!path.empty()) fs::remove(fs::u8path(copyFile()), ec);
    copied.clear();
    copiedAt = ImGui::GetTime();
}
/** A copy that is still there and newer than the project: the program did not end as it should. */
void Editor::findCopy() {
    copiedAt = ImGui::GetTime();
    copied.clear();
    std::error_code ec;
    if (path.empty()) return;
    const auto c = fs::last_write_time(fs::u8path(copyFile()), ec);
    if (ec) return;
    const auto p = fs::last_write_time(fs::u8path(path), ec);
    askCopy = !ec && c > p;
    if (!askCopy) fs::remove(fs::u8path(copyFile()), ec);
}

void Editor::newProject() {
    stopPlay();
    if (filmOn()) showFilm(false);
    filmDrop();
    proj = project::create("New project");
    path.clear();
    sceneName = "main";
    askKind = true;
    selected = 0;
    undo.clear(); redo.clear();
    setUndoBase();
    dirty = false;
    assetScanAt = -10;
    openScript("main.vx");
    rebuild();
    setTitle();
}

bool Editor::scriptOnly() { return project::scene(proj, sceneName)["entities"].size() == 0 && proj["scripts"].size() > 0; }

void Editor::startPlay() {
    if (play) return;
    if (filmOn()) { status(T("This project is a film. It can be converted to a game in the File menu")); return; }
    if (dirty && !path.empty() && settings()["save_before_play"].boolean(false)) saveProject(path);
    const Json checked = project::check(proj);
    for (auto& [name, err] : checked.fields())
        if (!err.str().empty()) { status(T("Error in ") + name + ": " + err.str()); openScript(name); return; }
    renderer.renew(playAssets);
    play = std::make_unique<Engine>();
    play->setTouchUi(false);
    play->traceVisual(true);
    play->setAssetReader(reader());
    play->developing = true;
    play->setSaves(savesFolder(exporter::Options::of(proj).package));
    play->setDownloads(savesFolder(exporter::Options::of(proj).package) + "/downloads", [](const std::string& u, std::string& o, uint64_t m) { return fetch(u, o, m); });
    std::string e = play->loadProject(proj, false, sceneName);
    if (!e.empty()) log("Error: " + e);
    sound->open(&play->mixer());
    paused = false;
    gamePicture = 90;
    status(T("▶ The game is running (Esc or Ctrl+P – stop)"));
    ImGui::SetWindowFocus("Game");
}

void Editor::stopPlay() {
    if (!play) return;
    sound->close();
    if (float x, y; shell.hold) shell.hold(false, x, y);
    play.reset();
    paused = false;
    status(T("■ Stopped – the scene has been restored to its editor state"));
    ImGui::SetWindowFocus("Scene");
}

void Editor::addEntity(Json e, bool atPivot) {
    if (play) return;
    if (atPivot) {
        V3 p = pivot();
        float y = e["shape"].str() == "plane" ? 0.0f : (float)e["pos"][1].num(1);
        Json pos = Json::array();
        pos.push(std::round(p.x * 2) / 2); pos.push(y); pos.push(std::round(p.z * 2) / 2);
        e.set("pos", pos);
    }
    int id = (int)e["id"].num();
    sceneJson().ref("entities").push(e);
    edit->addEntityJson(e);
    select(id);
    snapshot();
}

void Editor::makePrefab(int id) {
    Json pf = project::makePrefab(proj, id, sceneName);
    if (!pf.isObj()) return;
    std::string n = pf["entities"][0]["name"].str("Prefab");
    proj.ref("prefabs").set(n, pf);
    if (Json* e = project::entity(proj, id, sceneName)) e->set("prefab", n);
    snapshot();
    assetScanAt = -10;
    status(T("Created prefab \"") + n + T("\" (Project → Prefabs, in a script: spawn_prefab(\"") + n + "\", x, y, z))");
}

void Editor::focusSelected() {
    Json* e = selEntity();
    if (!e) return;
    const Json& p = (*e)["pos"];
    V3 c((float)p[0].num(), (float)p[1].num(), (float)p[2].num());
    float s = std::max({(float)(*e)["scale"][0].num(1), (float)(*e)["scale"][1].num(1), (float)(*e)["scale"][2].num(1)});
    if (!(*e)["model"].str().empty()) s = std::max(s * 60.0f, 2.0f) > 50 ? 4 : std::max(2.0f, s);
    pivotDist = std::max(3.0f, s * 3.0f);
    camEye = c - camFwd() * pivotDist;
}

void Editor::applySelected() {
    if (Json* e = selEntity()) {
        if (play) return;
        edit->applyEntityJson(selected, *e);
        changes++;
        dirty = touched = true;
    }
}

void Editor::switchScene(const std::string& name) {
    if (!proj["scenes"].has(name) || play) return;
    sceneName = name;
    select(0);
    rebuild();
    setTitle();
    status(T("Scene: ") + name);
}

std::vector<std::string> Editor::behavioursOf(const Json& e) {
    std::vector<std::string> out;
    const std::string& s = e["script"].str();
    for (size_t i = 0; i < s.size();) {
        size_t end = std::min(s.find(',', i), s.size()), a = i, b = end;
        while (a < b && s[a] == ' ') a++;
        while (b > a && s[b - 1] == ' ') b--;
        if (b > a) out.push_back(s.substr(a, b - a));
        i = end + 1;
    }
    return out;
}

void Editor::addBehaviour(Json& e, const std::string& cls) {
    const auto has = behavioursOf(e);
    if (std::find(has.begin(), has.end(), cls) == has.end()) e.set("script", has.empty() ? cls : e["script"].str() + ", " + cls);
}

std::vector<std::string> Editor::behaviourClasses() {
    std::vector<std::string> out;
    for (auto& [file, codeJ] : proj["scripts"].fields()) {
        const std::string& s = codeJ.str();
        size_t i = 0;
        while ((i = s.find("class ", i)) != std::string::npos) {
            if (i > 0 && s[i - 1] != '\n') { i += 6; continue; }
            size_t j = i + 6, k = j;
            while (k < s.size() && (std::isalnum((unsigned char)s[k]) || s[k] == '_')) k++;
            if (k > j) out.push_back(s.substr(j, k - j));
            i = k;
        }
    }
    for (auto& [name, g] : proj["graphs"].fields()) out.push_back(visual::className(name));
    return out;
}

void Editor::dropFiles(const std::vector<std::string>& files) {
    for (auto& f : files) {
        std::string ext = assets::ext(f);
        if (ext == "vxp") { openProject(f); return; }
        if (ext == "vxplugin") { installPlugin(f); continue; }
        if (isKeyFile(f)) { takeKeyFile(f, false); settingsPage->open(SettingsPage::Signing); showSettings = true; continue; }
        if (ext == "vx") {
            std::ifstream in(f, std::ios::binary);
            std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            std::string n = fs::path(f).filename().string();
            proj.ref("scripts").set(n, src);
            snapshot();
            openScript(n);
            status(T("Added the script ") + n);
            continue;
        }
        importFile(f, path.empty());
    }
}

// ====================================================================== main frame

static void defaultDock(ImGuiID dock) {
    ImGui::DockBuilderRemoveNode(dock);
    ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dock, ImGui::GetMainViewport()->WorkSize);
    ImGuiID left, right, bottom, center = dock;
    ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.17f, &left, &center);
    ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.25f, &right, &center);
    ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.30f, &bottom, &center);
    ImGui::DockBuilderDockWindow("Hierarchy", left);
    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow("World", right);
    ImGui::DockBuilderDockWindow("Project", bottom);
    ImGui::DockBuilderDockWindow("Library", bottom);
    ImGui::DockBuilderDockWindow("Console", bottom);
    ImGui::DockBuilderDockWindow("Animation", bottom);
    ImGui::DockBuilderDockWindow("Profiler", bottom);
    ImGui::DockBuilderDockWindow("Scene", center);
    ImGui::DockBuilderDockWindow("Game", center);
    ImGui::DockBuilderDockWindow("Scripts", center);
    ImGui::DockBuilderDockWindow("Graphs", center);
    ImGui::DockBuilderFinish(dock);
}

static void defaultFilmDock(ImGuiID dock) {
    ImGui::DockBuilderRemoveNode(dock);
    ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dock, ImGui::GetMainViewport()->WorkSize);
    ImGuiID left, right, bottom, center = dock;
    ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.36f, &bottom, &center);
    ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.16f, &left, &center);
    ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.27f, &right, &center);
    const auto put = [](const char* n, ImGuiID d) { ImGui::DockBuilderDockWindow((std::string("###") + n + "Film").c_str(), d); };
    put("Hierarchy", left);
    put("Film", right); put("Inspector", right); put("World", right);
    put("Timeline", bottom); put("Project", bottom); put("Library", bottom); put("Console", bottom);
    put("Scene", center);
    ImGui::DockBuilderFinish(dock);
}

bool Editor::panel(const char* name) {
    if (filmOn() && !shell.phone) return ImGui::Begin((std::string(T(name)) + "###" + name + "Film").c_str());
    if (!shell.phone) return ImGui::Begin(name);
    ImGui::SetNextWindowPos(sheetAt);
    ImGui::SetNextWindowSize(sheetSize);
    return ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                                     (!strcmp(name, "Scene") || !strcmp(name, "Game") ? ImGuiWindowFlags_NoBringToFrontOnFocus : 0));
}

void Editor::frame(float dt) {
    if (loadingFrame()) return;
    if (const char* todo = testFrame++ == 5 ? getenv("VXE_DO") : nullptr) {              // tests: select=ID, play, tab=NAME, separated by ;
        std::stringstream ss(todo);
        for (std::string w; std::getline(ss, w, ';');) {
            if (w.rfind("select=", 0) == 0) { select(std::atoi(w.c_str() + 7)); focusSelected(); }
            else if (w == "play") startPlay();
            else if (w == "stop") stopPlay();
            else if (w == "game") becomes("game");
            else if (w == "find") wantFinder = true;
            else if (w == "arrange") showArrange = true;
            else if (w == "check") showCheck = true;
            else if (w.rfind("sheet=", 0) == 0) sheet = w.substr(6);
            else if (w == "menu") drawer = true;
            else if (w == "all") { std::vector<int> ids; for (const Json& o : sceneJson()["entities"].items()) ids.push_back((int)o["id"].num()); selectThese(ids); }
            else if (w == "group") groupChosen();
            else if (w == "copy") copyChosen();
            else if (w == "paste") pasteObjects();
            else if (w == "undo") doUndo();
            else if (w == "redo") doRedo();
            else if (w == "ground") toGround(chosenTop());
            else if (w.rfind("more=", 0) == 0) select(std::atoi(w.c_str() + 5), true);
            else if (w.rfind("scatter=", 0) == 0) scatterCopies(std::atoi(w.c_str() + 8), 12, true, 0.7f, 1.3f, true);
            else if (w == "light") wantLight = true;
            else if (w == "build") showBuild = true;
            else if (w.rfind("lesson=", 0) == 0) startLesson(std::atoi(w.c_str() + 7));
            else if (w.rfind("step=", 0) == 0) { guide.step = std::atoi(w.c_str() + 5); guideBegin(); }
            else if (w == "film") { if (!filmOn()) becomes("film"); }
            else if (w.rfind("blend=", 0) == 0) bringFilm(w.substr(6));
            else if (w == "video") { if (!filmOn()) becomes("film"); room->showRender = true; }
            else if (w == "curves") { if (!filmOn()) becomes("film"); room->curves = true; }
            else if (w.rfind("time=", 0) == 0) { if (!filmOn()) becomes("film"); room->t = std::atof(w.c_str() + 5); }
            else if (w.rfind("settings=", 0) == 0) { settingsPage->open(std::atoi(w.c_str() + 9)); showSettings = true; }
            else if (w.rfind("tab=", 0) == 0) ImGui::SetWindowFocus(w.c_str() + 4);
            else if (w.rfind("graph=", 0) == 0) { graphFile = w.substr(6); ImGui::SetWindowFocus("Graphs"); }
        }
    }
    // a picture that was allowed to wait says nothing about how fast the phone is
    if (shell.phone && (shell.fingers || !shell.touches.empty() || ImGui::IsAnyMouseDown() || ImGui::GetIO().WantTextInput)) touchedAt = ImGui::GetTime();
    const bool waited = rested;
    rested = rest() > 0;
    // nor does one without the scene, under a menu as large as the screen
    const bool seen = !shell.phone || play || (!drawer && (sheet.empty() || sheet == "Hierarchy" || sheet == "World" || sheet == "Inspector" || sheet == "Film" || sheet == "Arrange"));
    if (!waited && seen) { frameTime += (dt - frameTime) * 0.05f; fps = 1 / std::max(frameTime, 1e-4f); }
    if (statusTime > 0) statusTime -= dt;
    if (!waited && seen) renderer.pace(dt, goal());
    bringing();
    if (!play) keepCopy();
    if ((settingsAge += dt) > 3) { settingsAge = 0; saveSettings(); }             // not only at the end: the program may end badly
    lookAtFile();
    if (assetNotesAt < ImGui::GetTime()) { assetNotesAt = ImGui::GetTime() + 1; for (const std::string& s : assets::takeNotes()) log(s); }
    // Space and Enter press the last button that was used, Play itself for one: never while the keyboard plays the game
    if (play && !paused && gameHasKeys) ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    else ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    gameHasKeys = false;                                                          // gameView() says so again
    shell.busy = play || exporting.valid() || (filmOn() && (room->playing || room->maker));
    if (startSoon > 0 && --startSoon == 0) startPlay();
    ImGuiIO& io = ImGui::GetIO();
    if (shell.phone) { phoneFrame(dt); return; }
    menuBar();
    toolbar();
    statusBar();
    // the game and the film have windows of their own; those of the other section wait
    ImGuiID dock, filmDock;
    {
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::SetNextWindowViewport(vp->ID);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0); ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("##sections", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
        ImGui::PopStyleVar(3);
        dock = ImGui::GetID("game"); filmDock = ImGui::GetID("film");
        ImGui::DockSpace(filmOn() ? dock : filmDock, ImVec2(0, 0), ImGuiDockNodeFlags_KeepAliveOnly);
        ImGui::DockSpace(filmOn() ? filmDock : dock);
        ImGui::End();
    }
    if (filmOn() && (layoutPending || !ImGui::DockBuilderGetNode(filmDock) || !ImGui::DockBuilderGetNode(filmDock)->IsSplitNode())) { defaultFilmDock(filmDock); layoutPending = false; focusScene = 3; }
    if (!filmOn() && !layoutPending && !layout) if (const ImGuiDockNode* n = ImGui::DockBuilderGetNode(dock); !n || (!n->IsSplitNode() && n->Windows.empty())) layoutPending = true;
    if (layoutPending || layout) {
        defaultDock(dock);
        layoutPending = false;
        layout = nullptr;
        focusScene = 3;
    }
    // global shortcuts
    if (!io.WantTextInput) {
        if (pressed("save")) { if (path.empty()) { std::string p = openFileDialog("VX project|*.vxp", true, "project.vxp"); if (!p.empty()) saveProject(p); } else saveProject(path); }
        if (pressed("undo")) doUndo();
        if (pressed("redo") || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) doRedo();
        if (pressed("duplicate") && selected) duplicateChosen();
        if (pressed("open")) { std::string p = openFileDialog("VX project|*.vxp|VX script|*.vx", false); if (!p.empty()) ask([this, p] { openProject(p); }); }
        if (pressed("new")) ask([this] { newProject(); });
        if (pressed("settings")) showSettings = true;
        if (pressed("find")) wantFinder = true;
        if (pressed("picture")) wantShot = true;
    }
    if (filmOn()) {
        filmBegin(dt);
        hierarchy();
        inspector();
        worldSettings();
        projectPanel();
        libraryPanel();
        consolePanel();
        filmPanel();
        sceneView(dt);
        timelinePanel();
        filmEnd();
        dialogs();
        filmDialogs();
        finder();
        arrangeWindow();
        checkWindow();
        guideFrame(dt);
        if (focusScene > 0 && --focusScene == 0) for (const char* n : {"Film", "Timeline", "Scene"}) filmShow(n);
        return;
    }
    if (pressed("play") || ImGui::IsKeyPressed(ImGuiKey_F5, false)) { if (play) stopPlay(); else startPlay(); }
    if (play && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { if (play->mouseLocked()) play->freeMouse(); else if (play->escapeQuits()) stopPlay(); }
    if (play && play->wantsQuit()) stopPlay();
    { Spent t{spentNow, "Hierarchy"}; hierarchy(); }
    { Spent t{spentNow, "Inspector"}; inspector(); }
    { Spent t{spentNow, "World"}; worldSettings(); }
    { Spent t{spentNow, "Project"}; projectPanel(); }
    libraryPanel();
    { Spent t{spentNow, "Console"}; consolePanel(); }
    animationPanel();
    profilerPanel();
    gameTicked = false;
    { Spent t{spentNow, "Thumbnails"}; thumbFrame(); }
    { Spent t{spentNow, "Scene"}; sceneView(dt); }
    { Spent t{spentNow, "Game"}; gameView(dt); }
    { Spent t{spentNow, "Scripts"}; scriptPanel(); }
    { Spent t{spentNow, "Graphs"}; graphPanel(); }
    dialogs();
    finder();
    arrangeWindow();
    checkWindow();
    guideFrame(dt);
    for (auto& [n, t] : spentNow) { float& x = spentAverage[n]; x += (t - x) * 0.08f; t = 0; }
    static const bool told = getenv("VXE_TIMES") != nullptr;
    if (static int every = 0; told && ++every % 20 == 0) { std::string l; for (auto& [n, t] : spentAverage) { char b[64]; snprintf(b, sizeof b, "%s %.2f  ", n.c_str(), (double)t); l += b; } fprintf(stderr, "%s\n", l.c_str()); }
    if (focusScene > 0 && --focusScene == 0) { ImGui::SetWindowFocus("Scene"); ImGui::SetWindowFocus("Project"); ImGui::SetWindowFocus("Inspector"); ImGui::SetWindowFocus("Scene"); }
}

// ====================================================================== menu and toolbar

void Editor::menuBar() {
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Back to the projects")) leave();
        ImGui::Separator();
        if (ImGui::MenuItem("New project", "Ctrl+N")) ask([this] { newProject(); });
        if (ImGui::MenuItem("Open project…", "Ctrl+O")) {
            std::string p = openFileDialog("VX project|*.vxp|VX script|*.vx", false);
            if (!p.empty()) ask([this, p] { openProject(p); });
            else { importPath = path; showImport = false; ImGui::OpenPopup("open_text"); }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Save", "Ctrl+S")) {
            if (path.empty()) { std::string p = openFileDialog("VX project|*.vxp", true, "project.vxp"); if (!p.empty()) saveProject(p); else saveProject((fs::current_path() / "project.vxp").string()); }
            else saveProject(path);
        }
        if (ImGui::MenuItem("Save as…")) {
            std::string p = openFileDialog("VX project|*.vxp", true, path.empty() ? "project.vxp" : path);
            if (!p.empty()) { if (assets::ext(p) != "vxp") p += ".vxp"; saveProject(p); }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Import asset…")) {
            std::string p = openFileDialog(IMPORT_FILES, false);
            if (!p.empty()) dropFiles({p}); else showImport = true;
        }
        if (ImGui::MenuItem("Import Blender animation…", nullptr, false, !play && !(room && room->maker))) if (const std::string p = openFileDialog("Blender|*.blend", false); !p.empty()) bringFilm(p);
        if (ImGui::MenuItem("Save scene image (PNG)", "F12")) {
            wantShot = true;
        }
        if (!filmOn() && ImGui::MenuItem("Export the game…")) showBuild = true;
        if (filmOn() && ImGui::MenuItem("Render video…")) room->showRender = true;
        if (ImGui::MenuItem(filmOn() ? L("Convert to game…") : L("Convert to film…"), nullptr, false, !play && !(room && room->maker))) askOtherKind = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Exit", "Alt+F4")) close();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", keysOf("undo"), false, !undo.empty() && !play)) doUndo();
        if (ImGui::MenuItem("Redo", keysOf("redo"), false, !redo.empty() && !play)) doRedo();
        ImGui::Separator();
        if (ImGui::MenuItem("Copy", keysOf("copy"), false, selected && !play)) copyChosen();
        if (ImGui::MenuItem("Cut", keysOf("cut"), false, selected && !play)) { copyChosen(); deleteThese(chosen()); }
        if (ImGui::MenuItem("Paste", keysOf("paste"), false, !play)) pasteObjects();
        if (ImGui::MenuItem("Duplicate", keysOf("duplicate"), false, selected && !play)) duplicateChosen();
        if (ImGui::MenuItem("Delete", keysOf("delete"), false, selected && !play)) deleteThese(chosen());
        ImGui::Separator();
        if (ImGui::MenuItem("Group", keysOf("group"), false, selected && !play)) groupChosen();
        if (ImGui::MenuItem("Ungroup objects", keysOf("ungroup"), false, selected && !play)) ungroupChosen();
        if (ImGui::MenuItem("Snap to ground", keysOf("ground"), false, selected && !play)) toGround(chosenTop());
        if (ImGui::MenuItem("Toggle visibility", keysOf("hide"), false, selected && !play)) hideChosen();
        if (ImGui::MenuItem("Toggle lock", keysOf("lock"), false, selected && !play)) lockChosen();
        if (ImGui::MenuItem("Arrange objects…", keysOf("arrange"), showArrange)) showArrange = !showArrange;
        if (ImGui::MenuItem("Select similar", nullptr, false, selected && !play)) selectAlike();
        if (ImGui::MenuItem("Validate scene", nullptr, showCheck, !play)) { showCheck = !showCheck; checkedAt = -1; }
        if (ImGui::MenuItem("Create prefab from selection", nullptr, false, selected && !play)) makePrefab(selected);
        ImGui::Separator();
        ImGui::MenuItem("Snap to grid", nullptr, &snap);
        ImGui::Separator();
        if (ImGui::MenuItem("Settings…", keysOf("settings"))) showSettings = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Object")) {
        if (ImGui::MenuItem("Empty object")) { Json e = project::newEntity(proj, "cube"); e.set("name", "Empty " + std::to_string((int)e["id"].num())); e.set("visible", false); addEntity(e); }
        if (ImGui::BeginMenu("3D object")) {
            for (int i = 0; i < 9; i++) if (ImGui::MenuItem(L(SHAPE_NAMES[i]))) { Json e = project::newEntity(proj, SHAPES[i]); e.set("name", std::string(SHAPE_NAMES[i]) + " " + std::to_string((int)e["id"].num())); addEntity(e); }
            ImGui::EndMenu();
        }
        if (proj["plugins"].size() && ImGui::BeginMenu("From plugins")) { pluginMenu(nullptr); ImGui::EndMenu(); }
        if (ImGui::MenuItem("Terrain")) newTerrain();
        if (ImGui::MenuItem("Water")) newWater();
        if (ImGui::MenuItem("Decal")) newDecal();
        if (ImGui::BeginMenu("Liquid")) {
            for (int i = 0; i < 8; i++) if (ImGui::MenuItem(L(LIQUID_NAMES[i]))) addEntity(project::newLiquid(proj, LIQUIDS[i]));
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Effect")) {
            for (int i = 0; i < 9; i++) if (ImGui::MenuItem(L(EFFECT_NAMES[i]))) addEntity(project::newEffect(proj, EFFECTS[i]));
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Light")) {
            for (int k = 0; k < 2; k++) if (ImGui::MenuItem(k ? L("Spot light") : L("Point light"))) {
                Json e = project::newEntity(proj, "sphere");
                e.set("name", std::string(k ? "Spot light " : "Light ") + std::to_string((int)e["id"].num()));
                e.set("light", k ? "spot" : "point"); e.set("visible", false); e.set("shadow", false);
                e.set("light_color", "#fff1d6"); e.set("intensity", 2.0); e.set("range", 10.0);
                Json pos = Json::array(); pos.push(0.0); pos.push(3.0); pos.push(0.0); e.set("pos", pos);
                if (k) { Json rot = Json::array(); rot.push(60.0); rot.push(0.0); rot.push(0.0); e.set("rot", rot); e.set("spot_angle", 40.0); }
                addEntity(e);
                const Json& pp = sceneJson()["entities"].items().back()["pos"];
                Json np = pp; Json* le = selEntity(); if (le) { Json q = Json::array(); q.push(np[0].num()); q.push(3.0); q.push(np[2].num()); le->set("pos", q); applySelected(); }
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Project model")) {
            scanAssets();
            bool any = false;
            for (auto& a : assetList) if (a.kind == "model") { any = true; if (ImGui::MenuItem(a.name.c_str())) dropAssetOnScene(a.name, "model", pivot(), 0); }
            if (!any) ImGui::TextDisabled("No models. Drag a file onto the window: .blend, .fbx, .glb, .obj…");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Prefab")) {
            bool any = false;
            for (auto& [n, p] : proj["prefabs"].fields()) { any = true; if (ImGui::MenuItem(n.c_str())) dropAssetOnScene(n, "prefab", pivot(), 0); }
            if (!any) ImGui::TextDisabled("No prefabs (Edit → Create prefab from selection)");
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Focus on selection", "F", false, selected != 0)) focusSelected();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Scene")) {
        for (auto& [n, sc] : proj["scenes"].fields()) {
            bool cur = n == sceneName;
            std::string label = n + (n == proj["settings"]["start_scene"].str("main") ? T("  (start)") : "");
            if (ImGui::MenuItem(label.c_str(), nullptr, cur, !play)) switchScene(n);
        }
        ImGui::Separator();
        if (ImGui::BeginMenu("Views")) {
            if (ImGui::MenuItem("Front view", keysOf("front"))) lookFrom(3.1415927f, 0);
            if (ImGui::MenuItem("Side view", keysOf("side"))) lookFrom(-1.5707963f, 0);
            if (ImGui::MenuItem("Top view", keysOf("top"))) lookFrom(3.1415927f, -1.55f);
            ImGui::Separator();
            for (int i = 1; i <= 9; i++) {
                const bool have = sceneJson()["views"].has(std::to_string(i));
                if (i > 3 && !have) continue;
                char keep[96], go[96];
                snprintf(keep, sizeof keep, T("Save view as %d"), i);
                snprintf(go, sizeof go, T("Go to view %d"), i);
                if (have && ImGui::MenuItem(go, std::to_string(i).c_str())) goToView(i);
                if (ImGui::MenuItem(keep, ("Ctrl+" + std::to_string(i)).c_str())) keepView(i);
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("New scene…", nullptr, false, !play)) showNewScene = true;
        if (ImGui::MenuItem("Set as start scene", nullptr, false, !play)) { proj.ref("settings").set("start_scene", sceneName); snapshot(); }
        if (ImGui::MenuItem("Delete the current scene", nullptr, false, !play && proj["scenes"].size() > 1)) {
            proj.ref("scenes").remove(sceneName);
            if (proj["settings"]["start_scene"].str() == sceneName) proj.ref("settings").set("start_scene", proj["scenes"].fields()[0].first);
            snapshot();
            switchScene(proj["scenes"].fields()[0].first);
        }
        ImGui::EndMenu();
    }
    if (!filmOn() && ImGui::BeginMenu("Game")) {
        if (!play && ImGui::MenuItem("Run", "Ctrl+P / F5")) startPlay();
        if (play && ImGui::MenuItem("Stop", "Ctrl+P / Esc")) stopPlay();
        if (play && ImGui::MenuItem(paused ? L("Resume") : L("Pause"))) paused = !paused;
        ImGui::Separator();
        if (ImGui::MenuItem("Validate scripts")) {
            int errs = 0;
            const Json checked = project::check(proj);
            for (auto& [n, e] : checked.fields()) if (!e.str().empty()) { errs++; log(n + ": " + e.str()); }
            status(errs ? std::to_string(errs) + T(" file(s) contain errors. See the Console for details.") : T("No syntax errors in the scripts"));
        }
        ImGui::MenuItem("API commands (for AI)", nullptr, &showApi);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Window")) {
        if (filmOn()) { for (const char* w : {"Scene", "Film", "Timeline", "Hierarchy", "Inspector", "World", "Project", "Library", "Console"}) if (ImGui::MenuItem(L(w))) filmShow(w); }
        else for (const char* w : {"Scene", "Game", "Hierarchy", "Inspector", "World", "Project", "Library", "Console", "Scripts", "Animation", "Graphs", "Profiler"})
            if (ImGui::MenuItem(L(w))) ImGui::SetWindowFocus(w);
        ImGui::Separator();
        if (!filmOn() && ImGui::MenuItem("Plugins")) showPlugins = true;
        if (ImGui::MenuItem("Reset window layout")) resetLayout();
        ImGui::MenuItem("Rendering statistics", nullptr, &showStats);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("Search everywhere", keysOf("find"))) wantFinder = true;
        ImGui::Separator();
        if (!filmOn() && ImGui::MenuItem("Tutorial: first game")) startLesson(0);
        if (filmOn() && ImGui::MenuItem("Tutorial: first film")) startLesson(1);
        ImGui::Separator();
        if (ImGui::MenuItem("Keyboard and mouse")) { settingsPage->open(SettingsPage::Keys); showSettings = true; }
        if (ImGui::MenuItem("About VX Engine")) { settingsPage->open(SettingsPage::About); showSettings = true; }
        ImGui::EndMenu();
    }
    // what the project is
    {
        const char* name = filmOn() ? T("Film") : T("Game");
        const float w = ImGui::CalcTextSize(name).x + 34, h = ImGui::GetFrameHeight();
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX() + 20, ImGui::GetWindowWidth() * 0.5f - w * 0.5f));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##kind", ImVec2(w, h)) && !play && !(room && room->maker)) askOtherKind = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", filmOn() ? T("Film project: cameras, keyframes, timeline, video rendering. Click to convert to a game")
                                                                    : T("Game project: scenes, scripts, physics, export. Click to convert to a film"));
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(ImVec2(p.x, p.y + 1), ImVec2(p.x + w, p.y + h), accent32(ImGui::IsItemHovered() ? 70 : 40), 5);
        d->AddText(ImVec2(p.x + 17, p.y + ImGui::GetStyle().FramePadding.y), accent32(255, 0.2f), name);
    }
    ImGui::EndMainMenuBar();
}

void Editor::toolbar() {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDecoration;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 6));
    // while the game runs the whole bar is warm: nobody edits by mistake what will be gone after Stop
    ImGui::PushStyleColor(ImGuiCol_WindowBg, play ? ImVec4(0.20f, 0.135f, 0.095f, 1) : ImVec4(0.11f, 0.118f, 0.133f, 1));
    if (ImGui::BeginViewportSideBar("##tools", vp, ImGuiDir_Up, 42, fl)) {
        ImGui::PopStyleColor();
        const float right = ImGui::GetWindowWidth();
        const char* kinds[] = {"hand", "move", "rotate", "scale", "all"};
        const char* tips[] = {"Pan view (Q)", "Move (W)", "Rotate (E): drag a ring for a single axis, or the inner sphere for free rotation", "Scale (R)", "Combined transform: move, rotate and scale (T)"};
        for (int i = 0; i < 5; i++) {
            if (i) ImGui::SameLine(0, 3);
            if (icons::button(kinds[i], kinds[i], gizmoMode == i, tips[i], 28)) gizmoMode = i;
        }
        ImGui::SameLine(0, 14);
        if (ImGui::Button(localSpace ? L("Local##space") : L("Global##space"), ImVec2(std::max(64.0f, std::max(ImGui::CalcTextSize(T("Local")).x, ImGui::CalcTextSize(T("Global")).x) + 18), 28))) localSpace = !localSpace;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Transform orientation: local or global axes");
        ImGui::SameLine(0, 3);
        char t[160];
        if (snap) snprintf(t, sizeof t, "%s %.4g##snap", T("Snap"), (double)snapMove); else snprintf(t, sizeof t, "%s##snap", T("Snapping off"));
        if (ImGui::Button(t, ImVec2(std::max(84.0f, ImGui::CalcTextSize(t, nullptr, true).x + 20), 28))) snap = !snap;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Snapping for move, rotate and scale (hold Ctrl to toggle temporarily). Right-click to set the increments");
        if (ImGui::BeginPopupContextItem("snapsize")) {
            ImGui::SetNextItemWidth(120); ImGui::DragFloat("Move", &snapMove, 0.05f, 0.01f, 100, "%.2f");
            ImGui::SetNextItemWidth(120); ImGui::DragFloat("Rotate", &snapRot, 1, 0.1f, 180, "%.0f°");
            ImGui::SetNextItemWidth(120); ImGui::DragFloat("Scale", &snapScale, 0.01f, 0.01f, 10, "%.2f");
            ImGui::EndPopup();
        }
        ImGui::SameLine(0, 3);
        if (icons::button("gridbtn", "grid", showGrid, "Floor grid", 28)) showGrid = !showGrid;
        // Play / Pause / Step in the middle
        if (!filmOn()) {
            ImGui::SameLine(right * 0.5f - 46);
            if (icons::button("play", play ? "stop" : "play", play != nullptr, play ? "Stop (Ctrl+P)" : "Run the game (Ctrl+P)", 28)) { if (play) stopPlay(); else startPlay(); }
            guideMark("play");
            ImGui::SameLine(0, 4);
            if (icons::button("pause", "pause", paused, "Pause", 28) && play) paused = !paused;
            ImGui::SameLine(0, 4);
            if (icons::button("step", "step", false, "Advance one frame", 28) && play) { paused = true; stepOnce = true; }
        }
        // on the right: how the picture is made, and the finished game
        ImGui::SameLine(right - 498);
        ImGui::SetNextItemWidth(130);
        if (ImGui::BeginCombo("##api", gpu::apiName(dev.api()))) {
            const std::pair<gpu::Api, const char*> apis[] = {{gpu::Api::Vulkan, "vulkan"}, {gpu::Api::D3D12, "d3d12"}, {gpu::Api::D3D11, "d3d11"}};
            for (auto& [a, n] : apis) {
#ifndef _WIN32
                if (a != gpu::Api::Vulkan) continue;
#endif
                if (ImGui::Selectable(gpu::apiName(a), dev.api() == a) && dev.api() != a) {
                    ask([this, to = std::string(n)] { otherApi = to; });
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Graphics API\n%s", dev.caps().device.c_str());
        ImGui::SameLine(0, 4);
        ImGui::SetNextItemWidth(104);
        const char* levels[] = {"Low", "Medium", "High", "Ultra"};
        const int q = renderer.quality.level;
        if (ImGui::BeginCombo("##quality", T(levels[std::clamp(q, 0, 3)]), ImGuiComboFlags_HeightLargest)) {
            for (int i = 0; i < 4; i++) if (ImGui::Selectable(L(levels[i]), q == i)) setQuality(i);
            ImGui::Separator();
            upscalingMenu();
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rendering quality in the editor");
        ImGui::SameLine(0, 4);
        {
            static const char* const SHORT[] = {"RT: off", "RT: minimum", "RT: medium", "RT: high", "RT: ultra", "Path tracing"};
            const int have = dev.caps().rayQuery ? renderer.quality.rays ? renderer.quality.rayLevel : 0 : 0;
            ImGui::SetNextItemWidth(128);
            if (ImGui::BeginCombo("##rays", T(SHORT[std::clamp(have, 0, 5)]), ImGuiComboFlags_HeightLargest)) { raysMenu(); ImGui::EndCombo(); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ray tracing and path tracing");
        }
        ImGui::SameLine(0, 4);
        if (ImGui::Button("Export", ImVec2(96, 28))) showBuild = true;
        guideMark("export");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Build the game for Windows, Linux or Android");
        ImGui::End();
    } else ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void Editor::applyQuality(int level) {
    Quality q = Quality::of(std::clamp(level, 0, 3));
    if (shell.phone) q = q.forPhone(renderer.phoneTier = std::clamp((int)settings()["phone_tier"].num(0), 0, 2));
    if (dev.caps().software && shell.phone) q.scale = 0.35f;
    renderer.setQuality(q);
}

/** Ray tracing, apart from the quality. The settings are what counts, here and on their page. */
void Editor::raysMenu() {
    ImGui::Dummy(ImVec2(400, 0));
    if (!raySettings(dev, renderer.quality.level, 190, 400)) return;
    ViewState* views[] = {&sceneRT.view, &gameRT.view, &filmRT.view};
    for (ViewState* v : views) renderer.drop(*v);
    loadRays(renderer);
    applyQuality(renderer.quality.level);
    saveSettingsFile();
}

/** Who makes the picture smooth and large, and how large the scene itself is drawn. */
void Editor::upscalingMenu() {
    using gpu::Upscaler;
    ImGui::TextDisabled("Anti-aliasing and upscaling");
    const std::pair<Upscaler, const char*> by[] = {{Upscaler::Own, "Vexa"}, {Upscaler::FSR, "FSR"}, {Upscaler::XeSS, "XeSS"}, {Upscaler::DLSS, "DLSS"}};
    for (auto& [u, n] : by) {
        const bool can = dev.can(u);
        if (!can && shell.phone) continue;
        const std::string full = dev.name(u);
#ifdef _WIN32
        // the other APIs do not have it: choosing it goes over to Direct3D 12
        if (!can && dev.api() != gpu::Api::D3D12) {
            if (ImGui::Selectable((std::string(n) + "  (" + gpu::apiName(gpu::Api::D3D12) + ")").c_str(), renderer.upscaler == u)) { renderer.upscaler = u; saveSettings(); remember("api", std::string("d3d12")); ask([this] { otherApi = "d3d12"; }); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Requires Direct3D 12. Click to restart the editor with it.");
            continue;
        }
#else
        if (!can && u == Upscaler::DLSS) continue;
#endif
        ImGui::BeginDisabled(!can);
        if (ImGui::Selectable(full.empty() ? n : full.c_str(), renderer.upscaler == u, ImGuiSelectableFlags_NoAutoClosePopups)) { renderer.upscaler = u; saveSettings(); }
        ImGui::EndDisabled();
        if (!can && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) { const std::string why = dev.why(u); ImGui::SetTooltip("%s", why.empty() ? T("Available only on Windows with Direct3D 12") : why.c_str()); }
    }
    ImGui::Separator();
    ImGui::TextDisabled("Render scale");
    const std::pair<float, const char*> sizes[] = {{0.0f, "From quality preset"}, {2.0f, "200% - Supersampling (4 samples per pixel)"}, {1.5f, "150% - Supersampling"}, {1.25f, "125% - Light supersampling"}, {1.0f, "100% - Native resolution"}, {0.77f, "77% - Ultra quality"}, {0.667f, "67% - Quality"}, {0.588f, "59% - Balanced"}, {0.5f, "50% - Performance"}, {0.334f, "33% - Ultra performance"}};
    for (auto& [s, n] : sizes) if (ImGui::Selectable(L(n), std::fabs(renderer.size - s) < 0.01f, ImGuiSelectableFlags_NoAutoClosePopups)) { renderer.size = s; saveSettings(); }
}

void Editor::setQuality(int level) {
    ViewState* views[] = {&sceneRT.view, &gameRT.view, &filmRT.view};
    for (ViewState* v : views) renderer.drop(*v);
    applyQuality(level);
    saveSettings();
}

float Editor::goal() const {
    const double f = settings()["fps"].num(shell.phone ? (renderer.quality.level == 3 ? 30 : 60) : 0);
    return f > 0 ? 1 / (float)f : 0;
}

void Editor::saveSettings() const {
    Json& j = settings();
    j.set("quality", renderer.quality.level);
    j.set("upscaler", (int)renderer.upscaler);
    j.set("scene_size", (double)renderer.size);
    j.set("fly_speed", flySpeed);
    j.set("grid", showGrid);
    j.set("snap", snap);
    j.set("snap_move", snapMove);
    j.set("snap_rot", snapRot);
    j.set("snap_scale", snapScale);
    j.set("show_colliders", showColliders);
    saveSettingsFile();
}

void Editor::loadSettings() {
    const Json& j = settings();
    loadRays(renderer);
    applyQuality((int)j["quality"].num(shell.phone ? 0 : 2));
    renderer.upscaler = (gpu::Upscaler)std::clamp((int)j["upscaler"].num(0), 0, 4);
    renderer.size = std::clamp((float)j["scene_size"].num(0), 0.0f, 2.0f);
    flySpeed = std::clamp((float)j["fly_speed"].num(8), 0.5f, 200.0f);
    showGrid = j["grid"].boolean(true);
    snap = j["snap"].boolean(false);
    snapMove = std::clamp((float)j["snap_move"].num(0.5), 0.01f, 100.0f);
    snapRot = std::clamp((float)j["snap_rot"].num(15), 0.1f, 180.0f);
    snapScale = std::clamp((float)j["snap_scale"].num(0.1), 0.01f, 10.0f);
    showColliders = j["show_colliders"].boolean(true);
    mouseSpeed = std::clamp((float)j["mouse"].num(1), 0.05f, 10.0f);
    mouseUp = j["mouse_reversed"].boolean(false) ? -1.0f : 1.0f;
    wheelSpeed = std::clamp((float)j["wheel"].num(1), 0.05f, 10.0f);
    handleSize = std::clamp((float)j["handles"].num(1), 0.3f, 3.0f);
    undoSteps = (size_t)std::clamp(j["undo_steps"].num(200), 10.0, 5000.0);
    codeSize = std::clamp((float)j["code_size"].num(15), 8.0f, 40.0f);
    if (!code) return;
    code->SetTabSize((size_t)std::clamp((int)j["code_tab"].num(4), 1, 8));
    code->SetLineSpacing((float)j["code_lines"].num(1.15));
    code->SetShowLineNumbersEnabled(j["code_numbers"].boolean(true));
    code->SetCompletePairedGlyphs(j["code_pairs"].boolean(true));
    code->SetWordWrapEnabled(j["code_wrap"].boolean(false));
    code->SetShowWhitespacesEnabled(j["code_spaces"].boolean(false));
    code->SetLineFoldingEnabled(j["code_fold"].boolean(false));
    code->SetShowMatchingBrackets(true);
    code->SetShowScrollbarMiniMapEnabled(j["code_map"].boolean(false));
    if (suggestions) { suggestions->triggerOnTyping = j["code_complete"].boolean(true); suggestions->noSuggestionsLabel = T("No suggestions"); code->SetAutoCompleteConfig(suggestions); }
}

/** The game as a folder that can be given to somebody: this program under the name of the game, the project and its files. */
void Editor::statusBar() {
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDecoration;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 4));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.088f, 0.095f, 0.107f, 1));
    if (ImGui::BeginViewportSideBar("##status", ImGui::GetMainViewport(), ImGuiDir_Down, 26, fl)) {
        ImGui::PopStyleColor();
        if (statusTime > 0) ImGui::TextUnformatted(statusMsg.c_str());
        else ImGui::TextDisabled("%s", dirty ? T("Unsaved changes (Ctrl+S)") : T("Saved"));
        Engine* e = play ? play.get() : edit.get();
        char buf[200];
        snprintf(buf, sizeof buf, T("%s     %zu objects     %d draws     %dk triangles     %s     PhysX     %.0f FPS"), T(play ? (paused ? "Paused" : "Playing") : "Editing"),
                 e ? e->entityCount() : 0, renderer.stats.draws, renderer.stats.triangles / 1000, gpu::apiName(dev.api()), (double)fps);
        ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(buf).x - 14);
        ImGui::TextDisabled("%s", buf);
        ImGui::End();
    } else ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

/** Where the time of a frame goes: on the graphics card by pass, physics, the game's scripts. */
void Editor::profilerPanel() {
    if (!panel("Profiler")) { ImGui::End(); return; }
    float gpuMs = 0;
    std::vector<std::pair<std::string, float>> sum;
    for (auto& [n, t] : dev.times()) {
        gpuMs += t;
        auto it = std::find_if(sum.begin(), sum.end(), [&](auto& x) { return x.first == n; });
        if (it == sum.end()) sum.push_back({n, t}); else it->second += t;
    }
    for (auto& [n, t] : sum) { float& a = passAverage[n]; a += (t - a) * 0.08f; t = a; }
    history.push_back(1000 / std::max(1.0f, fps));
    if (history.size() > 240) history.erase(history.begin());
    ImGui::Text("Frame %.2f ms", (double)(1000 / std::max(1.0f, fps)));
    ImGui::SameLine(0, 24); ImGui::Text("Graphics card %.2f ms", (double)gpuMs);
    if (play) { ImGui::SameLine(0, 24); ImGui::Text("Physics %.2f ms, %d bodies, %d awake", (double)play->physicsStats().ms, play->physicsStats().bodies, play->physicsStats().awake); }
    ImGui::PlotLines("##frames", history.data(), (int)history.size(), 0, nullptr, 0, 40, ImVec2(-1, 60));
    if (ImGui::BeginTable("passes", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Pass", ImGuiTableColumnFlags_WidthFixed, 190);
        ImGui::TableSetupColumn("Time");
        for (auto& [n, t] : sum) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(n.c_str());
            ImGui::TableNextColumn();
            char b[32];
            snprintf(b, sizeof b, "%.2f ms", (double)t);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, accentVec(0.75f));
            ImGui::ProgressBar(gpuMs > 0 ? std::min(1.0f, t / gpuMs) : 0, ImVec2(-1, 0), b);
            ImGui::PopStyleColor();
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

// ====================================================================== hierarchy

void Editor::hierarchy() {
    if (!panel("Hierarchy")) { ImGui::End(); return; }
    if (play) {
        // live objects of the game (those made by spawn() too)
        ImGui::TextColored(ImVec4(1, 0.68f, 0.42f, 1), "The game is running – live scene objects");
        Json list = play->listEntities();
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##szukaj", "Search…", &hierarchyFilter);
        ImGui::BeginChild("lista");
        for (auto& e : list.items()) {
            std::string n = e["name"].str();
            if (n.empty()) n = "(" + e["shape"].str() + ")";
            if (!hierarchyFilter.empty() && n.find(hierarchyFilter) == std::string::npos) continue;
            int id = (int)e["id"].num();
            ImVec2 p = ImGui::GetCursorScreenPos();
            icons::draw(e["kind"].str() == "light" ? "light" : e["kind"].str() == "model" ? "model" : "cube", p.x, p.y + 1, 16, IM_COL32(150, 180, 220, 255));
            ImGui::SetCursorScreenPos(ImVec2(p.x + 20, p.y));
            if (ImGui::Selectable((n + "##" + std::to_string(id)).c_str(), id == selected)) select(id);
        }
        ImGui::EndChild();
        ImGui::End();
        return;
    }
    // scene header + adding
    if (icons::button("add", "plus", false, "Add object", 22)) ImGui::OpenPopup("add");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##szukaj", "Search…", &hierarchyFilter);
    if (ImGui::BeginPopup("add")) {
        if (ImGui::MenuItem("Empty object")) { Json e = project::newEntity(proj, "cube"); e.set("name", "Empty " + std::to_string((int)e["id"].num())); e.set("visible", false); addEntity(e); }
        for (int i = 0; i < 9; i++) if (ImGui::MenuItem(L(SHAPE_NAMES[i]))) { Json e = project::newEntity(proj, SHAPES[i]); e.set("name", std::string(SHAPE_NAMES[i]) + " " + std::to_string((int)e["id"].num())); addEntity(e); }
        ImGui::Separator();
        if (proj["plugins"].size() && ImGui::BeginMenu("From plugins")) { pluginMenu(nullptr); ImGui::EndMenu(); }
        if (ImGui::MenuItem("Terrain")) newTerrain();
        if (ImGui::MenuItem("Water")) newWater();
        if (ImGui::MenuItem("Decal")) newDecal();
        if (ImGui::BeginMenu("Liquid")) {
            for (int i = 0; i < 8; i++) if (ImGui::MenuItem(L(LIQUID_NAMES[i]))) addEntity(project::newLiquid(proj, LIQUIDS[i]));
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Effect")) {
            for (int i = 0; i < 9; i++) if (ImGui::MenuItem(L(EFFECT_NAMES[i]))) addEntity(project::newEffect(proj, EFFECTS[i]));
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Point light")) {
            Json e = project::newEntity(proj, "sphere"); e.set("name", "Light " + std::to_string((int)e["id"].num()));
            e.set("light", "point"); e.set("visible", false); e.set("shadow", false); e.set("light_color", "#fff1d6"); e.set("intensity", 2.0); e.set("range", 10.0);
            addEntity(e);
        }
        ImGui::EndPopup();
    }
    // the scene as the root (drop an object here = no parent)
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.16f, 0.16f, 0.17f, 1));
    bool sceneOpen = ImGui::CollapsingHeader((T("Scene: ") + sceneName + "###scene").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
    ImGui::PopStyleColor();
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("VX_ENT")) {
            int id = *(const int*)pl->Data;
            hangOn(isChosen(id) ? chosenTop() : std::vector<int>{id}, 0);
        }
        ImGui::EndDragDropTarget();
    }
    if (!sceneOpen) { ImGui::End(); return; }
    ImGui::BeginChild("drzewo");
    auto& list = sceneJson().ref("entities").items();
    int dropOn = -1, dragged = -1;
    std::function<void()> afterwards;                          // what changes the list waits until it has been drawn
    // ---- which rows there are: only those that can be seen are drawn
    struct Row { Json* e; int depth; bool kids; };
    std::vector<Row> rows;
    std::unordered_map<int, std::vector<Json*>> kids;
    {
        std::set<int> have;
        for (const Json& e : list) have.insert((int)e["id"].num());
        for (Json& e : list) { const int p = (int)e["parent"].num(0); kids[have.count(p) ? p : 0].push_back(&e); }
        const auto low = [](std::string t) { for (char& c : t) c = (char)std::tolower((unsigned char)c); return t; };
        const std::string want = low(hierarchyFilter);
        std::unordered_map<const Json*, bool> shown;
        std::function<bool(Json*, int)> matches = [&](Json* e, int depth) {
            bool m = low((*e)["name"].str()).find(want) != std::string::npos || low((*e)["tag"].str()) == want;
            if (const auto k = kids.find((int)(*e)["id"].num()); k != kids.end() && depth < 64) for (Json* c : k->second) m |= matches(c, depth + 1);
            return shown[e] = m;
        };
        if (!want.empty()) for (Json* e : kids[0]) matches(e, 0);
        ImGuiStorage* open = ImGui::GetStateStorage();
        const auto key = [](int id) { ImGui::PushID(id); const ImGuiID k = ImGui::GetID("##n"); ImGui::PopID(); return k; };
        if (reveal) {                                          // chosen somewhere else: what it hangs on opens
            const auto at = objects();
            for (int id = reveal, depth = 0; id && depth < 64 && at.count(id); depth++) { id = (int)(*at.at(id))["parent"].num(0); if (id) open->SetInt(key(id), 1); }
        }
        std::function<void(int, int)> walk = [&](int parent, int depth) {
            const auto k = kids.find(parent);
            if (k == kids.end() || depth > 64) return;
            for (Json* e : k->second) {
                if (!want.empty() && !shown[e]) continue;
                const int id = (int)(*e)["id"].num();
                const bool has = kids.count(id) > 0;
                rows.push_back({e, depth, has});
                if (has && (!want.empty() || open->GetInt(key(id), 1))) walk(id, depth + 1);
            }
        };
        walk(0, 0);
    }
    const float step = ImGui::GetFontSize() + 4 + ImGui::GetStyle().ItemSpacing.y;
    if (reveal) {
        for (size_t i = 0; i < rows.size(); i++) if ((int)(*rows[i].e)["id"].num() == reveal) {
            const float y = (float)i * step, seen = ImGui::GetWindowHeight();
            if (y < ImGui::GetScrollY() || y + step > ImGui::GetScrollY() + seen) ImGui::SetScrollY(std::max(0.0f, y - seen * 0.4f));
        }
        reveal = 0;
    }
    ImGuiListClipper clip;
    clip.Begin((int)rows.size(), step);
    while (clip.Step()) for (int r = clip.DisplayStart; r < clip.DisplayEnd; r++) {
        Json& e = *rows[(size_t)r].e;
        const bool hasChildren = rows[(size_t)r].kids;
        const float in = (float)rows[(size_t)r].depth * 16;
        int id = (int)e["id"].num();
        std::string name = e["name"].str("object");
        ImGui::PushID(id);
        if (in > 0) ImGui::Indent(in);
        ImGuiTreeNodeFlags fl = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        if (!hasChildren) fl |= ImGuiTreeNodeFlags_Leaf;
        const bool chosen = isChosen(id);
        if (chosen) fl |= ImGuiTreeNodeFlags_Selected;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 2));
        if (renameId == id) {
            ImGui::TreeNodeEx("##n", fl, "%s", "");
            ImGui::SameLine();
            ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(-30);
            if (ImGui::InputText("##ren", &renameBuf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll)) {
                renameId = 0;
                afterwards = [this, id] { if (Json* o = project::entity(proj, id, sceneName)) { o->set("name", renameBuf); edit->applyEntityJson(id, *o); snapshot(); } };
            }
            if (ImGui::IsItemDeactivated() && renameId == id) renameId = 0;
        } else {
            ImVec2 rowPos = ImGui::GetCursorScreenPos();
            if (chosen) {
                const ImVec4 on = accentVec(id == selected ? 0.24f : 0.14f);
                for (ImGuiCol k : {ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive}) ImGui::PushStyleColor(k, on);
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
            }
            ImGui::TreeNodeEx("##n", fl, "      %s", name.c_str());
            if (chosen) { ImGui::PopStyleColor(4); const ImVec2 q = ImGui::GetItemRectMax(); ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(ImGui::GetWindowPos().x + 3, rowPos.y), ImVec2(ImGui::GetWindowPos().x + 6, q.y), accent32(255), 1.5f); }
            // icon of the kind
            bool vis = e["visible"].boolean(true);
            const char* kind = !e["light"].str().empty() ? "light" : !e["effect"].str().empty() ? "effect" : e["group"].boolean(false) ? "folder" : !e["animation"].str().empty() ? "model" : !e["prefab"].str().empty() ? "prefab"
                               : e["shape"].str() == "sphere" ? "sphere" : e["shape"].str() == "plane" ? "plane" : (vis ? "cube" : "empty");
            ImU32 col = chosen ? accent32(255, 0.35f) : !e["prefab"].str().empty() ? IM_COL32(120, 195, 235, 255) : !e["light"].str().empty() ? IM_COL32(255, 210, 90, 255) : !e["effect"].str().empty() ? IM_COL32(255, 150, 80, 255) : IM_COL32(170, 178, 190, 255);
            float ix = rowPos.x + ImGui::GetTreeNodeToLabelSpacing();
            icons::draw(kind, ix - 2, rowPos.y + 1, 18, col);
            if (!e["script"].str().empty()) ImGui::GetWindowDrawList()->AddText(ImVec2(ix + 24 + ImGui::CalcTextSize(name.c_str()).x + 10, rowPos.y + 1), chosen ? accent32(255, 0.35f) : IM_COL32(120, 128, 140, 255), e["script"].str().c_str());   // drawn, not an item: the row stays one thing to click
        }
        ImGui::PopStyleVar();
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) {
            const ImGuiIO& io = ImGui::GetIO();
            if (io.KeyShift && selected) {                     // everything between the last one and this one
                int from = -1;
                for (size_t k = 0; k < rows.size(); k++) if ((int)(*rows[k].e)["id"].num() == selected) from = (int)k;
                std::vector<int> ids;
                if (from >= 0) for (int k = from;; k += r > from ? 1 : -1) { ids.push_back((int)(*rows[(size_t)k].e)["id"].num()); if (k == r) break; }
                if (!ids.empty()) selectThese(ids);
            } else if (io.KeyCtrl || manyTaps) select(id, true);
            else if (!isChosen(id) || also.empty()) select(id);
        }
        // a click on one of several leaves only that one, but not when it was the beginning of a drag
        if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && ImGui::GetIO().MouseDragMaxDistanceSqr[0] < 20 && !also.empty() && isChosen(id) && !manyTaps && !ImGui::GetIO().KeyCtrl && !ImGui::GetIO().KeyShift) select(id);
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { select(id); focusSelected(); }
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload("VX_ENT", &id, sizeof id);
            if (isChosen(id) && !also.empty()) ImGui::Text(T("%d objects"), (int)also.size() + 1); else ImGui::TextUnformatted(name.c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("VX_ENT")) { dragged = *(const int*)pl->Data; dropOn = id; }
            if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("VX_ASSET")) {
                std::string a((const char*)pl->Data, pl->DataSize);
                size_t bar = a.find('|');
                afterwards = [this, id, name = a.substr(bar + 1), kind = a.substr(0, bar)] { dropAssetOnScene(name, kind, V3(), id); };
            }
            ImGui::EndDragDropTarget();
        }
        if (ImGui::BeginPopupContextItem("ctx")) {
            if (!isChosen(id)) select(id);
            if (ImGui::MenuItem("Rename", keysOf("rename"))) { renameId = id; renameBuf = name; }
            if (ImGui::MenuItem("Copy", keysOf("copy"))) copyChosen();
            if (ImGui::MenuItem("Paste", keysOf("paste"))) afterwards = [this] { pasteObjects(); };
            if (ImGui::MenuItem("Duplicate", keysOf("duplicate"))) afterwards = [this] { duplicateChosen(); };
            if (ImGui::MenuItem("Delete", keysOf("delete"))) afterwards = [this] { deleteThese(this->chosen()); };
            ImGui::Separator();
            if (ImGui::MenuItem("Group", keysOf("group"))) afterwards = [this] { groupChosen(); };
            if (hasChildren && ImGui::MenuItem("Ungroup objects", keysOf("ungroup"))) afterwards = [this] { ungroupChosen(); };
            if (ImGui::MenuItem("Unparent", nullptr, false, e["parent"].num(0) != 0)) afterwards = [this] { hangOn(chosenTop(), 0); };
            if (ImGui::MenuItem(e["locked"].boolean(false) ? L("Unlock") : L("Lock"), keysOf("lock"))) afterwards = [this] { lockChosen(); };
            ImGui::Separator();
            if (ImGui::MenuItem("Create prefab")) afterwards = [this, id] { makePrefab(id); };
            if (ImGui::MenuItem("Arrange objects…", keysOf("arrange"))) showArrange = true;
            if (ImGui::MenuItem("Focus in scene", keysOf("focus"))) focusSelected();
            ImGui::EndPopup();
        }
        // visibility switch (eye) on the right, and the lock when there is one
        {
            bool vis = e["visible"].boolean(true);
            float x = ImGui::GetWindowContentRegionMax().x + ImGui::GetWindowPos().x - 22;
            const ImVec2 save = ImGui::GetCursorScreenPos(), row = ImGui::GetItemRectMin();
            ImGui::SameLine();
            ImGui::SetCursorScreenPos(ImVec2(x, row.y));
            if (icons::button("oko", vis ? "eye" : "eye_off", false, vis ? "Hide" : "Show", 18)) afterwards = [this, id, vis] { changeChosen(isChosen(id) ? this->chosen() : std::vector<int>{id}, [vis](Json& o, int) { o.set("visible", !vis); }); };
            if (e["locked"].boolean(false)) icons::draw("lock", x - 20, row.y + 1, 16, IM_COL32(170, 178, 190, 220));
            ImGui::SetCursorScreenPos(save);
        }
        if (in > 0) ImGui::Unindent(in);
        ImGui::PopID();
    }
    // empty spot: clear the selection
    ImGui::InvisibleButton("##puste", ImVec2(-1, std::max(40.0f, ImGui::GetContentRegionAvail().y)));
    if (ImGui::IsItemClicked()) select(0);
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("VX_ENT")) { dragged = *(const int*)pl->Data; dropOn = 0; }
        if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("VX_ASSET")) {
            std::string s((const char*)pl->Data, pl->DataSize);
            size_t bar = s.find('|');
            dropAssetOnScene(s.substr(bar + 1), s.substr(0, bar), pivot(), 0);
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::EndChild();
    if (dragged > 0 && dropOn >= 0 && dragged != dropOn) hangOn(isChosen(dragged) ? chosenTop() : std::vector<int>{dragged}, dropOn);      // becomes its child and stays where it is
    if (afterwards) afterwards();
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !filmOn()) objectKeys(false);
    else if (filmOn() && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput && pressed("delete")) deleteThese(chosen());
    ImGui::End();
}

// ====================================================================== dialogs

/** The settings of the program; what was changed is in force at once. */
void Editor::settingsPanel() {
    if (settingsPage->draw(shell, dev, ImGui::GetContentRegionAvail().x, true)) { ViewState* views[] = {&sceneRT.view, &gameRT.view, &filmRT.view}; for (ViewState* v : views) renderer.drop(*v); loadSettings(); }
    if (!settingsPage->api.empty()) { std::string to; to.swap(settingsPage->api); if (apiFrom(to) != dev.api() || to == "auto") ask([this, to] { otherApi = to; }); }
    if (settingsPage->restoreLayout) { settingsPage->restoreLayout = false; resetLayout(); }
}

void Editor::dialogs() {
    exportDialog();
    if (askLeave) { askLeave = false; ImGui::OpenPopup("Unsaved changes"); }
    const auto go = [&] { std::function<void()> then; then.swap(afterAsk); if (then) then(); };
    if (ImGui::BeginPopupModal("Unsaved changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("The project has unsaved changes.");
        ImGui::Dummy(ImVec2(0, 4));
        if (ImGui::Button("Save", ImVec2(110, 0))) {
            std::string p = path;
            if (p.empty()) p = openFileDialog("VX project|*.vxp", true, "project.vxp");
            if (!p.empty()) { saveProject(p); if (!dirty) go(); }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Don't save", ImVec2(150, 0))) { dirty = false; dropCopy(); go(); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(110, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("open_text", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Path to a project (.vxp) or script (.vx):");
        ImGui::SetNextItemWidth(520);
        ImGui::InputText("##p", &importPath);
        if (ImGui::Button("Open", ImVec2(120, 0))) { ask([this, p = importPath] { openProject(p); }); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (showImport) { ImGui::OpenPopup("Import asset"); showImport = false; }
    if (ImGui::BeginPopupModal("Import asset", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Model (.glb .gltf .obj .fbx .blend .stl .ply .usdz), Unity package, image or audio file:");
        ImGui::TextDisabled("You can also drag files from Explorer onto the editor window.");
        ImGui::SetNextItemWidth(520);
        ImGui::InputText("##p", &importPath);
        ImGui::Checkbox("Embed in the project file (a single .vxp file, suitable for mobile use and sharing)", &importEmbed);
        if (ImGui::Button("Import", ImVec2(120, 0))) { importFile(importPath, importEmbed); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (showNewScene) { ImGui::OpenPopup("New scene"); showNewScene = false; }
    if (ImGui::BeginPopupModal("New scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("Name", &newSceneName);
        static bool copyEnv = true;
        ImGui::Checkbox("Copy the world settings of the current scene", &copyEnv);
        if (ImGui::Button("Create", ImVec2(120, 0)) && !newSceneName.empty() && !proj["scenes"].has(newSceneName)) {
            Json sc = Json::object();
            sc.set("environment", copyEnv ? sceneJson()["environment"] : project::create("x")["scenes"]["main"]["environment"]);
            sc.set("entities", Json::array());
            proj.ref("scenes").set(newSceneName, sc);
            snapshot();
            switchScene(newSceneName);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (showApi) {
        ImGui::SetNextWindowSize(ImVec2(640, 460), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("API commands (for AI)", &showApi)) {
            ImGui::TextWrapped("Run  vxengine --api project.vxp  to control the engine with JSON commands (one per line, JSON responses). "
                               "This allows AI models and tools to create, modify, test and run games without a window.");
            ImGui::Separator();
            const char* ex[] = {
                R"({"cmd":"list"})", R"({"cmd":"add","entity":{"shape":"sphere","pos":[0,2,0],"color":"#ff8800","body":"dynamic"}})",
                R"({"cmd":"add","entity":{"model":"modele/lis.glb","animation":"Run","scale":[0.02,0.02,0.02]}})",
                R"({"cmd":"import_asset","file":"C:/modele/rycerz.glb"})", R"({"cmd":"set","id":3,"entity":{"texture":"textures/bricks.png"}})",
                R"({"cmd":"set_script","file":"main.vx","code":"def update(dt):\n    pass\n"})", R"({"cmd":"make_prefab","id":3,"name":"Enemy"})",
                R"({"cmd":"add_scene","name":"level2"})", R"({"cmd":"check"})", R"({"cmd":"run","frames":300,"keys":["right"],"screenshot":"test.png"})",
                R"({"cmd":"save","path":"game.vxp"})"};
            for (const char* e : ex) ImGui::TextUnformatted(e);
        }
        ImGui::End();
    }
    pluginsWindow();
    if (showSettings) {
        const ImVec2 all = ImGui::GetMainViewport()->Size;
        ImGui::SetNextWindowSize(ImVec2(std::min(860.0f, all.x * 0.9f), std::min(620.0f, all.y * 0.88f)), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
        const bool open = ImGui::Begin("Settings", &showSettings, ImGuiWindowFlags_NoDocking);
        ImGui::PopStyleVar();
        if (open) settingsPanel();
        ImGui::End();
    }
    kindDialog();
    if (askOther) { askOther = false; ImGui::OpenPopup("Modified by another program"); }
    if (ImGui::BeginPopupModal("Modified by another program", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("The project file was modified by another program, but this session contains unsaved changes. Which version should be kept?");
        ImGui::Dummy(ImVec2(0, 4));
        if (ImGui::Button("Current session", ImVec2(170, 0))) ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (ImGui::Button("File on disk", ImVec2(210, 0))) { dirty = false; const std::string p = path; openProject(p); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    if (askCopy) { askCopy = false; ImGui::OpenPopup("Recover unsaved work"); }
    if (ImGui::BeginPopupModal("Recover unsaved work", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("The previous session ended without saving this project. An automatic backup newer than the file is available.");
        ImGui::Dummy(ImVec2(0, 4));
        if (ImGui::Button("Restore backup", ImVec2(212, 0))) {
            Json j;
            std::string err;
            if (project::load(copyFile(), j, err)) { proj = j; if (!proj["scenes"].has(sceneName)) sceneName = proj["settings"]["start_scene"].str("main"); selected = 0; rebuild(); openScript(codeFile); snapshot(); status(T("Backup restored. Save the project to keep it")); }
            else status(T("Error: ") + err);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard", ImVec2(150, 0))) { dropCopy(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

}  // namespace vxe
