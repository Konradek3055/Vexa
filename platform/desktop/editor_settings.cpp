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
#include "shelf.h"

#include "lang.h"
#include "shortcuts.h"
#include "update.h"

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
    r.glowWish = std::clamp((int)j["afterglow"].num(-1), -1, 4);
    r.rayWish = level > RaysPath ? (int)RaysHigh : std::max(level, -1);
    for (int i = 0; i < RAY_PARTS; i++) r.rayParts.on[i] = (signed char)std::clamp((int)j[RAY_KEYS[i]].num(-1), -1, 1);
}

bool rayRows(int& level, RayParts& parts, int quality, float at, float width) {
    bool ch = false;
    const auto label = [&](const char* t) { ImGui::AlignTextToFramePadding(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + at - 10); ImGui::TextUnformatted(T(t)); ImGui::PopTextWrapPos(); ImGui::SameLine(at); };
    const auto tip = [](const char* t) { if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", T(t)); };
    static int before = RaysHigh;                                               // the level that path tracing was turned on over
    bool path = level == RaysPath;
    label("Path tracing");
    if (toggle("##path", &path)) { if (path) before = level; level = path ? (int)RaysPath : before; ch = true; }
    tip("All lighting is computed with rays over up to four surface interactions, including shadows, reflections and global illumination. Highest quality and highest cost");
    ImGui::BeginDisabled(path);
    label("Ray tracing");
    ImGui::SetNextItemWidth(std::min(300.0f, width - at));
    static const char* const names[] = {"From quality preset", "Off", "Minimum", "Medium", "High", "Ultra"};
    const int skip = quality < 0 ? 1 : 0;                                       // a film says how much it wants
    int now = std::clamp(path ? 5 : level + 1, skip, 5) - skip;
    if (ImGui::Combo("##rays", &now, names + skip, 6 - skip)) {
        level = now + skip - 1;
        for (int i = 0; i <= PartLight; i++) parts.on[i] = -1;
        parts.on[PartRooms] = -1;                                               // a level begins with its own parts
        ch = true;
    }
    tip(quality < 0 ? "Number of rays" : "Number of rays. From quality preset: High when the quality is Ultra, otherwise off");
    const Quality all = Quality().withRays(level < 0 ? quality >= 3 ? 3 : 0 : level, false, parts);
    const bool has[RAY_PARTS] = {all.raySun, all.rayLamps > 0, all.rayMirror, all.rayBounce, all.rayHaze, all.rayMirrors, all.rayGlass, all.rayCorners, all.raySoftLamps, all.probeRays > 0};
    static const struct { const char *name, *help; } rows[RAY_PARTS] = {
        {"Sun shadows", "Contact-hardening shadows: sharp near the object, softer with distance. When disabled, shadow maps are used"},
        {"Light source shadows", "Enables shadows for lights without a shadow map"},
        {"Reflections", "Includes objects outside the screen in reflections"},
        {"Global illumination", "Computes light and colour reflected between surfaces"},
        {"Volumetric lighting", "Light shafts from the sun and light sources, including object shadows. Requires haze in the scene"},
        {"Recursive reflections", "Computes up to five consecutive reflections. Enables reflections"},
        {"Glass and water", "Ray-traced reflections on clear glass and water, including objects outside the screen"},
        {"Ray-traced ambient occlusion", "Includes geometry that is not visible to the camera"},
        {"Soft shadows for all lights", "Uses rays instead of shadow maps for every light: shadows are sharp near the object and softer with distance"},
        {"Indoor light probes", "Light probes store multi-bounce indirect lighting, including lighting outside the camera view"}};
    static const int order[RAY_PARTS] = {PartSun, PartLamps, PartReflections, PartLight, PartRooms, PartHaze, PartMirrors, PartGlass, PartCorners, PartSoftLamps};
    for (const int i : order) {
        if (i == PartHaze) { ImGui::EndDisabled(); ImGui::Dummy(ImVec2(0, 2)); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width); ImGui::TextDisabled("Additional options not included in any level, including path tracing"); ImGui::PopTextWrapPos(); }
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
    if (!dev.caps().rayQuery) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Ray tracing"); ImGui::SameLine(at); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width - at); ImGui::TextDisabled("Not supported by this graphics card or graphics API"); ImGui::PopTextWrapPos(); return false; }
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

/** The entries of a list that opens lie further apart under a finger. */
struct Roomy {
    Roomy() { const ImVec2 s = ImGui::GetStyle().ItemSpacing; ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(s.x, fingers ? 16 : s.y)); }
    ~Roomy() { ImGui::PopStyleVar(); }
};

struct Rows {
    float w, at;
    bool changed = false;
    Json& s = settings();

    void label(const char* t) {
        ImGui::AlignTextToFramePadding();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + at - 12);
        ImGui::TextUnformatted(T(t));
        ImGui::PopTextWrapPos();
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
        { const Roomy roomy; if (ImGui::Combo("##v", &i, names, count)) keep(key, values[i]); }
        ImGui::PopID();
        return s[key].num(def);
    }
    double slide(const char* name, const char* key, double def, float lo, float hi, const char* format, bool log = false) {
        label(name);
        float v = std::clamp((float)s[key].num(def), lo, hi);
        ImGui::PushID(key);
        if (ImGui::SliderFloat("##v", &v, lo, hi, format, ImGuiSliderFlags_AlwaysClamp | (log ? ImGuiSliderFlags_Logarithmic : 0))) keep(key, std::round((double)v * 1000) / 1000);
        if (ImGui::BeginPopupContextItem("back")) { if (ImGui::MenuItem("Restore defaults")) keep(key, def); ImGui::EndPopup(); }
        ImGui::PopID();
        return v;
    }
};

void general(Rows& r, Shell& shell, bool inEditor) {
    r.label("Language");
    const std::string now = r.s["language"].str();
    const char* shown = "System default";
    for (const Language& l : languages()) if (l.code == now) shown = l.name.c_str();
    if (ImGui::BeginCombo("##language", now.empty() ? T(shown) : shown)) {
        if (ImGui::Selectable("System default", now.empty())) { r.keep("language", std::string()); applyLanguage(); }
        for (const Language& l : languages()) if (ImGui::Selectable(l.name.c_str(), l.code == now)) { r.keep("language", l.code); applyLanguage(); }
        ImGui::EndCombo();
    }
    r.label("Accent color");
    const bool narrow = r.w < 260;
    float left = 0;
    for (int i = 0; i < IM_ARRAYSIZE(ACCENTS); i++) {
        const Accent& a = ACCENTS[i];
        const bool full = i && ImGui::GetItemRectMax().x + 6 + 26 > ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x;
        if (i && !full && !(narrow && i % 4 == 0)) ImGui::SameLine(0, 6); else if (i) ImGui::SetCursorPosX(left);
        if (!i) left = ImGui::GetCursorPosX();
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
    const double before = r.s["zoom"].num(1), z = r.choose("Interface scale", "zoom", 1, zoom, sizes);
    if (z != before) shell.scale *= (float)(z / before);
    if (shell.phone) {
        const double turns[] = {0, 1, 2};
        const char* const names[] = {"Auto-rotate", "Landscape", "Portrait"};
        const double was = r.s["turn"].num(0);
        if (const double t = r.choose("Display", "turn", 0, turns, names); t != was && shell.turn) shell.turn((int)t);
    } else {
        r.label("Projects folder");
        std::string f = shell.projects;
        if (ImGui::InputText("##folder", &f, ImGuiInputTextFlags_EnterReturnsTrue) || (ImGui::IsItemDeactivatedAfterEdit() && !f.empty())) { shell.projects = f; r.keep("projects_folder", f); }
        r.check("Open last project on startup", "open_last", false);
        r.help("Skips the project list when the program starts.");
        r.label("Blender");
        std::string b = r.s["blender"].str();
        static std::string found = convert::blender();
        if (ImGui::InputText("##blender", &b)) { r.keep("blender", b); convert::setBlender(b); found = convert::blender(); }
        if (!found.empty()) r.help(found.c_str());
        r.help(found.empty() ? "Path to blender.exe, if installed. Without Blender, .blend files are imported without modifiers, bones and animations." : "Used in the background to import .blend files with modifiers, bones and animations.");
    }
    const double minutes[] = {0, 1, 3, 5, 10, 20};
    const char* const every[] = {"Never", "Every minute", "Every 3 minutes", "Every 5 minutes", "Every 10 minutes", "Every 20 minutes"};
    r.choose("Automatic backups", "autosave", 3, minutes, every);
    r.help("Backups of unsaved changes are stored next to the project in the .vx folder. The project file is not modified. After a crash, the editor offers to restore the backup.");
    const double steps[] = {50, 200, 500, 1000};
    const char* const undo[] = {"50 steps", "200 steps", "500 steps", "1000 steps"};
    r.choose("Undo history", "undo_steps", 200, steps, undo);
    if (inEditor && !shell.phone) r.check("Save before running the game", "save_before_play", false);
    r.check("Show startup logo", "opening", true);
    r.label("Updates");
    ImGui::BeginGroup();
    Updater::get().settingsRows(r.w - r.at);
    ImGui::EndGroup();
    r.check("Check for updates on startup", "update_check", true);
    r.help("Asks GitHub at most every six hours. Nothing is installed without your consent; the list of changes is shown first.");
}

void graphics(Rows& r, Shell& shell, gpu::Device& dev, std::string& api) {
    const double levels[] = {0, 1, 2, 3};
    const char* const names[] = {"Low", "Medium", "High", "Ultra"};
    const int q = (int)r.choose("Quality", "quality", shell.phone ? 0 : 2, levels, names);
    if (shell.phone) {
        const char* tiers[] = {"Light - most phones", "Advanced - strong phones", "Same as on a PC"};
        const int now = std::clamp((int)r.s["phone_tier"].num(0), 0, 2);
        static bool ask = false;
        r.label("Graphics on the phone");
        if (ImGui::BeginCombo("##phone_tier", T(tiers[now]))) {
            for (int i = 0; i < 3; i++) if (ImGui::Selectable(L(tiers[i]), i == now) && i != now) { if (i == 2) ask = true; else r.keep("phone_tier", i); }
            ImGui::EndCombo();
        }
        r.help("Advanced adds light that bounces off surfaces, sharper shadows and a finer image. Needs the quality High or Ultra.");
        if (ask) { ask = false; ImGui::OpenPopup("Full PC graphics"); }
        ImGui::SetNextWindowSize(ImVec2(std::min(420.0f, ImGui::GetMainViewport()->Size.x - 24), 0));
        if (ImGui::BeginPopupModal("Full PC graphics", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
            ImGui::TextWrapped("%s", T("The phone will draw exactly what a PC draws. It can become hot, slow down, drain the battery quickly or close the app. If that happens, the lighter setting can be chosen here again."));
            ImGui::Dummy(ImVec2(0, 6));
            const float half = (ImGui::GetContentRegionAvail().x - 8) / 2;
            if (ImGui::Button("Cancel", ImVec2(half, 40))) ImGui::CloseCurrentPopup();
            ImGui::SameLine(0, 8);
            if (ImGui::Button("Turn on", ImVec2(half, 40))) { r.keep("phone_tier", 2); ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
    }
#ifdef _WIN32
    if (!shell.phone) {
        const std::pair<const char*, const char*> apis[] = {{"auto", "Automatic selection"}, {"d3d12", "Direct3D 12"}, {"vulkan", "Vulkan"}, {"d3d11", "Direct3D 11"}};
        const std::string now = r.s["api"].str().empty() ? "auto" : r.s["api"].str();
        const char* shown = "Automatic selection";
        for (auto& [a, n] : apis) if (now == a) shown = n;
        r.label("Graphics API");
        if (ImGui::BeginCombo("##api", T(shown))) { for (auto& [a, n] : apis) if (ImGui::Selectable(L(n), now == a) && now != a) { r.keep("api", std::string(a)); api = a; } ImGui::EndCombo(); }
        r.help("XeSS and DLSS require Direct3D 12. FSR is available on Direct3D 12 and, in the Arm version, on Vulkan.");
    }
#else
    (void)api;
#endif
    using gpu::Upscaler;
    const Upscaler all[] = {Upscaler::Own, Upscaler::FSR, Upscaler::XeSS, Upscaler::DLSS, Upscaler::GSR};
    const Upscaler now = (Upscaler)std::clamp((int)r.s["upscaler"].num(0), 0, 4);
    r.label("Upscaling");
    const auto called = [&](Upscaler u) { const std::string n = dev.name(u); return !n.empty() ? n : std::string(u == Upscaler::FSR ? shell.phone ? "Arm ASR (FSR 2)" : "AMD FSR" : u == Upscaler::XeSS ? "Intel XeSS" : u == Upscaler::DLSS ? "NVIDIA DLSS" : u == Upscaler::GSR ? "Snapdragon GSR 2" : "Vexa"); };
    {
    const Roomy roomy;
    if (ImGui::BeginCombo("##upscaler", called(dev.can(now) ? now : Upscaler::Own).c_str())) {
        for (Upscaler u : all) {
            if (shell.phone ? u == Upscaler::XeSS || u == Upscaler::DLSS : u == Upscaler::GSR) continue;       // only for PCs. Arm's stays in the list: grey, with the reason, where the driver lacks what it needs
#ifdef _WIN32
            if (!dev.can(u) && dev.api() != gpu::Api::D3D12) {
                if (ImGui::Selectable((called(u) + "  (" + gpu::apiName(gpu::Api::D3D12) + ")").c_str(), u == now)) { r.keep("upscaler", (int)u); r.keep("api", std::string("d3d12")); api = "d3d12"; }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Requires Direct3D 12. Click to restart the editor with it.");
                continue;
            }
#endif
            ImGui::BeginDisabled(!dev.can(u));
            if (ImGui::Selectable(called(u).c_str(), u == now)) r.keep("upscaler", (int)u);
            ImGui::EndDisabled();
            if (shell.phone && !dev.can(u)) ImGui::TextDisabled("%s", T("Not supported by this graphics card or graphics API"));
            if (!shell.phone && !dev.can(u) && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) { const std::string why = dev.why(u); ImGui::SetTooltip("%s", why.empty() ? T("Available only on Windows with Direct3D 12") : why.c_str()); }
        }
        ImGui::EndCombo();
    }
    }
    const double part[] = {0, 2, 1.5, 1.25, 1, 0.77, 0.667, 0.588, 0.5, 0.334};
    const char* const size[] = {"From quality preset", "200% - Supersampling (4 samples per pixel)", "150% - Supersampling", "125% - Light supersampling", "100% - Native resolution", "77% - Ultra quality", "67% - Quality", "59% - Balanced", "50% - Performance", "33% - Ultra performance"};
    r.choose("Render scale", "scene_size", 0, part, size);
    r.help("The scene is rendered at a lower resolution and reconstructed at full resolution from several frames.");
    const double rates[] = {0, 30, 60, 120};
    const char* const goals[] = {"Unlimited", "30 FPS", "60 FPS", "120 FPS"};
    r.choose("Target frame rate", "fps", shell.phone ? (q == 3 ? 30 : 60) : 0, rates, goals);
    r.help("Automatically reduces the render scale to maintain the target frame rate.");
    if (!shell.phone) {
        const double limits[] = {0, -1, 30, 60, 120, 144, 240};
        const char* const limit[] = {"Display refresh rate (VSync)", "None", "30 FPS", "60 FPS", "120 FPS", "144 FPS", "240 FPS"};
        r.choose("Frame rate limit", "frame_limit", 0, limits, limit);
        r.check("Reduce background activity", "rest", true);
        r.help("Lowers the frame rate while another window is active. A running game is not affected.");
    }
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::SeparatorText("Afterglow");
    {
        const double glow[] = {-1, 0, 1, 2, 3, 4};
        const char* const glows[] = {"As the scene says", "Off", "Low", "Medium", "High", "Ultra"};
        r.choose("Bounced light", "afterglow", -1, glow, glows);
        r.help("The dynamic light of Vexa, with ray tracing and without it. Low: light bounces from surface to surface. Medium: and lights up the air. High: and everything that glows is a light, down to sparks. Ultra: finer cells and a ray for every pixel.");
    }
    const auto rays = [&] { ImGui::Dummy(ImVec2(0, 4)); if (raySettings(dev, q, r.at, r.w)) r.changed = true; };
    if (shell.phone) rays();
    if (!shell.phone) rays();
}

void scene(Rows& r) {
    r.slide("Camera fly speed", "fly_speed", 8, 0.5f, 200, "%.1f m/s", true);
    r.slide("Mouse sensitivity", "mouse", 1, 0.2f, 4, "%.2f×", true);
    r.check("Invert vertical axis", "mouse_reversed", false);
    r.slide("Scroll wheel sensitivity", "wheel", 1, 0.2f, 4, "%.2f×", true);
    ImGui::Dummy(ImVec2(0, 6));
    r.check("Floor grid", "grid", true);
    r.check("Snap to grid", "snap", false);
    r.slide("Move increment", "snap_move", 0.5, 0.01f, 10, "%.2f m", true);
    r.slide("Rotation increment", "snap_rot", 15, 1, 90, "%.0f°");
    r.slide("Scale increment", "snap_scale", 0.1, 0.01f, 2, "%.2f", true);
    r.help("Hold Ctrl while dragging to temporarily toggle snapping.");
    ImGui::Dummy(ImVec2(0, 6));
    r.check("Collision shapes", "show_colliders", true);
    r.slide("Gizmo size", "handles", 1, 0.6f, 2, "%.2f×");
}

void scripts(Rows& r) {
    r.slide("Font size", "code_size", 15, 10, 30, "%.0f");
    r.slide("Line spacing", "code_lines", 1.15, 1, 1.8f, "%.2f");
    const double tabs[] = {2, 4, 8};
    const char* const wide[] = {"2 spaces", "4 spaces", "8 spaces"};
    r.choose("Tab size", "code_tab", 4, tabs, wide);
    r.check("Autocomplete while typing", "code_complete", true);
    r.help("Suggestions can always be opened with Ctrl+Space.");
    r.check("Auto-close brackets", "code_pairs", true);
    r.check("Line numbers", "code_numbers", true);
    r.check("Word wrap", "code_wrap", false);
    r.check("Show whitespace", "code_spaces", false);
    r.check("Code folding", "code_fold", false);
    r.check("Minimap", "code_map", false);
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
    list("Scene", {{"Right mouse button + drag", "look around"}, {"Right mouse button + W S A D, Q E", "fly (Shift: faster, wheel: adjust speed)"}, {"Alt + left mouse button", "orbit"}, {"Middle mouse button", "pan"}, {"Mouse wheel", "zoom"},
                   {"Ctrl while dragging", "toggle snapping"}, {"Shift + center of the move gizmo", "move along the surface under the cursor"}, {"Drag in an empty area", "box selection"},
                   {"Shift or Ctrl + click", "add to selection"}, {"Ctrl+1 … 9", "save view"}, {"1 … 9", "go to view"}});
    ImGui::SeparatorText(T("Keyboard shortcuts"));
    ImGui::TextDisabled("Click a shortcut and press the new key combination. Press Esc to cancel.");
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
            if (same) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1, 0.62f, 0.35f, 1), T("already assigned to: %s"), T(same->name)); }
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
            if (s.now != s.usual && ImGui::Button("Default", ImVec2(-1, 0))) keepShortcut(s, s.usual);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (choosingKey && waits.empty()) choosingKey = false;             // one frame later, so that the new key does not act at once
    else choosingKey = !waits.empty();
    list("Mouse and files", {{"Drag a file onto the window", "import a model, texture, sound or script"}, {"Drag a project file onto an object", "assign the texture, model or behaviour"}});
}

void ai(float w) {
#ifndef __ANDROID__
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::min(640.0f, w));
    ImGui::TextUnformatted("AI applications can work with this engine through the Model Context Protocol (MCP). They receive tools for scenes, scripts, blueprints, films, images and exports. Their changes appear in the open editor.");
    ImGui::TextDisabled("Write access is limited to the projects folder. Copy the command into a terminal, or the configuration into the application's settings, and restart the application.");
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

std::string megabytes(uint64_t b) {
    char t[32];
    if (b >= 1000ull << 20) snprintf(t, sizeof t, "%.1f GB", (double)b / (1 << 30)); else snprintf(t, sizeof t, "%.0f MB", (double)b / (1 << 20));
    return t;
}

/** What is fetched now, with a button that ends it. false: nothing is. */
bool libraryProgress(float w) {
    std::string error;
    const float done = shelf::getting(error);
    if (done < 0) {
        if (!error.empty()) { ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w); ImGui::TextColored(ImVec4(1, 0.5f, 0.42f, 1), "%s", error.c_str()); ImGui::PopTextWrapPos(); }
        return false;
    }
    char t[24];
    snprintf(t, sizeof t, "%.0f%%", (double)done * 100);
    ImGui::ProgressBar(done, ImVec2(std::min(420.0f, w - 100), 0), t);
    ImGui::SameLine(0, 8);
    if (ImGui::Button("Stop", ImVec2(90, 0))) shelf::stopGetting();
    return true;
}

void library(Shell& shell, float w) {
    const auto& all = shelf::packs();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::min(640.0f, w));
    ImGui::TextUnformatted("Photographed materials, models and skies from Poly Haven (CC0: free for any use, no attribution required). Downloaded once and shared by all projects; items that are used are copied into the project.");
    if (shell.phone) ImGui::TextDisabled("Use Wi-Fi: the packs are large.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 8));
    const bool busy = libraryProgress(w);
    ImGui::Dummy(ImVec2(0, 4));
    static std::string asked;                                // the pack that somebody wants to delete
    std::vector<std::string> missing;
    uint64_t rest = 0;
    for (const auto& p : all) {
        ImGui::PushID(p.kind);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(T(p.name));
        ImGui::SameLine(std::min(150.0f, w * 0.3f));
        ImGui::TextDisabled("%d / %d, %s", p.have, p.count, megabytes(p.bytes).c_str());
        ImGui::SameLine(std::min(360.0f, w * 0.62f));
        if (p.have < p.count) { missing.push_back(p.kind); rest += p.bytes - p.here; }
        ImGui::BeginDisabled(busy);
        if (p.have < p.count && ImGui::Button("Download", ImVec2(110, 0))) shelf::get({p.kind});
        if (p.have && p.have < p.count) ImGui::SameLine(0, 6);
        if (p.have && ImGui::Button("Delete", ImVec2(90, 0))) { asked = p.kind; ImGui::OpenPopup("Delete downloaded pack"); }
        ImGui::EndDisabled();
        if (ImGui::BeginPopupModal("Delete downloaded pack", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
            ImGui::TextUnformatted("The files are removed from this computer. Projects keep their own copies, and the pack can be downloaded again.");
            ImGui::Dummy(ImVec2(0, 6));
            if (ImGui::Button("Cancel", ImVec2(150, 34))) ImGui::CloseCurrentPopup();
            ImGui::SameLine(0, 8);
            if (ImGui::Button("Delete", ImVec2(150, 34))) { shelf::removePack(asked); ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(0, 8));
    if (missing.size() > 1) {
        char t[80];
        snprintf(t, sizeof t, T("Download everything (%s)"), megabytes(rest).c_str());
        ImGui::BeginDisabled(busy);
        if (ImGui::Button((std::string(t) + "###all").c_str(), ImVec2(0, 34))) shelf::get(missing);
        ImGui::EndDisabled();
    }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
    ImGui::TextDisabled("Folder: %s", shelf::userLibrary().c_str());
    ImGui::PopTextWrapPos();
}

void about(gpu::Device& dev, float w) {
    ImGui::Text("VX Engine %s", VXE_VERSION);
    ImGui::TextDisabled("%s, %s%s", dev.caps().device.c_str(), gpu::apiName(dev.api()), dev.caps().rayQuery ? T(", ray tracing") : "");
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::min(640.0f, w));
    ImGui::TextUnformatted("The engine and the VX language are open source (MIT license). You own the games you create and may sell them.");
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::TextDisabled("Third-party components: PhysX 5 (NVIDIA, BSD-3), Box2D (MIT), Dear ImGui (MIT), GLFW (zlib), stb, miniaudio, cgltf, ufbx, zstd. All licenses are listed in LICENCES.txt.");
    for (const gpu::Upscaler u : {gpu::Upscaler::FSR, gpu::Upscaler::XeSS, gpu::Upscaler::DLSS}) if (dev.can(u)) ImGui::BulletText("%s", dev.name(u).c_str());
    if (dev.can(gpu::Upscaler::DLSS)) {
        ImGui::Dummy(ImVec2(0, 4));
        ImGui::TextDisabled("%s", "NVIDIA, the NVIDIA logo, GeForce RTX and DLSS are trademarks and/or registered trademarks of NVIDIA Corporation in the U.S. and other countries.");
        ImGui::TextWrapped("Commercial games that include DLSS must be reported to NVIDIA: developer.nvidia.com/sw-notification. The startup logo is required by the license.");
    }
    ImGui::PopTextWrapPos();
}

}  // namespace

void libraryQuestion(Shell& shell) {
    static bool want[3] = {true, true, true};
    static int state = -1;                                   // -1 not looked yet, 0 nothing to ask, 1 ask, 2 open
    if (state < 0) {
        state = 0;
        if (!settings().has("library_asked") && !getenv("VXE_SHOT")) {
            bool all = true, none = true;
            for (const auto& p : shelf::packs()) { all = all && p.have == p.count; none = none && !p.count; }
            if (!all && !none) state = 1;
            if (shell.phone) want[0] = want[1] = want[2] = false;
        }
    }
    if (state == 1) { state = 2; ImGui::OpenPopup("Asset library"); }
    if (state != 2) return;
    const float w = std::min(520.0f, ImGui::GetMainViewport()->Size.x - 24);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(w, 0));
    if (!ImGui::BeginPopupModal("Asset library", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) return;
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted("Photographed materials, models and skies can be downloaded now. They are free for any use and work without internet afterwards. This can be changed at any time in Settings, Asset library.");
    if (shell.phone) ImGui::TextDisabled("Use Wi-Fi: the packs are large.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 6));
    uint64_t sum = 0;
    std::vector<std::string> kinds;
    int n = 0;
    for (const auto& p : shelf::packs()) {
        ImGui::Checkbox((std::string(T(p.name)) + "  (" + megabytes(p.bytes - p.here) + ")###" + p.kind).c_str(), &want[n]);
        if (want[n]) { sum += p.bytes - p.here; kinds.push_back(p.kind); }
        n++;
    }
    ImGui::Dummy(ImVec2(0, 8));
    const float half = (ImGui::GetContentRegionAvail().x - 8) / 2;
    const auto close = [&] { remember("library_asked", true); state = 0; ImGui::CloseCurrentPopup(); };
    if (ImGui::Button("Not now", ImVec2(half, 40))) close();
    ImGui::SameLine(0, 8);
    char t[64];
    snprintf(t, sizeof t, T("Download (%s)"), megabytes(sum).c_str());
    ImGui::BeginDisabled(kinds.empty());
    if (ImGui::Button((std::string(t) + "###get").c_str(), ImVec2(half, 40))) { shelf::get(kinds); close(); }
    ImGui::EndDisabled();
    ImGui::EndPopup();
}

bool SettingsPage::draw(Shell& shell, gpu::Device& dev, float w, bool inEditor) {
    const char* const names[] = {"General", "Graphics", "Scene", "Scripts", "Keyboard and mouse", "AI integration", "Asset library", "Signing", "About VX Engine"};
    const char* const marks[] = {"sliders", "image", "scene", "script", "hand", "graph", "folder", "sliders", "cube"};
    const bool wide = w > 620;
    float side = wide ? 180.0f : 0;
    if (wide) for (const char* n : names) side = std::max(side, ImGui::CalcTextSize(T(n)).x + 48);
    if (wide) ImGui::BeginChild("sections", ImVec2(side, 0), ImGuiChildFlags_AutoResizeY);
    int n = 0;
    float x = 0;
    for (int i = 0; i <= About; i++) {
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
    else if (page == Library) library(shell, room);
    else if (page == Signing) signingRows(shell, room);
    else about(dev, room);
    if (page <= Scripts) {
        ImGui::Dummy(ImVec2(0, 14));
        if (ImGui::Button("Reset this page to defaults")) {
            static const std::vector<const char*> of[] = {{"language", "accent", "autosave", "undo_steps", "open_last", "save_before_play", "opening", "update_check", "update_channel"}, {"quality", "rays", "ray_on_sun", "ray_on_lamps", "ray_on_mirror", "ray_on_light", "ray_on_haze", "ray_on_mirrors", "ray_on_glass", "ray_on_corners", "ray_on_soft_lamps", "ray_on_rooms", "upscaler", "scene_size", "fps", "frame_limit", "rest"},
                {"fly_speed", "mouse", "mouse_reversed", "wheel", "grid", "snap", "snap_move", "snap_rot", "snap_scale", "show_colliders", "handles"},
                {"code_size", "code_lines", "code_tab", "code_complete", "code_pairs", "code_numbers", "code_wrap", "code_spaces", "code_fold", "code_map"}};
            for (const char* k : of[page]) r.s.erase(k);
            applyLanguage();
            applyTheme(shell.phone);
            r.changed = true;
        }
        if (page == General && inEditor && !shell.phone) { ImGui::SameLine(0, 8); if (ImGui::Button("Reset window layout")) restoreLayout = true; }
    }
    ImGui::EndGroup();
    if (r.changed) saveSettingsFile();
    return r.changed;
}

}  // namespace vxe
