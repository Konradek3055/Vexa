// The keys of the editor: each can be another one (Settings → Keys and mouse).
#pragma once

#include <imgui.h>

#include <string>
#include <vector>

namespace vxe {

struct Shortcut {
    const char *id, *name;
    ImGuiKeyChord usual;
    ImGuiKeyChord now = 0;
};

std::vector<Shortcut>& shortcuts();
/** Reads what the user chose out of the settings. */
void loadShortcuts();
void keepShortcut(Shortcut& s, ImGuiKeyChord chord);
/** Was it pressed in this frame? Never while a new key is being chosen. */
bool pressed(const char* id);
/** "Ctrl+D", for menus. */
std::string chordName(ImGuiKeyChord c);
const char* keysOf(const char* id);
extern bool choosingKey;

}  // namespace vxe
