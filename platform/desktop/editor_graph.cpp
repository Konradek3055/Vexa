// Editor of VX Engine: visual scripts. Blueprints are drawn here (nodes and wires, variables, functions, notes); blocks in
// editor_blocks.cpp. While the game runs, the wires light up where the script goes.
#include "editor.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../../src/app/visual.h"

#include "lang.h"

namespace vxe {

using visual::NodeDef;
using visual::Pin;
using visual::PinType;

ImU32 groupColor(const std::string& g) {
    static const std::map<std::string, ImU32> c = {{"Events", IM_COL32(196, 66, 52, 255)}, {"Movement", IM_COL32(66, 118, 214, 255)}, {"Physics", IM_COL32(38, 140, 150, 255)}, {"Appearance", IM_COL32(150, 86, 205, 255)}, {"Sound", IM_COL32(190, 74, 150, 255)},
        {"World", IM_COL32(70, 140, 78, 255)}, {"Finding the way", IM_COL32(30, 128, 196, 255)}, {"Saved games", IM_COL32(120, 104, 60, 255)}, {"Flow control", IM_COL32(205, 132, 30, 255)}, {"Variables", IM_COL32(214, 104, 34, 255)}, {"Lists", IM_COL32(180, 84, 50, 255)}, {"Numbers", IM_COL32(64, 146, 70, 255)}, {"Logic", IM_COL32(88, 130, 60, 255)},
        {"Vectors", IM_COL32(176, 146, 30, 255)}, {"Text", IM_COL32(186, 70, 130, 255)}, {"Objects", IM_COL32(40, 122, 176, 255)}, {"Input", IM_COL32(48, 134, 158, 255)}, {"Code", IM_COL32(92, 98, 112, 255)}, {"Functions", IM_COL32(104, 82, 190, 255)}};
    auto it = c.find(g);
    return it == c.end() ? IM_COL32(100, 104, 114, 255) : it->second;
}

namespace {

ImU32 pinColor(PinType t) {
    switch (t) {
        case PinType::Exec: return IM_COL32(240, 240, 240, 255);
        case PinType::Number: return IM_COL32(126, 214, 110, 255);
        case PinType::Bool: return IM_COL32(222, 74, 66, 255);
        case PinType::Text: return IM_COL32(236, 104, 210, 255);
        case PinType::Vector: return IM_COL32(250, 202, 60, 255);
        case PinType::Object: return IM_COL32(76, 176, 250, 255);
        case PinType::List: return IM_COL32(250, 140, 70, 255);
        default: return IM_COL32(176, 182, 194, 255);
    }
}

struct PinAt { int node; std::string pin; bool out; PinType type; ImVec2 pos; };
struct Laid { NodeDef d; Json* n; int id; ImVec2 at, size; float leftW, rightW, params; int rows; };

const char* TYPES[] = {"number", "bool", "text", "vector", "object", "list", "any"};
const char* TYPE_NAMES[] = {"Number", "Boolean", "Text", "Vector", "Object", "List", "Any type"};

bool typeCombo(const char* id, Json& v, float w) {
    int cur = 0;
    for (int i = 0; i < 7; i++) if (v["type"].str("number") == TYPES[i]) cur = i;
    ImGui::SetNextItemWidth(w);
    if (!ImGui::Combo(id, &cur, TYPE_NAMES, 7)) return false;
    v.set("type", TYPES[cur]);
    v.remove("value");
    return true;
}

std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }

/** Wires in a list where some hold. */
template <class F> bool cut(Json& links, F f) {
    auto& L = links.items();
    const size_t n = L.size();
    L.erase(std::remove_if(L.begin(), L.end(), f), L.end());
    return L.size() != n;
}

}  // namespace

/** A field for a value in a node, a block or a variable. The width includes everything. */
bool Editor::valueField(Json& holder, const std::string& key, PinType type, const std::string& kind, const std::string& def, float w, const Json& graph) {
    const Json& v = holder[key];
    bool ch = false;
    ImGui::PushID(key.c_str());
    ImGui::SetNextItemWidth(w);
    auto choose = [&](const std::string& cur, const std::vector<std::string>& all, const char* none) {
        if (ImGui::BeginCombo("##v", cur.empty() ? none : cur.c_str(), ImGuiComboFlags_NoArrowButton)) {
            for (const std::string& o : all) if (ImGui::Selectable(o.c_str(), o == cur)) { holder.set(key, o); ch = true; }
            ImGui::EndCombo();
        }
    };
    const std::string text = v.isStr() ? v.str() : v.isNum() ? Json(v).dump() : def;
    if (kind.rfind("choice:", 0) == 0) {
        std::vector<std::string> o;
        std::stringstream s(kind.substr(7));
        for (std::string x; std::getline(s, x, '|');) o.push_back(x);
        choose(text, o, "");
    } else if (kind == "key") choose(text, {"left", "right", "up", "down", "space", "enter", "shift", "ctrl", "tab", "w", "a", "s", "d", "q", "e", "r", "f", "c", "x", "z", "1", "2", "3", "4", "5"}, "key");
    else if (kind.rfind("asset:", 0) == 0) {
        std::vector<std::string> o;
        for (const AssetItem& a : assetList) if (a.kind == kind.substr(6)) o.push_back(a.name);
        choose(text, o, "(choose)");
    } else if (kind == "var") {
        std::vector<std::string> o;
        for (const Json& x : graph["variables"].items()) o.push_back(x["name"].str());
        choose(text, o, "(variable)");
    } else if (kind == "function") {
        std::vector<std::string> o;
        for (const Json& x : graph["functions"].items()) o.push_back(x["name"].str());
        choose(text, o, "(function)");
    } else if (kind == "color") {
        unsigned rgb = 0xffffff;
        if (text.size() >= 7) sscanf(text.c_str() + 1, "%6x", &rgb);
        float c[3] = {(float)(rgb >> 16 & 255) / 255, (float)(rgb >> 8 & 255) / 255, (float)(rgb & 255) / 255};
        if (ImGui::ColorEdit3("##v", c, ImGuiColorEditFlags_NoInputs)) {
            char b[16];
            snprintf(b, sizeof b, "#%02x%02x%02x", (int)(c[0] * 255 + 0.5f), (int)(c[1] * 255 + 0.5f), (int)(c[2] * 255 + 0.5f));
            holder.set(key, b);
            ch = true;
        }
    } else if (kind == "code") {
        std::string t = text;
        if (ImGui::InputTextMultiline("##v", &t, ImVec2(w, ImGui::GetFontSize() * 5.2f))) { holder.set(key, t); ch = true; }
    } else if (type == PinType::Number || kind == "number") {
        float x = v.isNum() ? (float)v.num() : (float)std::atof(text.c_str());
        if (ImGui::DragFloat("##v", &x, std::max(0.01f, std::fabs(x) * 0.01f), 0, 0, "%.4g")) { holder.set(key, std::round((double)x * 1e4) / 1e4); ch = true; }
    } else if (type == PinType::Bool || kind == "bool") {
        bool b = v.isBool() ? v.boolean() : def == "true";
        if (ImGui::Checkbox("##v", &b)) { holder.set(key, b); ch = true; }
    } else if (type == PinType::Vector) {
        float x[3] = {0, 0, 0};
        if (v.isArr() && v.size() == 3) for (int i = 0; i < 3; i++) x[i] = (float)v[i].num();
        else sscanf(def.c_str(), "%f, %f, %f", x, x + 1, x + 2);
        if (ImGui::DragFloat3("##v", x, 0.05f, 0, 0, "%.4g")) { Json a = Json::array(); for (float q : x) a.push(std::round((double)q * 1e4) / 1e4); holder.set(key, a); ch = true; }
    } else {
        std::string t = text;
        if (ImGui::InputText("##v", &t)) { holder.set(key, t); ch = true; }
    }
    ImGui::PopID();
    return ch;
}

/** The panel on the left: variables, functions and what the chosen one takes and gives. */
bool Editor::graphSide(Json& g, bool blocks) {
    bool ch = false;
    auto unique = [](const Json& list, const std::string& base) {
        for (int i = 1;; i++) { const std::string n = i == 1 ? base : base + std::to_string(i); bool used = false; for (const Json& x : list.items()) used |= x["name"].str() == n; if (!used) return n; }
    };
    ImGui::SeparatorText("Variables");
    Json& vars = g.ref("variables");
    if (!vars.isArr()) vars = Json::array();
    const float W = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
    int gone = -1;
    for (size_t i = 0; i < vars.size(); i++) {
        Json& v = vars.at(i);
        ImGui::PushID((int)i);
        std::string n = v["name"].str();
        const std::string before = n;
        ImGui::SetNextItemWidth(W * 0.5f - 6);
        if (ImGui::InputText("##name", &n) && !n.empty()) {
            // every use follows the new name
            std::function<void(Json&)> rename = [&](Json& x) {
                if (x.isObj()) { if (x["params"].isObj() && x["params"]["name"].str() == before && x["type"].str().find("_var") != std::string::npos) x.ref("params").set("name", n); for (auto& kv : x.fields()) rename(kv.second); }
                else if (x.isArr()) for (Json& y : x.items()) rename(y);
            };
            for (const char* k : {"nodes", "functions", "stacks"}) if (g.has(k)) rename(g.ref(k));
            v.set("name", n);
            ch = true;
        }
        ImGui::SameLine(0, 4);
        ch |= typeCombo("##type", v, W * 0.5f - h - 4);
        ImGui::SameLine(0, 4);
        if (ImGui::Button("×", ImVec2(h, 0))) gone = (int)i;
        const PinType t = visual::typeFrom(v["type"].str("number"));
        if (t != PinType::Object && t != PinType::List) ch |= valueField(v, "value", t, "", t == PinType::Vector ? "0, 0, 0" : t == PinType::Bool ? "false" : t == PinType::Number ? "0" : "", W * 0.62f, g);
        else ImGui::TextDisabled("initially empty");
        ImGui::SameLine();
        bool pub = v["public"].boolean(false);
        if (ImGui::Checkbox("Public", &pub)) { v.set("public", pub); ch = true; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Allows a separate value for each object: add a field with this name in the Inspector");
        ImGui::Spacing();
        ImGui::PopID();
    }
    if (gone >= 0) { vars.erase((size_t)gone); ch = true; }
    if (ImGui::Button("+ Variable", ImVec2(-1, 0))) { Json v = Json::object(); v.set("name", unique(vars, "value")); v.set("type", "number"); v.set("value", 0); vars.push(v); ch = true; }
    if (blocks) return ch;

    ImGui::SeparatorText("Functions");
    Json& fns = g.ref("functions");
    if (!fns.isArr()) fns = Json::array();
    if (ImGui::Selectable("Events", gview.fn.empty())) { gview.fn.clear(); gview.sel.clear(); gview.fit = true; }
    for (size_t i = 0; i < fns.size(); i++) { const std::string n = fns[i]["name"].str(); ImGui::PushID((int)i); if (ImGui::Selectable(n.c_str(), gview.fn == n)) { gview.fn = n; gview.sel.clear(); gview.fit = true; } ImGui::PopID(); }
    if (ImGui::Button("+ Function", ImVec2(-1, 0))) {
        const std::string n = unique(fns, "function");
        Json f = Json::parse(R"({"inputs":[{"name":"x","type":"number"}],"outputs":[{"name":"result","type":"number"}],"nodes":[{"id":1,"type":"fn_entry","x":40,"y":60},{"id":2,"type":"fn_return","x":420,"y":60}],"links":[{"from":1,"out":"then","to":2,"in":"exec"},{"from":1,"out":"x","to":2,"in":"result"}]})");
        f.set("name", n);
        for (Json& x : f.ref("nodes").items()) x.ref("params").set("name", n);
        fns.push(f);
        gview.fn = n;
        gview.sel.clear();
        ch = true;
    }
    for (size_t i = 0; i < fns.size(); i++) {
        Json& f = fns.at(i);
        if (f["name"].str() != gview.fn) continue;
        ImGui::SeparatorText("Function");
        std::string n = gview.fn;
        ImGui::SetNextItemWidth(W);
        if (ImGui::InputText("##fname", &n) && !n.empty()) {
            const std::string before = gview.fn;
            auto rename = [&](Json& list) { for (Json& x : list.items()) { const std::string t = x["type"].str(); if ((t == "call" || t == "fn_entry" || t == "fn_return") && x["params"]["name"].str() == before) x.ref("params").set("name", n); } };
            rename(g.ref("nodes"));
            for (Json& o : fns.items()) rename(o.ref("nodes"));
            f.set("name", n);
            gview.fn = n;
            ch = true;
        }
        for (const char* side : {"inputs", "outputs"}) {
            ImGui::TextDisabled("%s", side[0] == 'i' ? T("Parameters") : T("Return values"));
            Json& pins = f.ref(side);
            if (!pins.isArr()) pins = Json::array();
            int out = -1;
            ImGui::PushID(side);
            for (size_t k = 0; k < pins.size(); k++) {
                ImGui::PushID((int)k);
                std::string pn = pins[k]["name"].str();
                ImGui::SetNextItemWidth(W * 0.5f - 6);
                if (ImGui::InputText("##p", &pn) && !pn.empty()) { pins.at(k).set("name", pn); ch = true; }
                ImGui::SameLine(0, 4);
                ch |= typeCombo("##t", pins.at(k), W * 0.5f - h - 4);
                ImGui::SameLine(0, 4);
                if (ImGui::Button("×", ImVec2(h, 0))) out = (int)k;
                ImGui::PopID();
            }
            if (out >= 0) { pins.erase((size_t)out); ch = true; }
            if (ImGui::SmallButton("+ Add")) { Json q = Json::object(); q.set("name", unique(pins, side[0] == 'i' ? "x" : "result")); q.set("type", "number"); pins.push(q); ch = true; }
            ImGui::PopID();
        }
        ImGui::Spacing();
        if (ImGui::Button("Delete function", ImVec2(-1, 0))) { fns.erase(i); gview.fn.clear(); gview.sel.clear(); ch = true; }
        break;
    }
    return ch;
}

void Editor::graphPanel() {
    if (!panel("Graphs")) { ImGui::End(); return; }
    Json& graphs = proj.ref("graphs");
    if (!graphs.isObj()) graphs = Json::object();
    if (graphFile.empty() || !graphs.has(graphFile)) { graphFile = graphs.size() ? graphs.fields()[0].first : ""; gview = GraphView(); }
    if (gview.file != graphFile) { gview = GraphView(); gview.file = graphFile; }
    auto create = [&](const char* base, Json g) {
        std::string n;
        for (int i = 1; graphs.has(n = base + std::to_string(i)); i++) {}
        graphs.set(n, std::move(g));
        graphFile = n;
        snapshot();
        assetScanAt = -10;
    };
    if (assetList.empty()) scanAssets();
    // ---- toolbar
    ImGui::SetNextItemWidth(170);
    if (ImGui::BeginCombo("##graph", graphFile.empty() ? T("(none)") : graphFile.c_str())) {
        for (auto& [n, g] : graphs.fields()) if (ImGui::Selectable((n + (g["kind"].str() == "blocks" ? T("   blocks") : T("   blueprint"))).c_str(), n == graphFile)) graphFile = n;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("+ Blueprint")) create("blueprint", visual::newBlueprint());
    ImGui::SameLine(0, 4);
    if (ImGui::Button("+ Blocks")) create("blocks", visual::newBlocks());
    if (graphFile.empty() || !graphs.has(graphFile)) {
        ImGui::Spacing();
        ImGui::TextWrapped("Create game logic without writing code. Blueprints connect nodes with wires: events, actions, values and functions. Blocks snap together vertically. Both compile to a standard VX behaviour that can be attached to an object.");
        ImGui::End();
        return;
    }
    Json& g = graphs.ref(graphFile);
    const bool blocks = g["kind"].str() == "blocks";
    const std::string cls = visual::className(graphFile);
    ImGui::SameLine();
    ImGui::BeginDisabled(!selected || play);
    if (ImGui::Button("Assign to selected object")) if (Json* e = selEntity()) { e->set("script", cls); applySelected(); snapshot(); status(cls + T(" is assigned to ") + (*e)["name"].str()); }
    ImGui::EndDisabled();
    if (blocks) {
        ImGui::SameLine(0, 4);
        if (ImGui::Button("Convert to blueprint")) { create("blueprint", visual::blueprintFrom(g)); ImGui::End(); return; }
    }
    ImGui::SameLine();
    ImGui::Checkbox("VX code", &gview.code);
    // the state: compiled again only after a change
    const std::string now = g.dump();
    if (now != gview.compiledFrom) {
        gview.compiledFrom = now;
        gview.source = visual::compile(graphFile, g, gview.error);
        if (gview.error.empty()) gview.error = vx::VM::check(gview.source);
    }
    ImGui::SameLine();
    if (gview.error.empty()) ImGui::TextColored(ImVec4(0.5f, 0.85f, 0.5f, 1), "%s has been created", cls.c_str());
    else ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", gview.error.c_str());

    bool changed = false;
    ImGui::BeginChild("side", ImVec2(230, 0), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
    changed |= graphSide(g, blocks);
    ImGui::EndChild();
    ImGui::SameLine();
    if (gview.code) {
        ImGui::BeginChild("code", ImVec2(380, 0), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
        ImGui::PushFont(ImGui::GetIO().Fonts->Fonts.Size > 1 ? ImGui::GetIO().Fonts->Fonts[1] : nullptr, 0);
        ImGui::TextUnformatted(gview.source.c_str());
        ImGui::PopFont();
        ImGui::EndChild();
        ImGui::SameLine();
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("canvas", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    if (blocks) changed |= blockCanvas(g);
    else {
        Json* part = &g;
        if (!gview.fn.empty()) { part = nullptr; for (Json& f : g.ref("functions").items()) if (f["name"].str() == gview.fn) part = &f; if (!part) { gview.fn.clear(); part = &g; } }
        changed |= blueprintCanvas(g, *part);
    }
    ImGui::EndChild();
    if (changed && !play) { dirty = true; setTitle(); gview.pending = true; }
    if (gview.pending && !ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) { gview.pending = false; snapshot(); }
    ImGui::End();
}

/** Background, moving and zooming; the same for both kinds of canvas. */
void Editor::canvasMove(ImVec2 c0, ImVec2 size, bool hovered) {
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (hovered && (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 3) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0))) { gview.panX += io.MouseDelta.x; gview.panY += io.MouseDelta.y; }
    if (shell.fingers >= 2) { gview.panX += shell.panX; gview.panY += shell.panY; }
    if (hovered && (io.MouseWheel != 0 || (shell.fingers >= 2 && shell.pinch != 1))) {
        const float before = gview.zoom, mx = io.MousePos.x - c0.x, my = io.MousePos.y - c0.y;
        gview.zoom = std::clamp(gview.zoom * std::pow(1.12f, io.MouseWheel) * (shell.fingers >= 2 ? shell.pinch : 1), 0.35f, 1.8f);
        const float k = gview.zoom / before;
        gview.panX = mx - (mx - gview.panX) * k;
        gview.panY = my - (my - gview.panY) * k;
    }
    dl->AddRectFilled(c0, ImVec2(c0.x + size.x, c0.y + size.y), IM_COL32(26, 28, 32, 255));
    const float g = 24 * gview.zoom;
    const auto line = [&](float v, float pan) { return std::fabs(std::remainder((v - pan) / g, 5.0f)) < 0.01f ? IM_COL32(255, 255, 255, 20) : IM_COL32(255, 255, 255, 7); };
    for (float x = std::fmod(gview.panX, g); x < size.x; x += g) dl->AddLine(ImVec2(c0.x + x, c0.y), ImVec2(c0.x + x, c0.y + size.y), line(x, gview.panX));
    for (float y = std::fmod(gview.panY, g); y < size.y; y += g) dl->AddLine(ImVec2(c0.x, c0.y + y), ImVec2(c0.x + size.x, c0.y + y), line(y, gview.panY));
}

bool Editor::blueprintCanvas(Json& whole, Json& g) {
    Json& nodes = g.ref("nodes");
    Json& links = g.ref("links");
    Json& notes = g.ref("notes");
    for (Json* a : {&nodes, &links, &notes}) if (!a->isArr()) *a = Json::array();
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 c0 = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail();
    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    if (gview.fit && size.x > 50 && size.y > 50) {          // just opened: everything can be seen
        gview.fit = false;
        double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
        for (const Json& n : nodes.items()) { x0 = std::min(x0, n["x"].num()); y0 = std::min(y0, n["y"].num()); x1 = std::max(x1, n["x"].num() + 200); y1 = std::max(y1, n["y"].num() + 130); }
        for (const Json& n : notes.items()) { x0 = std::min(x0, n["x"].num()); y0 = std::min(y0, n["y"].num()); x1 = std::max(x1, n["x"].num() + n["w"].num()); y1 = std::max(y1, n["y"].num() + n["h"].num()); }
        if (x1 > x0) {
            gview.zoom = std::clamp(std::min((size.x - 60) / (float)(x1 - x0), (size.y - 60) / (float)(y1 - y0)), 0.45f, 1.0f);
            gview.panX = 30 - (float)x0 * gview.zoom;
            gview.panY = 30 - (float)y0 * gview.zoom;
        }
    }
    canvasMove(c0, size, ImGui::IsWindowHovered());
    const float z = gview.zoom, F = 15 * z, HEAD = 26 * z, ROW = 25 * z, R = 6 * z;
    const ImVec2 origin(c0.x + gview.panX, c0.y + gview.panY);
    bool changed = false;
    ImGui::PushFont(nullptr, F);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5 * z, 2 * z));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3 * z);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(18, 20, 24, 255));
    ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1);
    ImGui::BeginDisabled(play != nullptr);                  // while the game runs the blueprint is only watched

    auto wired = [&](int id, const std::string& pin, bool out) { for (const Json& l : links.items()) if (out ? (int)l["from"].num() == id && l["out"].str() == pin : (int)l["to"].num() == id && l["in"].str() == pin) return true; return false; };
    auto fieldW = [&](const Pin& p) {
        if (p.type == PinType::Object || p.type == PinType::List || p.type == PinType::Exec) return 0.0f;
        return (p.type == PinType::Vector ? 132 : p.type == PinType::Bool ? 22 : p.kind == "color" ? 24 : p.type == PinType::Number ? 58 : p.kind.empty() ? 96 : 84) * z;
    };
    int nextId = 1;
    for (const Json& n : nodes.items()) nextId = std::max(nextId, (int)n["id"].num() + 1);

    // ---- notes lie under everything
    int noteGone = -1;
    for (size_t i = 0; i < notes.size(); i++) {
        Json& n = notes.at(i);
        const ImVec2 a(origin.x + (float)n["x"].num() * z, origin.y + (float)n["y"].num() * z), b(a.x + (float)n["w"].num(300) * z, a.y + (float)n["h"].num(200) * z);
        dl->AddRectFilled(a, b, IM_COL32(255, 160, 90, 14), 6 * z);
        dl->AddRectFilled(a, ImVec2(b.x, a.y + HEAD), IM_COL32(255, 160, 90, 34), 6 * z, ImDrawFlags_RoundCornersTop);
        dl->AddRect(a, b, IM_COL32(255, 160, 90, 70), 6 * z);
        ImGui::PushID(1000000 + (int)i);
        std::string t = n["text"].str("Comment");
        dl->AddText(ImVec2(a.x + 10 * z, a.y + 5 * z), IM_COL32(255, 214, 184, 255), t.c_str());
        ImGui::SetCursorScreenPos(a);
        ImGui::InvisibleButton("head", ImVec2(std::max(1.0f, b.x - a.x), HEAD));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1)) {
            // the nodes inside go along
            const double dx = io.MouseDelta.x / z, dy = io.MouseDelta.y / z, x0 = n["x"].num(), y0 = n["y"].num(), x1 = x0 + n["w"].num(300), y1 = y0 + n["h"].num(200);
            for (Json& q : nodes.items()) if (q["x"].num() >= x0 && q["x"].num() <= x1 && q["y"].num() >= y0 && q["y"].num() <= y1) { q.set("x", q["x"].num() + dx); q.set("y", q["y"].num() + dy); }
            n.set("x", x0 + dx); n.set("y", y0 + dy);
            changed = true;
        }
        if (ImGui::BeginPopupContextItem("note")) {
            ImGui::SetNextItemWidth(220);
            if (ImGui::InputText("Text", &t)) { n.set("text", t); changed = true; }
            if (ImGui::MenuItem("Delete comment")) noteGone = (int)i;
            ImGui::EndPopup();
        }
        ImGui::SetCursorScreenPos(ImVec2(b.x - 14 * z, b.y - 14 * z));
        ImGui::InvisibleButton("size", ImVec2(14 * z, 14 * z));
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
        if (ImGui::IsItemActive()) { n.set("w", std::max(120.0, n["w"].num(300) + io.MouseDelta.x / z)); n.set("h", std::max(60.0, n["h"].num(200) + io.MouseDelta.y / z)); changed = true; }
        ImGui::PopID();
    }
    if (noteGone >= 0) { notes.erase((size_t)noteGone); changed = true; }

    // ---- where everything is
    std::vector<Laid> laid;
    std::vector<PinAt> pins;
    for (Json& n : nodes.items()) {
        Laid l{visual::defOf(whole, n), &n, (int)n["id"].num(), {}, {}, 0, 0, 0, 0};
        const bool action = l.d.kind == NodeDef::Action;
        for (const Pin& p : l.d.ins) l.leftW = std::max(l.leftW, 16 * z + ImGui::CalcTextSize(p.name.c_str()).x + (wired(l.id, p.id, false) ? 0 : 8 * z + fieldW(p)));
        for (const auto* v : {&l.d.execOuts, &l.d.outs}) for (const Pin& p : *v) l.rightW = std::max(l.rightW, 16 * z + ImGui::CalcTextSize(p.name.c_str()).x);
        l.rows = std::max((int)l.d.ins.size() + (action ? 1 : 0), (int)(l.d.execOuts.size() + l.d.outs.size()));
        float pw = 0;
        for (const visual::Param& p : l.d.params) { l.params += p.kind == "code" ? F * 5.2f + 8 * z : ROW; pw = std::max(pw, (p.name.empty() ? 0 : ImGui::CalcTextSize(p.name.c_str()).x + 8 * z) + (p.kind == "code" ? 220 : 100) * z + 20 * z); }
        l.size.x = std::max({l.leftW + l.rightW + 18 * z, ImGui::CalcTextSize(l.d.title.c_str()).x + 30 * z, pw, 110 * z});
        l.size.y = HEAD + (float)l.rows * ROW + l.params + 7 * z;
        l.at = ImVec2(origin.x + (float)n["x"].num() * z, origin.y + (float)n["y"].num() * z);
        float y = l.at.y + HEAD + ROW * 0.5f + 3 * z;
        if (action) { pins.push_back({l.id, "exec", false, PinType::Exec, ImVec2(l.at.x + 9 * z, y)}); y += ROW; }
        for (const Pin& p : l.d.ins) { pins.push_back({l.id, p.id, false, p.type, ImVec2(l.at.x + 9 * z, y)}); y += ROW; }
        y = l.at.y + HEAD + ROW * 0.5f + 3 * z;
        for (const auto* v : {&l.d.execOuts, &l.d.outs}) for (const Pin& p : *v) { pins.push_back({l.id, p.id, true, p.type, ImVec2(l.at.x + l.size.x - 9 * z, y)}); y += ROW; }
        laid.push_back(std::move(l));
    }
    auto pinAt = [&](int id, const std::string& pin, bool out) -> const PinAt* { for (const PinAt& p : pins) if (p.node == id && p.out == out && p.pin == pin) return &p; return nullptr; };

    // ---- wires; those which the running game has just used are lit
    const double nowT = play ? play->now() : 0;
    auto heat = [&](int id) { if (!play) return 0.0f; auto it = play->traces().find(id); return it == play->traces().end() ? 0.0f : std::max(0.0f, 1 - (float)(nowT - it->second) / 0.6f); };
    auto wire = [&](ImVec2 a, ImVec2 b, ImU32 col, float th, float hot) {
        const float dx = std::max(36 * z, std::fabs(b.x - a.x) * 0.5f);
        const ImVec2 c1(a.x + dx, a.y), c2(b.x - dx, b.y);
        dl->AddBezierCubic(a, c1, c2, b, col, th);
        if (hot > 0) {
            dl->AddBezierCubic(a, c1, c2, b, accent32((int)(255 * hot)), th + 1.5f * z);
            for (int i = 0; i < 3; i++) { const float t = (float)std::fmod(ImGui::GetTime() * 1.4 + i / 3.0, 1.0); dl->AddCircleFilled(ImBezierCubicCalc(a, c1, c2, b, t), 3.5f * z, IM_COL32(255, 200, 150, (int)(255 * hot))); }
        }
    };
    for (const Json& l : links.items()) {
        const PinAt *a = pinAt((int)l["from"].num(), l["out"].str(), true), *b = pinAt((int)l["to"].num(), l["in"].str(), false);
        if (!a || !b) continue;
        const bool ex = a->type == PinType::Exec;
        wire(a->pos, b->pos, pinColor(a->type), (ex ? 2.6f : 2.0f) * z, ex ? std::min(heat(a->node), heat(b->node)) : 0);
    }

    // ---- nodes
    bool over = false;
    std::vector<int> gone;
    bool duplicate = false;
    for (Laid& l : laid) {
        const ImVec2 p = l.at, q(p.x + l.size.x, p.y + l.size.y);
        if (q.x < c0.x - 50 || p.x > c0.x + size.x + 50 || q.y < c0.y - 50 || p.y > c0.y + size.y + 50) continue;
        Json& n = *l.n;
        const bool sel = gview.sel.count(l.id) > 0, value = l.d.kind == NodeDef::Value;
        const float hot = heat(l.id);
        dl->AddRectFilled(ImVec2(p.x + 3 * z, p.y + 5 * z), ImVec2(q.x + 3 * z, q.y + 5 * z), IM_COL32(0, 0, 0, 80), R);
        dl->AddRectFilled(p, q, IM_COL32(42, 45, 52, 250), R);
        const ImU32 gc = groupColor(l.d.group);
        dl->AddRectFilled(p, ImVec2(q.x, p.y + HEAD), value ? (gc & 0x00ffffff) | 0x90000000 : gc, R, ImDrawFlags_RoundCornersTop);
        dl->AddText(ImVec2(p.x + 10 * z, p.y + 5 * z), IM_COL32(255, 255, 255, 255), l.d.title.c_str());
        dl->AddRect(p, q, sel ? accent32(255) : hot > 0 ? accent32((int)(200 * hot)) : IM_COL32(12, 13, 15, 255), R, 0, (sel ? 2.4f : hot > 0 ? 2.0f : 1.0f) * z);
        ImGui::PushID(l.id);
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton("head", ImVec2(l.size.x, HEAD));
        if (ImGui::IsItemHovered()) { over = true; if (!l.d.help.empty() && !ImGui::IsMouseDown(0)) ImGui::SetTooltip("%s", l.d.help.c_str()); }
        if (ImGui::IsItemActivated()) { if (io.KeyCtrl || io.KeyShift) { if (!gview.sel.erase(l.id)) gview.sel.insert(l.id); } else if (!sel) gview.sel = {l.id}; }
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1)) {
            for (Json& o : nodes.items()) if (gview.sel.count((int)o["id"].num())) { o.set("x", o["x"].num() + io.MouseDelta.x / z); o.set("y", o["y"].num() + io.MouseDelta.y / z); }
            changed = true;
        }
        if (ImGui::BeginPopupContextItem("node")) {
            if (!gview.sel.count(l.id)) gview.sel = {l.id};
            const bool fixed = l.d.type == "fn_entry";
            if (ImGui::MenuItem("Delete", "Del", false, !fixed)) gone.assign(gview.sel.begin(), gview.sel.end());
            if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, !fixed)) duplicate = true;
            if (ImGui::MenuItem("Disconnect all wires")) { cut(links, [&](const Json& x) { return (int)x["from"].num() == l.id || (int)x["to"].num() == l.id; }); changed = true; }
            if (l.d.type == "call" && ImGui::MenuItem("Open function")) { gview.fn = n["params"]["name"].str(); gview.sel.clear(); }
            ImGui::EndPopup();
        }
        // the inputs with their values, the names of the outputs
        float y = p.y + HEAD + 3 * z + (l.d.kind == NodeDef::Action ? ROW : 0);
        for (const Pin& in : l.d.ins) {
            dl->AddText(ImVec2(p.x + 19 * z, y + (ROW - F) * 0.5f), IM_COL32(206, 210, 218, 255), in.name.c_str());
            const float w = fieldW(in);
            if (!wired(l.id, in.id, false)) {
                const float x = p.x + 19 * z + (in.name.empty() ? 0 : ImGui::CalcTextSize(in.name.c_str()).x + 7 * z);
                if (w > 0) {
                    ImGui::SetCursorScreenPos(ImVec2(x, y + (ROW - F - 4 * z) * 0.5f));
                    if (valueField(n.ref("in"), in.id, in.type, in.kind, in.def, w, whole)) changed = true;
                    over |= ImGui::IsItemHovered();
                } else if (in.def == "self") dl->AddText(ImVec2(x, y + (ROW - F) * 0.5f), IM_COL32(120, 128, 142, 255), "this");
            }
            y += ROW;
        }
        y = p.y + HEAD + 3 * z;
        for (const auto* v : {&l.d.execOuts, &l.d.outs}) for (const Pin& o : *v) { dl->AddText(ImVec2(q.x - 19 * z - ImGui::CalcTextSize(o.name.c_str()).x, y + (ROW - F) * 0.5f), IM_COL32(206, 210, 218, 255), o.name.c_str()); y += ROW; }
        y = p.y + HEAD + (float)l.rows * ROW + 4 * z;
        for (const visual::Param& r : l.d.params) {
            float x = p.x + 10 * z;
            if (!r.name.empty()) { dl->AddText(ImVec2(x, y + (ROW - F) * 0.5f), IM_COL32(150, 157, 170, 255), r.name.c_str()); x += ImGui::CalcTextSize(r.name.c_str()).x + 8 * z; }
            ImGui::SetCursorScreenPos(ImVec2(x, y + (r.kind == "code" ? 2 * z : (ROW - F - 4 * z) * 0.5f)));
            if (valueField(n.ref("params"), r.id, PinType::Text, r.kind, r.def, q.x - 10 * z - x, whole)) changed = true;
            over |= ImGui::IsItemHovered();
            y += r.kind == "code" ? F * 5.2f + 8 * z : ROW;
        }
        // clicks on the body belong to the node
        if (ImGui::IsMouseHoveringRect(p, q)) over = true;
        ImGui::PopID();
    }

    // ---- pins
    const PinAt* at = nullptr;
    for (const PinAt& p : pins) {
        const bool hov = hovered && std::hypot(io.MousePos.x - p.pos.x, io.MousePos.y - p.pos.y) < 9 * z;
        if (hov) at = &p;
        const bool full = wired(p.node, p.pin, p.out);
        const ImU32 col = pinColor(p.type);
        const float s = z * (hov ? 1.25f : 1.0f);
        if (p.type == PinType::Exec) {
            const ImVec2 a[5] = {{p.pos.x - 4 * s, p.pos.y - 5 * s}, {p.pos.x + s, p.pos.y - 5 * s}, {p.pos.x + 6 * s, p.pos.y}, {p.pos.x + s, p.pos.y + 5 * s}, {p.pos.x - 4 * s, p.pos.y + 5 * s}};
            if (full) dl->AddConvexPolyFilled(a, 5, col); else dl->AddPolyline(a, 5, col, ImDrawFlags_Closed, 1.5f * z);
        } else if (full) dl->AddCircleFilled(p.pos, 5 * s, col);
        else { dl->AddCircleFilled(p.pos, 5 * s, IM_COL32(24, 26, 30, 255)); dl->AddCircle(p.pos, 5 * s, col, 0, 1.8f * z); }
    }

    // ---- making and cutting wires
    auto typeOf = [&](int id, const std::string& pin, bool out) { const PinAt* p = pinAt(id, pin, out); return p ? p->type : PinType::Any; };
    auto connect = [&](int f, const std::string& o, int t, const std::string& i) {
        const PinType a = typeOf(f, o, true), b = typeOf(t, i, false);
        if (f == t || !visual::fits(a, b)) { status(T("Incompatible pin types")); return; }
        // an input has one source, an exit leads to one place
        if (a == PinType::Exec) cut(links, [&](const Json& l) { return (int)l["from"].num() == f && l["out"].str() == o; });
        else cut(links, [&](const Json& l) { return (int)l["to"].num() == t && l["in"].str() == i; });
        Json l = Json::object();
        l.set("from", f); l.set("out", o); l.set("to", t); l.set("in", i);
        links.push(l);
        changed = true;
    };
    if (at && !play && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (io.KeyAlt) changed |= cut(links, [&](const Json& l) { return at->out ? (int)l["from"].num() == at->node && l["out"].str() == at->pin : (int)l["to"].num() == at->node && l["in"].str() == at->pin; });
        else {
            gview.linkNode = at->node; gview.linkPin = at->pin; gview.linkOut = at->out;
            // taking hold of a wired input takes the wire along
            if (!at->out && at->type != PinType::Exec) for (const Json& l : links.items()) if ((int)l["to"].num() == at->node && l["in"].str() == at->pin) {
                gview.linkNode = (int)l["from"].num(); gview.linkPin = l["out"].str(); gview.linkOut = true;
                const int tn = at->node; const std::string ti = at->pin;
                cut(links, [&](const Json& x) { return (int)x["to"].num() == tn && x["in"].str() == ti; });
                changed = true;
                break;
            }
        }
    }
    bool openMenu = false;
    if (gview.linkNode >= 0) {
        if (const PinAt* a = pinAt(gview.linkNode, gview.linkPin, gview.linkOut)) {
            const ImU32 c = at && at->out != gview.linkOut && !visual::fits(gview.linkOut ? a->type : at->type, gview.linkOut ? at->type : a->type) ? IM_COL32(230, 60, 50, 255) : pinColor(a->type);
            if (gview.linkOut) wire(a->pos, io.MousePos, c, 2.2f * z, 0); else wire(io.MousePos, a->pos, c, 2.2f * z, 0);
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if (at && at->out != gview.linkOut) { if (gview.linkOut) connect(gview.linkNode, gview.linkPin, at->node, at->pin); else connect(at->node, at->pin, gview.linkNode, gview.linkPin); }
            else if (!at && !over && hovered) { openMenu = true; gview.menuNode = gview.linkNode; gview.menuPin = gview.linkPin; gview.menuOut = gview.linkOut; }
            gview.linkNode = -1;
        }
    }

    // ---- choosing with a frame
    if (hovered && !over && !at && gview.linkNode < 0 && ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { gview.framing = true; gview.frameX = io.MousePos.x; gview.frameY = io.MousePos.y; if (!io.KeyCtrl && !io.KeyShift) gview.sel.clear(); }
    if (gview.framing && shell.phone) {                     // a finger on an empty place moves the canvas
        gview.panX += io.MouseDelta.x; gview.panY += io.MouseDelta.y;
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) gview.framing = false;
    } else if (gview.framing) {
        const ImVec2 a(std::min(gview.frameX, io.MousePos.x), std::min(gview.frameY, io.MousePos.y)), b(std::max(gview.frameX, io.MousePos.x), std::max(gview.frameY, io.MousePos.y));
        dl->AddRectFilled(a, b, accent32(24));
        dl->AddRect(a, b, accent32(160));
        for (const Laid& l : laid) if (l.at.x < b.x && l.at.x + l.size.x > a.x && l.at.y < b.y && l.at.y + l.size.y > a.y) gview.sel.insert(l.id);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) gview.framing = false;
    }

    // ---- keys
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !io.WantTextInput && !play) {
        if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) gone.assign(gview.sel.begin(), gview.sel.end());
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_A)) for (const Laid& l : laid) gview.sel.insert(l.id);
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C) || duplicate) copyNodes(g);
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V)) changed |= pasteNodes(g, (double)((io.MousePos.x - origin.x) / z), (double)((io.MousePos.y - origin.y) / z));
        if (ImGui::IsKeyPressed(ImGuiKey_Home)) gview.fit = true;
    }
    if (duplicate) { copyNodes(g); double x = 1e9, y = 1e9; for (const Laid& l : laid) if (gview.sel.count(l.id)) { x = std::min(x, (*l.n)["x"].num()); y = std::min(y, (*l.n)["y"].num()); } changed |= pasteNodes(g, x + 40, y + 40); }
    if (!gone.empty()) {
        auto dead = [&](int id) { if (std::find(gone.begin(), gone.end(), id) == gone.end()) return false; for (const Laid& l : laid) if (l.id == id) return l.d.type != "fn_entry"; return false; };
        cut(links, [&](const Json& l) { return dead((int)l["from"].num()) || dead((int)l["to"].num()); });
        cut(nodes, [&](const Json& n) { return dead((int)n["id"].num()); });
        gview.sel.clear();
        changed = true;
    }

    // ---- the menu of new nodes
    if (hovered && !over && !at && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && std::hypot(ImGui::GetMouseDragDelta(ImGuiMouseButton_Right, 0).x, ImGui::GetMouseDragDelta(ImGuiMouseButton_Right, 0).y) < 4 && !ImGui::IsAnyItemHovered()) { openMenu = true; gview.menuNode = -1; }
    ImGui::EndDisabled();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    ImGui::PopFont();
    if (openMenu && !play) { gview.addX = (io.MousePos.x - origin.x) / z; gview.addY = (io.MousePos.y - origin.y) / z; ImGui::OpenPopup("add"); }
    ImGui::SetNextWindowSizeConstraints(ImVec2(260, 120), ImVec2(420, 460));
    if (ImGui::BeginPopup("add")) {
        static std::string filter;
        if (ImGui::IsWindowAppearing()) { filter.clear(); ImGui::SetKeyboardFocusHere(); }
        ImGui::SetNextItemWidth(-1);
        const bool enter = ImGui::InputTextWithHint("##find", "Search…", &filter, ImGuiInputTextFlags_EnterReturnsTrue);
        const PinType have = gview.menuNode >= 0 ? typeOf(gview.menuNode, gview.menuPin, gview.menuOut) : PinType::Any;
        // which pin of a new node would take the wire
        auto takes = [&](const NodeDef& d) -> std::string {
            if (gview.menuNode < 0) return "-";
            if (gview.menuOut) { if (have == PinType::Exec) return d.kind == NodeDef::Action ? "exec" : ""; for (int pass = 0; pass < 2; pass++) for (const Pin& p : d.ins) if (pass ? visual::fits(have, p.type) : have == p.type) return p.id; }
            else { if (have == PinType::Exec) return d.execOuts.empty() ? "" : d.execOuts[0].id; for (int pass = 0; pass < 2; pass++) for (const Pin& p : d.outs) if (pass ? visual::fits(p.type, have) : have == p.type) return p.id; }
            return "";
        };
        auto place = [&](const NodeDef& d, Json params) {
            Json n = Json::object();
            const int id = nextId++;
            n.set("id", id); n.set("type", d.type); n.set("x", gview.addX); n.set("y", gview.addY); n.set("params", std::move(params)); n.set("in", Json::object());
            const NodeDef full = visual::defOf(whole, n);
            nodes.push(n);
            if (gview.menuNode >= 0) if (const std::string pin = takes(full); !pin.empty()) {
                const PinType mine = have == PinType::Exec ? PinType::Exec : PinType::Any;
                pins.push_back({id, pin, !gview.menuOut, mine, {}});
                if (gview.menuOut) connect(gview.menuNode, gview.menuPin, id, pin); else connect(id, pin, gview.menuNode, gview.menuPin);
            }
            gview.sel = {id};
            changed = true;
            ImGui::CloseCurrentPopup();
        };
        const std::string f = lower(filter);
        bool first = true;
        auto item = [&](const std::string& title, const NodeDef& d, const Json& params) {
            if (!f.empty() && lower(title + " " + d.group + " " + d.help).find(f) == std::string::npos) return;
            if (ImGui::Selectable(title.c_str(), first && !f.empty()) || (first && enter)) place(d, params);
            if (ImGui::IsItemHovered() && !d.help.empty()) ImGui::SetTooltip("%s", d.help.c_str());
            first = false;
        };
        ImGui::BeginChild("list", ImVec2(300, 340));
        for (const std::string& gr : visual::groups()) {
            std::vector<const NodeDef*> in;
            for (const NodeDef& d : visual::nodeDefs()) if (d.group == gr && d.type != "fn_entry" && (gview.fn.empty() ? d.type != "fn_return" : d.kind != NodeDef::Event && !d.waits)) in.push_back(&d);
            if (gview.menuNode >= 0) in.erase(std::remove_if(in.begin(), in.end(), [&](const NodeDef* d) { return d->type != "call" && takes(*d).empty(); }), in.end());
            if (in.empty()) continue;
            if (f.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, groupColor(gr) | 0x00404040); const bool open = ImGui::TreeNodeEx(gr.c_str(), gview.menuNode >= 0 ? ImGuiTreeNodeFlags_DefaultOpen : 0); ImGui::PopStyleColor(); if (!open) continue; }
            for (const NodeDef* d : in) {
                if (d->type == "call") { for (const Json& fn : whole["functions"].items()) { Json p = Json::object(); p.set("name", fn["name"]); item("Call " + fn["name"].str(), *d, p); } continue; }
                if (d->type == "fn_return") { Json p = Json::object(); p.set("name", gview.fn); item("Return", *d, p); continue; }
                if (d->type == "get_var" || d->type == "set_var" || d->type == "change_var") {
                    for (const Json& v : whole["variables"].items()) { if (d->type == "change_var" && v["type"].str("number") != "number") continue; Json p = Json::object(); p.set("name", v["name"]); item((d->type == "get_var" ? "Get " : d->type == "set_var" ? "Set " : "Change ") + v["name"].str(), *d, p); }
                    continue;
                }
                item(d->title, *d, Json::object());
            }
            if (f.empty()) ImGui::TreePop();
        }
        if (gview.menuNode < 0 && (f.empty() || lower("note comment").find(f) != std::string::npos)) if (ImGui::Selectable("Comment")) {
            Json n = Json::object();
            n.set("x", gview.addX); n.set("y", gview.addY); n.set("w", 320); n.set("h", 180); n.set("text", "Note (right click to change)");
            notes.push(n);
            changed = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }
    if (nodes.size() == 0) dl->AddText(ImVec2(c0.x + 24, c0.y + 20), IM_COL32(150, 156, 168, 255), T("Right-click: add a node. Drag between pins: connect. Alt + click a pin: disconnect."));
    const std::string where = (gview.fn.empty() ? "Events" : "Function " + gview.fn) + (play ? "   ·   running" : "");
    dl->AddText(nullptr, 22, ImVec2(c0.x + size.x - 16 - ImGui::GetFont()->CalcTextSizeA(22, FLT_MAX, 0, where.c_str()).x, c0.y + size.y - 34), IM_COL32(255, 255, 255, 46), where.c_str());
    return changed && !play;
}

void Editor::copyNodes(const Json& g) {
    Json c = Json::object(), n = Json::array(), l = Json::array();
    for (const Json& x : g["nodes"].items()) if (gview.sel.count((int)x["id"].num()) && x["type"].str() != "fn_entry") n.push(x);
    for (const Json& x : g["links"].items()) if (gview.sel.count((int)x["from"].num()) && gview.sel.count((int)x["to"].num())) l.push(x);
    if (!n.size()) return;
    c.set("vx_nodes", n);
    c.set("links", l);
    ImGui::SetClipboardText(c.dump().c_str());
}

bool Editor::pasteNodes(Json& g, double x, double y) {
    const char* t = ImGui::GetClipboardText();
    if (!t || !strstr(t, "vx_nodes")) return false;
    Json c;
    try { c = Json::parse(t); } catch (std::exception&) { return false; }
    int next = 1;
    for (const Json& n : g["nodes"].items()) next = std::max(next, (int)n["id"].num() + 1);
    double x0 = 1e9, y0 = 1e9;
    for (const Json& n : c["vx_nodes"].items()) { x0 = std::min(x0, n["x"].num()); y0 = std::min(y0, n["y"].num()); }
    std::map<int, int> to;
    gview.sel.clear();
    for (const Json& n : c["vx_nodes"].items()) {
        Json m = n;
        to[(int)n["id"].num()] = next;
        gview.sel.insert(next);
        m.set("id", next++);
        m.set("x", n["x"].num() - x0 + x);
        m.set("y", n["y"].num() - y0 + y);
        g.ref("nodes").push(m);
    }
    for (const Json& l : c["links"].items()) {
        const int a = (int)l["from"].num(), b = (int)l["to"].num();
        if (!to.count(a) || !to.count(b)) continue;
        Json m = l;
        m.set("from", to[a]); m.set("to", to[b]);
        g.ref("links").push(m);
    }
    return true;
}

}  // namespace vxe
