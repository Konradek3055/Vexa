// Project assets: images (PNG/JPG/TGA/BMP), 3D models (glTF 2.0 / GLB, OBJ + MTL) with materials, skeletons
// and animations. Files are read by a function of the platform or come embedded in the project (base64), never from outside the project.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../core/block.h"
#include "../core/vmath.h"

namespace vxe {

struct MeshData;
struct Material;

/** A number that no mesh and no texture had before. */
inline int nextVersion() { static std::atomic<int> n{0}; return ++n; }

struct TextureData {
    std::string name;
    int w = 0, h = 0;
    Block<uint8_t> rgba;
    int version = nextVersion();   // another number for every content: what is on the GPU is found by it
    bool srgb = true;      // colour (sRGB) or data (normals, roughness)
    bool deep = false;     // a normal map with heights in the fourth channel
    bool nearest = false;  // pixel art: no smoothing
    bool steps = false;    // the picture of a surface: a small version may be shown until the large one is needed and ready
    // A tile of a streamed world: its pixels are given away as soon as the card has them. there: it is on the card; lost: the card had to forget it, it has to be read again; mean: its average colour, as light
    bool once = false, there = false, lost = false;
    float mean[3] = {1, 1, 1};
    bool drawn = false;    // a canvas: no pixels here, the card draws it (FrameData::canvases)
};

struct ModelNode {
    std::string name;
    int parent = -1;
    V3 t;
    Quat r;
    V3 s{1, 1, 1};
    int group = -1;  // meshes of a node (index in ModelAsset::groups)
    int skin = -1;
};

struct ModelPrim { int mesh; int mat; };
struct ModelSkin { std::vector<int> joints; std::vector<M4> invBind; };
struct AnimChannel { int node; int path; int interp; std::vector<float> times, values; };  // path: 0 T, 1 R, 2 S; interp: 0 linear, 1 step, 2 cubic
struct AnimClip { std::string name; float duration = 0; std::vector<AnimChannel> ch; };

struct ModelAsset {
    std::string name;
    std::vector<ModelNode> nodes;
    std::vector<std::vector<ModelPrim>> groups;
    std::vector<int> materials;      // material indices in Engine
    std::vector<ModelSkin> skins;
    std::vector<AnimClip> clips;
    V3 bmin{-0.5f, -0.5f, -0.5f}, bmax{0.5f, 0.5f, 0.5f};  // bounds in the rest pose
};

struct AssetReader : std::function<bool(const std::string& name, std::vector<uint8_t>& out)> {
    using std::function<bool(const std::string& name, std::vector<uint8_t>& out)>::function;
    /** Which file it is and whether it changed: its place, size and time. "" when that is not known. Who asks has not to read a gigabyte to learn that it is the one he has. */
    std::function<std::string(const std::string& name)> stamp;
    std::string id(const std::string& name) const { return stamp ? stamp(name) : std::string(); }
};

namespace assets {

/** A phone has little memory, and the pixels of a picture are only needed again when the card forgets it: with a folder here large ones lie in files that nobody else sees,
    and that are gone with the program. Before the first picture is read. */
void keepPicturesIn(const std::string& folder);
/** The longest side that a picture may have: larger ones are made smaller when they are read. */
void largestPicture(int side);

/** Safe asset name: relative, no "..", no drive – a project cannot read system files. */
bool safeName(const std::string& name);
std::string dirOf(const std::string& name);
std::string ext(const std::string& name);
std::string base64Decode(const std::string& s);
std::string base64Encode(const uint8_t* d, size_t n);

bool decodeImage(const std::vector<uint8_t>& bytes, TextureData& out, std::string& err, const std::string& id = {});
/** The same out of a file; one that did not change since the last time is not even read. */
bool readImage(const std::string& name, const AssetReader& read, TextureData& out, std::string& err);
/** What an import could not take over as it was, for the console of the editor; every one is given once. */
void note(const std::string& s);
std::vector<std::string> takeNotes();

/** Import result: meshes, materials and textures go to the engine's lists (the callbacks return indices). */
struct Sink {
    std::function<int(MeshData&&)> addMesh;
    std::function<int(const Material&)> addMaterial;
    std::function<int(const std::string& name, bool srgb)> texture;           // texture from a file (cached)
    std::function<int(const std::string& key, TextureData&&)> addTexture;      // texture embedded in the model
};

bool loadGltf(const std::string& name, const std::vector<uint8_t>& bytes, const AssetReader& read, Sink& sink, ModelAsset& out, std::string& err);
bool loadObj(const std::string& name, const std::vector<uint8_t>& bytes, const AssetReader& read, Sink& sink, ModelAsset& out, std::string& err);

/** Samples a clip: local T/R/S of the nodes (arrays of size nodes, filled with the rest pose beforehand). */
void sampleClip(const AnimClip& c, float t, std::vector<V3>& T, std::vector<Quat>& R, std::vector<V3>& S);

}  // namespace assets
}  // namespace vxe
