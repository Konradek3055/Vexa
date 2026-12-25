// What an engine needs from files, read before it is needed: by all cores together, and kept for the next engine. The editor makes a new one for every game that it
// starts and for many a change; models and pictures that did not change are then only handed over.
#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "../core/json.h"
#include "engine.h"

namespace vxe {

/** A model as it came out of its file; numbers of meshes, materials and textures count from 0 in here. */
struct ReadModel {
    struct Picture { std::string name; bool srgb = true, inside = false; std::shared_ptr<const TextureData> data; uint64_t what = 0; };        // inside: it lies in the file of the model; what: a number made of its pixels
    std::vector<MeshData> meshes;
    std::vector<Material> materials;
    std::vector<Picture> pictures;
    ModelAsset model;
    size_t bytes = 0;
};
inline constexpr const char* NO_FILE = "the file cannot be read";
/** nullptr: it cannot be read, why is in err. */
std::shared_ptr<const ReadModel> readModel(const std::string& name, const AssetReader& read, std::string& err);        // a file that did not change is not read again
std::shared_ptr<const ReadModel> readModel(const std::string& name, const std::vector<uint8_t>& bytes, const AssetReader& read, std::string& err);

/** How far something long is, for whoever shows it. */
struct Progress {
    std::atomic<int> done{0}, total{0};
    std::atomic<bool> stop{false};
    void now(const std::string& what) { const std::lock_guard<std::mutex> l(m); text = what; }
    /** What was read stays until all of it is taken over. */
    void keep(std::shared_ptr<const ReadModel> r) { const std::lock_guard<std::mutex> l(m); if (r) kept.push_back(std::move(r)); }
    void keep(const Block<uint8_t>& b) { const std::lock_guard<std::mutex> l(m); pixels.push_back(b); }
    std::string what() const { const std::lock_guard<std::mutex> l(m); return text; }
private:
    std::vector<std::shared_ptr<const ReadModel>> kept;
    std::vector<Block<uint8_t>> pixels;
    mutable std::mutex m;
    std::string text;
};
/** Reads the models, pictures and the sky of a scene. May run on any thread; `read` is called from several at once. */
/** The materials that scenes, prefabs or scripts name: a library of a hundred others needs neither time nor memory. */
std::set<std::string> usedMaterials(const Json& project);
void preload(const Json& project, const std::string& scene, const AssetReader& read, Progress& p);

}  // namespace vxe
