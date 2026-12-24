// Breaking a body into pieces: every point goes to the seed it is nearest to (Voronoi), the cuts are closed.
#pragma once

#include <cstdint>
#include <vector>

#include "../core/vmath.h"

namespace vxe {

/** A mesh to break, or a piece of one: 8 numbers for every corner (place, normal, u, v), three corners for every triangle; `part`: what each triangle belongs to (its material). */
struct Chunk {
    std::vector<float> verts;
    std::vector<int> part;
    size_t triangles() const { return part.size(); }
    /** The volume inside, right for closed bodies. */
    double volume() const;
    void bounds(V3& lo, V3& hi) const;
};

/** size: how large the body is in the world along each axis, so that a flat pane breaks into flat pieces and not into sticks. `inner`: the part that the new faces belong to. */
std::vector<Chunk> shatter(const Chunk& body, const std::vector<V3>& seeds, V3 size, int inner);

/** Places for `n` pieces inside the box; with `hit` more and more of them near to it. */
std::vector<V3> shatterSeeds(V3 lo, V3 hi, V3 size, int n, uint32_t seed, const V3* hit);

}  // namespace vxe
