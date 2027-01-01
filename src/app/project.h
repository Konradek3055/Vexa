// VX project: operations on a .vxp document (shared by the editor, the API for AI and Android) + the JSON command API.
#pragma once

#include <functional>
#include <filesystem>
#include <string>
#include <vector>

#include "../core/json.h"
#include "../engine/engine.h"

namespace vxe {
namespace convert { struct UnityResult; struct Stage; }

namespace project {
Json create(const std::string& name);
/** The same project with an id of its own (near the beginning of the file): copies are known by it, whatever they are called. */
Json withId(const Json& proj);
/** A project is a game or a film: "game", "film", or "" for one from before there was a difference. */
std::string kind(const Json& proj);
/** What a project without a kind looks like. */
std::string likelyKind(const Json& proj);
void setKind(Json& proj, const std::string& kind);
Json& scene(Json& proj, const std::string& name = "");
Json* entity(Json& proj, int id, const std::string& sceneName = "");
int nextId(const Json& proj);
Json newEntity(Json& proj, const std::string& shape);
/** An object that is not seen itself and gives off smoke, fire, sparks (src/engine/effects.h). */
Json newEffect(Json& proj, const std::string& effect);
/** A cubic metre that is full of a liquid when the game starts. */
Json newLiquid(Json& proj, const std::string& liquid);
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
/** Writes a file that was made here (a converted model) into the project, as "models/name.glb". `source`: the file it comes from, watched for changes. */
std::string addFile(Json& proj, const std::string& projectPath, const std::string& name, const std::vector<uint8_t>& bytes, bool embed, const std::string& source, std::string& err);
/** Everything out of a package, prefab or scene of Unity: models with materials, sounds, scenes. */
struct Brought { std::string error; std::vector<std::string> models, scenes, notes; };
Brought importUnity(Json& proj, const std::string& projectPath, const std::string& file);
/** The same with what was read already, on another thread. */
Brought importUnity(Json& proj, const std::string& projectPath, const std::string& file, const convert::UnityResult& read);
/** A film of a scene that came from another program: the model with its animation, cameras, lamps and cuts. A scene without objects takes it, otherwise there is a new one. Returns the name of the film. */
std::string filmOf(Json& proj, const std::string& name, const std::string& model, const convert::Stage& stage, const std::string& sceneName = "");
/** A .blend file becomes a film in this project, with everything that has to be done for it. Takes a while. Returns the name of the film; `notes`: what did not come along. */
std::string openAnimation(Json& proj, const std::string& projectPath, const std::string& file, std::vector<std::string>& notes, std::string& err);
/** The same as a project of its own. Returns what went wrong, or "". */
std::string newAnimation(const std::string& file, const std::string& projectPath, std::vector<std::string>& notes);
/** Where the source of a converted model lies now, and how it is written down: relative when it is inside of the project. */
std::string sourcePath(const std::string& projectPath, const std::string& written);
std::string sourceName(const std::string& projectPath, const std::string& file);
/** When a file was changed last, as a number to compare; 0 = it is not there. */
double changedAt(const std::string& file);
/** Kind of an asset by its extension: model (what the engine reads itself), source (a model that is converted on the way in), unity, image, sound, script, other. */
std::string assetKind(const std::string& name);
bool isCountry(const std::filesystem::path& folder);              // the files of stream_world(): far too many to be listed or packed one by one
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
