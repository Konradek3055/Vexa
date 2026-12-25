// Editor of VX Engine – several objects at once: choosing them, copies (also between scenes and projects), groups, arranging
// (ground, lines, gaps, rows of copies, scattering), views that are remembered, and the steps of undo.
#include "editor.h"

#include <fstream>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>

#include "editor_film.h"
#include "lang.h"
#include "shortcuts.h"

namespace vxe {

namespace {

V3 v3(const Json& a, float def = 0) { return a.isArr() && a.size() == 3 ? V3((float)a[0].num(def), (float)a[1].num(def), (float)a[2].num(def)) : V3(def, def, def); }
Json arr(V3 v) { Json a = Json::array(); for (float x : {v.x, v.y, v.z}) a.push(std::round((double)x * 1000) / 1000.0); return a; }
/** Place and turn, without the size: what children take from their parent. */
M4 frameOf(const Json& e) { return M4::translate(v3(e["pos"])) * M4::rotate(v3(e["rot"])); }
V3 placeOf(const M4& m) { return V3(m.m[12], m.m[13], m.m[14]); }
bool equal(const Json& a, const Json& b) {
    if (a.type() != b.type() || a.size() != b.size()) return false;
    switch (a.type()) {
        case Json::Bool: return a.boolean() == b.boolean();
        case Json::Num: return a.num() == b.num();
        case Json::Str: return a.str() == b.str();
        case Json::Arr: for (size_t i = 0; i < a.size(); i++) if (!equal(a[i], b[i])) return false; return true;
        case Json::Obj: for (size_t i = 0; i < a.size(); i++) if (a.fields()[i].first != b.fields()[i].first || !equal(a.fields()[i].second, b.fields()[i].second)) return false; return true;
        default: return true;
    }
}
float& part(V3& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }

}  // namespace

// ---------------------------------------------------------------------------- which ones

void Editor::select(int id, bool more) {
    if (!more) also.clear();
    else if (id && id == selected && also.empty()) id = 0;
    else if (id == selected && !also.empty()) { id = *also.begin(); also.erase(also.begin()); }          // the last one goes, another takes its place
    else if (also.count(id)) { also.erase(id); id = selected; }
    else if (id && selected) also.insert(selected);
    else if (!id) id = selected;
    also.erase(id);
    if (selected != id && !more) reveal = id;
    selected = id;
    if (room) room->camera.clear();
    if (edit) edit->setSelected(id, also);
    if (play) play->setSelected(id);
    animClip.clear();
}

void Editor::selectThese(const std::vector<int>& ids) {
    also = std::set<int>(ids.begin(), ids.end());
    const int first = ids.empty() ? 0 : also.count(selected) ? selected : ids[0];
    also.erase(first);
    std::set<int> rest = also;
    select(first);
    also = std::move(rest);
    if (edit) edit->setSelected(selected, also);
}

std::vector<int> Editor::chosen() {
    std::vector<int> out;
    if (!selected) return out;
    out.push_back(selected);
    if (also.empty()) return out;
    for (const Json& e : sceneJson()["entities"].items()) if (const int id = (int)e["id"].num(); id != selected && also.count(id)) out.push_back(id);
    return out;
}

std::unordered_map<int, Json*> Editor::objects() {
    std::unordered_map<int, Json*> at;
    auto& list = sceneJson().ref("entities").items();
    at.reserve(list.size());
    for (Json& e : list) at[(int)e["id"].num()] = &e;
    return at;
}

/** Those of them that do not hang on another one of them. */
std::vector<int> Editor::chosenTop() {
    const std::vector<int> all = chosen();
    if (all.size() < 2) return all;
    const std::set<int> in(all.begin(), all.end());
    auto at = objects();
    std::vector<int> top;
    for (int id : all) {
        bool under = false;
        int p = at.count(id) ? (int)(*at[id])["parent"].num(0) : 0;
        for (int depth = 0; p && depth < 64 && !under; depth++) { under = in.count(p) > 0; p = at.count(p) ? (int)(*at[p])["parent"].num(0) : 0; }
        if (!under) top.push_back(id);
    }
    return top;
}

/** Where the children of an object are, seen from the world. */
M4 Editor::frameInWorld(const std::unordered_map<int, Json*>& at, int id) {
    M4 m = M4::identity();
    for (int depth = 0; id && depth < 64; depth++) {
        const auto it = at.find(id);
        if (it == at.end()) break;
        m = frameOf(*it->second) * m;
        id = (int)(*it->second)["parent"].num(0);
    }
    return m;
}

// ---------------------------------------------------------------------------- copies

/** The objects with everything that hangs on them. The first ones stand where they are in the world, unless their parent comes along or `keepParent`. */
Json Editor::takeObjects(const std::vector<int>& top, bool keepParent) {
    auto& list = sceneJson().ref("entities").items();
    auto at = objects();
    std::unordered_map<int, std::vector<int>> kids;
    for (const Json& e : list) if (const int p = (int)e["parent"].num(0)) kids[p].push_back((int)e["id"].num());
    Json out = Json::array();
    for (int id : top) {
        if (!at.count(id)) continue;
        std::vector<int> ids{id};
        for (size_t k = 0; k < ids.size() && k < 100000; k++) for (int c : kids[ids[k]]) ids.push_back(c);
        for (int i : ids) {
            Json e = *at[i];
            if (i == id && e["parent"].num(0) != 0 && !keepParent) {
                const M4 w = frameInWorld(at, i);
                e.set("pos", arr(placeOf(w)));
                e.set("rot", arr(eulerFrom(w)));
                e.remove("parent"); e.remove("parent_bone");
            }
            out.push(std::move(e));
        }
    }
    return out;
}

/** Puts objects into the scene under new numbers and selects those that hang on nothing of them. */
std::vector<int> Editor::putObjects(const Json& list, const std::function<void(Json&, bool)>& change) {
    std::vector<int> top;
    int next = project::nextId(proj);
    std::unordered_map<int, int> now;
    for (const Json& e : list.items()) now[(int)e["id"].num()] = next++;
    const auto at = objects();
    auto& scene = sceneJson().ref("entities");
    if (scene.size() + list.size() > 19500) { status(T("The scene has reached the maximum number of objects")); return top; }
    for (const Json& old : list.items()) {
        if (!old.isObj()) continue;
        Json e = old;
        const int id = now[(int)old["id"].num()], p = (int)old["parent"].num(0);
        e.set("id", id);
        const bool first = !p || !now.count(p);
        if (p && now.count(p)) e.set("parent", now[p]);
        else if (p && !at.count(p)) { e.remove("parent"); e.remove("parent_bone"); }
        if (first) top.push_back(id);
        if (change) change(e, first);
        edit->addEntityJson(e);
        if (const int par = (int)e["parent"].num(0)) edit->linkParent(id, par);
        scene.push(std::move(e));
    }
    changes++;
    return top;
}

void Editor::copyChosen() {
    const auto top = chosenTop();
    if (top.empty() || play) return;
    Json j = Json::object();
    j.set("vexa", "objects");
    j.set("entities", takeObjects(top, false));
    // shared materials come along: another project does not have them
    Json mats = Json::object();
    for (const Json& e : j["entities"].items()) if (const std::string m = e["material"].str(); !m.empty() && proj["materials"].has(m)) mats.set(m, proj["materials"][m]);
    if (mats.size()) j.set("materials", mats);
    ImGui::SetClipboardText(j.dump().c_str());
    status(T("Copied objects: ") + std::to_string(top.size()));
}

void Editor::pasteObjects() {
    const char* text = ImGui::GetClipboardText();
    if (play || !text || !strstr(text, "\"vexa\"")) return;
    Json j;
    try { j = Json::parse(text); } catch (...) { return; }
    if (j["vexa"].str() != "objects" || j["entities"].size() == 0 || j["entities"].size() > 20000) return;
    bool materials = false;
    for (auto& [n, m] : j["materials"].fields()) if (!proj["materials"].has(n)) { proj.ref("materials").set(n, m); materials = true; }
    const auto top = putObjects(j["entities"], {});
    if (materials) rebuild();
    selectThese(top);
    snapshot();
    status(T("Pasted objects: ") + std::to_string(top.size()));
}

void Editor::duplicateChosen(V3 by) {
    const auto top = chosenTop();
    if (top.empty() || play) return;
    selectThese(putObjects(takeObjects(top, true), [&](Json& e, bool first) {
        if (!first) return;
        e.remove("prefab");
        e.set("pos", arr(v3(e["pos"]) + by));
        e.set("name", e["name"].str() + " (copy)");
    }));
    snapshot();
}

void Editor::deleteThese(std::vector<int> ids) {
    if (play || ids.empty()) return;
    auto& list = sceneJson().ref("entities").items();
    std::unordered_map<int, std::vector<int>> kids;
    for (const Json& e : list) if (const int p = (int)e["parent"].num(0)) kids[p].push_back((int)e["id"].num());
    std::set<int> gone(ids.begin(), ids.end());
    for (size_t k = 0; k < ids.size(); k++) for (int c : kids[ids[k]]) if (gone.insert(c).second) ids.push_back(c);
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Json& e) { return gone.count((int)e["id"].num()) > 0; }), list.end());
    edit->removeEntities(ids);
    if (gone.count(selected)) select(0);
    else { for (int i : ids) also.erase(i); edit->setSelected(selected, also); }
    snapshot();
}

// ---------------------------------------------------------------------------- groups

/** Another parent, but the object stays where it is in the world. */
void Editor::hangOn(const std::vector<int>& ids, int parent) {
    auto at = objects();
    if (parent && !at.count(parent)) return;
    bool any = false;
    for (int id : ids) {
        if (!at.count(id) || id == parent) continue;
        bool loop = false;
        for (int p = parent, depth = 0; p && depth < 64 && !loop; depth++) { loop = p == id; p = at.count(p) ? (int)(*at[p])["parent"].num(0) : 0; }
        if (loop) continue;
        Json& e = *at[id];
        M4 w = frameInWorld(at, id);
        if (!e["parent_bone"].str().empty()) if (M4 real; edit->entityWorld(id, real)) {                  // on a bone: only the engine knows where that is
            for (int c = 0; c < 3; c++) { const float l = std::max(1e-6f, V3(real.m[c * 4], real.m[c * 4 + 1], real.m[c * 4 + 2]).len()); for (int r = 0; r < 3; r++) real.m[c * 4 + r] /= l; }
            w = real;
        }
        const M4 local = inverse(frameInWorld(at, parent)) * w;
        e.set("pos", arr(placeOf(local)));
        e.set("rot", arr(eulerFrom(local)));
        e.remove("parent_bone");
        if (parent) e.set("parent", parent); else e.remove("parent");
        edit->applyEntityJson(id, e);
        edit->linkParent(id, parent);
        any = true;
    }
    if (any) { changes++; snapshot(); }
}

void Editor::groupChosen() {
    const auto top = chosenTop();
    if (top.empty() || play) return;
    auto at = objects();
    V3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
    int shared = (int)(*at[top[0]])["parent"].num(0);
    for (int id : top) {
        const V3 p = placeOf(frameInWorld(at, id));
        for (int k = 0; k < 3; k++) { V3 q = p; part(lo, k) = std::min(part(lo, k), part(q, k)); part(hi, k) = std::max(part(hi, k), part(q, k)); }
        if ((int)(*at[id])["parent"].num(0) != shared) shared = 0;
    }
    Json g = project::newEntity(proj, "cube");
    const int id = (int)g["id"].num();
    g.set("name", "Group " + std::to_string(id));
    g.set("visible", false);
    g.set("shadow", false);
    g.set("group", true);
    g.set("body", "none");
    M4 middle = M4::translate(V3((lo.x + hi.x) / 2, lo.y, (lo.z + hi.z) / 2));
    if (shared) { middle = inverse(frameInWorld(at, shared)) * middle; g.set("parent", shared); }
    g.set("pos", arr(placeOf(middle)));
    if (shared) g.set("rot", arr(eulerFrom(middle)));
    sceneJson().ref("entities").push(g);
    edit->addEntityJson(g);
    if (shared) edit->linkParent(id, shared);
    hangOn(top, id);
    select(id);
    snapshot();
}

void Editor::ungroupChosen() {
    if (play) return;
    std::vector<int> freed, gone;
    for (int id : chosenTop()) {
        std::vector<int> kids;
        int up = 0;
        bool shell = false;
        for (const Json& e : sceneJson()["entities"].items()) {
            if ((int)e["parent"].num(0) == id) kids.push_back((int)e["id"].num());
            if ((int)e["id"].num() == id) { up = (int)e["parent"].num(0); shell = e["group"].boolean(false); }
        }
        if (kids.empty()) continue;
        hangOn(kids, up);
        freed.insert(freed.end(), kids.begin(), kids.end());
        if (shell) gone.push_back(id);
    }
    if (freed.empty()) return;
    deleteThese(gone);
    selectThese(freed);
    snapshot();
}

// ---------------------------------------------------------------------------- arranging

/** Changes the chosen objects and tells the engine. */
void Editor::changeChosen(const std::vector<int>& ids, const std::function<void(Json&, int)>& f) {
    if (play) return;
    auto at = objects();
    for (size_t i = 0; i < ids.size(); i++) if (at.count(ids[i])) { f(*at[ids[i]], (int)i); edit->applyEntityJson(ids[i], *at[ids[i]]); }
    changes++;
    snapshot();
}

/** Moves an object in the world. */
void Editor::shiftWorld(Json& e, const M4& parentFrame, V3 by) {
    M4 turn = parentFrame;
    turn.m[12] = turn.m[13] = turn.m[14] = 0;
    e.set("pos", arr(v3(e["pos"]) + inverse(turn).dir(by)));
}

/** What an object takes in the world, with everything that hangs on it. */
bool Editor::boundsOf(int id, V3& lo, V3& hi) {
    std::vector<int> ids{id};
    auto& list = sceneJson()["entities"].items();
    for (size_t k = 0; k < ids.size() && k < 5000; k++) for (const Json& e : list) if ((int)e["parent"].num(0) == ids[k]) ids.push_back((int)e["id"].num());
    bool any = false;
    auto at = objects();
    for (int i : ids) {
        if (!at.count(i) || (ids.size() > 1 && (*at[i])["group"].boolean(false))) continue;
        const V3 a = edit->entityBoundsMin(i), b = edit->entityBoundsMax(i);
        if (!any) { lo = a; hi = b; any = true; continue; }
        lo = V3(std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z));
        hi = V3(std::max(hi.x, b.x), std::max(hi.y, b.y), std::max(hi.z, b.z));
    }
    return any;
}

/** Everything that belongs to these objects: what a ray that looks for the ground must not meet. */
std::set<int> Editor::withChildren(const std::vector<int>& ids) {
    std::unordered_map<int, std::vector<int>> kids;
    for (const Json& e : sceneJson()["entities"].items()) if (const int p = (int)e["parent"].num(0)) kids[p].push_back((int)e["id"].num());
    std::set<int> all(ids.begin(), ids.end());
    std::vector<int> open = ids;
    while (!open.empty()) { const int id = open.back(); open.pop_back(); for (int c : kids[id]) if (all.insert(c).second) open.push_back(c); }
    return all;
}

void Editor::toGround(const std::vector<int>& ids, bool step) {
    const std::set<int> own = withChildren(ids);
    auto at = objects();
    int found = 0;
    for (int id : ids) {
        V3 lo, hi, hit, n;
        if (!at.count(id) || !boundsOf(id, lo, hi)) continue;
        if (!edit->surface(V3((lo.x + hi.x) / 2, hi.y + 0.01f, (lo.z + hi.z) / 2), V3(0, -1, 0), own, hit, n)) continue;
        Json& e = *at[id];
        shiftWorld(e, frameInWorld(at, (int)e["parent"].num(0)), V3(0, hit.y - lo.y, 0));
        edit->applyEntityJson(id, e);
        found++;
    }
    if (!found) status(T("No ground was found below the object"));
    changes++;
    if (step) snapshot();
}

void Editor::lineUp(int axis, int where) {
    const auto ids = chosenTop();
    V3 a, b;
    if (ids.size() < 2 || !boundsOf(selected, a, b)) return;
    const auto edge = [&](V3 lo, V3 hi) { return where < 0 ? part(lo, axis) : where > 0 ? part(hi, axis) : (part(lo, axis) + part(hi, axis)) / 2; };
    const float to = edge(a, b);
    auto at = objects();
    changeChosen(ids, [&](Json& e, int i) {
        V3 lo, hi, by;
        if (ids[(size_t)i] == selected || !boundsOf(ids[(size_t)i], lo, hi)) return;
        part(by, axis) = to - edge(lo, hi);
        shiftWorld(e, frameInWorld(at, (int)e["parent"].num(0)), by);
    });
}

void Editor::evenGaps(int axis) {
    struct One { int id; float lo, hi; };
    std::vector<One> all;
    for (int id : chosenTop()) { V3 lo, hi; if (boundsOf(id, lo, hi)) all.push_back({id, part(lo, axis), part(hi, axis)}); }
    if (all.size() < 3) { status(T("Even spacing requires at least three objects")); return; }
    std::sort(all.begin(), all.end(), [](const One& a, const One& b) { return a.lo + a.hi < b.lo + b.hi; });
    float full = 0;
    for (const One& o : all) full += o.hi - o.lo;
    const float gap = (all.back().hi - all.front().lo - full) / (float)(all.size() - 1);
    float now = all.front().lo;
    std::map<int, float> by;
    for (const One& o : all) { by[o.id] = now - o.lo; now += o.hi - o.lo + gap; }
    std::vector<int> ids;
    for (auto& [id, d] : by) ids.push_back(id);
    auto at = objects();
    changeChosen(ids, [&](Json& e, int i) { V3 d; part(d, axis) = by[ids[(size_t)i]]; shiftWorld(e, frameInWorld(at, (int)e["parent"].num(0)), d); });
}

void Editor::rowOfCopies(int count, V3 step, V3 turn) {
    const auto top = chosenTop();
    if (top.empty() || play) return;
    const Json from = takeObjects(top, true);
    if ((size_t)count * from.size() > 19000) { status(T("The scene has reached the maximum number of objects")); return; }
    std::vector<int> all = top;
    for (int i = 1; i <= count; i++) for (int id : putObjects(from, [&](Json& e, bool first) {
        if (!first) return;
        e.set("pos", arr(v3(e["pos"]) + step * (float)i));
        e.set("rot", arr(v3(e["rot"]) + turn * (float)i));
    })) all.push_back(id);
    selectThese(all);
    snapshot();
}

/** Copies thrown around the object, each on the ground, turned and larger or smaller by chance. */
void Editor::scatterCopies(int count, float radius, bool turn, float least, float most, bool lean) {
    if (play || !selected) return;
    const Json from = takeObjects({selected}, false);
    if (!from.size() || (size_t)count * from.size() > 19000) { status(T("The scene has reached the maximum number of objects")); return; }
    V3 lo, hi;
    if (!boundsOf(selected, lo, hi)) return;
    const V3 mid = v3(from[0]["pos"]);
    const float below = mid.y - lo.y;                                      // from the bottom of the thing to its own point
    std::set<int> own = withChildren({selected});
    std::mt19937 rng((unsigned)(ImGui::GetTime() * 1000));
    std::uniform_real_distribution<float> any(0, 1);
    std::vector<V3> places;                                                // not on top of each other while there is room
    const float wide = std::max(0.05f, std::min(hi.x - lo.x, hi.z - lo.z) * 0.8f);
    for (int i = 0; i < count; i++) {
        V3 best;
        float room2 = -1;
        for (int tries = 0; tries < 12; tries++) {
            const float a = any(rng) * 6.2831853f, r = radius * std::sqrt(any(rng));
            const V3 p(mid.x + std::cos(a) * r, 0, mid.z + std::sin(a) * r);
            float nearest = 1e9f;
            for (const V3& q : places) nearest = std::min(nearest, std::hypot(p.x - q.x, p.z - q.z));
            if (nearest > room2) { room2 = nearest; best = p; }
            if (nearest > wide) break;
        }
        places.push_back(best);
    }
    std::vector<int> all;
    std::vector<std::pair<V3, V3>> ground;
    for (const V3& p : places) { V3 hit(p.x, lo.y, p.z), n(0, 1, 0); if (!edit->surface(V3(p.x, hi.y + 200, p.z), V3(0, -1, 0), own, hit, n, 1000)) hit.y = lo.y; ground.push_back({hit, n}); }
    for (auto& [hit, n] : ground) for (int id : putObjects(from, [&, hit = hit, n = n](Json& e, bool first) {
        if (!first) return;
        const float k = least + (most - least) * any(rng);
        V3 rot = v3(e["rot"]);
        if (turn) rot.y += any(rng) * 360;
        if (lean) { const V3 up = n.norm(); const M4 tilt = M4::rotate(V3(std::acos(std::clamp(up.y, -1.0f, 1.0f)) * 57.29578f, std::atan2(up.x, up.z) * 57.29578f, 0)) * M4::rotate(V3(0, -std::atan2(up.x, up.z) * 57.29578f, 0)); rot = eulerFrom(tilt * M4::rotate(rot)); }
        e.set("pos", arr(V3(hit.x, hit.y + below * k, hit.z)));
        e.set("rot", arr(rot));
        e.set("scale", arr(v3(e["scale"], 1) * k));
        e.remove("prefab");
    })) all.push_back(id);
    selectThese(all);
    snapshot();
    status(T("New objects: ") + std::to_string(all.size()));
}

void Editor::walkableLines(FrameData& fd) {
    Walkable& a = walkable;
    const double now = ImGui::GetTime();
    // looked at anew when the scene has changed, but not while something is being dragged
    const bool anew = a.seen != changes && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && now - a.at > 0.6;
    if (anew || (pivot() - a.from).len() > 8) {
        if (anew) { a.seen = changes; a.at = now; }
        a.from = pivot();
        a.border.clear(); a.ground.clear();
        edit->showWalkable(anew, a.from, 45, a.border, a.ground);
    }
    for (const auto& l : a.ground) { fd.lines.push_back(l); fd.lineColors.push_back({0.25f, 0.65f, 1, 0.45f}); }
    for (const auto& l : a.border) { fd.lines.push_back(l); fd.lineColors.push_back({0.35f, 0.8f, 1, 1}); }
}

/** The guard: its script becomes a file of the project, its numbers fields of the object. */
void Editor::addBot(Json& e) {
    if (!proj["scripts"].has("bot.vx")) {
        std::ifstream f("examples/scripts/bot.vx", std::ios::binary);
        const std::string code((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (code.empty()) { status(T("This installation is incomplete: a file is missing: ") + std::string("bot.vx")); return; }
        proj.ref("scripts").set("bot.vx", code);
        assetScanAt = -10;
    }
    e.set("script", "Bot");
    if (e["body"].str("none") == "none" || e["body"].str().empty()) e.set("body", "character");
    if (!e["props"].isObj()) e.set("props", Json::object());
    Json& p = e.ref("props");
    const std::pair<const char*, double> numbers[] = {{"health", 100}, {"speed", 2}, {"run_speed", 4.5}, {"sight", 14}, {"view_angle", 120}, {"hearing", 6}, {"attack_range", 1.8}, {"damage", 10}, {"patrol", 8}, {"flee_below", 20}};
    if (!p.has("target")) p.set("target", "Player");
    for (const auto& [n, v] : numbers) if (!p.has(n)) p.set(n, v);
    status(T("Bot added. Its settings are under Custom fields, its script is bot.vx"));
}

void Editor::strewBegin() {
    if (play || !selected) return;
    const auto top = chosenTop();
    V3 lo, hi;
    if (top.empty() || !boundsOf(top[0], lo, hi)) return;
    strew.from = Json::array();
    for (int id : top) strew.from.push(takeObjects({id}, false));
    strew.below = v3(strew.from[0][0]["pos"]).y - lo.y;
    strew.gap = std::clamp(std::max(hi.x - lo.x, hi.z - lo.z) * 1.35f, 0.1f, 50.0f);
    strew.without = withChildren(top);
    strew.made.clear();
    strew.group = 0;
    strew.scene = sceneName;
    strew.on = true;
    terrainTool = 0;
}

/** The brush that paints copies, in the scene view. true: the mouse belongs to it. */
bool Editor::strewBrush(float mx, float my, float vw, float vh, bool hovered) {
    brushRing.clear();
    if (play || strew.scene != sceneName) { strew.on = strew.busy = false; return false; }
    const ImGuiIO& io = ImGui::GetIO();
    if (hovered && !io.WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket)) strew.radius = std::max(0.2f, strew.radius / 1.15f);
        if (ImGui::IsKeyPressed(ImGuiKey_RightBracket)) strew.radius = std::min(100.0f, strew.radius * 1.15f);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { strew.on = false; }
    }
    V3 o, d, hit, n(0, 1, 0);
    mouseRay(mx, my, vw, vh, o, d);
    const bool found = hovered && edit->surface(o, d, strew.without, hit, n);
    const bool erase = io.KeyCtrl;
    if (found) for (int i = 0; i < 48; i++) {
        V3 p[2];
        for (int k = 0; k < 2; k++) { const float a = 6.2831853f * (float)(i + k) / 48; p[k] = hit + V3(std::cos(a) * strew.radius, 0.06f, std::sin(a) * strew.radius); }
        brushRing.push_back({p[0], p[1]});
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || shell.fingers >= 2) {
        if (strew.busy && strew.changed) snapshot();
        strew.busy = strew.changed = false;
        return found && !io.KeyAlt;
    }
    if (!strew.busy) { if (!found || io.KeyAlt || !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return found && !io.KeyAlt; strew.busy = true; }
    if (!found) return true;
    // somebody may have undone or deleted some of them
    const auto at = objects();
    std::erase_if(strew.made, [&](const auto& m) { return !at.count(m.first); });
    if (strew.group && !at.count(strew.group)) strew.group = 0;
    if (erase) {
        std::vector<int> gone;
        std::erase_if(strew.made, [&](const auto& m) { if (std::hypot(m.second.x - hit.x, m.second.z - hit.z) > strew.radius) return false; gone.push_back(m.first); return true; });
        if (gone.empty()) return true;
        std::set<int> all = withChildren(gone);
        edit->removeEntities(std::vector<int>(all.begin(), all.end()));
        auto& list = sceneJson().ref("entities").items();
        std::erase_if(list, [&](const Json& e) { return all.count((int)e["id"].num()) > 0; });
        changes++;
        strew.changed = true;
        return true;
    }
    static std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<float> any(0, 1);
    for (int tries = 0; tries < 6; tries++) {
        const float a = any(rng) * 6.2831853f, r = strew.radius * std::sqrt(any(rng));
        V3 p(hit.x + std::cos(a) * r, 0, hit.z + std::sin(a) * r), ground, up(0, 1, 0);
        if (std::any_of(strew.made.begin(), strew.made.end(), [&](const auto& m) { return std::hypot(m.second.x - p.x, m.second.z - p.z) < strew.gap; })) continue;
        const float high = strew.radius * 2 + 2;
        if (!edit->surface(V3(p.x, hit.y + high, p.z), V3(0, -1, 0), strew.without, ground, up, high * 2)) continue;
        if (up.y < 0.35f) continue;                                          // a wall
        if (!strew.group) {
            Json g = project::newEntity(proj, "cube");
            strew.group = (int)g["id"].num();
            g.set("name", "Group " + std::to_string(strew.group));
            g.set("visible", false); g.set("shadow", false); g.set("group", true); g.set("body", "none"); g.set("pos", arr(V3()));
            sceneJson().ref("entities").push(g);
            edit->addEntityJson(g);
        }
        const Json& from = strew.from[(int)(any(rng) * 0.9999f * (float)strew.from.size())];
        const float k = strew.size[0] + (strew.size[1] - strew.size[0]) * any(rng);
        for (int id : putObjects(from, [&](Json& e, bool first) {
            if (!first) return;
            V3 rot = v3(e["rot"]);
            if (strew.turn) rot.y += any(rng) * 360;
            if (strew.lean) { const float w = std::atan2(up.x, up.z) * 57.29578f; rot = eulerFrom(M4::rotate(V3(std::acos(std::clamp(up.y, -1.0f, 1.0f)) * 57.29578f, w, 0)) * M4::rotate(V3(0, -w, 0)) * M4::rotate(rot)); }
            e.set("pos", arr(V3(ground.x, ground.y + strew.below * k, ground.z)));
            e.set("rot", arr(rot));
            e.set("scale", arr(v3(e["scale"], 1) * k));
            e.set("parent", strew.group);
            e.remove("prefab");
        })) { strew.made.push_back({id, V3(p.x, 0, p.z)}); for (int c : withChildren({id})) strew.without.insert(c); strew.changed = true; }
    }
    return true;
}

void Editor::arrangeWindow() {
    if (!showArrange && !shell.phone) return;
    if (shell.phone) { if (!panel("Arrange")) { ImGui::End(); return; } }              // a sheet beside the scene
    else {
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.6f, vp->Pos.y + vp->Size.y * 0.14f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints(ImVec2(330, 0), ImVec2(430, vp->Size.y * 0.9f));
        if (!ImGui::Begin("Arrange", &showArrange, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking)) { ImGui::End(); return; }
    }
    const int n = (int)chosenTop().size();
    const float w = shell.phone ? ImGui::GetContentRegionAvail().x : 330, third = (w - 16) / 3;
    const bool small = w < 330;
    if (small) ImGui::PushFont(nullptr, 13);
    if (!n) ImGui::TextDisabled("Select an object first");
    else ImGui::TextDisabled("Selected objects: %d", n);
    ImGui::BeginDisabled(!n || play);
    if (ImGui::Button("Snap to ground", ImVec2(shell.phone ? w * 0.4f : (w - 8) / 2, 0))) toGround(chosenTop());
    ImGui::SameLine(0, 8);
    if (ImGui::Button("Group", ImVec2(shell.phone ? w * 0.27f : 94, 0))) groupChosen();
    ImGui::SameLine(0, 8);
    if (ImGui::Button("Ungroup", ImVec2(shell.phone ? w * 0.33f - 16 : (w - 8) / 2 - 78, 0))) ungroupChosen();
    ImGui::SeparatorText(T("Align to the last selected object"));
    ImGui::BeginDisabled(n < 2);
    static const char* const axes[] = {"X", "Y", "Z"};
    const float each = (w - 26 - 12) / 4;
    for (int a = 0; a < 3; a++) {
        ImGui::PushID(a);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(axes[a]);
        const char* const to[] = {"Minimum", "Middle", "Maximum"};
        for (int k = 0; k < 3; k++) { ImGui::SameLine(k ? 0 : 26, 4); if (ImGui::Button(L(to[k]), ImVec2(shell.phone ? each : 80, 0))) lineUp(a, k - 1); }
        ImGui::SameLine(0, 4);
        if (ImGui::Button("Distribute", ImVec2(shell.phone ? each : 90, 0))) evenGaps(a);
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    ImGui::SeparatorText(T("Batch operations"));
    if (ImGui::Button("Select similar", ImVec2((w - 8) / 2, 0))) selectAlike();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Selects all objects with the same model, or with the same shape and material");
    ImGui::SameLine(0, 8);
    ImGui::BeginDisabled(also.empty());
    if (ImGui::Button("Copy appearance", ImVec2((w - 8) / 2, 0))) giveLook();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Applies the shape, model and material of the last selected object to the whole selection. Position and size are not changed");
    ImGui::EndDisabled();
    static std::string called;
    ImGui::SetNextItemWidth(w - 118);
    const bool enter = ImGui::InputTextWithHint("##called", "Name", &called, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine(0, 8);
    if (ImGui::Button("Rename all", ImVec2(110, 0)) || enter) nameMany(called);
    ImGui::SeparatorText(T("Copies"));
    static int kind = 0;
    static float step[3] = {2, 0, 0}, gap[3] = {2, 2, 2}, turn[3] = {0, 0, 0}, around = 5;
    static int count = 5, sides[3] = {5, 1, 5};
    static bool facing = true;
    const char* const kinds[] = {"Row", "Grid", "Circle", "Mirror copy"};
    for (int i = 0; i < 4; i++) { if (i && !(shell.phone && i == 2)) ImGui::SameLine(0, 10); if (ImGui::RadioButton(L(kinds[i]), kind == i)) kind = i; }
    if (kind == 0 || kind == 2) { ImGui::SetNextItemWidth(w - 110); ImGui::SliderInt("Copies##row", &count, 1, 100); }
    if (kind == 1) { ImGui::SetNextItemWidth(w - 110); if (ImGui::DragInt3(L("Positions"), sides, 0.1f, 1, 100)) for (int& k : sides) k = std::clamp(k, 1, 100); }
    if (kind < 2) { ImGui::SetNextItemWidth(w - 110); ImGui::DragFloat3(L("Step"), kind ? gap : step, 0.05f, 0, 0, "%.2f"); }
    if (kind == 0) { ImGui::SetNextItemWidth(w - 110); ImGui::DragFloat3(L("Rotation per copy"), turn, 0.5f, 0, 0, "%.0f°"); }
    if (kind == 2) { ImGui::SetNextItemWidth(w - 110); ImGui::DragFloat("Radius##circle", &around, 0.05f, 0.1f, 1000, "%.2f m"); ImGui::Checkbox("Rotate along the circle", &facing); }
    if (kind == 3) {
        if (ImGui::Button("Left–right (X)", ImVec2((w - 8) / 2, 0))) mirrorCopies(0);
        ImGui::SameLine(0, 8);
        if (ImGui::Button("Front–back (Z)", ImVec2((w - 8) / 2, 0))) mirrorCopies(2);
        ImGui::PushTextWrapPos(w);
        ImGui::TextDisabled("Creates copies mirrored across the centre of the scene");
        ImGui::PopTextWrapPos();
    } else if (ImGui::Button("Create copies", ImVec2(w, 0))) {
        if (kind == 0) rowOfCopies(count, V3(step[0], step[1], step[2]), V3(turn[0], turn[1], turn[2]));
        else if (kind == 1) gridOfCopies(sides[0], sides[1], sides[2], V3(gap[0], gap[1], gap[2]));
        else circleOfCopies(count + 1, around, facing);
    }
    ImGui::SeparatorText(T("Scatter copies on the ground"));
    static int many = 20;
    static float radius = 10, size[2] = {0.8f, 1.2f};
    static bool spin = true, lean = false;
    ImGui::SetNextItemWidth(w - 110); ImGui::SliderInt("Copies##scatter", &many, 1, 500, "%d", ImGuiSliderFlags_Logarithmic);
    ImGui::SetNextItemWidth(w - 110); ImGui::SliderFloat("Radius", &radius, 0.5f, 200, "%.1f m", ImGuiSliderFlags_Logarithmic);
    ImGui::SetNextItemWidth(w - 110); ImGui::DragFloatRange2(L("Size"), &size[0], &size[1], 0.01f, 0.05f, 10, "%.2f", "%.2f");
    ImGui::Checkbox("Random rotation", &spin);
    if (!shell.phone) ImGui::SameLine();
    ImGui::Checkbox("Align to surface", &lean);
    if (ImGui::Button("Scatter", ImVec2(w, 0))) scatterCopies(many, radius, spin, size[0], size[1], lean);
    ImGui::SeparatorText(T("Object brush"));
    if (ImGui::Checkbox("Paint copies in the scene", &strew.on) && strew.on) { strew.on = false; strewBegin(); }
    if (strew.on) {
        ImGui::SetNextItemWidth(w - 110); ImGui::SliderFloat("Radius##strew", &strew.radius, 0.2f, 100, "%.1f m", ImGuiSliderFlags_Logarithmic);
        ImGui::SetNextItemWidth(w - 110); ImGui::SliderFloat("Spacing", &strew.gap, 0.05f, 50, "%.2f m", ImGuiSliderFlags_Logarithmic);
        ImGui::SetNextItemWidth(w - 110); ImGui::DragFloatRange2(L("Size##strew"), &strew.size[0], &strew.size[1], 0.01f, 0.05f, 10, "%.2f", "%.2f");
        ImGui::Checkbox("Random rotation##strew", &strew.turn);
        if (!shell.phone) ImGui::SameLine();
        ImGui::Checkbox("Align to surface##strew", &strew.lean);
    }
    ImGui::PushTextWrapPos(w);
    ImGui::TextDisabled("Drag over the scene to place copies of the selected objects. Ctrl: erase, [ and ]: brush size, Esc: exit");
    ImGui::PopTextWrapPos();
    ImGui::SeparatorText(T("Random"));
    static std::mt19937 rng(7);
    std::uniform_real_distribution<float> any(0, 1);
    if (ImGui::Button("Rotation", ImVec2(third, 0))) changeChosen(chosenTop(), [&](Json& e, int) { V3 r = v3(e["rot"]); r.y = any(rng) * 360; e.set("rot", arr(r)); });
    ImGui::SameLine(0, 8);
    if (ImGui::Button("Size##chance", ImVec2(third, 0))) changeChosen(chosenTop(), [&](Json& e, int) { e.set("scale", arr(v3(e["scale"], 1) * (0.8f + 0.45f * any(rng)))); });
    ImGui::SameLine(0, 8);
    if (ImGui::Button("Brightness", ImVec2(third, 0))) changeChosen(chosenTop(), [&](Json& e, int) {
        unsigned c = 0;
        const std::string s = e["color"].str("#e0e0e0");
        if (s.size() < 7 || sscanf(s.c_str() + 1, "%6x", &c) != 1) return;
        const float k = 0.82f + 0.3f * any(rng);
        char b[16];
        snprintf(b, sizeof b, "#%02x%02x%02x", std::min(255, (int)((float)(c >> 16 & 255) * k)), std::min(255, (int)((float)(c >> 8 & 255) * k)), std::min(255, (int)((float)(c & 255) * k)));
        e.set("color", b + (s.size() > 7 ? s.substr(7) : ""));
    });
    ImGui::EndDisabled();
    if (small) ImGui::PopFont();
    ImGui::End();
}

// ---------------------------------------------------------------------------- the others follow when one is dragged

void Editor::matesBegin() {
    mates.clear();
    if (also.empty()) return;
    const auto top = chosenTop();
    if (std::find(top.begin(), top.end(), selected) == top.end()) return;
    auto at = objects();
    const Json& me = *at[selected];
    mateParent = frameInWorld(at, (int)me["parent"].num(0));
    mateStart = me;
    for (int id : top) if (id != selected) mates.push_back({id, *at[id], frameInWorld(at, id), frameInWorld(at, (int)(*at[id])["parent"].num(0))});
}

void Editor::matesFollow() {
    if (mates.empty()) return;
    Json* me = selEntity();
    if (!me) return;
    const M4 move = mateParent * frameOf(*me) * inverse(frameOf(mateStart)) * inverse(mateParent);
    const V3 a = v3(mateStart["scale"], 1), b = v3((*me)["scale"], 1), k(a.x ? b.x / a.x : 1, a.y ? b.y / a.y : 1, a.z ? b.z / a.z : 1), c = placeOf(mateParent * frameOf(mateStart));
    auto at = objects();
    for (const Mate& m : mates) {
        if (!at.count(m.id)) continue;
        M4 w = m.place;
        const V3 p = placeOf(w);
        w.m[12] = c.x + (p.x - c.x) * k.x; w.m[13] = c.y + (p.y - c.y) * k.y; w.m[14] = c.z + (p.z - c.z) * k.z;
        const M4 local = inverse(m.parent) * move * w;
        Json& e = *at[m.id];
        e.set("pos", arr(placeOf(local)));
        e.set("rot", arr(eulerFrom(local)));
        const V3 s = v3(m.start["scale"], 1);
        e.set("scale", arr(V3(s.x * k.x, s.y * k.y, s.z * k.z)));
        edit->applyEntityJson(m.id, e);
    }
}

/** What was changed on one object in the Inspector goes to the other chosen ones: only the fields that changed, of places and sizes only the numbers. */
void Editor::sameForOthers(const Json& before, const Json& now) {
    if (also.empty()) return;
    std::vector<std::string> gone;
    for (auto& [k, v] : before.fields()) if (!now.has(k)) gone.push_back(k);
    std::vector<int> ids = chosen();
    ids.erase(ids.begin());
    auto at = objects();
    for (int id : ids) {
        if (!at.count(id)) continue;
        Json& e = *at[id];
        for (auto& [k, v] : now.fields()) {
            if (k == "id" || k == "name" || k == "parent" || k == "parent_bone" || k == "model" || k == "group") continue;
            const Json& was = before[k];
            if (before.has(k) && equal(was, v)) continue;
            if ((k == "pos" || k == "rot" || k == "scale") && was.size() == 3 && v.size() == 3 && e[k].size() == 3) {
                Json a = Json::array();
                for (int i = 0; i < 3; i++) a.push(was[i].num() == v[i].num() ? e[k][i].num() : v[i].num());
                e.set(k, a);
            } else e.set(k, v);
        }
        for (const std::string& k : gone) if (k != "parent" && k != "parent_bone") e.remove(k);
        edit->applyEntityJson(id, e);
    }
}

// ---------------------------------------------------------------------------- hiding, locking, views, keys

void Editor::hideChosen() {
    const auto ids = chosen();
    if (ids.empty()) return;
    auto at = objects();
    // a group is hidden with what is in it
    std::vector<int> all;
    for (int id : withChildren(ids)) if (at.count(id) && !(*at[id])["group"].boolean(false) && (*at[id])["light"].str().empty()) all.push_back(id);
    bool anySeen = false;
    for (int id : all) anySeen |= (*at[id])["visible"].boolean(true);
    changeChosen(all, [&](Json& e, int) { e.set("visible", !anySeen); });
}

void Editor::lockChosen() {
    auto at = objects();
    bool open = false;
    for (int id : chosen()) open |= at.count(id) && !(*at[id])["locked"].boolean(false);
    changeChosen(chosen(), [&](Json& e, int) { if (open) e.set("locked", true); else e.remove("locked"); });
    status(open ? T("Locked: the object cannot be selected in the scene") : T("Unlocked"));
}

std::set<int> Editor::lockedOnes() {
    std::set<int> out;
    for (const Json& e : sceneJson()["entities"].items()) if (e["locked"].boolean(false)) out.insert((int)e["id"].num());
    return out;
}

void Editor::lookFrom(float y, float p) { const V3 at = pivot(); yaw = y; pitch = p; camEye = at - camFwd() * pivotDist; }

void Editor::keepView(int n) {
    Json v = Json::array();
    for (float x : {camEye.x, camEye.y, camEye.z, yaw, pitch, pivotDist}) v.push((double)x);
    sceneJson().ref("views").set(std::to_string(n), v);
    snapshot();
    status(T("View saved. Shortcut: ") + std::to_string(n));
}

void Editor::goToView(int n) {
    const Json& v = sceneJson()["views"][std::to_string(n)];
    if (v.size() != 6) return;
    camEye = V3((float)v[0].num(), (float)v[1].num(), (float)v[2].num());
    yaw = (float)v[3].num(); pitch = (float)v[4].num(); pivotDist = std::clamp((float)v[5].num(), 0.5f, 600.0f);
}

/** Keys for objects: in the scene and in the hierarchy. */
void Editor::objectKeys(bool scene) {
    if (ImGui::GetIO().WantTextInput || play) return;
    if (pressed("copy")) copyChosen();
    if (pressed("cut")) { copyChosen(); deleteThese(chosen()); }
    if (pressed("paste")) pasteObjects();
    if (pressed("delete")) deleteThese(chosen());
    if (pressed("all")) { std::vector<int> ids; for (const Json& e : sceneJson()["entities"].items()) if (!e["locked"].boolean(false)) ids.push_back((int)e["id"].num()); selectThese(ids); }
    if (pressed("group")) groupChosen();
    if (pressed("ungroup")) ungroupChosen();
    if (pressed("hide")) hideChosen();
    if (pressed("lock")) lockChosen();
    if (pressed("ground") && selected && !filmOn()) toGround(chosenTop());
    if (pressed("arrange")) showArrange = !showArrange;
    if (pressed("focus") && selected) focusSelected();
    if (pressed("rename") && selected) if (Json* e = selEntity()) { renameId = selected; renameBuf = (*e)["name"].str(); reveal = selected; }
    if (!scene) return;
    if (pressed("hand")) gizmoMode = 0;
    if (pressed("move")) gizmoMode = 1;
    if (pressed("rotate")) gizmoMode = 2;
    if (pressed("scale")) gizmoMode = 3;
    if (pressed("handles")) gizmoMode = 4;
    if (pressed("front")) lookFrom(3.1415927f, 0);
    if (pressed("side")) lookFrom(-1.5707963f, 0);
    if (pressed("top")) lookFrom(3.1415927f, -1.55f);
    if (choosingKey) return;
    for (int n = 1; n <= 9; n++) {
        const ImGuiKey k = (ImGuiKey)(ImGuiKey_0 + n);
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | k)) keepView(n);
        else if (ImGui::IsKeyChordPressed(k)) goToView(n);
    }
}

// ---------------------------------------------------------------------------- steps

/** What has to be put in to come from one text to another: the same beginning, the same end, and what is between them. */
Editor::Change Editor::stepTo(const std::string& from, const std::string& to) {
    const size_t least = std::min(from.size(), to.size());
    Change s;
    while (s.head < least && from[s.head] == to[s.head]) s.head++;
    while (s.tail < least - s.head && from[from.size() - 1 - s.tail] == to[to.size() - 1 - s.tail]) s.tail++;
    s.middle = to.substr(s.head, to.size() - s.head - s.tail);
    return s;
}
std::string Editor::taken(const std::string& from, const Change& s) { return from.substr(0, s.head) + s.middle + from.substr(from.size() - s.tail); }

/** The scene after a step back or forward: only the objects that are different are made again. */
void Editor::refresh(const Json& was) {
    const Json &sa = was["scenes"][sceneName], &sb = proj["scenes"][sceneName], &a = sa["entities"], &b = sb["entities"];
    bool all = !a.isArr() || !b.isArr() || !equal(sa["environment"], sb["environment"]);
    for (const char* k : {"assets", "materials", "settings"}) all = all || !equal(was[k], proj[k]);
    if (all) { rebuild(); return; }
    std::unordered_map<int, const Json*> before;
    for (const Json& e : a.items()) before[(int)e["id"].num()] = &e;
    std::vector<int> gone;
    std::vector<const Json*> fresh;
    std::set<int> made;
    for (const Json& e : b.items()) {
        const int id = (int)e["id"].num();
        const auto it = before.find(id);
        if (it != before.end()) { const bool same = equal(*it->second, e); before.erase(it); if (same) continue; gone.push_back(id); }
        fresh.push_back(&e);
        made.insert(id);
    }
    for (auto& [id, t] : before) gone.push_back(id);
    edit->removeEntities(gone);
    for (const Json* e : fresh) edit->addEntityJson(*e);
    for (const Json& e : b.items()) if (const int p = (int)e["parent"].num(0); p && (made.count(p) || made.count((int)e["id"].num()))) edit->linkParent((int)e["id"].num(), p);
    changes++;
    edit->setSelected(selected, also);
}

}  // namespace vxe
