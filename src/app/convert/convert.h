// Files of other programs → a .glb file for the project: FBX, STL, PLY and .blend are read here; with Blender installed, .blend and what only it
// knows (USD, Alembic, Collada) go through it. Blender is a program of its own that is started in the background; nothing of it is part of Vexa.
#pragma once

#include <string>
#include <vector>

#include "interchange.h"

namespace vxe::convert {

/** Is this a model that has to be converted first? By the extension, in small letters. */
bool foreign(const std::string& extension);
/** Only Blender can read it. */
bool needsBlender(const std::string& extension);

/** Where blender(.exe) is, or "". */
std::string blender();
/** The path from the settings; "" = look for it. */
void setBlender(const std::string& path);

struct Converted {
    Bytes glb;
    std::string error;                                          // "" = fine
    std::vector<std::string> notes;                             // what did not come along
    bool byBlender = false;
    Stage stage;                                                // of a .blend file: its cameras, lamps and cuts
};
/** Reads the file and writes .glb. Takes a while: call it from a thread. */
Converted toGlb(const std::string& file);
/** A scene that is to become a film: everything moves in one animation, with cameras and lamps in `stage`. */
Converted toFilm(const std::string& file);
/** The same for bytes from a package; Blender is not asked. */
Converted toGlb(const Bytes& file, const std::string& name, const std::string& extension, const Finder& find);
/** Looks for the pictures of a model in the folders around it, whatever path they had on another computer. */
Finder finderFor(const std::string& file);

}  // namespace vxe::convert
