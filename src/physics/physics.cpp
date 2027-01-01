#include "physics.h"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include <thread>
#include <unordered_map>

#include "../engine/engine.h"
#include "../engine/liquids.h"
#include "ragdoll.h"

#include <PxPhysicsAPI.h>

namespace vxe {

using namespace physx;

namespace {

PxVec3 vec(V3 v) { return {v.x, v.y, v.z}; }
V3 vec(const PxVec3& v) { return {v.x, v.y, v.z}; }
bool fine(V3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::fabs(v.x) < 1e6f && std::fabs(v.y) < 1e6f && std::fabs(v.z) < 1e6f; }

/** Angles of the engine (degrees; around Z, then X, then Y) ↔ quaternion. */
PxQuat quat(V3 deg) {
    const float k = 0.0174532925f;
    return (PxQuat(deg.y * k, PxVec3(0, 1, 0)) * PxQuat(deg.x * k, PxVec3(1, 0, 0)) * PxQuat(deg.z * k, PxVec3(0, 0, 1))).getNormalized();
}
V3 angles(const PxQuat& q) {
    const PxMat33 m(q);                                 // m(row, column)
    const float k = 57.2957795f, s = -m(1, 2);
    if (std::fabs(s) > 0.99999f) return V3(s > 0 ? 90.0f : -90.0f, std::atan2(-m(2, 0), m(0, 0)) * k, 0);
    return V3(std::asin(s) * k, std::atan2(m(0, 2), m(2, 2)) * k, std::atan2(m(1, 0), m(1, 1)) * k);
}

struct Errors : PxErrorCallback {
    void reportError(PxErrorCode::Enum, const char*, const char*, int) override {}
};

/** Who does the work of PhysX: a few threads with one list of tasks behind a lock. The list without a lock that PhysX brings along dies on Windows now and then when the steps follow each other quickly. */
class Workers : public PxCpuDispatcher {
public:
    explicit Workers(unsigned n) { for (unsigned i = 0; i < n; i++) threads.emplace_back([this] { run(); }); }
    ~Workers() override {
        { const std::lock_guard<std::mutex> l(lock); over = true; }
        wake.notify_all();
        for (std::thread& t : threads) t.join();
    }
    void submitTask(PxBaseTask& task) override {
        { const std::lock_guard<std::mutex> l(lock); tasks.push_back(&task); }
        wake.notify_one();
    }
    uint32_t getWorkerCount() const override { return (uint32_t)threads.size(); }

private:
    void run() {
        for (;;) {
            PxBaseTask* t;
            {
                std::unique_lock<std::mutex> l(lock);
                wake.wait(l, [this] { return over || !tasks.empty(); });
                if (tasks.empty()) return;
                t = tasks.front();
                tasks.pop_front();
            }
            t->run();
            t->release();
        }
    }
    std::mutex lock;
    std::condition_variable wake;
    std::deque<PxBaseTask*> tasks;
    std::vector<std::thread> threads;
    bool over = false;
};

/** One per program: PhysX allows a single foundation. */
struct Shared {
    PxDefaultAllocator alloc;
    Errors errors;
    PxFoundation* foundation = nullptr;
    PxPhysics* physics = nullptr;
    Workers* workers = nullptr;
    PxTolerancesScale scale;
    Shared() {
        foundation = PxCreateFoundation(PX_PHYSICS_VERSION, alloc, errors);
        if (!foundation) return;
        scale.length = 1;
        scale.speed = 10;
        physics = PxCreatePhysics(PX_PHYSICS_VERSION, *foundation, scale, false);
        if (physics) PxInitExtensions(*physics, nullptr);
        const unsigned cores = std::thread::hardware_concurrency();
        workers = new Workers(cores > 2 ? std::min(4u, cores - 1) : 1);
    }
    ~Shared() {
        delete workers;
        if (physics) { PxCloseExtensions(); physics->release(); }
        if (foundation) foundation->release();
    }
};
std::shared_ptr<Shared> shared() {
    static std::weak_ptr<Shared> one;
    std::shared_ptr<Shared> s = one.lock();
    if (!s) { s = std::make_shared<Shared>(); one = s; }
    return s;
}

enum : PxU32 { POINTS = 1, FAST = 2, MOVES = 4 };        // word0; the parts of a figure also have its number (word1), their bit and the bits they pass through

PxFilterFlags filter(PxFilterObjectAttributes a0, PxFilterData d0, PxFilterObjectAttributes a1, PxFilterData d1, PxPairFlags& flags, const void*, PxU32) {
    if (PxFilterObjectIsTrigger(a0) || PxFilterObjectIsTrigger(a1)) { flags = PxPairFlag::eTRIGGER_DEFAULT; return PxFilterFlag::eDEFAULT; }
    if (!((d0.word0 | d1.word0) & MOVES)) return PxFilterFlag::eSUPPRESS;
    if (d0.word1 && d0.word1 == d1.word1 && (d0.word3 & d1.word2)) return PxFilterFlag::eSUPPRESS;
    flags = PxPairFlag::eCONTACT_DEFAULT | PxPairFlag::eNOTIFY_TOUCH_FOUND | PxPairFlag::eNOTIFY_TOUCH_LOST | PxPairFlag::eNOTIFY_CONTACT_POINTS;
    if ((d0.word0 | d1.word0) & POINTS) flags |= PxPairFlag::eNOTIFY_TOUCH_PERSISTS;
    if ((d0.word0 | d1.word0) & FAST) flags |= PxPairFlag::eDETECT_CCD_CONTACT;
    return PxFilterFlag::eDEFAULT;
}

struct Pair {
    const Entity *a, *b;
    bool operator<(const Pair& o) const { return a != o.a ? a < o.a : b < o.b; }
};
Pair pairOf(const Entity* a, const Entity* b) { return a < b ? Pair{a, b} : Pair{b, a}; }

}  // namespace

struct Physics::Impl : PxSimulationEventCallback, PxUserControllerHitReport {
    struct Body {
        PxRigidActor* actor = nullptr;
        PxController* walker = nullptr;
        V3 drift;                           // what a liquid does to a character: it is carried along and held back
        PxMaterial* material = nullptr;
        std::string key;                    // what it was made from: when this changes, it is made again
        V3 pos, rot, vel, spin;             // as the engine saw them after the last step
        PxVec3 offset{0, 0, 0};             // from the origin of the object to the centre of a character
        bool upright = false, solid = false;      // solid: it stands still
        float fall = 0;
    };
    struct Rope { JointSpec s; PxJoint* j = nullptr; };
    struct Wheel { Entity* e; V3 at; float radius; bool steers, driven; float spin = 0, sink = 0; V3 turn; PxQuat rest{PxIdentity}; };
    struct Car { CarSpec s; std::vector<Wheel> wheels; float throttle = 0, steer = 0, brake = 0, angle = 0, speed = 0; };

    std::shared_ptr<Shared> px;
    PxScene* scene = nullptr;
    PxControllerManager* walkers = nullptr;
    std::unordered_map<const Entity*, Body> bodies;
    std::unordered_map<size_t, PxTriangleMesh*> meshOf;
    std::unordered_map<size_t, PxConvexMesh*> hullOf;
    std::vector<Rope> ropes;
    std::unordered_map<const Entity*, Car> cars;
    std::unordered_map<const Entity*, std::unique_ptr<Ragdoll>> figures;
    std::map<std::pair<int, std::string>, std::shared_ptr<const RagdollPlan>> plans;
    PxU32 figureNumber = 0;
    std::map<Pair, V3> touching;            // normal towards the first one
    std::set<Pair> triggers;
    Physics* self = nullptr;
    float ms = 0;
    unsigned built = 0;                     // what stands still has changed so many times

    bool open(float gravity) {
        if (scene) return true;
        px = shared();
        if (!px->physics || !px->workers) return false;
        PxSceneDesc d(px->scale);
        d.gravity = PxVec3(0, -gravity, 0);
        d.cpuDispatcher = px->workers;
        d.filterShader = filter;
        d.simulationEventCallback = this;
        d.flags |= PxSceneFlag::eENABLE_CCD | PxSceneFlag::eENABLE_PCM | PxSceneFlag::eENABLE_STABILIZATION;
        d.kineKineFilteringMode = PxPairFilteringMode::eKEEP;
        d.staticKineFilteringMode = PxPairFilteringMode::eKEEP;
        scene = px->physics->createScene(d);
        if (scene) walkers = PxCreateControllerManager(*scene);
        return scene && walkers;
    }

    void drop(Body& b) {
        if (b.walker) b.walker->release();
        else if (b.actor) b.actor->release();
        if (b.material) b.material->release();
        if (b.actor && b.solid) built++;
        b.actor = nullptr; b.walker = nullptr; b.material = nullptr;
    }
    void dropJoint(Rope& r) { if (r.j) r.j->release(); r.j = nullptr; }
    void forget(const Entity* e) {
        for (Rope& r : ropes) if (r.s.a == e || r.s.b == e) dropJoint(r);
        for (auto it = touching.begin(); it != touching.end();) it = it->first.a == e || it->first.b == e ? touching.erase(it) : std::next(it);
        for (auto it = triggers.begin(); it != triggers.end();) it = it->a == e || it->b == e ? triggers.erase(it) : std::next(it);
    }

    ~Impl() override { close(); }
    void close() {
        for (Rope& r : ropes) dropJoint(r);
        ropes.clear();
        cars.clear();
        figures.clear();
        plans.clear();
        for (auto& b : bodies) drop(b.second);
        bodies.clear();
        for (auto& m : meshOf) if (m.second) m.second->release();
        for (auto& m : hullOf) if (m.second) m.second->release();
        meshOf.clear();
        hullOf.clear();
        touching.clear();
        triggers.clear();
        if (walkers) walkers->release();
        if (scene) scene->release();
        walkers = nullptr;
        scene = nullptr;
    }

    // ---- shapes
    /** All triangles of a model (in the rest pose) or of a mesh, in the space of the object. */
    void soup(const Entity& e, std::vector<PxVec3>& v, std::vector<PxU32>& idx) const {
        auto add = [&](const MeshData& m, const M4& t) {
            const PxU32 from = (PxU32)v.size();
            for (size_t i = 0; i + 7 < m.verts.size(); i += 8) v.push_back(vec(t.point(V3(m.verts[i], m.verts[i + 1], m.verts[i + 2]))));
            for (uint32_t i : m.idx) idx.push_back(from + i);
        };
        const ModelAsset* a = self->model ? self->model(e.model) : nullptr;
        if (!a) { if (self->meshes && e.mesh >= 0 && e.mesh < (int)self->meshes->size()) add((*self->meshes)[(size_t)e.mesh], M4::identity()); return; }
        std::vector<M4> world(a->nodes.size());
        for (size_t i = 0; i < a->nodes.size(); i++) {
            const ModelNode& n = a->nodes[i];
            world[i] = trs(n.t, n.r, n.s);
            if (n.parent >= 0 && (size_t)n.parent < i) world[i] = world[(size_t)n.parent] * world[i];
            if (n.group < 0 || n.group >= (int)a->groups.size()) continue;
            for (const ModelPrim& q : a->groups[(size_t)n.group]) if (q.mesh >= 0 && q.mesh < (int)self->meshes->size()) add((*self->meshes)[(size_t)q.mesh], world[i]);
        }
    }
    /** Which geometry an object has: numbers, since the lists of the engine move in memory. */
    size_t shapeKey(const Entity& e) const { return self->model && self->model(e.model) ? (size_t)e.model * 2 + 1 : (size_t)std::max(0, e.mesh) * 2; }
    PxTriangleMesh* triangles(const Entity& e) {
        const size_t k = shapeKey(e);
        auto it = meshOf.find(k);
        if (it != meshOf.end()) return it->second;
        std::vector<PxVec3> v;
        std::vector<PxU32> idx;
        soup(e, v, idx);
        PxTriangleMesh* m = nullptr;
        if (v.size() >= 3 && idx.size() >= 3) {
            PxTriangleMeshDesc d;
            d.points = {v.data(), sizeof(PxVec3), (PxU32)v.size()};
            d.triangles = {idx.data(), 12, (PxU32)idx.size() / 3};
            m = PxCreateTriangleMesh(PxCookingParams(px->scale), d, px->physics->getPhysicsInsertionCallback());
        }
        return meshOf[k] = m;
    }
    PxConvexMesh* hull(const Entity& e) {
        const size_t k = shapeKey(e);
        auto it = hullOf.find(k);
        if (it != hullOf.end()) return it->second;
        std::vector<PxVec3> v;
        std::vector<PxU32> idx;
        soup(e, v, idx);
        PxConvexMesh* m = nullptr;
        if (v.size() >= 4) {
            PxConvexMeshDesc d;
            d.points = {v.data(), sizeof(PxVec3), (PxU32)v.size()};
            d.flags = PxConvexFlag::eCOMPUTE_CONVEX | PxConvexFlag::eQUANTIZE_INPUT | PxConvexFlag::eSHIFT_VERTICES;
            d.vertexLimit = 48;
            d.quantizedCount = 255;
            m = PxCreateConvexMesh(PxCookingParams(px->scale), d, px->physics->getPhysicsInsertionCallback());
        }
        return hullOf[k] = m;
    }

    static PxTransform poseOf(const Entity& e) {
        if (!e.parent) return PxTransform(vec(e.pos), quat(e.rot));
        // the place in the world of an object in a hierarchy (scales of the parents do not matter here, as in the picture)
        PxTransform t(vec(e.pos), quat(e.rot));
        int depth = 0;
        for (const Entity* q = e.parent; q && depth < 32; q = q->parent, depth++) t = PxTransform(vec(q->pos), quat(q->rot)) * t;
        return t;
    }

    std::string keyOf(const Entity& e, bool upright, bool wants) const {
        char t[320];
        snprintf(t, sizeof t, "%d %d %d %d %d %zu %.5g %.5g %.5g %.5g %.5g %.5g %.5g %.5g %.5g %.4g %.4g %.4g %d %d", e.body, e.collider, (int)e.trigger, (int)upright, (int)wants, shapeKey(e), (double)e.scale.x, (double)e.scale.y, (double)e.scale.z,
                 (double)e.lmin.x, (double)e.lmin.y, (double)e.lmin.z, (double)e.lmax.x, (double)e.lmax.y, (double)e.lmax.z, (double)e.mass, (double)e.friction, (double)e.bounce, (int)e.fast, (int)(e.parent != nullptr));
        return t;
    }

    Body* make(Entity& e, const std::string& key, bool upright, bool wants) {
        Body& b = bodies[&e];
        forget(&e);
        drop(b);
        b.key = key;
        b.upright = upright;
        b.pos = e.pos; b.rot = e.rot; b.vel = V3(); b.spin = V3();
        PxPhysics& P = *px->physics;
        b.material = P.createMaterial(std::clamp(e.friction, 0.0f, 10.0f), std::clamp(e.friction, 0.0f, 10.0f) * 0.9f, std::clamp(e.bounce, 0.0f, 1.0f));
        if (!b.material) return nullptr;
        if (e.bounce > 0) b.material->setRestitutionCombineMode(PxCombineMode::eMAX);
        const V3 h = e.halfExt(), c = (e.lmin + e.lmax) * 0.5f * e.scale;
        const auto big = [](float x) { return std::max(x, 0.001f); };
        if (e.body == 4) {                  // a character: a capsule that walks, climbs steps and slides along walls
            PxCapsuleControllerDesc d;
            d.radius = big(std::max(h.x, h.z));
            d.height = big(2 * (h.y - d.radius));
            d.contactOffset = d.radius * 0.1f;
            d.stepOffset = std::min(0.35f, std::max(0.0f, h.y));
            d.slopeLimit = std::cos(50 * 0.0174533f);
            d.material = b.material;
            d.reportCallback = this;
            d.climbingMode = PxCapsuleClimbingMode::eCONSTRAINED;
            const PxVec3 at = poseOf(e).p + vec(c);
            d.position = PxExtendedVec3(at.x, at.y, at.z);
            if (!d.isValid()) return nullptr;
            b.walker = walkers->createController(d);
            if (!b.walker) return nullptr;
            b.offset = vec(c);
            b.actor = b.walker->getActor();
            b.actor->userData = &e;
            PxShape* s = nullptr;
            b.actor->getShapes(&s, 1);
            if (s) s->setSimulationFilterData(PxFilterData(MOVES * 0, 0, 0, 0));
            return &b;
        }
        const PxTransform pose = poseOf(e);
        if (!pose.isSane() || !fine(e.pos)) return nullptr;
        const bool still = e.body == 2 && !e.trigger;
        if (still) b.actor = P.createRigidStatic(pose);
        else {
            PxRigidDynamic* d = P.createRigidDynamic(pose);
            b.actor = d;
            if (e.body != 1 || e.trigger) d->setRigidBodyFlag(PxRigidBodyFlag::eKINEMATIC, true);
        }
        if (!b.actor) return nullptr;
        b.actor->userData = &e;
        int kind = e.collider;
        if (kind == 4 && e.body == 1) kind = 5;                                 // PhysX moves only shapes without hollows
        if (kind == 4 && e.trigger) kind = 5;
        PxShape* s = nullptr;
        PxTransform local(vec(c));
        const PxShapeFlags flags = e.trigger ? PxShapeFlags(PxShapeFlag::eTRIGGER_SHAPE) : PxShapeFlag::eSIMULATION_SHAPE | PxShapeFlag::eSCENE_QUERY_SHAPE;
        const PxMeshScale scale(vec(e.scale));
        if (kind == 4) if (PxTriangleMesh* m = triangles(e)) { const PxTriangleMeshGeometry g(m, scale, PxMeshGeometryFlag::eDOUBLE_SIDED); if (g.isValid()) { s = PxRigidActorExt::createExclusiveShape(*b.actor, g, *b.material, flags); local = PxTransform(PxIdentity); } }
        if (kind == 5) if (PxConvexMesh* m = hull(e)) { const PxConvexMeshGeometry g(m, scale); if (g.isValid()) { s = PxRigidActorExt::createExclusiveShape(*b.actor, g, *b.material, flags); local = PxTransform(PxIdentity); } }
        if (!s && kind == 1) s = PxRigidActorExt::createExclusiveShape(*b.actor, PxSphereGeometry(big(std::max(h.x, std::max(h.y, h.z)))), *b.material, flags);
        if (!s && kind == 2) {
            const float r = big(std::max(h.x, h.z));
            local.q = PxQuat(PxHalfPi, PxVec3(0, 0, 1));                        // PhysX lays capsules along X
            s = PxRigidActorExt::createExclusiveShape(*b.actor, PxCapsuleGeometry(r, big(h.y - r)), *b.material, flags);
        }
        if (!s) { local.q = PxQuat(PxIdentity); s = PxRigidActorExt::createExclusiveShape(*b.actor, PxBoxGeometry(big(h.x), big(h.y), big(h.z)), *b.material, flags); }
        if (!s) return nullptr;
        s->setLocalPose(local);
        const float small = std::min(h.x, std::min(h.y, h.z));
        s->setContactOffset(std::clamp(small * 0.1f, 0.005f, 0.04f));
        s->setSimulationFilterData(PxFilterData((wants ? POINTS : 0u) | (e.fast ? FAST : 0u) | (e.body == 1 ? MOVES : 0u), 0, 0, 0));
        if (upright) b.material->setFrictionCombineMode(PxCombineMode::eMIN);   // a player does not stick to walls
        if (auto* d = b.actor->is<PxRigidDynamic>(); d && e.body == 1 && !e.trigger) {
            PxRigidBodyExt::setMassAndUpdateInertia(*d, std::clamp(e.mass, 0.001f, 1e7f));
            d->setMaxAngularVelocity(60);
            d->setMaxDepenetrationVelocity(8);
            d->setSolverIterationCounts(8, 2);
            if (upright) d->setRigidDynamicLockFlags(PxRigidDynamicLockFlag::eLOCK_ANGULAR_X | PxRigidDynamicLockFlag::eLOCK_ANGULAR_Y | PxRigidDynamicLockFlag::eLOCK_ANGULAR_Z);
            if (e.fast) d->setRigidBodyFlag(PxRigidBodyFlag::eENABLE_CCD, true);
        }
        b.solid = !e.trigger && b.actor->is<PxRigidStatic>();
        if (b.solid) built++;
        scene->addActor(*b.actor);
        return &b;
    }

    // ---- what PhysX tells
    void onContact(const PxContactPairHeader& h, const PxContactPair* pairs, PxU32 n) override {
        if (h.flags & (PxContactPairHeaderFlag::eREMOVED_ACTOR_0 | PxContactPairHeaderFlag::eREMOVED_ACTOR_1)) return;
        const auto *a = (const Entity*)h.actors[0]->userData, *b = (const Entity*)h.actors[1]->userData;
        if (!a || !b || a == b) return;
        for (PxU32 i = 0; i < n; i++) {
            if (pairs[i].events & PxPairFlag::eNOTIFY_TOUCH_LOST) { touching.erase(pairOf(a, b)); continue; }
            PxContactPairPoint pt[16];
            const PxU32 k = pairs[i].extractContacts(pt, 16);
            PxVec3 best(0);
            for (PxU32 j = 0; j < k; j++) if (std::fabs(pt[j].normal.y) >= std::fabs(best.y)) best = pt[j].normal;                 // from the second to the first
            touching[pairOf(a, b)] = vec(a < b ? best : -best);
        }
    }
    void onTrigger(PxTriggerPair* pairs, PxU32 n) override {
        for (PxU32 i = 0; i < n; i++) {
            if (pairs[i].flags & (PxTriggerPairFlag::eREMOVED_SHAPE_TRIGGER | PxTriggerPairFlag::eREMOVED_SHAPE_OTHER)) continue;
            const auto *a = (const Entity*)pairs[i].triggerActor->userData, *b = (const Entity*)pairs[i].otherActor->userData;
            if (!a || !b || b->body == 2) continue;                               // floors and walls do not walk in
            if (pairs[i].status == PxPairFlag::eNOTIFY_TOUCH_FOUND) triggers.insert(pairOf(a, b)); else triggers.erase(pairOf(a, b));
        }
    }
    void onConstraintBreak(PxConstraintInfo* c, PxU32 n) override {
        for (PxU32 i = 0; i < n; i++) for (Rope& r : ropes) if (r.j && r.j == c[i].externalReference) r.s.a = nullptr;                // taken away after the step
    }
    void onWake(PxActor**, PxU32) override {}
    void onSleep(PxActor**, PxU32) override {}
    void onAdvance(const PxRigidBody* const*, const PxTransform*, const PxU32) override {}

    std::vector<std::pair<const Entity*, V3>> bumped;
    void onShapeHit(const PxControllerShapeHit& hit) override {
        const auto* me = (const Entity*)hit.controller->getActor()->userData;
        const auto* other = (const Entity*)hit.actor->userData;
        if (!me || !other) return;
        touching[pairOf(me, other)] = me < other ? vec(hit.worldNormal) : -vec(hit.worldNormal);
        bumped.push_back({me, V3()});
        auto* d = hit.actor->is<PxRigidDynamic>();
        if (d && !(d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC) && hit.dir.y > -0.3f) {
            const float push = std::min(4.0f, 60.0f / d->getMass()) * 0.35f;
            const PxVec3 at((float)hit.worldPos.x, (float)hit.worldPos.y, (float)hit.worldPos.z);
            PxRigidBodyExt::addForceAtPos(*d, PxVec3(hit.dir.x, 0, hit.dir.z) * push * d->getMass(), at, PxForceMode::eIMPULSE);
        }
    }
    void onControllerHit(const PxControllersHit& hit) override {
        const auto *a = (const Entity*)hit.controller->getActor()->userData, *b = (const Entity*)hit.other->getActor()->userData;
        if (a && b) touching[pairOf(a, b)] = a < b ? vec(hit.worldNormal) : -vec(hit.worldNormal);
    }
    void onObstacleHit(const PxControllerObstacleHit&) override {}

    // ---- joints
    void connect(Rope& r) {
        const JointSpec& s = r.s;
        auto actor = [&](const Entity* e) -> PxRigidActor* { if (const auto f = figures.find(e); f != figures.end()) return f->second->root(); auto it = e ? bodies.find(e) : bodies.end(); return it == bodies.end() || it->second.walker ? nullptr : it->second.actor; };
        PxRigidActor *a = actor(s.a), *b = actor(s.b);
        if (!a && !b) return;
        const PxTransform ta = a ? a->getGlobalPose() : s.a ? poseOf(*s.a) : PxTransform(PxIdentity), tb = b ? b->getGlobalPose() : s.b ? poseOf(*s.b) : PxTransform(vec(s.anchor));
        PxVec3 axis = vec(s.axis);
        axis = axis.magnitudeSquared() > 1e-8f ? axis.getNormalized() : PxVec3(0, 1, 0);
        const PxQuat along = PxShortestRotation(PxVec3(1, 0, 0), axis);         // joints of PhysX turn around and slide along X
        const PxVec3 at = s.hasAnchor ? vec(s.anchor) : s.kind == "distance" || s.kind == "spring" ? tb.p : (ta.p + tb.p) * 0.5f;
        const PxTransform w(at, along);
        PxTransform la = a ? ta.transformInv(w) : w, lb = b ? tb.transformInv(w) : w;
        PxPhysics& P = *px->physics;
        if (s.kind == "fixed") r.j = PxFixedJointCreate(P, a, la, b, lb);
        else if (s.kind == "hinge") {
            PxRevoluteJoint* j = PxRevoluteJointCreate(P, a, la, b, lb);
            if (j && s.hasLimits) { j->setLimit(PxJointAngularLimitPair(std::max(-6.2f, std::min(s.lo, s.hi) * 0.0174533f), std::min(6.2f, std::max(s.lo, s.hi) * 0.0174533f))); j->setRevoluteJointFlag(PxRevoluteJointFlag::eLIMIT_ENABLED, true); }
            if (j && s.motor != 0) { j->setDriveVelocity(s.motor * 0.0174533f); j->setDriveForceLimit(s.force > 0 ? s.force : PX_MAX_F32); j->setRevoluteJointFlag(PxRevoluteJointFlag::eDRIVE_ENABLED, true); }
            r.j = j;
        } else if (s.kind == "ball") {
            PxSphericalJoint* j = PxSphericalJointCreate(P, a, la, b, lb);
            if (j && s.hasLimits) { const float c = std::clamp(std::max(std::fabs(s.lo), std::fabs(s.hi)) * 0.0174533f, 0.02f, 3.1f); j->setLimitCone(PxJointLimitCone(c, c)); j->setSphericalJointFlag(PxSphericalJointFlag::eLIMIT_ENABLED, true); }
            r.j = j;
        } else if (s.kind == "slider") {
            PxPrismaticJoint* j = PxPrismaticJointCreate(P, a, la, b, lb);
            if (j && s.hasLimits) { j->setLimit(PxJointLinearLimitPair(px->scale, std::min(s.lo, s.hi), std::max(s.lo, s.hi))); j->setPrismaticJointFlag(PxPrismaticJointFlag::eLIMIT_ENABLED, true); }
            r.j = j;
        } else {
            // the ends are the middles of the objects, unless an anchor says otherwise
            if (a) la = PxTransform(PxIdentity); else la = PxTransform(ta.p);
            if (b) lb = s.hasAnchor && s.b ? tb.transformInv(PxTransform(at)) : PxTransform(PxIdentity); else lb = PxTransform(at);
            PxDistanceJoint* j = PxDistanceJointCreate(P, a, la, b, lb);
            if (j) {
                const float len = std::max(0.0f, s.length);
                j->setMaxDistance(len);
                j->setDistanceJointFlag(PxDistanceJointFlag::eMAX_DISTANCE_ENABLED, true);
                const bool soft = s.kind == "spring" || s.stiffness < 0.999f;
                if (soft) {
                    const float m = a && a->is<PxRigidDynamic>() ? a->is<PxRigidDynamic>()->getMass() : b && b->is<PxRigidDynamic>() ? b->is<PxRigidDynamic>()->getMass() : 1;
                    const float k = std::max(0.02f, s.stiffness) * 400 * m;
                    j->setStiffness(k);
                    j->setDamping(s.damping > 0 ? s.damping * m : 0.15f * std::sqrt(k * m));
                    j->setDistanceJointFlag(PxDistanceJointFlag::eSPRING_ENABLED, true);
                }
                if (s.kind == "spring" || s.lo == len) { j->setMinDistance(len); j->setDistanceJointFlag(PxDistanceJointFlag::eMIN_DISTANCE_ENABLED, true); }
            }
            r.j = j;
        }
        if (!r.j) return;
        if (s.breakForce > 0) r.j->setBreakForce(s.breakForce, s.breakForce);
        for (PxRigidActor* x : {a, b}) if (auto* d = x ? x->is<PxRigidDynamic>() : nullptr) if (!(d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC)) d->wakeUp();
    }

    // ---- cars: a ray under every wheel, a spring, and tyres that hold on sideways
    void driveCars(float h, float gravity) {
        for (auto& [e, c] : cars) {
            auto it = bodies.find(e);
            auto* d = it == bodies.end() || !it->second.actor ? nullptr : it->second.actor->is<PxRigidDynamic>();
            if (!d || (d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC)) continue;
            const PxTransform t = d->getGlobalPose();
            const PxVec3 up = t.q.rotate(PxVec3(0, 1, 0)), ahead = t.q.rotate(PxVec3(0, 0, 1));
            const float m = d->getMass(), n = (float)c.wheels.size();
            c.speed = d->getLinearVelocity().dot(ahead);
            const float want = c.steer * c.s.steer / (1 + std::fabs(c.speed) * 0.035f);
            c.angle += std::clamp(want - c.angle, -160 * h, 160 * h);
            if (c.throttle != 0 || c.steer != 0) d->wakeUp();
            int drivenCount = 0;
            for (const Wheel& w : c.wheels) drivenCount += w.driven;
            for (Wheel& w : c.wheels) {
                const PxVec3 hub = t.transform(vec(w.at));
                RayHit hit;
                const float reach = c.s.travel + w.radius;
                const bool ground = self->ray(vec(hub + up * (c.s.travel * 0.5f)), vec(-up), reach + c.s.travel * 0.5f, 0, e, hit);
                const float room = ground ? hit.distance - c.s.travel * 0.5f - w.radius : c.s.travel;                   // from the hub to the wheel's place
                const float sink = std::clamp(c.s.travel * 0.5f - room, 0.0f, c.s.travel);
                const float was = w.sink;
                w.sink = ground ? sink : 0;
                const PxQuat turned = t.q * PxQuat((w.steers ? c.angle : 0) * 0.0174533f, PxVec3(0, 1, 0));
                const PxVec3 fwd = turned.rotate(PxVec3(0, 0, 1)), side = turned.rotate(PxVec3(1, 0, 0));
                if (ground && sink > 0) {
                    const PxVec3 at = vec(hit.at), nrm = vec(hit.normal), v = PxRigidBodyExt::getVelocityAtPos(*d, at);
                    const float k = c.s.spring * gravity * 0.5f / c.s.travel * m / n, damp = c.s.damping * 2 * std::sqrt(k * m / n);
                    const float load = std::clamp(k * sink + damp * (sink - was) / h, 0.0f, m * gravity * 3);
                    PxVec3 f = nrm * load;
                    const PxVec3 fn = (fwd - nrm * fwd.dot(nrm)).getNormalized(), sn = (side - nrm * side.dot(nrm)).getNormalized();
                    const float vs = v.dot(sn), vf = v.dot(fn);
                    float along = 0;
                    if (w.driven && drivenCount) { const float left = 1 - std::min(1.0f, std::fabs(vf) / std::max(1.0f, c.s.top)); if (c.throttle * vf >= 0 || std::fabs(vf) < 1) along += c.throttle * c.s.power * m * left / (float)drivenCount; }
                    const float stop = std::max(c.brake, c.throttle * vf < 0 && std::fabs(vf) > 1 ? 1.0f : 0.0f);
                    const float slow = stop * c.s.brakes + (c.throttle == 0 ? 1.2f : 0.15f);
                    along -= std::clamp(vf / h * 0.5f, -slow, slow) * m / n;
                    float across = -vs / h * 0.45f * m / n;
                    const float most = c.s.grip * load, all = std::sqrt(along * along + across * across);                 // a tyre can only hold so much
                    if (all > most && all > 0) { along *= most / all; across *= most / all; }
                    f += fn * along + sn * across;
                    PxRigidBodyExt::addForceAtPos(*d, f, at + up * (w.radius * 0.55f), PxForceMode::eFORCE);
                    if (hit.entity) if (auto o = bodies.find(hit.entity); o != bodies.end() && o->second.actor) if (auto* od = o->second.actor->is<PxRigidDynamic>(); od && !(od->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC)) PxRigidBodyExt::addForceAtPos(*od, -nrm * load, at, PxForceMode::eFORCE);
                    w.spin += vf / w.radius * h * 57.2958f;
                } else w.spin += (w.driven ? c.throttle * 900 : 0) * h;
                w.spin = std::fmod(w.spin, 360.0f);
                w.turn = V3(w.spin, w.steers ? c.angle : 0, 0);
            }
        }
    }
    void placeWheels() {
        for (auto& [e, c] : cars) {
            auto it = bodies.find(e);
            if (it == bodies.end() || !it->second.actor) continue;
            const PxTransform t = it->second.actor->getGlobalPose();
            for (Wheel& w : c.wheels) {
                if (!w.e) continue;
                const float drop = w.sink > 0 ? c.s.travel * 0.5f - w.sink : c.s.travel * 0.5f;
                const PxQuat q = PxQuat(w.turn.y * 0.0174533f, PxVec3(0, 1, 0)) * PxQuat(w.turn.x * 0.0174533f, PxVec3(1, 0, 0));
                const PxTransform local(vec(w.at) - PxVec3(0, drop, 0), q);
                const PxTransform o = w.e->parent == e ? local : t * local;
                w.e->pos = vec(o.p);
                w.e->rot = angles(o.q * w.rest);
            }
        }
    }
};

Physics::Physics() : p(std::make_unique<Impl>()) { p->self = this; }
Physics::~Physics() = default;

void Physics::remove(Entity* e) {
    if (changes) changes();
    p->forget(e);
    p->ropes.erase(std::remove_if(p->ropes.begin(), p->ropes.end(), [&](const Impl::Rope& r) { return r.s.a == e || r.s.b == e; }), p->ropes.end());
    p->cars.erase(e);
    p->figures.erase(e);
    for (auto& c : p->cars) for (auto& w : c.second.wheels) if (w.e == e) w.e = nullptr;
    auto it = p->bodies.find(e);
    if (it != p->bodies.end()) { p->drop(it->second); p->bodies.erase(it); }
}
void Physics::clear() {
    if (changes) changes(); p->close(); }
void Physics::reshape(int model) {
    if (changes) changes();
    const size_t k = (size_t)model * 2 + 1;
    for (auto& [e, b] : p->bodies) if (p->shapeKey(*e) == k) b.key.clear(); else if (auto* d = b.actor ? b.actor->is<PxRigidDynamic>() : nullptr; d && !b.walker && d->getScene() && !(d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC)) d->wakeUp();
    if (const auto m = p->meshOf.find(k); m != p->meshOf.end()) { if (m->second) m->second->release(); p->meshOf.erase(m); }
    if (const auto m = p->hullOf.find(k); m != p->hullOf.end()) { if (m->second) m->second->release(); p->hullOf.erase(m); }
}

void Physics::joint(const JointSpec& s) { if (changes) changes(); p->ropes.push_back({s, nullptr}); }
void Physics::unjoint(const Entity* a, const Entity* b) {
    if (changes) changes();
    auto gone = [&](Impl::Rope& r) {
        const bool out = (!a || r.s.a == a || r.s.b == a) && (!b || r.s.a == b || r.s.b == b);
        if (out) { p->dropJoint(r); for (const Entity* e : {r.s.a, r.s.b}) if (auto it = p->bodies.find(e); e && it != p->bodies.end() && it->second.actor) if (auto* d = it->second.actor->is<PxRigidDynamic>(); d && !(d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC)) d->wakeUp(); }
        return out;
    };
    p->ropes.erase(std::remove_if(p->ropes.begin(), p->ropes.end(), gone), p->ropes.end());
}

void Physics::car(Entity* e, const CarSpec& s) {
    if (changes) changes();
    Impl::Car c;
    c.s = s;
    const PxTransform t = Impl::poseOf(*e);
    float mid = 0;
    for (Entity* w : s.wheels) {
        const PxTransform o = Impl::poseOf(*w), l = t.transformInv(o);
        const V3 h = w->halfExt();
        c.wheels.push_back({w, vec(l.p), std::max(0.05f, std::max(h.y, h.z)), false, false, 0, 0, V3(), l.q});
        mid += l.p.z / (float)s.wheels.size();
    }
    for (auto& w : c.wheels) { const bool front = w.at.z >= mid; w.steers = front; w.driven = front ? s.front : s.rear; }
    p->cars[e] = std::move(c);
}
void Physics::drive(Entity* e, float throttle, float steer, float brake) {
    if (changes) changes();
    auto it = p->cars.find(e);
    if (it == p->cars.end()) return;
    it->second.throttle = std::clamp(throttle, -1.0f, 1.0f);
    it->second.steer = std::clamp(steer, -1.0f, 1.0f);
    it->second.brake = std::clamp(brake, 0.0f, 1.0f);
}
bool Physics::isCar(const Entity* e) const { return p->cars.count(e) > 0; }
float Physics::carSpeed(const Entity* e) const { auto it = p->cars.find(e); return it == p->cars.end() ? 0 : it->second.speed; }

bool Physics::ray(V3 from, V3 dir, float max, float radius, const Entity* ignore, RayHit& out, bool still) {
    if (!p->scene || !fine(from) || !fine(dir) || !(max > 0) || dir.len() < 1e-6f) return false;
    struct Skip : PxQueryFilterCallback {
        const Entity* e;
        PxQueryHitType::Enum preFilter(const PxFilterData&, const PxShape*, const PxRigidActor* a, PxHitFlags&) override { return a->userData == e ? PxQueryHitType::eNONE : PxQueryHitType::eBLOCK; }
        PxQueryHitType::Enum postFilter(const PxFilterData&, const PxQueryHit&, const PxShape*, const PxRigidActor*) override { return PxQueryHitType::eBLOCK; }
    } skip;
    skip.e = ignore;
    const PxQueryFilterData f(still ? PxQueryFlag::eSTATIC | PxQueryFlag::ePREFILTER : PxQueryFlag::eSTATIC | PxQueryFlag::eDYNAMIC | PxQueryFlag::ePREFILTER);
    const PxHitFlags want = PxHitFlag::ePOSITION | PxHitFlag::eNORMAL;
    const float far = std::min(max, 1e5f);
    PxRaycastBuffer r;
    PxSweepBuffer s;
    const PxLocationHit* h = nullptr;
    const PxRigidActor* who = nullptr;
    if (radius > 0) { if (p->scene->sweep(PxSphereGeometry(std::min(radius, 1000.0f)), PxTransform(vec(from)), vec(dir.norm()), far, s, want, f, &skip) && s.hasBlock) { h = &s.block; who = s.block.actor; } }
    else if (p->scene->raycast(vec(from), vec(dir.norm()), far, r, want, f, &skip) && r.hasBlock) { h = &r.block; who = r.block.actor; }
    if (!h) return false;
    out.entity = (Entity*)who->userData;
    out.at = vec(h->position);
    out.normal = vec(h->normal);
    out.distance = h->distance;
    return out.entity != nullptr;
}

std::vector<Entity*> Physics::inside(V3 center, float radius) {
    std::vector<Entity*> out;
    if (!p->scene || !fine(center) || !(radius > 0)) return out;
    std::vector<PxOverlapHit> hits(1024);
    PxOverlapBuffer b(hits.data(), (PxU32)hits.size());
    p->scene->overlap(PxSphereGeometry(std::min(radius, 1e5f)), PxTransform(vec(center)), b, PxQueryFilterData(PxQueryFlag::eSTATIC | PxQueryFlag::eDYNAMIC | PxQueryFlag::eNO_BLOCK));
    for (PxU32 i = 0; i < b.nbTouches; i++) if (auto* e = (Entity*)b.touches[i].actor->userData) if (std::find(out.begin(), out.end(), e) == out.end()) out.push_back(e);
    return out;
}

bool Physics::fall(Entity* e, const std::vector<M4>& world, float gravity, float strength) {
    if (changes) changes();
    const ModelAsset* m = model ? model(e->model) : nullptr;
    if (!m || !meshes || !p->open(gravity)) return false;
    char size[64];
    snprintf(size, sizeof size, "%.4g %.4g %.4g", (double)e->scale.x, (double)e->scale.y, (double)e->scale.z);
    if (p->plans.size() > 256) p->plans.clear();
    auto& plan = p->plans[{e->model, size}];
    if (!plan) plan = std::make_shared<RagdollPlan>(RagdollPlan::make(*m, *meshes, e->scale));
    if (plan->parts.empty()) return false;
    stand(e);
    p->forget(e);
    if (const auto it = p->bodies.find(e); it != p->bodies.end()) { p->drop(it->second); p->bodies.erase(it); }
    auto r = std::make_unique<Ragdoll>(*p->px->physics, *p->scene, plan, e, world, strength, ++p->figureNumber);
    if (!r->fine()) return false;
    r->placed = e->pos;
    r->told = e->vel;
    p->figures[e] = std::move(r);
    return true;
}
void Physics::stand(Entity* e) {
    if (changes) changes();
    if (!p->figures.count(e)) return;
    p->forget(e);
    p->figures.erase(e);
}
bool Physics::fallen(const Entity* e) const { return p->figures.count(e) > 0; }
void Physics::figure(const Entity* e, std::vector<M4>& world, std::vector<char>& known) const { if (const auto it = p->figures.find(e); it != p->figures.end()) it->second->pose(world, known); }
void Physics::aim(const Entity* e, const std::vector<M4>& world) {
    if (changes) changes(); if (const auto it = p->figures.find(e); it != p->figures.end()) it->second->aim(world); }
void Physics::pushBone(const Entity* e, int node, V3 impulse) {
    if (changes) changes(); if (const auto it = p->figures.find(e); it != p->figures.end() && fine(impulse)) it->second->pushPart(node, impulse); }

void Physics::explode(V3 center, float radius, float speed) {
    if (changes) changes();
    for (Entity* e : inside(center, radius)) {
        if (const auto f = p->figures.find(e); f != p->figures.end()) { f->second->explode(center, radius, speed); continue; }
        auto it = p->bodies.find(e);
        auto* d = it == p->bodies.end() || it->second.walker || !it->second.actor ? nullptr : it->second.actor->is<PxRigidDynamic>();
        if (!d || (d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC)) continue;
        PxVec3 way = d->getGlobalPose().p - vec(center);
        const float l = way.magnitude(), k = std::max(0.0f, 1 - l / radius);
        way = l > 1e-3f ? way / l : PxVec3(0, 1, 0);
        way.y += 0.35f;
        // a little beside the middle, so that things tumble
        PxRigidBodyExt::addForceAtPos(*d, way * speed * k * d->getMass(), d->getGlobalPose().p + PxVec3(0.05f, -0.1f, 0.03f), PxForceMode::eIMPULSE);
        const V3 v = vec(d->getLinearVelocity());
        e->vel = it->second.vel = v;
        e->kicked = true;
    }
}

unsigned Physics::built() const { return p->built; }

void Physics::walls(V3 lo, V3 hi, bool moving, std::vector<LiquidWall>& out) const {
    if (!p->scene || !fine(lo) || !fine(hi)) return;
    std::vector<PxOverlapHit> hits(moving ? 1024 : 256);
    PxOverlapBuffer b(hits.data(), (PxU32)hits.size());
    const V3 half = (hi - lo) * 0.5f, mid = (hi + lo) * 0.5f;
    const PxBoxGeometry box(std::max(half.x, 0.001f), std::max(half.y, 0.001f), std::max(half.z, 0.001f));
    p->scene->overlap(box, PxTransform(vec(mid)), b, PxQueryFilterData((moving ? PxQueryFlag::eDYNAMIC : PxQueryFlag::eSTATIC) | PxQueryFlag::eNO_BLOCK));
    for (PxU32 i = 0; i < b.nbTouches; i++) {
        const PxShape* s = b.touches[i].shape;
        const PxRigidActor* a = b.touches[i].actor;
        const PxTransform t = PxShapeExt::getGlobalPose(*s, *a);
        const PxGeometry& g = s->getGeometry();
        LiquidWall w;
        w.at = vec(t.p);
        const PxMat33 m(t.q);
        for (int c = 0; c < 3; c++) for (int r = 0; r < 3; r++) w.turn[(size_t)(c * 3 + r)] = m[c][r];
        const PxBounds3 far = PxShapeExt::getWorldBounds(*s, *a, 1.0f);
        w.lo = vec(far.minimum); w.hi = vec(far.maximum);
        if (moving) {
            w.body = (Entity*)a->userData;
            if (const auto* d = a->is<PxRigidDynamic>()) { w.vel = vec(d->getLinearVelocity()); w.spin = vec(d->getAngularVelocity()); }
            if (const auto it = p->bodies.find(w.body); it != p->bodies.end() && it->second.walker) { w.vel = w.body->vel + it->second.drift; w.spin = V3(); if (w.body->onGround) w.vel.y = 0; }
        }
        switch (g.getType()) {
        case PxGeometryType::eSPHERE: w.type = LiquidWall::Ball; w.half.x = static_cast<const PxSphereGeometry&>(g).radius; break;
        case PxGeometryType::eCAPSULE: w.type = LiquidWall::Pill; w.half = V3(static_cast<const PxCapsuleGeometry&>(g).radius, static_cast<const PxCapsuleGeometry&>(g).halfHeight, 0); break;
        case PxGeometryType::eBOX: w.type = LiquidWall::Box; w.half = vec(static_cast<const PxBoxGeometry&>(g).halfExtents); break;
        case PxGeometryType::eCONVEXMESH: {
            const auto& c = static_cast<const PxConvexMeshGeometry&>(g);
            w.type = LiquidWall::Hull;
            w.half = (w.hi - w.lo) * 0.5f;
            const PxMat33 back = c.scale.getInverse().toMat33().getTranspose();
            for (PxU32 k = 0; k < c.convexMesh->getNbPolygons(); k++) {
                PxHullPolygon q;
                if (!c.convexMesh->getPolygonData(k, q)) continue;
                PxVec3 n = back * PxVec3(q.mPlane[0], q.mPlane[1], q.mPlane[2]);
                const float l = n.normalize();
                if (l > 1e-9f) w.planes.push_back({n.x, n.y, n.z, q.mPlane[3] / l});
            }
            break;
        }
        case PxGeometryType::eTRIANGLEMESH: {
            const auto& c = static_cast<const PxTriangleMeshGeometry&>(g);
            std::vector<PxU32> found(4096);
            bool more = false;
            const PxU32 n = PxMeshQuery::findOverlapTriangleMesh(box, PxTransform(vec(mid)), c, t, found.data(), (PxU32)found.size(), 0, more);
            for (PxU32 k = 0; k < n; k++) {
                PxTriangle q;
                PxMeshQuery::getTriangle(c, t, found[k], q);
                LiquidWall v;
                v.type = LiquidWall::Triangle;
                v.at = vec(q.verts[0]); v.half = vec(q.verts[1]); v.b = vec(q.verts[2]);
                v.lo = V3(std::min({v.at.x, v.half.x, v.b.x}), std::min({v.at.y, v.half.y, v.b.y}), std::min({v.at.z, v.half.z, v.b.z}));
                v.hi = V3(std::max({v.at.x, v.half.x, v.b.x}), std::max({v.at.y, v.half.y, v.b.y}), std::max({v.at.z, v.half.z, v.b.z}));
                v.body = w.body; v.vel = w.vel; v.spin = w.spin;
                out.push_back(v);
            }
            continue;
        }
        default: continue;
        }
        out.push_back(std::move(w));
    }
}

void Physics::pushAt(Entity* e, V3 at, V3 impulse) {
    const auto it = p->bodies.find(e);
    if (it == p->bodies.end() || !it->second.actor || !fine(at) || !fine(impulse)) return;
    if (it->second.walker) {                                        // only to the side: it stands on its feet
        V3& d = it->second.drift;
        d = d + V3(impulse.x, 0, impulse.z) * (1 / std::max(e->mass > 1 ? e->mass : 75.0f, 20.0f));
        if (const float l = d.len(); l > 3) d = d * (3 / l);
        return;
    }
    auto* d = it->second.actor->is<PxRigidDynamic>();
    if (!d || (d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC)) return;
    PxRigidBodyExt::addForceAtPos(*d, vec(impulse), vec(at), PxForceMode::eIMPULSE);
}

Physics::Stats Physics::stats() const {
    Stats s;
    if (!p->scene) return s;
    s.bodies = (int)p->bodies.size();
    s.joints = (int)p->ropes.size();
    for (auto& b : p->bodies) if (b.second.actor) if (auto* d = b.second.actor->is<PxRigidDynamic>()) s.awake += !(d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC) && !d->isSleeping();
    for (auto& f : p->figures) { s.figures++; s.bodies += f.second->count(); s.joints += f.second->count() - 1; if (f.second->awake()) s.awake += f.second->count(); }
    s.ms = p->ms;
    return s;
}

void Physics::step(const std::vector<Entity*>& all, float gravity, float dt) {
    if (changes) changes();
    std::vector<Entity*> live;
    for (Entity* e : all) {
        e->contacts.clear();
        std::swap(e->triggerPrev, e->triggerNow);
        e->triggerNow.clear();
        if (!e->dead && (e->body != 0 || e->trigger) && e->collider != 3 && !p->figures.count(e)) live.push_back(e);
        else if (p->bodies.count(e)) { p->forget(e); p->drop(p->bodies[e]); p->bodies.erase(e); }
    }
    if ((live.empty() && p->figures.empty()) || dt == 0 || !p->open(gravity)) return;
    const auto t0 = std::chrono::steady_clock::now();
    if (p->scene->getGravity().y != -gravity) { p->scene->setGravity(PxVec3(0, -gravity, 0)); for (auto& b : p->bodies) if (b.second.actor && !b.second.walker) if (auto* d = b.second.actor->is<PxRigidDynamic>(); d && !(d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC)) d->wakeUp(); }

    // ---- what the scripts changed
    for (Entity* e : live) {
        const bool upright = e->body == 1 && (e->upright < 0 ? e->collider == 2 : e->upright > 0);
        const bool wants = upright || e->hasScripts;
        const std::string key = p->keyOf(*e, upright, wants);
        auto it = p->bodies.find(e);
        Impl::Body* b = it == p->bodies.end() ? nullptr : &it->second;
        bool fresh = false;
        if (!b || b->key != key || (!b->actor && !b->walker)) { b = p->make(*e, key, upright, wants); fresh = true; if (!b) continue; }
        const bool moved = fresh || e->pos.x != b->pos.x || e->pos.y != b->pos.y || e->pos.z != b->pos.z || e->rot.x != b->rot.x || e->rot.y != b->rot.y || e->rot.z != b->rot.z;
        const bool pushed = fresh || e->vel.x != b->vel.x || e->vel.y != b->vel.y || e->vel.z != b->vel.z, spun = e->spin.x != b->spin.x || e->spin.y != b->spin.y || e->spin.z != b->spin.z;
        if (!fine(e->pos) || !fine(e->rot)) { e->pos = b->pos; e->rot = b->rot; }
        if (!fine(e->vel)) e->vel = V3();
        if (!fine(e->spin)) e->spin = V3();
        if (b->walker) { if (moved && !fresh) { const PxVec3 at = vec(e->pos) + b->offset; b->walker->setPosition(PxExtendedVec3(at.x, at.y, at.z)); } continue; }
        auto* d = b->actor->is<PxRigidDynamic>();
        const bool kin = d && (d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC);
        if (!d) { if ((moved && !fresh) || e->parent) { const PxTransform t = Impl::poseOf(*e); if (!(b->actor->getGlobalPose() == t)) { b->actor->setGlobalPose(t); p->built++; } } }
        else if (kin) { if (moved && !fresh && (vec(e->pos) - vec(b->pos)).magnitude() > 4) d->setGlobalPose(Impl::poseOf(*e)); }              // far: a jump, near: it moves there and pushes what it meets
        else {
            if (moved && !fresh) d->setGlobalPose(Impl::poseOf(*e));
            if (pushed) d->setLinearVelocity(vec(e->vel));
            if ((spun || fresh) && !upright) d->setAngularVelocity(vec(e->spin) * 0.0174533f);
            d->setLinearDamping(std::max(0.0f, e->damping));
            d->setAngularDamping(std::max(0.0f, e->spinDamping));
        }
    }
    if (dt < 0) {                                        // the editor: everything has its place, nothing moves
        for (Entity* e : live) if (auto it = p->bodies.find(e); it != p->bodies.end()) { it->second.pos = e->pos; it->second.rot = e->rot; it->second.vel = e->vel; it->second.spin = e->spin; }
        p->scene->flushQueryUpdates();
        return;
    }
    std::vector<std::pair<const Entity*, std::pair<const Pair, V3>>> before;
    for (auto& [q, f] : p->figures) {
        auto* e = const_cast<Entity*>(q);
        if (fine(e->pos)) { if (const V3 by = e->pos - f->placed; by.dot(by) > 0) f->move(by); } else e->pos = f->placed;
        if (fine(e->vel)) { if (const V3 by = e->vel - f->told; by.dot(by) > 0) f->addSpeed(by); } else e->vel = f->told;
        if (fine(e->impulse) && e->impulse.dot(e->impulse) > 0) f->push(e->impulse, e->impulseAt && fine(e->impulsePos) ? &e->impulsePos : nullptr);
        // what it touches is told again and again while it moves, and not once more when it falls asleep
        if (f->awake()) for (auto t = p->touching.begin(); t != p->touching.end();) if (t->first.a == q || t->first.b == q) { before.push_back({q, *t}); t = p->touching.erase(t); } else ++t;
    }
    for (Impl::Rope& r : p->ropes) if (!r.j) p->connect(r);

    // ---- steps of at most 1/60 s
    const int steps = std::clamp((int)std::ceil(dt * 60 - 0.05f), 1, 6);
    const float h = dt / (float)steps;
    for (int i = 0; i < steps; i++) {
        for (Entity* e : live) {
            auto it = p->bodies.find(e);
            if (it == p->bodies.end()) continue;
            Impl::Body& b = it->second;
            auto* d = b.actor && !b.walker ? b.actor->is<PxRigidDynamic>() : nullptr;
            if (!d) continue;
            if (d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC) {
                if (e->body == 3) { e->pos += e->vel * h; e->rot += e->spin * h; }
                const PxTransform t = Impl::poseOf(*e);
                if (!(d->getGlobalPose() == t)) d->setKinematicTarget(t);
                continue;
            }
            if (e->grav != 1) d->addForce(PxVec3(0, -gravity * (e->grav - 1), 0), PxForceMode::eACCELERATION);
            if (i == 0) {
                if (e->impulse.dot(e->impulse) > 0) { if (e->impulseAt) PxRigidBodyExt::addForceAtPos(*d, vec(e->impulse), vec(e->impulsePos), PxForceMode::eIMPULSE); else d->addForce(vec(e->impulse), PxForceMode::eIMPULSE); }
                if (e->twist.dot(e->twist) > 0) d->addTorque(vec(e->twist), PxForceMode::eIMPULSE);
            }
            if (e->force.dot(e->force) > 0) d->addForce(vec(e->force), PxForceMode::eFORCE);
            // a figure that stands loses its speed over the ground quickly: it stops when nobody pushes it
            if (b.upright && e->onGround) { PxVec3 v = d->getLinearVelocity(); const float k = std::max(0.0f, 1 - e->friction * 8 * h); d->setLinearVelocity(PxVec3(v.x * k, v.y, v.z * k), false); }
        }
        for (auto& [e, f] : p->figures) {
            if (e->force.dot(e->force) > 0 && fine(e->force)) f->force(e->force);
            if (!f->awake()) continue;
            if (e->grav != 1 && std::isfinite(e->grav)) f->pull(-gravity * (std::clamp(e->grav, -100.0f, 100.0f) - 1));
            if (water) f->swim(water, gravity, std::clamp(e->floats, 0.0f, 4.0f));
        }
        p->driveCars(h, gravity);
        p->scene->simulate(h);
        p->scene->fetchResults(true);
        // characters go after the world has moved
        for (Entity* e : live) {
            auto it = p->bodies.find(e);
            if (it == p->bodies.end() || !it->second.walker) continue;
            Impl::Body& b = it->second;
            if (e->onGround && e->vel.y <= 0) e->vel.y = -2; else e->vel.y -= gravity * e->grav * h;
            for (auto t = p->touching.begin(); t != p->touching.end();) t = t->first.a == e || t->first.b == e ? p->touching.erase(t) : std::next(t);
            V3 go = e->vel + b.drift;
            // a liquid makes it hard to walk and never turns the way round
            if (const float l = std::sqrt(e->vel.x * e->vel.x + e->vel.z * e->vel.z); l > 0.1f) {
                const V3 ahead(e->vel.x / l, 0, e->vel.z / l);
                if (const float along = b.drift.dot(ahead); along < -0.65f * l) go = go - ahead * (along + 0.65f * l);
            }
            b.drift = b.drift * std::exp(-7 * h);
            const PxControllerCollisionFlags f = b.walker->move(vec(go * h), 0.0001f, h, PxControllerFilters());
            e->onGround = f & PxControllerCollisionFlag::eCOLLISION_DOWN;
            // who walks against something hangs on its edge by a hair, and PhysX then does not say that there is ground: a look below the feet does
            if (!e->onGround && e->vel.y <= 0 && e->vel.y > -1.5f) {
                const PxExtendedVec3 foot = b.walker->getFootPosition();
                const float r = std::max(0.02f, 0.5f * static_cast<PxCapsuleController*>(b.walker)->getRadius());
                RayHit under;
                if (ray(V3((float)foot.x, (float)foot.y + r + 0.02f, (float)foot.z), V3(0, -1, 0), 0.06f, r, e, under, false) && under.normal.y > 0.64f) e->onGround = true;
            }
            if (e->onGround && e->vel.y < 0) e->vel.y = 0;
            if ((f & PxControllerCollisionFlag::eCOLLISION_UP) && e->vel.y > 0) e->vel.y = 0;
            const PxExtendedVec3 at = b.walker->getPosition();
            e->pos = V3((float)at.x - b.offset.x, (float)at.y - b.offset.y, (float)at.z - b.offset.z);
        }
    }
    for (auto& [q, t] : before) if (!p->figures.at(q)->awake()) p->touching.insert(t);
    p->ropes.erase(std::remove_if(p->ropes.begin(), p->ropes.end(), [&](Impl::Rope& r) { if (r.s.a) return false; p->dropJoint(r); return true; }), p->ropes.end());

    // ---- back to the engine
    for (Entity* e : live) {
        e->force = e->impulse = e->twist = V3();
        e->impulseAt = false;
        auto it = p->bodies.find(e);
        if (it == p->bodies.end()) continue;
        Impl::Body& b = it->second;
        if (e->body == 1) e->onGround = false;
        if (auto* d = b.actor && !b.walker ? b.actor->is<PxRigidDynamic>() : nullptr; d && !(d->getRigidBodyFlags() & PxRigidBodyFlag::eKINEMATIC)) {
            const PxTransform t = d->getGlobalPose();
            e->pos = vec(t.p);
            if (!b.upright) e->rot = angles(t.q);
            e->vel = vec(d->getLinearVelocity());
            e->spin = vec(d->getAngularVelocity()) * 57.2957795f;
        }
        b.pos = e->pos; b.rot = e->rot; b.vel = e->vel; b.spin = e->spin;
    }
    for (auto& [q, f] : p->figures) {
        auto* e = const_cast<Entity*>(q);
        e->force = e->impulse = e->twist = V3();
        e->impulseAt = e->onGround = false;
        if (V3 at = f->place(); fine(at)) { at.y -= e->lmin.y * e->scale.y; e->pos = f->placed = at; }
        if (const V3 v = f->speed(); fine(v)) e->vel = f->told = v;
    }
    for (auto& [q, n] : p->touching) {
        auto *a = const_cast<Entity*>(q.a), *b = const_cast<Entity*>(q.b);
        a->contacts.push_back(b);
        b->contacts.push_back(a);
        if (n.y > 0.5f && (a->body == 1 || p->figures.count(a))) a->onGround = true;
        if (n.y < -0.5f && (b->body == 1 || p->figures.count(b))) b->onGround = true;
    }
    for (const Pair& q : p->triggers) {
        auto *a = const_cast<Entity*>(q.a), *b = const_cast<Entity*>(q.b);
        a->triggerNow.push_back(b);
        b->triggerNow.push_back(a);
    }
    // the order of addresses differs from run to run: events come in the order of the objects
    auto sort = [](std::vector<Entity*>& v) { std::sort(v.begin(), v.end(), [](const Entity* a, const Entity* b) { return a->order < b->order; }); };
    for (Entity* e : live) { sort(e->contacts); sort(e->triggerNow); }
    for (auto& f : p->figures) { auto* e = const_cast<Entity*>(f.first); sort(e->contacts); sort(e->triggerNow); }
    p->placeWheels();
    p->ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

}  // namespace vxe
