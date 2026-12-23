#include "ragdoll.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numeric>

#include "../engine/engine.h"

#include <PxPhysicsAPI.h>

namespace vxe {

using namespace physx;

namespace {

PxVec3 vec(V3 v) { return {v.x, v.y, v.z}; }
V3 vec(const PxVec3& v) { return {v.x, v.y, v.z}; }
PxQuat quat(const Quat& q) { return PxQuat(q.x, q.y, q.z, q.w); }
Quat quat(const PxQuat& q) { return Quat(q.x, q.y, q.z, q.w); }

/** The turning and the place of a matrix, without its scale. */
PxTransform rigid(const M4& m) {
    PxVec3 x(m.m[0], m.m[1], m.m[2]), y(m.m[4], m.m[5], m.m[6]);
    if (x.normalize() < 1e-12f) x = PxVec3(1, 0, 0);
    y -= x * x.dot(y);
    if (y.normalize() < 1e-12f) { y = std::fabs(x.y) < 0.9f ? PxVec3(0, 1, 0) : PxVec3(0, 0, 1); y -= x * x.dot(y); y.normalize(); }
    return PxTransform(PxVec3(m.m[12], m.m[13], m.m[14]), PxQuat(PxMat33(x, y, x.cross(y))).getNormalized());
}
M4 matrix(const PxTransform& t) { return trs(vec(t.p), quat(t.q), V3(1, 1, 1)); }

/** Matrices of all nodes from their own ones, whatever the order of the nodes. */
std::vector<M4> chain(const ModelAsset& m, const std::vector<V3>& T, const std::vector<Quat>& R, const std::vector<V3>& S, V3 scale) {
    const size_t n = m.nodes.size();
    std::vector<M4> w(n);
    std::vector<char> done(n, 0);
    const M4 top = M4::scale(scale);
    std::function<const M4&(size_t, int)> go = [&](size_t i, int depth) -> const M4& {
        if (done[i]) return w[i];
        const int p = m.nodes[i].parent;
        const M4 local = trs(T[i], R[i], S[i]);
        w[i] = (p >= 0 && p < (int)n && depth < 128 ? go((size_t)p, depth + 1) : top) * local;
        done[i] = 1;
        return w[i];
    };
    for (size_t i = 0; i < n; i++) go(i, 0);
    return w;
}

struct Bend { float twist, y, z; };
/** Splits a turn into one around X and the rest. */
Bend bend(PxQuat q) {
    if (q.w < 0) q = -q;
    const float l = std::sqrt(q.x * q.x + q.w * q.w);
    const PxQuat t = l > 1e-6f ? PxQuat(q.x / l, 0, 0, q.w / l) : PxQuat(PxIdentity), s = q * t.getConjugate();
    return {2 * std::atan2(t.x, t.w), 2 * std::atan2(s.y, s.w), 2 * std::atan2(s.z, s.w)};
}

float extent(const std::vector<V3>& p) {
    if (p.empty()) return 0;
    V3 lo = p[0], hi = p[0];
    for (V3 v : p) { lo = V3(std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)); hi = V3(std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)); }
    return std::max(hi.x - lo.x, std::max(hi.y - lo.y, hi.z - lo.z));
}
float part(std::vector<float>& v, float k) {                     // the value that k of all are smaller than
    const size_t i = std::min(v.size() - 1, (size_t)(k * (float)v.size()));
    std::nth_element(v.begin(), v.begin() + (long)i, v.end());
    return v[i];
}

}  // namespace

RagdollPlan RagdollPlan::make(const ModelAsset& m, const std::vector<MeshData>& meshes, V3 scale) {
    RagdollPlan out;
    const size_t n = m.nodes.size();
    if (!n) return out;
    std::vector<V3> T(n), S(n);
    std::vector<Quat> R(n);
    auto still = [&] { for (size_t i = 0; i < n; i++) { T[i] = m.nodes[i].t; R[i] = m.nodes[i].r; S[i] = m.nodes[i].s; } };
    still();
    const std::vector<M4> rest = chain(m, T, R, S, scale);

    // ---- every point of the mesh goes to the bone that holds it most
    std::vector<std::vector<V3>> points(n);
    for (size_t i = 0; i < n; i++) {
        const ModelNode& node = m.nodes[i];
        if (node.group < 0 || node.group >= (int)m.groups.size()) continue;
        const ModelSkin* skin = node.skin >= 0 && node.skin < (int)m.skins.size() ? &m.skins[(size_t)node.skin] : nullptr;
        for (const ModelPrim& prim : m.groups[(size_t)node.group]) {
            if (prim.mesh < 0 || prim.mesh >= (int)meshes.size()) continue;
            const MeshData& d = meshes[(size_t)prim.mesh];
            const size_t count = d.verts.size() / 8, step = std::max<size_t>(1, count / 20000);
            for (size_t v = 0; v < count; v += step) {
                const V3 p(d.verts[v * 8], d.verts[v * 8 + 1], d.verts[v * 8 + 2]);
                size_t to = i;
                V3 at = rest[i].point(p);
                if (skin && d.skin.size() >= (v + 1) * 8) {
                    int best = 0;
                    for (int k = 1; k < 4; k++) if (d.skin[v * 8 + 4 + (size_t)k] > d.skin[v * 8 + 4 + (size_t)best]) best = k;
                    const int j = (int)d.skin[v * 8 + (size_t)best];
                    if (j < 0 || j >= (int)skin->joints.size() || skin->joints[(size_t)j] < 0 || skin->joints[(size_t)j] >= (int)n) continue;
                    to = (size_t)skin->joints[(size_t)j];
                    at = rest[to].point(skin->invBind[(size_t)j].point(p));
                }
                if (std::isfinite(at.x + at.y + at.z)) points[to].push_back(at);
            }
        }
    }
    std::vector<int> depth(n, 0), order(n);
    for (size_t i = 0; i < n; i++) for (int p = m.nodes[i].parent; p >= 0 && p < (int)n && depth[i] < 200; p = m.nodes[(size_t)p].parent) depth[i]++;
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return depth[(size_t)a] < depth[(size_t)b]; });
    auto above = [&](int i) { int p = m.nodes[(size_t)i].parent; for (int k = 0; p >= 0 && p < (int)n && k < 200; k++, p = m.nodes[(size_t)p].parent) if (!points[(size_t)p].empty()) return p; return -1; };

    // ---- small ones (fingers, ears, toes) belong to what they hang on
    std::vector<V3> all;
    for (auto& p : points) all.insert(all.end(), p.begin(), p.end());
    const float tall = extent(all);
    if (all.size() < 4 || !(tall > 1e-4f) || tall > 1e4f) return out;
    auto join = [&](int i, int to) { auto &a = points[(size_t)to], &b = points[(size_t)i]; a.insert(a.end(), b.begin(), b.end()); b.clear(); };
    for (size_t k = n; k-- > 0;) { const int i = order[k], p = above(i); if (p >= 0 && !points[(size_t)i].empty() && (points[(size_t)i].size() < 4 || extent(points[(size_t)i]) < tall * 0.075f)) join(i, p); }
    for (;;) {
        int small = -1, many = 0;
        float least = 1e30f;
        for (size_t i = 0; i < n; i++) if (!points[i].empty()) { many++; if (const float e = extent(points[i]); above((int)i) >= 0 && e < least) { least = e; small = (int)i; } }
        if (many <= 20 || small < 0) break;
        join(small, above(small));
    }

    // ---- a capsule around the points of each
    std::vector<int> partOf(n, -1);
    for (int i : order) {
        auto& pts = points[(size_t)i];
        if (pts.size() < 4 || out.parts.size() >= 24) continue;
        V3 mid;
        for (V3 v : pts) mid += v * (1.0f / (float)pts.size());
        PxMat33 c(PxZero);
        for (V3 v : pts) { const PxVec3 d = vec(v - mid) / tall; c.column0 += d * d.x; c.column1 += d * d.y; c.column2 += d * d.z; }
        PxQuat turn;
        const PxVec3 spread = PxDiagonalize(c, turn);
        const PxVec3 unit = spread.x >= spread.y && spread.x >= spread.z ? PxVec3(1, 0, 0) : spread.y >= spread.z ? PxVec3(0, 1, 0) : PxVec3(0, 0, 1);
        const V3 along = vec(turn.rotate(unit)).norm();
        if (along.len() < 0.5f) continue;
        std::vector<float> t, r;
        for (V3 v : pts) t.push_back((v - mid).dot(along));
        const float lo = part(t, 0.03f), hi = part(t, 0.97f);
        for (V3 v : pts) { const V3 d = v - mid; r.push_back((d - along * d.dot(along)).len()); }
        const float radius = std::clamp(part(r, 0.7f) * 0.95f, tall * 0.012f, tall * 0.3f), half = std::max(0.0f, (hi - lo) / 2 - radius);
        const V3 at = mid + along * ((lo + hi) / 2);
        const PxTransform own = rigid(rest[(size_t)i]);
        Part p;
        p.node = i;
        p.a = vec(own.transformInv(vec(at - along * half)));
        p.b = vec(own.transformInv(vec(at + along * half)));
        p.radius = radius;
        p.volume = radius * radius * (2 * half + 1.333f * radius);
        partOf[(size_t)i] = (int)out.parts.size();
        out.parts.push_back(p);
    }
    if (out.parts.empty()) return out;
    // the root: the largest one that hangs on nothing; it comes first, and what else hangs on nothing hangs on it
    auto upper = [&](int node) { for (int p = m.nodes[(size_t)node].parent, k = 0; p >= 0 && p < (int)n && k < 200; k++, p = m.nodes[(size_t)p].parent) if (partOf[(size_t)p] >= 0) return p; return -1; };
    size_t root = 0;
    float most = -1;
    for (size_t i = 0; i < out.parts.size(); i++) if (upper(out.parts[i].node) < 0 && out.parts[i].volume > most) { most = out.parts[i].volume; root = i; }
    std::rotate(out.parts.begin(), out.parts.begin() + (long)root, out.parts.begin() + (long)root + 1);
    for (size_t i = 0; i < out.parts.size(); i++) partOf[(size_t)out.parts[i].node] = (int)i;
    for (size_t i = 1; i < out.parts.size(); i++) { const int u = upper(out.parts[i].node); out.parts[i].parent = u >= 0 ? partOf[(size_t)u] : 0; }

    out.partOf = partOf;
    for (int i : order) if (const int u = m.nodes[(size_t)i].parent; out.partOf[(size_t)i] < 0 && u >= 0 && u < (int)n) out.partOf[(size_t)i] = out.partOf[(size_t)u];

    // ---- joints: X runs along the bone; how far they bend is what the animations show, and a little more
    std::vector<std::vector<PxQuat>> seen(out.parts.size());
    std::vector<PxQuat> frame(out.parts.size(), PxQuat(PxIdentity));
    for (size_t i = 1; i < out.parts.size(); i++) {
        Part& p = out.parts[i];
        const PxTransform own = rigid(rest[(size_t)p.node]), up = rigid(rest[(size_t)out.parts[(size_t)p.parent].node]);
        PxVec3 x = own.transform(vec((p.a + p.b) * 0.5f)) - own.p;
        if (x.normalize() < 1e-6f) x = PxVec3(0, 1, 0);
        frame[i] = PxShortestRotation(PxVec3(1, 0, 0), x);
        p.atChild = V3();
        p.atParent = vec(up.transformInv(own.p));
        p.inChild = quat(own.q.getConjugate() * frame[i]);
        p.inParent = quat(up.q.getConjugate() * frame[i]);
        seen[i].push_back(PxQuat(PxIdentity));
    }
    for (size_t c = 0; c < m.clips.size() && c < 24; c++) for (int k = 0; k < 12; k++) {
        still();
        assets::sampleClip(m.clips[c], m.clips[c].duration * (float)k / 12, T, R, S);
        const std::vector<M4> w = chain(m, T, R, S, scale);
        for (size_t i = 1; i < out.parts.size(); i++) {
            const Part& p = out.parts[i];
            const PxQuat a = rigid(w[(size_t)out.parts[(size_t)p.parent].node]).q * quat(p.inParent), b = rigid(w[(size_t)p.node]).q * quat(p.inChild);
            const PxQuat d = a.getConjugate() * b;
            if (d.isSane()) seen[i].push_back(d);
        }
    }
    for (size_t i = 1; i < out.parts.size(); i++) {
        Part& p = out.parts[i];
        PxQuat sum(0, 0, 0, 0);
        for (size_t k = seen[i].size() > 1 ? 1 : 0; k < seen[i].size(); k++) sum += seen[i][k].dot(seen[i].back()) < 0 ? -seen[i][k] : seen[i][k];
        const PxQuat mid = sum.magnitude() > 1e-4f ? sum.getNormalized() : PxQuat(PxIdentity);
        float t = 0, y = 0, z = 0;
        for (size_t k = seen[i].size() > 1 ? 1 : 0; k < seen[i].size(); k++) { const Bend b = bend(mid.getConjugate() * seen[i][k]); t = std::max(t, std::fabs(b.twist)); y = std::max(y, std::fabs(b.y)); z = std::max(z, std::fabs(b.z)); }
        const bool moves = std::max(t, std::max(y, z)) > 0.2f;       // the animations use this joint: they know it
        const float more = moves ? 0.25f : 0.45f, floor = moves ? 0.28f : 0.6f;
        p.inParent = quat(quat(p.inParent) * mid);
        p.twist = std::clamp(t + more * 0.5f, floor * 0.6f, 1.2f);
        p.swingY = std::clamp(y + more, floor, 1.9f);
        p.swingZ = std::clamp(z + more, floor, 1.9f);
    }
    return out;
}

Ragdoll::Ragdoll(PxPhysics& P, PxScene& scene, std::shared_ptr<const RagdollPlan> pl, Entity* owner, const std::vector<M4>& world, float s, uint32_t number) : plan(std::move(pl)), strength(std::clamp(s, 0.0f, 1.0f)) {
    material = P.createMaterial(0.8f, 0.7f, std::clamp(owner->bounce, 0.0f, 0.5f));
    if (!material) return;
    float volume = 0;
    for (auto& p : plan->parts) { if ((size_t)p.node >= world.size() || !rigid(world[(size_t)p.node]).isSane()) return; volume += p.volume; }
    const float total = std::clamp(owner->mass, 0.05f, 1e6f);
    std::vector<PxShape*> shapes;
    std::vector<uint32_t> apart(plan->parts.size(), 0);
    for (size_t i = 0; i < plan->parts.size(); i++) {
        const auto& p = plan->parts[i];
        const PxTransform at = rigid(world[(size_t)p.node]);
        PxRigidDynamic* d = P.createRigidDynamic(at);
        if (!d) break;
        const PxVec3 a = vec(p.a), b = vec(p.b);
        PxVec3 x = b - a;
        const float len = x.normalize();
        PxShape* sh = PxRigidActorExt::createExclusiveShape(*d, PxCapsuleGeometry(p.radius, std::max(0.0005f, len / 2)), *material);
        if (!sh) { d->release(); break; }
        sh->setLocalPose(PxTransform((a + b) * 0.5f, len > 1e-6f ? PxShortestRotation(PxVec3(1, 0, 0), x) : PxQuat(PxIdentity)));
        sh->setContactOffset(std::clamp(p.radius * 0.25f, 0.004f, 0.04f));
        d->userData = owner;
        // light hands on a heavy body shake: no part is lighter than a part of an even share
        const float share = std::max(p.volume / std::max(1e-9f, volume), 0.35f / (float)plan->parts.size());
        PxRigidBodyExt::setMassAndUpdateInertia(*d, total * share);
        PxVec3 in = d->getMassSpaceInertiaTensor();
        const float big = std::max(in.x, std::max(in.y, in.z));
        d->setMassSpaceInertiaTensor(PxVec3(std::max(in.x, big * 0.4f), std::max(in.y, big * 0.4f), std::max(in.z, big * 0.4f)) * 1.5f);
        d->setMaxAngularVelocity(25);
        d->setMaxDepenetrationVelocity(3);
        d->setSolverIterationCounts(16, 4);
        d->setLinearDamping(0.05f);
        d->setAngularDamping(0.5f);
        d->setSleepThreshold(0.02f);
        d->setLinearVelocity(vec(owner->vel));
        bodies.push_back(d);
        shapes.push_back(sh);
        rest.push_back(inverse(matrix(at)) * world[(size_t)p.node]);
    }
    if (bodies.size() != plan->parts.size()) { for (auto* d : bodies) d->release(); bodies.clear(); return; }
    // what overlaps now (thighs, an arm along the body) never pushes itself apart
    for (size_t i = 0; i < bodies.size(); i++) for (size_t j = i + 1; j < bodies.size(); j++) {
        const PxCapsuleGeometry &a = static_cast<const PxCapsuleGeometry&>(shapes[i]->getGeometry()), &b = static_cast<const PxCapsuleGeometry&>(shapes[j]->getGeometry());
        const PxCapsuleGeometry fat(a.radius * 1.1f, a.halfHeight);
        if (PxGeometryQuery::overlap(fat, bodies[i]->getGlobalPose() * shapes[i]->getLocalPose(), b, bodies[j]->getGlobalPose() * shapes[j]->getLocalPose())) { apart[i] |= 1u << j; apart[j] |= 1u << i; }
    }
    for (size_t i = 0; i < bodies.size(); i++) { shapes[i]->setSimulationFilterData(PxFilterData(1u | 4u, number, 1u << i, apart[i])); scene.addActor(*bodies[i]); }
    for (size_t i = 1; i < bodies.size(); i++) {
        const auto& p = plan->parts[i];
        PxRigidDynamic *up = bodies[(size_t)p.parent], *me = bodies[i];
        // the place of the joint in the pose of this moment, so that nothing is torn even when an animation moves bones apart
        const PxTransform lb(vec(p.atChild), quat(p.inChild)), la(up->getGlobalPose().transformInv(me->getGlobalPose().transform(lb.p)), quat(p.inParent));
        PxD6Joint* j = PxD6JointCreate(P, up, la, me, lb);
        joints.push_back(j);
        if (!j) continue;
        const Bend now = bend((up->getGlobalPose().q * la.q).getConjugate() * (me->getGlobalPose().q * lb.q));
        const float t = std::min(3.0f, std::max(p.twist, std::fabs(now.twist) + 0.05f)), y = std::min(3.0f, std::max(p.swingY, std::fabs(now.y) + 0.05f)), z = std::min(3.0f, std::max(p.swingZ, std::fabs(now.z) + 0.05f));
        j->setMotion(PxD6Axis::eTWIST, PxD6Motion::eLIMITED);
        j->setMotion(PxD6Axis::eSWING1, PxD6Motion::eLIMITED);
        j->setMotion(PxD6Axis::eSWING2, PxD6Motion::eLIMITED);
        j->setTwistLimit(PxJointAngularLimitPair(-t, t));
        j->setSwingLimit(PxJointLimitCone(y, z));
        const float k = strength * strength * 900;
        j->setDrive(PxD6Drive::eSLERP, PxD6JointDrive(k, 2.5f + 1.4f * std::sqrt(k), PX_MAX_F32, true));
    }
    start = owner->pos - vec(bodies[0]->getGlobalPose().p);
    aim(world);
}

Ragdoll::~Ragdoll() {
    for (auto* j : joints) if (j) j->release();
    for (auto* d : bodies) d->release();
    if (material) material->release();
}

bool Ragdoll::awake() const { return std::any_of(bodies.begin(), bodies.end(), [](PxRigidDynamic* d) { return !d->isSleeping(); }); }
PxRigidActor* Ragdoll::root() const { return bodies.empty() ? nullptr : bodies[0]; }

void Ragdoll::pose(std::vector<M4>& world, std::vector<char>& known) const {
    for (size_t i = 0; i < bodies.size(); i++) {
        const size_t n = (size_t)plan->parts[i].node;
        if (n >= world.size()) continue;
        world[n] = matrix(bodies[i]->getGlobalPose()) * rest[i];
        known[n] = 1;
    }
}

void Ragdoll::aim(const std::vector<M4>& world) {
    if (strength <= 0) return;
    for (size_t i = 1; i < bodies.size(); i++) {
        const auto& p = plan->parts[i];
        PxD6Joint* j = joints[i - 1];
        if (!j || (size_t)p.node >= world.size()) continue;
        const PxQuat a = rigid(world[(size_t)plan->parts[(size_t)p.parent].node]).q * quat(p.inParent), b = rigid(world[(size_t)p.node]).q * quat(p.inChild), d = (a.getConjugate() * b).getNormalized();
        if (d.isSane() && !(j->getDrivePosition().q == d)) j->setDrivePosition(PxTransform(d), !bodies[i]->isSleeping());
    }
}

void Ragdoll::move(V3 by) { for (auto* d : bodies) { PxTransform t = d->getGlobalPose(); t.p += vec(by); d->setGlobalPose(t); } }
void Ragdoll::addSpeed(V3 v) { for (auto* d : bodies) d->setLinearVelocity(d->getLinearVelocity() + vec(v)); }
void Ragdoll::push(V3 impulse, const V3* at) {
    if (at) {
        PxRigidDynamic* best = nullptr;
        float least = 1e30f;
        for (int i = 0; i < count(); i++) if (const float l = (middle(i) - *at).len(); l < least) { least = l; best = bodies[(size_t)i]; }
        if (best) PxRigidBodyExt::addForceAtPos(*best, vec(impulse), vec(*at), PxForceMode::eIMPULSE);
        return;
    }
    float total = 0;
    for (auto* d : bodies) total += d->getMass();
    for (auto* d : bodies) d->addForce(vec(impulse) * (1 / total), PxForceMode::eVELOCITY_CHANGE);
}
void Ragdoll::pushPart(int node, V3 impulse) {
    const int i = node >= 0 && node < (int)plan->partOf.size() ? std::max(0, plan->partOf[(size_t)node]) : 0;
    if (i < count()) bodies[(size_t)i]->addForce(vec(impulse), PxForceMode::eIMPULSE);
}
void Ragdoll::force(V3 f) {
    float total = 0;
    for (auto* d : bodies) total += d->getMass();
    for (auto* d : bodies) d->addForce(vec(f) * (1 / total), PxForceMode::eACCELERATION);
}
void Ragdoll::explode(V3 center, float radius, float speed) {
    for (int i = 0; i < count(); i++) {
        V3 way = middle(i) - center;
        const float l = way.len(), k = std::max(0.0f, 1 - l / radius);
        if (k <= 0) continue;
        way = l > 1e-3f ? way * (1 / l) : V3(0, 1, 0);
        way.y += 0.35f;
        bodies[(size_t)i]->addForce(vec(way * (speed * k)), PxForceMode::eVELOCITY_CHANGE);
    }
}
void Ragdoll::pull(float a) { for (auto* d : bodies) d->addForce(PxVec3(0, a, 0), PxForceMode::eACCELERATION, false); }
void Ragdoll::lift(int i, float level, float gravity, float floats) {
    const float r = plan->parts[(size_t)i].radius, under = std::clamp((level - middle(i).y + r) / (2 * r), 0.0f, 1.0f);
    if (under <= 0) return;
    auto* d = bodies[(size_t)i];
    d->addForce(PxVec3(0, gravity * 1.25f * floats * under, 0) - d->getLinearVelocity() * (2.5f * under), PxForceMode::eACCELERATION, false);
    d->addTorque(-d->getAngularVelocity() * (1.5f * under), PxForceMode::eACCELERATION, false);
}

V3 Ragdoll::middle(int i) const { const auto& p = plan->parts[(size_t)i]; return vec(bodies[(size_t)i]->getGlobalPose().transform(vec((p.a + p.b) * 0.5f))); }
V3 Ragdoll::speed() const {
    PxVec3 v(0);
    float total = 0;
    for (auto* d : bodies) { v += d->getLinearVelocity() * d->getMass(); total += d->getMass(); }
    return vec(v / std::max(1e-6f, total));
}
V3 Ragdoll::place() const {
    float low = 1e30f;
    for (size_t i = 0; i < bodies.size(); i++) { const auto& p = plan->parts[i]; const PxTransform t = bodies[i]->getGlobalPose(); low = std::min(low, std::min(t.transform(vec(p.a)).y, t.transform(vec(p.b)).y) - p.radius); }
    const PxVec3 c = bodies[0]->getGlobalPose().p;
    return V3(c.x + start.x, low, c.z + start.z);
}

}  // namespace vxe
