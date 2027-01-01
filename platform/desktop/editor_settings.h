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

    enum { General, Graphics, Scene, Scripts, Keys, Ai, Library, Signing, About };
private:
    int page = General;
};

/** At the very first start: whether the library is wanted now. Nothing is fetched without a yes. Call it once in every frame, inside of a window. */
void libraryQuestion(Shell& shell);

/** Keys and certificates for finished games (editor_signing.cpp). A file that was dropped on the window or chosen on a phone waits there for its password. */
void signingRows(Shell& shell, float w);
bool isKeyFile(const std::string& file);
void takeKeyFile(const std::string& file, bool forWindows);

/** The language, as it was chosen or as the system has it. */
void applyLanguage();

}  // namespace vxe
