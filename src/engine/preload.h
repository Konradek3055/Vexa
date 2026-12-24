// What an engine needs from files, read before it is needed: by all cores together, and kept for the next engine. The editor makes a new one for every game that it
// starts and for many a change; models and pictures that did not change are then only handed over.
#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "../core/json.h"
#include "engine.h"

namespace vxe {

/** A model as it came out of its file; numbers of meshes, materials and textures count from 0 in here. */
struct ReadModel {
    struct Picture { std::string name; bool srgb = true, inside = false; TextureData data; };        // inside: it lies in the file of the model
    std::vector<MeshData> meshes;
    std::vector<Material> materials;
    std::vector<Picture> pictures;
    ModelAsset model;
    size_t bytes = 0;
};
/** nullptr: it cannot be read, why is in err. */
std::shared_ptr<const ReadModel> readModel(const std::string& name, const std::vector<uint8_t>& bytes, const AssetReader& read, std::string& err);

/** How far something long is, for whoever shows it. */
struct Progress {
    std::atomic<int> done{0}, total{0};
    std::atomic<bool> stop{false};
    void now(const std::string& what) { const std::lock_guard<std::mutex> l(m); text = what; }
    std::string what() const { const std::lock_guard<std::mutex> l(m); return text; }
private:
    mutable std::mutex m;
    std::string text;
};
/** Reads the models, pictures and the sky of a scene. May run on any thread; `read` is called from several at once. */
void preload(const Json& project, const std::string& scene, const AssetReader& read, Progress& p);

}  // namespace vxe
