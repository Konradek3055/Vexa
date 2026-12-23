// Packages (.unitypackage), scenes and prefabs of Unity: models with their materials, prefabs as models, scenes as scenes. Scripts, shaders,
// particles and animators are programs of Unity and stay there.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "../../core/json.h"
#include "interchange.h"

namespace vxe::convert {

struct UnityFile { std::string name; Bytes data; };                 // relative to the folder for this import

struct UnityResult {
    std::string error;                                          // "" = fine
    std::vector<UnityFile> files;                               // models (.glb), pictures, sounds
    std::map<std::string, Json> scenes;                         // {environment, entities}; models as "@name", a file of `files`
    std::vector<std::string> notes;
    int models = 0, prefabs = 0;
};

/** A .unitypackage, or a .prefab / .unity file inside of a project of Unity (the folder with Assets). */
UnityResult readUnity(const std::string& file);

}  // namespace vxe::convert
