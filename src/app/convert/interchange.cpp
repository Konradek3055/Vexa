#include "interchange.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

#include "../../core/json.h"
#include "../../core/png.h"
#include "../../engine/engine.h"

namespace vxe::convert {

namespace {
bool isPng(const Bytes& b) { return b.size() > 8 && !std::memcmp(b.data(), "\x89PNG", 4); }
bool isJpeg(const Bytes& b) { return b.size() > 3 && b[0] == 0xFF && b[1] == 0xD8; }
}  // namespace

int addImage(Model& m, const std::string& name, const Bytes& file) {
    if (file.empty()) return -1;
    for (size_t i = 0; i < m.images.size(); i++) if (m.images[i].name == name && m.images[i].data.size() == file.size()) return (int)i;
    Image im;
    im.name = name;
    if (isPng(file) || isJpeg(file)) im.data = file;
    else {
        TextureData t;
        std::string e;
        if (!assets::decodeImage(file, t, e)) { m.notes.push_back("picture " + name + ": " + e); return -1; }
        bool alpha = false;
        for (size_t i = 3; i < t.rgba.size() && !alpha; i += 4) alpha = t.rgba[i] < 255;
        const std::string png = pngBytes(t.w, t.h, t.rgba.data(), false, alpha);
        im.data.assign(png.begin(), png.end());
    }
    m.images.push_back(std::move(im));
    return (int)m.images.size() - 1;
}

int metalRough(Model& m, int metal, int mc, int rough, int rc, bool invert) {
    if (metal < 0 && rough < 0) return -1;
    if (metal == rough && mc == 2 && rc == 1 && !invert) return metal;
    TextureData a, b;
    std::string e;
    const bool ha = metal >= 0 && assets::decodeImage(m.images[(size_t)metal].data, a, e), hb = rough >= 0 && assets::decodeImage(m.images[(size_t)rough].data, b, e);
    if (!ha && !hb) return -1;
    const int w = std::min(4096, std::max(ha ? a.w : 1, hb ? b.w : 1)), h = std::min(4096, std::max(ha ? a.h : 1, hb ? b.h : 1));
    const std::string name = "metal-rough " + std::to_string(metal) + " " + std::to_string(rough);
    for (size_t i = 0; i < m.images.size(); i++) if (m.images[i].name == name) return (int)i;
    std::vector<uint8_t> px((size_t)w * (size_t)h * 4, 255);
    const auto at = [&](const TextureData& t, int x, int y, int c) { return t.rgba[((size_t)(y * t.h / h) * (size_t)t.w + (size_t)(x * t.w / w)) * 4 + (size_t)c]; };
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        uint8_t* p = &px[((size_t)y * (size_t)w + (size_t)x) * 4];
        p[0] = 255;
        p[1] = hb ? (uint8_t)(invert ? 255 - at(b, x, y, rc) : at(b, x, y, rc)) : 255;
        p[2] = ha ? at(a, x, y, mc) : 255;
    }
    const std::string png = pngBytes(w, h, px.data());
    m.images.push_back({name, Bytes(png.begin(), png.end()), ""});
    return (int)m.images.size() - 1;
}

void needNormals(Part& p) {
    const size_t n = p.pos.size() / 3;
    if (p.normal.size() == p.pos.size()) return;
    p.normal.assign(n * 3, 0);
    for (size_t i = 0; i + 2 < p.index.size(); i += 3) {
        const uint32_t k[3] = {p.index[i], p.index[i + 1], p.index[i + 2]};
        const auto at = [&](int c) { const float* q = &p.pos[(size_t)k[c] * 3]; return V3(q[0], q[1], q[2]); };
        const V3 f = (at(1) - at(0)).cross(at(2) - at(0));
        for (uint32_t c : k) { p.normal[(size_t)c * 3] += f.x; p.normal[(size_t)c * 3 + 1] += f.y; p.normal[(size_t)c * 3 + 2] += f.z; }
    }
    for (size_t i = 0; i < n; i++) { float* q = &p.normal[i * 3]; const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]); if (l > 1e-20f) for (int c = 0; c < 3; c++) q[c] /= l; else q[1] = 1; }
}

void weld(Part& p) {
    const size_t n = p.pos.size() / 3;
    const bool uv = p.uv.size() == n * 2, nr = p.normal.size() == n * 3, sk = p.weights.size() == n * 4 && p.joints.size() == n * 4;
    if (!n) return;
    struct Key { uint32_t v[16]; bool operator==(const Key& o) const { return !std::memcmp(v, o.v, sizeof v); } };
    struct Hash { size_t operator()(const Key& k) const { uint64_t h = 1469598103934665603ull; for (uint32_t x : k.v) h = (h ^ x) * 1099511628211ull, h ^= h >> 29; return (size_t)h; } };
    std::unordered_map<Key, uint32_t, Hash> have;
    have.reserve(n);
    Part o;
    o.material = p.material;
    std::vector<uint32_t> to(n);
    for (size_t i = 0; i < n; i++) {
        Key k{};
        std::memcpy(k.v, &p.pos[i * 3], 12);
        if (nr) std::memcpy(k.v + 3, &p.normal[i * 3], 12);
        if (uv) std::memcpy(k.v + 6, &p.uv[i * 2], 8);
        if (sk) { std::memcpy(k.v + 8, &p.joints[i * 4], 8); std::memcpy(k.v + 10, &p.weights[i * 4], 16); }
        const auto [it, fresh] = have.emplace(k, (uint32_t)(o.pos.size() / 3));
        to[i] = it->second;
        if (!fresh) continue;
        o.pos.insert(o.pos.end(), &p.pos[i * 3], &p.pos[i * 3] + 3);
        if (nr) o.normal.insert(o.normal.end(), &p.normal[i * 3], &p.normal[i * 3] + 3);
        if (uv) o.uv.insert(o.uv.end(), &p.uv[i * 2], &p.uv[i * 2] + 2);
        if (sk) { o.joints.insert(o.joints.end(), &p.joints[i * 4], &p.joints[i * 4] + 4); o.weights.insert(o.weights.end(), &p.weights[i * 4], &p.weights[i * 4] + 4); }
    }
    o.index.reserve(p.index.size());
    for (size_t i = 0; i + 2 < p.index.size(); i += 3) {
        const uint32_t a = to[p.index[i]], b = to[p.index[i + 1]], c = to[p.index[i + 2]];
        if (a != b && b != c && a != c) { o.index.push_back(a); o.index.push_back(b); o.index.push_back(c); }
    }
    p = std::move(o);
}

Bytes writeGlb(const Model& m) {
    Json j = Json::object();
    Bytes bin;
    Json views = Json::array(), accessors = Json::array();
    const auto view = [&](const void* d, size_t n, int target) {
        while (bin.size() % 4) bin.push_back(0);
        Json v = Json::object();
        v.set("buffer", 0); v.set("byteOffset", (double)bin.size()); v.set("byteLength", (double)n);
        if (target) v.set("target", target);
        bin.insert(bin.end(), (const uint8_t*)d, (const uint8_t*)d + n);
        views.push(v);
        return (int)views.size() - 1;
    };
    const auto accessor = [&](const void* d, size_t bytes, size_t count, int type, const char* shape, int target, const float* lo = nullptr, const float* hi = nullptr, int dims = 0) {
        Json a = Json::object();
        a.set("bufferView", view(d, bytes, target)); a.set("componentType", type); a.set("count", (double)count); a.set("type", shape);
        if (lo) { Json l = Json::array(), h = Json::array(); for (int i = 0; i < dims; i++) { l.push((double)lo[i]); h.push((double)hi[i]); } a.set("min", l); a.set("max", h); }
        accessors.push(a);
        return (int)accessors.size() - 1;
    };
    const auto floats = [](const float* f, int n) { Json a = Json::array(); for (int i = 0; i < n; i++) a.push((double)f[i]); return a; };
    Json asset = Json::object();
    asset.set("version", "2.0"); asset.set("generator", "Vexa");
    j.set("asset", asset);
    // ---- pictures and materials
    Json images = Json::array(), textures = Json::array(), materials = Json::array(), used = Json::array();
    for (size_t i = 0; i < m.images.size(); i++) {
        Json im = Json::object(), t = Json::object();
        im.set("name", m.images[i].name);
        if (!m.images[i].file.empty()) {
            std::string u;
            for (unsigned char c : m.images[i].file) { char t[4]; if (std::isalnum(c) || strchr("-_./", c)) u += (char)c; else { snprintf(t, sizeof t, "%%%02X", c); u += t; } }
            im.set("uri", u);
        } else {
            im.set("mimeType", isPng(m.images[i].data) ? "image/png" : "image/jpeg");
            im.set("bufferView", view(m.images[i].data.data(), m.images[i].data.size(), 0));
        }
        images.push(im);
        t.set("source", (double)i);
        textures.push(t);
    }
    bool strength = false, coat = false, sheen = false, through = false, glass = false;
    for (const Material& a : m.materials) {
        Json o = Json::object(), p = Json::object(), ex = Json::object();
        const auto tex = [&](Json& to, const char* key, int t, float scale = 1) { if (t < 0) return; Json x = Json::object(); x.set("index", t); if (scale != 1) x.set("scale", (double)scale); to.set(key, x); };
        o.set("name", a.name);
        p.set("baseColorFactor", floats(a.base, 4)); p.set("metallicFactor", (double)a.metal); p.set("roughnessFactor", (double)a.rough);
        tex(p, "baseColorTexture", a.baseTex); tex(p, "metallicRoughnessTexture", a.metalRoughTex);
        o.set("pbrMetallicRoughness", p);
        tex(o, "normalTexture", a.normalTex, a.normalScale); tex(o, "occlusionTexture", a.occlusionTex); tex(o, "emissiveTexture", a.emissiveTex);
        o.set("emissiveFactor", floats(a.emissive, 3));
        if (a.alpha) o.set("alphaMode", a.alpha == 1 ? "MASK" : "BLEND");
        if (a.alpha == 1) o.set("alphaCutoff", (double)a.cutoff);
        if (a.twoSided) o.set("doubleSided", true);
        const auto more = [&](const char* n, const char* key, Json v) { Json x = Json::object(); x.set(key, std::move(v)); ex.set(n, x); };
        if (a.emissivePower > 1) { more("KHR_materials_emissive_strength", "emissiveStrength", (double)a.emissivePower); strength = true; }
        if (a.coat > 0) { more("KHR_materials_clearcoat", "clearcoatFactor", (double)a.coat); coat = true; }
        if (a.sheen > 0) { const float s[3] = {a.sheen, a.sheen, a.sheen}; more("KHR_materials_sheen", "sheenColorFactor", floats(s, 3)); sheen = true; }
        if (a.through > 0) { more("KHR_materials_diffuse_transmission", "diffuseTransmissionFactor", (double)a.through); through = true; }
        if (a.glass > 0) {
            more("KHR_materials_transmission", "transmissionFactor", (double)a.glass);
            more("KHR_materials_ior", "ior", (double)a.bend);
            if (a.bend > 1.001f) more("KHR_materials_volume", "thicknessFactor", 1.0);
            glass = true;
        }
        if (ex.size()) o.set("extensions", ex);
        materials.push(o);
    }
    if (glass) for (const char* n : {"KHR_materials_transmission", "KHR_materials_ior", "KHR_materials_volume"}) used.push(n);
    if (strength) used.push("KHR_materials_emissive_strength");
    if (coat) used.push("KHR_materials_clearcoat");
    if (sheen) used.push("KHR_materials_sheen");
    if (through) used.push("KHR_materials_diffuse_transmission");
    // ---- meshes
    Json meshes = Json::array();
    std::vector<int> meshAt(m.meshes.size(), -1);
    for (size_t mi = 0; mi < m.meshes.size(); mi++) {
        Json o = Json::object(), prims = Json::array();
        for (const Part& p : m.meshes[mi].parts) {
            const size_t n = p.pos.size() / 3;
            if (!n || p.index.empty()) continue;
            float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
            for (size_t i = 0; i < n * 3; i++) { lo[i % 3] = std::min(lo[i % 3], p.pos[i]); hi[i % 3] = std::max(hi[i % 3], p.pos[i]); }
            Json at = Json::object(), q = Json::object();
            at.set("POSITION", accessor(p.pos.data(), n * 12, n, 5126, "VEC3", 34962, lo, hi, 3));
            if (p.normal.size() == n * 3) at.set("NORMAL", accessor(p.normal.data(), n * 12, n, 5126, "VEC3", 34962));
            if (p.uv.size() == n * 2) at.set("TEXCOORD_0", accessor(p.uv.data(), n * 8, n, 5126, "VEC2", 34962));
            if (p.joints.size() == n * 4 && p.weights.size() == n * 4) { at.set("JOINTS_0", accessor(p.joints.data(), n * 8, n, 5123, "VEC4", 34962)); at.set("WEIGHTS_0", accessor(p.weights.data(), n * 16, n, 5126, "VEC4", 34962)); }
            q.set("attributes", at);
            q.set("indices", accessor(p.index.data(), p.index.size() * 4, p.index.size(), 5125, "SCALAR", 34963));
            if (p.material >= 0 && p.material < (int)m.materials.size()) q.set("material", p.material);
            prims.push(q);
        }
        if (!prims.size()) continue;
        o.set("name", m.meshes[mi].name); o.set("primitives", prims);
        meshAt[mi] = (int)meshes.size();
        meshes.push(o);
    }
    // ---- nodes
    Json nodes = Json::array(), roots = Json::array();
    std::vector<Json> kids(m.nodes.size(), Json::array());
    for (size_t i = 0; i < m.nodes.size(); i++) if (const int p = m.nodes[i].parent; p >= 0 && p < (int)m.nodes.size()) kids[(size_t)p].push((double)i); else roots.push((double)i);
    for (size_t i = 0; i < m.nodes.size(); i++) {
        const Node& n = m.nodes[i];
        Json o = Json::object();
        o.set("name", n.name);
        const float t[3] = {n.t.x, n.t.y, n.t.z}, r[4] = {n.r.x, n.r.y, n.r.z, n.r.w}, s[3] = {n.s.x, n.s.y, n.s.z};
        o.set("translation", floats(t, 3)); o.set("rotation", floats(r, 4)); o.set("scale", floats(s, 3));
        if (kids[i].size()) o.set("children", kids[i]);
        if (n.mesh >= 0 && n.mesh < (int)meshAt.size() && meshAt[(size_t)n.mesh] >= 0) { o.set("mesh", meshAt[(size_t)n.mesh]); if (n.skin >= 0) o.set("skin", n.skin); }
        nodes.push(o);
    }
    Json skins = Json::array(), anims = Json::array();
    for (const Skin& s : m.skins) {
        Json o = Json::object(), js = Json::array();
        for (int k : s.joints) js.push(k);
        std::vector<float> b;
        for (const M4& x : s.inverseBind) b.insert(b.end(), x.m, x.m + 16);
        o.set("joints", js); o.set("inverseBindMatrices", accessor(b.data(), b.size() * 4, s.inverseBind.size(), 5126, "MAT4", 0));
        skins.push(o);
    }
    for (const Animation& a : m.animations) {
        Json o = Json::object(), ch = Json::array(), sm = Json::array();
        for (const Channel& c : a.channels) {
            if (c.times.empty()) continue;
            Json s = Json::object(), k = Json::object(), to = Json::object();
            const float lo = c.times.front(), hi = c.times.back();
            s.set("input", accessor(c.times.data(), c.times.size() * 4, c.times.size(), 5126, "SCALAR", 0, &lo, &hi, 1));
            s.set("output", accessor(c.values.data(), c.values.size() * 4, c.times.size(), 5126, c.path == 1 ? "VEC4" : "VEC3", 0));
            s.set("interpolation", "LINEAR");
            to.set("node", c.node); to.set("path", c.path == 0 ? "translation" : c.path == 1 ? "rotation" : "scale");
            k.set("sampler", (double)sm.size()); k.set("target", to);
            sm.push(s); ch.push(k);
        }
        if (!ch.size()) continue;
        o.set("name", a.name); o.set("channels", ch); o.set("samplers", sm);
        anims.push(o);
    }
    Json scene = Json::object(), scenes = Json::array(), buffers = Json::array(), buffer = Json::object();
    scene.set("nodes", roots); scenes.push(scene);
    while (bin.size() % 4) bin.push_back(0);
    buffer.set("byteLength", (double)bin.size()); buffers.push(buffer);
    j.set("scene", 0); j.set("scenes", scenes);
    const std::pair<const char*, const Json*> all[] = {{"nodes", &nodes}, {"meshes", &meshes}, {"materials", &materials}, {"textures", &textures}, {"images", &images}, {"skins", &skins}, {"animations", &anims},
                                                       {"accessors", &accessors}, {"bufferViews", &views}, {"extensionsUsed", &used}};
    for (auto& [k, v] : all) if (v->size()) j.set(k, *v);
    if (!bin.empty()) j.set("buffers", buffers);
    std::string text = j.dump();
    while (text.size() % 4) text += ' ';
    Bytes out;
    const auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; i++) out.push_back((uint8_t)(v >> (8 * i))); };
    out.reserve(28 + text.size() + bin.size());
    u32(0x46546C67); u32(2); u32((uint32_t)(12 + 8 + text.size() + (bin.empty() ? 0 : 8 + bin.size())));
    u32((uint32_t)text.size()); u32(0x4E4F534A); out.insert(out.end(), text.begin(), text.end());
    if (!bin.empty()) { u32((uint32_t)bin.size()); u32(0x004E4942); out.insert(out.end(), bin.begin(), bin.end()); }
    return out;
}

}  // namespace vxe::convert
