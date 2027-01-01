// Undertow: liquids that are worked out drop by drop: they fall, splash, fill what is hollow, run down, carry what floats and push what stands in their way. For a bucket, a pool, a flood in a
// cellar or a stream of lava; a sea is the shape "water". The method is that of position based fluids (Macklin and Müller, 2013): every drop is moved until none has too many
// neighbours. Drops of different liquids are in one and the same sum, so oil comes up through water by itself.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "../core/vmath.h"

namespace vxe {

struct Entity;

struct LiquidKind {
    std::string name;
    float density = 1000;                   // kilograms in a cubic metre
    float thick = 0.02f;                    // 0 runs like water, 1 hardly at all
    float cling = 0.1f;                     // how much it holds on to what it touches
    float pull = 0.25f;                     // how much its drops hold together
    Color color{0.55f, 0.8f, 0.86f, 1};
    float clear = 4;                        // metres through which one can still see
    float milky = 0;                        // 0 light goes straight through, 1 it is thrown about, as in milk
    float rough = 0.03f, metal = 0, glow = 0;
    float foam = 1;
};

/** What a liquid cannot go through, as the physics knows it. */
struct LiquidWall {
    enum Type : uint8_t { Ball, Box, Pill, Hull, Triangle } type = Box;
    V3 at;                                  // the middle; of a triangle the first corner
    std::array<float, 9> turn{1, 0, 0, 0, 1, 0, 0, 0, 1};                                   // its axes, one after the other
    V3 half;                                // Ball x; Pill x the radius, y half its length along the first axis; of a triangle the second and, in `b`, the third corner
    V3 b;
    std::vector<std::array<float, 4>> planes;      // Hull, in its own space
    Entity* body = nullptr;                 // it moves, and is pushed
    V3 vel, spin;                           // spin in radians in a second
    V3 lo, hi;
};

class Liquids {
public:
    Liquids();
    ~Liquids();
    /** What stands still in a box, and what moves in it. */
    std::function<void(V3 lo, V3 hi, std::vector<LiquidWall>& out)> still, moving;
    /** A push at a place, in newton seconds. */
    std::function<void(Entity* e, V3 at, V3 impulse)> push;

    std::vector<LiquidKind> kinds;
    int kind(const std::string& name) const;

    /** How far drops are apart, in metres, and how many there may be. Another distance begins anew. */
    void detail(float apart, int most);
    float apart() const { return gap; }
    int most() const { return limit; }
    size_t count() const { return pos.size(); }
    bool awake() const { return rest < 0.8f; }
    void wake() { rest = 0; for (float& c : calm) c = 0; }

    /** A block of it. Returns how many drops. */
    int fill(int kind, V3 middle, V3 size, V3 vel = {});
    /** A stream through a round opening: so many litres. */
    void pour(int kind, V3 at, V3 way, float speed, float litres, float wide);
    /** Takes away what is in a box or a ball, and returns the litres. */
    float drain(V3 middle, V3 half, bool ball, int kind = -1);
    float litres(V3 middle, V3 half, int kind = -1) const;
    /** Works it out beside everything else; finish() waits for that and gives out the pushes. Nothing else here may be called in between, and the walls may not change. */
    void start(float seconds, float gravity);
    void finish();
    void step(float seconds, float gravity) { start(seconds, gravity); finish(); }
    void clear();
    void move(V3 by);                       // the zero of the world moved
    /** Something that stands still was put up, moved or taken away. */
    void walls() { blocks.clear(); wake(); }
    /** How full it is around a drop: 1 in the middle of a pool, near 0 for one that flies alone. */
    float filled(size_t i) const { return i < dense.size() ? dense[i] : 0.3f; }
    unsigned changed = 0;
    float ms = 0;

    std::vector<V3> pos, vel;
    std::vector<uint8_t> what;
    std::vector<float> foam;                // 0 … 1: air in it
    /** How a drop is seen: how far beside its place, and flat along n (1: round). */
    struct Skin { V3 by, n; float flat = 0; };
    std::vector<Skin> skin;

private:
    struct Push { Entity* body; V3 at, impulse; };
    std::vector<Push> pushes;
    std::thread working;
    void run(float seconds, float gravity);
    struct Hit { uint32_t wall; V3 impulse; V3 at; };
    float gap = 0.07f;
    int limit = 40000;
    float rest = 0;
    bool census = false;
    unsigned turns = 0;
    double carry = 0;
    uint32_t dice = 1;
    std::vector<LiquidWall> standing, going;
    std::unordered_map<uint64_t, std::vector<LiquidWall>> blocks;
    // of a step
    std::vector<V3> next, shift, curl;
    std::vector<float> px, py, pz;
    std::vector<Skin> skin2;
    std::unique_ptr<class Crew> crew;
    std::vector<float> whirl, lambda, dense, foam2, light, heavier, each, keeps, alongs;             // light: 1000 / the density; keeps, alongs: of every kind, what stays of its speed along a wall, and what it takes over from one that moves
    std::vector<float> calm, calm2;         // for how many seconds a drop has lain still
    std::vector<uint8_t> what2, stirred, touched, beside;      // touched: something moving is near this drop
    std::vector<uint32_t> first, cellOf, order;
    std::vector<const std::vector<LiquidWall>*> around;
    std::vector<uint32_t> nearList, nearCount;

    void small(float dt, float gravity, class Crew& crew, bool sort, bool last);
    const std::vector<LiquidWall>& blockAt(uint64_t key, int x, int y, int z);
};

/** Out of a wall: where a drop at p with radius r has to go, and the way out. False: it is not in it. `from` is where it came from, for walls without an inside. */
bool outOfWall(const LiquidWall& w, V3 from, V3 p, float r, V3& to, V3& n);

}  // namespace vxe
