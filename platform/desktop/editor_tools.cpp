// Editor of VX Engine – tools for building a scene: grids, circles and mirrored copies, choosing what is alike, names for many, giving others the look of one,
// and a look over the scene that finds what is broken or forgotten.
#include "editor.h"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>

#include "../../src/app/project.h"
#include "editor_film.h"
#include "lang.h"

namespace fs = std::filesystem;

namespace vxe {

namespace {
V3 v3(const Json& a, float def = 0) { return a.isArr() && a.size() == 3 ? V3((float)a[0].num(def), (float)a[1].num(def), (float)a[2].num(def)) : V3(def, def, def); }
Json arr(V3 v) { Json a = Json::array(); for (float x : {v.x, v.y, v.z}) a.push(std::round((double)x * 1000) / 1000.0); return a; }
const char* const LOOK[] = {"shape", "model", "material", "color", "texture", "normal_map", "height_map", "surface_map", "relief", "roughness", "metal", "emissive", "coat", "light_through", "velvet", "glass", "bend", "flakes", "pattern", "pattern_color", "pattern_scale", "uv_scale", "uv_size", "lit"};
}  // namespace

// ---------------------------------------------------------------------------- copies

/** Copies of what is chosen at places that `place` says: for every copy how far it is moved and turned around the vertical axis. */
void Editor::copiesAt(int count, const std::function<void(int, V3&, V3&)>& place) {
    const auto top = chosenTop();
    if (top.empty() || play || count < 1) return;
    const Json from = takeObjects(top, true);
    if ((size_t)count * from.size() > 19000) { status(T("The scene has reached the maximum number of objects")); return; }
    std::vector<int> all = top;
    for (int i = 0; i < count; i++) for (int id : putObjects(from, [&](Json& e, bool first) {
        if (!first) return;
        V3 p = v3(e["pos"]), r = v3(e["rot"]);
        place(i, p, r);
        e.set("pos", arr(p)); e.set("rot", arr(r));
    })) all.push_back(id);
    selectThese(all);
    snapshot();
    status(T("New objects: ") + std::to_string(all.size() - top.size()));
}

void Editor::gridOfCopies(int x, int y, int z, V3 step) {
    copiesAt(x * y * z - 1, [&](int i, V3& p, V3&) { i++; p = p + V3(step.x * (float)(i % x), step.y * (float)(i / (x * z)), step.z * (float)(i / x % z)); });
}

/** The chosen ones are the first place of the circle; it lies behind them as they are seen. */
void Editor::circleOfCopies(int count, float radius, bool turn) {
    copiesAt(count - 1, [&](int i, V3& p, V3& r) {
        const float a = 6.2831853f * (float)(i + 1) / (float)count;
        p = p + V3(radius * std::sin(a), 0, radius * std::cos(a) - radius);
        if (turn) r.y += a * 57.29578f;
    });
}

/** Copies on the other side of the middle of the scene (x = 0 or z = 0): half of a building is enough. Things that are not the same on both sides themselves are turned, not turned inside out. */
void Editor::mirrorCopies(int axis) {
    copiesAt(1, [&](int, V3& p, V3& r) {
        if (axis == 0) { p.x = -p.x; r.y = -r.y; } else { p.z = -p.z; r.y = 180 - r.y; }
        r.z = -r.z;
    });
}

// ---------------------------------------------------------------------------- many at once

/** Everything with the same model, or the same shape and material. */
void Editor::selectAlike() {
    const Json* e = selEntity();
    if (!e) return;
    const Json want = *e;
    std::vector<int> ids{selected};
    const auto same = [&](const Json& o, const char* k) { return o[k].str() == want[k].str(); };
    for (const Json& o : sceneJson()["entities"].items()) {
        const int id = (int)o["id"].num();
        if (id == selected || o["locked"].boolean(false)) continue;
        if (!same(o, "model") || !same(o, "light")) continue;
        if (want["model"].str().empty() && (!same(o, "shape") || !same(o, "material") || !same(o, "color") || !same(o, "pattern") || !same(o, "texture"))) continue;
        ids.push_back(id);
    }
    selectThese(ids);
    status(T("Selected objects: ") + std::to_string(ids.size()));
}

/** The others take the shape, model and material of the last one selected; where they stand and how large they are stays. */
void Editor::giveLook() {
    const Json* e = selEntity();
    if (!e || also.empty()) return;
    const Json from = *e;
    auto ids = chosen();
    ids.erase(std::remove(ids.begin(), ids.end(), selected), ids.end());
    changeChosen(ids, [&](Json& o, int) { for (const char* k : LOOK) if (from[k].isNull()) o.remove(k); else o.set(k, from[k]); });
    rebuild();                                      // what was taken away has to go from the engine too
}

void Editor::nameMany(const std::string& name) {
    if (name.empty()) return;
    int n = 0;
    const auto ids = chosen();
    changeChosen(ids, [&](Json& e, int) { e.set("name", ids.size() > 1 ? name + " " + std::to_string(++n) : name); });
}

// ---------------------------------------------------------------------------- what is wrong here

void Editor::checkScene() {
    checked.clear();
    checkedAt = changes;
    const auto say = [&](int id, const std::string& what, const std::string& name = "", int fix = 0) { if (checked.size() < 500) checked.push_back({id, name.empty() ? what : name + ": " + what, fix}); };
    const auto& all = sceneJson()["entities"].items();
    std::set<int> ids;
    for (const Json& e : all) ids.insert((int)e["id"].num());
    std::string code;
    for (auto& [n, s] : proj["scripts"].fields()) code += s.str() + "\n";
    std::error_code ec;
    const fs::path dir = path.empty() ? fs::path() : fs::u8path(path).parent_path();
    std::map<std::string, bool> files;
    const auto there = [&](const std::string& f) {
        const auto it = files.find(f);
        if (it != files.end()) return it->second;
        return files[f] = proj["assets"].has(f) || (!dir.empty() && fs::exists(dir / fs::u8path(f), ec)) || fs::exists(fs::u8path(f), ec);
    };
    std::map<std::string, int> places;
    int lamps = 0;
    for (const Json& e : all) {
        const int id = (int)e["id"].num();
        const std::string name = e["name"].str("?");
        for (const char* k : {"model", "texture", "normal_map", "height_map", "surface_map", "sound"}) if (const std::string f = e[k].str(); !f.empty() && f.find('.') != std::string::npos && !there(f)) say(id, T("missing file: ") + f, name);
        for (const std::string& s : behavioursOf(e)) if (s.rfind("Graph_", 0) != 0 && code.find("class " + s) == std::string::npos) say(id, T("missing script class: ") + s, name);
        if (const int p = (int)e["parent"].num(0); p && !ids.count(p)) say(id, T("its parent object no longer exists"), name, 1);
        const V3 pos = v3(e["pos"]), size = v3(e["scale"], 1);
        if (std::fabs(size.x * size.y * size.z) < 1e-9f) say(id, T("its size is zero along at least one axis"), name);
        if (pos.len() > 5000) say(id, T("located more than 5 km from the scene origin"), name);
        const std::string light = e["light"].str();
        lamps += !light.empty();
        if (light.empty() && !e["group"].boolean(false) && !e["parent"].num(0)) {
            const std::string key = e["shape"].str() + "|" + e["model"].str() + "|" + arr(pos).dump() + arr(v3(e["rot"])).dump() + arr(size).dump();
            if (const auto [it, first] = places.emplace(key, id); !first) say(id, T("exact duplicate of another object at the same position"), name, 2);
        }
        if (e["body"].str() == "dynamic") {
            V3 lo, hi, hit, n;
            if (boundsOf(id, lo, hi) && !edit->surface(V3((lo.x + hi.x) / 2, lo.y + 0.05f, (lo.z + hi.z) / 2), V3(0, -1, 0), withChildren({id}), hit, n)) say(id, T("no ground below: the object will fall indefinitely"), name);
        }
    }
    const Json& env = sceneJson()["environment"];
    if (!lamps && env.has("sun_power") && env["sun_power"].num(1) <= 0.001 && !env["real_sky"].boolean(false)) say(0, T("The scene has no light: there are no light sources and the sun intensity is zero"));
    if (lamps > 64) say(0, std::to_string(lamps) + T(" light sources: only the nearest ones cast shadows, and performance may be reduced"));
    const Json wrong = project::check(proj);
    for (auto& [n, err] : wrong.fields()) if (!err.str().empty()) say(0, err.str(), n);
    for (auto& [n, f] : proj["films"].fields()) if (f["scene"].str() == sceneName) {
        std::set<std::string> cameras;
        for (const Json& t : f["tracks"].items()) if (t.has("camera")) cameras.insert(t["camera"].str());
        for (const Json& t : f["tracks"].items()) {
            if (t.has("object") && !ids.count((int)t["object"].num())) say(0, T("animates an object that no longer exists"), T("Film ") + n);
            for (const Json& c : t["cuts"].items()) if (!cameras.count(c["camera"].str())) say(0, T("missing camera: ") + c["camera"].str(), T("Film ") + n);
        }
    }
}

void Editor::checkWindow() {
    if (!showCheck || play) return;
    if (checkedAt < 0) checkScene();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float wide = std::min(560.0f, vp->Size.x - shell.edge[0] - shell.edge[2] - 16);
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(320.0f, wide), 160), ImVec2(shell.phone ? wide : vp->Size.x, vp->Size.y * 0.9f));
    ImGui::SetNextWindowSize(ImVec2(wide, std::min(380.0f, vp->Size.y * 0.8f)), shell.phone ? ImGuiCond_Always : ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(vp->GetCenter(), shell.phone ? ImGuiCond_Always : ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    if (ImGui::Begin("Validate scene", &showCheck, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
        if (ImGui::Button("Check again")) checkScene();
        ImGui::SameLine(0, 12);
        ImGui::AlignTextToFramePadding();
        if (checked.empty()) ImGui::TextColored(ImVec4(0.5f, 0.85f, 0.55f, 1), "%s", T("No problems found"));
        else ImGui::Text("Problems found: %d", (int)checked.size());
        if (checkedAt != changes) { ImGui::SameLine(0, 12); ImGui::TextDisabled("(the scene has changed)"); }
        ImGui::Separator();
        int fix = -1;
        if (ImGui::BeginChild("list")) for (int i = 0; i < (int)checked.size(); i++) {
            const Wrong& w = checked[(size_t)i];
            ImGui::PushID(i);
            if (w.id) { if (ImGui::Button("Show")) { select(w.id); focusSelected(); if (shell.phone) showCheck = false; } ImGui::SameLine(0, 6); }
            if (w.fix) { if (ImGui::Button(w.fix == 2 ? L("Delete") : L("Detach object"))) fix = i; ImGui::SameLine(0, 6); }
            ImGui::AlignTextToFramePadding();
            ImGui::TextWrapped("%s", w.text.c_str());
            ImGui::PopID();
        }
        ImGui::EndChild();
        if (fix >= 0) {
            const Wrong w = checked[(size_t)fix];
            if (w.fix == 2) deleteThese({w.id});
            else if (Json* e = project::entity(proj, w.id, sceneName)) { e->remove("parent"); e->remove("parent_bone"); rebuild(); snapshot(); }
            checkScene();
        }
    }
    ImGui::End();
}

}  // namespace vxe
