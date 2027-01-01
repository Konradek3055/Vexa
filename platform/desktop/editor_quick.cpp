// Two short ways: the light of the scene in one small window, and a box that finds everything (Ctrl+K).
#include "editor.h"
#include "editor_rows.h"

#include <algorithm>
#include <cmath>

#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include "editor_film.h"
#include "editor_settings.h"
#include "settings.h"

#include "lang.h"
#include "shortcuts.h"

namespace vxe {

namespace {

/** The hour at which the sun stands there, on its way over the sky (the way back of hour() of the scripts). */
double hourOf(const V3& sun) { const double w = std::atan2(-std::sqrt((double)(sun.y * sun.y + sun.z * sun.z)) * (sun.y > 0 ? 1 : -1), -(double)sun.x); const double h = 6 + w / 3.141592653589793 * 12; return h < 0 ? h + 24 : h; }
Json sunAt(double hour) {
    const double w = (hour - 6) / 12 * 3.141592653589793, top = 1.0471975512;
    Json a = Json::array();
    for (const double v : {-std::cos(w), -std::sin(w) * std::sin(top), -std::sin(w) * std::cos(top)}) a.push(std::round(v * 1000) / 1000);
    return a;
}

struct Weather { const char* name; double hour, clouds, dust, haze, rain, wet, power; ImU32 top, low; };
const Weather WEATHER[] = {
    {"Morning", 7.1, 0.25, 1.6, 0.006, 0, 0, 1, IM_COL32(92, 122, 176, 255), IM_COL32(246, 190, 140, 255)},
    {"Noon", 12.0, 0.3, 1, 0, 0, 0, 1, IM_COL32(52, 110, 190, 255), IM_COL32(170, 208, 238, 255)},
    {"Evening", 17.6, 0.4, 2.2, 0.004, 0, 0, 1, IM_COL32(84, 78, 130, 255), IM_COL32(250, 140, 72, 255)},
    {"Night", 22.5, 0.2, 1, 0, 0, 0, 1, IM_COL32(8, 10, 24, 255), IM_COL32(28, 36, 62, 255)},
    {"Fog", 8.6, 0.55, 3, 0.045, 0, 0.25, 0.9, IM_COL32(140, 150, 160, 255), IM_COL32(196, 202, 206, 255)},
    {"Rain", 14.0, 0.85, 2, 0.010, 0.55, 0.8, 0.75, IM_COL32(76, 86, 100, 255), IM_COL32(134, 146, 158, 255)},
    {"Storm", 16.8, 1.0, 3, 0.020, 1.0, 1.0, 0.5, IM_COL32(32, 38, 50, 255), IM_COL32(84, 94, 108, 255)},
    {"After rain", 17.2, 0.45, 1.4, 0.004, 0, 0.85, 1, IM_COL32(70, 96, 146, 255), IM_COL32(248, 176, 116, 255)},
};

std::string low(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }

}  // namespace

/** Time of the day and weather, for what is changed all the time while a scene is made. True: something was changed. */
bool Editor::lightPanel() {
    Json& env = sceneJson().ref("environment");
    bool ch = false;
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float each = shell.phone ? 92 : 104, h = 46;
    for (int i = 0; i < IM_ARRAYSIZE(WEATHER); i++) {
        const Weather& w = WEATHER[i];
        if (i % 4) ImGui::SameLine(0, 6);
        const ImVec2 p = ImGui::GetCursorScreenPos(), q(p.x + each, p.y + h);
        ImGui::PushID(i);
        const bool hit = ImGui::InvisibleButton("##w", ImVec2(each, h));
        ImGui::PopID();
        const bool hot = ImGui::IsItemHovered();
        d->AddRectFilled(p, ImVec2(q.x, p.y + 12), w.top, 7, ImDrawFlags_RoundCornersTop);
        d->AddRectFilledMultiColor(ImVec2(p.x, p.y + 7), ImVec2(q.x, q.y - 7), w.top, w.top, w.low, w.low);
        d->AddRectFilled(ImVec2(p.x, q.y - 9), q, w.low, 7, ImDrawFlags_RoundCornersBottom);
        d->AddRectFilledMultiColor(ImVec2(p.x, q.y - 30), ImVec2(q.x, q.y - 7), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 105), IM_COL32(0, 0, 0, 105));
        d->AddRectFilled(ImVec2(p.x, q.y - 7), q, IM_COL32(0, 0, 0, 105), 7, ImDrawFlags_RoundCornersBottom);
        if (hot) d->AddRect(p, q, accent32(), 7, 0, 1.6f);
        const char* t = T(w.name);
        d->AddText(ImGui::GetFont(), 13, ImVec2(p.x + 8, q.y - 21), IM_COL32(0, 0, 0, 150), t);
        d->AddText(ImGui::GetFont(), 13, ImVec2(p.x + 7, q.y - 22), IM_COL32_WHITE, t);
        if (!hit) continue;
        env.set("real_sky", true); env.remove("sky_picture");
        env.set("sun", sunAt(w.hour));
        env.set("clouds", w.clouds); env.set("dust", w.dust); env.set("haze", w.haze); env.set("rain", w.rain); env.set("wet", w.wet); env.set("sun_power", w.power);
        if (env["auto_exposure"].num(0) < 0.4) env.set("auto_exposure", 0.5);
        if ((!env.has("fog") || env["fog"].isArr()) && env["fog"][2].num(150) < 500) { Json f = Json::array(); f.push(env["fog"][0].str("#cfe6f5")); f.push(80.0); f.push(600.0); env.set("fog", f); }       // the haze does what fog did
        ch = true;
    }
    ImGui::Dummy(ImVec2(0, 4));
    const float before = labelWidth;
    labelWidth = std::clamp(ImGui::CalcTextSize(T("Surface wetness")).x + 20, 118.0f, 180.0f);
    const Json sun = env["sun"];
    const V3 dir = sun.isArr() && sun.size() == 3 ? V3((float)sun[0].num(), (float)sun[1].num(), (float)sun[2].num()).norm() : V3(-0.5f, -1, -0.35f).norm();
    float hour = (float)hourOf(dir);
    char text[16];
    snprintf(text, sizeof text, "%02d:%02d", (int)hour % 24, (int)((hour - std::floor(hour)) * 60));
    const auto name = [&](const char* t) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(T(t)); ImGui::SameLine(labelWidth); ImGui::SetNextItemWidth(each * 4 + 18 - labelWidth); };
    name("Time of day");
    if (ImGui::SliderFloat("##hour", &hour, 0, 24, text)) { env.set("sun", sunAt(hour)); ch = true; }
    static const char* const names[] = {"Clouds", "Rain", "Surface wetness", "Haze"};
    static const char* const fields[] = {"clouds", "rain", "wet", "haze"};
    for (int i = 0; i < 4; i++) {
        float v = (float)env[fields[i]].num(0);
        name(names[i]);
        ImGui::PushID(i);
        if (ImGui::SliderFloat("##v", &v, 0, i == 3 ? 0.1f : 1.0f, i == 3 ? "%.3f" : "%.2f")) { env.set(fields[i], std::round((double)v * 1000) / 1000); ch = true; }
        ImGui::PopID();
    }
    labelWidth = before;
    if (ch && !play) { rebuild(); dirty = true; setTitle(); }
    keepWhenIdle(ch);
    return ch;
}

/** Everything that can be done, opened or found, by its name. */
void Editor::finder() {
    const bool opened = wantFinder;
    if (wantFinder) { wantFinder = false; findText.clear(); findAt = 0; ImGui::OpenPopup("##finder"); }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float width = std::min(620.0f, vp->Size.x - 40);
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.16f), ImGuiCond_Always, ImVec2(0.5f, 0));
    ImGui::SetNextWindowSize(ImVec2(width, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 12));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 11);
    if (!ImGui::BeginPopup("##finder", ImGuiWindowFlags_NoMove)) { ImGui::PopStyleVar(2); return; }
    struct Found { std::string name, kind, icon; std::function<void()> go; std::string more; };           // more: words that find it too, without being shown
    static std::vector<Found> all, inText;                          // made when the box opens; what stands in the scripts, when the text changes
    static std::string textOf;
    if (opened) { all.clear(); inText.clear(); textOf.clear(); }
    if (opened) {
    const auto act = [&](const char* icon, const char* n, std::function<void()> go, const char* key = "") { all.push_back({T(n), *key ? key : T("Action"), icon, std::move(go)}); };
    const auto page = [&](const char* n, int which) { act("sliders", n, [this, which] { settingsPage->open(which); showSettings = true; }, T("Settings")); };
    if (!filmOn()) act("play", play ? "Stop the game" : "Run the game", [this] { if (play) stopPlay(); else startPlay(); }, keysOf("play"));
    act("save", "Save", [this] { if (!path.empty()) saveProject(path); }, keysOf("save"));
    act("undo", "Undo", [this] { doUndo(); }, keysOf("undo"));
    act("redo", "Redo", [this] { doRedo(); }, keysOf("redo"));
    if (!filmOn()) act("play", "Export the game", [this] { showBuild = true; });
    act("scene", "All projects", [this] { leave(); });
    act("scene", filmOn() ? "Convert to game" : "Convert to film", [this] { askOtherKind = true; });
    if (!filmOn()) act("cube", "Tutorial: first game", [this] { startLesson(0); });
    else act("cube", "Tutorial: first film", [this] { startLesson(1); });
    if (filmOn()) act("scene", "Render video", [this] { room->showRender = true; });
    if (!shell.phone) {
        act("image", T("Save scene image"), [this] { wantShot = true; }, keysOf("picture"));
        act("scene", "Reset window layout", [this] { resetLayout(); });
    }
    act("grid", showGrid ? "Hide the grid" : "Show the grid", [this] { showGrid = !showGrid; });
    act("plane", walkable.on ? "Hide walkable area" : "Show walkable area", [this] { walkable.on = !walkable.on; walkable.seen = -1; });
    act("cube", showColliders ? "Hide colliders and lights" : "Show colliders and lights", [this] { showColliders = !showColliders; });
    if (!play) {
        act("grid", "Arrange", [this] { showArrange = true; }, keysOf("arrange"));
        act("console", "Validate scene", [this] { showCheck = true; checkedAt = -1; });
        if (selected) {
            act("cube", "Select similar", [this] { selectAlike(); });
            act("cube", "Snap to ground", [this] { toGround(chosenTop()); }, keysOf("ground"));
            act("folder", "Group", [this] { groupChosen(); }, keysOf("group"));
            act("cube", "Copy", [this] { copyChosen(); }, keysOf("copy"));
            act("lock", "Toggle lock", [this] { lockChosen(); }, keysOf("lock"));
        }
        act("cube", "Paste", [this] { pasteObjects(); }, keysOf("paste"));
        static const char* const shapes[] = {"cube", "sphere", "plane", "cylinder", "cone", "pyramid", "capsule", "torus"};
        static const char* const called[] = {"Cube", "Sphere", "Plane", "Cylinder", "Cone", "Pyramid", "Capsule", "Torus"};
        for (int i = 0; i < 8; i++) all.push_back({T(called[i]), T("New object"), "plus", [this, i] { Json e = project::newEntity(proj, shapes[i]); e.set("name", std::string(called[i]) + " " + std::to_string((int)e["id"].num())); addEntity(e); }});
        for (int i = 0; i < 9; i++) all.push_back({T(EFFECT_NAMES[i]), T("Effect"), "effect", [this, i] { addEntity(project::newEffect(proj, EFFECTS[i])); }});
        act("model", "Terrain", [this] { newTerrain(); }, T("New object"));
        act("model", "Water", [this] { newWater(); }, T("New object"));
        act("model", "Decal", [this] { newDecal(); }, T("New object"));
        for (int i = 0; i < IM_ARRAYSIZE(WEATHER); i++) all.push_back({T(WEATHER[i].name), T("Lighting and weather"), "light", [this, i] {
            const Weather& w = WEATHER[i];
            Json& env = sceneJson().ref("environment");
            env.set("real_sky", true); env.remove("sky_picture"); env.set("sun", sunAt(w.hour));
            env.set("clouds", w.clouds); env.set("dust", w.dust); env.set("haze", w.haze); env.set("rain", w.rain); env.set("wet", w.wet); env.set("sun_power", w.power);
            if (env["auto_exposure"].num(0) < 0.4) env.set("auto_exposure", 0.5);
            rebuild(); snapshot();
        }});
    }
    page("General", SettingsPage::General); page("Graphics", SettingsPage::Graphics); page("Scene", SettingsPage::Scene); page("Scripts", SettingsPage::Scripts); page("Keyboard and mouse", SettingsPage::Keys); page("Asset library", SettingsPage::Library); page("Signing", SettingsPage::Signing);
    for (const char* w : {"Hierarchy", "Inspector", "World", "Project", "Console", "Scripts", "Animation", "Graphs", "Profiler"}) if (!filmOn() || (strcmp(w, "Scripts") && strcmp(w, "Animation") && strcmp(w, "Graphs") && strcmp(w, "Profiler")))
        act("scene", w, [this, w] { if (shell.phone) sheet = w; else ImGui::SetWindowFocus(W(w)); }, T("Window"));
    // objects by their name, and by what they are made of: shape, model, tag, body, pictures, scripts
    const auto words = [](const Json& e) {
        std::string w;
        for (auto& [k, v] : e.fields()) if (k != "name") {
            if (v.isStr() && v.str().size() < 200 && v.str()[0] != '#') w += low(v.str()) + " ";
            else if (v.isArr()) for (const Json& x : v.items()) { const std::string t = x.isStr() ? x.str() : x["class"].str(); if (!t.empty() && t[0] != '#') w += low(t) + " "; }
        }
        return w;
    };
    for (const Json& e : sceneJson()["entities"].items()) { const int id = (int)e["id"].num(); all.push_back({e["name"].str("?"), T("Object"), e["light"].str().empty() ? "cube" : "light", [this, id] { select(id); focusSelected(); }, words(e)}); }
    if (!play && !filmOn()) for (auto& [n, sc] : proj["scenes"].fields()) if (n != sceneName) for (const Json& e : sc["entities"].items()) {
        const int id = (int)e["id"].num();
        all.push_back({e["name"].str("?"), T("Object") + std::string(" · ") + n, "cube", [this, id, n = n] { switchScene(n); select(id); focusSelected(); }, words(e)});
    }
    for (auto& [n, sc] : proj["scenes"].fields()) if (n != sceneName && !play) all.push_back({n, T("Scene"), "scene", [this, n = n] { switchScene(n); }});
    if (!filmOn()) for (auto& [n, sc] : proj["scripts"].fields()) all.push_back({n, T("Script"), "script", [this, n = n] { openScript(n); if (shell.phone) sheet = "Scripts"; else ImGui::SetWindowFocus(W("Scripts")); }});
    if (!filmOn()) for (auto& [n, sc] : proj["graphs"].fields()) all.push_back({n, T("Graph"), "graph", [this, n = n] { graphFile = n; if (shell.phone) sheet = "Graphs"; else ImGui::SetWindowFocus(W("Graphs")); }});
    if (assetList.empty()) scanAssets();
    for (const AssetItem& a : assetList) if (a.folder.empty() || a.folder[0] != '#')
        all.push_back({a.name, a.kind == "model" ? T("Model") : a.kind == "image" ? T("Image") : a.kind == "sound" ? T("Sound") : T("File"), a.kind == "model" ? "model" : a.kind == "sound" ? "sound" : "image", [this, n = a.name] { assetFolder.clear(); assetFilter = n; if (shell.phone) sheet = "Project"; else ImGui::SetWindowFocus(W("Project")); }});
    }
    // what stands in the scripts: first classes and functions, then every line that has the text
    if (findText != textOf) {
        textOf = findText;
        inText.clear();
        const std::string want = low(findText);
        if (want.size() >= 2 && !filmOn()) for (int turn = 0; turn < 2; turn++) for (auto& [f, c] : proj["scripts"].fields()) {
            const std::string src = c.str();
            int n = 0;
            for (size_t at = 0; at < src.size() && inText.size() < 100;) {
                const size_t end = std::min(src.find('\n', at), src.size()), from = std::min(src.find_first_not_of(" \t", at), end);
                std::string l = src.substr(from, end - from);
                at = end + 1;
                n++;
                const bool made = !l.rfind("def ", 0) || !l.rfind("class ", 0);
                if (made != (turn == 0)) continue;
                if (made) l = l.substr(0, l.find(':', l.rfind(')') == std::string::npos ? 0 : l.rfind(')')));
                if (low(l).find(want) == std::string::npos) continue;
                if (l.size() > 90) l = l.substr(0, std::max<size_t>(1, l.find_last_of(' ', 90) == std::string::npos ? 90 : l.find_last_of(' ', 90))) + "…";
                inText.push_back({l, f + ":" + std::to_string(n), "script", [this, f = f, n] { openScript(f, n); if (shell.phone) sheet = "Scripts"; else ImGui::SetWindowFocus(W("Scripts")); }});
            }
        }
    }

    // ---- those that have every word in them; names that begin with it first
    std::vector<std::string> words;
    { std::stringstream ss(low(findText)); for (std::string x; ss >> x;) words.push_back(x); }
    std::vector<std::pair<int, const Found*>> hits;
    for (const Found& f : all) {
        const std::string n = low(f.name), k = low(f.kind);
        int score = 0;
        bool ok = true;
        for (const std::string& x : words) {
            const size_t p = n.find(x);
            if (p == 0) score += 4; else if (p != std::string::npos) score += strchr(" /_-.", n[p - 1]) ? 3 : 1; else if (k.find(x) == std::string::npos && f.more.find(x) == std::string::npos) { ok = false; break; }
        }
        if (ok) hits.push_back({-score, &f});
    }
    std::stable_sort(hits.begin(), hits.end(), [](auto& a, auto& b) { return a.first < b.first; });
    for (const Found& f : inText) hits.push_back({0, &f});

    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::PushFont(nullptr, shell.phone ? 17.0f : 19.0f);
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##q", "Search for actions, objects, files and code", &findText)) findAt = 0;
    ImGui::PopFont();
    const int count = (int)hits.size();
    bool moved = false;
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) { findAt++; moved = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) { findAt--; moved = true; }
    findAt = std::clamp(findAt, 0, std::max(0, count - 1));
    std::function<void()> go;
    if (count && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))) go = hits[(size_t)findAt].second->go;
    ImGui::BeginChild("##hits", ImVec2(0, std::min(vp->Size.y * 0.5f, 30.0f * (float)std::clamp(count, 1, 12) + 6)), 0, ImGuiWindowFlags_NoNav);
    if (!count) ImGui::TextDisabled("No results");
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (int i = 0; i < count && i < 200; i++) {
        const Found& f = *hits[(size_t)i].second;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        ImGui::PushID(i);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
        if (ImGui::InvisibleButton("##hit", ImVec2(w, 30))) go = f.go;
        ImGui::PopStyleVar();
        ImGui::PopID();
        if (ImGui::IsItemHovered() && (ImGui::GetIO().MouseDelta.x != 0 || ImGui::GetIO().MouseDelta.y != 0)) findAt = i;
        if (i == findAt) { d->AddRectFilled(p, ImVec2(p.x + w, p.y + 30), accent32(44), 6); if (moved) ImGui::SetScrollHereY(0.5f); }
        icons::draw(f.icon.c_str(), p.x + 8, p.y + 7, 16, i == findAt ? accent32() : IM_COL32(150, 156, 168, 255));
        const float kw = shell.phone ? 0 : ImGui::CalcTextSize(f.kind.c_str()).x;                // a phone has no shortcuts and no room for them
        ImGui::PushClipRect(p, ImVec2(p.x + w - kw - 14, p.y + 30), true);
        d->AddText(ImVec2(p.x + 34, p.y + 7), IM_COL32(230, 232, 236, 255), f.name.c_str());
        ImGui::PopClipRect();
        if (kw > 0) d->AddText(ImVec2(p.x + w - kw - 10, p.y + 7), IM_COL32(120, 126, 138, 255), f.kind.c_str());
    }
    ImGui::EndChild();
    if (go) { ImGui::CloseCurrentPopup(); }
    ImGui::EndPopup();
    ImGui::PopStyleVar(2);
    if (go) go();
}

}  // namespace vxe
