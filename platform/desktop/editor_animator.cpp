// The animator: states of a figure as boxes, transitions between them as arrows. The other half of the Animation window.
#include <cmath>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "accent.h"
#include "editor.h"
#include "editor_rows.h"
#include "lang.h"

namespace vxe {

namespace {
constexpr float BOX_W = 150, BOX_H = 40;
/** What stands on an arrow in the list. */
std::string sentence(const Json& t) {
    std::string s;
    for (const Json& c : t["when"].items()) {
        if (!s.empty()) s += ", ";
        s += c["value"].str();
        if (c["is"].str() != "once") { char b[32]; snprintf(b, sizeof b, " %s %g", c["is"].str(">").c_str(), c["than"].num(0)); s += b; }
    }
    if (t.has("after") || s.empty()) { char b[48]; snprintf(b, sizeof b, T("after %.0f %%"), t["after"].num(1) * 100); s += (s.empty() ? "" : ", ") + std::string(b); }
    return s;
}
std::string freeName(const Json& among, const std::string& base) {
    if (!among.has(base)) return base;
    for (int i = 2;; i++) if (const std::string n = base + " " + std::to_string(i); !among.has(n)) return n;
}
}  // namespace

void Editor::renameState(Json& a, const std::string& was, const std::string& now) {
    Json fresh = Json::object();
    for (auto& [n, s] : a["states"].fields()) fresh.set(n == was ? now : n, s);
    a.set("states", fresh);
    if (a["start"].str() == was) a.set("start", now);
    for (Json& t : a.ref("transitions").items()) for (const char* k : {"from", "to"}) if (t[k].str() == was) t.set(k, now);
}

void Editor::animatorPanel(const ModelAsset* m) {
    AnimatorView& w = animatorView;
    Json* e = selEntity();
    if (!proj["animators"].isObj()) proj.set("animators", Json::object());
    Json& all = proj.ref("animators");
    if (e && w.of != selected) { w.of = selected; if (const std::string& n = (*e)["animator"].str(); all.has(n)) { w.name = n; w.state.clear(); w.arrow = -1; } }
    if (!all.has(w.name)) { w.name = all.size() ? all.fields()[0].first : ""; w.state.clear(); w.arrow = -1; }
    bool ch = false;
    // ---- which one
    ImGui::SetNextItemWidth(200);
    if (ImGui::BeginCombo("##animator", w.name.empty() ? T("(none)") : w.name.c_str())) {
        for (auto& [n, a] : all.fields()) if (ImGui::Selectable((n + "##a").c_str(), n == w.name)) { w.name = n; w.state.clear(); w.arrow = -1; }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("New animator")) {
        const std::string n = freeName(all, e && !(*e)["name"].str().empty() ? (*e)["name"].str() : T("Animator"));
        Json a = Json::object(), states = Json::object();
        if (m) for (const AnimClip& c : m->clips) if (states.size() < 12) {
            Json s = Json::object(), p = Json::array();
            p.push(20 + (double)(states.size() % 3) * 200); p.push(100 + (double)(states.size() / 3) * 90);
            s.set("clip", c.name); s.set("pos", p);
            states.set(c.name, s);
        }
        if (!states.size()) { Json s = Json::object(); s.set("clip", ""); states.set(T("State"), s); }
        a.set("start", states.fields()[0].first); a.set("states", states); a.set("transitions", Json::array());
        all.set(n, a);
        w.name = n; w.state.clear(); w.arrow = -1;
        if (e) e->set("animator", n);
        ch = true;
    }
    if (w.name.empty()) {
        ImGui::TextDisabled("An animator chooses the animation by itself: standing, walking and running by speed, a jump when a script asks for it.");
        if (ch) snapshot();
        return;
    }
    if (e && m) {
        ImGui::SameLine();
        bool uses = (*e)["animator"].str() == w.name;
        if (ImGui::Checkbox("Use for the selected object", &uses)) { if (uses) e->set("animator", w.name); else e->remove("animator"); ch = true; }
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete animator")) {
        all.remove(w.name);
        for (auto& [sn, sc] : proj.ref("scenes").fields()) for (Json& x : proj.ref("scenes").ref(sn).ref("entities").items()) if (x["animator"].str() == w.name) x.remove("animator");
        w = {};
        snapshot();
        return;
    }
    Json& a = all.ref(w.name);
    if (!a["states"].isObj()) a.set("states", Json::object());
    if (!a["transitions"].isArr()) a.set("transitions", Json::array());
    Json& states = a.ref("states");
    Json& arrows = a.ref("transitions");
    if (w.arrow >= (int)arrows.size()) w.arrow = -1;
    if (!states.has(w.state)) w.state.clear();
    const std::string now = play && e ? play->animatorState(selected) : "";

    // ---- the picture
    const float side = shell.phone ? 250.0f : 320.0f;
    ImGui::BeginChild("states", ImVec2(std::max(120.0f, ImGui::GetContentRegionAvail().x - side - 8), 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 o = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail(), mouse = ImGui::GetIO().MousePos;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (float x = std::fmod(w.pan[0], 24.0f); x < size.x; x += 24) dl->AddLine(ImVec2(o.x + x, o.y), ImVec2(o.x + x, o.y + size.y), IM_COL32(255, 255, 255, 8));
    for (float y = std::fmod(w.pan[1], 24.0f); y < size.y; y += 24) dl->AddLine(ImVec2(o.x, o.y + y), ImVec2(o.x + size.x, o.y + y), IM_COL32(255, 255, 255, 8));
    const auto place = [&](const std::string& n) {
        if (n.empty() || n == "*") return ImVec2(o.x + 20 + w.pan[0], o.y + 20 + w.pan[1]);
        const Json& p = states[n]["pos"];
        size_t k = 0;
        for (auto& [q, s] : states.fields()) { if (q == n) break; k++; }
        return ImVec2(o.x + w.pan[0] + (float)(p.size() == 2 ? p[0].num() : 20 + (double)(k % 3) * 200), o.y + w.pan[1] + (float)(p.size() == 2 ? p[1].num() : 100 + (double)(k / 3) * 90));
    };
    // arrows below the boxes; the two of a pair stand beside each other
    int hit = -1;
    for (int i = 0; i < (int)arrows.size(); i++) {
        const Json& t = arrows[(size_t)i];
        const ImVec2 p = place(t["from"].str()), q = place(t["to"].str());
        const ImVec2 u(p.x + BOX_W / 2, p.y + BOX_H / 2), v(q.x + BOX_W / 2, q.y + BOX_H / 2);
        const float dx = v.x - u.x, dy = v.y - u.y, l = std::max(1.0f, std::sqrt(dx * dx + dy * dy)), nx = -dy / l * 7, ny = dx / l * 7;
        const ImVec2 c(u.x + nx, u.y + ny), d(v.x + nx, v.y + ny), mid((c.x + d.x) / 2, (c.y + d.y) / 2);
        const float along = std::clamp(((mouse.x - c.x) * dx + (mouse.y - c.y) * dy) / (l * l), 0.0f, 1.0f), ex = c.x + dx * along - mouse.x, ey = c.y + dy * along - mouse.y;
        if (ex * ex + ey * ey < 49) hit = i;
        const ImU32 col = i == w.arrow ? accent32(255) : IM_COL32(150, 155, 165, 200);
        dl->AddLine(c, d, col, i == w.arrow ? 3.0f : 2.0f);
        const float ax = dx / l * 8, ay = dy / l * 8;
        dl->AddTriangleFilled(ImVec2(mid.x + ax, mid.y + ay), ImVec2(mid.x - ax - ay * 0.8f, mid.y - ay + ax * 0.8f), ImVec2(mid.x - ax + ay * 0.8f, mid.y - ay - ax * 0.8f), col);
    }
    std::string over;
    const auto box = [&](const std::string& n, const char* shown, const char* below) {
        const ImVec2 p = place(n), r(p.x + BOX_W, p.y + BOX_H);
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(n.c_str());
        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("box", ImVec2(BOX_W, BOX_H));
        const bool any = n == "*";
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) over = n;
        if (ImGui::IsItemActivated() && !any) { w.state = n; w.arrow = -1; }
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 2) && !any) {
            Json at = Json::array();
            at.push((double)(p.x - o.x - w.pan[0] + ImGui::GetIO().MouseDelta.x)); at.push((double)(p.y - o.y - w.pan[1] + ImGui::GetIO().MouseDelta.y));
            states.ref(n).set("pos", at);
            w.dragged = true;
        }
        // out of the dot on the right a new arrow is pulled
        const ImVec2 dot(r.x, p.y + BOX_H / 2);
        ImGui::SetCursorScreenPos(ImVec2(dot.x - 9, dot.y - 9));
        ImGui::InvisibleButton("dot", ImVec2(18, 18));
        if (ImGui::IsItemActivated()) w.pull = n;
        const bool dotOver = ImGui::IsItemHovered();
        if (dotOver) ImGui::SetTooltip("Drag to another state to create a transition");
        dl->AddRectFilled(p, r, any ? IM_COL32(58, 48, 78, 255) : n == now ? IM_COL32(40, 92, 60, 255) : IM_COL32(44, 47, 54, 255), 7);
        dl->AddRect(p, r, n == w.state ? accent32(255) : a["start"].str() == n ? IM_COL32(110, 200, 130, 255) : IM_COL32(90, 95, 105, 255), 7, 0, n == w.state ? 2.5f : 1.5f);
        dl->PushClipRect(p, ImVec2(r.x - 8, r.y), true);
        dl->AddText(ImVec2(p.x + 10, p.y + 5), IM_COL32(235, 237, 240, 255), shown);
        dl->AddText(ImVec2(p.x + 10, p.y + 21), IM_COL32(150, 155, 165, 255), below);
        dl->PopClipRect();
        dl->AddCircleFilled(dot, dotOver || w.pull == n ? 7.0f : 5.0f, accent32(255));
        ImGui::PopID();
    };
    box("*", T("Any state"), "");
    for (size_t i = 0; i < states.fields().size(); i++) {
        const std::string n = states.fields()[i].first;
        const Json& s = states[n];
        std::string below = s["clip"].str();
        for (const Json& c : s["clips"].items()) below += (below.empty() ? "" : " + ") + c["clip"].str();
        box(n, n.c_str(), below.c_str());
    }
    if (!w.pull.empty()) {
        const ImVec2 p = place(w.pull);
        dl->AddLine(ImVec2(p.x + BOX_W, p.y + BOX_H / 2), mouse, accent32(255), 2);
        if (!ImGui::IsMouseDown(0)) {
            if (!over.empty() && over != "*" && over != w.pull) {
                Json t = Json::object();
                t.set("from", w.pull); t.set("to", over); t.set("when", Json::array()); t.set("fade", 0.2); t.set("after", 1.0);
                arrows.push(t);
                w.arrow = (int)arrows.size() - 1; w.state.clear();
                ch = true;
            }
            w.pull.clear();
        }
    }
    if (w.dragged && !ImGui::IsMouseDown(0)) { w.dragged = false; ch = true; }
    if (ImGui::IsWindowHovered()) {
        if (over.empty() && ImGui::IsMouseClicked(0)) { w.arrow = hit; w.state.clear(); }
        if (ImGui::IsMouseDragging(2, 1) || ImGui::IsMouseDragging(1, 3)) { w.pan[0] += ImGui::GetIO().MouseDelta.x; w.pan[1] += ImGui::GetIO().MouseDelta.y; }
    }
    ImGui::EndChild();
    ImGui::SameLine();

    // ---- what is chosen
    ImGui::BeginChild("chosen", ImVec2(0, 0), ImGuiChildFlags_Borders);
    const float before = labelWidth;
    labelWidth = 110;
    const auto clipBox = [&](const char* id, const std::string& has) {
        std::string took = has;
        if (m) {
            if (ImGui::BeginCombo(id, has.empty() ? T("(none)") : has.c_str())) { for (const AnimClip& c : m->clips) if (ImGui::Selectable((c.name + "##c").c_str(), c.name == has)) took = c.name; ImGui::EndCombo(); }
        } else ImGui::InputText(id, &took);
        return took;
    };
    if (ImGui::Button("Add state", ImVec2(-1, 0))) {
        const std::string n = freeName(states, T("State"));
        Json s = Json::object(), at = Json::array();
        at.push((double)(size.x / 2 - w.pan[0] - BOX_W / 2)); at.push((double)(size.y / 2 - w.pan[1]));
        s.set("clip", ""); s.set("pos", at);
        states.set(n, s);
        w.state = n; w.arrow = -1;
        ch = true;
    }
    if (!w.state.empty()) {
        Json& s = states.ref(w.state);
        if (w.typedOf != w.state) { w.typed = w.typedOf = w.state; }
        label("Name");
        ImGui::InputText("##name", &w.typed);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            if (!w.typed.empty() && w.typed != "*" && !states.has(w.typed)) { renameState(a, w.state, w.typed); w.state = w.typedOf = w.typed; snapshot(); labelWidth = before; ImGui::EndChild(); return; }
            w.typed = w.state;
        }
        bool first = a["start"].str() == w.state;
        label("Initial state");
        if (ImGui::Checkbox("##first", &first) && first) { a.set("start", w.state); ch = true; }
        bool blends = !s["by"].str().empty();
        label("Blend by value");
        if (ImGui::Checkbox("##blends", &blends)) {
            if (blends) { Json l = Json::array(), c = Json::object(); c.set("clip", s["clip"]); c.set("at", 0.0); l.push(c); s.remove("clip"); s.set("by", "speed"); s.set("clips", l); }
            else { const std::string one = s["clips"][0]["clip"].str(); s.remove("by"); s.remove("clips"); s.set("clip", one); }
            ch = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Several clips are mixed by one number, e.g. walking at speed 1.5 and running at 5. Measured automatically: speed, up, turn, ground. Other values are set in scripts: e.anim_set(\"name\", value).");
        if (blends) {
            std::string by = s["by"].str();
            label("Value");
            if (ImGui::InputText("##by", &by) && !by.empty()) { s.set("by", by); }
            if (ImGui::IsItemDeactivatedAfterEdit()) ch = true;
            Json& l = s.ref("clips");
            int gone = -1;
            for (size_t i = 0; i < l.size(); i++) {
                ImGui::PushID((int)i);
                Json& c = l.at(i);
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 110);
                if (const std::string n = clipBox("##clip", c["clip"].str()); n != c["clip"].str()) { c.set("clip", n); ch = true; }
                ImGui::SameLine(0, 4);
                float at = (float)c["at"].num(0);
                ImGui::SetNextItemWidth(70);
                if (ImGui::DragFloat("##at", &at, 0.05f, -1000, 1000, "%.2f")) c.set("at", (double)at);
                ch |= ImGui::IsItemDeactivatedAfterEdit();
                ImGui::SameLine(0, 4);
                if (ImGui::Button("x", ImVec2(-1, 0)) && l.size() > 1) gone = (int)i;
                ImGui::PopID();
            }
            if (gone >= 0) { Json rest = Json::array(); for (size_t i = 0; i < l.size(); i++) if ((int)i != gone) rest.push(l[i]); s.set("clips", rest); ch = true; }
            else if (ImGui::Button("Add clip", ImVec2(-1, 0))) { Json c = Json::object(); c.set("clip", ""); c.set("at", l[l.size() - 1]["at"].num(0) + 1); l.push(c); ch = true; }
        } else {
            label("Animation");
            if (const std::string n = clipBox("##clip", s["clip"].str()); n != s["clip"].str()) { s.set("clip", n); ch = true; }
        }
        ch |= floatRow("Speed", s, "speed", 1, 0.02f, -10, 10, "%.2f");
        ch |= boolRow("Loop", s, "loop", true);
        ImGui::BeginDisabled(states.size() < 2);
        if (ImGui::Button("Delete state", ImVec2(-1, 0))) {
            const std::string n = w.state;
            Json rest = Json::array();
            for (const Json& t : arrows.items()) if (t["from"].str() != n && t["to"].str() != n) rest.push(t);
            a.set("transitions", rest);
            states.remove(n);
            if (a["start"].str() == n) a.set("start", states.fields()[0].first);
            w.state.clear();
            ch = true;
        }
        ImGui::EndDisabled();
    } else if (w.arrow >= 0) {
        Json& t = arrows.at((size_t)w.arrow);
        ImGui::TextWrapped("%s > %s", t["from"].str() == "*" ? T("Any state") : t["from"].str().c_str(), t["to"].str().c_str());
        ch |= floatRow("Fade time", t, "fade", 0.2f, 0.01f, 0, 10, "%.2f s");
        bool wait = t.has("after");
        label("Wait for clip");
        if (ImGui::Checkbox("##wait", &wait)) { if (wait) t.set("after", 1.0); else t.remove("after"); ch = true; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("The transition starts only after this part of the clip has played.");
        if (wait) {
            ImGui::SameLine();
            float p = (float)t["after"].num(1) * 100;
            ImGui::SetNextItemWidth(-1);
            if (ImGui::DragFloat("##after", &p, 1, 0, 1000, "%.0f %%")) t.set("after", (double)p / 100);
            ch |= ImGui::IsItemDeactivatedAfterEdit();
        }
        ImGui::SeparatorText("Conditions (all must be true)");
        if (!t["when"].isArr()) t.set("when", Json::array());
        Json& l = t.ref("when");
        int gone = -1;
        for (size_t i = 0; i < l.size(); i++) {
            ImGui::PushID((int)i);
            Json& c = l.at(i);
            const float W = ImGui::GetContentRegionAvail().x;
            std::string n = c["value"].str();
            ImGui::SetNextItemWidth(W - 160);
            if (ImGui::InputText("##value", &n)) c.set("value", n);
            ch |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::SameLine(0, 4);
            static const char* const is[] = {">", "<", "=", "!", "once"};
            int k = 0;
            for (int q = 0; q < 5; q++) if (c["is"].str(">") == is[q]) k = q;
            ImGui::SetNextItemWidth(62);
            if (ImGui::Combo("##is", &k, is, 5)) { c.set("is", is[k]); ch = true; }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("once: true after e.anim_set(\"name\") in a script, then reset. Suitable for a jump or an attack.");
            ImGui::SameLine(0, 4);
            if (k < 4) {
                float x = (float)c["than"].num(0);
                ImGui::SetNextItemWidth(58);
                if (ImGui::DragFloat("##than", &x, 0.05f, 0, 0, "%.2f")) c.set("than", (double)x);
                ch |= ImGui::IsItemDeactivatedAfterEdit();
                ImGui::SameLine(0, 4);
            }
            if (ImGui::Button("x", ImVec2(-1, 0))) gone = (int)i;
            ImGui::PopID();
        }
        if (gone >= 0) { Json rest = Json::array(); for (size_t i = 0; i < l.size(); i++) if ((int)i != gone) rest.push(l[i]); t.set("when", rest); ch = true; }
        else if (ImGui::Button("Add condition", ImVec2(-1, 0))) {
            Json c = Json::object();
            c.set("value", "speed"); c.set("is", ">"); c.set("than", 0.3);
            if (!l.size() && t["after"].num(0) == 1) t.remove("after");              // the wait was there only because there was no condition
            l.push(c);
            ch = true;
        }
        if (ImGui::Button("Delete transition", ImVec2(-1, 0))) {
            Json rest = Json::array();
            for (size_t i = 0; i < arrows.size(); i++) if ((int)i != w.arrow) rest.push(arrows[i]);
            a.set("transitions", rest);
            w.arrow = -1;
            ch = true;
        }
    } else {
        ImGui::SeparatorText("Transitions");
        for (int i = 0; i < (int)arrows.size(); i++) {
            const Json& t = arrows[(size_t)i];
            const std::string s = (t["from"].str() == "*" ? std::string(T("Any state")) : t["from"].str()) + " > " + t["to"].str() + "  (" + sentence(t) + ")##" + std::to_string(i);
            if (ImGui::Selectable(s.c_str(), false)) w.arrow = i;
        }
        ImGui::TextWrapped("%s", T("Drag from the dot on a state to another state to add a transition. Right mouse button: move the view."));
    }
    labelWidth = before;
    ImGui::EndChild();
    if (ch) snapshot();
}

}  // namespace vxe
