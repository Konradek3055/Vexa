// Figures that fall. Out of a model with a skeleton (or with moving parts) comes a chain of capsules: which bones count, how thick they
// are and how far each joint bends is read from the mesh and from the animations of the model, so nothing has to be set up by hand.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../core/vmath.h"

namespace physx { class PxPhysics; class PxScene; class PxRigidDynamic; class PxRigidActor; class PxMaterial; class PxD6Joint; }

namespace vxe {

struct MeshData;
struct ModelAsset;
struct Entity;

/** What a model falls apart into; the same for every object with that model and size. */
struct RagdollPlan {
    struct Part {
        int node = -1, parent = -1;             // node of the model; part it hangs on
        V3 a, b;                                // the ends of the capsule and
        float radius = 0.1f, volume = 0;        // its thickness, in the space of the node (without its scale)
        V3 atParent, atChild;                   // the joint as the parent and as this part see it
        Quat inParent, inChild;
        float twist = 0.3f, swingY = 0.6f, swingZ = 0.6f;       // how far it turns, radians
    };
    std::vector<Part> parts;                    // parents come first
    std::vector<int> partOf;                    // for every node: the part it moves with, -1 none
    static RagdollPlan make(const ModelAsset& m, const std::vector<MeshData>& meshes, V3 scale);
};

class Ragdoll {
public:
    /** `world`: the matrices of the nodes at this moment, in the world. */
    Ragdoll(physx::PxPhysics& P, physx::PxScene& scene, std::shared_ptr<const RagdollPlan> plan, Entity* owner, const std::vector<M4>& world, float strength, uint32_t number);
    ~Ragdoll();
    Ragdoll(const Ragdoll&) = delete;

    bool fine() const { return !bodies.empty(); }
    bool awake() const;
    int count() const { return (int)bodies.size(); }
    physx::PxRigidActor* root() const;
    /** Matrices of the nodes that have a part (in the world); the others stay as they are. `known` says which. */
    void pose(std::vector<M4>& world, std::vector<char>& known) const;
    /** With strength the muscles pull towards this pose of the model. */
    void aim(const std::vector<M4>& world);
    void move(V3 by);
    void addSpeed(V3 v);
    /** An impulse: on the part nearest to `at`, or shared out over the whole figure. */
    void push(V3 impulse, const V3* at);
    /** On the part that the node belongs to. */
    void pushPart(int node, V3 impulse);
    void force(V3 f);
    void explode(V3 center, float radius, float speed);
    /** A stronger or weaker gravity for this figure. */
    void pull(float acceleration);
    /** `level(x, z, y)` says where the water ends. */
    template <class F> void swim(F&& level, float gravity, float floats) { for (int i = 0; i < count(); i++) { float y; const V3 c = middle(i); if (level(c.x, c.z, y)) lift(i, y, gravity, floats); } }

    V3 speed() const;
    /** Where the object is while it lies: under its middle, at the height of the lowest part. */
    V3 place() const;
    V3 placed;                                  // as the engine was told, to see when a script moves it
    V3 told;
    V3 start;                                   // from the root part to the object, across the ground

private:
    std::shared_ptr<const RagdollPlan> plan;
    std::vector<physx::PxRigidDynamic*> bodies;
    std::vector<physx::PxD6Joint*> joints;      // one for each part but the first
    std::vector<M4> rest;                       // from the body to the node: its scale
    physx::PxMaterial* material = nullptr;
    float strength = 0;

    V3 middle(int i) const;
    void lift(int i, float level, float gravity, float floats);
};

}  // namespace vxe
