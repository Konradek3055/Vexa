// Particles that a game describes itself: what comes out of a thing, how it flies, what it meets and how it looks. particle_effect() gives such a description a name, and
// from then on it is an effect like "smoke" or "fire": a field of objects and something for burst().
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../core/vmath.h"

namespace vxe {

struct ParticleKind {
    enum Shape { Point, Sphere, Box, Disc, Ring, Cone };
    std::string name;
    float rate = 50;                        // in a second
    int count = 0;                          // at once; then it happens only once
    float life[2] = {1, 2}, speed[2] = {1, 2}, spin[2] = {0, 0};
    int shape = Point;
    V3 extent{1, 1, 1}, way{0, 1, 0}, wind;
    float spread = 0.2f;                    // 0: all go the same way, 1: in every direction
    float gravity = 0, drag = 0, turbulence = 0, scale = 1, swirl = 0, pull = 0;
    bool collide = false, follow = false, lit = false, add = false;
    float bounce = 0.3f, grip = 0.3f;       // what is left of the speed away from and along what it has met
    std::vector<float> size{0.1f};          // over the life
    std::vector<Color> color{Color{1, 1, 1, 1}};
    float stretch = 0, glow = 0, light = 0;
    std::string picture;
    int tex = -1, columns = 1, rows = 1;
    int most = 20000;
    bool once() const { return count > 0; }
};

/** What is in the air of one thing. */
class ParticleCloud {
public:
    struct Source { V3 pos, up{0, 1, 0}, right{1, 0, 0}; float amount = 1, size = 1, speed = 1; };
    struct One { V3 pos, vel; float age, life, turn, spin, size; uint32_t seed; };
    /** Goes on until `now`. A jump in the time begins it anew, and it is made as if it had been there before. */
    void run(const ParticleKind& k, const Source& s, double now, bool warm, const std::function<bool(V3, V3, float, V3&, V3&)>& meets);
    std::vector<One> all;
    double at = -1;
    uint32_t seed = 1;
    void move(V3 by) { for (One& p : all) p.pos = p.pos - by; last.pos = last.pos - by; }
    bool over = false;

private:
    void step(const ParticleKind& k, const Source& from, const Source& to, float dt, double now, const std::function<bool(V3, V3, float, V3&, V3&)>& meets);
    float carry = 0;
    uint32_t born = 0;
    size_t turn = 0;                        // who is asked next whether it meets something
    bool given = false;
    Source last;
};

}  // namespace vxe
