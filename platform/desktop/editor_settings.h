// The settings of the program: one list for the first screen, the editor and the phone. What is chosen here lies in vxengine_settings.json (settings.h).
#pragma once

#include <string>

#include "editor.h"

namespace vxe {

class SettingsPage {
public:
    /** Draws the sections and what belongs to the chosen one. true: something changed, whoever is open reads it again. */
    bool draw(Shell& shell, gpu::Device& dev, float w, bool inEditor);
    /** Another graphics API: the window has to be opened again. Empty when nothing was chosen. */
    std::string api;
    /** The windows of the editor go back to their places. */
    bool restoreLayout = false;
    void open(int section) { page = section; }

    enum { General, Graphics, Scene, Scripts, Keys, Ai, About };
private:
    int page = General;
};

/** The language, as it was chosen or as the system has it. */
void applyLanguage();

}  // namespace vxe
