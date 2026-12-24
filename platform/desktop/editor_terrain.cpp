// Terrain in the editor: making hills, brushes that shape and paint them, the layers and the grass.
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>

#include "editor.h"
#include "editor_rows.h"

#include "lang.h"

namespace vxe {

namespace {
const char* TOOLS[] = {"Off", "Raise", "Lower", "Smooth", "Flatten", "Noise brush", "Paint"};
const char* TIPS[] = {"Select and move objects with the mouse", "Raise the terrain (Ctrl: lower, Shift: smooth)", "Lower the terrain (Ctrl: raise, Shift: smooth)", "Smooth the terrain", "Level the terrain to the height at the start of the stroke", "Add small height variations", "Paint a terrain layer"};
}

Terrain* Editor::selectedTerrain(std::string* name) {
    Json* e = play || !selected ? nullptr : selEntity();
    if (!e) return nullptr;
    const std::string m = (*e)["model"].str();
    if (assets::ext(m) != "terrain") return nullptr;
    if (name) *name = m;
    return edit->terrain(m);
}

/** The terrain goes from the engine into the project. */
void Editor::keepTerrain(const std::string& name) {
    const Terrain* t = edit->terrain(name);
    if (!t) return;
    const std::vector<uint8_t> b = t->save();
    Json a = Json::object();
    a.set("type", "model");
    a.set("data", assets::base64Encode(b.data(), b.size()));
    proj.ref("assets").set(name, a);
    snapshot();
}

/** The fog of a new scene ends after 160 metres: a wide land would lie in it. */
void Editor::seeFar(float metres) {
    Json& env = sceneJson().ref("environment");
    const Json& f = env["fog"];
    if (env.has("fog") && !f.isArr()) return;                 // there is none
    const std::string color = f[0].str("#cfe6f5");
    if (f.isArr() && f[2].num(160) >= metres) return;
    Json n = Json::array();
    n.push(color); n.push((double)metres * 0.35); n.push((double)metres);
    env.set("fog", n);
}

void Editor::newTerrain() {
    if (play) return;
    std::string name;
    for (int i = 1; i < 1000; i++) { name = "terrain " + std::to_string(i) + ".terrain"; if (!proj["assets"].has(name)) break; }
    Terrain t;
    t.reset(129, 120);
    t.generate(hills.seed, 0.01f, 0, false, -1e6f);
    const std::vector<uint8_t> b = t.save();
    Json a = Json::object();
    a.set("type", "model");
    a.set("data", assets::base64Encode(b.data(), b.size()));
    proj.ref("assets").set(name, a);
    Json e = project::newEntity(proj, "cube");
    e.set("name", "Terrain " + std::to_string((int)e["id"].num()));
    e.set("model", name);
    e.set("body", "static");
    e.set("color", "#ffffff");
    Json pos = Json::array(); pos.push(0.0); pos.push(0.0); pos.push(0.0);
    e.set("pos", pos);
    const int id = (int)e["id"].num();
    sceneJson().ref("entities").push(e);
    seeFar(600);
    rebuild();
    select(id);
    snapshot();
    terrainTool = 1;
    status(T("Flat terrain created. Generate hills in the Inspector or shape it with the brush"));
}

void Editor::newWater() {
    if (play) return;
    Json e = project::newEntity(proj, "water");
    e.set("color", "#1c6a78");
    Json s = Json::array(); s.push(200.0); s.push(1.0); s.push(200.0);
    e.set("scale", s);
    Json pos = Json::array(); pos.push(0.0); pos.push(0.0); pos.push(0.0);
    e.set("pos", pos);
    seeFar(600);
    rebuild();
    addEntity(e, false);
}

void Editor::newDecal() {
    if (play) return;
    Json e = project::newEntity(proj, "decal");
    e.set("name", "Decal " + std::to_string((int)e["id"].num()));
    e.set("color", "#ffffff");
    e.set("shadow", false);
    Json s = Json::array(); s.push(2.0); s.push(1.0); s.push(2.0);
    e.set("scale", s);
    addEntity(e);
}

bool Editor::inspectorWater(Json& e) {
    bool ch = false;
    if (!component("Water", "sphere")) return false;
    ch |= colorRow("Color", e, "color", "#1c6a78");
    ch |= floatRow("Visibility depth (m)", e, "clear", 4, 0.05f, 0.05f, 100);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Maximum depth visible through the water");
    ch |= floatRow("Waves (m)", e, "waves", 0.25f, 0.01f, 0, 20);
    ch |= floatRow("Wavelength", e, "wave_length", 9, 0.1f, 0.5f, 500);
    ch |= floatRow("Direction", e, "wave_dir", 35, 1, -360, 360, "%.0f°");
    ch |= floatRow("Foam", e, "foam", 0.8f, 0.01f, 0, 2);
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("Dynamic objects float on the surface. The floats field controls their buoyancy (0: sinks).");
    ImGui::PopTextWrapPos();
    return ch;
}

void Editor::inspectorTerrain(const std::string& name) {
    Terrain* t = edit->terrain(name);
    if (!t) { ImGui::TextDisabled("Terrain %s could not be read", name.c_str()); return; }
    const float w = ImGui::GetContentRegionAvail().x;
    if (component("Brush", "move")) {
        const int inRow = w > 330 ? 4 : 3;
        const float bw = (w - 4.0f * (float)(inRow - 1)) / (float)inRow;
        for (int i = 0; i < 7; i++) {
            if (i % inRow) ImGui::SameLine(0, 4);
            const bool on = terrainTool == i;
            if (on) { ImGui::PushStyleColor(ImGuiCol_Button, accentVec(1)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.1f, 0.07f, 0.04f, 1)); }
            if (ImGui::Button(L(TOOLS[i]), ImVec2(bw, 0))) terrainTool = i;
            if (on) ImGui::PopStyleColor(2);
            if (ImGui::IsItemHovered() && !shell.phone) ImGui::SetTooltip("%s", T(TIPS[i]));
        }
        label("Size (m)");
        ImGui::SliderFloat("##radius", &brushRadius, 0.5f, std::max(10.0f, t->size / 3), "%.1f", ImGuiSliderFlags_Logarithmic);
        label("Strength");
        ImGui::SliderFloat("##strength", &brushStrength, 0.05f, 1, "%.2f");
        if (terrainTool == 6) {
            label("Layer");
            for (int i = 0; i < 4; i++) {
                if (i) ImGui::SameLine(0, 5);
                ImGui::PushID(i);
                AssetItem a{t->layers[i], "image", "", false};
                Thumb& th = thumb(a);
                const float s = std::min(46.0f, (ImGui::GetContentRegionAvail().x) / (float)(4 - i) - 6);
                const ImVec2 p = ImGui::GetCursorScreenPos();
                if (ImGui::InvisibleButton("layer", ImVec2(s, s))) brushLayer = i;
                if (th.tex) ImGui::GetWindowDrawList()->AddImageRounded((ImTextureID)(intptr_t)th.tex, p, ImVec2(p.x + s, p.y + s), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 5);
                else ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + s, p.y + s), IM_COL32(90, 90, 90, 255), 5);
                if (brushLayer == i) ImGui::GetWindowDrawList()->AddRect(p, ImVec2(p.x + s, p.y + s), accent32(255), 5.0f, 0, 3.0f);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", t->layers[i].c_str());
                ImGui::PopID();
            }
        }
        if (!shell.phone) ImGui::TextDisabled("[ and ]: adjust brush size");
    }
    if (component("Hills", "model")) {
        label("Size (m)"); ImGui::DragFloat("##size", &hills.size, 1, 8, 4000, "%.0f");
        const char* details[] = {"65 × 65", "129 × 129", "257 × 257", "513 × 513"};
        const int points[] = {65, 129, 257, 513};
        int d = 1;
        for (int i = 0; i < 4; i++) if (hills.points == points[i]) d = i;
        label("Resolution"); if (ImGui::Combo("##points", &d, details, 4)) hills.points = points[d];
        label("Height (m)"); ImGui::DragFloat("##height", &hills.height, 0.2f, 0, 1000, "%.1f");
        label("Roughness"); ImGui::SliderFloat("##rough", &hills.rough, 0, 1, "%.2f");
        label("Number"); ImGui::InputInt("##seed", &hills.seed); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Random seed");
        label("Island"); ImGui::Checkbox("##island", &hills.island);
        const float half = (w - 6) / 2;
        const bool dice = ImGui::Button("Randomize", ImVec2(half, 0));
        if (dice) hills.seed = hills.seed * 1103 % 99991 + 7;
        ImGui::SameLine(0, 6);
        if (ImGui::Button("Generate terrain", ImVec2(half, 0)) || dice) {
            const Terrain before = *t;
            Terrain n;
            n.reset(hills.points, hills.size);
            n.generate((uint32_t)hills.seed, hills.height, hills.rough, hills.island, hills.island ? 0.0f : -1e6f);
            for (int i = 0; i < 4; i++) { n.layers[i] = before.layers[i]; n.repeat[i] = before.repeat[i]; }
            n.grass = before.grass; n.grassHeight = before.grassHeight; n.grassColor = before.grassColor;
            *t = n;
            seeFar(std::max(400.0f, hills.size * 3));
            keepTerrain(name);
            rebuild();
            return;
        }
        if (ImGui::Button("Auto-paint by slope and height", ImVec2(-1, 0))) { t->paintBySlope(hills.island ? 0.0f : -1e6f); edit->terrainChanged(name, {}, false, true); keepTerrain(name); }
    }
    if (component("Layers and grass", "image")) {
        bool ch = false, done = false;
        for (int i = 0; i < 4; i++) {
            ImGui::PushID(i);
            char n[20];
            snprintf(n, sizeof n, T("Layer %d"), i + 1);
            labelOf(n);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.62f);
            if (ImGui::BeginCombo("##layer", t->layers[i].c_str())) {
                for (const std::string& s : surfaceNames()) if (ImGui::Selectable(s.c_str(), s == t->layers[i])) { t->layers[i] = s; ch = done = true; }
                ImGui::Separator();
                for (const AssetItem& a : assetList) if (a.kind == "image" && ImGui::Selectable(a.name.c_str(), a.name == t->layers[i])) { t->layers[i] = a.name; ch = done = true; }
                ImGui::EndCombo();
            }
            ImGui::SameLine(0, 4);
            ImGui::SetNextItemWidth(-1);
            ch |= ImGui::DragFloat("##repeat", &t->repeat[i], 0.05f, 0.2f, 200, "%.1f m");
            done |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::PopID();
        }
        label("Grass"); ch |= ImGui::SliderFloat("##grass", &t->grass, 0, 2, "%.2f"); done |= ImGui::IsItemDeactivatedAfterEdit();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Grows on areas painted with the first layer");
        label("Grass height"); ch |= ImGui::SliderFloat("##gh", &t->grassHeight, 0.1f, 2, "%.2f m"); done |= ImGui::IsItemDeactivatedAfterEdit();
        label("Grass color"); ch |= ImGui::ColorEdit3("##gc", &t->grassColor.r, ImGuiColorEditFlags_NoInputs); done |= ImGui::IsItemDeactivatedAfterEdit();
        if (ch) edit->terrainChanged(name, {}, false, false, true);
        if (done) keepTerrain(name);
    }
    ImGui::TextDisabled("%d × %d points, %.0f m, height %.1f to %.1f m", t->n, t->n, (double)t->size, (double)t->lowest(), (double)t->highest());
}

/** The brush in the scene view. true: the mouse belongs to it. */
bool Editor::terrainBrush(float mx, float my, float vw, float vh, bool hovered, float dt) {
    brushRing.clear();
    std::string name;
    Terrain* t = terrainTool ? selectedTerrain(&name) : nullptr;
    if (!t) { brushing = false; return false; }
    const Json& e = *selEntity();
    const ImGuiIO& io = ImGui::GetIO();
    const V3 at((float)e["pos"][0].num(), (float)e["pos"][1].num(), (float)e["pos"][2].num());
    V3 o, d, hit;
    mouseRay(mx, my, vw, vh, o, d);
    if (!io.WantTextInput && hovered) {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket)) brushRadius = std::max(0.5f, brushRadius / 1.15f);
        if (ImGui::IsKeyPressed(ImGuiKey_RightBracket)) brushRadius = std::min(t->size, brushRadius * 1.15f);
    }
    const bool down = ImGui::IsMouseDown(ImGuiMouseButton_Left) && shell.fingers < 2;
    const bool found = hovered && edit->terrainRay(selected, o, d, hit);
    if (found) {
        const int n = 48;
        for (int i = 0; i < n; i++) {
            V3 p[2];
            for (int k = 0; k < 2; k++) { const float a = 6.2831853f * (float)(i + k) / (float)n, x = hit.x + std::cos(a) * brushRadius, z = hit.z + std::sin(a) * brushRadius; p[k] = V3(x, at.y + t->height(x - at.x, z - at.z) + 0.06f, z); }
            brushRing.push_back({p[0], p[1]});
        }
    }
    if (!down) { if (brushing) { brushing = false; keepTerrain(name); } return found && !io.KeyAlt; }
    if (!brushing) {
        if (!found || !ImGui::IsMouseClicked(ImGuiMouseButton_Left) || io.KeyAlt) return found && !io.KeyAlt;
        brushing = true;
        flattenTo = hit.y - at.y;
    }
    if (!found) return true;
    int tool = terrainTool;
    if (io.KeyShift) tool = 3;
    else if (io.KeyCtrl && tool <= 2) tool = 3 - tool;
    static const Terrain::Tool kinds[] = {Terrain::Tool::Raise, Terrain::Tool::Raise, Terrain::Tool::Lower, Terrain::Tool::Smooth, Terrain::Tool::Flatten, Terrain::Tool::Roughen, Terrain::Tool::Paint};
    const float step = std::min(dt, 0.1f), strength = tool == 1 || tool == 2 ? brushStrength * step * (2 + brushRadius * 0.9f) : tool == 5 ? brushStrength * step * 6 : brushStrength * step * 14;
    const Terrain::Area a = t->brush(kinds[tool], hit.x - at.x, hit.z - at.z, brushRadius, strength, flattenTo, brushLayer);
    if (!a.empty()) edit->terrainChanged(name, a, tool != 6, tool == 6);
    return true;
}

}  // namespace vxe
