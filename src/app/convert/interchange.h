// What every foreign format becomes first: one description of a model, which is then written as a .glb file into the project. The engine itself only
// reads glTF and OBJ, so games carry nothing of all this. Right-handed, Y up, metres, textures from the upper left corner, as glTF has it.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../../core/vmath.h"

namespace vxe::convert {

using Bytes = std::vector<uint8_t>;

struct Image { std::string name; Bytes data; std::string file; };        // a PNG or JPEG file; `file`: it lies beside the model under this name

struct Material {
    std::string name;
    float base[4] = {0.8f, 0.8f, 0.8f, 1}, metal = 0, rough = 0.6f, emissive[3] = {0, 0, 0}, emissivePower = 1, normalScale = 1, cutoff = 0.5f;      // light, not colours of a screen
    int baseTex = -1, normalTex = -1, metalRoughTex = -1, occlusionTex = -1, emissiveTex = -1;
    int alpha = 0;                                              // 0 opaque, 1 cut out, 2 see-through
    bool twoSided = false;
    float coat = 0, sheen = 0, through = 0;
    float glass = 0, bend = 1.5f;             // light goes straight through; the index of refraction
};

struct Part {                                                   // triangles of one material
    int material = -1;
    std::vector<float> pos, normal, uv;                         // 3, 3, 2 for a vertex
    std::vector<uint16_t> joints;                               // 4 for a vertex, or empty
    std::vector<float> weights;
    std::vector<uint32_t> index;
};
struct Mesh { std::string name; std::vector<Part> parts; };
struct Node { std::string name; int parent = -1, mesh = -1, skin = -1; V3 t, s{1, 1, 1}; Quat r; };
struct Skin { std::vector<int> joints; std::vector<M4> inverseBind; };
struct Channel { int node = 0, path = 0; std::vector<float> times, values; };      // path: 0 place, 1 turn, 2 size
struct Animation { std::string name; std::vector<Channel> channels; };

// what a film needs besides the models: who looks where, and what gives light. In the axes of the engine, looking along -Z
struct Pose { double t = 0; M4 m = M4::identity(); float fov = 40, focus = 0, blur = 0; };      // focus: metres, 0 = all sharp; blur: how large a point far away becomes, against the height of the picture
struct Eye { std::string name; std::vector<Pose> keys; };       // one key: it stands still
struct Lamp { Eye eye; int kind = 0; float color[3] = {1, 1, 1}, power = 1, angle = 45, size = 1; };     // kind: 0 all round, 1 sun, 2 cone, 4 plate
struct Stage {
    bool there = false, realSky = false;
    double fps = 24, length = 0;                                // seconds
    std::string clip;                                           // the animation of the model in which everything moves
    int width = 1920, height = 1080;
    float sky[3] = {0.05f, 0.05f, 0.05f};
    std::vector<Eye> cameras;                                   // the one of the scene first
    std::vector<Lamp> lamps;
    std::vector<std::pair<double, std::string>> cuts;           // from this second on, this camera
};

struct Model {
    std::vector<Image> images;
    std::vector<Material> materials;
    std::vector<Mesh> meshes;
    std::vector<Node> nodes;
    std::vector<Skin> skins;
    std::vector<Animation> animations;
    Stage stage;
    std::vector<std::string> notes;                             // what could not be taken along
};

/** Finds a file that a model names: beside it, in folders for textures, whatever path it had on another computer. False: nowhere. */
using Finder = std::function<bool(const std::string& name, Bytes& out)>;

/** Adds a picture; what glTF does not know (TGA, BMP, PSD, GIF…) is written anew as PNG. -1: it cannot be read. */
int addImage(Model& m, const std::string& name, const Bytes& file);
/** Roughness in green and metalness in blue out of pictures of their own (either may be -1). `invert`: the picture says how smooth something is. */
int metalRough(Model& m, int metal, int metalChannel, int rough, int roughChannel, bool invert);
/** Normals where a part has none, from its triangles. */
void needNormals(Part& p);
/** Corners that are the same become one vertex. */
void weld(Part& p);

Bytes writeGlb(const Model& m);

// one function for a format; "" or what went wrong
/** `asWritten`: the axes stay as in the file, as Unity has it, and only the root turns. */
std::string readFbx(const Bytes& file, const std::string& name, const Finder& find, Model& out, bool asWritten = false);
std::string readStl(const Bytes& file, const std::string& name, Model& out);
std::string readPly(const Bytes& file, const std::string& name, Model& out);
/** Out of a .blend file, without Blender: meshes with the usual modifiers (shape.h), materials, places, skeletons, actions, cameras and lamps. Not: constraints, drivers, geometry nodes, simulations. */
std::string readBlend(const Bytes& file, const std::string& name, const Finder& find, Model& out);

}  // namespace vxe::convert
