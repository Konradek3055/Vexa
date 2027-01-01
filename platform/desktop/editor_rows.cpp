// Rows of properties, the same in every panel of the editor.
#include "editor_rows.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>

#include "lang.h"

namespace vxe {

bool parseHex(const std::string& s, float c[4]) {
    if (s.size() < 4 || s[0] != '#') return false;
    std::string h = s.substr(1);
    if (h.size() == 3 || h.size() == 4) { std::string e; for (char x : h) { e += x; e += x; } h = e; }
    if (h.size() != 6 && h.size() != 8) return false;
    for (char x : h) if (!std::isxdigit((unsigned char)x)) return false;
    unsigned long v = std::stoul(h, nullptr, 16);
    if (h.size() == 6) { c[0] = ((v >> 16) & 255) / 255.f; c[1] = ((v >> 8) & 255) / 255.f; c[2] = (v & 255) / 255.f; c[3] = 1; }
    else { c[0] = ((v >> 24) & 255) / 255.f; c[1] = ((v >> 16) & 255) / 255.f; c[2] = ((v >> 8) & 255) / 255.f; c[3] = (v & 255) / 255.f; }
    return true;
}

std::string toHex(const float c[4], bool alpha) {
    char b[16];
    auto ch = [](float v) { return (int)std::lround(std::max(0.f, std::min(1.f, v)) * 255); };
    if (alpha && c[3] < 0.999f) snprintf(b, sizeof b, "#%02x%02x%02x%02x", ch(c[0]), ch(c[1]), ch(c[2]), ch(c[3]));
    else snprintf(b, sizeof b, "#%02x%02x%02x", ch(c[0]), ch(c[1]), ch(c[2]));
    return b;
}

// A property row: label on the left, the control over the rest of the width (as in Unity)
void label(const char* t) { labelOf(T(t)); }
void labelOf(const std::string& name) {
    const char* t = name.c_str();
    // one column for all names, so that the values stand under each other; a name that is too long is cut
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float room = labelWidth - (ImGui::GetCursorPosX() - ImGui::GetCursorStartPos().x) - 8, h = ImGui::GetFrameHeight();
    std::string shown = name;
    if (ImGui::CalcTextSize(t).x > room) {
        while (!shown.empty() && ImGui::CalcTextSize((shown + "…").c_str()).x > room) { do shown.pop_back(); while (!shown.empty() && ((unsigned char)shown.back() & 0xC0) == 0x80 && shown.size() > 1); if (!shown.empty() && ((unsigned char)shown.back() & 0xC0) == 0xC0) shown.pop_back(); }
        shown += "…";
    }
    ImGui::GetWindowDrawList()->AddText(ImVec2(p.x, p.y + (h - ImGui::GetFontSize()) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text, 0.86f), shown.c_str());
    ImGui::Dummy(ImVec2(std::max(room, 1.0f), h));
    if (shown.size() != name.size() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", t);
    ImGui::SameLine(labelWidth);
    ImGui::SetNextItemWidth(-1);
}

bool vec3Row(const char* name, Json& obj, const char* key, float speed, float def, bool* lock) {
    float v[3] = {def, def, def};
    const Json& a = obj[key];
    for (int i = 0; i < 3 && a.isArr(); i++) v[i] = (float)a[(size_t)i].num(def);
    ImGui::PushID(key);
    label(name);
    float full = ImGui::GetContentRegionAvail().x - (lock ? 26 : 0);
    float w = (full - 8) / 3;
    bool ch = false;
    const ImU32 cols[3] = {IM_COL32(225, 70, 66, 255), IM_COL32(108, 190, 62, 255), IM_COL32(66, 128, 240, 255)};
    const char* ax[3] = {"X", "Y", "Z"};
    float before[3] = {v[0], v[1], v[2]};
    for (int i = 0; i < 3; i++) {
        if (i) ImGui::SameLine(0, 4);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float hgt = ImGui::GetFrameHeight();
        ImGui::SetNextItemWidth(w);
        ImGui::PushID(i);
        if (ImGui::DragFloat("##v", &v[i], speed, 0, 0, "%.3g")) ch = true;
        // the axis: a line in its colour, and its name when the mouse is there
        ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + 4, p.y + hgt), cols[i], 4, ImDrawFlags_RoundCornersLeft);
        if (ImGui::IsItemHovered() && !ImGui::IsItemActive()) ImGui::SetTooltip("%s", ax[i]);
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Right)) { v[i] = def; ch = true; }
        ImGui::PopID();
    }
    if (lock) {
        ImGui::SameLine(0, 4);
        if (icons::button("lock", *lock ? "magnet" : "empty", *lock, *lock ? "Uniform scale (on)" : "Uniform scale (off)", ImGui::GetFrameHeight())) *lock = !*lock;
        if (ch && *lock) {
            for (int i = 0; i < 3; i++) if (v[i] != before[i] && before[i] != 0) {
                float k = v[i] / before[i];
                for (int j = 0; j < 3; j++) if (j != i) v[j] = before[j] * k;
                break;
            }
        }
    }
    if (ch) {
        Json n = Json::array();
        for (float x : v) n.push((double)std::round(x * 1000) / 1000);
        obj.set(key, n);
    }
    ImGui::PopID();
    return ch;
}

bool colorRow(const char* name, Json& obj, const char* key, const char* def, bool alpha) {
    float c[4] = {1, 1, 1, 1};
    if (!parseHex(obj[key].str(def), c)) parseHex(def, c);
    label(name);
    ImGui::PushID(key);
    const ImGuiColorEditFlags hex = ImGui::CalcItemWidth() < 260 ? ImGuiColorEditFlags_DisplayHex : 0;
    bool ch = alpha ? ImGui::ColorEdit4("##c", c, hex | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf) : ImGui::ColorEdit3("##c", c, hex);
    ImGui::PopID();
    if (ch) obj.set(key, toHex(c, alpha));
    return ch;
}

const char* const EFFECTS[9] = {"smoke", "steam", "fire", "dust", "burnout", "sparks", "embers", "explosion", "impact"};
const char* const LIQUIDS[8] = {"water", "oil", "honey", "milk", "lava", "mercury", "blood", "slime"};
const char* const LIQUID_NAMES[8] = {"Water", "Oil", "Honey", "Milk", "Lava", "Mercury", "Blood", "Slime"};
const char* const EFFECT_NAMES[9] = {"Smoke", "Steam", "Fire", "Dust", "Tire smoke", "Sparks", "Embers", "Explosion", "Impact"};

bool floatRow(const char* name, Json& obj, const char* key, float def, float speed, float lo, float hi, const char* fmt) {
    float v = (float)obj[key].num(def);
    label(name);
    ImGui::PushID(key);
    bool ch = lo < hi && hi - lo <= 10 && speed < 0.05f ? ImGui::SliderFloat("##f", &v, lo, hi, fmt) : ImGui::DragFloat("##f", &v, speed, lo, hi, fmt);
    ImGui::PopID();
    if (ch) obj.set(key, (double)std::round(v * 1000) / 1000);
    return ch;
}

bool boolRow(const char* name, Json& obj, const char* key, bool def) {
    bool b = obj[key].boolean(def);
    label(name);
    ImGui::PushID(key);
    bool ch = ImGui::Checkbox("##b", &b);
    ImGui::PopID();
    if (ch) obj.set(key, b);
    return ch;
}

bool comboRow(const char* name, Json& obj, const char* key, const char* const* values, const char* const* names, int n, const char* def) {
    std::string cur = obj[key].str(def);
    int idx = 0;
    for (int i = 0; i < n; i++) if (cur == values[i]) idx = i;
    label(name);
    ImGui::PushID(key);
    bool ch = ImGui::Combo("##c", &idx, names, n);
    ImGui::PopID();
    if (ch) obj.set(key, values[idx]);
    return ch;
}

// Header of a component with an icon and a remove button
bool component(const char* title, const char* icon, bool* remove) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.165f, 0.177f, 0.2f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6, 5));
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool open = ImGui::CollapsingHeader((std::string("      ") + T(title) + "###" + title).c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    icons::draw(icon, p.x + 22, p.y + 3, 20, IM_COL32(190, 200, 215, 255));
    if (remove) {
        ImGui::SameLine(ImGui::GetContentRegionMax().x - 22);
        ImGui::PushID(title);
        if (ImGui::SmallButton("×")) *remove = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Remove component");
        ImGui::PopID();
    }
    return open;
}

}  // namespace vxe
