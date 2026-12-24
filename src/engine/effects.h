// Smoke, fire, dust, sparks: what an object with the field `effect` gives off. Where a puff is follows from the time alone and from where the object was when the puff
// began, so a film shows the same smoke however often and in whatever order its pictures are made.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../core/vmath.h"

namespace vxe {

struct TextureData;

/** One puff, flame or spark of this frame. The moving pictures of smoke and fire come from tools/bake_effects.cpp. */
struct Puff {
    enum Sheet { Smoke, Fire, Spark };
    V3 at;
    float size = 1;                         // metres from side to side
    Color color;
    float turn = 0, age = 0;                // radians; how much of its life is over, 0 … 1
    float heat = 0;                         // how brightly it glows
    int sheet = Smoke;
    float tall = 1;                         // flames are drawn out upwards
    V3 along;                               // sparks: the way they leave on the film
};

namespace effects {

/** Where the object was, and how much came out of it. */
struct Sample { double t = 0; V3 pos, up{0, 1, 0}; float amount = 1, size = 1, speed = 1; };

struct Order {
    int kind = 0, seed = 0;
    double now = 0;
    std::vector<Sample> been;               // in the order of time, at least one; before the first one it stood there too, unless it `began`
    bool began = false;
    bool loops = false;                     // the editor shows an explosion again and again
    bool tinted = false;
    Color tint;
    std::function<float(V3)> ground;        // the height of what is under a point
    size_t most = 3000;
};

const std::vector<std::string>& names();
/** −1: there is no such effect. */
int find(const std::string& name);
/** It happens once, as an explosion: at the moment when the amount leaves zero. */
bool once(int kind);
/** Seconds after which nothing is left of what came out. */
double lasts(int kind, float size, float speed);
/** Adds the puffs of now; `light`: how brightly the fire shines on what is around it, 0 … */
void puffs(const Order& o, std::vector<Puff>& out, float& light, Color& lightColor);

/** The two pictures for a renderer out of the three in the files: a: light from the right, the left, the top, how much it hides; b: light from below, from the eye, from behind, heat. */
bool sheets(const std::vector<uint8_t> (&files)[3], TextureData& a, TextureData& b);

}  // namespace effects
}  // namespace vxe
