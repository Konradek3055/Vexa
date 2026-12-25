// Where one can walk, and the way from a place to another.
//
// The ground is looked at from above in cells; a cell can have several floors (a bridge and what is under it). Two neighbouring places are linked when the step between
// them is small enough and no wall stands there. Ways are searched with A* and then pulled straight.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "../core/vmath.h"

namespace vxe {

class Navigation {
public:
    struct Settings {
        float x = 0, z = 0, width = 50, depth = 50;      // the middle and the size of the area
        float cell = 0.5f;
        float radius = 0.4f, height = 1.8f;              // of those who walk
        float step = 0.45f, slope = 45;                  // the highest step (m), the steepest ground (degrees)
        float top = 200, bottom = -200;
    };
    /** The nearest solid thing on a ray (a thick one with `radius`). They are asked from several threads. */
    using Ray = std::function<bool(V3 from, V3 dir, float max, float radius, V3& at, V3& normal, float& distance)>;

    /** Looks at the whole area. */
    void build(const Settings& s, const Ray& ray);
    /** Something changed there: only this part is looked at again. */
    void change(float x, float z, float radius, const Ray& ray);
    void clear() { nodes.clear(); first.clear(); w = d = 0; }
    bool empty() const { return nodes.empty(); }
    /** How many places one can stand at. */
    int places() const;
    /** How many places all searches have looked at: what they cost, the same on every computer. */
    size_t effort() const { return looked; }
    /** The way with its corners, from `from` to `to`; empty: there is none. `partly`: then as near as one can get. */
    std::vector<V3> path(V3 from, V3 to, bool partly = false) const;
    /** The place to stand nearest to a point, at most `reach` away. */
    bool nearest(V3 at, V3& out, float reach = 4) const;
    const Settings& settings() const { return s; }
    /** Lines for the eye: the borders of what can be walked on, and thin marks on it, at most `reach` from a point. */
    void outline(V3 around, float reach, std::vector<std::pair<V3, V3>>& border, std::vector<std::pair<V3, V3>>& ground, size_t most) const;

private:
    struct Node { float y = 0; int cell = 0; int link[8] = {-1, -1, -1, -1, -1, -1, -1, -1}; float room = 0; };      // room: how far the next edge is
    Settings s;
    int w = 0, d = 0;
    std::vector<Node> nodes;
    std::vector<int> first;                              // cell → its first node; first[cell + 1] ends them
    std::vector<std::vector<float>> floors;              // heights of every cell
    V3 middle(int cell) const { return V3(s.x - s.width / 2 + ((float)(cell % w) + 0.5f) * s.cell, 0, s.z - s.depth / 2 + ((float)(cell / w) + 0.5f) * s.cell); }
    void look(int x0, int z0, int x1, int z1, const Ray& ray);
    void join(const Ray& ray, int x0, int z0, int x1, int z1);
    // what a search remembers, kept so that it needs no new memory: an entry counts when its number is that of the search
    mutable std::vector<float> cost;
    mutable std::vector<int> back;
    mutable std::vector<uint32_t> seen, shut;
    mutable uint32_t search = 0;
    mutable size_t looked = 0;
    int find(V3 at, float reach) const;
    bool stands(const Node& n) const { return n.room >= s.radius - 0.01f; }
    bool straight(int from, int to) const;
};

}  // namespace vxe
