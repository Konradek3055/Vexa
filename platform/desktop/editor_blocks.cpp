// Editor of VX Engine: blocks that click together, like in Scratch. A stack begins with an event; loops and conditions hold other
// blocks; round and pointed pieces are values and go into the fields. The program is a tree, see src/app/visual.h.
#include "editor.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <functional>

#include "lang.h"

namespace vxe {

using visual::NodeDef;
using visual::Pin;
using visual::PinType;

namespace {

/** A place where the blocks in the hand may go. */
struct Slot { Json* list; size_t at; Json* holder; std::string pin; PinType type; ImVec2 pos; float w; };

struct Paint {
    ImDrawList* dl;
    float z;
    float row() const { return 34 * z; }
    float pad() const { return 9 * z; }
    float notch() const { return 14 * z; }
};

ImU32 shade(ImU32 c, float k) {
    ImVec4 v = ImGui::ColorConvertU32ToFloat4(c);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(std::min(1.0f, v.x * k), std::min(1.0f, v.y * k), std::min(1.0f, v.z * k), v.w));
}

/** The outline of a piece: a bump below, a notch above, both at the same place. */
void piece(const Paint& p, ImVec2 a, ImVec2 b, ImU32 c, bool top, bool bottom, bool hat) {
    const float r = 5 * p.z, n = p.notch(), d = 4 * p.z;
    ImDrawList* dl = p.dl;
    dl->PathClear();
    if (hat) { dl->PathLineTo(ImVec2(a.x, a.y)); dl->PathBezierCubicCurveTo(ImVec2(a.x + 25 * p.z, a.y - 17 * p.z), ImVec2(a.x + 70 * p.z, a.y - 17 * p.z), ImVec2(a.x + 100 * p.z, a.y)); }
    else {
        dl->PathArcTo(ImVec2(a.x + r, a.y + r), r, IM_PI, IM_PI * 1.5f);
        if (top) { dl->PathLineTo(ImVec2(a.x + n, a.y)); dl->PathLineTo(ImVec2(a.x + n + d, a.y + d)); dl->PathLineTo(ImVec2(a.x + n + 3 * d, a.y + d)); dl->PathLineTo(ImVec2(a.x + n + 4 * d, a.y)); }
    }
    dl->PathArcTo(ImVec2(b.x - r, a.y + r), r, IM_PI * 1.5f, IM_PI * 2);
    dl->PathArcTo(ImVec2(b.x - r, b.y - r), r, 0, IM_PI * 0.5f);
    if (bottom) { dl->PathLineTo(ImVec2(a.x + n + 4 * d, b.y)); dl->PathLineTo(ImVec2(a.x + n + 3 * d, b.y + d)); dl->PathLineTo(ImVec2(a.x + n + d, b.y + d)); dl->PathLineTo(ImVec2(a.x + n, b.y)); }
    dl->PathArcTo(ImVec2(a.x + r, b.y - r), r, IM_PI * 0.5f, IM_PI);
    const ImVector<ImVec2> line = dl->_Path;
    dl->PathFillConcave(c);
    dl->AddPolyline(line.Data, line.Size, shade(c, 0.72f), ImDrawFlags_Closed, 1.2f * p.z);
}

/** Values: round for numbers and texts, pointed for yes and no. */
void pill(const Paint& p, ImVec2 a, ImVec2 b, ImU32 c, PinType t) {
    const float h = (b.y - a.y) * 0.5f;
    if (t == PinType::Bool) {
        const ImVec2 q[6] = {{a.x, a.y + h}, {a.x + h, a.y}, {b.x - h, a.y}, {b.x, a.y + h}, {b.x - h, b.y}, {a.x + h, b.y}};
        p.dl->AddConvexPolyFilled(q, 6, c);
        p.dl->AddPolyline(q, 6, shade(c, 0.72f), ImDrawFlags_Closed, 1.2f * p.z);
    } else {
        p.dl->AddRectFilled(a, b, c, h);
        p.dl->AddRect(a, b, shade(c, 0.72f), h, 0, 1.2f * p.z);
    }
}

bool holdsBlock(const Json& v) { return v.isObj() && v["block"].isObj(); }

Json blockOf(const NodeDef& d) {
    Json b = Json::object();
    b.set("type", d.type);
    b.set("params", Json::object());
    if (d.kind != NodeDef::Event) b.set("in", Json::object());
    if (d.kind == NodeDef::Value && !d.outs.empty()) b.set("out", d.outs[0].id);
    if (d.kind == NodeDef::Action && (d.execOuts.size() > 1 || d.code.find("{>") != std::string::npos)) b.set("bodies", Json::object());
    return b;
}

/** The exits that are drawn as mouths of a block. */
std::vector<Pin> mouths(const NodeDef& d) {
    std::vector<Pin> v;
    if (d.kind != NodeDef::Action || d.code.find("{>") == std::string::npos) return v;
    for (const Pin& p : d.execOuts) if (d.type == "do_once" || p.id != "then") v.push_back(p);
    return v;
}

}  // namespace

bool Editor::blockCanvas(Json& g) {
    Json& stacks = g.ref("stacks");
    if (!stacks.isArr()) stacks = Json::array();
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 all = ImGui::GetCursorScreenPos(), full = ImGui::GetContentRegionAvail();
    const float PAL = std::min(330.0f, full.x * 0.42f);
    const ImVec2 c0(all.x + PAL, all.y), size(full.x - PAL, full.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool over = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    const bool onCanvas = over && io.MousePos.x > c0.x && io.MousePos.x < c0.x + size.x && io.MousePos.y > c0.y && io.MousePos.y < c0.y + size.y;
    bool changed = false;
    std::vector<Slot> slots;
    // what the user takes this frame: cut out after everything was drawn, so that no reference dangles
    std::function<void()> take;
    ImVec2 takeAt;
    const bool edit = !play;
    const bool holding = gview.held.isArr() && gview.held.size() > 0;
    Paint P{dl, 1};

    std::function<ImVec2(const Json&, const NodeDef&)> sizeOfValue;
    std::function<float(Json&, const NodeDef&, ImVec2, bool, bool)> line;                       // title and fields of a block; returns the width
    auto fieldW = [&](const Pin& p) { return (p.type == PinType::Vector ? 138 : p.type == PinType::Bool ? 24 : p.kind == "color" ? 26 : p.type == PinType::Number ? 46 : p.type == PinType::Object || p.type == PinType::List ? 40 : 86) * P.z; };
    auto paramW = [&](const visual::Param& p) { return (p.kind == "code" ? 200 : p.kind == "number" ? 46 : p.kind == "bool" ? 24 : p.kind.rfind("choice:", 0) == 0 && p.kind.size() < 40 ? 44 : 86) * P.z; };
    auto textW = [](const std::string& s) { return ImGui::CalcTextSize(s.c_str()).x; };
    std::function<float(const Json&)> valueH;
    valueH = [&](const Json& b) { float h = 24 * P.z; for (auto& [k, v] : b["in"].fields()) if (holdsBlock(v)) h = std::max(h, valueH(v["block"]) + 6 * P.z); return h; };
    auto headH = [&](const Json& b, const NodeDef& d) { float h = P.row(); for (auto& [k, v] : b["in"].fields()) if (holdsBlock(v)) h = std::max(h, valueH(v["block"]) + 10 * P.z); for (const visual::Param& p : d.params) if (p.kind == "code") h = std::max(h, ImGui::GetFontSize() * 5.2f + 12 * P.z); return h; };

    int uid = 0;
    /** Draws a value block; `live` = it can be touched. */
    std::function<ImVec2(Json&, ImVec2, float, bool, Json*, const std::string&)> value = [&](Json& b, ImVec2 at, float h, bool live, Json* holder, const std::string& pin) {
        if (b["type"].str() == "event_value") {
            const std::string t = b["title"].str(b["out"].str());
            const ImVec2 sz(textW(t) + 22 * P.z, h);
            pill(P, at, ImVec2(at.x + sz.x, at.y + h), groupColor("Events"), PinType::Any);
            dl->AddText(ImVec2(at.x + 11 * P.z, at.y + (h - ImGui::GetFontSize()) * 0.5f), IM_COL32_WHITE, t.c_str());
            if (live && holder && ImGui::IsMouseHoveringRect(at, ImVec2(at.x + sz.x, at.y + h)) && ImGui::IsMouseClicked(0) && !ImGui::IsAnyItemHovered()) { takeAt = at; Json* H = holder; const std::string k = pin; take = [this, H, k] { gview.held = Json::array(); gview.held.push((*H)[k]["block"]); H->remove(k); }; }
            return sz;
        }
        const NodeDef* d = visual::def(b["type"].str());
        if (!d) return ImVec2(0, 0);
        NodeDef full = visual::defOf(g, b);
        // the width is known only after drawing the line: measure first
        ImGui::PushID(uid++);
        ImDrawListSplitter layers;                           // the fields are drawn first and lie above
        layers.Split(dl, 2);
        layers.SetCurrentChannel(dl, 1);
        const float w = line(b, full, ImVec2(at.x + 10 * P.z, at.y), live, true) + 20 * P.z;
        layers.SetCurrentChannel(dl, 0);
        PinType t = full.outs.empty() ? PinType::Any : full.outs[0].type;
        for (const Pin& o : full.outs) if (o.id == b["out"].str()) t = o.type;
        pill(P, at, ImVec2(at.x + w, at.y + h), groupColor(full.group), t);
        layers.Merge(dl);
        if (live && holder && ImGui::IsMouseHoveringRect(at, ImVec2(at.x + w, at.y + h)) && ImGui::IsMouseClicked(0) && !ImGui::IsAnyItemHovered() && !take) { takeAt = at; Json* H = holder; const std::string k = pin; take = [this, H, k] { gview.held = Json::array(); gview.held.push((*H)[k]["block"]); H->remove(k); }; }
        ImGui::PopID();
        return ImVec2(w, h);
    };

    line = [&](Json& b, const NodeDef& d, ImVec2 at, bool live, bool isValue) {
        const float h = isValue ? valueH(b) : headH(b, d), F = ImGui::GetFontSize();
        float x = at.x;
        auto label = [&](const std::string& s, ImU32 c = IM_COL32_WHITE) { if (s.empty()) return; dl->AddText(ImVec2(x, at.y + (h - F) * 0.5f), c, s.c_str()); x += textW(s) + 7 * P.z; };
        // two values with a sign between them read better than a title in front
        const bool infix = isValue && d.ins.size() == 2 && d.params.size() == 1 && d.params[0].id == "op";
        if (!infix) label(d.title);
        auto field = [&](const Pin& p) {
            Json& in = b.ref("in");
            if (!in.isObj()) in = Json::object();
            if (holdsBlock(in[p.id])) { Json& v = in.ref(p.id).ref("block"); const float vh = valueH(v); x += value(v, ImVec2(x, at.y + (h - vh) * 0.5f), vh, live, &in, p.id).x + 7 * P.z; return; }
            const float w = fieldW(p), fh = F + 6 * P.z;
            const ImVec2 q(x, at.y + (h - fh) * 0.5f);
            if (p.type == PinType::Object || p.type == PinType::List) {
                dl->AddRectFilled(q, ImVec2(q.x + w, q.y + fh), IM_COL32(0, 0, 0, 70), fh * 0.5f);
                const char* t = p.def == "self" ? "this" : "…";
                dl->AddText(ImVec2(q.x + (w - textW(t)) * 0.5f, q.y + 3 * P.z), IM_COL32(255, 255, 255, 150), t);
            } else {
                ImGui::SetCursorScreenPos(q);
                ImGui::BeginDisabled(!live);
                if (valueField(in, p.id, p.type, p.kind, p.def, w, g)) changed = true;
                ImGui::EndDisabled();
            }
            if (live) slots.push_back({nullptr, 0, &in, p.id, p.type, q, w});
            x += w + 7 * P.z;
        };
        auto param = [&](const visual::Param& p) {
            const float w = paramW(p);
            ImGui::SetCursorScreenPos(ImVec2(x, p.kind == "code" ? at.y + 6 * P.z : at.y + (h - F - 6 * P.z) * 0.5f));
            ImGui::BeginDisabled(!live);
            if (valueField(b.ref("params"), p.id, PinType::Text, p.kind, p.def, w, g)) changed = true;
            ImGui::EndDisabled();
            x += w + 7 * P.z;
        };
        if (infix) { field(d.ins[0]); param(d.params[0]); field(d.ins[1]); }
        else {
            for (const visual::Param& p : d.params) { label(p.name, IM_COL32(255, 255, 255, 190)); param(p); }
            for (const Pin& p : d.ins) { if (p.def == "self" && p.id == "target" && !holdsBlock(b["in"][p.id]) && !holding) continue; label(p.name, IM_COL32(255, 255, 255, 190)); field(p); }
        }
        if (isValue && d.outs.size() > 1) {                 // which of several results
            ImGui::PushID("which");
            ImGui::SetCursorScreenPos(ImVec2(x, at.y + (h - F - 6 * P.z) * 0.5f));
            ImGui::SetNextItemWidth(58 * P.z);
            std::string cur;
            for (const Pin& o : d.outs) if (o.id == b["out"].str(d.outs[0].id)) cur = o.name;
            ImGui::BeginDisabled(!live);
            if (ImGui::BeginCombo("##o", cur.c_str(), ImGuiComboFlags_NoArrowButton)) { for (const Pin& o : d.outs) if (ImGui::Selectable(o.name.c_str(), o.name == cur)) { b.set("out", o.id); changed = true; } ImGui::EndCombo(); }
            ImGui::EndDisabled();
            ImGui::PopID();
            x += 65 * P.z;
        }
        if (d.kind == NodeDef::Event && !d.outs.empty() && live) for (const Pin& o : d.outs) {        // take a copy of what the event knows
            Json v = Json::object();
            v.set("type", "event_value"); v.set("out", o.id); v.set("title", o.name);
            const ImVec2 q(x, at.y + (h - 22 * P.z) * 0.5f);
            const float w = value(v, q, 22 * P.z, false, nullptr, "").x;
            if (ImGui::IsMouseHoveringRect(q, ImVec2(q.x + w, q.y + 22 * P.z))) { ImGui::SetTooltip("Drag into a field"); if (edit && ImGui::IsMouseClicked(0)) { takeAt = q; take = [this, v] { gview.held = Json::array(); gview.held.push(v); }; } }
            x += w + 7 * P.z;
        }
        return x - at.x - 7 * P.z;
    };

    /** Draws a list of blocks from `from` on and returns the height. */
    std::function<float(Json&, size_t, ImVec2, bool, bool)> stack = [&](Json& list, size_t from, ImVec2 at, bool live, bool inMouth) {
        float y = at.y;
        for (size_t i = from; i < list.size(); i++) {
            Json& b = list.at(i);
            const NodeDef* base = visual::def(b["type"].str());
            if (!base) { if (b["type"].str() == "event_value") y += value(b, ImVec2(at.x, y), 24 * P.z, false, nullptr, "").y; continue; }
            const NodeDef d = visual::defOf(g, b);
            ImGui::PushID(uid++);
            if (d.kind == NodeDef::Value) { y += value(b, ImVec2(at.x, y), valueH(b), live, nullptr, "").y + 4 * P.z; ImGui::PopID(); continue; }
            const bool event = d.kind == NodeDef::Event;
            if (live && !event) slots.push_back({&list, i, nullptr, "", PinType::Exec, ImVec2(at.x, y), 0});
            const float h = headH(b, d);
            ImDrawListSplitter layers;                           // the fields are drawn first and lie above
        layers.Split(dl, 2);
            layers.SetCurrentChannel(dl, 1);
            float w = std::max(line(b, d, ImVec2(at.x + P.pad(), y), live, false) + 2 * P.pad(), 120 * P.z);
            float bottom = y + h;
            const ImU32 c = groupColor(d.group);
            struct Mouth { float y, h; std::string name; };
            std::vector<Mouth> inner;
            const std::vector<Pin> ms = mouths(d);
            for (size_t k = 0; k < ms.size(); k++) {
                Json& bodies = b.ref("bodies");
                if (!bodies.isObj()) bodies = Json::object();
                Json& body = bodies.ref(ms[k].id);
                if (!body.isArr()) body = Json::array();
                if (k > 0) bottom += 22 * P.z;
                const float bh = std::max(26 * P.z, stack(body, 0, ImVec2(at.x + 14 * P.z, bottom), live, true));
                inner.push_back({bottom, bh, k > 0 || (ms.size() > 1 && d.type != "if") ? ms[k].name : ""});
                bottom += bh;
            }
            if (!ms.empty()) bottom += 14 * P.z;
            layers.SetCurrentChannel(dl, 0);
            const bool last = d.type == "forever";
            if (ms.empty()) piece(P, ImVec2(at.x, y), ImVec2(at.x + w, bottom), c, true, true, event);
            else {
                piece(P, ImVec2(at.x, y), ImVec2(at.x + w, inner[0].y), c, true, false, false);
                dl->AddRectFilled(ImVec2(at.x, inner[0].y - 6 * P.z), ImVec2(at.x + 14 * P.z, bottom - 6 * P.z), c);
                for (size_t k = 1; k < inner.size(); k++) {
                    dl->AddRectFilled(ImVec2(at.x, inner[k].y - 22 * P.z), ImVec2(at.x + w, inner[k].y), c, 5 * P.z);
                    dl->AddText(ImVec2(at.x + P.pad(), inner[k].y - 20 * P.z), IM_COL32(255, 255, 255, 210), inner[k].name.c_str());
                }
                piece(P, ImVec2(at.x, bottom - 14 * P.z), ImVec2(at.x + w, bottom), c, false, !last, false);
            }
            layers.Merge(dl);
            // grabbing: this block and everything below it
            const bool onHead = ImGui::IsMouseHoveringRect(ImVec2(at.x, y), ImVec2(at.x + w, y + h)) || (!ms.empty() && (ImGui::IsMouseHoveringRect(ImVec2(at.x, y), ImVec2(at.x + 14 * P.z, bottom)) || ImGui::IsMouseHoveringRect(ImVec2(at.x, bottom - 14 * P.z), ImVec2(at.x + w, bottom))));
            if (live && edit && onHead && !ImGui::IsAnyItemHovered() && !take && onCanvas) {
                if (ImGui::IsMouseClicked(0)) {
                    takeAt = ImVec2(at.x, y);
                    Json* L = &list;
                    const bool one = io.KeyAlt;             // Alt: only this block
                    take = [this, L, i, one] { gview.held = Json::array(); const size_t to = one ? i + 1 : L->size(); for (size_t k = i; k < to; k++) gview.held.push((*L)[k]); for (size_t k = to; k > i; k--) L->erase(k - 1); };
                } else if (!d.help.empty() && !holding && ImGui::IsWindowHovered()) ImGui::SetItemTooltip("%s", d.help.c_str());
            }
            y = bottom;
            ImGui::PopID();
            if (last) break;
        }
        const NodeDef* end = list.size() > from ? visual::def(list[list.size() - 1]["type"].str()) : nullptr;
        if (live && (inMouth || list.size() > from) && !(end && (end->type == "forever" || end->kind == NodeDef::Value))) slots.push_back({&list, list.size(), nullptr, "", PinType::Exec, ImVec2(at.x, y), 0});
        return y - at.y;
    };

    // ---- the canvas
    ImGui::PushClipRect(c0, ImVec2(c0.x + size.x, c0.y + size.y), true);
    canvasMove(c0, size, onCanvas && !holding);
    P.z = gview.zoom;
    auto style = [&](float z) { ImGui::PushFont(nullptr, 15 * z); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5 * z, 3 * z)); ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 9 * z); ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1); ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(20, 22, 27, 235)); };
    auto unstyle = [] { ImGui::PopStyleColor(); ImGui::PopStyleVar(3); ImGui::PopFont(); };
    style(P.z);
    for (Json& s : stacks.items()) {
        Json& list = s.ref("blocks");
        const ImVec2 at(c0.x + gview.panX + (float)s["x"].num() * P.z, c0.y + gview.panY + (float)s["y"].num() * P.z);
        stack(list, 0, at, edit, false);
    }
    unstyle();
    ImGui::PopClipRect();
    if (!stacks.size() && !holding) dl->AddText(ImVec2(c0.x + 24, c0.y + 20), IM_COL32(150, 156, 168, 255), T("Drag blocks here from the left panel. Start with an event block (red)."));

    // ---- the palette
    dl->AddRectFilled(all, ImVec2(all.x + PAL, all.y + full.y), IM_COL32(33, 36, 41, 255));
    ImGui::SetCursorScreenPos(ImVec2(all.x + 4, all.y + 6));
    ImGui::BeginChild("groups", ImVec2(92, full.y - 10));
    for (const std::string& gr : visual::groups()) {
        if (gr == "Functions") continue;
        const ImVec2 q = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable(("     " + gr).c_str(), gview.group == gr)) gview.group = gr;
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(q.x + 9, q.y + ImGui::GetTextLineHeight() * 0.5f), 6, groupColor(gr));
    }
    ImGui::EndChild();
    ImGui::SetCursorScreenPos(ImVec2(all.x + 100, all.y + 6));
    ImGui::BeginChild("palette", ImVec2(PAL - 104, full.y - 10));
    {
        P.dl = dl = ImGui::GetWindowDrawList();
        P.z = 0.86f;
        style(P.z);
        static std::map<std::string, float> tall;
        for (const NodeDef& d : visual::nodeDefs()) {
            if (d.group != gview.group || !d.blocks) continue;
            Json one = Json::array();
            one.push(blockOf(d));
            const ImVec2 at(ImGui::GetCursorScreenPos().x + 4, ImGui::GetCursorScreenPos().y + (d.kind == NodeDef::Event ? 14 : 4));
            ImGui::PushID(d.type.c_str());
            float& h = tall[d.type];                         // the button lies above the fields: its height is that of the last frame
            ImGui::SetCursorScreenPos(ImVec2(at.x, at.y));
            ImGui::InvisibleButton("take", ImVec2(PAL - 120, std::max(26.0f, h)));
            if (ImGui::IsItemHovered() && !d.help.empty() && !holding) ImGui::SetTooltip("%s", d.help.c_str());
            if (ImGui::IsItemActivated() && edit) { takeAt = at; const Json b = blockOf(d); take = [this, b] { gview.held = Json::array(); gview.held.push(b); }; }
            h = stack(one, 0, at, false, false);
            ImGui::PopID();
            ImGui::SetCursorScreenPos(ImVec2(at.x - 4, at.y + h + 9));
        }
        ImGui::Dummy(ImVec2(1, 1));
        unstyle();
    }
    ImGui::EndChild();

    // ---- what is in the hand
    if (take && edit) {
        gview.holdX = io.MousePos.x - takeAt.x;
        gview.holdY = io.MousePos.y - takeAt.y;
        take();
        changed = true;
        cleanStacks(stacks);
        return true;                                        // places found in this frame are gone
    }
    if (holding) {
        ImDrawList* under = ImGui::GetWindowDrawList();
        P.z = gview.zoom;
        const ImVec2 at(io.MousePos.x - gview.holdX * (gview.holdX > 40 ? 0.6f : 1), io.MousePos.y - std::min(gview.holdY, 20.0f));
        const NodeDef* first = visual::def(gview.held[0]["type"].str());
        const bool isValue = !first || first->kind == NodeDef::Value, isEvent = first && first->kind == NodeDef::Event;
        PinType t = PinType::Any;
        if (first && isValue) for (const Pin& o : first->outs) if (o.id == gview.held[0]["out"].str(first->outs[0].id)) t = o.type;
        const Slot* best = nullptr;
        float near = isValue ? 34 : 46;
        for (const Slot& s : slots) {
            if (isEvent || isValue != (s.holder != nullptr)) continue;
            if (isValue && !visual::fits(t, s.type)) continue;
            const float d = isValue ? std::hypot(std::max(0.0f, std::max(s.pos.x - io.MousePos.x, io.MousePos.x - s.pos.x - s.w)), s.pos.y + 10 * P.z - io.MousePos.y) : std::hypot((s.pos.x - at.x) * 0.6f, s.pos.y - at.y);
            if (d < near) { near = d; best = &s; }
        }
        if (best) {
            ImDrawList* w = under;
            if (best->holder) w->AddRect(ImVec2(best->pos.x - 2, best->pos.y - 2), ImVec2(best->pos.x + best->w + 2, best->pos.y + ImGui::GetFontSize() * P.z + 8), IM_COL32_WHITE, 10, 0, 2.5f);
            else w->AddRectFilled(ImVec2(best->pos.x, best->pos.y - 3), ImVec2(best->pos.x + 170 * P.z, best->pos.y + 3), IM_COL32_WHITE, 3);
        }
        style(P.z);
        Json copy = gview.held;                             // drawn, not touched; in a window above all others
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::Begin("##held", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing);
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
        P.dl = dl = ImGui::GetWindowDrawList();
        stack(copy, 0, at, false, false);
        ImGui::End();
        unstyle();
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (!ImGui::IsMouseDown(0)) {
            Json held = std::move(gview.held);
            gview.held = Json();
            if (best && best->holder) {
                Json v = Json::object();
                v.set("block", held[0]);
                best->holder->set(best->pin, v);
            } else if (best) for (size_t k = 0; k < held.size(); k++) best->list->items().insert(best->list->items().begin() + (long)(best->at + k), held[k]);
            else if (onCanvas) {
                Json s = Json::object();
                s.set("x", (at.x - c0.x - gview.panX) / P.z);
                s.set("y", (at.y - c0.y - gview.panY) / P.z);
                s.set("blocks", held);
                stacks.push(s);
            }                                               // dropped on the palette: thrown away
            changed = true;
        }
        return true;
    }
    return changed && edit;
}

void Editor::cleanStacks(Json& stacks) {
    auto& v = stacks.items();
    v.erase(std::remove_if(v.begin(), v.end(), [](const Json& s) { return s["blocks"].size() == 0; }), v.end());
}

}  // namespace vxe
