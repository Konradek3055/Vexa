// A mesh of polygons as modelling programs keep it, and the changes that they lay over it only when it is shown: mirrored halves, rows, smooth surfaces, thickness.
// For readers of files whose own program is not at hand.
#pragma once

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include "../../core/vmath.h"

namespace vxe::convert {

struct Shape {
    std::vector<V3> pos;
    std::vector<uint32_t> start{0}, vert;                       // faces: corners start[i] … start[i + 1] - 1
    std::vector<int> material;                                  // one for a face
    std::vector<uint8_t> smooth;
    std::vector<float> uv;                                      // two for a corner, or empty
    std::map<std::pair<uint32_t, uint32_t>, float> crease;      // edges (smaller vertex first) that stay sharp when it is made smooth: 0 … 1
    std::map<std::pair<uint32_t, uint32_t>, bool> sharp;        // edges between smooth faces that show
    std::vector<std::vector<std::pair<int, float>>> weights;    // groups of a vertex, or empty
    float limit = -2;                                           // cosine: smooth only over flatter edges

    size_t faces() const { return start.size() - 1; }
    static std::pair<uint32_t, uint32_t> edge(uint32_t a, uint32_t b) { return a < b ? std::pair{a, b} : std::pair{b, a}; }

    /** One normal for every corner: smooth faces share them over edges that are not sharp. */
    std::vector<V3> normals() const;
    /** The other half: `m` turns the shape into its mirror image. `merge`: vertices that lie nearer than this to their image become one. `other[i]`: the group that weights of group i belong to there. */
    void mirror(const M4& m, float merge, bool flipU, bool flipV, const std::vector<int>& other);
    /** Cuts away what lies behind a plane (n · p < d). */
    void slice(V3 n, float d);
    /** Copies, every one moved by its matrix. */
    void copies(const std::vector<M4>& at, float merge);
    /** Catmull and Clark; `simple`: more faces, the same form. `limitSurface`: the points lie on the finished surface; `corners`: those of an open edge stay. */
    void subdivide(int levels, bool simple, bool limitSurface = false, bool corners = false);
    /** A skin becomes a plate. `where`: -1 inwards … 1 outwards. */
    void thicken(float width, float where, bool rim, bool flip, int materialMove, int rimMove);
    /** Vertices nearer than this become one. */
    void join(float distance);

private:
    std::map<uint32_t, float> hold;                             // while it is made smooth: vertices that stay, and for how many rounds
    bool refine(bool simple, bool corners);
    void settle(bool corners);
};

}  // namespace vxe::convert
