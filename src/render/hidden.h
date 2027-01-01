// What stands behind walls is not drawn: large things are drawn into a small picture of depths on the processor, and everything else is held
// against it. Nothing is guessed from the frame before, so nothing appears late.
#pragma once

#include <cstdint>
#include <vector>

#include "../core/vmath.h"

namespace vxe {

class Hidden {
public:
    /** A new picture, seen with this matrix (depth reversed: near / w). */
    void begin(const M4& viewProj, float near_);
    /** Triangles that hide what is behind them. verts: 8 numbers for every corner, the place first. oneSided: seen from behind they hide nothing. */
    void add(const M4& model, const float* verts, const uint32_t* idx, size_t count, bool oneSided);
    /** From now on add() only remembers what it gets, until draw() lays it into the picture: all cores together, each a part of the rows. */
    void gather() { later = true; }
    void draw();
    /** Is a box of the model surely behind all that was added? */
    bool hides(const M4& model, V3 lo, V3 hi) const;
    size_t triangles = 0;

    static constexpr int W = 240, H = 135, SW = W * 8, SH = H * 8;                 // squares of 8 × 8 points

private:
    struct P { double x, y; float d; };
    struct Square { uint64_t some; float part, full; };                          // the points covered by the nearer layer and its farthest depth; behind all of that everything is covered up to `full`
    void triangle(P a, P b, P c, bool oneSided, int top = 0, int end = H);
    struct Waiting { P a, b, c; bool oneSided; };
    std::vector<Waiting> waiting;
    bool later = false;
    M4 vp{};
    float nearest = 0.05f;
    std::vector<Square> squares;
};

}  // namespace vxe
