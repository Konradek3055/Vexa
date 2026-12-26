// What stands everywhere: woods, villages, orchards of a country that is hundreds of kilometres wide. A picture says what grows on which tile of the ground; the tiles round the camera
// are drawn from a few models, near ones in full, far ones as a simpler model. Nothing of it is an object of the scene, so a million tiles cost nothing until one comes near.
#include "engine.h"
#include "bind.h"

namespace vxe {

/** One pixel of the picture is one tile: bits 0-2 what stands there (0 nothing), bits 3-4 how often it is turned by 90 degrees, bits 5-7 which of the heights it stands at. */
struct Engine::Cover {
    std::vector<uint8_t> tiles;
    int w = 0, h = 0;
    double x = 0, z = 0, tile = 128;                 // the north-west corner in the big world, metres of a tile
    float nearTo = 1000, reach = 6000;
    struct Kind { int model; std::vector<M4> nodes; };
    std::vector<Kind> close[8], beyond[8];
    std::vector<float> heights;
    bool shadow = true;
};

static uint32_t mixed(uint32_t x, uint32_t z) {
    uint32_t h = x * 374761393u + z * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

void Engine::defineCover() {
    // cover(picture, x, z, tile, near, far=None, heights=[0], detail=1000, reach=6000, shadow=True); cover(None) takes it away
    vmp->defineNative("cover", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value picture = argOrKw(argc, a, 0, k, "picture");
        if (picture.isNil()) { land_.reset(); return Value::nil(); }
        auto c = std::make_shared<Cover>();
        const std::string name = vm.toStr(picture);
        std::vector<uint8_t> bytes;
        TextureData t;
        std::string err;
        if (!assets::safeName(name) || !files()(name, bytes)) vm.fail("FileNotFoundError", "cover(): there is no picture " + name);
        if (!assets::decodeImage(bytes, t, err)) vm.fail("ValueError", "cover(): " + name + " is no picture");
        c->w = t.w; c->h = t.h;
        c->tiles.resize((size_t)t.w * (size_t)t.h);
        for (size_t i = 0; i < c->tiles.size(); i++) c->tiles[i] = t.rgba[i * 4];
        c->x = finite(num(vm, argc, a, 1, k, "x", 0));
        c->z = finite(num(vm, argc, a, 2, k, "z", 0));
        c->tile = std::clamp(finite(num(vm, argc, a, 3, k, "tile", 128)), 1.0, 10000.0);
        c->nearTo = (float)std::clamp(finite(num(vm, 0, a, 0, k, "detail", 1000)), 0.0, 100000.0);
        c->reach = (float)std::clamp(finite(num(vm, 0, a, 0, k, "reach", 6000)), c->tile, c->tile * 128);
        const Value shade = kw(k, "shadow");
        c->shadow = shade.isNil() || vm.truthy(shade);
        // {1: ["wood_a.glb", "wood_b.glb"], 2: "village.glb"}
        const auto models_ = [&](Value v, std::vector<Cover::Kind>* to) {
            if (v.isNil()) return;
            if (!v.isObj() || v.o()->type != vx::OT::Dict) vm.fail("TypeError", "cover(): the models are a dict: {1: [\"wood_a.glb\", \"wood_b.glb\"], 2: \"village.glb\"}");
            for (int i = 1; i < 8; i++) {
                const Value* found = ((vx::ObjDict*)v.o())->find(Value::num(i));
                if (!found || found->isNil()) continue;
                const Value m = *found;
                const auto one = [&](Value n) { const int id = modelIndex(vm.toStr(n)); if (id < 0) vm.fail("FileNotFoundError", "cover(): the model " + vm.toStr(n) + " cannot be read"); to[i].push_back({id, {}});
                    // where the parts of the model stand in it
                    const ModelAsset& of = *model(id);
                    for (size_t q = 0; q < of.nodes.size(); q++) {
                        M4 w = trs(of.nodes[q].t, of.nodes[q].r, of.nodes[q].s);
                        int depth = 0;
                        for (int p = of.nodes[q].parent; p >= 0 && p < (int)of.nodes.size() && depth < 64; p = of.nodes[(size_t)p].parent, depth++) w = trs(of.nodes[(size_t)p].t, of.nodes[(size_t)p].r, of.nodes[(size_t)p].s) * w;
                        to[i].back().nodes.push_back(w);
                    } };
                if (m.isObj() && m.o()->type == vx::OT::List) { const auto all = ((vx::ObjList*)m.o())->v; for (size_t q = 0; q < all.size() && q < 16; q++) one(all[q]); }
                else one(m);
            }
        };
        models_(argOrKw(argc, a, 4, k, "near"), c->close);
        models_(argOrKw(argc, a, 5, k, "far"), c->beyond);
        if (const Value v = kw(k, "heights"); v.isObj() && v.o()->type == vx::OT::List) for (size_t i = 0; i < ((vx::ObjList*)v.o())->v.size() && i < 8; i++) c->heights.push_back((float)finite(vm.numArg(((vx::ObjList*)v.o())->v[i], "heights")));
        while (c->heights.size() < 8) c->heights.push_back(c->heights.empty() ? 0.0f : c->heights.back());
        land_ = std::move(c);
        return Value::nil();
    });
    // cover_glow(1): the lit windows and lamps of these models, by night
    vmp->defineNative("cover_glow", [this](VM& vm, int argc, Value* a, const KwArgs* k) { coverGlow = (float)std::clamp(finite(num(vm, argc, a, 0, k, "strength", 1)), 0.0, 100.0); return Value::nil(); });
}

void Engine::buildCover() {
    if (!land_) return;
    const Cover& c = *land_;
    const double cx = (double)camPos.x + fd.origin[0] - c.x, cz = (double)camPos.z + fd.origin[1] - c.z;
    const int r = (int)std::ceil(c.reach / c.tile), tx = (int)std::floor(std::clamp(cx / c.tile, -1e6, 1e6)), tz = (int)std::floor(std::clamp(cz / c.tile, -1e6, 1e6));
    const V3 ahead = (camTarget - camPos).norm();
    const float half = (float)c.tile * 0.75f;
    // how wide the camera sees, to its corners; what lies behind it is left out here, the rest is up to the renderer
    const float up = std::tan(fov * 0.5f * 0.0174533f), wide = std::sqrt(1 + up * up * (1 + (float)(fd.width * fd.width) / (float)std::max(1, fd.height * fd.height))), edge = 1 / wide, side = std::sqrt(std::max(0.0f, 1 - edge * edge));
    for (int iz = std::max(0, tz - r); iz <= std::min(c.h - 1, tz + r); iz++) for (int ix = std::max(0, tx - r); ix <= std::min(c.w - 1, tx + r); ix++) {
        const uint8_t what = c.tiles[(size_t)iz * (size_t)c.w + (size_t)ix];
        int set = what & 7;
        bool real = false;
        // where there are real pictures of the ground, they say where the woods are, and real houses stand there
        if (const int wood = streamWood((ix + 0.5) * c.tile + c.x, (iz + 0.5) * c.tile + c.z); wood >= 0) set = wood, real = true;
        if (!set) continue;
        const V3 at((float)((ix + 0.5) * c.tile + c.x - fd.origin[0]), real ? streamHeight() : c.heights[(what >> 5) & 7], (float)((iz + 0.5) * c.tile + c.z - fd.origin[1]));
        const V3 d = at - camPos;
        const float flat = std::sqrt(d.x * d.x + d.z * d.z);
        if (flat > c.reach) continue;
        const float far2 = d.len();
        if (far2 > half * 2) {
            const float along = d.x * ahead.x + d.y * ahead.y + d.z * ahead.z, across = std::sqrt(std::max(0.0f, far2 * far2 - along * along));
            if (across * edge - along * side > half) {
                if (!c.shadow || far2 > 700) continue;                           // near ones may throw a shadow into the picture
            }
        }
        // both versions where one takes over from the other, and all of it thins out at the end: nothing jumps into the picture
        const bool two = !c.beyond[set].empty(), ends = far2 + half * 1.1f > c.reach * 0.86f;
        for (int version = 0; version < 2; version++) {
        const bool close = version == 0;
        if (close ? two && far2 - half * 1.1f > c.nearTo : !two || far2 + half * 1.1f < c.nearTo * 0.86f) continue;
        const bool meets = two && far2 + half * 1.1f > c.nearTo * 0.86f && far2 - half * 1.1f < c.nearTo;
        const std::vector<Cover::Kind>& all = close ? c.close[set] : c.beyond[set];
        if (all.empty()) continue;
        const uint32_t hash = mixed((uint32_t)ix, (uint32_t)iz);
        const Cover::Kind& kind = all[hash % all.size()];
        const ModelAsset* m = model(kind.model);
        if (!m) continue;
        const M4 place = M4::translate(at) * M4::rotate(V3(0, 90.0f * (float)((what >> 3) & 3), 0));
        for (size_t ni = 0; ni < m->nodes.size(); ni++) {
            const ModelNode& node = m->nodes[ni];
            if (node.group < 0 || node.group >= (int)m->groups.size()) continue;
            for (const ModelPrim& p : m->groups[(size_t)node.group]) {
                Item3D it{p.mesh, place * kind.nodes[ni], Color{1, 1, 1, 1}};
                it.mat = p.mat >= 0 && p.mat < (int)matList.size() ? matList[(size_t)p.mat] : Material();
                it.color = it.mat.base;
                it.mat.emissive.r *= coverGlow; it.mat.emissive.g *= coverGlow; it.mat.emissive.b *= coverGlow;
                it.castShadow = c.shadow && far2 < 700;
                if (meets) (close ? it.to : it.from) = c.nearTo;
                if (ends && !(close && meets)) it.to = c.reach;
                it.id = (1ull << 62) | ((uint64_t)(uint32_t)ix << 36) | ((uint64_t)((uint32_t)iz & 0xffffffu) << 12) | (uint64_t)(version << 11) | (ni * 32 + (size_t)(&p - m->groups[(size_t)node.group].data()) + 1);
                fd.items.push_back(it);
            }
        }
        }
    }
}

}  // namespace vxe
