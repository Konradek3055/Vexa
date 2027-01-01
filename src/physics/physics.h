// The physics of the engine: rigid bodies, triggers, joints, characters and cars, simulated by NVIDIA PhysX 5 on the processor.
//
// The engine owns the objects (Entity); this class mirrors them. Before a step it looks at what scripts changed (a new position is a
// jump, a new velocity is a push), after it the objects have their new positions and lists of what they touch.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../core/vmath.h"

namespace vxe {

struct Entity;
struct MeshData;
struct ModelAsset;
struct LiquidWall;

struct RayHit { Entity* entity = nullptr; V3 at, normal; float distance = 0; };

/** kind: distance (rope or rod), fixed, hinge, ball, slider, spring. Without b the other end is fixed in the world. */
struct JointSpec {
    std::string kind = "distance";
    Entity *a = nullptr, *b = nullptr;
    V3 anchor, axis{0, 1, 0};
    bool hasAnchor = false, hasLimits = false;
    float length = 0, stiffness = 1, damping = 0, lo = 0, hi = 0, motor = 0, force = 0, breakForce = 0;
};

struct CarSpec {
    std::vector<Entity*> wheels;            // the front ones steer
    float power = 12, top = 40, brakes = 18, steer = 35, spring = 9, damping = 0.75f, travel = 0.35f, grip = 1.6f;
    bool front = false, rear = true;        // driven wheels
};

class Physics {
public:
    Physics();
    ~Physics();
    Physics(const Physics&) = delete;

    std::function<const ModelAsset*(int)> model;
    std::vector<MeshData>* meshes = nullptr;
    /** Called before anything here changes: somebody may be looking at it from another thread. */
    std::function<void()> changes;

    void step(const std::vector<Entity*>& all, float gravity, float dt);
    /** The object goes away, or a scene is cleared. */
    void remove(Entity* e);
    void clear();
    /** The triangles of a model changed. */
    void reshape(int model);

    void joint(const JointSpec& s);
    void unjoint(const Entity* a, const Entity* b);
    void car(Entity* e, const CarSpec& s);
    void drive(Entity* e, float throttle, float steer, float brake);
    bool isCar(const Entity* e) const;
    /** Metres per second along the car. */
    float carSpeed(const Entity* e) const;

    /** Lets a figure fall: from now on physics moves its bones. `world`: the matrices of its nodes. False: this model has nothing to fall. */
    bool fall(Entity* e, const std::vector<M4>& world, float gravity, float strength);
    void stand(Entity* e);
    bool fallen(const Entity* e) const;
    /** The bones of a figure that fell (`known` says which are set), and the pose that its muscles should pull towards. */
    void figure(const Entity* e, std::vector<M4>& world, std::vector<char>& known) const;
    void aim(const Entity* e, const std::vector<M4>& world);
    void pushBone(const Entity* e, int node, V3 impulse);
    /** Height of the water at a place, if there is any. */
    std::function<bool(float x, float z, float& y)> water;

    /** Bodies only; objects without a body are left to the engine. `radius` > 0 throws a ball instead of a ray. */
    bool ray(V3 from, V3 dir, float max, float radius, const Entity* ignore, RayHit& out, bool still = false);      // still: only what never moves
    std::vector<Entity*> inside(V3 center, float radius);
    void explode(V3 center, float radius, float speed);

    /** What a liquid cannot go through in a box: `moving` says whether that which moves or that which stands still. `built` counts up when something that stands still comes, goes or is moved. */
    void walls(V3 lo, V3 hi, bool moving, std::vector<LiquidWall>& out) const;
    unsigned built() const;
    void pushAt(Entity* e, V3 at, V3 impulse);

    struct Stats { int bodies = 0, awake = 0, joints = 0, figures = 0; float ms = 0; };
    Stats stats() const;

private:
    struct Impl;
    std::unique_ptr<Impl> p;
};

}  // namespace vxe
