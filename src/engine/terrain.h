// Ground made of heights: hills that are painted in layers (grass, rock, dirt, sand…) and grown over with grass.
// The engine sees a terrain as a model with one mesh per patch, so light, shadows, physics and rays need nothing special for it.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "../core/json.h"
#include "../core/vmath.h"

namespace vxe {

struct MeshData;
struct TextureData;

class Terrain {
public:
    static constexpr int PATCH = 32;               // squares along one side of a patch
    int n = 129;                                   // points along a side: PATCH × k + 1
    float size = 100;                              // metres along a side
    std::vector<float> h;                          // n × n heights in metres, rows along z
    std::vector<uint8_t> paint;                    // n × n × 4: how much of each layer
    std::string layers[4] = {"grass", "rock", "dirt", "sand"};
    float repeat[4] = {4, 7, 4, 5};                // metres that one picture covers
    float grass = 1, grassHeight = 0.45f;          // how much grass grows on the first layer (0 none), its height
    Color grassColor{0.36f, 0.52f, 0.17f, 1};

    /** Flat ground. `points` is rounded to a size that patches fit into. */
    void reset(int points, float metres);
    /** Hills from noise, worn by water, painted by height and slope. rough 0 … 1; island: the edge lies under `sea`. */
    void generate(uint32_t seed, float height, float rough, bool island, float sea, bool erode = true);
    /** Paints everything new by slope and height; `sea`: sand up to a little above it. */
    void paintBySlope(float sea);

    /** Place in the terrain (its middle is 0, 0) → metres; outside: the edge. */
    float height(float x, float z) const;
    V3 normal(float x, float z) const;

    struct Area { int x0 = 1 << 30, z0 = 1 << 30, x1 = -1, z1 = -1; bool empty() const { return x1 < x0; } void add(const Area& a) { x0 = std::min(x0, a.x0); z0 = std::min(z0, a.z0); x1 = std::max(x1, a.x1); z1 = std::max(z1, a.z1); } };
    enum class Tool { Raise, Lower, Smooth, Flatten, Roughen, Paint };
    /** One touch of the brush. strength: metres (raise, lower, roughen) or a part 0 … 1 of the way; value: the height to flatten to; layer for Paint. */
    Area brush(Tool t, float x, float z, float radius, float strength, float value, int layer);

    int patches() const { return (n - 1) / PATCH; }
    void patch(int px, int pz, MeshData& out) const;
    /** Weights of the layers as a picture. */
    void paintPicture(TextureData& t) const;
    /** Height (16 bits in r, g) and normal (b, a) of every point, for the grass on the graphics card. */
    void heightPicture(TextureData& t) const;
    float lowest() const;
    float highest() const;

    std::vector<uint8_t> save() const;
    bool load(const uint8_t* d, size_t size, std::string& err);

private:
    float at(int x, int z) const { return h[(size_t)std::clamp(z, 0, n - 1) * (size_t)n + (size_t)std::clamp(x, 0, n - 1)]; }
    V3 normalAt(int x, int z) const;
};

}  // namespace vxe
