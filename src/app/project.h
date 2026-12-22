// VX project: operations on a .vxp document (shared by the editor, the API for AI and Android) + the JSON command API.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "../core/json.h"
#include "../engine/engine.h"

namespace vxe {

namespace project {
Json create(const std::string& name);
Json& scene(Json& proj, const std::string& name = "");
Json* entity(Json& proj, int id, const std::string& sceneName = "");
int nextId(const Json& proj);
Json newEntity(Json& proj, const std::string& shape);
bool load(const std::string& path, Json& out, std::string& err);
bool save(const std::string& path, const Json& proj, std::string& err);
/** Checks the syntax of all scripts: {file: error} (empty = OK). */
Json check(const Json& proj);
/** Prefab from an object and its children: {"entities":[...]} (root at 0,0,0). */
Json makePrefab(Json& proj, int id, const std::string& sceneName = "");
/** Puts a prefab into the scene at a point; returns the list of new ids (the first = root). */
Json instancePrefab(Json& proj, const std::string& name, V3 at, const std::string& sceneName = "");
/** Asset reader: files relative to the project folder (projectPath = path of the .vxp file). */
AssetReader folderReader(const std::string& projectPath);
/** Adds a file to the project: copies it to the project folder (assets/...) or embeds it in the JSON (embed=true). Returns the asset name. */
std::string importAsset(Json& proj, const std::string& projectPath, const std::string& file, bool embed, std::string& err);
/** Kind of an asset by its extension: model, image, sound, script, other. */
std::string assetKind(const std::string& name);
}  // namespace project

/**
 * API for AI and tools: one JSON command → one JSON answer.
 * Example: {"cmd":"add","entity":{"shape":"cube","pos":[0,1,0]}} → {"ok":true,"id":3}
 */
class Api {
public:
    using Render = std::function<std::vector<uint8_t>(Engine&, int w, int h)>;
    explicit Api(Render r) : render(std::move(r)) {}
    Json handle(const Json& cmd);
    Json proj = project::create("New project");
    std::string path;

private:
    Render render;
};

}  // namespace vxe
