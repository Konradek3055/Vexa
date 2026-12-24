// The settings of the program. Every row says what it does in one line below it when that is not plain.
#include "editor_settings.h"
#include "../../src/app/convert/convert.h"
#ifndef __ANDROID__
#include "mcp.h"
#endif

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <fstream>

#include "../../src/app/exporter.h"
#include "settings.h"

#include "lang.h"
#include "shortcuts.h"

namespace vxe {

bool toggle(const char* id, bool* on) {
    const float h = std::round(ImGui::GetFrameHeight() * 0.72f), w = std::round(h * 1.85f), full = ImGui::GetFrameHeight();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool hit = ImGui::InvisibleButton(id, ImVec2(w, full), ImGuiButtonFlags_EnableNav);
    if (hit) *on = !*on;
    float& at = *ImGui::GetStateStorage()->GetFloatRef(ImGui::GetItemID(), *on ? 1.0f : 0.0f);
    at += std::clamp((*on ? 1.0f : 0.0f) - at, -ImGui::GetIO().DeltaTime * 8, ImGui::GetIO().DeltaTime * 8);
    const float y = p.y + (full - h) / 2;
    const auto mix = [&](float a, float b) { return a + (b - a) * at; };
    ImVec4 c(mix(0.24f, accentNow.r), mix(0.26f, accentNow.g), mix(0.30f, accentNow.b), 1);
    if (ImGui::IsItemHovered()) { c.x = std::min(1.0f, c.x + 0.05f); c.y += 0.05f; c.z += 0.05f; }
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(ImVec2(p.x, y), ImVec2(p.x + w, y + h), ImGui::GetColorU32(c), h / 2);
    d->AddCircleFilled(ImVec2(p.x + h / 2 + at * (w - h), y + h / 2), h / 2 - 2.5f, ImGui::GetColorU32(ImVec4(1, 1, 1, 1)));
    return hit;
}

static const char* const RAY_KEYS[RAY_PARTS] = {"ray_on_sun", "ray_on_lamps", "ray_on_mirror", "ray_on_light", "ray_on_haze", "ray_on_mirrors", "ray_on_glass", "ray_on_corners", "ray_on_soft_lamps", "ray_on_rooms"};

void loadRays(SceneRenderer& r) {
    const Json& j = settings();
    const int level = (int)j["rays"].num(-1);
    r.rayWish = level > RaysPath ? (int)RaysHigh : std::max(level, -1);
    for (int i = 0; i < RAY_PARTS; i++) r.rayParts.on[i] = (signed char)std::clamp((int)j[RAY_KEYS[i]].num(-1), -1, 1);
}

bool rayRows(int& level, RayParts& parts, int quality, float at, float width) {
    bool ch = false;
    const auto label = [&](const char* t) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(T(t)); ImGui::SameLine(at); };
    const auto tip = [](const char* t) { if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", T(t)); };
    static int before = RaysHigh;                                               // the level that path tracing was turned on over
    bool path = level == RaysPath;
    label("Path tracing");
    if (toggle("##path", &path)) { if (path) before = level; level = path ? (int)RaysPath : before; ch = true; }
    tip("All of the light is followed by rays, over four surfaces: shadows, reflections and bounced light at once. The most real picture and the slowest one");
    ImGui::BeginDisabled(path);
    label("Ray tracing");
    ImGui::SetNextItemWidth(std::min(300.0f, width - at));
    static const char* const names[] = {"By the quality", "Off", "Minimum", "Medium", "High", "Ultra"};
    const int skip = quality < 0 ? 1 : 0;                                       // a film says how much it wants
    int now = std::clamp(path ? 5 : level + 1, skip, 5) - skip;
    if (ImGui::Combo("##rays", &now, names + skip, 6 - skip)) {
        level = now + skip - 1;
        for (int i = 0; i <= PartLight; i++) parts.on[i] = -1;
        parts.on[PartRooms] = -1;                                               // a level begins with its own parts
        ch = true;
    }
    tip(quality < 0 ? "How many rays there are" : "How many rays there are. By the quality: High when the quality is Ultra, otherwise none");
    const Quality all = Quality().withRays(level < 0 ? quality >= 3 ? 3 : 0 : level, false, parts);
    const bool has[RAY_PARTS] = {all.raySun, all.rayLamps > 0, all.rayMirror, all.rayBounce, all.rayHaze, all.rayMirrors, all.rayGlass, all.rayCorners, all.raySoftLamps, all.probeRays > 0};
    static const struct { const char *name, *help; } rows[RAY_PARTS] = {
        {"Shadows of the sun", "Sharp where they begin, softer farther away. Off: shadow maps"},
        {"Shadows of lamps", "Lamps that have no shadow map cast shadows too"},
        {"Reflections", "Mirrors show what is not on the screen too"},
        {"Bounced light", "Surfaces throw light and colour at each other"},
        {"Light in the haze", "Shafts of light from the sun and from lamps, with the shadows of everything in them. The scene needs haze"},
        {"Mirrors in mirrors", "What is seen in a mirror mirrors too, up to five times. Turns the reflections on"},
        {"Glass and water", "Clear glass and water mirror what is around them, also what is not on the screen"},
        {"Dark corners", "Ambient occlusion by rays: also from what the camera does not see"},
        {"Soft shadows of all lamps", "Every lamp has rays instead of a shadow map: soft far from the thing, sharp near it"},
        {"Light of rooms", "Points in the air remember the light around them: it goes on from wall to wall, also where the camera does not look"}};
    static const int order[RAY_PARTS] = {PartSun, PartLamps, PartReflections, PartLight, PartRooms, PartHaze, PartMirrors, PartGlass, PartCorners, PartSoftLamps};
    for (const int i : order) {
        if (i == PartHaze) { ImGui::EndDisabled(); ImGui::Dummy(ImVec2(0, 2)); ImGui::TextDisabled("Extras that no level has, not even path tracing"); }
        bool on = has[i];
        ImGui::PushID(i);
        label(rows[i].name);
        if (toggle("##v", &on)) { parts.on[i] = on ? 1 : 0; if (i == PartReflections && !on) parts.on[PartMirrors] = 0; if (i == PartLamps && !on) parts.on[PartSoftLamps] = 0; ch = true; }
        tip(rows[i].help);
        ImGui::PopID();
    }
    return ch;
}

bool raySettings(gpu::Device& dev, int quality, float at, float width) {
    if (!dev.caps().rayQuery) { ImGui::TextUnformatted("Ray tracing"); ImGui::SameLine(at); ImGui::TextDisabled("This card, or this graphics API, has none"); return false; }
    Json& j = settings();
    int level = (int)j["rays"].num(-1);
    if (level > RaysPath) level = RaysHigh;                                     // "by hand", as it was before there were switches
    RayParts parts;
    for (int i = 0; i < RAY_PARTS; i++) parts.on[i] = (signed char)std::clamp((int)j[RAY_KEYS[i]].num(-1), -1, 1);
    if (!rayRows(level, parts, quality, at, width)) return false;
    j.set("rays", level);
    for (int i = 0; i < RAY_PARTS; i++) j.set(RAY_KEYS[i], (int)parts.on[i]);
    return true;
}

void applyLanguage() { setLanguage(settings()["language"].str()); }

namespace {

struct Rows {
    float w, at;
    bool changed = false;
    Json& s = settings();

    void label(const char* t) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(T(t));
        ImGui::SameLine(at);
        ImGui::SetNextItemWidth(std::min(300.0f, w - at));
    }
    void help(const char* t) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + at);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::min(520.0f, w - at));
        ImGui::TextDisabled("%s", T(t));
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, 2));
    }
    template <class V> void keep(const char* key, const V& v) { s.set(key, v); changed = true; }

    bool check(const char* name, const char* key, bool def) {
        label(name);
        bool b = s[key].boolean(def);
        ImGui::PushID(key);
        if (toggle("##v", &b)) keep(key, b);
        ImGui::PopID();
        return b;
    }
    /** A choice between numbers. */
    template <int N> double choose(const char* name, const char* key, double def, const double (&values)[N], const char* const (&names)[N], int count = N) {
        label(name);
        const double now = s[key].num(def);
        int i = 0;
        for (int k = 0; k < count; k++) if (std::fabs(values[k] - now) < std::fabs(values[i] - now)) i = k;
        ImGui::PushID(key);
        if (ImGui::Combo("##v", &i, names, count)) keep(key, values[i]);
        ImGui::PopID();
        return s[key].num(def);
    }
    double slide(const char* name, const char* key, double def, float lo, float hi, const char* format, bool log = false) {
        label(name);
        float v = std::clamp((float)s[key].num(def), lo, hi);
        ImGui::PushID(key);
        if (ImGui::SliderFloat("##v", &v, lo, hi, format, ImGuiSliderFlags_AlwaysClamp | (log ? ImGuiSliderFlags_Logarithmic : 0))) keep(key, std::round((double)v * 1000) / 1000);
        if (ImGui::BeginPopupContextItem("back")) { if (ImGui::MenuItem("As it was at first")) keep(key, def); ImGui::EndPopup(); }
        ImGui::PopID();
        return v;
    }
};

void general(Rows& r, Shell& shell, bool inEditor) {
    r.label("Language");
    const std::string now = r.s["language"].str();
    const char* shown = "As the system";
    for (const Language& l : languages()) if (l.code == now) shown = l.name.c_str();
    if (ImGui::BeginCombo("##language", now.empty() ? T(shown) : shown)) {
        if (ImGui::Selectable("As the system", now.empty())) { r.keep("language", std::string()); applyLanguage(); }
        for (const Language& l : languages()) if (ImGui::Selectable(l.name.c_str(), l.code == now)) { r.keep("language", l.code); applyLanguage(); }
        ImGui::EndCombo();
    }
    r.label("Colour");
    const bool narrow = r.w < 260;
    for (int i = 0; i < IM_ARRAYSIZE(ACCENTS); i++) {
        const Accent& a = ACCENTS[i];
        if (i && (i % 4 || ImGui::GetContentRegionAvail().x > 0) && !(narrow && i % 4 == 0)) ImGui::SameLine(0, 6); else if (i) ImGui::SetCursorPosX(r.at);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##accent", ImVec2(26, 26))) { r.keep("accent", std::string(a.name)); applyTheme(shell.phone); }
        ImGui::PopID();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(a.name));
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddCircleFilled(ImVec2(p.x + 13, p.y + 13), 10, ImGui::GetColorU32(ImVec4(a.r, a.g, a.b, 1)), 32);
        if (accentNow.name == a.name) d->AddCircle(ImVec2(p.x + 13, p.y + 13), 12.5f, IM_COL32(236, 238, 242, 255), 32, 1.6f);
    }
    const double zoom[] = {0.75, 0.85, 1, 1.2, 1.4, 1.7};
    const char* const sizes[] = {"Very small", "Small", "Normal", "Large", "Very large", "Huge"};
    const double before = r.s["zoom"].num(1), z = r.choose("Size of the interface", "zoom", 1, zoom, sizes);
    if (z != before) shell.scale *= (float)(z / before);
    if (shell.phone) {
        const double turns[] = {0, 1, 2};
        const char* const names[] = {"Turns with the phone", "Always lying (landscape)", "Always standing (portrait)"};
        const double was = r.s["turn"].num(0);
        if (const double t = r.choose("Screen", "turn", 0, turns, names); t != was && shell.turn) shell.turn((int)t);
    } else {
        r.label("Folder of projects");
        std::string f = shell.projects;
        if (ImGui::InputText("##folder", &f, ImGuiInputTextFlags_EnterReturnsTrue) || (ImGui::IsItemDeactivatedAfterEdit() && !f.empty())) { shell.projects = f; r.keep("projects_folder", f); }
        r.check("Open the last project", "open_last", false);
        r.help("When the program starts, instead of the list of projects.");
        r.label("Blender");
        std::string b = r.s["blender"].str();
        static std::string found = convert::blender();
        if (ImGui::InputText("##blender", &b)) { r.keep("blender", b); convert::setBlender(b); found = convert::blender(); }
        if (!found.empty()) r.help(found.c_str());
        r.help(found.empty() ? "The path of blender.exe, if it is installed. .blend files are read without it too, but then without modifiers, bones and animations." : "It reads .blend files in the background, with modifiers, bones and animations.");
    }
    const double minutes[] = {0, 1, 3, 5, 10, 20};
    const char* const every[] = {"Never", "Every minute", "Every 3 minutes", "Every 5 minutes", "Every 10 minutes", "Every 20 minutes"};
    r.choose("Automatic copies", "autosave", 3, minutes, every);
    r.help("A copy of the unsaved project beside it, in the folder .vx. Your own file is never touched; after a crash the editor offers the copy.");
    const double steps[] = {50, 200, 500, 1000};
    const char* const undo[] = {"50 steps", "200 steps", "500 steps", "1000 steps"};
    r.choose("Steps of undo", "undo_steps", 200, steps, undo);
    if (inEditor && !shell.phone) r.check("Save before a game starts", "save_before_play", false);
    r.check("The sign when the program starts", "opening", true);
}

void graphics(Rows& r, Shell& shell, gpu::Device& dev, std::string& api) {
    const double levels[] = {0, 1, 2, 3};
    const char* const names[] = {"Low", "Medium", "High", "Ultra"};
    const int q = (int)r.choose("Quality", "quality", shell.phone ? 0 : 2, levels, names);
    if (raySettings(dev, q, r.at, r.w)) r.changed = true;
#ifdef _WIN32
    if (!shell.phone) {
        const std::pair<const char*, const char*> apis[] = {{"auto", "By itself"}, {"d3d12", "Direct3D 12"}, {"vulkan", "Vulkan"}, {"d3d11", "Direct3D 11"}};
        const std::string now = r.s["api"].str().empty() ? "auto" : r.s["api"].str();
        const char* shown = "By itself";
        for (auto& [a, n] : apis) if (now == a) shown = n;
        r.label("Graphics API");
        if (ImGui::BeginCombo("##api", T(shown))) { for (auto& [a, n] : apis) if (ImGui::Selectable(L(n), now == a) && now != a) { r.keep("api", std::string(a)); api = a; } ImGui::EndCombo(); }
        r.help("XeSS and DLSS need Direct3D 12. FSR runs there too; on Vulkan it is the version of Arm.");
    }
#else
    (void)api;
#endif
    using gpu::Upscaler;
    const Upscaler all[] = {Upscaler::Own, Upscaler::FSR, Upscaler::XeSS, Upscaler::DLSS, Upscaler::GSR};
    const Upscaler now = (Upscaler)std::clamp((int)r.s["upscaler"].num(0), 0, 4);
    r.label("Upscaling");
    const auto called = [&](Upscaler u) { const std::string n = dev.name(u); return !n.empty() ? n : std::string(u == Upscaler::FSR ? "AMD FSR" : u == Upscaler::XeSS ? "Intel XeSS" : u == Upscaler::DLSS ? "NVIDIA DLSS" : u == Upscaler::GSR ? "Snapdragon GSR 2" : "Vexa"); };
    if (ImGui::BeginCombo("##upscaler", called(dev.can(now) ? now : Upscaler::Own).c_str())) {
        for (Upscaler u : all) {
            if (shell.phone && !dev.can(u)) continue;
#ifdef _WIN32
            if (!dev.can(u) && dev.api() != gpu::Api::D3D12) {
                if (ImGui::Selectable((called(u) + "  (" + gpu::apiName(gpu::Api::D3D12) + ")").c_str(), u == now)) { r.keep("upscaler", (int)u); r.keep("api", std::string("d3d12")); api = "d3d12"; }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Needs Direct3D 12. A click opens the editor again with it.");
                continue;
            }
#endif
            ImGui::BeginDisabled(!dev.can(u));
            if (ImGui::Selectable(called(u).c_str(), u == now)) r.keep("upscaler", (int)u);
            ImGui::EndDisabled();
            if (!dev.can(u) && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) { const std::string why = dev.why(u); ImGui::SetTooltip("%s", why.empty() ? T("Only on Windows, with Direct3D 12") : why.c_str()); }
        }
        ImGui::EndCombo();
    }
    const double part[] = {0, 2, 1.5, 1.25, 1, 0.77, 0.667, 0.588, 0.5, 0.334};
    const char* const size[] = {"By the quality", "200% - Four points for a pixel", "150% - Very sharp", "125% - Sharper", "100% - Native", "77% - Ultra quality", "67% - Quality", "59% - Balanced", "50% - Performance", "33% - Ultra performance"};
    r.choose("Size of the scene", "scene_size", 0, part, size);
    r.help("The scene is drawn smaller and put together to a full picture from several frames.");
    const double rates[] = {0, 30, 60, 120};
    const char* const goals[] = {"As it comes", "30 frames", "60 frames", "120 frames"};
    r.choose("Keep the speed at", "fps", shell.phone ? (q == 3 ? 30 : 60) : 0, rates, goals);
    r.help("When a scene is too much for the card, it gets smaller by itself until the speed is reached.");
    if (!shell.phone) {
        const double limits[] = {0, -1, 30, 60, 120, 144, 240};
        const char* const limit[] = {"As the screen (VSync)", "None", "30 frames", "60 frames", "120 frames", "144 frames", "240 frames"};
        r.choose("Limit of frames", "frame_limit", 0, limits, limit);
        r.check("Rest in the background", "rest", true);
        r.help("Fewer frames while another window is used, so that the card stays cool. A running game goes on.");
    }
}

void scene(Rows& r) {
    r.slide("Flying speed", "fly_speed", 8, 0.5f, 200, "%.1f m/s", true);
    r.slide("Speed of the mouse", "mouse", 1, 0.2f, 4, "%.2f×", true);
    r.check("Up and down reversed", "mouse_reversed", false);
    r.slide("Speed of the wheel", "wheel", 1, 0.2f, 4, "%.2f×", true);
    ImGui::Dummy(ImVec2(0, 6));
    r.check("Floor grid", "grid", true);
    r.check("Snap to grid", "snap", false);
    r.slide("Move step", "snap_move", 0.5, 0.01f, 10, "%.2f m", true);
    r.slide("Rotation step", "snap_rot", 15, 1, 90, "%.0f°");
    r.slide("Scale step", "snap_scale", 0.1, 0.01f, 2, "%.2f", true);
    r.help("Hold Ctrl while dragging to switch the steps on or off for a moment.");
    ImGui::Dummy(ImVec2(0, 6));
    r.check("Collision shapes", "show_colliders", true);
    r.slide("Size of the handles", "handles", 1, 0.6f, 2, "%.2f×");
}

void scripts(Rows& r) {
    r.slide("Size of the letters", "code_size", 15, 10, 30, "%.0f");
    r.slide("Space between the lines", "code_lines", 1.15, 1, 1.8f, "%.2f");
    const double tabs[] = {2, 4, 8};
    const char* const wide[] = {"2 spaces", "4 spaces", "8 spaces"};
    r.choose("Tabulator", "code_tab", 4, tabs, wide);
    r.check("Suggestions while typing", "code_complete", true);
    r.help("Ctrl+Space always shows them.");
    r.check("Close brackets by itself", "code_pairs", true);
    r.check("Line numbers", "code_numbers", true);
    r.check("Break long lines", "code_wrap", false);
    r.check("Show spaces", "code_spaces", false);
    r.check("Fold blocks", "code_fold", false);
    r.check("Small map of the file", "code_map", false);
}

void keys(Rows& r) {
    struct Key { const char *keys, *what; };
    const auto list = [&](const char* title, std::initializer_list<Key> all) {
        ImGui::SeparatorText(T(title));
        if (!ImGui::BeginTable(title, 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) return;
        ImGui::TableSetupColumn("##k", ImGuiTableColumnFlags_WidthFixed, std::min(250.0f, r.w * 0.45f));
        ImGui::TableSetupColumn("##w");
        for (const Key& k : all) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(T(k.keys)); ImGui::TableNextColumn(); ImGui::TextDisabled("%s", T(k.what)); }
        ImGui::EndTable();
    };
    list("Scene", {{"Right button + mouse", "looking around"}, {"Right button + W S A D, Q E", "flying (Shift: faster, wheel: speed)"}, {"Alt + left button", "around a point"}, {"Middle button", "moving the view"}, {"Wheel", "nearer and farther"},
                   {"Ctrl while dragging", "steps on or off"}, {"Shift + the middle of the arrows", "over what is under the mouse"}, {"Drag in the empty scene", "a frame: selects what is in it"},
                   {"Shift or Ctrl + click", "one more object"}, {"Ctrl+1 … 9", "remember the view"}, {"1 … 9", "go to the view"}});
    ImGui::SeparatorText(T("Your keys"));
    ImGui::TextDisabled("Click a key, then press the one you want. Esc leaves it as it is.");
    static std::string waits;
    if (!waits.empty() && !ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) waits.clear();
    if (ImGui::BeginTable("own keys", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("##w", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##k", ImGuiTableColumnFlags_WidthFixed, 150);
        ImGui::TableSetupColumn("##r", ImGuiTableColumnFlags_WidthFixed, 70);
        for (Shortcut& s : shortcuts()) {
            ImGui::PushID(s.id);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(T(s.name));
            const Shortcut* same = nullptr;
            for (const Shortcut& o : shortcuts()) if (&o != &s && o.now == s.now) same = &o;
            if (same) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1, 0.62f, 0.35f, 1), T("the same as: %s"), T(same->name)); }
            ImGui::TableNextColumn();
            if (waits == s.id) {
                ImGui::PushStyleColor(ImGuiCol_Button, accentVec(0.5f));
                ImGui::Button(L("Press a key…"), ImVec2(-1, 0));
                ImGui::PopStyleColor();
                if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) waits.clear();
                else for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; k++) {
                    if (k == ImGuiKey_Escape || (k >= ImGuiKey_LeftCtrl && k <= ImGuiKey_RightSuper) || (k >= ImGuiKey_GamepadStart && k < ImGuiKey_NamedKey_END) || !ImGui::IsKeyPressed((ImGuiKey)k, false)) continue;
                    keepShortcut(s, k | (ImGui::GetIO().KeyMods & ~ImGuiMod_Super));
                    waits.clear();
                    break;
                }
            } else if (ImGui::Button(chordName(s.now).c_str(), ImVec2(-1, 0))) waits = s.id;
            ImGui::TableNextColumn();
            if (s.now != s.usual && ImGui::Button("As it was", ImVec2(-1, 0))) keepShortcut(s, s.usual);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (choosingKey && waits.empty()) choosingKey = false;             // one frame later, so that the new key does not act at once
    else choosingKey = !waits.empty();
    list("Mouse and files", {{"A file onto the window", "import of a model, texture, sound or script"}, {"A file of the project onto an object", "texture, model or behaviour of the object"}});
}

void ai(float w) {
#ifndef __ANDROID__
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::min(640.0f, w));
    ImGui::TextUnformatted("AI programs can build with this engine: they get tools for scenes, scripts, blueprints, films, pictures and exports (Model Context Protocol). What they change appears in the open editor.");
    ImGui::TextDisabled("They only write inside the folder of projects. Copy the line for your program into a terminal, or the text into its settings, and start it again.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 6));
    static const std::vector<McpClient> all = mcpClients(exporter::selfPath());
    static int copied = -1;
    for (int i = 0; i < (int)all.size(); i++) {
        ImGui::PushID(i);
        ImGui::TextUnformatted(all[(size_t)i].name);
        std::string t = all[(size_t)i].text;
        const float lines = 1 + (float)std::count(t.begin(), t.end(), '\n'), width = std::min(640.0f, w) - 100;
        ImGui::SetNextItemWidth(width);
        ImGui::InputTextMultiline("##t", &t, ImVec2(width, ImGui::GetTextLineHeight() * lines + ImGui::GetStyle().FramePadding.y * 2 + (lines > 1 ? 0.0f : 2.0f)), ImGuiInputTextFlags_ReadOnly);
        ImGui::SameLine(0, 8);
        if (ImGui::Button(copied == i ? L("Copied") : L("Copy"), ImVec2(90, 0))) { ImGui::SetClipboardText(all[(size_t)i].text.c_str()); copied = i; }
        ImGui::Dummy(ImVec2(0, 3));
        ImGui::PopID();
    }
#else
    (void)w;
#endif
}

void about(gpu::Device& dev, float w) {
    ImGui::Text("VX Engine %s", VXE_VERSION);
    ImGui::TextDisabled("%s, %s%s", dev.caps().device.c_str(), gpu::apiName(dev.api()), dev.caps().rayQuery ? T(", ray tracing") : "");
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::min(640.0f, w));
    ImGui::TextUnformatted("The engine and the language VX are open source (MIT). Games made with them are yours, also when you sell them.");
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::TextDisabled("Parts of others: PhysX 5 (NVIDIA, BSD-3), Box2D (MIT), Dear ImGui (MIT), GLFW (zlib), stb, miniaudio, cgltf, ufbx, zstd. The licences of all parts are in LICENCES.txt.");
    for (const gpu::Upscaler u : {gpu::Upscaler::FSR, gpu::Upscaler::XeSS, gpu::Upscaler::DLSS}) if (dev.can(u)) ImGui::BulletText("%s", dev.name(u).c_str());
    if (dev.can(gpu::Upscaler::DLSS)) {
        ImGui::Dummy(ImVec2(0, 4));
        ImGui::TextDisabled("%s", "NVIDIA, the NVIDIA logo, GeForce RTX and DLSS are trademarks and/or registered trademarks of NVIDIA Corporation in the U.S. and other countries.");
        ImGui::TextWrapped("Whoever sells a game with DLSS tells NVIDIA about it: developer.nvidia.com/sw-notification. The mark at the start of the game is part of the licence.");
    }
    ImGui::PopTextWrapPos();
}

}  // namespace

bool SettingsPage::draw(Shell& shell, gpu::Device& dev, float w, bool inEditor) {
    const char* const names[] = {"General", "Graphics", "Scene", "Scripts", "Keys and mouse", "AI programs", "About the program"};
    const char* const marks[] = {"sliders", "image", "scene", "script", "hand", "graph", "cube"};
    const bool wide = w > 620;
    const float side = wide ? 180.0f : 0;
    if (wide) ImGui::BeginChild("sections", ImVec2(side, 0), ImGuiChildFlags_AutoResizeY);
    int n = 0;
    float x = 0;
    for (int i = 0; i < 7; i++) {
        if (shell.phone && (i == Keys || i == Ai)) continue;
        const float each = wide ? side : ImGui::CalcTextSize(T(names[i])).x + 44;
        if (!wide && n && x + each < w) ImGui::SameLine(0, 4); else x = 0;
        x += each + 4;
        n++;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##section", ImVec2(each, wide ? 34.0f : 38.0f))) page = i;
        ImGui::PopID();
        const bool hot = ImGui::IsItemHovered();
        ImDrawList* d = ImGui::GetWindowDrawList();
        if (page == i || hot) d->AddRectFilled(p, ImVec2(p.x + each, p.y + (wide ? 34.0f : 38.0f)), page == i ? accent32(34) : IM_COL32(255, 255, 255, 14), 6);
        const ImU32 c = page == i ? accent32(255) : IM_COL32(150, 156, 168, 255);
        icons::draw(marks[i], p.x + 8, p.y + (wide ? 8.0f : 10.0f), 18, c);
        d->AddText(ImVec2(p.x + 34, p.y + (wide ? 8.0f : 10.0f)), page == i ? IM_COL32(236, 238, 242, 255) : IM_COL32(190, 196, 206, 255), T(names[i]));
    }
    if (wide) { ImGui::EndChild(); ImGui::SameLine(0, 24); }
    else ImGui::Dummy(ImVec2(0, 6));
    const float room = wide ? w - side - 24 : w;
    // the names get as much room as the longest of them needs in this language
    Rows r{room, std::min(room * 0.46f, 272.0f)};
    ImGui::BeginGroup();
    ImGui::PushFont(nullptr, 20); ImGui::TextUnformatted(T(names[page])); ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 4));
    if (page == General) general(r, shell, inEditor);
    else if (page == Graphics) graphics(r, shell, dev, api);
    else if (page == Scene) scene(r);
    else if (page == Scripts) scripts(r);
    else if (page == Keys) keys(r);
    else if (page == Ai) ai(room);
    else about(dev, room);
    if (page <= Scripts) {
        ImGui::Dummy(ImVec2(0, 14));
        if (ImGui::Button("This page as it was at first")) {
            static const std::vector<const char*> of[] = {{"language", "accent", "autosave", "undo_steps", "open_last", "save_before_play", "opening"}, {"quality", "rays", "ray_on_sun", "ray_on_lamps", "ray_on_mirror", "ray_on_light", "ray_on_haze", "ray_on_mirrors", "ray_on_glass", "ray_on_corners", "ray_on_soft_lamps", "ray_on_rooms", "upscaler", "scene_size", "fps", "frame_limit", "rest"},
                {"fly_speed", "mouse", "mouse_reversed", "wheel", "grid", "snap", "snap_move", "snap_rot", "snap_scale", "show_colliders", "handles"},
                {"code_size", "code_lines", "code_tab", "code_complete", "code_pairs", "code_numbers", "code_wrap", "code_spaces", "code_fold", "code_map"}};
            for (const char* k : of[page]) r.s.erase(k);
            applyLanguage();
            applyTheme(shell.phone);
            r.changed = true;
        }
        if (page == General && inEditor && !shell.phone) { ImGui::SameLine(0, 8); if (ImGui::Button("Restore the window layout")) restoreLayout = true; }
    }
    ImGui::EndGroup();
    if (r.changed) saveSettingsFile();
    return r.changed;
}

}  // namespace vxe
