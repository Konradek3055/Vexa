#include "preload.h"

#include <algorithm>
#include <cstring>
#include <set>

#include "../core/parallel.h"

namespace vxe {

std::shared_ptr<const ReadModel> readModel(const std::string& name, const std::vector<uint8_t>& bytes, const AssetReader& read, std::string& err) {
    struct Kept { uint64_t what; size_t size; std::string name; std::shared_ptr<const ReadModel> m; uint64_t used; };
    static std::mutex lock;
    static std::vector<Kept> kept;
    static uint64_t clock = 0;
    static size_t total = 0;
#ifdef __ANDROID__
    const size_t most = 128u << 20;
#else
    const size_t most = (size_t)1536 << 20;
#endif
    uint64_t h = 1469598103934665603ull;
    size_t i = 0;
    for (; i + 8 <= bytes.size(); i += 8) { uint64_t v; std::memcpy(&v, &bytes[i], 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
    for (; i < bytes.size(); i++) h = (h ^ bytes[i]) * 1099511628211ull;
    { const std::lock_guard<std::mutex> l(lock); for (Kept& k : kept) if (k.what == h && k.size == bytes.size() && k.name == name) { k.used = ++clock; return k.m; } }
    auto m = std::make_shared<ReadModel>();
    bool outside = false;                   // it takes more from other files, which may change on their own
    assets::Sink sink;
    sink.addMesh = [&](MeshData&& d) { m->bytes += d.verts.size() * 4 + d.idx.size() * 4 + d.skin.size() * 4; m->meshes.push_back(std::move(d)); return (int)m->meshes.size() - 1; };
    sink.addMaterial = [&](const Material& x) { m->materials.push_back(x); return (int)m->materials.size() - 1; };
    sink.texture = [&](const std::string& n, bool srgb) { m->pictures.push_back({n, srgb, false, {}}); return (int)m->pictures.size() - 1; };
    sink.addTexture = [&](const std::string& key, TextureData&& t) { m->bytes += t.rgba.size(); m->pictures.push_back({key, t.srgb, true, std::move(t)}); return (int)m->pictures.size() - 1; };
    const AssetReader rd = [&](const std::string& n, std::vector<uint8_t>& o) { outside = true; return read(n, o); };
    const bool ok = assets::ext(name) == "obj" ? assets::loadObj(name, bytes, rd, sink, m->model, err) : assets::loadGltf(name, bytes, rd, sink, m->model, err);
    if (!ok) return nullptr;
    if (outside || m->bytes > most / 2) return m;
    const std::lock_guard<std::mutex> l(lock);
    total += m->bytes;
    kept.push_back({h, bytes.size(), name, m, ++clock});
    while (total > most && kept.size() > 1) { const auto old = std::min_element(kept.begin(), kept.end(), [](const Kept& a, const Kept& b) { return a.used < b.used; }); total -= old->m->bytes; kept.erase(old); }
    return m;
}

void preload(const Json& project, const std::string& scene, const AssetReader& read, Progress& p) {
    std::set<std::string> models, pictures;
    const auto take = [&](const Json& e) {
        if (const std::string m = e["model"].str(); !m.empty() && assets::ext(m) != "terrain") models.insert(m);
        for (const char* k : {"texture", "normal_map", "height_map"}) if (const std::string t = e[k].str(); t.find('.') != std::string::npos) pictures.insert(t);
    };
    for (const Json& e : project["scenes"][scene]["entities"].items()) take(e);
    for (const auto& [n, m] : project["materials"].fields()) take(m);
    const Json& inside = project["assets"];
    std::vector<std::pair<std::string, int>> work;                                 // 0 a picture, 1 a model, 2 a sky; the slow ones first
    if (const std::string sky = project["scenes"][scene]["environment"]["sky_picture"].str(); !sky.empty() && !inside.has(sky)) work.push_back({sky, 2});
    for (const std::string& m : models) if (!inside.has(m)) work.push_back({m, 1});
    for (const std::string& t : pictures) if (!inside.has(t)) work.push_back({t, 0});
    p.total = (int)work.size();
    parallelFor(work.size(), [&](size_t i) {
        if (p.stop) return;
        const auto& [name, kind] = work[i];
        p.now(name);
        std::vector<uint8_t> b;
        std::string e;
        try {
            if (assets::safeName(name) && read(name, b)) { if (kind == 1) readModel(name, b, read, e); else if (kind == 2) keptPanorama(b, name, e); else { TextureData t; assets::decodeImage(b, t, e); } }
        } catch (std::exception&) {}                                               // the engine will ask for it again and say what is wrong
        p.done++;
    });
}

}  // namespace vxe
