// The drops of Undertow as a mesh, for rays: in a mirror and through glass a pool has to be there too. Coarser than the surface that the camera sees (shaders/liquid.hlsl).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "../core/vmath.h"

namespace vxe {

struct WetSkin { int kind = 0; std::vector<float> verts; std::vector<uint32_t> idx, tris; };     // verts: position, normal, 0, 0; tris: for the renderer, what the rays ask of each triangle

/** drops: twelve numbers for each, as the renderer gets them (x, y, z … kind and foam at 7). apart: how far they are from each other. Only what lies within `far` of `eye`; at most `most` triangles in all. */
std::vector<WetSkin> wetSkins(const std::vector<float>& drops, float apart, V3 eye, float far, size_t most);

}  // namespace vxe
