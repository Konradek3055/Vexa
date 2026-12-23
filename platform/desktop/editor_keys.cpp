// The keys of the editor, as the user wants them. In the settings: "keys": {"duplicate": "Ctrl+D"}.
#include "shortcuts.h"

#include <imgui_internal.h>

#include <map>

#include "editor.h"
#include "lang.h"
#include "settings.h"

namespace vxe {

bool choosingKey = false;

std::vector<Shortcut>& shortcuts() {
    constexpr int C = ImGuiMod_Ctrl, S = ImGuiMod_Shift, A = ImGuiMod_Alt;
    static std::vector<Shortcut> all = {
        {"save", "Save", C | ImGuiKey_S}, {"open", "Open", C | ImGuiKey_O}, {"new", "New project", C | ImGuiKey_N}, {"undo", "Undo", C | ImGuiKey_Z}, {"redo", "Redo", C | ImGuiKey_Y},
        {"find", "Find anything", C | ImGuiKey_K}, {"settings", "Settings", C | ImGuiKey_Comma}, {"play", "Run the game", C | ImGuiKey_P}, {"picture", "Picture of the scene", ImGuiKey_F12},
        {"duplicate", "Duplicate", C | ImGuiKey_D}, {"copy", "Copy", C | ImGuiKey_C}, {"cut", "Cut", C | ImGuiKey_X}, {"paste", "Paste", C | ImGuiKey_V}, {"delete", "Delete", ImGuiKey_Delete},
        {"rename", "Rename", ImGuiKey_F2}, {"all", "Select everything", C | ImGuiKey_A}, {"group", "Group", C | ImGuiKey_G}, {"ungroup", "Take the group apart", C | S | ImGuiKey_G},
        {"hide", "Hide or show", ImGuiKey_H}, {"lock", "Lock or unlock", ImGuiKey_L}, {"ground", "Put on the ground", ImGuiKey_End}, {"arrange", "Arrange", A | ImGuiKey_A}, {"focus", "Go to the selected", ImGuiKey_F},
        {"hand", "Hand", ImGuiKey_Q}, {"move", "Move", ImGuiKey_W}, {"rotate", "Rotate", ImGuiKey_E}, {"scale", "Scale", ImGuiKey_R}, {"handles", "All handles", ImGuiKey_T},
        {"front", "View from the front", ImGuiKey_Keypad1}, {"side", "View from the side", ImGuiKey_Keypad3}, {"top", "View from above", ImGuiKey_Keypad7}};
    return all;
}

std::string chordName(ImGuiKeyChord c) {
    std::string s;
    if (c & ImGuiMod_Ctrl) s += "Ctrl+";
    if (c & ImGuiMod_Shift) s += "Shift+";
    if (c & ImGuiMod_Alt) s += "Alt+";
    return s + ImGui::GetKeyName((ImGuiKey)(c & ~ImGuiMod_Mask_));
}

static ImGuiKeyChord chordOf(const std::string& name) {
    ImGuiKeyChord c = 0;
    std::string k = name;
    for (bool more = true; more;) {
        more = false;
        const std::pair<const char*, int> mods[] = {{"Ctrl+", ImGuiMod_Ctrl}, {"Shift+", ImGuiMod_Shift}, {"Alt+", ImGuiMod_Alt}};
        for (auto& [n, m] : mods) if (k.rfind(n, 0) == 0) { c |= m; k = k.substr(std::string(n).size()); more = true; }
    }
    for (int i = ImGuiKey_NamedKey_BEGIN; i < ImGuiKey_NamedKey_END; i++) if (k == ImGui::GetKeyName((ImGuiKey)i)) return c | i;
    return 0;
}

void loadShortcuts() {
    const Json& own = settings()["keys"];
    for (Shortcut& s : shortcuts()) { const ImGuiKeyChord c = chordOf(own[s.id].str()); s.now = c ? c : s.usual; }
}

void keepShortcut(Shortcut& s, ImGuiKeyChord chord) {
    s.now = chord;
    Json& own = settings().ref("keys");
    if (chord == s.usual) own.remove(s.id); else own.set(s.id, chordName(chord));
    saveSettingsFile();
}

static const Shortcut* of(const char* id) {
    static std::map<std::string, size_t> at;
    auto& all = shortcuts();
    if (at.empty()) { for (size_t i = 0; i < all.size(); i++) at[all[i].id] = i; loadShortcuts(); }
    const auto it = at.find(id);
    return it == at.end() ? nullptr : &all[it->second];
}

bool pressed(const char* id) {
    const Shortcut* s = of(id);
    return s && !choosingKey && ImGui::IsKeyChordPressed(s->now);
}

const char* keysOf(const char* id) {
    static std::map<std::string, std::string> names;
    const Shortcut* s = of(id);
    return s ? (names[id] = chordName(s->now)).c_str() : "";
}

}  // namespace vxe
