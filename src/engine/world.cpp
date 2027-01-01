// Terrain and water in the engine: a terrain is a model made of patches, water is a sheet that carries what floats on it.
#include <algorithm>
#include <cmath>

#include "bind.h"

namespace vxe {

// ---------------------------------------------------------------------------------------------- terrain

int Engine::addTerrain(const std::string& name, Terrain&& t) {
    auto land = std::make_unique<Land>();
    Land& l = *land;
    l.t = std::move(t);
    const int k = l.t.patches();
    l.firstMesh = (int)meshList.size();
    ModelAsset m;
    m.name = name;
    ModelNode n;
    n.name = "ground";
    n.group = 0;
    m.nodes.push_back(n);
    m.groups.emplace_back();
    matList.push_back(Material());
    l.material = (int)matList.size() - 1;
    for (int z = 0; z < k; z++) for (int x = 0; x < k; x++) {
        MeshData d;
        l.t.patch(x, z, d);
        meshList.push_back(std::move(d));
        m.groups[0].push_back({(int)meshList.size() - 1, l.material});
    }
    for (int* i : {&l.paintTex, &l.heightTex, &l.farTex}) { texList.emplace_back(); *i = (int)texList.size() - 1; }
    l.t.paintPicture(texList[(size_t)l.paintTex]);
    l.t.heightPicture(texList[(size_t)l.heightTex]);
    l.low = l.t.lowest(); l.range = std::max(1e-3f, l.t.highest() - l.low);
    dressTerrain(l);
    m.bmin = V3(-l.t.size / 2, l.low, -l.t.size / 2);
    m.bmax = V3(l.t.size / 2, l.low + l.range, l.t.size / 2);
    models.push_back(std::move(m));
    const int index = (int)models.size() - 1;
    lands[index] = std::move(land);
    modelByName[name] = index;
    return index;
}

void Engine::dressTerrain(Land& l) {
    int tex[4];
    for (int i = 0; i < 4; i++) tex[i] = textureIndex(l.t.layers[i].empty() ? "dirt" : l.t.layers[i], true);     // may add pictures: the list moves
    Material& m = matList[(size_t)l.material];
    m.kind = 1;
    m.doubleSided = false;
    m.rough = 0.9f;
    m.texAlbedo = l.paintTex;
    m.texNormal = tex[0]; m.texMR = tex[1]; m.texEmissive = tex[2]; m.texOcc = tex[3];
    m.texFar = l.farTex;
    for (int i = 0; i < 4; i++) m.extra[i] = 1 / std::max(0.1f, l.t.repeat[i]);
    farPicture(l);
}

/** The ground as a map: every point with the mean colours of its layers. */
void Engine::farPicture(Land& l) {
    const Material& m = matList[(size_t)l.material];
    float mean[4][3];
    int i = 0;
    for (int t : {m.texNormal, m.texMR, m.texEmissive, m.texOcc}) {
        double s[3] = {}, n = 0;
        if (t >= 0) { const TextureData& d = texList[(size_t)t]; for (size_t k = 0; k + 3 < d.rgba.size(); k += 4 * 37, n++) for (int c = 0; c < 3; c++) s[c] += d.rgba[k + (size_t)c]; }
        for (int c = 0; c < 3; c++) mean[i][c] = n > 0 ? (float)(s[c] / n) : 128;
        i++;
    }
    TextureData& f = texList[(size_t)l.farTex];
    f.w = f.h = l.t.n;
    f.srgb = true;
    f.name = "map of a terrain";
    f.version = nextVersion();
    f.rgba.resize(l.t.paint.size());
    for (size_t p = 0; p < l.t.paint.size(); p += 4) {
        for (size_t c = 0; c < 3; c++) { float v = 0; for (size_t k = 0; k < 4; k++) v += mean[k][c] * (float)l.t.paint[p + k]; f.rgba.own()[p + c] = (uint8_t)(v / 255); }
        f.rgba.own()[p + 3] = 255;
    }
}

Terrain* Engine::terrain(const std::string& name) {
    const auto it = lands.find(modelIndex(name));
    return it == lands.end() ? nullptr : &it->second->t;
}

void Engine::terrainChanged(const std::string& name, const Terrain::Area& a, bool heights, bool paint, bool settings) {
    const int index = modelIndex(name);
    const auto it = lands.find(index);
    if (it == lands.end()) return;
    Land& l = *it->second;
    if (heights && !a.empty()) {
        const int k = l.t.patches(), P = Terrain::PATCH;
        // the normals of the neighbours change too
        for (int z = std::max(0, (a.z0 - 1) / P); z <= std::min(k - 1, (a.z1 + 1) / P); z++) for (int x = std::max(0, (a.x0 - 1) / P); x <= std::min(k - 1, (a.x1 + 1) / P); x++) l.t.patch(x, z, meshList[(size_t)(l.firstMesh + z * k + x)]);
        l.low = l.t.lowest(); l.range = std::max(1e-3f, l.t.highest() - l.low);
        l.t.heightPicture(texList[(size_t)l.heightTex]);
        models[(size_t)index].bmin.y = l.low;
        models[(size_t)index].bmax.y = l.low + l.range;
        phys.reshape(index);
    }
    if (paint) { l.t.paintPicture(texList[(size_t)l.paintTex]); if (!settings) farPicture(l); }
    if (settings) dressTerrain(l);
}

/** The box of a terrain is mostly air: this walks along the ray until it is under the ground. */
bool Engine::rayLand(const Entity& e, V3 from, V3 dir, float t0, float t1, float& t) const {
    const auto it = lands.find(e.model);
    if (it == lands.end()) return false;
    const Terrain& g = it->second->t;
    const V3 k = e.scale;
    auto over = [&](float s) { const V3 p = from + dir * s - e.pos; return p.y - g.height(p.x / k.x, p.z / k.z) * k.y; };
    float step = std::max(0.05f, g.size * std::fabs(k.x) / (float)g.n * 0.5f), s = t0;
    if (over(s) < 0) { t = s; return true; }
    for (int i = 0; i < 20000 && s < t1; i++, s += step) {
        if (over(s) >= 0) continue;
        float lo = s - step, hi = s;
        for (int j = 0; j < 12; j++) { const float m = (lo + hi) / 2; if (over(m) < 0) hi = m; else lo = m; }
        t = hi;
        return true;
    }
    return false;
}

bool Engine::terrainRay(int id, V3 from, V3 dir, V3& at) {
    const Entity* e = findById(id);
    if (!e || !lands.count(e->model)) return false;
    const V3 mn = e->aabbMin(), mx = e->aabbMax();
    float t0 = 0, t1 = 1e5f;
    const float o[3] = {from.x, from.y, from.z}, d[3] = {dir.x, dir.y, dir.z}, lo[3] = {mn.x, mn.y - 1, mn.z}, hi[3] = {mx.x, mx.y + 1, mx.z};
    for (int a = 0; a < 3; a++) {
        if (std::fabs(d[a]) < 1e-8f) { if (o[a] < lo[a] || o[a] > hi[a]) return false; continue; }
        const float p = (lo[a] - o[a]) / d[a], q = (hi[a] - o[a]) / d[a];
        t0 = std::max(t0, std::min(p, q)); t1 = std::min(t1, std::max(p, q));
    }
    float t;
    if (t0 > t1 || !rayLand(*e, from, dir, t0, t1, t)) return false;
    at = from + dir * t;
    return true;
}

// ---------------------------------------------------------------------------------------------- materials of the project

void Engine::tell(const std::string& name, double v) { vmp->setGlobal(name, Value::num(v)); }
void Engine::tell(const std::string& name, const std::string& v) { vmp->setGlobal(name, vmp->strv(v)); }

void Engine::wear(Entity* e, const Json& m) {
    VM& vm = *vmp;
    auto& f = e->inst->fields;
    for (const char* k : {"color", "texture", "normal_map", "height_map", "surface_map", "pattern", "pattern_color"}) {
        const Json& v = m[k];
        if (v.isStr() && !v.str().empty()) f[vm.str(k)] = vm.strv(v.str()); else if (std::string(k) == "color") f[vm.str(k)] = vm.strv("#e0e0e0"); else f[vm.str(k)] = Value::nil();
    }
    const bool mapped = !m["surface_map"].str().empty();
    const std::pair<const char*, double> numbers[] = {{"uv_scale", 1}, {"uv_size", 0}, {"roughness", mapped ? 1 : 0.6}, {"metal", mapped ? 1 : 0}, {"relief", 0.5}, {"emissive", 0}, {"pattern_scale", 1}};
    for (auto& [k, d] : numbers) f[vm.str(k)] = Value::num(m[k].num(d));
    for (const char* k : {"coat", "light_through", "velvet", "glass", "bend", "flakes"}) f[vm.str(k)] = m.has(k) ? Value::num(m[k].num()) : Value::nil();
    f[vm.str("lit")] = Value::boolean(m["lit"].boolean(true));
}

void Engine::setMaterial(const std::string& name, const Json& m) {
    if (!project["materials"].isObj()) project.set("materials", Json::object());
    project.ref("materials").set(name, m);
    const Value n = vmp->strv(name);
    for (auto& e : ents) if (!e->dead) if (const auto it = e->inst->fields.find(vmp->str("material")); it != e->inst->fields.end() && vmp->equal(it->second, n)) wear(e.get(), m);
}

// ---------------------------------------------------------------------------------------------- water

/** The same waves as `waves` in shaders/mesh.hlsl. */
static float waveHeight(const Entity& e, float x, float z, double time) {
    float y = 0, a = e.waves * 0.45f, l = e.waveLength, d = e.waveDir;
    for (int i = 0; i < 5; i++) {
        const float k = 6.2831853f / l, w = std::sqrt(9.81f * k);
        y += a * std::sin((x * std::cos(d) + z * std::sin(d)) * k - (float)time * w);
        a *= 0.56f; l *= 0.61f; d += 1.3f + (float)i * 0.7f;
    }
    return y;
}

bool Engine::waterAt(float x, float z, float& y) const {
    bool any = false;
    for (const auto& e : ents) {
        if (e->dead || !e->visible || e->mesh != MESH_WATER || e->model >= 0) continue;
        if (!(std::fabs(x - e->pos.x) <= e->scale.x / 2 && std::fabs(z - e->pos.z) <= e->scale.z / 2)) continue;
        const float h = e->pos.y + waveHeight(*e, x, z, time);
        if (!std::isfinite(h)) continue;
        if (!any || h > y) y = h;
        any = true;
    }
    if (any) y += small.at(x, z);
    return any;
}

/** Pushes up what is under water, and slows it down there. */
void Engine::water(float step) {
    const bool any = std::any_of(ents.begin(), ents.end(), [](const auto& e) { return !e->dead && e->mesh == MESH_WATER && e->model < 0; });
    if (any) {
        small.follow(fd.camPos.x, fd.camPos.z);
        // what moves through the surface pushes it: at the bow up, behind it a hole that closes, and foam where it is fast
        for (auto& up : ents) {
            Entity* e = up.get();
            if (e->dead || e->mesh == MESH_WATER || e->trigger || e->wake == 0 || (e->wake < 0 && (e->body == 0 || e->body == 2))) continue;
            const double since = time - e->wasWhen;
            const V3 was = e->wasAt;
            e->wasAt = e->pos; e->wasWhen = time;
            if (!(since > 1e-4 && since < 0.2)) continue;
            const V3 move = (e->pos - was) * (float)(1 / since);
            const float fast = std::sqrt(move.x * move.x + move.z * move.z), fall = std::fabs(move.y);
            if (!std::isfinite(fast + fall) || (fast < 0.15f && fall < 0.3f) || fast > 120) continue;
            const V3 away = e->pos - fd.camPos;
            if (std::max(std::fabs(away.x), std::fabs(away.z)) > Ripples::N * Ripples::CELL * 0.5f + 20) continue;
            const V3 lo = e->aabbMin(), hi = e->aabbMax();
            float y;
            if (!waterAt(e->pos.x, e->pos.z, y) || y < lo.y || y > hi.y + 0.3f) continue;
            const float k = e->wake < 0 ? 1 : e->wake, along = fast > 0.1f ? 1 / fast : 0;
            const float wide = std::min(hi.x - lo.x, hi.z - lo.z) * 0.5f, lengthways = std::max(hi.x - lo.x, hi.z - lo.z) * 0.5f, r = std::clamp(wide * 1.15f, 0.25f, 8.0f), under = std::clamp((y - lo.y) / std::max(0.05f, hi.y - lo.y), 0.1f, 1.0f);
            const float deep = std::min((fast * 1.5f + fall * 2.2f) * step * under * k * std::min(1.0f, 0.4f + r), 0.5f), foam = std::clamp((fast - 1.2f) * 0.05f + (fall - 1) * 0.12f, 0.0f, 0.5f) * std::min(k, 2.0f);
            const float dx = move.x * along, dz = move.z * along, ahead = fast > 0.1f ? std::max(0.0f, lengthways - wide) + r * 0.5f : 0;
            if (fast > 0.1f) small.press(e->pos.x + dx * ahead, e->pos.z + dz * ahead, r, -deep, foam);
            small.press(e->pos.x - dx * ahead, e->pos.z - dz * ahead, r * 1.15f, deep, foam * 0.6f);
        }
        small.step(step);
    } else if (small.awake()) small.clear();
    VM& vm = *vmp;
    ObjStr* key = vm.str("in_water");
    for (auto& up : ents) {
        Entity* e = up.get();
        if (e->dead || (e->body != 1 && e->body != 4) || e->trigger) continue;
        if (!any) { if (e->wet) { e->wet = false; e->inst->fields[key] = vx::Value::num(0); } continue; }
        const V3 lo = e->aabbMin(), hi = e->aabbMax();
        if (!std::isfinite(lo.x + lo.y + lo.z + hi.x + hi.y + hi.z)) continue;
        const float tall = std::max(0.02f, hi.y - lo.y), wide = std::min((hi.x - lo.x) * 0.35f, 4.0f), deep = std::min((hi.z - lo.z) * 0.35f, 4.0f);
        float under = 0;
        int points = 0;
        V3 lean;
        // four corners: a raft tilts with the waves
        for (int i = 0; i < 4; i++) {
            const V3 p(e->pos.x + (i & 1 ? wide : -wide), 0, e->pos.z + (i & 2 ? deep : -deep));
            float y;
            if (!waterAt(p.x, p.z, y)) continue;
            const float part = std::clamp((y - lo.y) / tall, 0.0f, 1.0f);
            under += part;
            lean += (p - V3(e->pos.x, 0, e->pos.z)) * part;
            points++;
        }
        under = points ? under / 4 : 0;
        const bool wet = under > 0.02f;
        if (wet || e->wet) e->inst->fields[key] = vx::Value::num(under);
        e->wet = wet;
        if (!wet) continue;
        if (e->body == 1) {
            const float g = gravity * e->grav;
            // a thing with floats = 1 lies in the water up to its half
            e->force += V3(0, e->mass * g * 2 * e->floats * under, 0) - e->vel * (e->mass * 4.5f * under);
            e->twist += (V3(lean.z, 0, -lean.x) * (e->mass * g * e->floats * 0.35f) - e->spin * (0.0174533f * e->mass * under * 0.6f * (wide * wide + deep * deep + 0.05f))) * step;
        } else if (under > 0.45f) {
            // people swim: they sink slowly and rise when nothing pulls them down
            e->vel.y += (gravity * e->grav * (0.75f + under * 0.35f * e->floats) - e->vel.y * 2.5f) * step;
            e->inst->fields[vm.str("vy")] = vx::Value::num(e->vel.y);
        }
    }
}

// ---------------------------------------------------------------------------------------------- functions for scripts

/** A number that one can count with: the shape of the ground does not forgive infinity. */
static double sure(VM& vm, int argc, Value* a, int i, const KwArgs* k, const char* name, double def) {
    const double v = num(vm, argc, a, i, k, name, def);
    if (!std::isfinite(v) || std::fabs(v) > 1e9) vm.error(std::string(name) + " is not a usable number");
    return v;
}

/** Place, turning and size out of a matrix. */
static Entity::Bone apart(const M4& m) {
    V3 x(m.m[0], m.m[1], m.m[2]), y(m.m[4], m.m[5], m.m[6]), z(m.m[8], m.m[9], m.m[10]);
    V3 s(x.len(), y.len(), z.len());
    if (x.cross(y).dot(z) < 0) s.x = -s.x;
    const auto unit = [](V3 v, float l) { return std::fabs(l) > 1e-12f ? v * (1 / l) : V3(); };
    x = unit(x, s.x); y = unit(y, s.y); z = unit(z, s.z);
    const float t = x.x + y.y + z.z;
    Quat q;
    if (t > 0) { const float k = std::sqrt(t + 1) * 2; q = Quat((y.z - z.y) / k, (z.x - x.z) / k, (x.y - y.x) / k, k / 4); }
    else if (x.x > y.y && x.x > z.z) { const float k = std::sqrt(std::max(1e-12f, 1 + x.x - y.y - z.z)) * 2; q = Quat(k / 4, (y.x + x.y) / k, (z.x + x.z) / k, (y.z - z.y) / k); }
    else if (y.y > z.z) { const float k = std::sqrt(std::max(1e-12f, 1 + y.y - x.x - z.z)) * 2; q = Quat((y.x + x.y) / k, k / 4, (z.y + y.z) / k, (z.x - x.z) / k); }
    else { const float k = std::sqrt(std::max(1e-12f, 1 + z.z - x.x - y.y)) * 2; q = Quat((z.x + x.z) / k, (z.y + y.z) / k, k / 4, (x.y - y.x) / k); }
    return {V3(m.m[12], m.m[13], m.m[14]), q.norm(), s};
}

void Engine::bindWorld() {
    VM& vm = *vmp;
    auto def = [&](const char* n, vx::NativeFn f) { vm.defineNative(n, std::move(f)); };
    auto method = [&](const char* n, vx::NativeFn f) { entityClass->methods[vm.str(n)] = Value::obj(vm.alloc<vx::ObjNative>(n, std::move(f))); };
    /** The terrain of an entity, and a place in it. */
    auto land = [this](VM& vm, Value v, const char* f) -> std::pair<Land*, Entity*> {
        Entity* e = ent(vm, v);
        sync();
        const auto it = lands.find(e->model);
        if (it == lands.end()) vm.error(std::string(f) + "(): this object is not a terrain");
        const V3 p = e->pos, s = e->scale;
        if (!std::isfinite(p.x + p.y + p.z + s.x + s.y + s.z) || std::fabs(s.x) < 1e-6f || std::fabs(s.y) < 1e-6f || std::fabs(s.z) < 1e-6f || std::fabs(p.x) + std::fabs(p.z) > 1e9f) vm.error(std::string(f) + "(): the terrain has no usable place or size");
        return {it->second.get(), e};
    };
    def("terrain", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        Terrain t;
        const float size = (float)std::clamp(sure(vm, argc, a, 0, k, "size", 200), 4.0, 8000.0), top = (float)std::clamp(sure(vm, argc, a, 1, k, "height", 25), 0.0, 2000.0);
        const double detail = sure(vm, 0, a, 9, k, "detail", 129), sea = sure(vm, 0, a, 9, k, "sea", -1e6);
        t.reset((int)std::clamp(detail, 33.0, 513.0), size);
        const Value isle = kw(k, "island");
        const bool island = !isle.isNil() && vm.truthy(isle);
        if (top > 0) t.generate((uint32_t)(int64_t)sure(vm, argc, a, 2, k, "seed", 1), top, (float)sure(vm, 0, a, 9, k, "rough", 0.4), island, island && sea < -1e5 ? 0.0f : (float)std::clamp(sea, -5000.0, 5000.0));
        t.grass = (float)std::clamp(sure(vm, 0, a, 9, k, "grass", 1), 0.0, 2.0);
        t.grassHeight = (float)std::clamp(sure(vm, 0, a, 9, k, "grass_height", 0.45), 0.02, 5.0);
        t.grassColor = parseColor(vm, kw(k, "grass_color"), t.grassColor);
        const Value l = kw(k, "layers");
        if (l.isObj() && l.o()->type == vx::OT::List) { auto& v = ((ObjList*)l.o())->v; for (size_t i = 0; i < 4 && i < v.size(); i++) t.layers[i] = vm.toStr(v[i]); }
        if (lands.size() >= 16) vm.error("terrain(): at most 16 in a game");
        const std::string name = "made " + std::to_string(lands.size() + 1) + ".terrain";
        addTerrain(name, std::move(t));
        std::vector<std::pair<std::string, Value>> kv;
        for (const char* n : {"x", "y", "z", "name", "tag", "friction"}) if (Value v = kw(k, n); !v.isNil()) kv.push_back({n, v});
        return callNative("spawn", {vm.strv(name)}, kv);
    });
    method("set_material", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        Entity* e = ent(vm, a[0]);
        const std::string n = vm.toStr(argOrKw(argc, a, 1, k, "name"));
        if (!project["materials"].has(n)) vm.error("set_material(): the project has no material '" + n + "'");
        e->inst->fields[vm.str("material")] = vm.strv(n);
        wear(e, project["materials"][n]);
        return Value::nil();
    });
    def("ground_height", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const float x = (float)sure(vm, argc, a, 0, k, "x", 0), z = (float)sure(vm, argc, a, 1, k, "z", 0);
        bool any = false;
        float best = 0;
        for (auto& e : ents) {
            const auto it = e->dead ? lands.end() : lands.find(modelIndexOf(*e));
            if (it == lands.end()) continue;
            const Terrain& t = it->second->t;
            const float sx = (float)fieldNum(vm, e->inst, "sx", 1), sy = (float)fieldNum(vm, e->inst, "sy", 1), sz = (float)fieldNum(vm, e->inst, "sz", 1);
            const float lx = (x - (float)fieldNum(vm, e->inst, "x", 0)) / sx, lz = (z - (float)fieldNum(vm, e->inst, "z", 0)) / sz;
            if (!(std::fabs(lx) <= t.size / 2 && std::fabs(lz) <= t.size / 2)) continue;
            const float y = (float)fieldNum(vm, e->inst, "y", 0) + t.height(lx, lz) * sy;
            if (!any || y > best) best = y;
            any = true;
        }
        return Value::num(any ? best : sure(vm, argc, a, 2, k, "default", 0));
    });
    def("water_height", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        sync();
        float y;
        return waterAt((float)sure(vm, argc, a, 0, k, "x", 0), (float)sure(vm, argc, a, 1, k, "z", 0), y) ? Value::num(y) : Value::nil();
    });
    // ripple(x, z, radius, strength, foam): rings of a stone, of rain, of a helicopter over the water
    def("ripple", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        small.follow(fd.camPos.x, fd.camPos.z);
        small.press((float)sure(vm, argc, a, 0, k, "x", 0), (float)sure(vm, argc, a, 1, k, "z", 0), (float)sure(vm, argc, a, 2, k, "radius", 0.5), (float)std::clamp(sure(vm, argc, a, 3, k, "strength", 0.15), -1.5, 1.5), (float)std::clamp(sure(vm, argc, a, 4, k, "foam", 0), 0.0, 1.0));
        return Value::nil();
    });
    method("height_at", [land](VM& vm, int argc, Value* a, const KwArgs* k) {
        auto [l, e] = land(vm, a[0], "height_at");
        return Value::num(e->pos.y + e->scale.y * l->t.height(((float)sure(vm, argc, a, 1, k, "x", 0) - e->pos.x) / e->scale.x, ((float)sure(vm, argc, a, 2, k, "z", 0) - e->pos.z) / e->scale.z));
    });
    method("normal_at", [land](VM& vm, int argc, Value* a, const KwArgs* k) {
        auto [l, e] = land(vm, a[0], "normal_at");
        const V3 n = l->t.normal(((float)sure(vm, argc, a, 1, k, "x", 0) - e->pos.x) / e->scale.x, ((float)sure(vm, argc, a, 2, k, "z", 0) - e->pos.z) / e->scale.z);
        return tuple(vm, {n.x, n.y, n.z});
    });
    auto brush = [this, land](const char* f, Terrain::Tool tool) {
        return [this, land, f, tool](VM& vm, int argc, Value* a, const KwArgs* k) {
            auto [l, e] = land(vm, a[0], f);
            const float x = ((float)sure(vm, argc, a, 1, k, "x", 0) - e->pos.x) / e->scale.x, z = ((float)sure(vm, argc, a, 2, k, "z", 0) - e->pos.z) / e->scale.z, r = (float)std::clamp(sure(vm, argc, a, 3, k, "radius", 4), 0.01, 2000.0) / e->scale.x;
            Terrain::Tool t = tool;
            float strength = 1, value = 0;
            int layer = 0;
            if (tool == Terrain::Tool::Raise) { strength = (float)std::clamp(sure(vm, argc, a, 4, k, "metres", 1), -1000.0, 1000.0) / e->scale.y; if (strength < 0) { t = Terrain::Tool::Lower; strength = -strength; } }
            else if (tool == Terrain::Tool::Flatten) { value = ((float)sure(vm, argc, a, 4, k, "height", e->pos.y + l->t.height(x, z) * e->scale.y) - e->pos.y) / e->scale.y; strength = 4; }
            else if (tool == Terrain::Tool::Paint) {
                const Value v = argOrKw(argc, a, 4, k, "layer");
                if (v.isNum()) layer = (int)v.n();
                else { const std::string n = v.isNil() ? l->t.layers[2] : vm.toStr(v); layer = -1; for (int i = 0; i < 4; i++) if (l->t.layers[i] == n) layer = i; if (layer < 0) vm.error(std::string(f) + "(): this terrain has no layer '" + n + "'"); }
                strength = (float)sure(vm, argc, a, 5, k, "strength", 3);
            }
            const Terrain::Area area = l->t.brush(t, x, z, r, strength, value, layer);
            if (!area.empty()) terrainChanged(e->modelName, area, tool != Terrain::Tool::Paint, tool == Terrain::Tool::Paint);
            return Value::nil();
        };
    };
    // ---- figures that fall
    method("ragdoll", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        Entity* e = ent(vm, a[0]);
        sync();
        const ModelAsset* m = model(e->model);
        if (!m) vm.error("ragdoll(): the object has no model");
        if (e->parent) vm.error("ragdoll(): the object hangs on another one; take it off first (e.parent = None)");
        const double strength = sure(vm, argc, a, 1, k, "strength", 0);
        V3 push;
        if (const Value v = kw(k, "push"); !v.isNil()) push = point(vm, v, "ragdoll");
        int bone = -1;
        if (const Value v = kw(k, "bone"); !v.isNil()) {
            const std::string n = vm.toStr(v);
            for (size_t i = 0; i < m->nodes.size(); i++) if (m->nodes[i].name == n) bone = (int)i;
            if (bone < 0) vm.error("ragdoll(): there is no bone '" + n + "'");
        }
        if (!phys.fallen(e)) {
            if (phys.stats().figures >= 100) vm.error("ragdoll(): at most 100 at the same time");
            for (float x : {e->pos.x, e->pos.y, e->pos.z, e->rot.x, e->rot.y, e->rot.z, e->scale.x, e->scale.y, e->scale.z}) if (!std::isfinite(x) || std::fabs(x) > 1e6f) vm.error("ragdoll(): the object has no usable place or size");
            if (!(std::isfinite(e->vel.x + e->vel.y + e->vel.z))) e->vel = V3();
            if (e->nodeWorld.size() != m->nodes.size()) animate(e, 0);
            const M4 own = M4::translate(e->pos) * M4::rotate(e->rot) * M4::scale(e->scale);
            std::vector<M4> world = e->nodeWorld;
            for (M4& x : world) x = own * x;
            if (!phys.fall(e, world, gravity, (float)strength)) return Value::boolean(false);
            e->limp = true;
            e->riseLen = 0;
        }
        if (push.dot(push) > 0) phys.pushBone(e, bone, push);
        return Value::boolean(true);
    });
    method("get_up", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        Entity* e = ent(vm, a[0]);
        const float fade = (float)std::clamp(sure(vm, argc, a, 1, k, "fade", 0.5), 0.0, 10.0);
        const ModelAsset* m = model(e->model);
        if (!e->limp || !phys.fallen(e)) return Value::boolean(false);
        phys.stand(e);
        e->limp = false;
        e->vel = V3();
        for (const char* n : {"vx", "vy", "vz"}) e->inst->fields[vm.str(n)] = Value::num(0);
        if (m && fade > 0 && e->nodeWorld.size() == m->nodes.size()) {
            e->risen.resize(m->nodes.size());
            for (size_t i = 0; i < m->nodes.size(); i++) {
                const int p = m->nodes[i].parent;
                e->risen[i] = apart(p >= 0 && p < (int)m->nodes.size() ? inverse(e->nodeWorld[(size_t)p]) * e->nodeWorld[i] : e->nodeWorld[i]);
            }
            e->rise = 0;
            e->riseLen = fade;
        }
        return Value::boolean(true);
    });
    method("is_ragdoll", [this](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(phys.fallen(ent(vm, a[0]))); });
    method("raise_ground", brush("raise_ground", Terrain::Tool::Raise));
    method("flatten_ground", brush("flatten_ground", Terrain::Tool::Flatten));
    method("smooth_ground", brush("smooth_ground", Terrain::Tool::Smooth));
    method("paint_ground", brush("paint_ground", Terrain::Tool::Paint));
}

/** The model an object has or is about to get: scripts ask before the first frame. */
int Engine::modelIndexOf(const Entity& e) {
    const auto it = e.inst->fields.find(vmp->str("model"));
    if (it == e.inst->fields.end() || !it->second.isObj() || it->second.o()->type != vx::OT::Str) return -1;
    return modelIndex(((ObjStr*)it->second.o())->s);
}

}  // namespace vxe
