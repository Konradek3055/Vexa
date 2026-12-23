// The settings of the program. Every row says what it does in one line below it when that is not plain.
#include "editor_settings.h"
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

namespace vxe {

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
        if (ImGui::Checkbox("##v", &b)) keep(key, b);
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
    }
    const double minutes[] = {0, 1, 3, 5, 10, 20};
    const char* const every[] = {"Never", "Every minute", "Every 3 minutes", "Every 5 minutes", "Every 10 minutes", "Every 20 minutes"};
    r.choose("Automatic copies", "autosave", 3, minutes, every);
    r.help("A copy of the unsaved project beside it, in the folder .vx. Your own file is never touched; after a crash the editor offers the copy.");
    const double steps[] = {50, 200, 500, 1000};
    const char* const undo[] = {"50 steps", "200 steps", "500 steps", "1000 steps"};
    r.choose("Steps of undo", "undo_steps", 200, steps, undo);
    if (inEditor && !shell.phone) r.check("Save before a game starts", "save_before_play", false);
}

void graphics(Rows& r, Shell& shell, gpu::Device& dev, std::string& api) {
    const double levels[] = {0, 1, 2, 3};
    const char* const names[] = {"Low", "Medium", "High", "Ultra"};
    const int q = (int)r.choose("Quality", "quality", shell.phone ? 0 : 2, levels, names);
    if (dev.caps().rayQuery) {
        const double much[] = {-1, 0, 1, 2, 3, 4, 5, 6};
        const char* const rays[] = {"By the quality", "Off", "Minimum: shadows", "Medium: and reflections", "High: and bounced light", "Ultra: everything, more rays", "Path tracing: the light finds its own way", "By hand"};
        const int now = (int)r.choose("Ray tracing", "rays", -1, much, rays);
        r.help("Sharp and soft shadows as they are, reflections of what is not on the screen, light that surfaces throw at each other. With the quality Ultra it is on High.");
        if (now == 6) {
            r.slide("Shadows: rays to the sun", "ray_sun", 2, 0, 16, "%.0f");
            r.help("More rays: softer and calmer half shadows. Off: shadow maps");
            r.slide("Reflections", "ray_mirror", 0.1, -0.1f, 1, "%.2f");
            r.help("0: only smooth surfaces mirror by rays; 1: rough ones too. Off: only what is on the screen is mirrored");
            r.slide("Bounced light", "ray_bounce", 3, 0, 4, "%.0f");
            r.help("How fine it is: 4 is a ray for every pixel, 3 for 2 × 2, 2 for 3 × 3, 1 for 4 × 4");
            r.slide("How often it bounces", "ray_bounces", 1, 1, 8, "%.0f");
            r.help("1 is fast. From 2 on it is path tracing: rooms are lit as in reality");
            r.slide("Lamps with rays", "ray_lamps", 64, 0, 64, "%.0f");
            r.help("Lamps that have no shadow map. Every one costs a ray in every pixel it reaches");
        }
    } else { r.label("Ray tracing"); ImGui::TextDisabled("This card, or this graphics API, has none"); }
#ifdef _WIN32
    if (!shell.phone) {
        const std::pair<const char*, const char*> apis[] = {{"auto", "By itself"}, {"d3d12", "Direct3D 12"}, {"vulkan", "Vulkan"}, {"d3d11", "Direct3D 11"}};
        const std::string now = r.s["api"].str().empty() ? "auto" : r.s["api"].str();
        const char* shown = "By itself";
        for (auto& [a, n] : apis) if (now == a) shown = n;
        r.label("Graphics API");
        if (ImGui::BeginCombo("##api", T(shown))) { for (auto& [a, n] : apis) if (ImGui::Selectable(L(n), now == a) && now != a) { r.keep("api", std::string(a)); api = a; } ImGui::EndCombo(); }
        r.help("FSR, XeSS and DLSS need Direct3D 12.");
    }
#else
    (void)api;
#endif
    using gpu::Upscaler;
    const Upscaler all[] = {Upscaler::Own, Upscaler::FSR, Upscaler::XeSS, Upscaler::DLSS};
    const Upscaler now = (Upscaler)std::clamp((int)r.s["upscaler"].num(0), 0, 3);
    r.label("Upscaling");
    const auto called = [&](Upscaler u) { const std::string n = dev.name(u); return !n.empty() ? n : std::string(u == Upscaler::FSR ? "AMD FSR" : u == Upscaler::XeSS ? "Intel XeSS" : u == Upscaler::DLSS ? "NVIDIA DLSS" : "Vexa"); };
    if (ImGui::BeginCombo("##upscaler", called(dev.can(now) ? now : Upscaler::Own).c_str())) {
        for (Upscaler u : all) {
            if (shell.phone && u != Upscaler::Own) continue;
            ImGui::BeginDisabled(!dev.can(u));
            if (ImGui::Selectable(called(u).c_str(), u == now)) r.keep("upscaler", (int)u);
            ImGui::EndDisabled();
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
                   {"F", "to the selected object"}, {"Q  W  E  R  T", "hand, move, rotate, scale, all at once"}, {"Ctrl while dragging", "steps on or off"}});
    list("Editor", {{"Ctrl+S", "save"}, {"Ctrl+O", "open"}, {"Ctrl+N", "new project"}, {"Ctrl+Z", "undo"}, {"Ctrl+Y", "redo"}, {"Ctrl+D", "duplicate"}, {"Delete", "delete"}, {"F2", "rename"}, {"Ctrl+P, F5", "start and stop the game"}, {"F12", "picture of the scene"}, {"Ctrl+,", "settings"}});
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
    ImGui::TextDisabled("Parts of others: PhysX 5 (NVIDIA, BSD-3), Box2D (MIT), Dear ImGui (MIT), GLFW (zlib), stb, miniaudio, cgltf. The licences of all parts are in LICENCES.txt.");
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
        if (page == i || hot) d->AddRectFilled(p, ImVec2(p.x + each, p.y + (wide ? 34.0f : 38.0f)), page == i ? IM_COL32(255, 138, 61, 34) : IM_COL32(255, 255, 255, 14), 6);
        const ImU32 c = page == i ? IM_COL32(255, 138, 61, 255) : IM_COL32(150, 156, 168, 255);
        icons::draw(marks[i], p.x + 8, p.y + (wide ? 8.0f : 10.0f), 18, c);
        d->AddText(ImVec2(p.x + 34, p.y + (wide ? 8.0f : 10.0f)), page == i ? IM_COL32(236, 238, 242, 255) : IM_COL32(190, 196, 206, 255), T(names[i]));
    }
    if (wide) { ImGui::EndChild(); ImGui::SameLine(0, 24); }
    else ImGui::Dummy(ImVec2(0, 6));
    const float room = wide ? w - side - 24 : w;
    // the names get as much room as the longest of them needs in this language
    Rows r{room, std::min(room * 0.46f, 230.0f)};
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
            static const std::vector<const char*> of[] = {{"language", "autosave", "undo_steps", "open_last", "save_before_play"}, {"quality", "rays", "ray_sun", "ray_mirror", "ray_bounce", "ray_bounces", "ray_lamps", "upscaler", "scene_size", "fps", "frame_limit", "rest"},
                {"fly_speed", "mouse", "mouse_reversed", "wheel", "grid", "snap", "snap_move", "snap_rot", "snap_scale", "show_colliders", "handles"},
                {"code_size", "code_lines", "code_tab", "code_complete", "code_pairs", "code_numbers", "code_wrap", "code_spaces", "code_fold", "code_map"}};
            for (const char* k : of[page]) r.s.erase(k);
            applyLanguage();
            r.changed = true;
        }
        if (page == General && inEditor && !shell.phone) { ImGui::SameLine(0, 8); if (ImGui::Button("Restore the window layout")) restoreLayout = true; }
    }
    ImGui::EndGroup();
    if (r.changed) saveSettingsFile();
    return r.changed;
}

}  // namespace vxe
