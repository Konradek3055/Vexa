#include "flat.h"

#include "../engine/navigation.h"

#include <box2d/box2d.h>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace vxe {

using vx::KwArgs, vx::ObjInst, vx::ObjList, vx::Value, vx::VM;

namespace {

constexpr float UNIT = 50;                  // units of the screen in a metre: Box2D is at its best with things of 0.1 … 10 m
constexpr size_t MOST = 5000;

Value kw(const KwArgs* k, const char* n) { if (k) for (auto& [s, v] : *k) if (s->s == n) return v; return Value::nil(); }
Value arg(int argc, Value* a, int i, const KwArgs* k, const char* n) { return i < argc ? a[i] : kw(k, n); }
/** Numbers that Box2D would stop the program for never reach it. */
float sane(double v) { return std::isfinite(v) ? (float)std::clamp(v, -1e6, 1e6) : 0.0f; }
float num(VM& vm, int argc, Value* a, int i, const KwArgs* k, const char* n, double def) { const Value v = arg(argc, a, i, k, n); return v.isNil() ? sane(def) : sane(vm.numArg(v, n)); }
bool yes(VM& vm, const KwArgs* k, const char* n) { const Value v = kw(k, n); return !v.isNil() && vm.truthy(v); }

}  // namespace

struct Flat::World {
    // ways seen from above: a cell of the game is half a metre there, so that the same distances fit
    Navigation ways;
    double cell = 16;
    struct Body {
        ObjInst* inst = nullptr;
        b2BodyId id{};
        b2ShapeId shape{};
        int kind = 1;                       // 0 static, 1 dynamic, 2 kinematic
        float x = 0, y = 0, angle = 0, vx = 0, vy = 0, spin = 0;      // as last written into the object: what differs was changed by the script
        bool sensor = false;
    };
    b2WorldId id{};
    bool made = false;
    std::unordered_map<ObjInst*, std::unique_ptr<Body>> bodies;
    std::vector<b2BodyId> grounds;
    vx::ObjClass* cls = nullptr;
    size_t joints = 0;
    float gx = 0, gy = 900;

    void need() {
        if (made) return;
        b2WorldDef d = b2DefaultWorldDef();
        d.gravity = {gx / UNIT, gy / UNIT};
        d.workerCount = 1;
        id = b2CreateWorld(&d);
        made = true;
    }
    void clear() { if (made) b2DestroyWorld(id); made = false; bodies.clear(); grounds.clear(); joints = 0; ways.clear(); }
    ~World() { clear(); }

    Body* of(VM& vm, Value v) {
        if (v.isObj() && v.o()->type == vx::OT::Inst) if (auto it = bodies.find((ObjInst*)v.o()); it != bodies.end()) return it->second.get();
        vm.error("Expected a Body2D that has not been destroyed");
    }
    static void put(VM& vm, ObjInst* in, const char* n, Value v) { in->fields[vm.str(n)] = v; }
    static float get(VM& vm, ObjInst* in, const char* n, float def) { auto it = in->fields.find(vm.str(n)); return it != in->fields.end() && it->second.isNum() ? sane(it->second.n()) : def; }
    /** Changes made by the script → Box2D. */
    void pull(VM& vm, Body& b) {
        const float x = get(vm, b.inst, "x", b.x), y = get(vm, b.inst, "y", b.y), an = get(vm, b.inst, "angle", b.angle);
        if (x != b.x || y != b.y || an != b.angle) { b2Body_SetTransform(b.id, {x / UNIT, y / UNIT}, b2MakeRot(std::remainder(an * 0.017453293f, 6.2831853f))); b2Body_SetAwake(b.id, true); b.x = x; b.y = y; b.angle = an; }
        const float vx = get(vm, b.inst, "vx", b.vx), vy = get(vm, b.inst, "vy", b.vy), s = get(vm, b.inst, "spin", b.spin);
        if (b.kind && (vx != b.vx || vy != b.vy)) { b2Body_SetLinearVelocity(b.id, {vx / UNIT, vy / UNIT}); b2Body_SetAwake(b.id, true); b.vx = vx; b.vy = vy; }
        if (b.kind && s != b.spin) { b2Body_SetAngularVelocity(b.id, s * 0.017453293f); b2Body_SetAwake(b.id, true); b.spin = s; }
    }
    void push(VM& vm, Body& b) {
        const b2Vec2 p = b2Body_GetPosition(b.id), v = b2Body_GetLinearVelocity(b.id);
        const float an = b2Rot_GetAngle(b2Body_GetRotation(b.id)) * 57.29578f, turn = std::remainder(an - b.angle, 360.0f);       // goes on over 180°
        auto set = [&](const char* n, float& was, float now) { if (now != was) { was = now; put(vm, b.inst, n, Value::num(now)); } };
        set("x", b.x, p.x * UNIT); set("y", b.y, p.y * UNIT);
        if (std::fabs(turn) > 1e-4f) set("angle", b.angle, b.angle + turn);
        set("vx", b.vx, v.x * UNIT); set("vy", b.vy, v.y * UNIT); set("spin", b.spin, b2Body_GetAngularVelocity(b.id) * 57.29578f);
    }
    void sync(VM& vm) { for (auto& [in, b] : bodies) pull(vm, *b); }
    Value valueOf(b2ShapeId s) {
        if (!b2Shape_IsValid(s)) return Value::nil();
        auto* b = (Body*)b2Body_GetUserData(b2Shape_GetBody(s));
        return b ? Value::obj(b->inst) : Value::nil();
    }
    /** What a body touches: the other shape and the direction from this body to it. */
    template <class F> void contacts(Body& b, F f) {
        std::vector<b2ContactData> c((size_t)std::max(0, b2Body_GetContactCapacity(b.id)));
        const int n = c.empty() ? 0 : b2Body_GetContactData(b.id, c.data(), (int)c.size());
        for (int i = 0; i < n; i++) {
            if (!c[(size_t)i].manifold.pointCount) continue;
            const bool first = B2_ID_EQUALS(b2Shape_GetBody(c[(size_t)i].shapeIdA), b.id);
            const b2Vec2 nr = c[(size_t)i].manifold.normal;
            f(first ? c[(size_t)i].shapeIdB : c[(size_t)i].shapeIdA, first ? nr : b2Vec2{-nr.x, -nr.y});
        }
    }
};

Flat::Flat() : w(std::make_unique<World>()) {}
Flat::~Flat() = default;
void Flat::clear() { w->clear(); }
int Flat::count() const { return (int)w->bodies.size(); }
void Flat::mark(VM& vm) { for (auto& b : w->bodies) vm.markObj(b.first); }

void Flat::bind(VM& vm) {
    World* W = w.get();
    auto def = [&](const char* n, vx::NativeFn f) { vm.defineNative(n, std::move(f)); };
    W->cls = vm.alloc<vx::ObjClass>(vm.str("Body2D"));
    vm.roots.push_back(Value::obj(W->cls));
    vm.setGlobal("Body2D", Value::obj(W->cls));
    auto method = [&](const char* n, vx::NativeFn f) { W->cls->methods[vm.str(n)] = Value::obj(vm.alloc<vx::ObjNative>(n, std::move(f))); };

    // body2d(x, y, w=20, h=w, kind="dynamic", shape="box", angle=0, bounce=0, friction=0.6, density=1, sensor=False, upright=False, fast=False, damping=0, tag="")
    def("body2d", [W](VM& vm, int argc, Value* a, const KwArgs* k) {
        if (W->bodies.size() >= MOST) vm.error("body2d(): too many bodies (5000)");
        const float x = num(vm, argc, a, 0, k, "x", 0), y = num(vm, argc, a, 1, k, "y", 0), ww = std::max(0.5f, num(vm, argc, a, 2, k, "w", 20)), h = std::max(0.5f, num(vm, argc, a, 3, k, "h", ww));
        const Value kind = arg(argc, a, 4, k, "kind"), shape = arg(argc, a, 5, k, "shape"), tag = kw(k, "tag");
        const std::string ks = kind.isNil() ? "dynamic" : vm.toStr(kind), ss = shape.isNil() ? "box" : vm.toStr(shape);
        if (ks != "dynamic" && ks != "static" && ks != "kinematic") vm.fail("ValueError", "body2d(): kind is dynamic, static or kinematic");
        if (ss != "box" && ss != "circle" && ss != "capsule" && ss != "triangle") vm.fail("ValueError", "body2d(): shape is box, circle, capsule or triangle");
        W->need();
        auto b = std::make_unique<World::Body>();
        b->kind = ks == "static" ? 0 : ks == "dynamic" ? 1 : 2;
        b->x = x; b->y = y; b->angle = num(vm, 0, a, 0, k, "angle", 0);
        b->sensor = yes(vm, k, "sensor");
        b2BodyDef d = b2DefaultBodyDef();
        d.type = b->kind == 0 ? b2_staticBody : b->kind == 1 ? b2_dynamicBody : b2_kinematicBody;
        d.position = {x / UNIT, y / UNIT};
        d.rotation = b2MakeRot(std::remainder(b->angle * 0.017453293f, 6.2831853f));
        d.linearDamping = std::max(0.0f, num(vm, 0, a, 0, k, "damping", 0));
        d.angularDamping = d.linearDamping;
        d.fixedRotation = yes(vm, k, "upright");
        d.isBullet = yes(vm, k, "fast");
        d.userData = b.get();
        b2ShapeDef s = b2DefaultShapeDef();
        s.density = std::clamp(num(vm, 0, a, 0, k, "density", 1), 0.001f, 1000.0f);
        s.material.friction = std::clamp(num(vm, 0, a, 0, k, "friction", 0.6), 0.0f, 10.0f);
        s.material.restitution = std::clamp(num(vm, 0, a, 0, k, "bounce", 0), 0.0f, 1.0f);
        s.isSensor = b->sensor;
        s.enableSensorEvents = true;
        s.enableContactEvents = true;
        ObjInst* in = vm.alloc<ObjInst>(W->cls);
        b->inst = in;
        b->id = b2CreateBody(W->id, &d);
        const float hw = ww / 2 / UNIT, hh = h / 2 / UNIT;
        if (ss == "circle") { const b2Circle c{{0, 0}, hw}; b->shape = b2CreateCircleShape(b->id, &s, &c); }
        else if (ss == "capsule") { const float r = std::min(hw, hh); const b2Capsule c{hw > hh ? b2Vec2{r - hw, 0} : b2Vec2{0, r - hh - 0.0001f}, hw > hh ? b2Vec2{hw - r, 0} : b2Vec2{0, hh - r + 0.0001f}, r}; if (std::fabs(hw - hh) < 0.01f) { const b2Circle o{{0, 0}, r}; b->shape = b2CreateCircleShape(b->id, &s, &o); } else b->shape = b2CreateCapsuleShape(b->id, &s, &c); }
        else if (ss == "triangle") { const b2Vec2 p[3] = {{0, -hh}, {hw, hh}, {-hw, hh}}; const b2Hull hull = b2ComputeHull(p, 3); const b2Polygon poly = hull.count ? b2MakePolygon(&hull, 0) : b2MakeBox(hw, hh); b->shape = b2CreatePolygonShape(b->id, &s, &poly); }
        else { const b2Polygon poly = b2MakeBox(hw, hh); b->shape = b2CreatePolygonShape(b->id, &s, &poly); }
        World::put(vm, in, "x", Value::num(b->x)); World::put(vm, in, "y", Value::num(b->y)); World::put(vm, in, "angle", Value::num(b->angle));
        World::put(vm, in, "vx", Value::num(0)); World::put(vm, in, "vy", Value::num(0)); World::put(vm, in, "spin", Value::num(0));
        World::put(vm, in, "w", Value::num(ww)); World::put(vm, in, "h", Value::num(h));
        World::put(vm, in, "shape", vm.strv(ss)); World::put(vm, in, "kind", vm.strv(ks)); World::put(vm, in, "tag", tag.isNil() ? vm.strv("") : tag);
        World::put(vm, in, "alive", Value::boolean(true));
        W->bodies[in] = std::move(b);
        return Value::obj(in);
    });
    method("destroy", [W](VM& vm, int, Value* a, const KwArgs*) {
        World::Body* b = W->of(vm, a[0]);
        b2DestroyBody(b->id);
        World::put(vm, b->inst, "alive", Value::boolean(false));
        W->bodies.erase(b->inst);
        return Value::nil();
    });
    // impulse(x, y): a push that changes the speed by this much, whatever the mass; force(x, y): a steady push for this frame, in the same measure per second
    method("impulse", [W](VM& vm, int argc, Value* a, const KwArgs* k) {
        World::Body* b = W->of(vm, a[0]);
        W->pull(vm, *b);
        const float m = b2Body_GetMass(b->id);
        b2Body_ApplyLinearImpulseToCenter(b->id, {num(vm, argc, a, 1, k, "x", 0) / UNIT * m, num(vm, argc, a, 2, k, "y", 0) / UNIT * m}, true);
        W->push(vm, *b);
        return Value::nil();
    });
    method("force", [W](VM& vm, int argc, Value* a, const KwArgs* k) {
        World::Body* b = W->of(vm, a[0]);
        const float m = b2Body_GetMass(b->id);
        b2Body_ApplyForceToCenter(b->id, {num(vm, argc, a, 1, k, "x", 0) / UNIT * m, num(vm, argc, a, 2, k, "y", 0) / UNIT * m}, true);
        return Value::nil();
    });
    method("on_ground", [W](VM& vm, int, Value* a, const KwArgs*) {
        bool on = false;
        const float gy = W->gy >= 0 ? 1.0f : -1.0f;
        W->contacts(*W->of(vm, a[0]), [&](b2ShapeId, b2Vec2 n) { on |= n.y * gy > 0.5f; });
        return Value::boolean(on);
    });
    method("touching", [W](VM& vm, int, Value* a, const KwArgs*) {
        World::Body* b = W->of(vm, a[0]);
        ObjList* l = vm.list();
        auto add = [&](Value v) { if (!v.isNil() && std::none_of(l->v.begin(), l->v.end(), [&](const Value& x) { return x.isObj() && x.o() == v.o(); })) l->v.push_back(v); };
        if (b->sensor) {
            std::vector<b2ShapeId> s((size_t)std::max(0, b2Shape_GetSensorCapacity(b->shape)));
            const int n = s.empty() ? 0 : b2Shape_GetSensorData(b->shape, s.data(), (int)s.size());
            for (int i = 0; i < n; i++) add(W->valueOf(s[(size_t)i]));
        } else W->contacts(*b, [&](b2ShapeId s, b2Vec2) { add(W->valueOf(s)); });
        return Value::obj(l);
    });
    def("gravity2d", [W](VM& vm, int argc, Value* a, const KwArgs* k) {
        W->gx = num(vm, argc, a, 0, k, "x", 0); W->gy = num(vm, argc, a, 1, k, "y", 900);
        if (W->made) { b2World_SetGravity(W->id, {W->gx / UNIT, W->gy / UNIT}); for (auto& [in, b] : W->bodies) if (b->kind == 1) b2Body_SetAwake(b->id, true); }
        return Value::nil();
    });
    // ground2d([(x, y), …], closed=False, friction=0.6): a line that nothing falls through, for hills and walls
    def("ground2d", [W](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value pts = arg(argc, a, 0, k, "points"), cl = arg(argc, a, 1, k, "closed");
        if (!pts.isObj() || pts.o()->type != vx::OT::List) vm.error("ground2d(): points is a list of (x, y)");
        std::vector<b2Vec2> p;
        for (const Value& v : ((ObjList*)pts.o())->v) {
            if (!v.isObj() || v.o()->type != vx::OT::List || ((ObjList*)v.o())->v.size() < 2) vm.error("ground2d(): points is a list of (x, y)");
            const b2Vec2 q{sane(vm.numArg(((ObjList*)v.o())->v[0], "ground2d")) / UNIT, sane(vm.numArg(((ObjList*)v.o())->v[1], "ground2d")) / UNIT};
            if (p.empty() || b2Distance(p.back(), q) > 0.01f) p.push_back(q);
        }
        if (p.size() < 2 || p.size() > 10000) vm.error("ground2d(): from 2 to 10000 different points");
        if (W->grounds.size() >= 1000) vm.error("ground2d(): too many lines");
        W->need();
        b2BodyDef d = b2DefaultBodyDef();
        const b2BodyId body = b2CreateBody(W->id, &d);
        W->grounds.push_back(body);
        b2ShapeDef s = b2DefaultShapeDef();
        s.material.friction = std::clamp(num(vm, argc, a, 2, k, "friction", 0.6), 0.0f, 10.0f);
        s.enableContactEvents = true;
        const bool closed = !cl.isNil() && vm.truthy(cl);
        if (closed && b2Distance(p.front(), p.back()) > 0.01f) p.push_back(p.front());
        if (!closed) {
            // a smooth chain: it holds from one side only, so it is turned to hold what falls on it
            if ((p.front().x > p.back().x) == (W->gy >= 0)) std::reverse(p.begin(), p.end());
            b2ChainDef c = b2DefaultChainDef();
            c.ghost1 = b2Sub(b2MulSV(2, p[0]), p[1]);
            c.ghost2 = b2Sub(b2MulSV(2, p[p.size() - 1]), p[p.size() - 2]);
            c.points = p.data();
            c.pointCount = (int)p.size();
            c.materials = &s.material;
            c.materialCount = 1;
            b2CreateChain(body, &c);
            return Value::nil();
        }
        for (size_t i = 0; i + 1 < p.size(); i++) { const b2Segment g{p[i], p[i + 1]}; b2CreateSegmentShape(body, &s, &g); }
        return Value::nil();
    });
    // joint2d(a, b=None, kind="hinge", x=…, y=…, length=None, stiffness=0, motor=0, force=0, limits=None): b=None joins to the background
    def("joint2d", [W](VM& vm, int argc, Value* a, const KwArgs* k) {
        World::Body* A = W->of(vm, arg(argc, a, 0, k, "a"));
        const Value bv = arg(argc, a, 1, k, "b"), kv = arg(argc, a, 2, k, "kind"), lv = kw(k, "limits");
        World::Body* B = bv.isNil() ? nullptr : W->of(vm, bv);
        if (A == B) vm.error("joint2d(): a body cannot be joined with itself");
        const std::string kind = kv.isNil() ? "hinge" : vm.toStr(kv);
        if (kind != "hinge" && kind != "distance" && kind != "weld" && kind != "slider") vm.fail("ValueError", "joint2d(): kind is hinge, distance, weld or slider");
        if (++W->joints > 5000) vm.error("joint2d(): too many joints");
        W->pull(vm, *A);
        if (B) W->pull(vm, *B);
        const b2Vec2 pa = b2Body_GetPosition(A->id), pb = B ? b2Body_GetPosition(B->id) : pa;
        const b2Vec2 at{num(vm, argc, a, 3, k, "x", (B ? (pa.x + pb.x) / 2 : pa.x) * UNIT) / UNIT, num(vm, argc, a, 4, k, "y", (B ? (pa.y + pb.y) / 2 : pa.y) * UNIT) / UNIT};
        b2BodyId other;
        if (B) other = B->id;
        else { b2BodyDef d = b2DefaultBodyDef(); d.position = at; other = b2CreateBody(W->id, &d); W->grounds.push_back(other); }
        const float stiff = std::clamp(num(vm, 0, a, 0, k, "stiffness", 0), 0.0f, 60.0f), motor = num(vm, 0, a, 0, k, "motor", 0), force = std::max(0.0f, num(vm, 0, a, 0, k, "force", 100));
        float lo = 0, hi = 0;
        const bool limits = lv.isObj() && lv.o()->type == vx::OT::List && ((ObjList*)lv.o())->v.size() == 2;
        if (limits) { lo = sane(vm.numArg(((ObjList*)lv.o())->v[0], "limits")); hi = sane(vm.numArg(((ObjList*)lv.o())->v[1], "limits")); if (lo > hi) std::swap(lo, hi); }
        auto frames = [&](b2JointDef& j, b2Rot turn) {
            j.bodyIdA = other; j.bodyIdB = A->id;
            j.localFrameA = {b2Body_GetLocalPoint(other, at), b2InvMulRot(b2Body_GetRotation(other), turn)};
            j.localFrameB = {b2Body_GetLocalPoint(A->id, at), b2InvMulRot(b2Body_GetRotation(A->id), turn)};
        };
        if (kind == "hinge") {
            b2RevoluteJointDef j = b2DefaultRevoluteJointDef();
            frames(j.base, b2Rot_identity);
            j.enableMotor = motor != 0; j.motorSpeed = motor * 0.017453293f; j.maxMotorTorque = force;
            j.enableLimit = limits; j.lowerAngle = std::max(lo * 0.017453293f, -3.1f); j.upperAngle = std::min(hi * 0.017453293f, 3.1f);
            if (j.lowerAngle > j.upperAngle) j.enableLimit = false;
            j.enableSpring = stiff > 0; j.hertz = stiff; j.dampingRatio = 0.5f;
            b2CreateRevoluteJoint(W->id, &j);
        } else if (kind == "distance") {
            b2DistanceJointDef j = b2DefaultDistanceJointDef();
            j.base.bodyIdA = other; j.base.bodyIdB = A->id;
            const float l = b2Distance(B ? pb : at, pa);
            j.length = std::max(0.01f, num(vm, 0, a, 0, k, "length", l * UNIT) / UNIT);
            j.enableSpring = stiff > 0; j.hertz = stiff; j.dampingRatio = 0.3f;
            b2CreateDistanceJoint(W->id, &j);
        } else if (kind == "weld") {
            b2WeldJointDef j = b2DefaultWeldJointDef();
            frames(j.base, b2Rot_identity);
            j.linearHertz = j.angularHertz = stiff; j.linearDampingRatio = j.angularDampingRatio = 1;
            b2CreateWeldJoint(W->id, &j);
        } else {
            b2PrismaticJointDef j = b2DefaultPrismaticJointDef();
            frames(j.base, b2MakeRot(num(vm, 0, a, 0, k, "axis", 0) * 0.017453293f));
            j.enableMotor = motor != 0; j.motorSpeed = motor / UNIT; j.maxMotorForce = force;
            j.enableLimit = limits; j.lowerTranslation = lo / UNIT; j.upperTranslation = hi / UNIT;
            j.enableSpring = stiff > 0; j.hertz = stiff; j.dampingRatio = 0.5f;
            b2CreatePrismaticJoint(W->id, &j);
        }
        return Value::nil();
    });
    // raycast2d(x, y, x2, y2) → {"body", "x", "y", "nx", "ny", "distance"} or None; body is None for a line of ground2d()
    def("raycast2d", [W](VM& vm, int argc, Value* a, const KwArgs* k) {
        const b2Vec2 p{num(vm, argc, a, 0, k, "x", 0) / UNIT, num(vm, argc, a, 1, k, "y", 0) / UNIT}, q{num(vm, argc, a, 2, k, "x2", 0) / UNIT, num(vm, argc, a, 3, k, "y2", 0) / UNIT};
        if (!W->made) return Value::nil();
        W->sync(vm);
        b2RayResult r{};
        b2World_CastRay(W->id, p, b2Sub(q, p), b2DefaultQueryFilter(), [](b2ShapeId s, b2Pos at, b2Vec2 n, float part, void* c) {
            if (b2Shape_IsSensor(s)) return -1.0f;                             // goes through
            auto* r = (b2RayResult*)c;
            r->shapeId = s; r->point = at; r->normal = n; r->hit = true;
            return part;
        }, &r);
        if (!r.hit) return Value::nil();
        vx::ObjDict* d = vm.alloc<vx::ObjDict>();
        d->set(vm.strv("body"), W->valueOf(r.shapeId));
        d->set(vm.strv("x"), Value::num(r.point.x * UNIT)); d->set(vm.strv("y"), Value::num(r.point.y * UNIT));
        d->set(vm.strv("nx"), Value::num(r.normal.x)); d->set(vm.strv("ny"), Value::num(r.normal.y));
        d->set(vm.strv("distance"), Value::num(b2Distance(p, r.point) * UNIT));
        return Value::obj(d);
    });
    // navigation2d(x, y, width, height, cell=16, radius=12): the area from its upper left corner, for games seen from above; what stands still is in the way
    def("navigation2d", [W](VM& vm, int argc, Value* a, const KwArgs* k) {
        const auto n = [&](int i, const char* name, double was, double lo, double hi) { const double x = num(vm, argc, a, i, k, name, was); if (!std::isfinite(x)) vm.error(std::string("navigation2d(): ") + name + " is not a number"); return std::clamp(x, lo, hi); };
        const double x = n(0, "x", 0, -1e6, 1e6), y = n(1, "y", 0, -1e6, 1e6), w = n(2, "width", 1280, 1, 1e6), h = n(3, "height", 720, 1, 1e6), cell = n(4, "cell", 16, 0.1, 1e4), radius = n(5, "radius", 12, 0, 1e4);
        if (std::ceil(w / cell) * std::ceil(h / cell) > 1048576.0) vm.error("navigation2d(): more than 1048576 cells: take a larger cell= or a smaller area");
        const double m = 0.5 / cell;
        Navigation::Settings s;
        s.x = (float)((x + w / 2) * m); s.z = (float)((y + h / 2) * m); s.width = (float)(w * m); s.depth = (float)(h * m);
        s.cell = 0.5f; s.radius = (float)(radius * m); s.top = 1; s.bottom = -1; s.height = 1; s.step = 0.1f;
        W->cell = cell;
        if (W->made) W->sync(vm);
        W->ways.build(s, [&](V3 from, V3 dir, float max, float, V3& at, V3& normal, float& distance) {
            const float u = (float)(1 / m / UNIT);
            if (dir.y > 0.5f) return false;                                      // nothing hangs over a flat game
            if (dir.y < -0.5f) {                                                 // the ground, where nothing stands on it
                struct Look { b2Vec2 p; bool in; } look{{from.x * u, from.z * u}, false};
                if (W->made) {
                    const b2AABB box{{-0.001f, -0.001f}, {0.001f, 0.001f}};
                    b2World_OverlapAABB(W->id, look.p, box, b2DefaultQueryFilter(), [](b2ShapeId s, void* c) { auto* l = (Look*)c; l->in = !b2Shape_IsSensor(s) && b2Body_GetType(b2Shape_GetBody(s)) == b2_staticBody && b2Shape_TestPoint(s, l->p); return !l->in; }, &look);
                }
                if (look.in || from.y <= 0.001f) return false;
                at = V3(from.x, 0, from.z); normal = V3(0, 1, 0); distance = from.y;
                return true;
            }
            if (!W->made) return false;
            bool hit = false;
            b2World_CastRay(W->id, {from.x * u, from.z * u}, {dir.x * max * u, dir.z * max * u}, b2DefaultQueryFilter(), [](b2ShapeId s, b2Pos, b2Vec2, float, void* c) {
                if (b2Shape_IsSensor(s) || b2Body_GetType(b2Shape_GetBody(s)) != b2_staticBody) return -1.0f;
                *(bool*)c = true;
                return 0.0f;
            }, &hit);
            return hit;
        });
        return Value::num(W->ways.places());
    });
    // find_path2d(x, y, x2, y2, partly=False) → [(x, y), …] with the corners of the way, [] when there is none
    def("find_path2d", [W](VM& vm, int argc, Value* a, const KwArgs* k) {
        if (W->ways.empty()) vm.error("find_path2d(): call navigation2d(x, y, width, height) first");
        const double m = 0.5 / W->cell;
        const auto n = [&](int i, const char* name) { const double x = num(vm, argc, a, i, k, name, 0); if (!std::isfinite(x)) vm.error(std::string("find_path2d(): ") + name + " is not a number"); return (float)(std::clamp(x, -1e7, 1e7) * m); };
        const Value part = kw(k, "partly");
        vx::ObjList* l = vm.list();
        for (const V3& p : W->ways.path(V3(n(0, "x"), 0, n(1, "y")), V3(n(2, "x2"), 0, n(3, "y2")), !part.isNil() && vm.truthy(part))) {
            vx::ObjList* t = vm.list();
            t->tuple = true;
            t->v = {Value::num(p.x / m), Value::num(p.z / m)};
            l->v.push_back(Value::obj(t));
        }
        return Value::obj(l);
    });
    def("clear2d", [W](VM& vm, int, Value*, const KwArgs*) {
        for (auto& [in, b] : W->bodies) World::put(vm, in, "alive", Value::boolean(false));
        W->clear();
        return Value::nil();
    });
}

void Flat::step(VM& vm, float dt, const std::function<void(const std::string&)>& error) {
    if (!w->made || dt <= 0) return;
    w->sync(vm);
    b2World_Step(w->id, std::min(dt, 0.05f), 4);
    for (auto& [in, b] : w->bodies) if (b->kind) w->push(vm, *b);
    const Value f = vm.global("on_touch2d");
    if (!f.isObj() || f.o()->type != vx::OT::Closure) return;
    // collected first: the script may destroy what it hears about
    ObjList* pairs = vm.list();
    vm.roots.push_back(Value::obj(pairs));
    auto add = [&](b2ShapeId a, b2ShapeId b) { if (pairs->v.size() < 4000) { pairs->v.push_back(w->valueOf(a)); pairs->v.push_back(w->valueOf(b)); } };
    const b2ContactEvents c = b2World_GetContactEvents(w->id);
    for (int i = 0; i < c.beginCount; i++) add(c.beginEvents[i].shapeIdA, c.beginEvents[i].shapeIdB);
    const b2SensorEvents s = b2World_GetSensorEvents(w->id);
    for (int i = 0; i < s.beginCount; i++) add(s.beginEvents[i].sensorShapeId, s.beginEvents[i].visitorShapeId);
    auto alive = [&](Value v) { return v.isNil() || w->bodies.count((ObjInst*)v.o()); };
    try {
        for (size_t i = 0; i + 1 < pairs->v.size(); i += 2) {
            const Value a = pairs->v[i], b = pairs->v[i + 1];
            if (alive(a) && alive(b)) vm.call(f, {a, b});
        }
    } catch (vx::VxError& e) { error(e.full()); }
    vm.roots.erase(std::remove_if(vm.roots.begin(), vm.roots.end(), [&](const Value& v) { return v.isObj() && v.o() == pairs; }), vm.roots.end());
}

}  // namespace vxe
