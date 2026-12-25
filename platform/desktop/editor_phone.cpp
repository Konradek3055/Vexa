// Editor of VX Engine on a phone: the scene fills the screen, round buttons lie on it, the panels of the big editor slide in as
// sheets. Works with a finger; the same code runs on a PC with --phone, to try it out.
#include "editor.h"
#include "editor_rows.h"
#include "editor_film.h"
#include "settings.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>

#include "lang.h"

namespace fs = std::filesystem;

namespace vxe {

bool Editor::phoneButton(const char* id, const char* icon, float x, float y, float size, bool on, const char* tip, float width) {
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    const float w = width > 0 ? width : size;
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(w, size));
    ImDrawList* d = ImGui::GetWindowDrawList();
    const bool down = ImGui::IsItemActive();
    d->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + size), on ? accent32(255) : down ? IM_COL32(70, 76, 88, 245) : IM_COL32(35, 38, 45, 228), 11);
    const float s = size * 0.52f;
    icons::draw(icon, x + (w - s) * 0.5f, y + (size - s) * 0.5f, s, on ? IM_COL32(30, 20, 12, 255) : IM_COL32(236, 238, 242, 255));
    (void)tip;
    return pressed;
}

/** A finger that moves up or down over a sheet scrolls it, whatever it began on. */
void fingerScroll() {
    if (!fingers) return;
    ImGuiContext& c = *ImGui::GetCurrentContext();
    static ImGuiWindow* held = nullptr;
    static float speed = 0;
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        held = nullptr;
        speed = 0;
        for (ImGuiWindow* w = c.HoveredWindow; w; w = w->ParentWindow) {
            if (w->Flags & ImGuiWindowFlags_NoScrollWithMouse) break;                      // canvases move by themselves
            if (w->ScrollMax.y > 0) { held = w; break; }
        }
    }
    if (held && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const ImVec2 d = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0);
        static bool rolling = false;
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) rolling = false;
        if (!rolling && std::fabs(d.y) > 9 && std::fabs(d.y) > std::fabs(d.x) * 1.4f) { rolling = true; ImGui::ClearActiveID(); }
        if (!rolling && std::fabs(d.x) > 9) held = nullptr;                                // sideways: a slider or a value
        else if (rolling) { ImGui::SetScrollY(held, held->Scroll.y - io.MouseDelta.y); speed = speed * 0.5f - io.MouseDelta.y * 0.5f; ImGui::ClearActiveID(); }
    } else if (held && std::fabs(speed) > 0.2f) { ImGui::SetScrollY(held, held->Scroll.y + speed); speed *= 0.94f; }
}

/** A finger that rests on something opens its menu, as the right button does. */
void Editor::longPress() {
    ImGuiIO& io = ImGui::GetIO();
    static bool done = false;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) { done = false; return; }
    ImGuiWindow* w = ImGui::GetCurrentContext()->HoveredWindow;
    if (done || play || !w || strstr(w->Name, "Scene") || w->Name[0] == '#') return;
    if (io.MouseDownDuration[0] < 0.5f || io.MouseDragMaxDistanceSqr[0] > 60) return;
    done = true;
    ImGui::ClearActiveID();
    io.AddMouseButtonEvent(1, true);
    io.AddMouseButtonEvent(1, false);
}

void Editor::letGo() { ImGui::ClearActiveID(); }

bool Editor::back() {
    if (play) stopPlay();
    else if (drawer) drawer = false;
    else if (!sheet.empty()) sheet.clear();
    else return false;
    return true;
}

void Editor::sleep() {
    if (dirty && !path.empty()) saveProject(path);
    saveSettings();
}

void Editor::receive(const std::string& file) {
    if (const std::string kind = project::assetKind(file); kind == "source" || kind == "unity") { bring(file, path.empty(), "", true); return; }
    if (assets::ext(file) != "vxp") { dropFiles({file}); std::error_code ec; fs::remove(fs::u8path(file), ec); return; }
    std::error_code ec;
    const std::string stem = utf8(fs::u8path(file).stem());
    fs::path dir = fs::u8path(shell.projects) / fs::u8path(stem);
    for (int i = 2; fs::exists(dir, ec); i++) dir = fs::u8path(shell.projects) / fs::u8path(stem + " " + std::to_string(i));
    fs::create_directories(dir, ec);
    const fs::path to = dir / fs::u8path(file).filename();
    fs::copy_file(fs::u8path(file), to, ec);
    fs::remove(fs::u8path(file), ec);
    if (dirty && !path.empty()) saveProject(path);
    openProject(utf8(to));
    sheet.clear();
}

/** One file with everything in it, to be given to somebody. */
void Editor::shareProject() {
    if (path.empty()) { status(T("Save the project first")); return; }
    Json all = Json::parse(proj.dump());
    const fs::path from = fs::u8path(path).parent_path();
    scanAssets();
    for (const AssetItem& a : assetList) {
        if (a.embedded || a.kind == "source" || a.kind == "script" || a.kind == "prefab" || a.kind == "scene" || a.kind == "graph" || !assets::safeName(a.name)) continue;
        std::ifstream in(from / fs::u8path(a.name), std::ios::binary);
        if (!in) continue;
        const std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        Json one = Json::object();
        one.set("type", project::assetKind(a.name));
        one.set("data", assets::base64Encode(b.data(), b.size()));
        all.ref("assets").set(a.name, one);
    }
    std::error_code ec;
    fs::create_directories("share", ec);
    const std::string to = utf8(fs::current_path() / "share" / fs::u8path(path).filename());
    std::string err;
    if (!project::save(to, all, err)) { status(err); return; }
    if (shell.exportFile) shell.exportFile(to); else status(T("File saved: ") + to);
}

void Editor::phoneMenu() {
    auto item = [&](const char* icon, const char* text) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool hit = ImGui::Selectable((std::string("          ") + T(text) + "###" + text).c_str(), false, 0, ImVec2(0, 26));
        icons::draw(icon, p.x + 4, p.y + 3, 20, IM_COL32(200, 206, 216, 255));
        if (hit) drawer = false;
        if (static std::set<std::string> told; shell.place && told.insert(text).second) shell.place(text, (p.x + 60) * shell.scale, (p.y + 13) * shell.scale);
        return hit;
    };
    const auto quality = [&] {
        ImGui::Separator();
        ImGui::TextDisabled("Quality");
        const char* levels[] = {"Low", "Medium", "High", "Ultra"};
        int q = renderer.quality.level;
        for (int i = 0; i < 4; i++) { if (i % 2) ImGui::SameLine(120); if (ImGui::RadioButton(L(levels[i]), q == i)) setQuality(i); }
        if (dev.caps().rayQuery && ImGui::TreeNode("Ray tracing")) { raysMenu(); ImGui::TreePop(); }
        if (ImGui::TreeNode("Upscaling")) { upscalingMenu(); ImGui::TreePop(); }
        ImGui::Checkbox("Grid", &showGrid);
        ImGui::SameLine();
        ImGui::Checkbox("Outlines", &showColliders);
        ImGui::TextDisabled("%s, %.0f FPS", dev.caps().device.c_str(), (double)fps);
    };
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0, 0.5f));
    ImGui::TextColored(accentVec(1), "%s", proj["name"].str("Project").c_str());
    ImGui::TextDisabled("%s", dirty ? T("unsaved changes") : T("saved"));
    ImGui::Separator();
    const bool two = ImGui::GetWindowWidth() > 420 && ImGui::BeginTable("##two", 2, ImGuiTableFlags_BordersInnerV);
    if (two) ImGui::TableNextColumn();
    if (item("scene", "Search everywhere")) wantFinder = true;
    if (item("save", "Save")) { if (path.empty()) path = shell.projects + "/" + (proj["name"].str("project")) + ".vxp"; saveProject(path); }
    if (item("scene", "All projects")) leave();
    if (item("rotate", "Rotate screen")) { const int t = (int)settings()["turn"].num(0), n = ImGui::GetMainViewport()->Size.x > ImGui::GetMainViewport()->Size.y ? 2 : 1; const int next = t ? (t == n ? 0 : n) : n; remember("turn", next); if (shell.turn) shell.turn(next); }
    if (item("import", "Import file")) { if (shell.pick) shell.pick(); else status(T("The file picker is only available on the phone")); }
    if (item("save", "Share copy")) shareProject();
    if (!filmOn() && item("play", "Export the game")) showBuild = true;
    if (two) quality();
    if (two) ImGui::TableNextColumn(); else ImGui::Separator();
    if (item("film", filmOn() ? "Convert to game…" : "Convert to film…")) askOtherKind = true;
    if (filmOn()) {
        if (item("camera", "Camera, clip, keyframe")) sheet = "Film";
        if (item("save", "Render video")) room->showRender = true;
        if (item("cube", "Record physics")) room->askPhysics = true;
        ImGui::Separator();
    }
    if (item("tree", "Hierarchy")) sheet = "Hierarchy";
    if (item("light", "Lighting and weather")) wantLight = true;
    if (item("cube", manyTaps ? "Single selection" : "Multiple selection")) manyTaps = !manyTaps;
    if (item("grid", "Arrange")) showArrange = true;
    if (item("console", "Validate scene")) { showCheck = true; checkedAt = -1; }
    if (item("light", "Sky, lighting, image")) sheet = "World";
    if (item("image", "Project files")) sheet = "Project";
    if (item("model", "Library")) sheet = "Library";
    if (!filmOn() && item("cube", "Plugins")) { sheet.clear(); showPlugins = true; }
    if (!filmOn() && item("script", "Scripts")) sheet = "Scripts";
    if (!filmOn() && item("graph", "Blueprints and blocks")) sheet = "Graphs";
    if (!filmOn() && item("model", "Animations")) sheet = "Animation";
    if (item("console", "Console")) sheet = "Console";
    if (!filmOn() && item("grid", "Profiler")) sheet = "Profiler";
    if (item("sliders", "Settings")) sheet = "Settings";
    if (!filmOn() && item("cube", "Tutorial: first game")) { sheet.clear(); startLesson(0); }
    if (filmOn() && item("film", "Tutorial: first film")) { sheet.clear(); startLesson(1); }
    if (two) ImGui::EndTable(); else quality();
    ImGui::PopStyleVar();
}

void Editor::phoneFrame(float dt) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImVec2 at = vp->Pos, size = vp->Size;
    ImGuiIO& io = ImGui::GetIO();
    fingerScroll();
    longPress();
    gameTicked = false;
    // the film has its line of time under the scene; upright a sheet takes its place
    const bool films = filmOn() && !play, lies = size.x > size.y;
    const float safe = size.y - shell.edge[1] - shell.edge[3];
    const bool line = films && (lies || sheet.empty());
    const float lineH = !line ? 0 : lies ? std::clamp(safe * 0.46f, 150.0f, 320.0f) : std::clamp(safe * 0.42f, 190.0f, 460.0f);
    if (films) {
        room->pinching = shell.fingers >= 2 && shell.touches.size() >= 2 && line && (shell.touches[0].y + shell.touches[1].y) * 0.5f > at.y + size.y - shell.edge[3] - lineH;
        filmBegin(dt);
    }
    // ---- the game fills the screen
    if (play) {
        sheetAt = at; sheetSize = size;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        play->setTouchUi(true);
        gameView(dt);
        ImGui::PopStyleVar();
    } else { sheetAt = at; sheetSize = ImVec2(size.x, size.y - (line ? lineH + shell.edge[3] : 0)); sceneView(dt); }
    // the scene lies under the hole of the camera, what is pressed and read does not
    const ImVec2 all0 = at, all1(at.x + size.x, at.y + size.y);
    at.x += shell.edge[0]; at.y += shell.edge[1];
    size.x -= shell.edge[0] + shell.edge[2]; size.y -= shell.edge[1] + shell.edge[3];

    const ImGuiWindowFlags bare = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking;
    const float B = 46, M = 14, G = 8;
    const bool tall = size.y > size.x;
    // ---- what lies on the scene
    const float low = at.y + size.y - lineH;                 // where the scene ends
    auto bar = [&](const char* name, ImVec2 p, ImVec2 s) { ImGui::SetNextWindowPos(p); ImGui::SetNextWindowSize(s); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0)); ImGui::Begin(name, nullptr, bare | ImGuiWindowFlags_NoBackground); ImGui::PopStyleVar(); };
    if (play) {
        bar("##playing", ImVec2(at.x + size.x * 0.5f - B - G / 2, at.y + M), ImVec2(B * 2 + G, B));
        if (phoneButton("stop", "stop", at.x + size.x * 0.5f - B - G / 2, at.y + M, B, true, "Stop")) stopPlay();
        else if (guideMark("stop"), phoneButton("pause", "pause", at.x + size.x * 0.5f + G / 2, at.y + M, B, paused, "Pause")) paused = !paused;
        ImGui::End();
        guideFrame(dt);
        return;
    }
    const bool full = !sheet.empty() && sheet != "Hierarchy" && sheet != "World" && sheet != "Inspector" && sheet != "Film";
    const float side = tall ? size.x : std::min(330.0f, size.x * 0.42f);
    if (!full) {
        bar("##top", ImVec2(at.x + M, at.y + M), ImVec2(B * 4 + G * 3, B));
        if (phoneButton("menu", "menu", at.x + M, at.y + M, B, drawer, "Menu")) { drawer = !drawer; if (sheet == "Inspector" || sheet == "World") sheet.clear(); }
        guideMark("menu");
        if (phoneButton("tree", "tree", at.x + M + B + G, at.y + M, B, sheet == "Hierarchy", "Hierarchy")) sheet = sheet == "Hierarchy" ? "" : "Hierarchy";
        if (phoneButton("undo", "undo", at.x + M + (B + G) * 2, at.y + M, B, false, "Undo")) doUndo();
        if (phoneButton("redo", "redo", at.x + M + (B + G) * 3, at.y + M, B, false, "Redo")) doRedo();
        ImGui::End();
        const float y = low - M - B;
        const bool leftOpen = drawer || sheet == "Hierarchy";
        if (!(tall && (!sheet.empty() || drawer))) {
            const float x = at.x + M + (leftOpen ? side : 0);
            bar("##tools", ImVec2(x, y), ImVec2(B * 4 + G * 4, B));
            const char* kinds[] = {"move", "rotate", "scale"};
            for (int i = 0; i < 3; i++) if (phoneButton(kinds[i], kinds[i], x + (float)i * (B + G), y, B, gizmoMode == i + 1, "")) gizmoMode = i + 1;
            if (phoneButton("add", "plus", x + 3 * (B + G) + G, y, B, false, "Add")) ImGui::OpenPopup("add");
            guideMark("add");
            ImGui::SetNextWindowPos(ImVec2(x, y - 8), ImGuiCond_Always, ImVec2(0, 1));
            if (ImGui::BeginPopup("add")) {
                const char* shapes[] = {"cube", "sphere", "plane", "cylinder", "cone", "capsule", "torus", "pyramid"};
                const char* named[] = {"Cube", "Sphere", "Plane", "Cylinder", "Cone", "Capsule", "Torus", "Pyramid"};
                for (int i = 0; i < 8; i++) { if (i % 4) ImGui::SameLine(); if (ImGui::Button(L(named[i]), ImVec2(88, 0))) { addEntity(project::newEntity(proj, shapes[i])); ImGui::CloseCurrentPopup(); } }
                ImGui::SeparatorText("Effect");
                for (int i = 0; i < 9; i++) { if (i % 3) ImGui::SameLine(); if (ImGui::Button(L(EFFECT_NAMES[i]), ImVec2(120, 0))) { addEntity(project::newEffect(proj, EFFECTS[i])); ImGui::CloseCurrentPopup(); } }
                ImGui::Separator();
                if (ImGui::Button("Light source", ImVec2(160, 0))) { Json e = project::newEntity(proj, "light"); addEntity(e); ImGui::CloseCurrentPopup(); }
                ImGui::SameLine();
                if (ImGui::Button("From files", ImVec2(160, 0))) { sheet = "Project"; ImGui::CloseCurrentPopup(); }
                ImGui::EndPopup();
            }
            ImGui::End();
            if (!films) {
            const float px = at.x + size.x - (sheet == "Inspector" || sheet == "World" ? side : 0) - M - 66;
            bar("##play", ImVec2(px, y), ImVec2(66, B));
            if (phoneButton("play", "play", px, y, B, true, "Play", 66)) { sheet.clear(); drawer = false; startPlay(); }
            guideMark("play");
            ImGui::End();
            }
        }
        if (films && sheet != "Inspector" && sheet != "World" && sheet != "Film") {
            const float x = at.x + size.x - M - B;
            const int n = selected ? 3 : 1;
            bar("##sel", ImVec2(x - (float)(n - 1) * (B + G), at.y + M), ImVec2(B * (float)n + G * (float)(n - 1), B));
            if (phoneButton("film", "camera", x, at.y + M, B, false, "Film")) sheet = "Film";
            if (selected && phoneButton("props", "sliders", x - B - G, at.y + M, B, false, "Inspector")) sheet = "Inspector";
            if (selected && phoneButton("bin", "bin", x - (B + G) * 2, at.y + M, B, false, "Delete")) deleteThese(chosen());
            ImGui::End();
        } else if (selected && !films && sheet != "Inspector" && sheet != "World") {
            const float x = at.x + size.x - M - B;
            bar("##sel", ImVec2(x, at.y + M), ImVec2(B, B * 2 + G));
            if (phoneButton("props", "sliders", x, at.y + M, B, false, "Inspector")) sheet = "Inspector";
            guideMark("props");
            if (phoneButton("bin", "bin", x, at.y + M + B + G, B, false, "Delete")) deleteThese(chosen());
            ImGui::End();
        }
        if (statusTime > 0) {
            const ImVec2 t = ImGui::CalcTextSize(statusMsg.c_str(), nullptr, false, size.x * 0.6f);
            ImDrawList* d = ImGui::GetForegroundDrawList();
            const ImVec2 p(at.x + (size.x - t.x) * 0.5f, low - M - B - t.y - 24);
            d->AddRectFilled(ImVec2(p.x - 12, p.y - 7), ImVec2(p.x + t.x + 12, p.y + t.y + 7), IM_COL32(25, 28, 33, 235), 9);
            d->AddText(nullptr, 0, p, IM_COL32(236, 238, 242, 255), statusMsg.c_str(), nullptr, size.x * 0.6f);
        }
    }

    // ---- the line of time
    if (line && !full) {
        const float l = lies && (sheet == "Hierarchy" || drawer) ? std::min(side, size.x * 0.42f) : 0, r = lies && (sheet == "Inspector" || sheet == "World" || sheet == "Film") ? side : 0;
        sheetAt = ImVec2(at.x + l, low); sheetSize = ImVec2(size.x - l - r, lineH);
        timelinePanel();
    }

    // ---- sheets
    auto backAt = [&](float x, float y) { bar("##close", ImVec2(x, y), ImVec2(40, 40)); const bool c = phoneButton("close", "back", x, y, 38, false, "Back"); ImGui::End(); return c; };
    // a panel goes to the edge of the glass: no strip of the scene is left beside it, under the hole of the camera
    auto fill = [&](const char* name, ImVec2 a, ImVec2 b) {
        if (b.x - a.x < 1 || b.y - a.y < 1) return;
        ImGui::SetNextWindowPos(a); ImGui::SetNextWindowSize(ImVec2(b.x - a.x, b.y - a.y));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1)); ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        ImGui::Begin(name, nullptr, bare | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoInputs); ImGui::End();
        ImGui::PopStyleVar(2);
    };
    auto fillAround = [&](float x0, float y0, float x1, float y1) {      // the panel itself; around it to the edges it touches
        const bool l = x0 <= at.x + 1, t = y0 <= at.y + 1, r = x1 >= at.x + size.x - 1, b = y1 >= at.y + size.y - 1;
        if (l) fill("##el", ImVec2(all0.x, t ? all0.y : y0), ImVec2(at.x, b ? all1.y : y1));
        if (r) fill("##er", ImVec2(at.x + size.x, t ? all0.y : y0), ImVec2(all1.x, b ? all1.y : y1));
        if (t) fill("##et", ImVec2(x0, all0.y), ImVec2(x1, at.y));
        if (b) fill("##eb", ImVec2(x0, at.y + size.y), ImVec2(x1, all1.y));
    };
    if (drawer) {
        const float wide = tall ? side : std::min(size.x - 60, 540.0f);           // held sideways the menu has two columns: all of it is seen
        ImGui::SetNextWindowPos(at);
        ImGui::SetNextWindowSize(ImVec2(wide, size.y));
        ImGui::Begin("##menu", nullptr, bare & ~ImGuiWindowFlags_NoScrollbar);
        phoneMenu();
        ImGui::End();
        fillAround(at.x, at.y, at.x + wide, at.y + size.y);
        if (backAt(at.x + wide - 48, at.y + 10)) drawer = false;
        if (ImGui::IsMouseClicked(0) && io.MousePos.x > at.x + wide) drawer = false;
    }
    if (sheet == "Hierarchy") { sheetAt = ImVec2(at.x, at.y + (tall ? size.y * 0.55f : 0)); sheetSize = ImVec2(side, tall ? size.y * 0.45f : size.y); hierarchy(); fillAround(sheetAt.x, sheetAt.y, sheetAt.x + sheetSize.x, sheetAt.y + sheetSize.y); if (backAt(at.x + side - 48, sheetAt.y + 10)) sheet.clear(); }
    else if (sheet == "Inspector" || sheet == "World" || sheet == "Film") {
        if (sheet == "Inspector" && !selected) sheet.clear();
        else {
            sheetAt = ImVec2(at.x + size.x - side, at.y + (tall ? size.y * 0.55f : 0)); sheetSize = ImVec2(side, tall ? size.y * 0.45f : size.y);
            if (sheet == "World") worldSettings(); else if (sheet == "Film") filmPanel(); else inspector();
            fillAround(sheetAt.x, sheetAt.y, sheetAt.x + sheetSize.x, sheetAt.y + sheetSize.y);
            if (backAt(at.x + size.x - 48, sheetAt.y + 10)) sheet.clear();
        }
    } else if (full) {
        // held sideways every line counts: only the button stands beside the panel. Upright its name is beside it
        const float top = tall ? 50.0f : 0.0f, beside = tall ? 0.0f : 54.0f;
        ImGui::SetNextWindowPos(at);
        ImGui::SetNextWindowSize(tall ? ImVec2(size.x, top) : ImVec2(beside, size.y));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        ImGui::Begin("##title", nullptr, bare);
        ImGui::PopStyleVar();
        if (phoneButton("back", "back", at.x + 8, at.y + 6, 38, false, "Back")) sheet.clear();
        if (tall) ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + 60, at.y + 16), IM_COL32_WHITE, T(sheet.c_str()));
        ImGui::End();
        fillAround(at.x, at.y, at.x + size.x, at.y + size.y);
        sheetAt = ImVec2(at.x + beside, at.y + top); sheetSize = ImVec2(size.x - beside, size.y - top);
        if (sheet == "Scripts") scriptPanel();
        else if (sheet == "Graphs") graphPanel();
        else if (sheet == "Project") projectPanel();
        else if (sheet == "Library") libraryPanel();
        else if (sheet == "Console") consolePanel();
        else if (sheet == "Animation") animationPanel();
        else if (sheet == "Profiler") profilerPanel();
        else if (sheet == "Settings") {
            if (panel("Settings")) { fingerScroll(); settingsPanel(); }
            ImGui::End();
        }
    }
    if (wantLight && !play) { wantLight = false; ImGui::OpenPopup("light and weather"); }
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, at.y + size.y - 10), ImGuiCond_Always, ImVec2(0.5f, 1));
    if (ImGui::BeginPopup("light and weather")) { lightPanel(); ImGui::EndPopup(); }
    if (line && !full && !drawer && sheet.empty()) fillAround(at.x, low, at.x + size.x, at.y + size.y);
    if (films) filmEnd();
    dialogs();
    if (films && filmOn()) filmDialogs();
    finder();
    arrangeWindow();
    checkWindow();
    guideFrame(dt);
    if (statusTime > 0 && full) {
        const ImVec2 t = ImGui::CalcTextSize(statusMsg.c_str(), nullptr, false, size.x * 0.6f), p(at.x + (size.x - t.x) * 0.5f, at.y + size.y - t.y - 22);
        ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(p.x - 12, p.y - 7), ImVec2(p.x + t.x + 12, p.y + t.y + 7), IM_COL32(25, 28, 33, 240), 9);
        ImGui::GetForegroundDrawList()->AddText(nullptr, 0, p, IM_COL32(236, 238, 242, 255), statusMsg.c_str(), nullptr, size.x * 0.6f);
    }
    shell.wantsText = io.WantTextInput;
}

}  // namespace vxe
