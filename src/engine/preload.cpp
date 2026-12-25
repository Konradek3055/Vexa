#include "preload.h"

#include <algorithm>
#include <cstring>
#include <functional>
#include <set>
#include <unordered_map>

#include "../core/parallel.h"

namespace vxe {

static uint64_t numberOf(const uint8_t* p, size_t n) {
    uint64_t h = 1469598103934665603ull;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) { uint64_t v; std::memcpy(&v, p + i, 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
    for (; i < n; i++) h = (h ^ p[i]) * 1099511628211ull;
    return h;
}

/** The same picture in many models lies in the memory once: the bark of a tree, the wall of a house. `fresh`: nobody had it yet. */
static std::shared_ptr<const TextureData> shared(TextureData&& t, uint64_t what, bool& fresh) {
    static std::mutex lock;
    static std::unordered_multimap<uint64_t, std::weak_ptr<const TextureData>> all;
    const std::lock_guard<std::mutex> l(lock);
    const auto [a, b] = all.equal_range(what);
    for (auto i = a; i != b;) {
        const auto had = i->second.lock();
        if (!had) { i = all.erase(i); continue; }
        if (had->w == t.w && had->h == t.h && had->srgb == t.srgb && had->deep == t.deep && had->nearest == t.nearest && had->rgba == t.rgba) { fresh = false; return had; }
        ++i;
    }
    auto mine = std::make_shared<const TextureData>(std::move(t));
    all.emplace(what, mine);
    fresh = true;
    return mine;
}

namespace {
struct KeptModels {
    struct Kept { uint64_t what; size_t size; std::string name, id; std::shared_ptr<const ReadModel> m; uint64_t used; };
    std::mutex lock;
    std::vector<Kept> kept;
    uint64_t clock = 0;
} known;
}

std::shared_ptr<const ReadModel> readModel(const std::string& name, const AssetReader& read, std::string& err) {
    const std::string id = read.id(name);
    if (!id.empty()) { const std::lock_guard<std::mutex> l(known.lock); for (auto& k : known.kept) if (k.id == id && k.name == name) { k.used = ++known.clock; return k.m; } }
    std::vector<uint8_t> bytes;
    if (!read || !read(name, bytes)) { err = NO_FILE; return nullptr; }
    auto m = readModel(name, bytes, read, err);
    if (m && !id.empty()) { const std::lock_guard<std::mutex> l(known.lock); for (auto& k : known.kept) if (k.m == m) k.id = id; }
    return m;
}

std::shared_ptr<const ReadModel> readModel(const std::string& name, const std::vector<uint8_t>& bytes, const AssetReader& read, std::string& err) {
#ifdef __ANDROID__
    const size_t most = 128u << 20;
#else
    const size_t most = (size_t)1536 << 20;
#endif
    const uint64_t h = numberOf(bytes.data(), bytes.size());
    { const std::lock_guard<std::mutex> l(known.lock); for (auto& k : known.kept) if (k.what == h && k.size == bytes.size() && k.name == name) { k.used = ++known.clock; return k.m; } }
    auto m = std::make_shared<ReadModel>();
    bool outside = false;                   // it takes more from other files, which may change on their own
    assets::Sink sink;
    sink.addMesh = [&](MeshData&& d) { m->bytes += d.verts.size() * 4 + d.idx.size() * 4 + d.skin.size() * 4; m->meshes.push_back(std::move(d)); return (int)m->meshes.size() - 1; };
    sink.addMaterial = [&](const Material& x) { m->materials.push_back(x); return (int)m->materials.size() - 1; };
    sink.texture = [&](const std::string& n, bool srgb) { m->pictures.push_back({n, srgb, false, nullptr, 0}); return (int)m->pictures.size() - 1; };
    sink.addTexture = [&](const std::string& key, TextureData&& t) {
        const uint64_t what = numberOf(t.rgba.data(), t.rgba.size());
        const std::string name = key;                              // `key` may lie in the very picture that is given away below
        const bool srgb = t.srgb;
        const size_t size = t.rgba.size();
        bool fresh = true;
        auto data = shared(std::move(t), what, fresh);
        if (fresh) m->bytes += size;
        m->pictures.push_back({name, srgb, true, std::move(data), what});
        return (int)m->pictures.size() - 1;
    };
    const AssetReader rd = [&](const std::string& n, std::vector<uint8_t>& o) { outside = true; return read(n, o); };
    const bool ok = assets::ext(name) == "obj" ? assets::loadObj(name, bytes, rd, sink, m->model, err) : assets::loadGltf(name, bytes, rd, sink, m->model, err);
    if (!ok) return nullptr;
    if (outside) return m;
    const std::lock_guard<std::mutex> l(known.lock);
    known.kept.push_back({h, bytes.size(), name, "", m, ++known.clock});
    // what a scene or a game uses costs nothing more here: only the rest is limited
    for (;;) {
        size_t total = 0, old = known.kept.size();
        for (size_t i = 0; i < known.kept.size(); i++) if (known.kept[i].m.use_count() < 2) { total += known.kept[i].m->bytes; if (old == known.kept.size() || known.kept[i].used < known.kept[old].used) old = i; }
        if (total <= most || old == known.kept.size()) break;
        known.kept.erase(known.kept.begin() + (std::ptrdiff_t)old);
    }
    return m;
}

std::set<std::string> usedMaterials(const Json& project) {
    std::set<std::string> used, open;
    for (const auto& [n, m] : project["materials"].fields()) open.insert(n);
    if (open.empty()) return used;
    const std::function<void(const Json&, bool)> go = [&](const Json& j, bool code) {
        if (j.isStr()) {
            if (code) { for (auto it = open.begin(); it != open.end();) if (j.str().find(*it) != std::string::npos) { used.insert(*it); it = open.erase(it); } else ++it; }
            else if (open.count(j.str())) { used.insert(j.str()); open.erase(j.str()); }
        } else if (j.isArr()) for (const Json& x : j.items()) go(x, code);
        else if (j.isObj()) for (const auto& [k, x] : j.fields()) go(x, code);
    };
    for (const char* k : {"scenes", "prefabs", "animators", "film", "films"}) go(project[k], false);
    for (const char* k : {"scripts", "graphs"}) go(project[k], true);
    return used;
}

void preload(const Json& project, const std::string& scene, const AssetReader& read, Progress& p) {
    std::set<std::string> models, pictures;
    const auto take = [&](const Json& e) {
        if (const std::string m = e["model"].str(); !m.empty() && assets::ext(m) != "terrain") models.insert(m);
        for (const char* k : {"texture", "normal_map", "height_map", "surface_map"}) if (const std::string t = e[k].str(); t.find('.') != std::string::npos) pictures.insert(t);
    };
    for (const Json& e : project["scenes"][scene]["entities"].items()) take(e);
    for (const std::string& n : usedMaterials(project)) take(project["materials"][n]);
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
            if (!assets::safeName(name)) {}
            else if (kind == 1) p.keep(readModel(name, read, e));
            else if (kind == 0) { TextureData t; if (assets::readImage(name, read, t, e)) p.keep(t.rgba); }
            else if (read(name, b)) keptPanorama(b, name, e);
        } catch (std::exception&) {}                                               // the engine will ask for it again and say what is wrong
        p.done++;
    });
}

}  // namespace vxe
