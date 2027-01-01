// Editor of VX Engine – Inspector (components as in Unity), World (environment, image effects, start camera),
// Project (assets with thumbnails, folders, import), Scripts (colours, suggestions, errors), Console, Animation.
#include "../../src/core/png.h"
#include "editor.h"
#include "editor_rows.h"

#include <utility>
#include <iterator>
#include <future>
#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>

#include "TextEditor.h"

#include "lang.h"

namespace fs = std::filesystem;

namespace vxe {

namespace {

const char* MATERIAL_KEYS[] = {"color", "texture", "normal_map", "height_map", "surface_map", "relief", "uv_scale", "uv_size", "roughness", "metal", "emissive", "coat", "light_through", "velvet", "glass", "bend", "flakes", "pattern", "pattern_color", "pattern_scale", "lit"};
const char* SHAPES[] = {"cube", "sphere", "plane", "cylinder", "cone", "pyramid", "disc", "torus", "capsule", "water", "decal"};
const char* SHAPE_NAMES[] = {"Cube", "Sphere", "Plane", "Cylinder", "Cone", "Pyramid", "Disc", "Torus", "Capsule", "Water", "Decal"};
const char* BODIES[] = {"none", "static", "dynamic", "kinematic", "character"};
const char* BODY_NAMES[] = {"None", "Static (wall, floor)", "Dynamic", "Kinematic (script-controlled)", "Character"};
const char* COLLIDERS[] = {"", "box", "sphere", "capsule", "hull", "mesh", "none"};
const char* COLLIDER_NAMES[] = {"Automatic", "Box", "Sphere", "Capsule", "Convex hull", "Triangle mesh", "No collision"};
const char* PATTERNS[] = {"", "Checker", "Grid", "Noise", "Stripes", "Bricks", "Wood", "Tiles", "Stone", "Concrete", "Metal"};
const char* PATTERN_NAMES[] = {"(none)", "Checker", "Grid", "Noise", "Stripes", "Bricks", "Wood", "Tiles", "Stone", "Concrete", "Metal plates"};
const char* TONES[] = {"agx", "aces"};
const char* SMOOTHERS[] = {"taa", "tsr", "msaa", "smaa", "fxaa", "ssaa", "off"};
const char* SMOOTHER_NAMES[] = {"TAA (several pictures)", "TSR (several pictures, finer than the screen)", "MSAA (several points for shapes)", "SMAA (sharp)", "FXAA (fast)", "SSAA (several points per pixel)", "Off"};
const char* TONE_NAMES[] = {"AgX (natural)", "ACES (film)"};
const char* LIGHTS[] = {"point", "spot"};
const char* LIGHT_NAMES[] = {"Point", "Spot"};

}  // namespace

// ====================================================================== asset field (thumbnail + choice + dropping)

bool Editor::assetField(const char* name, Json& obj, const char* key, const char* kind) {
    std::string cur = obj[key].str();
    bool ch = false;
    label(name);
    ImGui::PushID(key);
    float h = ImGui::GetFrameHeight();
    if (!cur.empty() && std::string(kind) == "image") {
        AssetItem a{cur, "image", "", false};
        Thumb& t = thumb(a);
        if (t.tex) { ImGui::Image((ImTextureID)(intptr_t)t.tex, ImVec2(h, h)); ImGui::SameLine(0, 4); }
    }
    std::string shown = cur.empty() ? T("(none)") : cur;
    if (ImGui::Button((shown + "##b").c_str(), ImVec2(ImGui::GetContentRegionAvail().x - (cur.empty() ? 0 : h + 4), 0))) ImGui::OpenPopup("wybor");
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("VX_ASSET")) {
            std::string s((const char*)pl->Data, pl->DataSize);
            size_t bar = s.find('|');
            if (s.substr(0, bar) == kind) { obj.set(key, s.substr(bar + 1)); ch = true; }
        }
        ImGui::EndDragDropTarget();
    }
    if (!cur.empty()) {
        ImGui::SameLine(0, 4);
        if (ImGui::Button("×", ImVec2(h, 0))) { obj.remove(key); ch = true; }
    }
    if (ImGui::BeginPopup("wybor")) {
        scanAssets();
        if (ImGui::Selectable("(none)")) { obj.remove(key); ch = true; }
        if (std::string(kind) == "image" && ImGui::BeginMenu("Built-in")) {
            for (const std::string& n : surfaceNames()) {
                AssetItem a{n, "image", "", false};
                if (Thumb& t = thumb(a); t.tex) { ImGui::Image((ImTextureID)(intptr_t)t.tex, ImVec2(22, 22)); ImGui::SameLine(0, 6); }
                if (ImGui::Selectable(n.c_str(), n == cur)) { obj.set(key, n); ch = true; ImGui::CloseCurrentPopup(); }
            }
            ImGui::EndMenu();
        }
        for (auto& a : assetList) {
            if (a.kind != kind) continue;
            if (ImGui::Selectable(a.name.c_str(), a.name == cur)) { obj.set(key, a.name); ch = true; }
        }
        ImGui::Separator();
        if (ImGui::Selectable("Import from disk…")) {
            std::string p = openFileDialog(IMPORT_FILES, false);
            if (!p.empty()) { importFile(p, path.empty()); scanAssets(); for (auto& a : assetList) if (a.name.find(fs::path(p).filename().string()) != std::string::npos) { obj.set(key, a.name); ch = true; } }
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return ch;
}

void Editor::renameMaterial(const std::string& from, const std::string& to) {
    Json all = Json::object();
    for (auto& [n, m] : proj["materials"].fields()) all.set(n == from ? to : n, m);
    proj.set("materials", all);
    for (auto& [sn, sc] : proj.ref("scenes").fields()) { (void)sn; for (Json& e : sc.ref("entities").items()) if (e["material"].str() == from) e.set("material", to); }
    for (auto& [pn, pf] : proj.ref("prefabs").fields()) { (void)pn; for (Json& e : pf.ref("entities").items()) if (e["material"].str() == from) e.set("material", to); }
    rebuild();
    snapshot();
}

// ====================================================================== Inspector

void Editor::inspector() {
    if (!panel("Inspector")) { ImGui::End(); return; }
    labelWidth = std::clamp(ImGui::GetContentRegionAvail().x * 0.46f, 92.0f, 210.0f);        // a narrow panel keeps room for the values
    if (play) { inspectorPlay(); ImGui::End(); return; }
    Json* ep = selEntity();
    if (!ep) {
        ImGui::Spacing();
        ImGui::PushTextWrapPos(0);
        ImGui::TextDisabled("Select an object in the Hierarchy or in the scene.");
        ImGui::TextDisabled("Sky, sun and effect settings are in the World tab.");
        ImGui::PopTextWrapPos();
        ImGui::End();
        return;
    }
    Json& e = *ep;
    bool ch = false, rebuildNeeded = false;
    const Json asItWas = also.empty() ? Json() : e;
    if (!also.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, accentVec(1, 0.2f));
        ImGui::TextWrapped(T("%d objects selected. Changes apply to all of them."), (int)also.size() + 1);
        ImGui::PopStyleColor();
        if (ImGui::SmallButton("Arrange objects…")) showArrange = true;
        ImGui::SameLine();
        if (ImGui::SmallButton("Group")) { groupChosen(); ImGui::End(); return; }
        ImGui::Spacing();
    }
    // ---- header: visibility, name, tag, prefab
    bool vis = e["visible"].boolean(true);
    if (ImGui::Checkbox("##vis", &vis)) { e.set("visible", vis); ch = true; }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Visible");
    ImGui::SameLine();
    std::string name = e["name"].str();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputText("##name", &name)) { e.set("name", name); ch = true; }
    std::string tag = e["tag"].str();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Tag");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.45f);
    if (ImGui::InputText("##tag", &tag)) { e.set("tag", tag); ch = true; }
    ImGui::SameLine();
    ImGui::TextDisabled("id %d", (int)e["id"].num());
    std::string pf = e["prefab"].str();
    if (!pf.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.45f, 0.68f, 1, 1));
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Prefab: %s", pf.c_str());
        ImGui::PopStyleColor();
        ImGui::SameLine();
        if (ImGui::SmallButton("Apply changes to prefab")) {
            Json np = project::makePrefab(proj, selected, sceneName);
            proj.ref("prefabs").set(pf, np);
            snapshot();
            status(T("Prefab \"") + pf + T("\" updated"));
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Detach")) { e.remove("prefab"); ch = true; }
    }
    // ---- Transform
    static bool scaleLock = false;
    if (component("Transform", "move")) {
        ch |= vec3Row("Position", e, "pos", 0.05f, 0);
        ch |= vec3Row("Rotation", e, "rot", 0.5f, 0);
        ch |= vec3Row("Scale", e, "scale", 0.01f, 1, &scaleLock);
        int parent = (int)e["parent"].num(0);
        std::string pname = T("(none)");
        auto& list = sceneJson().ref("entities").items();
        for (auto& o : list) if ((int)o["id"].num() == parent) pname = o["name"].str();
        label("Parent");
        if (ImGui::BeginCombo("##rodzic", pname.c_str())) {
            if (ImGui::Selectable("(none)", parent == 0)) { e.remove("parent"); ch = rebuildNeeded = true; }
            for (auto& o : list) {
                int oid = (int)o["id"].num();
                if (oid == selected) continue;
                if (ImGui::Selectable((o["name"].str() + "##p" + std::to_string(oid)).c_str(), oid == parent)) { e.set("parent", oid); ch = rebuildNeeded = true; }
            }
            ImGui::EndCombo();
        }
        if (parent) {
            Json* pe = project::entity(proj, parent, sceneName);
            if (pe && !(*pe)["model"].str().empty()) {
                // attachment to a bone of the parent's model (e.g. a sword in the hand)
                std::string bone = e["parent_bone"].str();
                label("Parent bone");
                if (ImGui::BeginCombo("##kosc", bone.empty() ? T("(the whole object)") : bone.c_str())) {
                    if (ImGui::Selectable("(the whole object)", bone.empty())) { e.remove("parent_bone"); ch = rebuildNeeded = true; }
                    if (const ModelAsset* m = edit->model(edit->modelIndex((*pe)["model"].str())))
                        for (auto& n : m->nodes) if (ImGui::Selectable(n.name.c_str(), n.name == bone)) { e.set("parent_bone", n.name); ch = rebuildNeeded = true; }
                    ImGui::EndCombo();
                }
            }
        }
    }
    if (const std::string land = e["model"].str(); assets::ext(land) == "terrain") {
        if (ch) applySelected();
        inspectorTerrain(land);
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) || ImGui::IsKeyReleased(ImGuiKey_Enter)) snapshot();
        ImGui::End();
        return;
    }
    // ---- Smoke, fire, sparks
    const bool gives = !e["effect"].str().empty();
    if (gives) {
        bool rem = false;
        if (component("Effect", "effect", &rem)) {
            ch |= comboRow("Kind", e, "effect", EFFECTS, EFFECT_NAMES, 9, "smoke");
            ch |= floatRow("Amount", e, "effect_amount", 1, 0.01f, 0, 4);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("In films, 0 disables the effect. An explosion is triggered when the value rises above 0");
            ch |= floatRow("Size", e, "effect_size", 1, 0.01f, 0.05f, 30);
            ch |= floatRow("Speed", e, "effect_speed", 1, 0.01f, 0.1f, 8);
            ch |= floatRow("Start delay (s)", e, "effect_start", 0, 0.05f, 0, 3600);
            const std::string k = e["effect"].str();
            if (k != "sparks" && k != "embers") {
                bool own = !e["effect_color"].str().empty();
                label("Custom color");
                if (ImGui::Checkbox("##effown", &own)) { if (own) e.set("effect_color", "#b0b0b0"); else e.set("effect_color", ""); ch = true; }
                if (own) ch |= colorRow("Color", e, "effect_color", "#b0b0b0");
            }
        }
        if (rem) { for (const char* k : {"effect", "effect_amount", "effect_size", "effect_speed", "effect_start", "effect_color"}) e.remove(k); ch = rebuildNeeded = true; }
    }
    // ---- Undertow: a tank or a tap
    const bool wet = !e["liquid"].str().empty();
    if (wet) {
        bool rem = false;
        if (component("Liquid", "effect", &rem)) {
            ch |= comboRow("Kind", e, "liquid", LIQUIDS, LIQUID_NAMES, 8, "water");
            ch |= floatRow("Flow (litres/s)", e, "flow", 0, 0.1f, 0, 10000);
            ImGui::TextDisabled("%s", e["flow"].num(0) > 0 ? T("Pours out of the lower side while the game runs.") : T("The box is full of it when the game starts."));
        }
        if (rem) { e.remove("liquid"); e.remove("flow"); ch = rebuildNeeded = true; }
    }
    // ---- Look: shape or model
    bool isLight = !e["light"].str().empty();
    const bool isWater = e["model"].str().empty() && e["shape"].str() == "water";
    if (isWater) ch |= inspectorWater(e);
    if (component("Appearance", e["model"].str().empty() ? "cube" : "model")) {
        if (e["model"].str().empty()) {
            std::string sh = e["shape"].str("cube");
            int idx = 0;
            for (int i = 0; i < 11; i++) if (sh == SHAPES[i]) idx = i;
            label("Shape");
            if (ImGui::Combo("##ksztalt", &idx, SHAPE_NAMES, 11)) { e.set("shape", SHAPES[idx]); ch = rebuildNeeded = true; }
        }
        if (assetField("3D model", e, "model", "model")) { ch = rebuildNeeded = true; if (e["color"].str() == "#e0e0e0") e.set("color", "#ffffff"); }
        if (!e["model"].str().empty()) {
            const ModelAsset* m = edit->model(edit->modelIndex(e["model"].str()));
            if (m && !m->clips.empty()) {
                std::string an = e["animation"].str();
                label("Initial animation");
                if (ImGui::BeginCombo("##anim", an.empty() ? T("(none)") : an.c_str())) {
                    if (ImGui::Selectable("(none)", an.empty())) { e.remove("animation"); ch = true; }
                    for (auto& c : m->clips) if (ImGui::Selectable(c.name.c_str(), c.name == an)) { e.set("animation", c.name); ch = true; }
                    ImGui::EndCombo();
                }
                if (proj["animators"].size()) {
                    const std::string has = e["animator"].str();
                    label("Animator");
                    if (ImGui::BeginCombo("##animator", has.empty() ? T("(none)") : has.c_str())) {
                        if (ImGui::Selectable("(none)", has.empty())) { e.remove("animator"); ch = true; }
                        for (auto& [n, a] : proj["animators"].fields()) if (ImGui::Selectable((n + "##a").c_str(), n == has)) { e.set("animator", n); ch = true; }
                        ImGui::EndCombo();
                    }
                }
            }
            if (m) ImGui::TextDisabled("%zu nodes · %zu animations · %zu skeletons", m->nodes.size(), m->clips.size(), m->skins.size());
        }
        bool sh = e["shadow"].boolean(true);
        label("Cast shadows");
        if (ImGui::Checkbox("##cien", &sh)) { e.set("shadow", sh); ch = true; }
        ch |= boolRow("Planar reflections", e, "flat_mirror", false);
        ch |= boolRow("Receives weathering", e, "weathered", true);
        if (e["shadow_catcher"].boolean(false) || !sceneJson()["environment"]["sky_picture"].str().empty()) {
            ch |= boolRow("Shadow catcher", e, "shadow_catcher", false);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("The object displays the panorama behind it and receives shadows from the scene");
        }
    }
    // ---- Material
    if ((!isLight || vis) && !isWater) if (component("Material", "sphere")) {
        std::string shared = e["material"].str();
        label("Shared material");
        if (ImGui::BeginCombo("##material", shared.empty() ? T("(only this object)") : shared.c_str())) {
            if (ImGui::Selectable("(only this object)", shared.empty()) && !shared.empty()) {
                for (auto& [k, v] : proj["materials"][shared].fields()) e.set(k, v);         // it keeps its look
                e.remove("material");
                ch = true;
            }
            for (auto& [n, m] : proj["materials"].fields()) {
                (void)m;
                AssetItem a{n, "material", "", false};
                if (Thumb& t = thumb(a); t.tex) { ImGui::Image((ImTextureID)(intptr_t)t.tex, ImVec2(22, 22)); ImGui::SameLine(0, 6); }
                if (ImGui::Selectable(n.c_str(), n == shared)) { e.set("material", n); ch = true; }
            }
            ImGui::Separator();
            if (ImGui::Selectable("Create shared material…")) {
                std::string n;
                for (int i = 1; i < 1000; i++) { n = "Material " + std::to_string(i); if (!proj["materials"].has(n)) break; }
                Json m = Json::object();
                const Json& from = shared.empty() ? e : proj["materials"][shared];
                for (const char* k : MATERIAL_KEYS) if (from.has(k)) m.set(k, from[k]);
                if (!proj["materials"].isObj()) proj.set("materials", Json::object());
                proj.ref("materials").set(n, m);
                e.set("material", n);
                ch = true;
            }
            ImGui::EndCombo();
        }
        shared = e["material"].str();
        Json& own = e;
        Json& e = !shared.empty() && proj["materials"].has(shared) ? proj.ref("materials").ref(shared) : own;       // the rows below change the shared one
        const bool before = ch;
        ch = false;
        if (&e != &own) {
            label("Name");
            static std::string renaming, buf;
            if (renaming != shared) { renaming = shared; buf = shared; }
            if (ImGui::InputText("##mname", &buf, ImGuiInputTextFlags_EnterReturnsTrue) && !buf.empty() && buf != shared && !proj["materials"].has(buf)) { renameMaterial(shared, buf); renaming = buf; ImGui::End(); return; }
        }
        ch |= colorRow("Color", e, "color", "#e0e0e0", true);
        ch |= assetField("Texture", e, "texture", "image");
        ch |= assetField("Normal map", e, "normal_map", "image");
        ch |= assetField("Height map", e, "height_map", "image");
        if (!e["height_map"].str().empty() || std::find(surfaceNames().begin(), surfaceNames().end(), e["normal_map"].str(e["texture"].str())) != surfaceNames().end()) ch |= floatRow("Parallax depth", e, "relief", 0.5f, 0.01f, 0, 1);
        if (!e["texture"].str().empty() || !e["normal_map"].str().empty()) {
            ch |= floatRow("Texture size (m)", e, "uv_size", 0, 0.05f, 0, 1000);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("How many metres one repeat covers, whatever the size of the object. 0: UV tiling is used instead.");
            if (e["uv_size"].num(0) <= 0) ch |= floatRow("UV tiling", e, "uv_scale", 1, 0.05f, 0.01f, 200);
        }
        ch |= assetField("Surface map", e, "surface_map", "image");
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("Ambient occlusion in red, roughness in green, metallic in blue (ORM, ARM). The values below multiply it.");
        const bool mapped = !e["surface_map"].str().empty();
        ch |= floatRow("Roughness", e, "roughness", mapped ? 1 : 0.6f, 0.01f, 0.02f, 1);
        ch |= floatRow("Metallic", e, "metal", mapped ? 1.0f : 0, 0.01f, 0, 1);
        ch |= floatRow("Emission", e, "emissive", 0, 0.01f, 0, 5);
        const bool model = !e["model"].str().empty();
        const auto more = [&](const char* name, const char* key, const char* tip) {
            if (model && !e.has(key)) { label(name); if (ImGui::Button((std::string(T("From model")) + "##" + key).c_str(), ImVec2(-1, 0))) { e.set(key, 0.0); ch = true; } }
            else ch |= floatRow(name, e, key, 0, 0.01f, 0, 1);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("%s", tip);
        };
        more("Clearcoat", "coat", T("Transparent coating, e.g. car paint, lacquered wood, glazed ceramic"));
        more("Translucency", "light_through", T("Light transmitted through thin or soft materials, e.g. leaves, skin, wax, paper, thin fabric"));
        more("Sheen", "velvet", T("Reflection of fine fibres at grazing angles, e.g. fabric, moss, dust"));
        more("Glass", "glass", T("Light transmission through the object, e.g. glass, crystal, ice. Physically correct refraction requires ray tracing"));
        if (e["glass"].num(0) > 0) {
            ch |= floatRow("Index of refraction", e, "bend", 1.5f, 0.005f, 1, 2.6f);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("1 thin pane, 1.31 ice, 1.33 water, 1.5 glass, 2.4 diamond");
        }
        more("Metallic flakes", "flakes", T("Reflective particles as in metallic car paint. Recommended in combination with clearcoat"));
        ch |= comboRow("Pattern", e, "pattern", PATTERNS, PATTERN_NAMES, 11, "");
        if (!e["pattern"].str().empty()) {
            ch |= colorRow("Pattern color", e, "pattern_color", "#00000040", true);
            ch |= floatRow("Pattern scale", e, "pattern_scale", 1, 0.01f, 0.05f, 20);
        }
        ch |= boolRow("Affected by lighting", e, "lit", true);
        if (&e != &own && ch) { if (auto t = thumbs.find("material:" + shared); t != thumbs.end()) { if (t->second.tex) old.push_back(t->second.tex); thumbs.erase(t); } edit->setMaterial(shared, e); dirty = true; }
        ch |= before;
    }
    // ---- Light
    if (isLight) {
        bool rem = false;
        if (component("Light", "light", &rem)) {
            ch |= comboRow("Kind", e, "light", LIGHTS, LIGHT_NAMES, 2, "point");
            ch |= colorRow("Light color", e, "light_color", "#fff1d6");
            ch |= floatRow("Intensity", e, "intensity", 1, 0.02f, 0, 20);
            ch |= floatRow("Range", e, "range", 10, 0.1f, 0.1f, 200);
            if (e["light"].str() == "spot") ch |= floatRow("Cone angle", e, "spot_angle", 35, 0.5f, 1, 170, "%.0f°");
        }
        if (rem) { e.remove("light"); e.remove("light_color"); e.remove("intensity"); e.remove("range"); e.remove("spot_angle"); ch = rebuildNeeded = true; }
    }
    // ---- Physics
    bool hasPhys = e["body"].str("none") != "none" || e["trigger"].boolean(false);
    if (hasPhys) {
        bool rem = false;
        if (component("Physics", "magnet", &rem)) {
            ch |= comboRow("Body", e, "body", BODIES, BODY_NAMES, 5, "none");
            ch |= comboRow("Collider", e, "collider", COLLIDERS, COLLIDER_NAMES, 7, "");
            ch |= boolRow("Trigger", e, "trigger", false);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Generates on_trigger_enter and on_trigger_exit events without physical collisions");
            if (e["body"].str() == "dynamic") {
                ch |= floatRow("Mass", e, "mass", 1, 0.05f, 0.01f, 1000);
                ch |= floatRow("Gravity scale", e, "gravity", 1, 0.01f, -5, 5);
                ch |= floatRow("Restitution", e, "bounce", 0, 0.01f, 0, 1);
                ch |= floatRow("Friction", e, "friction", 0.6f, 0.01f, 0, 2);
                ch |= floatRow("Linear damping", e, "damping", 0, 0.01f, 0, 20);
                ch |= floatRow("Angular damping", e, "spin_damping", 0.05f, 0.01f, 0, 20);
                ch |= boolRow("Lock upright", e, "upright", e["collider"].str() == "capsule" || e["shape"].str() == "capsule");
                ch |= boolRow("Continuous collision detection", e, "fast", false);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Checks the entire path between two physics steps, which prevents fast objects from passing through thin walls");
            }
            if (e["body"].str() == "character") ch |= floatRow("Gravity scale", e, "gravity", 1, 0.01f, -5, 5);
        }
        if (rem) { e.set("body", "none"); e.remove("trigger"); e.remove("collider"); ch = true; }
    }
    // ---- Sound
    if (!e["sound"].str().empty()) {
        bool rem = false;
        if (component("Sound", "sound", &rem)) {
            ch |= assetField("File", e, "sound", "sound");
            ch |= floatRow("Volume", e, "sound_volume", 1, 0.01f, 0, 2);
            ch |= floatRow("Audible range", e, "sound_range", 25, 0.2f, 1, 300);
            ch |= boolRow("Loop", e, "sound_loop", true);
        }
        if (rem) { e.remove("sound"); e.remove("sound_volume"); e.remove("sound_range"); e.remove("sound_loop"); ch = true; }
    }
    // ---- Behaviour (script) and public fields
    if (!e["script"].str().empty() || e["props"].size()) {
        bool rem = false;
        if (component("Behaviour", "script", &rem)) {
            const auto classes = behaviourClasses();
            std::vector<std::string> mine = behavioursOf(e);
            bool other = false;
            for (size_t i = 0; i <= mine.size() && !other; i++) {                // the last row adds one
                ImGui::PushID((int)i);
                const std::string cls = i < mine.size() ? mine[i] : "";
                if (!i) label("Class"); else if (i < mine.size()) label(" "); else label("Add behaviour");
                const float bw = ImGui::GetFrameHeight();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - (cls.empty() ? 0 : 2 * (bw + 4)));
                if (ImGui::BeginCombo("##klasa", cls.empty() ? T("(none)") : cls.c_str())) {
                    for (auto& c : classes) if (std::find(mine.begin(), mine.end(), c) == mine.end() || c == cls) if (ImGui::Selectable(c.c_str(), c == cls)) { if (cls.empty()) mine.push_back(c); else mine[i] = c; other = true; }
                    ImGui::EndCombo();
                }
                if (!cls.empty()) {
                    ImGui::SameLine(0, 4);
                    if (ImGui::Button(">", ImVec2(bw, 0))) for (auto& [f, c] : proj["scripts"].fields()) if (c.str().find("class " + cls) != std::string::npos) { openScript(f); openPanel("Scripts"); }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open the script");
                    ImGui::SameLine(0, 4);
                    if (ImGui::Button("×", ImVec2(bw, 0))) { mine.erase(mine.begin() + (long)i); other = true; }
                    if (!other && std::find(classes.begin(), classes.end(), cls) == classes.end()) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "Class %s was not found in the scripts", cls.c_str());
                }
                ImGui::PopID();
            }
            if (other) { e.remove("script"); for (const std::string& c : mine) addBehaviour(e, c); ch = true; }
            ImGui::SeparatorText("Custom fields (in scripts: self.entity.name)");
            static Json emptyProps = Json::object();
            Json& props = e["props"].isObj() ? e.ref("props") : emptyProps;
            std::string toRemove;
            for (auto& [k, v] : props.fields()) {
                ImGui::PushID(k.c_str());
                labelOf(k);
                float bw = ImGui::GetFrameHeight();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw - 4);
                if (v.isNum()) { float x = (float)v.num(); if (ImGui::DragFloat("##v", &x, 0.05f)) { v = Json((double)x); ch = true; } }
                else if (v.isBool()) { bool b = v.boolean(); if (ImGui::Checkbox("##v", &b)) { v = Json(b); ch = true; } }
                else { std::string s = v.str(); if (ImGui::InputText("##v", &s)) { v = Json(s); ch = true; } }
                ImGui::SameLine(0, 4);
                if (ImGui::Button("×", ImVec2(bw, 0))) toRemove = k;
                ImGui::PopID();
            }
            if (!toRemove.empty()) { props.remove(toRemove); ch = true; }
            static std::string newKey;
            static int newType = 0;
            ImGui::SetNextItemWidth(120);
            ImGui::InputTextWithHint("##nk", "field name", &newKey);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90);
            const char* types[] = {"number", "text", "yes/no"};
            ImGui::Combo("##nt", &newType, types, 3);
            ImGui::SameLine();
            if (ImGui::Button("Add field") && !newKey.empty()) {
                if (!e["props"].isObj()) e.set("props", Json::object());
                e.ref("props").set(newKey, newType == 0 ? Json(0.0) : newType == 1 ? Json("") : Json(false));
                newKey.clear();
                ch = true;
            }
        }
        if (rem) { e.remove("script"); e.remove("props"); ch = true; }
    }
    // ---- Add component
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    float bw = std::min(260.0f, ImGui::GetContentRegionAvail().x);
    ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - bw) * 0.5f + ImGui::GetCursorPosX());
    if (ImGui::Button("Add component", ImVec2(bw, 28))) ImGui::OpenPopup("komponent");
    if (ImGui::BeginPopup("komponent")) {
        if (ImGui::MenuItem("Physics (dynamic body)", nullptr, false, !hasPhys)) { e.set("body", "dynamic"); ch = true; }
        if (ImGui::MenuItem("Physics (static – wall, floor)", nullptr, false, !hasPhys)) { e.set("body", "static"); ch = true; }
        if (ImGui::MenuItem("Character controller", nullptr, false, !hasPhys)) { e.set("body", "character"); ch = true; }
        if (ImGui::MenuItem("Trigger (event zone)", nullptr, false, !hasPhys)) { e.set("trigger", true); ch = true; }
        if (ImGui::MenuItem("Point light", nullptr, false, !isLight)) { e.set("light", "point"); e.set("light_color", "#fff1d6"); e.set("intensity", 2.0); e.set("range", 10.0); ch = rebuildNeeded = true; }
        if (ImGui::MenuItem("Spot light", nullptr, false, !isLight)) { e.set("light", "spot"); e.set("light_color", "#ffffff"); e.set("intensity", 3.0); e.set("range", 15.0); e.set("spot_angle", 40.0); ch = rebuildNeeded = true; }
        if (ImGui::BeginMenu("Liquid", !wet)) {
            for (int i = 0; i < 8; i++) if (ImGui::MenuItem(L(LIQUID_NAMES[i]))) { e.set("liquid", LIQUIDS[i]); ch = rebuildNeeded = true; }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Effect", !gives)) {
            for (int i = 0; i < 9; i++) if (ImGui::MenuItem(L(EFFECT_NAMES[i]))) { e.set("effect", EFFECTS[i]); ch = rebuildNeeded = true; }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Sound", nullptr, false, e["sound"].str().empty())) {
            scanAssets();
            for (auto& a : assetList) if (a.kind == "sound") { e.set("sound", a.name); break; }
            if (e["sound"].str().empty()) status(T("Import an audio file first (.wav .mp3 .ogg) by dragging it onto the window"));
            ch = true;
        }
        if (ImGui::BeginMenu("Behaviour (script)")) {
            for (auto& c : behaviourClasses()) if (ImGui::MenuItem(c.c_str())) { addBehaviour(e, c); ch = true; }
            ImGui::Separator();
            if (ImGui::MenuItem("New behaviour script…")) {
                std::string base = e["name"].str("Object"), cls;
                for (char c : base) if (std::isalnum((unsigned char)c)) cls += c;
                if (cls.empty() || std::isdigit((unsigned char)cls[0])) cls = "Behaviour" + cls;
                cls[0] = (char)std::toupper((unsigned char)cls[0]);
                std::string file = cls;
                for (auto& c : file) c = (char)std::tolower((unsigned char)c);
                file += ".vx";
                if (!proj["scripts"].has(file))
                    proj.ref("scripts").set(file, "class " + cls + "(Behaviour):\n    def start(self):\n        self.speed = 5\n\n    def update(self, dt):\n"
                                                  "        e = self.entity\n        if key(\"left\"):\n            e.x -= self.speed * dt\n        if key(\"right\"):\n            e.x += self.speed * dt\n\n"
                                                  "    def on_collision(self, other):\n        pass\n");
                addBehaviour(e, cls);
                ch = true;
                openScript(file);
                openPanel("Scripts");
            }
            ImGui::EndMenu();
        }
        if (proj["plugins"].size() && ImGui::BeginMenu("From plugins")) { if (pluginMenu(&e)) ch = rebuildNeeded = true; ImGui::EndMenu(); }
        if (ImGui::MenuItem("More components (plugins)...")) showPlugins = true;
        if (ImGui::MenuItem("Bot (guard)", nullptr, false, e["script"].str().empty())) { addBot(e); ch = rebuildNeeded = true; }
        if (ImGui::MenuItem("Custom field")) { e.ref("props"); if (!e["props"].isObj()) e.set("props", Json::object()); e.ref("props").set("value", 0.0); ch = true; }
        ImGui::EndPopup();
    }
    if (ch) {
        if (!also.empty()) sameForOthers(asItWas, e);
        if (rebuildNeeded) rebuild(); else applySelected();
        dirty = true;
        setTitle();
    }
    keepWhenIdle(ch);
    ImGui::End();
}

void Editor::inspectorPlay() {
    // Play mode: watching and changing the live state of an object (after Stop everything returns – as in Unity)
    ImGui::TextColored(ImVec4(1, 0.68f, 0.42f, 1), "The game is running – changes will be discarded when it stops");
    if (!selected) { ImGui::TextDisabled("Select an object in the Hierarchy."); return; }
    Json j = play->entityJson(selected);
    if (j.size() == 0) { ImGui::TextDisabled("The object no longer exists."); return; }
    ImGui::Text("%s", j["name"].str().empty() ? T("(no name)") : j["name"].str().c_str());
    bool ch = false;
    Json upd = Json::object();
    if (component("Transform", "move")) {
        if (vec3Row("Position", j, "pos", 0.05f, 0)) { upd.set("pos", j["pos"]); ch = true; }
        if (vec3Row("Rotation", j, "rot", 0.5f, 0)) { upd.set("rot", j["rot"]); ch = true; }
        if (vec3Row("Scale", j, "scale", 0.01f, 1)) { upd.set("scale", j["scale"]); ch = true; }
        Json vel = j["vel"];
        ImGui::TextDisabled("Velocity: %.2f  %.2f  %.2f   grounded: %s", vel[0].num(), vel[1].num(), vel[2].num(), j["on_ground"].boolean() ? T("yes") : T("no"));
    }
    if (j["_clips"].size()) ImGui::TextDisabled("Animation: %s", j["_anim"].str(T("(none)")).c_str());
    if (component("Fields of the object", "script")) {
        for (auto& [k, v] : j.fields()) {
            if (k == "pos" || k == "rot" || k == "scale" || k == "vel" || k == "id" || k[0] == '_' || k == "on_ground") continue;
            ImGui::PushID(k.c_str());
            labelOf(k);
            if (v.isNum()) { float x = (float)v.num(); if (ImGui::DragFloat("##v", &x, 0.05f)) { upd.set("props", Json::object()); upd.ref("props").set(k, (double)x); ch = true; } }
            else if (v.isBool()) { bool b = v.boolean(); if (ImGui::Checkbox("##v", &b)) { upd.set("props", Json::object()); upd.ref("props").set(k, b); ch = true; } }
            else ImGui::TextUnformatted(v.str().c_str());
            ImGui::PopID();
        }
    }
    if (ch) play->applyEntityJson(selected, upd);
}

// ====================================================================== World

void Editor::worldSettings() {
    if (!panel("World")) { ImGui::End(); return; }
    labelWidth = std::clamp(ImGui::GetContentRegionAvail().x * 0.46f, 92.0f, 210.0f);        // a narrow panel keeps room for the values
    Json& env = sceneJson().ref("environment");
    bool ch = false;
    if (component("Sky and sun", "light")) {
        // a photograph of all around: it is the sky, the light and what mirrors in things
        const std::string photo = env["sky_picture"].str();
        label("Panorama (HDRI)");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##skypic", photo.empty() ? T("None") : photo.c_str())) {
            scanAssets();
            if (ImGui::Selectable("None", photo.empty())) { env.remove("sky_picture"); ch = true; }
            bool any = false;
            for (const AssetItem& a : assetList) if (a.kind == "sky") { any = true; if (ImGui::Selectable(a.name.c_str(), a.name == photo)) { env.set("sky_picture", a.name); ch = true; } }
            if (!any) ImGui::TextDisabled("Import a .hdr file first by dragging it onto the window");
            ImGui::EndCombo();
        }
        if (!photo.empty()) {
            ch |= floatRow("Panorama rotation", env, "sky_turn", 0, 0.5f, -180, 180, "%.0f°");
            ch |= floatRow("Brightness", env, "sky_power", 1, 0.01f, 0, 10);
            ch |= boolRow("Match sun to panorama", env, "sky_sun", true);
            ch |= floatRow("Capture height (m)", env, "sky_ground", 0, 0.02f, 0, 100);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("Typical value: 1.6 m. The ground of the panorama is projected onto the scene floor. 0 disables the projection");
            if (env["sky_ground"].num(0) > 0) {
                ch |= floatRow("Ground projection radius (m)", env, "sky_ground_size", 40, 0.5f, 5, 1000);
                if (!play && ImGui::Button("Add shadow catcher", ImVec2(-1, 0))) {
                    Json e = project::newEntity(proj, "plane");
                    e.set("name", "Shadows " + std::to_string((int)e["id"].num()));
                    const double size = env["sky_ground_size"].num(40);
                    Json scale = Json::array(); scale.push(size); scale.push(1.0); scale.push(size);
                    e.set("scale", scale); e.set("shadow_catcher", true);
                    addEntity(e, false);
                }
            }
        }
        if (photo.empty()) {
        ch |= boolRow("Physical sky", env, "real_sky", false);
        if (env["real_sky"].boolean(false)) ch |= floatRow("Aerosol density", env, "dust", 1, 0.02f, 0, 20);
        else {
            ch |= colorRow("Sky – top", env, "sky_top", "#4a90d9");
            ch |= colorRow("Sky – horizon", env, "sky_bottom", "#cfe6f5");
        }
        }
        ch |= vec3Row("Sun direction", env, "sun", 0.01f, -0.5f);
        ch |= colorRow("Sun color", env, "sun_color", "#fff4e0");
        ch |= floatRow("Sun intensity", env, "sun_power", 1, 0.01f, 0, 4);
        ch |= boolRow("Sun disc", env, "sun_disc", true);
        ch |= colorRow("Ambient light", env, "ambient", "#8fa6c4");
    }
    if (component("Shadows and fog", "scene")) {
        ch |= boolRow("Shadows", env, "shadows", true);
        ch |= floatRow("Shadow range", env, "shadow_size", 25, 0.2f, 5, 200);
        bool foggy = !env.has("fog") || env["fog"].isArr();
        label("Fog");
        if (ImGui::Checkbox("##fogon", &foggy)) { if (foggy) env.remove("fog"); else env.set("fog", Json()); ch = true; }
        if (foggy) {
        Json fog = env["fog"];
        if (!fog.isArr() || fog.size() != 3) { fog = Json::array(); fog.push(env["sky_bottom"].str("#cfe6f5")); fog.push(40.0); fog.push(150.0); }
        float c[4];
        parseHex(fog[(size_t)0].str("#cfe6f5"), c);
        label("Fog color");
        if (ImGui::ColorEdit3("##mgla", c)) { fog.at(0) = Json(toHex(c, false)); env.set("fog", fog); ch = true; }
        float fr[2] = {(float)fog[(size_t)1].num(40), (float)fog[(size_t)2].num(150)};
        label("Fog range");
        if (ImGui::DragFloat2("##mglaod", fr, 0.5f, 0, 2000)) { fog.at(1) = Json((double)fr[0]); fog.at(2) = Json((double)fr[1]); env.set("fog", fog); ch = true; }
        }
    }
    if (component("Atmosphere", "scene")) {
        ch |= floatRow("Haze", env, "haze", 0, 0.0005f, 0, 0.5f, "%.4f");
        if (env["haze"].num(0) > 0) {
            ch |= floatRow("Height falloff", env, "haze_falloff", 0.15f, 0.005f, 0, 3);
            ch |= floatRow("Ground level", env, "haze_level", 0, 0.1f, -1000, 1000);
        }
        ch |= floatRow("Rain", env, "rain", 0, 0.01f, 0, 1);
        ch |= floatRow("Surface wetness", env, "wet", 0, 0.01f, 0, 1);
        {
            static const char* const kinds[] = {"", "snow", "dust", "sand", "moss", "ash", "frost"};
            static const char* const names[] = {"None", "Snow", "Dust", "Sand", "Moss", "Ash", "Frost"};
            const std::string now = env["weathering"].str();
            int at = 0;
            for (int i = 1; i < 7; i++) if (now == kinds[i]) at = i;
            label("Weathering");
            if (ImGui::BeginCombo("##weathering", T(names[at]))) {
                for (int i = 0; i < 7; i++) if (ImGui::Selectable(T(names[i]), i == at)) { env.set("weathering", kinds[i]); ch = true; }
                ImGui::EndCombo();
            }
            if (at) {
                ch |= floatRow("Coverage", env, "weathering_amount", 0.6f, 0.01f, 0, 1);
                ch |= floatRow("Pattern scale", env, "weathering_scale", 1, 0.02f, 0.05f, 100);
            }
        }
        ch |= floatRow("Clouds", env, "clouds", 0, 0.01f, 0, 1);
        ch |= floatRow("Sky light intensity", env, "sky_light", 1, 0.01f, 0, 5);
        ch |= floatRow("Vexa signature", env, "signature", 0, 0.01f, 0, 2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("The characteristic light of Vexa: glow that keeps its color, rich color in bright light and cool shadows in warm light. 0 is a neutral image.");
    }
    if (component("Image", "image")) {
        ch |= floatRow("Exposure", env, "exposure", 1, 0.01f, 0.1f, 8);
        ch |= floatRow("Auto exposure", env, "auto_exposure", 0, 0.01f, 0, 1);
        ch |= floatRow("Local exposure", env, "local_light", 0.3f, 0.01f, 0, 1);
        ch |= floatRow("Surface variation", env, "surface_life", 0.5f, 0.01f, 0, 1);
        ch |= comboRow("Tone mapping", env, "tone", TONES, TONE_NAMES, 2, "agx");
        if (env["tone"].str("agx") == "agx") {
            ch |= floatRow("Contrast", env, "contrast", 1.3f, 0.01f, 0.5f, 2);
            ch |= floatRow("Saturation", env, "saturation", 1.25f, 0.01f, 0, 3);
        }
        ch |= floatRow("Bloom", env, "bloom", 0.25f, 0.01f, 0, 2);
        if (env["bloom"].num(0.25) > 0) ch |= floatRow("Bloom threshold", env, "bloom_threshold", 1.0f, 0.01f, 0, 4);
        ch |= floatRow("Ambient occlusion", env, "ssao", 0.6f, 0.01f, 0, 1);
        ch |= floatRow("Reflections", env, "reflections", 1, 0.01f, 0, 1);
        ch |= floatRow("Vignette", env, "vignette", 0, 0.01f, 0, 1);
        ch |= floatRow("Film grain", env, "grain", 0, 0.001f, 0, 0.2f, "%.3f");
        if (env["smoothing"].isBool()) env.set("smoothing", env["smoothing"].boolean() ? "taa" : "off");         // as older projects have it
        ch |= comboRow("Anti-aliasing", env, "smoothing", SMOOTHERS, SMOOTHER_NAMES, 7, "taa");
        if (const std::string by = env["smoothing"].str("taa"); by != "off") {
            // a slider that only stops at 2x, 4x, 8x and 16x; what stands there when nobody chose is the usual one
            const int usual = by == "taa" ? 3 : by == "msaa" || by == "ssaa" ? 1 : 2, kept = (int)env["smoothing_level"].num(0);
            int at = usual;
            for (int i = 0; i < 4; i++) if (kept == 2 << i) at = i;
            label("AA level");
            char shown[8];
            snprintf(shown, sizeof shown, "%dx", 2 << at);
            if (ImGui::SliderInt("##smoothing_level", &at, 0, 3, shown, ImGuiSliderFlags_NoInput)) { env.set("smoothing_level", (double)(2 << std::clamp(at, 0, 3))); ch = true; }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", by == "taa" ? T("How many frames make up the picture") : by == "tsr" ? T("How many points are gathered for each pixel") : by == "fxaa" || by == "smaa" ? T("How far along an edge is searched") : T("How many points each pixel has"));
        }
        if (const std::string by = env["smoothing"].str("taa"); by == "taa" || by == "tsr") ch |= floatRow("Sharpness", env, "sharpness", 0.6f, 0.01f, 0, 1);
        ch |= floatRow("Motion blur", env, "motion_blur", 0, 0.01f, 0, 1);
        ch |= floatRow("Aperture", env, "focus_blur", 0, 0.01f, 0, 1);
        if (env["focus_blur"].num(0) > 0) ch |= floatRow("Focus distance (m)", env, "focus", 5, 0.05f, 0.1f, 1000);
    }
    if (component("Afterglow", "light")) {
        // light that bounces; what stays at its usual value is not written down
        Json g = env["afterglow"].isObj() ? env["afterglow"] : Json::object();
        static const char* const names[] = {"auto", "off", "low", "medium", "high", "ultra"};
        static const char* const shown[] = {"Automatic (by quality)", "Off", "Low", "Medium", "High", "Ultra"};
        int at = 0;
        for (int i = 0; i < 6; i++) if (g["quality"].str("auto") == names[i]) at = i;
        bool other = false;
        label("Bounced light");
        if (ImGui::BeginCombo("##afterglow", T(shown[at]))) {
            for (int i = 0; i < 6; i++) if (ImGui::Selectable(L(shown[i]), i == at)) { if (i) g.set("quality", std::string(names[i])); else g.remove("quality"); other = true; }
            ImGui::EndCombo();
        }
        other |= floatRow("Light strength", g, "strength", 1, 0.01f, 0, 2);
        other |= floatRow("Distance", g, "distance", 1, 0.01f, 0.25f, 4);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("1: light is remembered 64 m around the camera. More reaches farther and is coarser, less is finer: for rooms 0.5.");
        other |= floatRow("Response speed", g, "speed", 0.5f, 0.01f, 0, 1);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("How quickly bounced light follows what changes. Lower is calmer.");
        if (other) { if (g.size()) env.set("afterglow", g); else env.remove("afterglow"); ch = true; }
    }
    if (component("Cinematic effects", "film")) {
        // everything of a camera and a film at once; each can be changed or taken away afterwards
        if (ImGui::Button("Apply cinematic preset")) {
            for (const auto& [k, x] : {std::pair{"look_power", 0.7}, {"halation", 0.3}, {"flare", 0.15}, {"streaks", 0.15}, {"fringe", 0.2}, {"grain", 0.02}, {"vignette", 0.2}, {"bloom", 0.3}}) env.set(k, x);
            env.set("look", "cinema");
            ch = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear effects")) { for (const char* k : {"look", "look_power", "halation", "flare", "streaks", "fringe", "grain", "vignette"}) env.remove(k); ch = true; }
        label("Color grading");
        const std::string now = env["look"].str();
        if (ImGui::BeginCombo("##look", now.empty() ? T("None") : now.c_str())) {
            if (ImGui::Selectable("None", now.empty())) { env.remove("look"); ch = true; }
            for (const std::string& n : lookNames()) if (ImGui::Selectable(n.c_str(), n == now)) { env.set("look", n); ch = true; }
            for (const AssetItem& a : assetList) if (a.kind == "look" && ImGui::Selectable(a.name.c_str(), a.name == now)) { env.set("look", a.name); ch = true; }
            ImGui::EndCombo();
        }
        if (!now.empty()) ch |= floatRow("Strength", env, "look_power", 1, 0.01f, 0, 1);
        else { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("Custom LUTs are supported: import a .cube file."); ImGui::PopTextWrapPos(); }
        ch |= floatRow("Halation", env, "halation", 0, 0.01f, 0, 1);
        ch |= floatRow("Lens flare", env, "flare", 0, 0.01f, 0, 1);
        ch |= floatRow("Anamorphic streaks", env, "streaks", 0, 0.01f, 0, 1);
        ch |= floatRow("Chromatic aberration", env, "fringe", 0, 0.01f, 0, 1);
    }
    if (component("Physics settings", "magnet")) ch |= floatRow("Gravity", env, "gravity", 20, 0.1f, 0, 100);
    if (component("Initial game camera", "scene")) {
        if (!env["camera"].isObj()) { Json cj = Json::object(); Json a = Json::array(); a.push(0.0); a.push(6.0); a.push(12.0); Json b = Json::array(); b.push(0.0); b.push(0.0); b.push(0.0); cj.set("pos", a); cj.set("target", b); cj.set("fov", 60.0); env.set("camera", cj); }
        Json& cam = env.ref("camera");
        ch |= vec3Row("Position", cam, "pos", 0.05f, 0);
        ch |= vec3Row("Target", cam, "target", 0.05f, 0);
        ch |= floatRow("Field of view", cam, "fov", 60, 0.2f, 20, 120, "%.0f°");
        if (ImGui::Button("Use editor view", ImVec2(-1, 0))) {
            V3 p = camEye, t = pivot();
            Json a = Json::array(); a.push(std::round(p.x * 100) / 100); a.push(std::round(p.y * 100) / 100); a.push(std::round(p.z * 100) / 100);
            Json b = Json::array(); b.push(std::round(t.x * 100) / 100); b.push(std::round(t.y * 100) / 100); b.push(std::round(t.z * 100) / 100);
            cam.set("pos", a); cam.set("target", b);
            ch = true;
        }
    }
    if (component("Project", "folder")) {
        std::string pname = proj["name"].str();
        label("Name");
        if (ImGui::InputText("##pname", &pname)) { proj.set("name", pname); dirty = true; setTitle(); }
        float sw = (float)proj["settings"]["screen_width"].num(360);
        label("2D width");
        if (ImGui::DragFloat("##sw", &sw, 1, 100, 4000, "%.0f")) { proj.ref("settings").set("screen_width", (double)sw); dirty = true; }
        label("Start scene");
        std::string ss = proj["settings"]["start_scene"].str("main");
        if (ImGui::BeginCombo("##ss", ss.c_str())) {
            for (auto& [n, sc] : proj["scenes"].fields()) if (ImGui::Selectable(n.c_str(), n == ss)) { proj.ref("settings").set("start_scene", n); snapshot(); }
            ImGui::EndCombo();
        }
    }
    if (ch && !play) { rebuild(); dirty = true; setTitle(); }
    keepWhenIdle(ch);
    ImGui::End();
}

// ====================================================================== assets

/** What lies in the folder of the project; a large folder takes a while. */
static std::vector<std::pair<std::string, std::string>> filesIn(const fs::path& root) {
    std::vector<std::pair<std::string, std::string>> out;
    std::error_code ec;
    int count = 0;
    for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator() && count < 3000; it.increment(ec)) {
        if (ec) break;
        const std::string leaf = utf8(it->path().filename());
        if (it.depth() > 5 || (!leaf.empty() && leaf[0] == '.') || (it->is_directory(ec) && project::isCountry(it->path()))) { it.disable_recursion_pending(); continue; }
        if (!it->is_regular_file(ec)) continue;
        count++;
        const std::string rel = utf8(it->path().lexically_relative(root).generic_u8string()), kind = project::assetKind(rel);
        if (kind == "model" || kind == "image" || kind == "sound" || kind == "source" || kind == "look" || kind == "sky") out.push_back({rel, kind});
    }
    return out;
}

void Editor::scanAssets() {
    const double now = ImGui::GetTime();
    const bool ready = scanning.valid() && scanning.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    if (!ready && now - assetScanAt < 2.0) return;
    const bool atOnce = assetScanAt < 0;                       // something was added: it is wanted now
    const fs::path root = path.empty() ? fs::path() : fs::path(path).parent_path();
    if (atOnce) { if (scanning.valid()) scanning.get(); filesFound = root.empty() ? std::vector<std::pair<std::string, std::string>>() : filesIn(root); assetScanAt = now; }
    else if (ready) { filesFound = scanning.get(); assetScanAt = now; }
    else { if (!scanning.valid() && !root.empty()) scanning = std::async(std::launch::async, filesIn, root); if (scanning.valid()) return; assetScanAt = now; }
    assetList.clear();
    std::set<std::string> seen;
    auto add = [&](const std::string& n, const std::string& kind, const std::string& folder, bool emb) {
        if (seen.count(kind + n)) return;
        seen.insert(kind + n);
        assetList.push_back({n, kind, folder, emb});
    };
    for (auto& [n, a] : proj["assets"].fields()) add(n, a["type"].str(project::assetKind(n)), assets::dirOf(n), a["data"].isStr());
    for (auto& [n, kind] : filesFound) add(n, kind, assets::dirOf(n), false);
    for (auto& [n, c] : proj["scripts"].fields()) add(n, "script", "#Scripts", false);
    for (auto& [n, p] : proj["prefabs"].fields()) add(n, "prefab", "#Prefabs", false);
    for (auto& [n, s] : proj["scenes"].fields()) add(n, "scene", "#Scenes", false);
    for (auto& [n, g] : proj["graphs"].fields()) add(n, "graph", "#Graphs", false);
    std::sort(assetList.begin(), assetList.end(), [](const AssetItem& a, const AssetItem& b) { return a.folder != b.folder ? a.folder < b.folder : a.name < b.name; });
}

Thumb& Editor::thumb(const AssetItem& a) {
    Thumb& t = thumbs[a.kind + ":" + a.name];
    static int frameNo = -1;                                    // those that are made here and now: one in a frame
    if (t.tried || loading) return t;
    if (a.kind == "model" || a.kind == "image") { if (a.embedded || path.empty() ? frameNo != ImGui::GetFrameCount() : !thumbRead.valid()) { t.tried = true; if (!readThumb(a.kind + ":" + a.name, a.name, a.kind)) { frameNo = ImGui::GetFrameCount(); makeThumb(a.name, a.kind, t); } } }
    else if ((a.kind == "prefab" || a.kind == "material") && frameNo != ImGui::GetFrameCount()) { frameNo = ImGui::GetFrameCount(); t.tried = true; makeThumb(a.name, a.kind, t); }
    return t;
}

static std::vector<uint8_t> smaller(const TextureData& td, int most, int& W, int& H) {
    W = td.w; H = td.h;
    while (W > most || H > most) { W = std::max(1, W / 2); H = std::max(1, H / 2); }
    std::vector<uint8_t> px((size_t)W * H * 4);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) std::memcpy(&px[((size_t)y * W + x) * 4], &td.rgba[((size_t)((int64_t)y * td.h / H) * td.w + (int64_t)x * td.w / W) * 4], 4);
    return px;
}

/** Begins to read what a small picture is made of; false: that does not go beside the program. */
bool Editor::readThumb(const std::string& key, const std::string& name, const std::string& kind) {
    const AssetReader rd = reader();
    const std::string id = rd.id(name);
    if (id.empty() || proj["assets"][name]["data"].isStr() || thumbRead.valid()) return false;
    uint64_t h = 1469598103934665603ull;
    for (const char c : id) h = (h ^ (uint8_t)c) * 1099511628211ull;
    char file[32];
    snprintf(file, sizeof file, "%016llx.png", (unsigned long long)h);
    const std::string keep = utf8(fs::u8path(path).parent_path() / ".vx" / "thumbs" / file);
    thumbRead = std::async(std::launch::async, [key, name, kind, rd, keep] {
        ThumbRead r;
        r.key = key; r.name = name;
        std::string err;
        TextureData td;
        try {
            if (std::ifstream in(fs::u8path(keep), std::ios::binary); in) {
                const std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                if (assets::decodeImage(b, td, err)) { r.px = td.rgba.all(); r.w = td.w; r.h = td.h; return r; }
            }
            r.keep = keep;
            if (kind == "image") { if (assets::readImage(name, rd, td, err)) r.px = smaller(td, 128, r.w, r.h); }
            else if (assets::ext(name) != "terrain") r.model = readModel(name, rd, err);
        } catch (const std::exception&) {}
        return r;
    });
    return true;
}

/** What was read becomes a picture. */
void Editor::thumbFrame() {
    if (!thumbRead.valid() || thumbRead.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    const ThumbRead r = thumbRead.get();
    const auto it = thumbs.find(r.key);
    if (it == thumbs.end()) return;
    Thumb& t = it->second;
    if (!r.px.empty()) { t.tex = dev.texture({r.w, r.h, gpu::Format::RGBA8, 1, 1, gpu::SAMPLED, false, "thumbnail"}, r.px.data()); t.w = r.w; t.h = r.h; if (!r.keep.empty()) { const auto px = r.px; const std::string to = r.keep; const int w = r.w, h = r.h; if (thumbWrite.valid()) thumbWrite.get(); thumbWrite = std::async(std::launch::async, [=] { std::error_code ec; fs::create_directories(fs::u8path(to).parent_path(), ec); writePng(to, w, h, px.data(), false); }); } return; }
    makeThumb(r.name, "model", t);                          // the model lies ready
    if (t.tex && !r.keep.empty() && r.model) thumbKeep.push_back({r.key, r.keep});
}

/** Between two pictures of the window: those of models are fetched from the card and written. */
void Editor::keepThumbs() {
    if (thumbKeep.empty() || (thumbWrite.valid() && thumbWrite.wait_for(std::chrono::seconds(0)) != std::future_status::ready)) return;
    const auto [key, to] = thumbKeep.back();
    thumbKeep.pop_back();
    const auto it = thumbs.find(key);
    std::vector<uint8_t> px;
    if (it == thumbs.end() || !it->second.tex || !dev.read(it->second.tex, px) || px.size() < (size_t)it->second.w * (size_t)it->second.h * 4) return;
    thumbWrite = std::async(std::launch::async, [to = to, px = std::move(px), w = it->second.w, h = it->second.h] { std::error_code ec; fs::create_directories(fs::u8path(to).parent_path(), ec); writePng(to, w, h, px.data(), false); });
}

void Editor::makeThumb(const std::string& name, const std::string& kind, Thumb& t) {
    if (kind == "image") {
        std::vector<uint8_t> b;
        bool ok = false;
        const Json& a = proj["assets"][name];
        if (a["data"].isStr()) { std::string raw = assets::base64Decode(a["data"].str()); b.assign(raw.begin(), raw.end()); ok = true; }
        else if (auto rd = reader()) ok = rd(name, b);
        TextureData td;
        std::string err;
        if (!makeSurface(name, false, td) && (!ok || !assets::decodeImage(b, td, err))) return;
        if (!ok) for (size_t i = 3; i < td.rgba.size(); i += 4) td.rgba.own()[i] = 255;             // the alpha of the engine's own is a height
        int W, H;
        const std::vector<uint8_t> px = smaller(td, 128, W, H);
        t.tex = dev.texture({W, H, gpu::Format::RGBA8, 1, 1, gpu::SAMPLED, false, "thumbnail"}, px.data());
        t.w = W; t.h = H;
        return;
    }
    // model / prefab: a small scene with the object and a camera fitted to its bounds
    Json tp = project::create("thumbnail");
    tp.set("assets", proj["assets"]);
    tp.set("prefabs", proj["prefabs"]);
    Json& env = tp.ref("scenes").ref("main").ref("environment");
    env.set("sky_top", "#3a3f48"); env.set("sky_bottom", "#5a606b"); env.set("ambient", "#9aa6b8"); env.set("sun_disc", false); env.set("real_sky", false); env.set("auto_exposure", 0); env.set("clouds", 0);
    Json fog = Json::array(); fog.push("#5a606b"); fog.push(400.0); fog.push(500.0); env.set("fog", fog);
    Json ents = Json::array();
    if (kind == "material") { tp.set("materials", proj["materials"]); Json e = Json::object(); e.set("id", 1); e.set("shape", "sphere"); e.set("material", name); ents.push(e); }
    else if (kind == "model") { Json e = Json::object(); e.set("id", 1); e.set("model", name); e.set("color", "#ffffff"); ents.push(e); }
    else for (auto& e : proj["prefabs"][name]["entities"].items()) ents.push(e);
    tp.ref("scenes").ref("main").set("entities", ents);
    Engine te;
    te.setAssetReader(reader());
    te.loadProject(tp, true);
    Input none;
    te.frame(0, 128, 128, none);
    V3 mn(1e9f, 1e9f, 1e9f), mx(-1e9f, -1e9f, -1e9f);
    for (auto& e : ents.items()) {
        int id = (int)e["id"].num();
        V3 a = te.entityBoundsMin(id), b = te.entityBoundsMax(id);
        mn = {std::min(mn.x, a.x), std::min(mn.y, a.y), std::min(mn.z, a.z)};
        mx = {std::max(mx.x, b.x), std::max(mx.y, b.y), std::max(mx.z, b.z)};
    }
    if (mn.x > mx.x) return;
    V3 c = (mn + mx) * 0.5f;
    float r = std::max(0.01f, (mx - mn).len() * 0.5f);
    float dist = r / std::tan(17.5f * 0.0174533f);
    te.setEditorCamera(c + V3(0.6f, 0.45f, 0.75f).norm() * dist, c, 35);
    te.setEditorOverlay(false);
    te.frame(0, 128, 128, none);
    FrameData fd = te.frameData();
    fd.shadowSize = r * 2;
    fd.shadowCenter = c;
    fd.sunDisc = false;
    fd.smooth = false;
    fd.vignette = 0;
    t.tex = dev.texture({128, 128, gpu::Format::RGBA8, 1, 1, gpu::SAMPLED | gpu::TARGET, false, "thumbnail"});
    ViewState view;
    SceneAssets own;
    // a picture of 128 points needs no textures of 4096, and it is made at once
    for (TextureData& x : te.textures()) if (x.w > 256 || x.h > 256) { TextureData s; s.name = x.name; s.srgb = x.srgb; s.nearest = x.nearest; s.rgba = smaller(x, 256, s.w, s.h); x = std::move(s); }
    const bool was = std::exchange(renderer.patient, true);
    renderer.draw(view, own, fd, te.meshes(), te.textures(), t.tex);
    renderer.patient = was;
    renderer.drop(view);
    renderer.drop(own);
    t.w = t.h = 128;
}

void Editor::importFile(const std::string& file, bool embed) {
    if (file.empty()) return;
    if (const std::string kind = project::assetKind(file); kind == "source" || kind == "unity") { bring(file, embed); return; }
    std::string err;
    std::string name = project::importAsset(proj, path, file, embed, err);
    if (name.empty()) { status(T("Import: ") + err); return; }
    snapshot();
    assetScanAt = -10;
    thumbs.erase("model:" + name);
    thumbs.erase("image:" + name);
    rebuild();
    status(T("Imported ") + name + (embed ? T(" (embedded in the project)") : "") + T(". Drag it from the Project panel into the scene"));
}

/** Tiles on a phone: as many as fit beside each other, and together as wide as the room. */
float tileFor(float room) { const float n = std::max(3.0f, std::floor((room + 12) / 98)); return std::floor((room + 12) / n) - 12; }

void Editor::projectPanel() {
    if (!panel("Project")) { ImGui::End(); return; }
    scanAssets();
    // bar: import, search, tile size
    const bool narrow = shell.phone && ImGui::GetContentRegionAvail().x < 560;       // a phone upright: two lines, the folders in a list that opens
    if (narrow) ImGui::PushFont(nullptr, 14);
    if (ImGui::Button("Import…")) {
        std::string p = shell.phone ? "" : openFileDialog(IMPORT_FILES, false);
        if (shell.phone && shell.pick) shell.pick();
        else if (!p.empty()) dropFiles({p}); else showImport = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Files can also be dragged from Explorer onto the editor window");
    ImGui::SameLine();
    if (ImGui::Button("+ Script")) ImGui::OpenPopup("nowy_skrypt");
    ImGui::SameLine();
    auto newGraph = [&](const char* base, Json g) {
        std::string n;
        for (int i = 1; proj["graphs"].has(n = base + std::to_string(i)); i++) {}
        proj.ref("graphs").set(n, std::move(g));
        graphFile = n;
        snapshot();
        assetScanAt = -10;
        openPanel("Graphs");
    };
    if (ImGui::Button("+ Blueprint")) newGraph("blueprint", visual::newBlueprint());
    ImGui::SameLine();
    if (ImGui::Button("+ Blocks")) newGraph("blocks", visual::newBlocks());
    if (narrow) ImGui::PopFont(); else ImGui::SameLine();
    ImGui::SetNextItemWidth(narrow ? ImGui::GetContentRegionAvail().x * 0.5f : shell.phone ? -1.0f : std::max(80.0f, ImGui::GetContentRegionAvail().x - 140));
    ImGui::InputTextWithHint("##szukaj", "Search assets…", &assetFilter);
    if (!shell.phone) { ImGui::SameLine(); ImGui::SetNextItemWidth(-1); ImGui::SliderFloat("##rozmiar", &tileSize, 56, 140, ""); }
    if (ImGui::BeginPopup("nowy_skrypt")) {
        static std::string nn = "player.vx";
        ImGui::InputText("File", &nn);
        if (ImGui::Button("Create") && !nn.empty()) {
            if (assets::ext(nn) != "vx") nn += ".vx";
            std::string cls = fs::path(nn).stem().string();
            if (!cls.empty()) cls[0] = (char)std::toupper((unsigned char)cls[0]);
            proj.ref("scripts").set(nn, "class " + cls + "(Behaviour):\n    def start(self):\n        pass\n\n    def update(self, dt):\n        e = self.entity\n");
            openScript(nn);
            snapshot();
            assetScanAt = -10;
            openPanel("Scripts");
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    // folders (left column)
    std::set<std::string> folders;
    for (auto& a : assetList) {
        std::string f = a.folder;
        if (!f.empty() && f[0] != '#') { std::string acc; size_t i = 0; while ((i = f.find('/', i)) != std::string::npos) { folders.insert(f.substr(0, i + 1)); i++; } }
        else folders.insert(f);
    }
    bool listed = true;
    if (narrow) {
        const char* now = assetFolder.empty() ? T("All assets") : assetFolder[0] == '#' ? T(assetFolder.c_str() + 1) : assetFolder.c_str();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        listed = ImGui::BeginCombo("##folder", now, ImGuiComboFlags_HeightLargest);
    } else ImGui::BeginChild("foldery", ImVec2(shell.phone ? 150.0f : 170.0f, 0), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
    auto folderRow = [&](const std::string& id, const std::string& label, const char* icon) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable(("      " + label + "##f" + id).c_str(), assetFolder == id)) assetFolder = id;
        icons::draw(icon, p.x, p.y, 18, IM_COL32(220, 190, 110, 255));
    };
    if (listed) {
    folderRow("", T("All assets"), "folder");
    for (auto& f : folders) if (!f.empty() && f[0] != '#') folderRow(f, f.substr(0, f.size() - 1), "folder");
    ImGui::Separator();
    folderRow("#Scripts", T("Scripts"), "script");
    folderRow("#Graphs", T("Graphs"), "graph");
    folderRow("#Prefabs", T("Prefabs"), "prefab");
    folderRow("#Scenes", T("Scenes"), "scene");
    }
    if (!narrow) { ImGui::EndChild(); ImGui::SameLine(); } else if (listed) ImGui::EndCombo();
    // tiles
    ImGui::BeginChild("tiles", ImVec2(0, 0), ImGuiChildFlags_None);
    float avail = ImGui::GetContentRegionAvail().x;
    if (shell.phone) tileSize = tileFor(avail);
    int cols = std::max(1, (int)((avail + 12) / (tileSize + 12)));
    int col = 0;
    std::string lowFilter = assetFilter;
    for (auto& c : lowFilter) c = (char)std::tolower((unsigned char)c);
    int shown = 0;
    for (auto& a : assetList) {
        if (!assetFolder.empty()) {
            if (assetFolder[0] == '#') { if (a.folder != assetFolder) continue; }
            else if (a.folder.compare(0, assetFolder.size(), assetFolder) != 0) continue;
        }
        if (!lowFilter.empty()) { std::string n = a.name; for (auto& c : n) c = (char)std::tolower((unsigned char)c); if (n.find(lowFilter) == std::string::npos) continue; }
        shown++;
        ImGui::PushID((a.kind + a.name).c_str());
        if (col) ImGui::SameLine(0, 12);
        ImGui::BeginGroup();
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool click = ImGui::InvisibleButton("t", ImVec2(tileSize, tileSize + 34));
        bool hov = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, ImVec2(p.x + tileSize, p.y + tileSize), hov ? IM_COL32(60, 64, 72, 255) : IM_COL32(38, 40, 45, 255), 5);
        Thumb& t = thumb(a);
        if (t.tex) {
            float k = std::min((tileSize - 8) / t.w, (tileSize - 8) / t.h);
            float w = t.w * k, h = t.h * k;
            ImVec2 a0(p.x + (tileSize - w) * 0.5f, p.y + (tileSize - h) * 0.5f);
            dl->AddImage((ImTextureID)(intptr_t)t.tex, a0, ImVec2(a0.x + w, a0.y + h), ImVec2(0, 0), ImVec2(1, 1));
        } else {
            const char* ic = a.kind == "script" ? "script" : a.kind == "sound" ? "sound" : a.kind == "scene" ? "scene" : a.kind == "graph" ? "graph"
                           : a.kind == "prefab" ? "prefab" : a.kind == "model" || a.kind == "source" ? "model" : a.kind == "image" ? "image" : "folder";
            ImU32 c = a.kind == "script" ? IM_COL32(120, 200, 140, 255) : a.kind == "sound" ? IM_COL32(230, 160, 90, 255) : a.kind == "prefab" ? IM_COL32(110, 170, 255, 255)
                    : a.kind == "graph" ? IM_COL32(200, 140, 255, 255) : IM_COL32(190, 196, 206, 255);
            icons::draw(ic, p.x + tileSize * 0.22f, p.y + tileSize * 0.22f, tileSize * 0.56f, c);
        }
        // stripe of the kind under the thumbnail
        ImU32 kc = a.kind == "model" ? IM_COL32(90, 160, 240, 255) : a.kind == "image" ? IM_COL32(220, 120, 200, 255) : a.kind == "sound" ? IM_COL32(230, 160, 90, 255)
                 : a.kind == "script" ? IM_COL32(110, 200, 130, 255) : a.kind == "prefab" ? IM_COL32(110, 170, 255, 255) : IM_COL32(150, 150, 160, 255);
        dl->AddRectFilled(ImVec2(p.x, p.y + tileSize - 3), ImVec2(p.x + tileSize, p.y + tileSize), kc);
        if (a.embedded) dl->AddText(ImVec2(p.x + 4, p.y + 2), IM_COL32(255, 255, 255, 160), T("embedded"));
        std::string fn = a.name.substr(a.name.find_last_of('/') + 1);
        ImVec2 ts = ImGui::CalcTextSize(fn.c_str());
        if (ts.x > tileSize) { while (fn.size() > 3 && ImGui::CalcTextSize((fn + "…").c_str()).x > tileSize) fn.pop_back(); fn += "…"; ts = ImGui::CalcTextSize(fn.c_str()); }
        dl->AddText(ImVec2(p.x + (tileSize - ts.x) * 0.5f, p.y + tileSize + 4), IM_COL32(220, 222, 228, 255), fn.c_str());
        if (hov) ImGui::SetTooltip("%s\n%s%s", a.name.c_str(), a.kind == "model" ? T("Drag into the scene") : a.kind == "image" ? T("Drag onto an object to apply as a texture")
                                                                         : a.kind == "sound" ? T("Drag onto an object to add 3D audio") : a.kind == "script" ? T("Double-click to edit. Drag onto an object to assign the behaviour")
                                                                         : a.kind == "prefab" ? T("Drag into the scene to create an instance") : a.kind == "scene" ? T("Double-click to open the scene") : T("Double-click to open"),
                                    a.embedded ? T("\n(embedded in the project file)") : "");
        if (ImGui::BeginDragDropSource()) {
            std::string payload = a.kind + "|" + a.name;
            ImGui::SetDragDropPayload("VX_ASSET", payload.data(), payload.size());
            if (t.tex) ImGui::Image((ImTextureID)(intptr_t)t.tex, ImVec2(48, 48), ImVec2(0, 0), ImVec2(1, 1));
            ImGui::TextUnformatted(a.name.c_str());
            ImGui::EndDragDropSource();
        }
        if (hov && !shell.phone && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            if (a.kind == "script") { openScript(a.name); openPanel("Scripts"); }
            else if (a.kind == "scene") switchScene(a.name);
            else if (a.kind == "graph") { graphFile = a.name; openPanel("Graphs"); }
            else if (a.kind == "source") bring(project::sourcePath(path, a.name), false);
            else if (a.kind == "model" || a.kind == "prefab") dropAssetOnScene(a.name, a.kind, pivot(), 0);
            else if (a.kind == "image" && selected) dropAssetOnScene(a.name, "image", V3(), selected);
            else if (a.kind == "sound" && play) {}
        }
        // a tap: what is read opens, for anything else the menu with what can be done with it
        if (shell.phone && click) { if (a.kind == "script") { openScript(a.name); openPanel("Scripts"); } else if (a.kind == "graph") { graphFile = a.name; openPanel("Graphs"); } else ImGui::OpenPopup("ctx"); }
        if (ImGui::BeginPopupContextItem("ctx")) {
            if (a.kind == "script") {
                if (ImGui::MenuItem("Edit")) { openScript(a.name); openPanel("Scripts"); }
                if (ImGui::MenuItem("Delete script", nullptr, false, a.name != "main.vx")) { proj.ref("scripts").remove(a.name); snapshot(); assetScanAt = -10; if (codeFile == a.name) openScript("main.vx"); }
            } else if (a.kind == "prefab") {
                if (ImGui::MenuItem("Add instance to scene")) dropAssetOnScene(a.name, "prefab", pivot(), 0);
                if (ImGui::MenuItem("Delete prefab")) { proj.ref("prefabs").remove(a.name); snapshot(); assetScanAt = -10; }
            } else if (a.kind == "scene") {
                if (ImGui::MenuItem("Open")) switchScene(a.name);
                if (ImGui::MenuItem("Set as start scene")) { proj.ref("settings").set("start_scene", a.name); snapshot(); }
            } else if (a.kind == "graph") {
                if (ImGui::MenuItem("Open")) { graphFile = a.name; openPanel("Graphs"); }
                if (ImGui::MenuItem("Delete graph")) { proj.ref("graphs").remove(a.name); snapshot(); assetScanAt = -10; }
            } else {
                if (a.kind == "source" && ImGui::MenuItem("Import as model")) bring(project::sourcePath(path, a.name), false);
                if (const std::string from = proj["assets"][a.name]["source"].str(); !from.empty() && ImGui::MenuItem("Reimport from source")) bring(project::sourcePath(path, from), a.embedded, a.name);
                if (a.kind == "model" && ImGui::MenuItem("Add to the scene")) dropAssetOnScene(a.name, "model", pivot(), 0);
                if (a.kind == "image" && ImGui::MenuItem("Apply as texture to selection", nullptr, false, selected != 0)) dropAssetOnScene(a.name, "image", V3(), selected);
                if (a.kind == "sound" && ImGui::MenuItem("Preview sound")) {
                    std::vector<uint8_t> b;
                    const Json& aj = proj["assets"][a.name];
                    bool ok = false;
                    if (aj["data"].isStr()) { std::string raw = assets::base64Decode(aj["data"].str()); b.assign(raw.begin(), raw.end()); ok = true; }
                    else if (auto rd = reader()) ok = rd(a.name, b);
                    if (ok) {
                        static audio::Mixer preview;
                        static audio::Device dev;
                        static bool opened = false;
                        if (!opened) opened = dev.open(&preview);
                        preview.stopAll();
                        preview.play(std::make_shared<std::vector<uint8_t>>(b), 1, 0, 1, false, false);
                    }
                }
                if (!a.embedded && ImGui::MenuItem("Embed in the project file")) {
                    std::vector<uint8_t> b;
                    if (auto rd = reader()) if (rd(a.name, b)) {
                        Json aj = Json::object();
                        aj.set("type", a.kind);
                        aj.set("data", assets::base64Encode(b.data(), b.size()));
                        proj.ref("assets").set(a.name, aj);
                        snapshot();
                        assetScanAt = -10;
                    }
                }
                if (proj["assets"].has(a.name) && ImGui::MenuItem("Remove from project assets")) { proj.ref("assets").remove(a.name); snapshot(); assetScanAt = -10; }
            }
            ImGui::EndPopup();
        }
        ImGui::EndGroup();
        ImGui::PopID();
        if (++col >= cols) col = 0;
    }
    if (!shown) {
        ImGui::TextDisabled("This folder contains no assets.");
        ImGui::TextDisabled("Drag models (.blend .fbx .glb .obj .stl…), images, sounds or a .unitypackage from Explorer onto the editor window.");
        if (path.empty()) ImGui::TextDisabled("The project has not been saved. Assets will be embedded in the project file.");
    }
    ImGui::EndChild();
    ImGui::End();
}

// ====================================================================== Scripts

void Editor::openScript(const std::string& file, int line) {
    if (!proj["scripts"].has(file) && file != "main.vx") return;
    codeFile = file;
    code->SetText(proj["scripts"][file].str());
    codeError = vx::VM::check(proj["scripts"][file].str());
    codeErrorLine = -1;
    code->ClearMarkers();
    if (!codeError.empty()) {
        size_t p = codeError.find("Line ");
        if (p != std::string::npos) codeErrorLine = std::atoi(codeError.c_str() + p + 5);
        if (codeErrorLine > 0) code->AddMarker((size_t)codeErrorLine - 1, IM_COL32(200, 40, 40, 255), IM_COL32(160, 30, 30, 90), codeError, codeError);
    }
    if (line > 0) { code->SetCursor(TextEditor::DocPos((size_t)line - 1, 0)); code->ScrollToLine((size_t)line - 1); }
    codeFocus = 3;
}

void Editor::scriptPanel() {
    if (!panel("Scripts")) { ImGui::End(); return; }
    Json& scr = proj.ref("scripts");
    if (!scr.isObj()) scr = Json::object();
    // files as tabs
    if (ImGui::BeginTabBar("files", ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_DrawSelectedOverline)) {
        for (auto& [name, c] : scr.fields()) {
            ImGuiTabItemFlags fl = 0;
            if (codeFocus && name == codeFile) fl |= ImGuiTabItemFlags_SetSelected;
            if (ImGui::BeginTabItem(name.c_str(), nullptr, fl)) {
                if (name != codeFile && !codeFocus) openScript(name);
                ImGui::EndTabItem();
            }
        }
        if (ImGui::TabItemButton("+", ImGuiTabItemFlags_Trailing)) ImGui::OpenPopup("nowy_plik");
        ImGui::EndTabBar();
    }
    codeFocus = std::max(0, codeFocus - 1);
    if (ImGui::BeginPopup("nowy_plik")) {
        static std::string nn = "zachowanie.vx";
        ImGui::InputText("File", &nn);
        if (ImGui::Button("Create") && !nn.empty()) {
            if (assets::ext(nn) != "vx") nn += ".vx";
            std::string cls = fs::path(nn).stem().string();
            if (!cls.empty()) cls[0] = (char)std::toupper((unsigned char)cls[0]);
            scr.set(nn, "class " + cls + "(Behaviour):\n    def start(self):\n        pass\n\n    def update(self, dt):\n        e = self.entity\n");
            openScript(nn);
            snapshot();
            assetScanAt = -10;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    // status bar of the code
    if (codeError.empty()) ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.45f, 1), "No syntax errors");
    else {
        ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", codeError.c_str());
        if (codeErrorLine > 0) { ImGui::SameLine(); if (ImGui::SmallButton("Show")) { code->SetCursor(TextEditor::DocPos((size_t)codeErrorLine - 1, 0)); code->ScrollToLine((size_t)codeErrorLine - 1); } }
    }
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 220 + ImGui::GetCursorPosX());
    ImGui::TextDisabled("%s", fingers ? "" : T("Ctrl+Space: suggestions, Ctrl+F: search"));
    // editor
    size_t before = code->GetUndoIndex();
    ImGuiIO& cio = ImGui::GetIO();
    ImFont* mono = cio.Fonts->Fonts.Size > 1 ? cio.Fonts->Fonts[1] : nullptr;
    ImGui::PushFont(mono, codeSize);
    code->Render("kod");
    ImGui::PopFont();
    if (code->GetUndoIndex() != before) {
        std::string t = code->GetText();
        scr.set(codeFile, t);
        codeError = vx::VM::check(t);
        code->ClearMarkers();
        codeErrorLine = -1;
        if (!codeError.empty()) {
            size_t p = codeError.find("Line ");
            if (p != std::string::npos) codeErrorLine = std::atoi(codeError.c_str() + p + 5);
            if (codeErrorLine > 0) code->AddMarker((size_t)codeErrorLine - 1, IM_COL32(200, 40, 40, 255), IM_COL32(160, 30, 30, 90), codeError, codeError);
        }
        dirty = true;
        setTitle();
        static double lastSnap = 0;
        if (ImGui::GetTime() - lastSnap > 1.5) { snapshot(); lastSnap = ImGui::GetTime(); }
        undoTree.ref("scripts") = proj["scripts"];                  // every letter comes by here: only the scripts, never all of a large project
        undoWritten = false;
    }
    ImGui::End();
}

// ====================================================================== Console

void Editor::consolePanel() {
    if (!panel("Console")) { ImGui::End(); return; }
    static bool onlyErrors = false;
    if (shell.phone ? ImGui::Button("Clear") : ImGui::SmallButton("Clear")) console.clear();
    ImGui::SameLine();
    ImGui::Checkbox("Errors only", &onlyErrors);
    ImGui::Separator();
    ImGui::BeginChild("log");
    auto line = [&](const std::string& l, bool game) {
        bool err = l.find("Error") != std::string::npos || l.find("error") != std::string::npos || l.find("Line ") != std::string::npos || l.rfind("No ", 0) == 0;
        if (onlyErrors && !err) return;
        if (err) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.5f, 0.45f, 1));
        else if (game) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 0.88f, 1, 1));
        ImGui::TextWrapped("%s%s", game ? "[game] " : "", l.c_str());
        if (err || game) ImGui::PopStyleColor();
        if (err && ImGui::IsItemClicked()) {
            size_t p = l.find("Line ");
            int ln = p != std::string::npos ? std::atoi(l.c_str() + p + 5) : -1;
            for (auto& [f, c] : proj["scripts"].fields()) if (l.find(f) != std::string::npos) { openScript(f, ln); openPanel("Scripts"); return; }
            if (ln > 0) { openScript(codeFile, ln); openPanel("Scripts"); }
        }
    };
    for (auto& l : console) line(l, false);
    if (play) {
        for (auto& l : play->log()) line(l, true);
        if (!play->error().empty()) line("Error: " + play->error(), true);
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
    ImGui::End();
}

// ====================================================================== Animation

void Editor::animationPanel() {
    if (!panel("Animation")) { ImGui::End(); return; }
    Json* e = selEntity();
    const ModelAsset* m = e && !(*e)["model"].str().empty() ? edit->model(edit->modelIndex((*e)["model"].str())) : nullptr;
    if (ImGui::BeginTabBar("anim")) {
        if (ImGui::BeginTabItem((std::string(T("Clips")) + "###clips").c_str())) ImGui::EndTabItem();
        const bool states = ImGui::BeginTabItem((std::string(T("States")) + "###states").c_str());
        if (states) ImGui::EndTabItem();
        ImGui::EndTabBar();
        if (states) { animatorPanel(m && !m->clips.empty() ? m : nullptr); ImGui::End(); return; }
    }
    if (!m || m->clips.empty()) {
        ImGui::TextDisabled("Select an object with an animated 3D model (e.g. models/fox.glb).");
        ImGui::TextDisabled("In a script: e.play(\"Run\", fade=0.3), e.stop_anim(), e.animations(), e.bone(\"Head\").");
        ImGui::End();
        return;
    }
    if (animClip.empty()) { animClip = (*e)["animation"].str(m->clips[0].name); animT = 0; animPlaying = true; edit->animPreview(selected, animClip, 0, 1); }
    const AnimClip* clip = nullptr;
    for (auto& c : m->clips) if (c.name == animClip) clip = &c;
    if (!clip) { animClip.clear(); ImGui::End(); return; }
    // list of clips
    ImGui::BeginChild("klipy", ImVec2(200, 0), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
    for (auto& c : m->clips) {
        char b[160];
        snprintf(b, sizeof b, "%s  (%.2f s)", c.name.c_str(), c.duration);
        if (ImGui::Selectable(b, c.name == animClip)) { animClip = c.name; animT = 0; edit->animPreview(selected, animClip, 0, animPlaying ? 1.0f : 0.0f); }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginGroup();
    if (icons::button("animplay", animPlaying ? "pause" : "play", animPlaying, animPlaying ? "Pause" : "Play", 26)) {
        animPlaying = !animPlaying;
        edit->animPreview(selected, animClip, edit->animTime(selected), animPlaying ? 1.0f : 0.0f);
    }
    ImGui::SameLine();
    if (animPlaying) animT = edit->animTime(selected);
    ImGui::SetNextItemWidth(-1);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3);
    if (ImGui::SliderFloat("##time", &animT, 0, std::max(0.01f, clip->duration), "%.2f s")) {
        animPlaying = false;
        edit->animPreview(selected, animClip, animT, 0);
    }
    // time line with the key frames
    ImVec2 p = ImGui::GetCursorScreenPos();
    float W = ImGui::GetContentRegionAvail().x, H = 54;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + W, p.y + H), IM_COL32(26, 27, 30, 255), 4);
    std::set<int> keys;
    for (auto& ch : clip->ch) for (float t : ch.times) keys.insert((int)(t / std::max(0.001f, clip->duration) * W));
    for (int k : keys) dl->AddLine(ImVec2(p.x + k, p.y + 30), ImVec2(p.x + k, p.y + H - 6), IM_COL32(110, 170, 255, 120));
    for (int s = 0; s <= (int)clip->duration * 4; s++) {
        float x = p.x + s * 0.25f / std::max(0.001f, clip->duration) * W;
        dl->AddLine(ImVec2(x, p.y), ImVec2(x, p.y + (s % 4 ? 8 : 16)), IM_COL32(150, 150, 160, 200));
        if (s % 4 == 0) { char b[16]; snprintf(b, sizeof b, "%ds", s / 4); dl->AddText(ImVec2(x + 3, p.y + 2), IM_COL32(170, 170, 180, 255), b); }
    }
    float cx = p.x + animT / std::max(0.001f, clip->duration) * W;
    dl->AddLine(ImVec2(cx, p.y), ImVec2(cx, p.y + H), IM_COL32(255, 200, 60, 255), 2);
    ImGui::InvisibleButton("os", ImVec2(W, H));
    if (ImGui::IsItemActive()) {
        animT = std::max(0.0f, std::min(clip->duration, (ImGui::GetIO().MousePos.x - p.x) / W * clip->duration));
        animPlaying = false;
        edit->animPreview(selected, animClip, animT, 0);
    }
    ImGui::TextDisabled("%zu tracks · %zu keyframes", clip->ch.size(), keys.size());
    bool isStart = (*e)["animation"].str() == animClip;
    if (ImGui::Checkbox("Play this clip on start", &isStart)) {
        if (isStart) e->set("animation", animClip); else e->remove("animation");
        snapshot();
    }
    ImGui::TextDisabled("In a script: self.entity.play(\"%s\", fade=0.25)", animClip.c_str());
    ImGui::EndGroup();
    ImGui::End();
}

}  // namespace vxe
