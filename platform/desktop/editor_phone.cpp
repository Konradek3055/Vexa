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

static bool plate = false;              // the buttons that follow lie on a plate of their own (see `group` in phoneFrame)

bool Editor::phoneButton(const char* id, const char* icon, float x, float y, float size, bool on, const char* tip, float width) {
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    const float w = width > 0 ? width : size;
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(w, size));
    ImDrawList* d = ImGui::GetWindowDrawList();
    const bool down = ImGui::IsItemActive();
    const float in = plate ? 3.0f : 0.0f;
    if (!plate || on || down) d->AddRectFilled(ImVec2(x + in, y + in), ImVec2(x + w - in, y + size - in), on ? accent32(255) : down ? IM_COL32(70, 76, 88, 245) : IM_COL32(30, 33, 39, 232), plate ? 9.0f : 12.0f);
    const float s = size * 0.5f;
    icons::draw(icon, x + (w - s) * 0.5f, y + (size - s) * 0.5f, s, on ? IM_COL32(30, 20, 12, 255) : IM_COL32(232, 235, 240, 255));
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
        else if (rolling) { ImGui::SetScrollY(held, held->Scroll.y - io.MouseDelta.y); speed = speed * 0.5f - io.MouseDelta.y / std::max(io.DeltaTime, 0.002f) * 0.5f; ImGui::ClearActiveID(); }
    } else if (held && std::fabs(speed) > 12) { ImGui::SetScrollY(held, held->Scroll.y + speed * io.DeltaTime); speed *= std::exp(-3.7f * io.DeltaTime); }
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

void Editor::openPanel(const char* name) {
    if (shell.phone) { sheet = name; drawer = false; } else ImGui::SetWindowFocus(name);
}

/** Everything that decides how the picture of the scene looks, as one number. */
static uint64_t lookOf(const FrameData& f, bool& moves) {
    uint64_t h = 1469598103934665603ull;
    const auto bytes = [&h](const void* p, size_t n) {
        const auto* b = (const unsigned char*)p;
        for (; n >= 8; n -= 8, b += 8) { uint64_t v; std::memcpy(&v, b, 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
        for (; n; n--, b++) h = (h ^ *b) * 1099511628211ull;
    };
    // from one member to another, both with it: only numbers of four bytes lie between them, no gaps
    const auto part = [&](const auto& a, const auto& b) { bytes(&a, (size_t)((const char*)(&b + 1) - (const char*)&a)); };
    part(f.skyTop, f.skyBottom); part(f.view, f.proj); part(f.camPos, f.fogFar); part(f.shadowCenter, f.shadowSize); part(f.bloom, f.ssao); part(f.reflections, f.sharpness); part(f.skyTurn, f.motionBlur);
    const void* sky = f.panorama.get();
    const float ones[] = {f.exposure, (float)f.width, (float)f.height, (float)f.sunDisc, (float)f.realSky, (float)f.grid, (float)f.shadowMap, (float)f.quality, (float)f.rayTracing, (float)f.upscaler, f.sceneSize};
    bytes(&sky, sizeof sky); bytes(ones, sizeof ones);
    moves = !f.puffs.empty() || !f.particles.empty();
    for (const Item3D& i : f.items) {
        const Material& m = i.mat;
        const int own[] = {i.mesh, i.selected, i.lit, i.castShadow, m.doubleSided, m.unlit};
        bytes(own, sizeof own); part(i.model, i.emissive); part(m.base, m.cutoff); part(m.coat, m.texFar);
        if (m.kind == 2) moves = true;                                       // water
    }
    for (const Light& l : f.lights) { part(l.pos, l.type); bytes(&l.flame, sizeof l.flame); }
    for (const Ground& g : f.grounds) part(g.heights, g.color);
    if (!f.bones.empty()) bytes(f.bones.data(), f.bones.size() * sizeof(float));
    if (!f.lines.empty()) bytes(f.lines.data(), f.lines.size() * sizeof f.lines[0]);
    if (!f.lineColors.empty()) bytes(f.lineColors.data(), f.lineColors.size() * sizeof f.lineColors[0]);
    return h;
}

/** Phones: the picture of the scene from before is still right. It takes a while until it is as good as it gets (many pictures become one); after that it is only looked at twice a second,
    for what came in the meantime: pictures and models that were still being read. */
bool Editor::sceneRests(const FrameData& fd) {
    const double now = ImGui::GetTime();
    const uint64_t look = lookOf(fd, sceneMoves) ^ ((uint64_t)renderer.quality.level * 31 + (uint64_t)renderer.upscaler * 7 + (uint64_t)(renderer.size * 1000));
    if (look != sceneLook || !sceneRT.view.hasLast) { sceneLook = look; sceneStill = now; sceneSame = 0; }
    const bool same = ++sceneSame > 40 && now - sceneStill > 1.2 && !sceneMoves && now - sceneDrawn < 0.5;
    if (!same) sceneDrawn = now;
    return same;
}

float Editor::rest() const {
    if (!shell.phone || play || loading || shell.busy || shell.fingers || !shell.touches.empty()) return 0;
    const double now = ImGui::GetTime();
    if (now - touchedAt < 1.0 || (sheet.empty() && now - sceneStill < 1.6)) return 0;
    return sceneMoves && sheet.empty() ? 1 / 30.0f : 1 / 20.0f;
}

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
    const float width = ImGui::GetContentRegionAvail().x, gap = 6;
    const bool lies = ImGui::GetMainViewport()->Size.x > ImGui::GetMainViewport()->Size.y;
    const int across = std::max(4, (int)((width + gap) / (lies ? 88 : 90)));
    const float wide = (width - gap * (float)(across - 1)) / (float)across, high = lies ? 54 : 60;
    int at = 0;
    static int shownFor = 0;
    shownFor = ImGui::IsWindowAppearing() ? 0 : shownFor + 1;
    const bool settled = shownFor > 4;                  // the first pictures of a window that finds its own height are only for measuring
    // held sideways the groups follow each other without names: all of it is seen at once
    const auto group = [&](const char* name) { if (lies) return; at = 0; ImGui::Dummy(ImVec2(0, 0)); ImGui::PushFont(nullptr, 13); ImGui::TextDisabled("%s", T(name)); ImGui::PopFont(); };
    const auto item = [&](const char* icon, const char* text, bool on = false, bool stays = false) {
        if (at % across) ImGui::SameLine(0, gap); else if (at) ImGui::SetCursorPosY(ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + gap);
        at++;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool hit = ImGui::InvisibleButton(text, ImVec2(wide, high));
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(p, ImVec2(p.x + wide, p.y + high), on ? accent32(70) : ImGui::IsItemActive() ? IM_COL32(66, 72, 84, 255) : IM_COL32(38, 42, 49, 255), 9);
        if (on) d->AddRect(p, ImVec2(p.x + wide, p.y + high), accent32(230), 9, 0, 1.3f);
        const char* name = T(text);
        const float room = wide - 6;
        ImFont* font = ImGui::GetFont();
        float size = 12;
        ImVec2 t = font->CalcTextSizeA(size, FLT_MAX, room, name);
        float longest = 0;                                                                       // a word that is wider than the tile must not be cut
        for (const char *c = name, *e; *c; c = *e ? e + 1 : e) { for (e = c; *e && *e != ' '; e++) {} longest = std::max(longest, font->CalcTextSizeA(size, FLT_MAX, 0, c, e).x); }
        if (longest > room) { size = std::max(9.0f, size * room / longest - 0.1f); t = font->CalcTextSizeA(size, FLT_MAX, room, name); }
        else if (t.y > size * 2.5f) { size = 10.5f; t = font->CalcTextSizeA(size, FLT_MAX, room, name); }            // three lines
        const float lines = t.y, top = p.y + (high - 20 - 3 - lines) * 0.5f;
        icons::draw(icon, p.x + (wide - 20) * 0.5f, top, 20, on ? accent32(255) : IM_COL32(206, 212, 222, 255));
        // every line in the middle of the tile
        d->PushClipRect(p, ImVec2(p.x + wide, p.y + high), true);
        float y = top + 23;
        for (const char *c = name, *end = name + std::strlen(name); c < end;) {
            const char* e = font->CalcWordWrapPosition(size, c, end, room);
            if (e == c) e = end;
            const float w = font->CalcTextSizeA(size, FLT_MAX, 0, c, e).x;
            d->AddText(font, size, ImVec2(p.x + std::max(3.0f, (wide - w) * 0.5f), y), IM_COL32(214, 218, 226, 255), c, e);
            y += lines / std::max(1.0f, std::round(lines / size));
            for (c = e; c < end && *c == ' '; c++) {}
        }
        d->PopClipRect();
        if (hit && !stays) drawer = false;
        if (static std::set<std::string> told; shell.place && settled && told.insert(text).second) shell.place(text, (p.x + wide * 0.5f) * shell.scale, (p.y + high * 0.5f) * shell.scale);
        return hit;
    };
    // ---- the project
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const bool saving = dirty || path.empty();
    ImGui::PushClipRect(p0, ImVec2(p0.x + width - 136, p0.y + 40), true);
    ImGui::TextColored(accentVec(1), "%s", proj["name"].str("Project").c_str());
    ImGui::SetCursorScreenPos(ImVec2(p0.x, p0.y + 19));
    ImGui::PushFont(nullptr, 13); ImGui::TextDisabled("%s", saving ? T("unsaved changes") : T("saved")); ImGui::PopFont();
    ImGui::PopClipRect();
    if (phoneButton("##find", "search", p0.x + width - 126, p0.y, 38, false, "")) { wantFinder = true; drawer = false; }
    if (phoneButton("##save", "save", p0.x + width - 82, p0.y, 38, saving, "")) { if (path.empty()) path = shell.projects + "/" + (proj["name"].str("project")) + ".vxp"; saveProject(path); }
    if (phoneButton("##close", "close", p0.x + width - 38, p0.y, 38, false, "")) drawer = false;
    ImGui::SetCursorScreenPos(ImVec2(p0.x, p0.y + 44));
    ImGui::BeginChild("##tiles", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY);
    group("Scene");
    if (filmOn()) {
        if (item("camera", "Camera, clip, keyframe")) sheet = "Film";
        if (item("film", "Render video")) room->showRender = true;
        if (item("cube", "Record physics")) room->askPhysics = true;
    }
    if (item("tree", "Hierarchy")) sheet = "Hierarchy";
    if (item("light", "Sky, lighting, image")) sheet = "World";
    if (item("sphere", "Lighting and weather")) wantLight = true;
    if (item("sliders", "Arrange")) sheet = "Arrange";
    if (item("all", "Multiple selection", manyTaps)) manyTaps = !manyTaps;
    if (item("grid", "Grid", showGrid, true)) showGrid = !showGrid;
    if (item("shape", "Outlines", showColliders, true)) showColliders = !showColliders;
    if (item("console", "Validate scene")) { showCheck = true; checkedAt = -1; }
    group("Assets");
    if (item("folder", "Project files")) sheet = "Project";
    if (item("image", "Library")) sheet = "Library";
    if (item("import", "Import file")) { if (shell.pick) shell.pick(); else status(T("The file picker is only available on the phone")); }
    if (!filmOn()) {
        if (item("prefab", "Plugins")) { sheet.clear(); showPlugins = true; }
        group("Game");
        if (item("script", "Scripts")) sheet = "Scripts";
        if (item("graph", "Blueprints and blocks")) sheet = "Graphs";
        if (item("model", "Animations")) sheet = "Animation";
        if (item("console", "Console")) sheet = "Console";
        if (item("curve", "Profiler")) sheet = "Profiler";
        if (item("play", "Export the game")) showBuild = true;
    } else if (item("console", "Console")) sheet = "Console";
    group("Project");
    if (item("scene", "All projects")) leave();
    if (item("save", "Share copy")) shareProject();
    if (item(filmOn() ? "play" : "film", filmOn() ? "Convert to game…" : "Convert to film…")) askOtherKind = true;
    if (item("rotate", "Rotate screen")) { const int t = (int)settings()["turn"].num(0), n = lies ? 2 : 1; const int next = t ? (t == n ? 0 : n) : n; remember("turn", next); if (shell.turn) shell.turn(next); }
    if (item("hand", filmOn() ? "Tutorial: first film" : "Tutorial: first game")) { const int n = filmOn() ? 1 : 0; sheet.clear(); startLesson(n); }
    if (item("gear", "Settings")) sheet = "Settings";
    // ---- how good the picture is, in one line
    ImGui::Dummy(ImVec2(0, 0));
    const char* levels[] = {"Low", "Medium", "High", "Ultra"};
    const float each = (width - gap * 3) / 4;
    ImGui::PushFont(nullptr, 13);
    char how[32];
    snprintf(how, sizeof how, ", %.0f FPS", (double)fps);
    ImGui::TextDisabled("%s", (std::string(T("Quality")) + "  ·  " + dev.caps().device + how).c_str());
    for (int i = 0; i < 4; i++) {
        if (i) ImGui::SameLine(0, gap);
        const bool on = renderer.quality.level == i;
        if (on) { ImGui::PushStyleColor(ImGuiCol_Button, accentVec(1)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.12f, 0.08f, 0.05f, 1)); }
        if (ImGui::Button(L(levels[i]), ImVec2(each, 32)) && !on) setQuality(i);
        if (on) ImGui::PopStyleColor(2);
    }
    // ---- who makes a sharp picture out of a small one
    ImGui::TextDisabled("Upscaling");
    using gpu::Upscaler;
    const std::pair<Upscaler, const char*> by[] = {{Upscaler::Own, "Vexa"}, {Upscaler::FSR, "Arm ASR"}, {Upscaler::GSR, "Snapdragon GSR"}};
    for (int i = 0; i < 3; i++) {
        if (i) ImGui::SameLine(0, gap);
        const bool can = dev.can(by[i].first), on = can && renderer.upscaler == by[i].first;
        if (on) { ImGui::PushStyleColor(ImGuiCol_Button, accentVec(1)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.12f, 0.08f, 0.05f, 1)); }
        else if (!can) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        if (ImGui::Button(by[i].second, ImVec2((width - gap * 2) / 3, 32))) { if (can) { renderer.upscaler = by[i].first; saveSettings(); } else status(T("Not supported by this graphics card or graphics API")); }
        if (on) ImGui::PopStyleColor(2); else if (!can) ImGui::PopStyleColor();
    }
    ImGui::PopFont();
    ImGui::EndChild();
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
    if (sheet == "Inspector" && !selected) sheet.clear();
    if (showArrange) { showArrange = false; sheet = "Arrange"; }
    const bool beside = sheet == "Hierarchy" || sheet == "World" || sheet == "Inspector" || sheet == "Film" || sheet == "Arrange";       // these share the screen with the scene
    const bool covers = !sheet.empty() && !beside;
    const bool stands = size.y > size.x;
    const float safe = size.y - shell.edge[1] - shell.edge[3];
    const bool line = films && (lies || sheet.empty());
    const float lineH = !line ? 0 : lies ? std::clamp(safe * 0.46f, 150.0f, 320.0f) : std::clamp(safe * 0.42f, 190.0f, 460.0f);
    if (films) {
        room->pinching = shell.fingers >= 2 && shell.touches.size() >= 2 && line && (shell.touches[0].y + shell.touches[1].y) * 0.5f > at.y + size.y - shell.edge[3] - lineH;
        filmBegin(dt);
    }
    // upright a sheet lies under the scene, as high as the finger left it; held sideways on the right
    static float part = -1;
    static bool pulling = false;
    if (part < 0) part = std::clamp((float)settings()["sheet_height"].num(0.46), 0.25f, 0.85f);
    const float HEAD = 36;
    const float sheetH = beside && stands && !play ? std::round(safe * part) : 0, sideW = beside && !stands && !play ? std::min(330.0f, (size.x - shell.edge[0] - shell.edge[2]) * 0.42f) : 0;
    // ---- the game fills the screen
    if (play) {
        sheetAt = at; sheetSize = size;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        play->setTouchUi(true);
        gameView(dt);
        ImGui::PopStyleVar();
    } else if (!covers) {
        // its picture ends where the sheet begins: what is selected stays in the middle of what is seen. While the sheet is pulled the picture keeps its size
        static float kept = 0;
        if (!pulling) kept = sheetH > 0 ? sheetH + shell.edge[3] - 12 : 0;
        sheetAt = at; sheetSize = ImVec2(size.x - (sideW > 0 ? sideW + shell.edge[2] : 0), size.y - (line ? lineH + shell.edge[3] : kept)); sceneView(dt);
    }       // nobody sees the scene under a sheet as large as the screen
    // the scene lies under the hole of the camera, what is pressed and read does not
    const ImVec2 all0 = at, all1(at.x + size.x, at.y + size.y);
    at.x += shell.edge[0]; at.y += shell.edge[1];
    size.x -= shell.edge[0] + shell.edge[2]; size.y -= shell.edge[1] + shell.edge[3];

    const ImGuiWindowFlags bare = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking;
    const float B = 44, M = 10, G = 8;
    const bool tall = stands;
    // ---- what lies on the scene
    const float low = at.y + size.y - lineH - sheetH, right = at.x + size.x - sideW;                 // where the scene ends
    auto bar = [&](const char* name, ImVec2 p, ImVec2 s) { ImGui::SetNextWindowPos(p); ImGui::SetNextWindowSize(s); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0)); ImGui::Begin(name, nullptr, bare | ImGuiWindowFlags_NoBackground); ImGui::PopStyleVar(); };
    if (play) {
        bar("##playing", ImVec2(at.x + size.x * 0.5f - B - G / 2, at.y + M), ImVec2(B * 2 + G, B));
        if (phoneButton("stop", "stop", at.x + size.x * 0.5f - B - G / 2, at.y + M, B, true, "Stop")) stopPlay();
        else if (guideMark("stop"), phoneButton("pause", "pause", at.x + size.x * 0.5f + G / 2, at.y + M, B, paused, "Pause")) paused = !paused;
        ImGui::End();
        guideFrame(dt);
        return;
    }
    const bool full = covers;
    // buttons that belong together lie on one plate
    auto group = [&](const char* name, float x, float y, int n) {
        bar(name, ImVec2(x, y), ImVec2(B * (float)n, B));
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(x, y), ImVec2(x + B * (float)n, y + B), IM_COL32(28, 31, 37, 226), 12);
        plate = true;
    };
    auto done = [&] { plate = false; ImGui::End(); };
    if (!full && !drawer) {
        const float x0 = at.x + M, y0 = at.y + M;
        group("##top", x0, y0, 4);
        if (phoneButton("menu", "menu", x0, y0, B, false, "Menu")) { drawer = true; sheet.clear(); }
        guideMark("menu");
        if (phoneButton("tree", "tree", x0 + B, y0, B, sheet == "Hierarchy", "Hierarchy")) sheet = sheet == "Hierarchy" ? "" : "Hierarchy";
        if (phoneButton("undo", "undo", x0 + B * 2, y0, B, false, "Undo")) doUndo();
        if (phoneButton("redo", "redo", x0 + B * 3, y0, B, false, "Redo")) doRedo();
        done();
        // what can be done with the selected object, on the other side; where there is no room for both, a line below
        const int n = (films ? 1 : 0) + (selected ? 4 : 0);
        if (n) {
            const bool fits = right - M - B * (float)n > x0 + B * 4 + G;
            float x = right - M - B * (float)n;
            const float y = fits ? y0 : y0 + B + G;
            group("##sel", x, y, n);
            if (films) { if (phoneButton("film", "camera", x, y, B, sheet == "Film", "Film")) sheet = sheet == "Film" ? "" : "Film"; x += B; }
            if (selected) {
                if (phoneButton("props", "sliders", x, y, B, sheet == "Inspector", "Inspector")) sheet = sheet == "Inspector" ? "" : "Inspector";
                guideMark("props");
                if (phoneButton("focus", "focus", x + B, y, B, false, "")) focusSelected();
                if (phoneButton("copy", "copy", x + B * 2, y, B, false, "")) duplicateChosen();
                if (phoneButton("bin", "bin", x + B * 3, y, B, false, "Delete")) deleteThese(chosen());
            }
            done();
        }
        const float y = low - M - B;
        group("##tools", x0, y, 5);
        const char* kinds[] = {"move", "rotate", "scale"};
        for (int i = 0; i < 3; i++) if (phoneButton(kinds[i], kinds[i], x0 + (float)i * B, y, B, gizmoMode == i + 1, "")) gizmoMode = i + 1;
        if (phoneButton("snap", "magnet", x0 + B * 3, y, B, snap, "")) { snap = !snap; status(T(snap ? "Snap to grid" : "Snapping off")); }
        if (phoneButton("add", "plus", x0 + B * 4, y, B, false, "Add")) ImGui::OpenPopup("add");
        guideMark("add");
        ImGui::SetNextWindowPos(ImVec2(x0, y - 8), ImGuiCond_Always, ImVec2(0, 1));
        ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(size.x - M * 2, y - 8 - at.y));
        if (ImGui::BeginPopup("add")) {
            plate = false;
            const char* shapes[] = {"cube", "sphere", "plane", "cylinder", "cone", "capsule", "torus", "pyramid"};
            const char* named[] = {"Cube", "Sphere", "Plane", "Cylinder", "Cone", "Capsule", "Torus", "Pyramid"};
            const float room = std::min(size.x - M * 2, 400.0f) - ImGui::GetStyle().WindowPadding.x * 2, g = 6;
            const auto wide = [&](int across) { return std::floor((room - g * (float)(across - 1)) / (float)across); };
            ImGui::PushFont(nullptr, 14);
            for (int i = 0; i < 8; i++) { if (i % 4) ImGui::SameLine(0, g); if (ImGui::Button(L(named[i]), ImVec2(wide(4), 36))) { addEntity(project::newEntity(proj, shapes[i])); ImGui::CloseCurrentPopup(); } }
            ImGui::TextDisabled("Effect");
            for (int i = 0; i < 9; i++) { if (i % 3) ImGui::SameLine(0, g); if (ImGui::Button(L(EFFECT_NAMES[i]), ImVec2(wide(3), 34))) { addEntity(project::newEffect(proj, EFFECTS[i])); ImGui::CloseCurrentPopup(); } }
            ImGui::Dummy(ImVec2(0, 0));
            if (ImGui::Button("Light source", ImVec2(wide(3), 36))) { Json e = project::newEntity(proj, "light"); addEntity(e); ImGui::CloseCurrentPopup(); }
            ImGui::SameLine(0, g);
            if (ImGui::Button("Library", ImVec2(wide(3), 36))) { sheet = "Library"; ImGui::CloseCurrentPopup(); }
            ImGui::SameLine(0, g);
            if (ImGui::Button("From files", ImVec2(wide(3), 36))) { sheet = "Project"; ImGui::CloseCurrentPopup(); }
            ImGui::PopFont();
            ImGui::EndPopup();
        }
        done();
        if (!films) {
            const float w = 60, px = right - M - w;
            bar("##play", ImVec2(px, y), ImVec2(w, B));
            if (phoneButton("play", "play", px, y, B, true, "Play", w)) { sheet.clear(); drawer = false; startPlay(); }
            guideMark("play");
            ImGui::End();
        }
        if (statusTime > 0) {
            const float mid = (at.x + right) * 0.5f, room = (right - at.x) * 0.8f;
            const ImVec2 t = ImGui::CalcTextSize(statusMsg.c_str(), nullptr, false, room), p(mid - t.x * 0.5f, y - t.y - 18);
            ImDrawList* d = ImGui::FindWindowByName("##tools")->DrawList;             // under what is open, not over it
            d->PushClipRectFullScreen();
            d->AddRectFilled(ImVec2(p.x - 11, p.y - 6), ImVec2(p.x + t.x + 11, p.y + t.y + 6), IM_COL32(25, 28, 33, 235), 9);
            d->AddText(nullptr, 0, p, IM_COL32(236, 238, 242, 255), statusMsg.c_str(), nullptr, room);
            d->PopClipRect();
        }
    }

    // ---- the line of time
    if (line && !full) {
        sheetAt = ImVec2(at.x, low); sheetSize = ImVec2(size.x - sideW, lineH);
        timelinePanel();
    }

    // ---- sheets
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
        // a little of the panel is covered too, or a line of the scene shines through between them
        if (l) fill("##el", ImVec2(all0.x, t ? all0.y : y0), ImVec2(at.x + 1, b ? all1.y : y1));
        if (r) fill("##er", ImVec2(at.x + size.x - 1, t ? all0.y : y0), ImVec2(all1.x, b ? all1.y : y1));
        if (t) fill("##et", ImVec2(x0, all0.y), ImVec2(x1, at.y + 1));
        if (b) fill("##eb", ImVec2(x0, at.y + size.y - 1), ImVec2(x1, all1.y));
    };
    if (drawer) {
        // as high as what is in it: one tap beside it closes it
        const float wide = tall ? size.x : std::min(size.x, 860.0f);
        ImGui::SetNextWindowPos(at);
        ImGui::SetNextWindowSizeConstraints(ImVec2(wide, 0), ImVec2(wide, size.y));
        ImGui::Begin("##menu", nullptr, (bare | ImGuiWindowFlags_AlwaysAutoResize) & ~ImGuiWindowFlags_NoScrollbar);
        phoneMenu();
        const ImVec2 took = ImGui::GetWindowSize();
        const bool other = ImGui::IsMouseClicked(0) && ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
        ImGui::End();
        fillAround(at.x, at.y, at.x + wide, at.y + took.y);
        if (other && (io.MousePos.y > at.y + took.y || io.MousePos.x > at.x + wide)) drawer = false;
    } else if (beside) {
        const ImVec2 a(tall ? at.x : at.x + size.x - sideW, tall ? at.y + size.y - sheetH : at.y), s(tall ? size.x : sideW, tall ? sheetH : size.y);
        // ---- its head: what else belongs here, one tap away; upright it is pulled higher and lower
        ImGui::SetNextWindowPos(a); ImGui::SetNextWindowSize(ImVec2(s.x, HEAD + 1));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("##head", nullptr, bare);
        ImGui::PopStyleVar();
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(a, ImVec2(a.x + s.x, a.y + HEAD), IM_COL32(24, 27, 31, 255));
        if (tall) {
            d->AddRectFilled(ImVec2(a.x + s.x * 0.5f - 18, a.y + 3), ImVec2(a.x + s.x * 0.5f + 18, a.y + 6), IM_COL32(92, 99, 112, 255), 2);
            const ImGuiID grip = ImGui::GetID("grip");
            static float from = 0, was = 0;
            if (!pulling && ImGui::IsMouseClicked(0) && ImGui::IsWindowHovered()) { from = io.MousePos.y; was = part; ImGui::GetStateStorage()->SetInt(grip, 1); }
            if (!ImGui::IsMouseDown(0)) { ImGui::GetStateStorage()->SetInt(grip, 0); if (pulling) { pulling = false; if (part < 0.27f) { sheet.clear(); part = 0.46f; } else remember("sheet_height", (double)part); } }
            else if (ImGui::GetStateStorage()->GetInt(grip) && (pulling || std::fabs(io.MousePos.y - from) > 7)) { if (!pulling) ImGui::ClearActiveID(); pulling = true; part = std::clamp(was + (from - io.MousePos.y) / safe, 0.2f, 0.88f); }
        }
        std::vector<const char*> tabs{"Hierarchy"};
        if (selected) tabs.push_back("Inspector");
        if (filmOn()) tabs.push_back("Film");
        tabs.push_back("World");
        if (selected || sheet == "Arrange") tabs.push_back("Arrange");
        // the name stands beside the sign of the one that is open, and beside the others when there is room
        const float X = 40;
        float whole = 0;
        for (const char* t : tabs) whole += 38 + ImGui::CalcTextSize(T(t)).x + 8;
        const bool names = whole < s.x - X - 6;
        float x = a.x + 4;
        const std::string open = sheet;
        for (const char* t : tabs) {
            const bool on = open == t;
            const char* name = T(t);
            const float w = names || on ? std::min(34 + ImGui::CalcTextSize(name).x + 8, s.x - X - 6 - (float)(tabs.size() - 1) * 40) : 40;
            ImGui::SetCursorScreenPos(ImVec2(x, a.y));
            if (ImGui::InvisibleButton(t, ImVec2(w, HEAD)) && !pulling) sheet = t;
            const ImU32 c = on ? accent32(255) : IM_COL32(150, 157, 169, 255);
            icons::draw(*t == 'H' ? "tree" : *t == 'I' ? "sliders" : *t == 'F' ? "camera" : *t == 'W' ? "light" : "all", x + 9, a.y + 11, 18, c);
            if (names || on) { d->PushClipRect(ImVec2(x, a.y), ImVec2(x + w, a.y + HEAD), true); d->AddText(ImVec2(x + 32, a.y + 12), on ? IM_COL32(236, 238, 242, 255) : IM_COL32(168, 174, 186, 255), name); d->PopClipRect(); }
            if (on) d->AddRectFilled(ImVec2(x + 8, a.y + HEAD - 2), ImVec2(x + w - 4, a.y + HEAD), accent32(255), 1);
            x += w;
        }
        ImGui::SetCursorScreenPos(ImVec2(a.x + s.x - X, a.y));
        const bool shut = ImGui::InvisibleButton("close", ImVec2(X, HEAD));
        icons::draw("close", a.x + s.x - X + 11, a.y + 11, 17, IM_COL32(206, 212, 222, 255));
        ImGui::End();
        // ---- the panel
        sheetAt = ImVec2(a.x, a.y + HEAD); sheetSize = ImVec2(s.x, s.y - HEAD);
        if (open == "World") worldSettings(); else if (open == "Film") filmPanel(); else if (open == "Hierarchy") hierarchy(); else if (open == "Arrange") arrangeWindow(); else inspector();
        fillAround(a.x, a.y, a.x + s.x, a.y + s.y);
        if (shut) sheet.clear();
    } else if (full) {
        // held sideways every line counts: only the button stands beside the panel. Upright its name is beside it
        const float top = tall ? 42.0f : 0.0f, aside = tall ? 0.0f : 46.0f;
        ImGui::SetNextWindowPos(at);
        ImGui::SetNextWindowSize(tall ? ImVec2(size.x, top) : ImVec2(aside, size.y));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        ImGui::Begin("##title", nullptr, bare);
        ImGui::PopStyleVar();
        plate = true;
        const std::string name = sheet;
        if (phoneButton("back", "back", at.x + 2, at.y + 1, 40, false, "Back")) sheet.clear();
        plate = false;
        if (tall) ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + 46, at.y + 13), IM_COL32(236, 238, 242, 255), T(name.c_str()));
        ImGui::End();
        fillAround(at.x, at.y, at.x + size.x, at.y + size.y);
        sheetAt = ImVec2(at.x + aside, at.y + top); sheetSize = ImVec2(size.x - aside, size.y - top);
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
    checkWindow();
    guideFrame(dt);
    if (statusTime > 0 && full) {
        const ImVec2 t = ImGui::CalcTextSize(statusMsg.c_str(), nullptr, false, size.x * 0.6f), p(at.x + (size.x - t.x) * 0.5f, at.y + size.y - t.y - 22);
        ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(p.x - 12, p.y - 7), ImVec2(p.x + t.x + 12, p.y + t.y + 7), IM_COL32(25, 28, 33, 240), 9);
        ImGui::GetForegroundDrawList()->AddText(nullptr, 0, p, IM_COL32(236, 238, 242, 255), statusMsg.c_str(), nullptr, size.x * 0.6f);
    }
    // what a pointer is told when it rests on something only lies under a finger
    ImGuiContext& c = *ImGui::GetCurrentContext();
    if (!c.DragDropActive) for (ImGuiWindow* w : c.Windows) if (w->Active && (w->Flags & ImGuiWindowFlags_Tooltip)) w->Hidden = true;
    shell.wantsText = io.WantTextInput;
}

}  // namespace vxe
