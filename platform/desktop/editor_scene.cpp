// Editor of VX Engine – Scene view (flying camera, picking, handles for move/rotate/scale along the axes of the world or
// the object, snapping, axis widget, dropping assets) and Game view (aspect ratio, input, pause).
#include "editor.h"
#include "editor_film.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "lang.h"
#include "shortcuts.h"

namespace vxe {

// rotation matrix (Y·X·Z as in the engine) → Euler angles in degrees
V3 eulerFrom(const M4& m) {
    auto el = [&](int r, int c) { return m.m[c * 4 + r]; };
    float sx = -el(1, 2);
    sx = std::max(-1.0f, std::min(1.0f, sx));
    float x = std::asin(sx), y, z;
    if (std::fabs(sx) < 0.9999f) { y = std::atan2(el(0, 2), el(2, 2)); z = std::atan2(el(1, 0), el(1, 1)); }
    else { y = std::atan2(-el(2, 0), el(0, 0)); z = 0; }
    const float k = 57.2957795f;
    return {x * k, y * k, z * k};
}

namespace {

M4 axisAngle(V3 a, float deg) {
    a = a.norm();
    float r = deg * 0.0174532925f, c = std::cos(r), s = std::sin(r), t = 1 - c;
    M4 m = M4::identity();
    m.m[0] = t * a.x * a.x + c; m.m[1] = t * a.x * a.y + s * a.z; m.m[2] = t * a.x * a.z - s * a.y;
    m.m[4] = t * a.x * a.y - s * a.z; m.m[5] = t * a.y * a.y + c; m.m[6] = t * a.y * a.z + s * a.x;
    m.m[8] = t * a.x * a.z + s * a.y; m.m[9] = t * a.y * a.z - s * a.x; m.m[10] = t * a.z * a.z + c;
    return m;
}

V3 jv3(const Json& a, float def) { return a.isArr() && a.size() == 3 ? V3((float)a[0].num(def), (float)a[1].num(def), (float)a[2].num(def)) : V3(def, def, def); }
Json v3j(V3 v) { Json a = Json::array(); a.push(std::round(v.x * 1000) / 1000.0); a.push(std::round(v.y * 1000) / 1000.0); a.push(std::round(v.z * 1000) / 1000.0); return a; }

float segDist(float px, float py, float ax, float ay, float bx, float by, float* tOut = nullptr) {
    float vx = bx - ax, vy = by - ay, l2 = vx * vx + vy * vy;
    float t = l2 > 0 ? std::max(0.f, std::min(1.f, ((px - ax) * vx + (py - ay) * vy) / l2)) : 0;
    if (tOut) *tOut = t;
    return std::hypot(px - (ax + vx * t), py - (ay + vy * t));
}

const ImU32 AXIS_COL[3] = {IM_COL32(232, 64, 64, 255), IM_COL32(110, 205, 60, 255), IM_COL32(64, 128, 255, 255)};
const ImU32 HOT = IM_COL32(255, 220, 60, 255);

}  // namespace

V3 Editor::camFwd() const { return V3(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)); }

void Editor::ensureTarget(Target& t, int w, int h) {
    if (w == t.w && h == t.h && t.color) return;
    if (t.color) old.push_back(t.color);
    t.w = w; t.h = h;
    t.color = dev.texture({w, h, gpu::Format::RGBA8, 1, 1, gpu::SAMPLED | gpu::TARGET, false, "view"});
}

bool Editor::toScreen(V3 p, float& sx, float& sy, float vw, float vh) const {
    M4 vp = M4::perspective(viewFov, vw / vh, 0.1f, 500) * M4::lookAt(camEye, pivot(), viewUp);
    float x = vp.m[0] * p.x + vp.m[4] * p.y + vp.m[8] * p.z + vp.m[12];
    float y = vp.m[1] * p.x + vp.m[5] * p.y + vp.m[9] * p.z + vp.m[13];
    float w = vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15];
    if (w < 0.05f) return false;
    sx = (x / w * 0.5f + 0.5f) * vw;
    sy = (1 - (y / w * 0.5f + 0.5f)) * vh;
    return true;
}

void Editor::mouseRay(float mx, float my, float vw, float vh, V3& o, V3& d) const {
    float x = 2 * mx / vw - 1, y = 1 - 2 * my / vh;
    float t = 1.0f / std::tan(viewFov * 0.0087266463f), aspect = vw / vh;
    V3 f = camFwd(), up = viewUp;
    if (std::fabs(f.dot(up)) > 0.999f) up = V3(0, 0, 1);
    V3 r = f.cross(up).norm(), u = r.cross(f);
    o = camEye;
    d = (r * (x * aspect / t) + u * (y / t) + f).norm();
}

V3 Editor::groundAt(float mx, float my, float vw, float vh, float y) {
    V3 o, d;
    mouseRay(mx, my, vw, vh, o, d);
    if (std::fabs(d.y) > 1e-4f) {
        float k = (y - o.y) / d.y;
        if (k > 0 && k < 400) return o + d * k;
    }
    return o + d * 10.0f;
}

void Editor::tickPlay(float dt, const Input& in) {
    if (!play || gameTicked) return;
    gameTicked = true;
    if (paused && !stepOnce) return;
    float step = stepOnce ? 1.0f / 60 : dt;
    stepOnce = false;
    play->frame(step, gameW, gameH, in);
}

// ---------------------------------------------------------------------------- handles

/** The handles of the selected object: arrows that move it, rings that turn it, boxes that scale it, or all of them at once (mode 4).
 *  First called with draw = false (what is under the mouse, dragging), after the scene with draw = true. */
bool Editor::gizmo(float ox, float oy, float mx, float my, float vw, float vh, bool hovered, bool draw) {
    Json* e = selEntity();
    if (!e || play || gizmoMode == 0) return false;
    M4 world;
    if (!edit->entityWorld(selected, world)) return false;
    const V3 c(world.m[12], world.m[13], world.m[14]);
    float cx, cy;
    if (!toScreen(c, cx, cy, vw, vh)) return false;
    enum { MOVE = 1, TURN = 2, SCALE = 3, ALL = 4 };
    // axes: of the world or the object; scaling always uses the object's
    V3 own[3] = {V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1)}, ax[3] = {own[0], own[1], own[2]};
    for (V3& a : own) a = world.dir(a).norm();
    const bool local = localSpace;
    if (local) for (int i = 0; i < 3; i++) ax[i] = own[i];
    const V3 toCam = (camEye - c).norm();
    const float L = (c - camEye).len() * handleSize * (gizmoMode == ALL ? 0.165f : gizmoMode == TURN ? 0.21f : 0.17f), ringR = L, outer = L * 1.17f;
    const float moveL = gizmoMode == ALL ? L * 1.45f : L, scaleL = gizmoMode == ALL ? L * 0.62f : L;
    const bool all = gizmoMode == ALL, moves = all || gizmoMode == MOVE, turns = all || gizmoMode == TURN, scales = all || gizmoMode == SCALE;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto tip = [&](V3 dir, float len, float& x, float& y) { return toScreen(c + dir * len, x, y, vw, vh); };
    // a ring around an axis: two directions in its plane
    auto around = [&](int a, V3& u, V3& v) { if (a < 3) { u = ax[(a + 1) % 3]; v = ax[(a + 2) % 3]; } else { u = toCam.cross(std::fabs(toCam.y) < 0.95f ? V3(0, 1, 0) : V3(1, 0, 0)).norm(); v = toCam.cross(u).norm(); } };
    auto ringAxis = [&](int a) { return a < 3 ? ax[a] : toCam; };
    constexpr int SEG = 72;
    // ---- picking the handle under the cursor: hover 0..2 axis, 3..5 plane, 6 everything; rings: 0..2, 3 = the one that faces the camera, 6 = turn freely
    int hover = -1, kind = gizmoMode;
    if (hovered && gizmoAxis < 0) {
        const float near = shell.phone ? 24 : 9;
        float best = near;
        if (std::hypot(mx - cx, my - cy) < (shell.phone ? 17 : 9) && gizmoMode != TURN) { hover = 6; kind = all ? SCALE : gizmoMode; best = 0; }
        if (scales && best > 0) for (int a = 0; a < 3; a++) {
            float x, y, t;
            if (!tip(own[a], scaleL, x, y)) continue;
            const float d = all ? std::hypot(mx - x, my - y) : segDist(mx, my, cx, cy, x, y, &t);
            if (d < best && (all || t > 0.2f)) { best = d; hover = a; kind = SCALE; }
        }
        if (moves && best > 0) {
            for (int a = 0; a < 3; a++) {
                float x, y, x0 = cx, y0 = cy, t;
                if (!tip(ax[a], moveL, x, y) || (all && !tip(ax[a], ringR * 1.08f, x0, y0))) continue;
                const float d = segDist(mx, my, x0, y0, x, y, &t);
                if (d < best && (all || t > 0.2f)) { best = d; hover = a; kind = MOVE; }
            }
            if (hover < 0) for (int p = 0; p < 3; p++) {                    // squares of the planes (YZ, XZ, XY) near the centre
                const V3 u = ax[(p + 1) % 3] * (0.3f * L), v = ax[(p + 2) % 3] * (0.3f * L), q[4] = {c, c + u, c + u + v, c + v};
                float sx[4], sy[4];
                bool ok = true;
                for (int k = 0; k < 4; k++) ok &= toScreen(q[k], sx[k], sy[k], vw, vh);
                if (!ok) continue;
                int pos = 0, neg = 0;
                for (int k = 0; k < 4; k++) { if ((sx[(k + 1) % 4] - sx[k]) * (my - sy[k]) - (sy[(k + 1) % 4] - sy[k]) * (mx - sx[k]) > 0) pos++; else neg++; }
                if (pos == 4 || neg == 4) { hover = 3 + p; kind = MOVE; best = 0; break; }
            }
        }
        if (turns && best > 0) {
            for (int a = 0; a < 4; a++) {
                V3 u, v;
                around(a, u, v);
                float px = 0, py = 0;
                bool have = false;
                for (int k = 0; k <= SEG; k++) {
                    const float t = 6.2831853f * (float)k / SEG;
                    const V3 r = u * std::cos(t) + v * std::sin(t);
                    float x, y;
                    // the far half of a ring lies behind the ball: it is not taken by accident
                    if ((a < 3 && r.dot(toCam) < -0.12f) || !tip(r, a < 3 ? ringR : outer, x, y)) { have = false; continue; }
                    if (have) { const float d = segDist(mx, my, px, py, x, y); if (d < best) { best = d; hover = a; kind = TURN; } }
                    px = x; py = y; have = true;
                }
            }
            float x, y;
            if (hover < 0 && !all && !shell.phone && tip(toCam.cross(V3(0.31f, 0.9f, 0.3f)).norm(), ringR, x, y) && std::hypot(mx - cx, my - cy) < std::hypot(x - cx, y - cy) * 0.95f) { hover = 6; kind = TURN; }
        }
    }
    const int active = gizmoAxis >= 0 ? gizmoAxis : hover;
    if (gizmoAxis >= 0) kind = gizmoKind;
    if (draw) {
        const ImVec2 C(ox + cx, oy + cy);
        auto fade = [](ImU32 col, float k) { return (col & 0x00ffffff) | (ImU32)((float)(col >> 24) * k) << 24; };
        const bool dragging = gizmoAxis >= 0;
        if (turns && !(dragging && kind != TURN)) {
            // the ball inside: catches the eye that the thing can be turned in every direction
            float bx, by;
            if (tip(toCam.cross(V3(0.31f, 0.9f, 0.3f)).norm(), ringR, bx, by) && !all) dl->AddCircleFilled(C, std::hypot(bx - cx, by - cy), active == 6 && kind == TURN ? IM_COL32(255, 255, 255, 34) : IM_COL32(255, 255, 255, 10), 64);
            for (int pass = 0; pass < 2; pass++) for (int a = 0; a < 4; a++) {
                if (dragging && a != active && active != 6) continue;
                const bool hot = active == a && kind == TURN;
                const ImU32 col = hot ? HOT : a < 3 ? AXIS_COL[a] : IM_COL32(235, 235, 240, 190);
                V3 u, v;
                around(a, u, v);
                std::vector<ImVec2> pts;
                auto flush = [&] { if (pts.size() > 1) dl->AddPolyline(pts.data(), (int)pts.size(), pass ? col : fade(col, 0.22f), 0, pass ? (hot ? 4.2f : a < 3 ? 3.0f : 1.8f) : 1.5f); pts.clear(); };
                for (int k = 0; k <= SEG; k++) {
                    const float t = 6.2831853f * (float)k / SEG;
                    const V3 r = u * std::cos(t) + v * std::sin(t);
                    const bool front = a == 3 || dragging || r.dot(toCam) > -0.02f;
                    float x, y;
                    if (front != (pass == 1) || !tip(r, a < 3 ? ringR : outer, x, y)) { flush(); continue; }
                    pts.push_back(ImVec2(ox + x, oy + y));
                }
                flush();
            }
            if (dragging && active < 4) {
                // how far it was turned: a slice of the ring
                V3 u, v;
                around(active, u, v);
                const float R = active < 3 ? ringR : outer, turned = gizmoAccum[1] * 0.0174533f, from = gizmoStartAngle;
                const int n = std::clamp((int)std::ceil(std::fabs(turned) * 14), 1, 400);
                ImVec2 last;
                for (int k = 0; k <= n; k++) {
                    const float t = from + std::fmod(turned, 6.2831853f) * (float)k / (float)n;
                    float x, y;
                    if (!tip(u * std::cos(t) + v * std::sin(t), R, x, y)) continue;
                    const ImVec2 p(ox + x, oy + y);
                    if (k) dl->AddTriangleFilled(C, last, p, IM_COL32(255, 190, 90, 60));
                    if (k == 0 || k == n) dl->AddLine(C, p, HOT, 2);
                    last = p;
                }
            }
            if (dragging) {
                char t[40];
                if (active < 4) snprintf(t, sizeof t, "%.1f°", (double)gizmoAccum[1]); else snprintf(t, sizeof t, "free");
                const ImVec2 q = ImGui::CalcTextSize(t), p(C.x - q.x / 2, C.y - 40);
                dl->AddRectFilled(ImVec2(p.x - 7, p.y - 4), ImVec2(p.x + q.x + 7, p.y + q.y + 4), IM_COL32(18, 20, 24, 215), 5);
                dl->AddText(p, IM_COL32(255, 255, 255, 255), t);
            }
        }
        if (moves && !(dragging && kind != MOVE)) {
            for (int p = 0; p < 3; p++) {
                const V3 u = ax[(p + 1) % 3], v = ax[(p + 2) % 3], q[4] = {c + (u + v) * (0.08f * L), c + u * (0.3f * L) + v * (0.08f * L), c + (u + v) * (0.3f * L), c + u * (0.08f * L) + v * (0.3f * L)};
                ImVec2 s[4];
                bool ok = true;
                for (int k = 0; k < 4; k++) { float x, y; ok &= toScreen(q[k], x, y, vw, vh); s[k] = ImVec2(ox + x, oy + y); }
                if (ok) dl->AddConvexPolyFilled(s, 4, active == 3 + p && kind == MOVE ? HOT : fade(AXIS_COL[p], 0.44f));
            }
            for (int a = 0; a < 3; a++) {
                float x, y, x0 = cx, y0 = cy;
                if (!tip(ax[a], moveL, x, y) || (all && !tip(ax[a], ringR * 1.08f, x0, y0))) continue;
                const bool hot = active == a && kind == MOVE;
                const ImU32 col = hot ? HOT : AXIS_COL[a];
                const ImVec2 p1(ox + x, oy + y), p0(ox + x0, oy + y0);
                dl->AddLine(p0, p1, col, hot ? 3.5f : 2.6f);
                ImVec2 d(p1.x - C.x, p1.y - C.y);
                const float len = std::max(1.0f, std::hypot(d.x, d.y));
                d = ImVec2(d.x / len, d.y / len);
                const ImVec2 n(-d.y, d.x);
                dl->AddTriangleFilled(ImVec2(p1.x + d.x * 14, p1.y + d.y * 14), ImVec2(p1.x + n.x * 6, p1.y + n.y * 6), ImVec2(p1.x - n.x * 6, p1.y - n.y * 6), col);
            }
        }
        if (scales && !(dragging && kind != SCALE)) for (int a = 0; a < 3; a++) {
            float x, y;
            if (!tip(own[a], scaleL, x, y)) continue;
            const bool hot = active == a && kind == SCALE;
            const ImU32 col = hot ? HOT : AXIS_COL[a];
            const ImVec2 p1(ox + x, oy + y);
            dl->AddLine(C, p1, all && !hot ? fade(col, 0.5f) : col, hot ? 3.5f : all ? 1.6f : 2.6f);
            const float r = all ? 5.0f : 6.0f;
            dl->AddRectFilled(ImVec2(p1.x - r, p1.y - r), ImVec2(p1.x + r, p1.y + r), col, 1.5f);
        }
        if (gizmoMode != TURN && !(dragging && kind == TURN)) dl->AddCircleFilled(C, 6, active == 6 ? HOT : IM_COL32(235, 235, 240, 230));
        return false;
    }
    // ---- dragging
    ImGuiIO& io = ImGui::GetIO();
    const bool snapNow = snap || io.KeyCtrl;
    // matrix of the parent (rotation + translation only): deltas of the world → space of the parent
    M4 parentRot = M4::identity();
    if (const int pid = (int)(*e)["parent"].num(0)) {
        M4 pw;
        if (edit->entityWorld(pid, pw)) {
            V3 s(V3(pw.m[0], pw.m[1], pw.m[2]).len(), V3(pw.m[4], pw.m[5], pw.m[6]).len(), V3(pw.m[8], pw.m[9], pw.m[10]).len());
            for (int i = 0; i < 3; i++) { pw.m[i] /= std::max(1e-6f, s.x); pw.m[4 + i] /= std::max(1e-6f, s.y); pw.m[8 + i] /= std::max(1e-6f, s.z); }
            pw.m[12] = pw.m[13] = pw.m[14] = 0;
            parentRot = pw;
        }
    }
    auto toParent = [&](V3 d) { return inverse(parentRot).dir(d); };
    V3 ro, rd;
    mouseRay(mx, my, vw, vh, ro, rd);
    // the point of the ray nearest to the line (c, axis)
    auto axisParam = [&](V3 axis) {
        V3 w0 = ro - c;
        float a = rd.dot(rd), b = rd.dot(axis), cc = axis.dot(axis), d = rd.dot(w0), ee = axis.dot(w0);
        float den = a * cc - b * b;
        if (std::fabs(den) < 1e-6f) return 0.0f;
        return (a * ee - b * d) / den;
    };
    auto planeHit = [&](V3 n, V3& out) {
        float den = rd.dot(n);
        if (std::fabs(den) < 1e-5f) return false;
        float t = (c - ro).dot(n) / den;
        if (t < 0) return false;
        out = ro + rd * t;
        return true;
    };
    /** Where on a ring the mouse points. A ring that is seen from the side is read off along its nearest edge. */
    auto ringAngle = [&](int a, float& angle) {
        V3 u, v, hit;
        around(a, u, v);
        const V3 n = ringAxis(a);
        if (std::fabs(n.dot(toCam)) > 0.2f && planeHit(n, hit)) { const V3 d = hit - c; if (d.len() < 1e-5f) return false; angle = std::atan2(d.dot(v), d.dot(u)); return true; }
        float bestD = 1e9f;
        for (int k = 0; k < 180; k++) {
            const float t = 6.2831853f * (float)k / 180;
            const V3 r = u * std::cos(t) + v * std::sin(t);
            float x, y;
            if (r.dot(toCam) < 0 || !tip(r, ringR, x, y)) continue;
            if (const float d = std::hypot(mx - x, my - y); d < bestD) { bestD = d; angle = t; }
        }
        return bestD < 1e8f;
    };
    if (hover >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        gizmoAxis = hover;
        gizmoKind = kind;
        gizmoStartVal = *e;
        gizmoAccum[0] = gizmoAccum[1] = gizmoAccum[2] = 0;
        gizmoStartMouse[0] = mx; gizmoStartMouse[1] = my;
        gizmoStartPos = c;
        gizmoLastAngle = 0;
        if (kind == MOVE) {
            if (hover < 3) gizmoStartHit = c + ax[hover] * axisParam(ax[hover]);
            else if (hover < 6) planeHit(ax[hover - 3], gizmoStartHit);
            else planeHit(camFwd(), gizmoStartHit);
        }
        if (kind == TURN && hover < 4) { ringAngle(hover, gizmoStartAngle); gizmoLastAngle = gizmoStartAngle; for (int i = 0; i < 3; i++) gizmoAxes[i] = ringAxis(hover); }
        // Alt + drag = copy (as in Unreal)
        if (io.KeyAlt) { duplicateChosen(V3()); gizmoStartVal = *selEntity(); }
        matesBegin();
        return true;
    }
    if (gizmoAxis < 0) return hover >= 0;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) { gizmoAxis = -1; mates.clear(); snapshot(); return true; }
    Json& ent = *selEntity();
    const Json& st = gizmoStartVal;
    if (kind == MOVE) {
        V3 delta;
        if (gizmoAxis < 3) delta = c + ax[gizmoAxis] * axisParam(ax[gizmoAxis]) - gizmoStartHit;
        else {
            V3 hit;
            V3 n = gizmoAxis < 6 ? ax[gizmoAxis - 3] : camFwd();
            if (!planeHit(n, hit)) return true;
            delta = hit - gizmoStartHit;
        }
        V3 p0 = jv3(st["pos"], 0);
        V3 np = p0 + toParent(delta);
        if (snapNow) { np.x = std::round(np.x / snapMove) * snapMove; np.y = std::round(np.y / snapMove) * snapMove; np.z = std::round(np.z / snapMove) * snapMove;
            // only the axes being moved
            if (gizmoAxis < 3 && !local) { if (gizmoAxis != 0) np.x = p0.x; if (gizmoAxis != 1) np.y = p0.y; if (gizmoAxis != 2) np.z = p0.z; } }
        if (gizmoAxis == 6 && io.KeyShift) {
            // Shift and the middle: over whatever is under the mouse, standing on it
            V3 hit, n, lo, hi;
            if (edit->surface(ro, rd, withChildren(chosen()), hit, n) && boundsOf(selected, lo, hi)) np = p0 + toParent(hit + V3(0, c.y - lo.y, 0) - gizmoStartPos);
        }
        ent.set("pos", v3j(np));
        applySelected();
        matesFollow();
    } else if (kind == TURN) {
        const M4 before = parentRot * M4::rotate(jv3(st["rot"], 0));
        M4 now;
        if (gizmoAxis == 6) {
            // as if a ball were rolled under the mouse
            const V3 f = camFwd(), r = f.cross(V3(0, 1, 0)).norm(), up = r.cross(f);
            now = axisAngle(up, (mx - gizmoStartMouse[0]) * 0.5f) * axisAngle(r, (my - gizmoStartMouse[1]) * 0.5f) * before;
        } else {
            // the axes of the object turn with it: the ring keeps the axis it had when the drag began
            if (float a; ringAngle(gizmoAxis, a)) {
                float step = a - gizmoLastAngle;
                while (step > 3.1415927f) step -= 6.2831853f;
                while (step < -3.1415927f) step += 6.2831853f;
                gizmoLastAngle = a;
                if (std::fabs(step) < 2.6f) gizmoAccum[0] += step * 57.2957795f;
            }
            gizmoAccum[1] = snapNow ? std::round(gizmoAccum[0] / snapRot) * snapRot : gizmoAccum[0];
            now = axisAngle(gizmoAxes[0], gizmoAccum[1]) * before;
        }
        ent.set("rot", v3j(eulerFrom(inverse(parentRot) * now)));
        applySelected();
        matesFollow();
    } else if (kind == SCALE) {
        V3 s0 = jv3(st["scale"], 1);
        V3 ns = s0;
        if (gizmoAxis == 6) {
            float k = std::max(0.02f, 1 + (mx - gizmoStartMouse[0] - (my - gizmoStartMouse[1])) * 0.008f);
            ns = s0 * k;
        } else if (gizmoAxis < 3) {
            float x = cx, y = cy;
            tip(own[gizmoAxis], scaleL, x, y);
            float vx = x - cx, vy = y - cy, len = std::max(4.0f, std::hypot(vx, vy));
            float k = std::max(0.02f, 1 + ((mx - gizmoStartMouse[0]) * vx + (my - gizmoStartMouse[1]) * vy) / (len * len));
            float* comp = gizmoAxis == 0 ? &ns.x : gizmoAxis == 1 ? &ns.y : &ns.z;
            *comp *= k;
        }
        if (snapNow) { ns.x = std::max(snapScale, std::round(ns.x / snapScale) * snapScale); ns.y = std::max(snapScale, std::round(ns.y / snapScale) * snapScale); ns.z = std::max(snapScale, std::round(ns.z / snapScale) * snapScale); }
        ent.set("scale", v3j(ns));
        applySelected();
        matesFollow();
    }
    return true;
}

void Editor::axisWidget(float ox, float oy, float vw) {
    // small axis widget in the upper right corner (click = view along an axis)
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float R = 34;
    ImVec2 c(ox + vw - R - 14, oy + R + 14);
    dl->AddCircleFilled(c, R + 6, IM_COL32(20, 22, 26, 150));
    M4 view = M4::lookAt(V3(0, 0, 0), camFwd(), V3(0, 1, 0));
    struct A { V3 d; ImU32 col; const char* n; float yaw, pitch; };
    A axes[6] = {{V3(1, 0, 0), AXIS_COL[0], "X", -1.5708f, 0}, {V3(0, 1, 0), AXIS_COL[1], "Y", yaw, -1.5607f}, {V3(0, 0, 1), AXIS_COL[2], "Z", 3.14159f, 0},
                 {V3(-1, 0, 0), AXIS_COL[0] & 0x80ffffff, "", 1.5708f, 0}, {V3(0, -1, 0), AXIS_COL[1] & 0x80ffffff, "", yaw, 1.5607f}, {V3(0, 0, -1), AXIS_COL[2] & 0x80ffffff, "", 0, 0}};
    // farthest first
    int order[6] = {0, 1, 2, 3, 4, 5};
    std::sort(order, order + 6, [&](int a, int b) { return view.dir(axes[a].d).z < view.dir(axes[b].d).z; });
    ImGuiIO& io = ImGui::GetIO();
    // a click looks along an axis, a drag on the ball turns the view
    static float rolled = -1;
    const bool over = std::hypot(io.MousePos.x - c.x, io.MousePos.y - c.y) < R + 8;
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) rolled = 0;
    if (rolled >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        rolled += std::fabs(io.MouseDelta.x) + std::fabs(io.MouseDelta.y);
        if (rolled >= 4) { const V3 pv = pivot(); yaw -= io.MouseDelta.x * 0.012f; pitch = std::clamp(pitch - io.MouseDelta.y * 0.012f, -1.55f, 1.55f); camEye = pv - camFwd() * pivotDist; }
    }
    if (over || rolled >= 0) dl->AddCircle(c, R + 6, IM_COL32(255, 255, 255, 60), 0, 1.5f);
    for (int k : order) {
        V3 v = view.dir(axes[k].d);
        ImVec2 p(c.x + v.x * R, c.y - v.y * R);
        if (axes[k].n[0]) dl->AddLine(c, p, axes[k].col, 2.5f);
        dl->AddCircleFilled(p, axes[k].n[0] ? 9 : 6, axes[k].col);
        if (axes[k].n[0]) dl->AddText(ImVec2(p.x - 4, p.y - 8), IM_COL32(15, 15, 15, 255), axes[k].n);
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && rolled < 4 && rolled >= 0 && std::hypot(io.MousePos.x - p.x, io.MousePos.y - p.y) < 10) {
            V3 pv = pivot();
            yaw = axes[k].yaw; pitch = axes[k].pitch;
            camEye = pv - camFwd() * pivotDist;
        }
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) rolled = -1;
}

// ---------------------------------------------------------------------------- Scene view

void Editor::sceneView(float dt) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool open = panel("Scene");
    ImGui::PopStyleVar();
    if (!open) { ImGui::End(); return; }
    ImVec2 avail = ImGui::GetContentRegionAvail();
    int w = std::max(16, (int)avail.x), h = std::max(16, (int)avail.y);
    ImVec2 origin = ImGui::GetCursorScreenPos();
    ensureTarget(sceneRT, pixels(w), pixels(h));
    ImGuiIO& io = ImGui::GetIO();
    float mx = io.MousePos.x - origin.x, my = io.MousePos.y - origin.y;
    bool hovered = ImGui::IsWindowHovered() && mx >= 0 && my >= 0 && mx < w && my < h && (shell.phone || std::hypot(mx - ((float)w - 48), my - 48) > 42);        // the ball in the corner takes its own clicks
    if (filmOn() && ImGui::IsMouseHoveringRect(room->insetA, room->insetB)) hovered = false;
    bool focused = ImGui::IsWindowFocused();
    static bool flying = false, orbiting = false, panning = false, framing = false;
    static ImVec2 frameFrom;
    static std::vector<int> frameBase, frameNow;
    bool frameDrawn = false;
    // ---- camera
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) { flying = true; ImGui::SetWindowFocus(); }
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && io.KeyAlt) orbiting = true;
    if (hovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) || (gizmoMode == 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt))) panning = true;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) flying = false;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) orbiting = false;
    // while one flies the pointer is held, so that the view does not stop turning at the edge of the screen
    float turnX = io.MouseDelta.x, turnY = io.MouseDelta.y;
    if (!play && !shell.phone && shell.hold) if (float x, y; shell.hold(flying, x, y)) { turnX = x; turnY = y; }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle) && !(gizmoMode == 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left))) panning = false;
    if (shell.phone && !play) {                             // one finger turns the view, two move it and come nearer
        static bool turning = false;
        static float moved = 0;
        const bool two = shell.fingers >= 2 && !(filmOn() && room->pinching);
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { turning = true; moved = 0; }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if (turning && moved < 12 && hovered && gizmoAxis < 0 && !terrainOn()) { edit->setEditorCamera(camEye, pivot(), viewFov, viewUp); edit->setLocked(lockedOnes()); if (const int id = edit->pick(mx, my); id || !manyTaps) select(id, manyTaps); }         // a tap
            turning = false;
        }
        if (two) {
            const V3 f = camFwd(), r = f.cross(V3(0, 1, 0)).norm(), u = r.cross(f), pv = pivot();
            const float nd = std::clamp(pivotDist / std::max(0.2f, shell.pinch), 0.5f, 600.0f);
            camEye = pv - camFwd() * nd + (r * -shell.panX + u * shell.panY) * (nd * 0.0022f);
            pivotDist = nd;
            moved = 100;
        } else if (turning && gizmoAxis < 0 && !brushing) {
            moved += std::fabs(io.MouseDelta.x) + std::fabs(io.MouseDelta.y);
            if (moved >= 12) {
                const V3 pv = pivot();
                yaw -= io.MouseDelta.x * 0.008f * mouseSpeed;
                pitch = std::clamp(pitch - io.MouseDelta.y * 0.008f * mouseSpeed * mouseUp, -1.55f, 1.55f);
                camEye = pv - camFwd() * pivotDist;
            }
        }
    } else if (flying) {
        yaw -= turnX * 0.0045f * mouseSpeed;
        pitch = std::max(-1.55f, std::min(1.55f, pitch - turnY * 0.0045f * mouseSpeed * mouseUp));
        V3 f = camFwd(), r = f.cross(V3(0, 1, 0)).norm();
        float sp = flySpeed * (io.KeyShift ? 3.0f : 1.0f) * dt;
        if (ImGui::IsKeyDown(ImGuiKey_W)) camEye += f * sp;
        if (ImGui::IsKeyDown(ImGuiKey_S)) camEye += f * -sp;
        if (ImGui::IsKeyDown(ImGuiKey_D)) camEye += r * sp;
        if (ImGui::IsKeyDown(ImGuiKey_A)) camEye += r * -sp;
        if (ImGui::IsKeyDown(ImGuiKey_E)) camEye += V3(0, sp, 0);
        if (ImGui::IsKeyDown(ImGuiKey_Q)) camEye += V3(0, -sp, 0);
        if (io.MouseWheel != 0) flySpeed = std::max(0.5f, std::min(200.0f, flySpeed * std::pow(1.2f, io.MouseWheel)));
    } else if (orbiting) {
        V3 pv = pivot();
        yaw -= io.MouseDelta.x * 0.006f * mouseSpeed;
        pitch = std::max(-1.55f, std::min(1.55f, pitch - io.MouseDelta.y * 0.006f * mouseSpeed * mouseUp));
        camEye = pv - camFwd() * pivotDist;
    } else if (panning) {
        V3 f = camFwd(), r = f.cross(V3(0, 1, 0)).norm(), u = r.cross(f);
        camEye += (r * -io.MouseDelta.x + u * io.MouseDelta.y) * (pivotDist * 0.0016f);
    } else if (hovered && io.MouseWheel != 0) {
        V3 pv = pivot();
        float nd = std::max(0.5f, std::min(600.0f, pivotDist * std::pow(0.86f, io.MouseWheel * wheelSpeed)));
        camEye = pv - camFwd() * nd;
        pivotDist = nd;
    }
    if (focused && !flying && !io.WantTextInput && !play) {
        objectKeys(true);
    }
    // ---- handles and picking
    bool gizmoHot = false;
    const bool shaping = !flying && !orbiting && !panning && (strew.on ? strewBrush(mx, my, (float)w, (float)h, hovered) : terrainBrush(mx, my, (float)w, (float)h, hovered, dt));
    if (shaping) gizmoHot = true;
    else if (!play && selected && !terrainOn() && !flying && !orbiting) gizmoHot = gizmo(origin.x, origin.y, mx, my, (float)w, (float)h, hovered, false);
    if (!shell.phone && !play && hovered && !flying && !orbiting && gizmoMode != 0 && !io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !gizmoHot) {
        edit->setEditorCamera(camEye, pivot(), viewFov, viewUp);
        edit->setLocked(lockedOnes());
        const int id = edit->pick(mx, my);
        const bool more = io.KeyShift || io.KeyCtrl;
        frameBase = more ? chosen() : std::vector<int>();
        if (id || !more) select(id, more);
        framing = true;
        frameFrom = ImVec2(mx, my);
    }
    // a frame that is drawn with the mouse takes everything whose middle is in it
    if (framing) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || gizmoAxis >= 0 || play) framing = false;
        else if (std::hypot(mx - frameFrom.x, my - frameFrom.y) > 7) {
            const float x0 = std::min(mx, frameFrom.x), x1 = std::max(mx, frameFrom.x), y0 = std::min(my, frameFrom.y), y1 = std::max(my, frameFrom.y);
            std::vector<int> in = frameBase;
            for (const Json& o : sceneJson()["entities"].items()) {
                const int oid = (int)o["id"].num();
                const std::string shape = o["shape"].str();
                V3 at;
                float x, y;
                if (o["locked"].boolean(false) || (o["model"].str().empty() && (shape == "plane" || shape == "water")) || !edit->entityMiddle(oid, at) || !toScreen(at, x, y, (float)w, (float)h)) continue;
                if (x > x0 && x < x1 && y > y0 && y < y1 && std::find(in.begin(), in.end(), oid) == in.end()) in.push_back(oid);
            }
            if (in != frameNow) { selectThese(in); frameNow = in; }
            frameDrawn = true;
        }
        if (!framing) frameNow.clear();
    }
    if (filmOn() && room->maker && sceneRT.view.hasLast) {          // a video is being made: the card belongs to it, the scene stays as it was seen last
        ImGui::Image((ImTextureID)(intptr_t)sceneRT.color, ImVec2((float)w, (float)h));
        ImGui::End();
        return;
    }
    // ---- render
    Engine* eng = play ? play.get() : edit.get();
    Input none;
    if (!play) {
        edit->setEditorCamera(camEye, pivot(), viewFov, viewUp);
        edit->setEditorOverlay(true);
        { Spent t{spentNow, "objects"}; edit->frame(dt, w, h, none); }
    }
    FrameData fd = eng->frameData();
    fd.width = w; fd.height = h;
    fd.view = M4::lookAt(camEye, pivot(), viewUp);
    fd.proj = M4::perspective(viewFov, (float)w / h, 0.1f, 500);
    fd.camPos = camEye;
    fd.grid = showGrid;
    if (!showColliders) { fd.lines.clear(); fd.lineColors.clear(); }
    if (filmOn()) { filmLines(fd); fd.smooth = true; }
    if (walkable.on && !play) walkableLines(fd);
    for (const auto& l : brushRing) { fd.lines.push_back(l); fd.lineColors.push_back({1, 0.55f, 0.2f, 1}); }
    fd.tris2d.clear();
    fd.batches2d.clear();
    if (play) { V3 f = camFwd(); fd.shadowCenter = pivot() + V3(f.x, 0, f.z) * (fd.shadowSize * 0.3f); }
    Spent drawing{spentNow, "picture"};
    if (!shell.phone || play || (filmOn() && room->playing) || !sceneRests(fd)) renderer.draw(sceneRT.view, play ? playAssets : editAssets, fd, eng->meshes(), eng->textures(), sceneRT.color);
    ImGui::Image((ImTextureID)(intptr_t)sceneRT.color, ImVec2((float)w, (float)h));
    // dropping assets from the Project
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("VX_ASSET")) {
            std::string s((const char*)pl->Data, pl->DataSize);
            size_t bar = s.find('|');
            edit->setEditorCamera(camEye, pivot(), viewFov, viewUp);
            int target = edit->pick(mx, my);
            Json* te = project::entity(proj, target, sceneName);
            if (te && (*te)["shape"].str() == "plane" && s.substr(0, bar) != "image") target = 0;   // on the floor = a new object
            V3 at = groundAt(mx, my, (float)w, (float)h), o, d, hit, n;
            mouseRay(mx, my, (float)w, (float)h, o, d);
            if (edit->surface(o, d, {}, hit, n)) at = hit;                                           // on what is there: a table, a hill, a roof
            dropAssetOnScene(s.substr(bar + 1), s.substr(0, bar), at, target);
        }
        ImGui::EndDragDropTarget();
    }
    if (!play && !filmOn() && scriptOnly()) {
        const std::string file = proj["scripts"].has("main.vx") ? "main.vx" : proj["scripts"].fields().begin()->first;
        const float bw = 330;
        ImGui::SetCursorScreenPos(ImVec2(origin.x + ((float)w - bw) * 0.5f, origin.y + (float)h * 0.5f - 60));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.08f, 0.09f, 0.88f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
        ImGui::BeginChild("made by a script", ImVec2(bw, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::TextWrapped("This world is generated by %s when the game starts. Objects added here are included.", file.c_str());
        ImGui::Dummy(ImVec2(0, 4));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.28f, 0.30f, 0.35f, 1));
        if (ImGui::Button("Play", ImVec2(142, 34))) startPlay();
        ImGui::SameLine(0, 12);
        if (ImGui::Button("Open the script", ImVec2(142, 34))) { openScript(file); if (shell.phone) sheet = "Scripts"; else ImGui::SetWindowFocus("Scripts"); }
        ImGui::PopStyleColor();
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();
    }
    if (!play && selected && !terrainOn() && !(filmOn() && room->playing)) gizmo(origin.x, origin.y, mx, my, (float)w, (float)h, hovered, true);
    if (frameDrawn) {
        ImDrawList* d = ImGui::GetWindowDrawList();
        const ImVec2 a(origin.x + std::min(mx, frameFrom.x), origin.y + std::min(my, frameFrom.y)), b(origin.x + std::max(mx, frameFrom.x), origin.y + std::max(my, frameFrom.y));
        d->AddRectFilled(a, b, accent32(32), 2);
        d->AddRect(a, b, accent32(210), 2, 0, 1.4f);
    }
    if (!play && selected && !filmOn()) {
        // how many, how large, how far from each other
        V3 lo, hi, p, q;
        bool any = false;
        const std::vector<int> ids = also.size() < 200 ? chosen() : std::vector<int>{selected};
        for (int id : ids) { V3 a, b; if (!edit->entityMiddle(id, a)) continue; a = edit->entityBoundsMin(id); b = edit->entityBoundsMax(id); if (!any) { lo = a; hi = b; any = true; } else { lo = V3(std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)); hi = V3(std::max(hi.x, b.x), std::max(hi.y, b.y), std::max(hi.z, b.z)); } }
        char t[200];
        int n = snprintf(t, sizeof t, "%.2f × %.2f × %.2f m", (double)(hi.x - lo.x), (double)(hi.y - lo.y), (double)(hi.z - lo.z));
        if (also.size() == 1 && ids.size() == 2 && edit->entityMiddle(ids[0], p) && edit->entityMiddle(ids[1], q)) n += snprintf(t + n, sizeof t - (size_t)n, T("     distance %.2f m"), (double)(p - q).len());
        else if (!also.empty()) n += snprintf(t + n, sizeof t - (size_t)n, T("     %d objects"), (int)also.size() + 1);
        const float under = w < h ? 114.0f : 60.0f;                      // on a phone below the buttons; upright they have two lines
        if (any && shell.phone) ImGui::GetWindowDrawList()->AddText(ImVec2(origin.x + shell.edge[0] + 13, origin.y + shell.edge[1] + under + 1), IM_COL32(0, 0, 0, 150), t);
        if (any) ImGui::GetWindowDrawList()->AddText(shell.phone ? ImVec2(origin.x + shell.edge[0] + 12, origin.y + shell.edge[1] + under) : ImVec2(origin.x + 12, origin.y + (float)h - 24), IM_COL32(220, 224, 232, 190), t);
    }
    // on a phone the scene lies under the edges and, upright, under the buttons at the bottom
    if (shell.phone) { if (filmOn()) filmOverlay(origin, (float)w - shell.edge[2], (float)h - (w < h ? 58.0f : 0.0f)); ImGui::End(); return; }
    axisWidget(origin.x, origin.y, (float)w);
    if (filmOn()) { filmOverlay(origin, (float)w, (float)h); ImGui::End(); return; }
    // overlay bar (upper left corner)
    ImGui::SetCursorScreenPos(ImVec2(origin.x + 8, origin.y + 8));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.08f, 0.09f, 0.82f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 5);
    ImGui::BeginChild("nakladka", ImVec2(0, 0), ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    if (icons::button("grid", "grid", showGrid, "Grid", 26)) showGrid = !showGrid;
    ImGui::SameLine(0, 3);
    if (icons::button("colliders", "cube", showColliders, "Colliders and lights", 26)) showColliders = !showColliders;
    ImGui::SameLine(0, 3);
    if (icons::button("walkable", "plane", walkable.on, "Walkable area", 26)) { walkable.on = !walkable.on; walkable.seen = -1; }
    ImGui::SameLine(0, 3);
    if (icons::button("statistics", "curve", showStats, "Statistics", 26)) showStats = !showStats;
    ImGui::SameLine(0, 8);
    ImGui::SetNextItemWidth(90);
    ImGui::SliderFloat("##lot", &flySpeed, 0.5f, 100, T("flight %.0f"), ImGuiSliderFlags_Logarithmic);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Camera fly speed (right mouse button + W A S D; the wheel adjusts it while flying)");
    if (!play) {
        ImGui::SameLine(0, 8);
        if (icons::button("light", "light", false, "Lighting and weather", 26) || wantLight) { wantLight = false; ImGui::OpenPopup("light and weather"); }
        if (ImGui::BeginPopup("light and weather")) { lightPanel(); ImGui::EndPopup(); }
    }
    if (showStats) {
        ImGui::Text("Draw calls: %d   Triangles: %d   Objects: %zu   %.0f FPS", renderer.stats.draws, renderer.stats.triangles, eng->entityCount(), fps);
        ImGui::Text("Lights: %zu   Bones: %zu", fd.lights.size(), fd.bones.size() / 16);
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    if (play) {
        ImGui::GetWindowDrawList()->AddRect(origin, ImVec2(origin.x + w, origin.y + h), accent32(200), 0.0f, 0, 2.0f);
        ImGui::GetWindowDrawList()->AddText(ImVec2(origin.x + 10, origin.y + h - 24), IM_COL32(255, 190, 140, 255), T("The game is running – scene view from the editor camera"));
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------- Game view

void Editor::gameView(float dt) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool open = panel("Game");
    ImGui::PopStyleVar();
    if (!open) {
        ImGui::End();
        if (play) { Input none; tickPlay(dt, none); }
        return;
    }
    // bar: aspect ratio, pause
    if (shell.phone) ImGui::SetCursorPos(ImVec2(0, 0)); else {
    ImGui::SetCursorPos(ImVec2(8, 4));
    const char* aspects[] = {"Any aspect", "16:9 (PC)", "9:16 (phone)", "4:3"};
    ImGui::SetNextItemWidth(150);
    ImGui::Combo("##prop", &gameAspect, aspects, 4);
    ImGui::SameLine();
    if (!play) ImGui::TextDisabled("Preview from the initial camera – press Play to start");
    else ImGui::TextColored(paused ? ImVec4(1, 0.8f, 0.3f, 1) : ImVec4(0.45f, 0.85f, 0.45f, 1), paused ? T("PAUSED") : T("The game is running – keyboard and mouse input is sent to the game"));
    }
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float aw = avail.x, ah = avail.y - (shell.phone ? 0 : 2);
    float W = aw, H = ah;
    if (gameAspect && !shell.phone) {
        float r = gameAspect == 1 ? 16.0f / 9 : gameAspect == 2 ? 9.0f / 16 : 4.0f / 3;
        if (aw / ah > r) W = ah * r; else H = aw / r;
    }
    int w = std::max(16, (int)W), h = std::max(16, (int)H);
    gameW = w; gameH = h;
    ensureTarget(gameRT, pixels(w), pixels(h));
    ImVec2 base = ImGui::GetCursorScreenPos();
    ImVec2 origin(base.x + (aw - w) * 0.5f, base.y + (ah - h) * 0.5f);
    ImGuiIO& io = ImGui::GetIO();
    float mx = io.MousePos.x - origin.x, my = io.MousePos.y - origin.y;
    bool hovered = ImGui::IsWindowHovered() && mx >= 0 && my >= 0 && mx < w && my < h;
    if (play) {
        Input in;
        const bool held = shell.hold && shell.hold(play->mouseLocked(), in.moveX, in.moveY);        // the game has the pointer
        in.relative = held;
        gameHasKeys = held || ImGui::IsWindowFocused();
        if (held || hovered || ImGui::IsWindowFocused()) {
            struct K { ImGuiKey k; const char* n; } keys[] = {
                {ImGuiKey_LeftArrow, "left"}, {ImGuiKey_RightArrow, "right"}, {ImGuiKey_UpArrow, "up"}, {ImGuiKey_DownArrow, "down"},
                {ImGuiKey_Space, "space"}, {ImGuiKey_Enter, "enter"}, {ImGuiKey_LeftShift, "shift"}, {ImGuiKey_LeftCtrl, "ctrl"}, {ImGuiKey_Tab, "tab"},
                {ImGuiKey_LeftAlt, "alt"}, {ImGuiKey_PageUp, "pageup"}, {ImGuiKey_PageDown, "pagedown"}, {ImGuiKey_Home, "home"}, {ImGuiKey_End, "end"}, {ImGuiKey_Insert, "insert"}, {ImGuiKey_Delete, "delete"},
                {ImGuiKey_Backspace, "backspace"}, {ImGuiKey_Comma, "comma"}, {ImGuiKey_Period, "period"}, {ImGuiKey_Slash, "slash"}, {ImGuiKey_Semicolon, "semicolon"}, {ImGuiKey_Minus, "minus"}, {ImGuiKey_Equal, "equal"},
                {ImGuiKey_LeftBracket, "["}, {ImGuiKey_RightBracket, "]"}, {ImGuiKey_Escape, "escape"}};
            for (auto& k : keys) if (ImGui::IsKeyDown(k.k)) in.keysDown.push_back(k.n);
            for (int c = 0; c < 12; c++) if (ImGui::IsKeyDown((ImGuiKey)(ImGuiKey_F1 + c))) in.keysDown.push_back("f" + std::to_string(c + 1));
            for (int c = 0; c < 26; c++) if (ImGui::IsKeyDown((ImGuiKey)(ImGuiKey_A + c))) in.keysDown.push_back(std::string(1, (char)('a' + c)));
            for (int c = 0; c < 10; c++) if (ImGui::IsKeyDown((ImGuiKey)(ImGuiKey_0 + c))) in.keysDown.push_back(std::string(1, (char)('0' + c)));
        }
        if (shell.controls) shell.controls(in);
        in.mouseX = held ? w * 0.5f : mx; in.mouseY = held ? h * 0.5f : my;
        if (hovered || held) { in.wheel = io.MouseWheel; for (int b = 0; b < 3; b++) in.mouse[b] = ImGui::IsMouseDown(b); }
        if (shell.phone) { for (const Touch& t : shell.touches) in.touches.push_back({t.id, t.x - origin.x, t.y - origin.y, t.down}); }
        else if (hovered && ImGui::IsMouseDown(ImGuiMouseButton_Left)) in.touches.push_back({0, mx, my, true});
        tickPlay(dt, in);
        renderer.draw(gameRT.view, playAssets, play->frameData(), play->meshes(), play->textures(), gameRT.color);
    } else {
        // preview: the scene of the editor seen by the start camera, without the helpers
        edit->setEditorOverlay(false);
        FrameData fd = edit->frameData();
        const Json& cam = sceneJson()["environment"]["camera"];
        V3 p = cam["pos"].isArr() ? V3((float)cam["pos"][0].num(), (float)cam["pos"][1].num(), (float)cam["pos"][2].num()) : V3(0, 6, 12);
        V3 t = cam["target"].isArr() ? V3((float)cam["target"][0].num(), (float)cam["target"][1].num(), (float)cam["target"][2].num()) : V3(0, 0, 0);
        fd.width = w; fd.height = h;
        fd.view = M4::lookAt(p, t, V3(0, 1, 0));
        fd.proj = M4::perspective((float)cam["fov"].num(60), (float)w / h, 0.1f, 500);
        fd.camPos = p;
        V3 f = (t - p).norm();
        fd.shadowCenter = t + V3(f.x, 0, f.z) * (fd.shadowSize * 0.3f);
        fd.grid = false;
        fd.lines.clear();
        fd.lineColors.clear();
        for (auto& it : fd.items) it.selected = false;
        fd.tris2d.clear();
        fd.batches2d.clear();
        renderer.draw(gameRT.view, editAssets, fd, edit->meshes(), edit->textures(), gameRT.color);
        edit->setEditorOverlay(true);
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Image((ImTextureID)(intptr_t)gameRT.color, ImVec2((float)w, (float)h));
    if (play && !play->error().empty()) {
        ImGui::SetCursorScreenPos(ImVec2(origin.x + 10, origin.y + h - 60));
        if (ImGui::Button("Show error in script")) {
            std::string e = play->error();
            size_t ln = e.find("Line ");
            int line = ln != std::string::npos ? std::atoi(e.c_str() + ln + 5) : -1;
            for (auto& [f, c] : proj["scripts"].fields()) if (e.find(f) != std::string::npos) { openScript(f, line); break; }
            if (line > 0 && e.find(".vx") == std::string::npos) openScript(codeFile, line);
        }
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------- assets onto the scene

void Editor::dropAssetOnScene(const std::string& name, const std::string& kind, V3 at, int targetId) {
    if (kind == "library") { fromLibrary(name, true, at, targetId); return; }
    if (play) { status(T("Stop the game before editing the scene")); return; }
    Json* target = targetId ? project::entity(proj, targetId, sceneName) : nullptr;
    auto place = [&](Json& e) {
        Json p = Json::array();
        p.push(std::round(at.x * 100) / 100); p.push(std::round(at.y * 100) / 100); p.push(std::round(at.z * 100) / 100);
        e.set("pos", p);
    };
    if (kind == "model") {
        Json e = project::newEntity(proj, "cube");
        std::string stem = name.substr(name.find_last_of('/') + 1);
        stem = stem.substr(0, stem.find_last_of('.'));
        e.set("name", stem);
        e.set("model", name);
        e.set("color", "#ffffff");
        // fitting the size: some models are in centimetres – about 1.8 m high
        int mi = edit->modelIndex(name);
        float k = 1;
        if (const ModelAsset* m = edit->model(mi)) {
            float hgt = std::max({m->bmax.y - m->bmin.y, (m->bmax.x - m->bmin.x) * 0.5f, 0.001f});
            if (hgt > 20 || hgt < 0.05f) k = 1.8f / hgt;
            k = std::round(k * 10000) / 10000;
            at.y -= m->bmin.y * k;
            if (!m->clips.empty()) {
                // prefer the clip "Idle/Survey/Walk", otherwise the first one
                std::string pick = m->clips[0].name;
                for (auto& c : m->clips) { std::string n = c.name; for (auto& ch : n) ch = (char)std::tolower((unsigned char)ch); if (n.find("idle") != std::string::npos || n.find("survey") != std::string::npos) { pick = c.name; break; } }
                e.set("animation", pick);
            }
        }
        Json sc = Json::array(); sc.push(k); sc.push(k); sc.push(k);
        e.set("scale", sc);
        place(e);
        addEntity(e, false);
        status(T("Added model ") + name);
    } else if (kind == "image") {
        if (target) { target->set("texture", name); if ((*target)["color"].str() == "#e0e0e0") target->set("color", "#ffffff"); select(targetId); applySelected(); snapshot(); status(T("Texture → ") + (*target)["name"].str()); }
        else {
            Json e = project::newEntity(proj, "cube");
            e.set("name", "Image");
            e.set("texture", name);
            e.set("color", "#ffffff");
            Json sc = Json::array(); sc.push(2.0); sc.push(2.0); sc.push(0.1); e.set("scale", sc);
            at.y += 1;
            place(e);
            addEntity(e, false);
        }
    } else if (kind == "sound") {
        if (target) { target->set("sound", name); select(targetId); applySelected(); snapshot(); status(T("Sound → ") + (*target)["name"].str() + T(" (looped, positional audio)")); }
        else {
            Json e = project::newEntity(proj, "sphere");
            e.set("name", "Sound");
            e.set("sound", name);
            e.set("visible", false);
            e.set("shadow", false);
            place(e);
            addEntity(e, false);
        }
    } else if (kind == "script") {
        // the first behaviour class of the file
        std::string src = proj["scripts"][name].str(), cls;
        size_t i = src.find("class ");
        if (i != std::string::npos) { size_t j = i + 6; while (j < src.size() && (std::isalnum((unsigned char)src[j]) || src[j] == '_')) cls += src[j++]; }
        if (target && !cls.empty()) { addBehaviour(*target, cls); select(targetId); applySelected(); snapshot(); status(T("Behaviour ") + cls + " → " + (*target)["name"].str()); }
        else status(cls.empty() ? T("This file contains no behaviour class (class Name(Behaviour))") : T("Drop the script on an object in the scene or in the Hierarchy"));
    } else if (kind == "prefab") {
        Json added = project::instancePrefab(proj, name, at, sceneName);
        if (added.size()) { rebuild(); select((int)added[0].num()); snapshot(); status(T("Added prefab instance: ") + name); }
    } else if (kind == "scene") switchScene(name);
    else if (kind == "graph") {
        if (target) { addBehaviour(*target, "Graph_" + name.substr(0, name.find('.'))); select(targetId); applySelected(); snapshot(); }
    }
}

}  // namespace vxe
