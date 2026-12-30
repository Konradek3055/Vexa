// Import of assets: images (stb_image), glTF 2.0 / GLB (cgltf) with skinning and animations, OBJ + MTL.
#include "assets.h"

#include "../core/parallel.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <unordered_map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <utility>

#ifndef _WIN32
#include <sys/mman.h>
#include <unistd.h>
#endif

#include "engine.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_MAX_DIMENSIONS 16384
#include "../../third_party/stb_image.h"

#define CGLTF_IMPLEMENTATION
#include "../../third_party/cgltf.h"

namespace vxe {
namespace assets {

bool safeName(const std::string& n) {
    if (n.empty() || n.size() > 400) return false;
    if (n[0] == '/' || n[0] == '\\' || n.find(':') != std::string::npos) return false;
    std::string p = n;
    std::replace(p.begin(), p.end(), '\\', '/');
    size_t i = 0;
    while (i <= p.size()) {
        size_t j = p.find('/', i);
        if (j == std::string::npos) j = p.size();
        std::string part = p.substr(i, j - i);
        if (part == "..") return false;
        i = j + 1;
    }
    return true;
}

std::string dirOf(const std::string& n) {
    size_t k = n.find_last_of("/\\");
    return k == std::string::npos ? "" : n.substr(0, k + 1);
}

std::string ext(const std::string& n) {
    size_t k = n.find_last_of('.');
    std::string e = k == std::string::npos ? "" : n.substr(k + 1);
    for (auto& c : e) c = (char)std::tolower((unsigned char)c);
    return e;
}

static const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64Decode(const std::string& s) {
    int T[256];
    for (int& t : T) t = -1;
    for (int i = 0; i < 64; i++) T[(unsigned char)B64[i]] = i;
    T[(unsigned char)'-'] = 62; T[(unsigned char)'_'] = 63;
    std::string out;
    out.reserve(s.size() * 3 / 4);
    int val = 0, bits = -8;
    for (unsigned char c : s) {
        if (T[c] < 0) continue;
        val = (val << 6) + T[c];
        bits += 6;
        if (bits >= 0) { out.push_back(char((val >> bits) & 0xFF)); bits -= 8; }
    }
    return out;
}

std::string base64Encode(const uint8_t* d, size_t n) {
    std::string out;
    out.reserve((n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = d[i] << 16 | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        out += B64[(v >> 18) & 63];
        out += B64[(v >> 12) & 63];
        out += i + 1 < n ? B64[(v >> 6) & 63] : '=';
        out += i + 2 < n ? B64[v & 63] : '=';
    }
    return out;
}

static std::mutex noteLock;
static std::vector<std::string> noteList;
static std::set<std::string> noted;
void note(const std::string& s) { std::lock_guard l(noteLock); if (noted.size() < 500 && noted.insert(s).second) noteList.push_back(s); }
std::vector<std::string> takeNotes() { std::lock_guard l(noteLock); return std::exchange(noteList, {}); }

#ifdef __ANDROID__
static std::atomic<int> longestSide{4096};
#else
static std::atomic<int> longestSide{8192};
#endif
void largestPicture(int side) { longestSide = std::clamp(side, 16, 8192); }

static std::string awayFolder;
void keepPicturesIn(const std::string& folder) { awayFolder = folder; }
/** Puts pixels into a file without a name and shows them there. Nothing: they stay in the memory. */
static FarBytes away([[maybe_unused]] const void* px, [[maybe_unused]] size_t size) {
    FarBytes o;
#ifndef _WIN32
    if (awayFolder.empty() || size < 256 * 1024) return o;
    std::string name = awayFolder + "/vexa-XXXXXX";
    const int f = mkstemp(name.data());
    if (f < 0) return o;
    unlink(name.c_str());
    for (size_t done = 0; done < size;) {
        const ssize_t n = write(f, (const char*)px + done, std::min(size - done, (size_t)8 << 20));
        if (n <= 0) { close(f); return o; }                  // no room there
        done += (size_t)n;
    }
    void* at = mmap(nullptr, size, PROT_READ, MAP_SHARED, f, 0);
    close(f);
    if (at == MAP_FAILED) return o;
    o.at = at; o.size = size;
    o.file = std::shared_ptr<void>(at, [size](void* p) { munmap(p, size); });
#endif
    return o;
}

static bool decodeAnew(const std::vector<uint8_t>& bytes, TextureData& out, std::string& err) {
    int w, h, n;
    if (stbi_info_from_memory(bytes.data(), (int)bytes.size(), &w, &h, &n) && (int64_t)w * h > 200'000'000) { err = "the image is too large: " + std::to_string(w) + " x " + std::to_string(h); return false; }
    unsigned char* px = stbi_load_from_memory(bytes.data(), (int)bytes.size(), &w, &h, &n, 4);
    if (!px) { err = std::string("the image cannot be read: ") + stbi_failure_reason(); return false; }
    // what is too large for the card is made smaller, and it is said
    const int maxSide = longestSide;
    if (w > maxSide || h > maxSide) {
        int nw = w, nh = h;
        while (nw > maxSide || nh > maxSide) { nw /= 2; nh /= 2; }
        std::vector<uint8_t> small((size_t)nw * nh * 4);
        for (int y = 0; y < nh; y++)                             // the average of all the points that become one
            for (int x = 0; x < nw; x++) {
                const int x0 = (int)((int64_t)x * w / nw), x1 = std::max(x0 + 1, (int)((int64_t)(x + 1) * w / nw)), y0 = (int)((int64_t)y * h / nh), y1 = std::max(y0 + 1, (int)((int64_t)(y + 1) * h / nh));
                uint32_t s[4] = {};
                for (int b = y0; b < y1; b++) for (int a = x0; a < x1; a++) for (int c = 0; c < 4; c++) s[c] += px[((size_t)b * w + a) * 4 + c];
                const uint32_t count = (uint32_t)((x1 - x0) * (y1 - y0));
                for (int c = 0; c < 4; c++) small[((size_t)y * nw + x) * 4 + c] = (uint8_t)((s[c] + count / 2) / count);
            }
        note("A picture of " + std::to_string(w) + " x " + std::to_string(h) + " points is larger than " + std::to_string(maxSide) + ": it was made " + std::to_string(nw) + " x " + std::to_string(nh));
        if (FarBytes far = away(small.data(), small.size()); far.at) out.rgba = Block<uint8_t>(std::move(far));
        else out.rgba = std::move(small);
        w = nw; h = nh;
    } else if (FarBytes far = away(px, (size_t)w * (size_t)h * 4); far.at) out.rgba = Block<uint8_t>(std::move(far));
    else out.rgba.assign(px, px + (size_t)w * h * 4);
    stbi_image_free(px);
    out.w = w; out.h = h;
    return true;
}

/** Pictures that were unpacked a moment ago are kept, with their number, so that they are not brought to the card again: the editor reads the same ones again whenever a game starts or a step is undone. */
namespace {
struct KeptPictures {
    struct Kept { TextureData t; uint64_t used; };
    std::mutex lock;
    std::map<std::pair<uint64_t, size_t>, Kept> kept;
    std::unordered_map<std::string, std::pair<uint64_t, size_t>> files;            // which one lies in a file, by its stamp
    uint64_t clock = 0;
    bool find(const std::pair<uint64_t, size_t>& key, TextureData& out) {
        const auto it = kept.find(key);
        if (it == kept.end()) return false;
        it->second.used = ++clock;
        out.rgba = it->second.t.rgba; out.w = it->second.t.w; out.h = it->second.t.h; out.version = it->second.t.version;
        return true;
    }
} pictures;
}
bool decodeImage(const std::vector<uint8_t>& bytes, TextureData& out, std::string& err, const std::string& id) {
#ifdef __ANDROID__
    const size_t most = 96u << 20;
#else
    const size_t most = 1024u << 20;
#endif
    uint64_t h = 1469598103934665603ull;
    size_t i = 0;
    for (; i + 8 <= bytes.size(); i += 8) { uint64_t v; std::memcpy(&v, &bytes[i], 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
    for (; i < bytes.size(); i++) h = (h ^ bytes[i]) * 1099511628211ull;
    const auto key = std::make_pair(h, bytes.size());
    { std::lock_guard l(pictures.lock); if (!id.empty()) pictures.files[id] = key; if (pictures.find(key, out)) return true; }
    if (!decodeAnew(bytes, out, err)) return false;
    TextureData t;
    t.rgba = out.rgba; t.w = out.w; t.h = out.h; t.version = out.version;
    std::lock_guard l(pictures.lock);
    pictures.kept.emplace(key, KeptPictures::Kept{std::move(t), ++pictures.clock});
    // only what nobody shows any more takes room of its own
    for (;;) {
        size_t total = 0;
        auto old = pictures.kept.end();
        for (auto it = pictures.kept.begin(); it != pictures.kept.end(); ++it) if (it->second.t.rgba.alone()) { total += it->second.t.rgba.near(); if (old == pictures.kept.end() || it->second.used < old->second.used) old = it; }
        if ((total <= most && pictures.kept.size() < 4096) || old == pictures.kept.end()) break;
        pictures.kept.erase(old);
    }
    return true;
}
bool readImage(const std::string& name, const AssetReader& read, TextureData& out, std::string& err) {
    const std::string id = read.id(name);
    if (!id.empty()) { std::lock_guard l(pictures.lock); if (const auto f = pictures.files.find(id); f != pictures.files.end() && pictures.find(f->second, out)) return true; }
    std::vector<uint8_t> b;
    return read && read(name, b) && decodeImage(b, out, err, id);
}

// ====================================================================== glTF

namespace {

/** Which set of texture coordinates a map uses. */
int setOf(const cgltf_texture_view& v) { return v.has_transform && v.transform.has_texcoord ? v.transform.texcoord : v.texcoord; }
/** The map that says how all of them lie on the model: the colour, or the first one there is. */
const cgltf_texture_view* leadOf(const cgltf_material& m) {
    const cgltf_texture_view* maps[] = {m.has_pbr_metallic_roughness ? &m.pbr_metallic_roughness.base_color_texture : m.has_pbr_specular_glossiness ? &m.pbr_specular_glossiness.diffuse_texture : nullptr, &m.normal_texture,
                                        m.has_pbr_metallic_roughness ? &m.pbr_metallic_roughness.metallic_roughness_texture : nullptr, &m.emissive_texture, &m.occlusion_texture};
    for (const cgltf_texture_view* v : maps) if (v && v->texture) return v;
    return nullptr;
}
/** Is this map moved, turned and scaled as that one? */
bool asLead(const cgltf_texture_view& a, const cgltf_texture_view& b) {
    const cgltf_texture_transform none = {{0, 0}, 0, {1, 1}, 0, 0}, &x = a.has_transform ? a.transform : none, &y = b.has_transform ? b.transform : none;
    return std::fabs(x.offset[0] - y.offset[0]) + std::fabs(x.offset[1] - y.offset[1]) + std::fabs(x.rotation - y.rotation) + std::fabs(x.scale[0] - y.scale[0]) + std::fabs(x.scale[1] - y.scale[1]) < 1e-4f;
}

struct ReadCtx { const AssetReader* read; std::string dir; std::vector<std::vector<uint8_t>> keep; };

cgltf_result fileRead(const cgltf_memory_options*, const cgltf_file_options* fo, const char* path, cgltf_size* size, void** data) {
    auto* c = (ReadCtx*)fo->user_data;
    std::string name = path;                             // cgltf has put the folder of the model before it
    if (!safeName(name)) return cgltf_result_file_not_found;
    std::vector<uint8_t> b;
    if (!(*c->read)(name, b)) return cgltf_result_file_not_found;
    void* p = std::malloc(b.size() ? b.size() : 1);
    if (!b.empty()) std::memcpy(p, b.data(), b.size());
    *size = b.size();
    *data = p;
    return cgltf_result_success;
}

void fileRelease(const cgltf_memory_options*, const cgltf_file_options*, void* data, cgltf_size) { std::free(data); }

std::string uriDecode(const char* u) {
    std::string s;
    for (const char* p = u; *p; p++) {
        if (*p == '%' && p[1] && p[2]) { s += (char)std::stoi(std::string(p + 1, 2), nullptr, 16); p += 2; }
        else s += *p;
    }
    return s;
}

}  // namespace

bool loadGltf(const std::string& name, const std::vector<uint8_t>& bytes, const AssetReader& read, Sink& sink, ModelAsset& out, std::string& err) {
    ReadCtx ctx{&read, dirOf(name), {}};
    cgltf_options opt{};
    opt.file.read = fileRead;
    opt.file.release = fileRelease;
    opt.file.user_data = &ctx;
    cgltf_data* data = nullptr;
    if (cgltf_parse(&opt, bytes.data(), bytes.size(), &data) != cgltf_result_success) { err = "bad glTF file"; return false; }
    struct Free { cgltf_data* d; ~Free() { cgltf_free(d); } } freeGuard{data};
    if (cgltf_load_buffers(&opt, data, name.c_str()) != cgltf_result_success) { err = "no data (.bin) of the glTF model"; return false; }
    if (cgltf_validate(data) != cgltf_result_success) { err = "the glTF model has errors"; return false; }

    out.name = name;
    // ---- textures (images) in index order; made on first use as colour or data
    // unpacking pictures takes most of the time of a model: all cores do it together
    struct Unpacked { bool ok = false; TextureData td; };
    std::vector<Unpacked> unpacked(data->images_count);
    parallelFor(data->images_count, [&](size_t i) {
        const cgltf_image& img = data->images[i];
        std::string e;
        try {
            if (img.buffer_view) { if (const uint8_t* p = cgltf_buffer_view_data(img.buffer_view)) unpacked[i].ok = decodeAnew(std::vector<uint8_t>(p, p + img.buffer_view->size), unpacked[i].td, e); }
            else if (img.uri && !strncmp(img.uri, "data:", 5)) { const char* c = strchr(img.uri, ','); const std::string raw = base64Decode(c ? c + 1 : ""); unpacked[i].ok = decodeAnew(std::vector<uint8_t>(raw.begin(), raw.end()), unpacked[i].td, e); }
        } catch (std::exception&) { unpacked[i].ok = false; }                 // a picture too large for the memory: the model comes without it
    });
    std::map<std::pair<const cgltf_image*, bool>, int> texCache;
    auto tex = [&](const cgltf_texture_view& tv, bool srgb) -> int {
        if (!tv.texture || !tv.texture->image) return -1;
        const cgltf_image* img = tv.texture->image;
        auto key = std::make_pair(img, srgb);
        auto it = texCache.find(key);
        if (it != texCache.end()) return it->second;
        int idx = -1;
        if (img->buffer_view || (img->uri && !strncmp(img->uri, "data:", 5))) {
            if (const Unpacked& u = unpacked[(size_t)(img - data->images)]; u.ok) {
                TextureData td = u.td;
                td.srgb = srgb;
                td.steps = true;
                td.name = name + "#" + std::to_string(img - data->images) + (srgb ? "" : "L");
                idx = sink.addTexture(td.name, std::move(td));
            }
        } else if (img->uri) idx = sink.texture(ctx.dir + uriDecode(img->uri), srgb);
        if (idx >= 0 && tv.texture->sampler && tv.texture->sampler->mag_filter == 9728) { /* NEAREST – the default stays */ }
        texCache[key] = idx;
        return idx;
    };

    // ---- materials
    std::map<const cgltf_material*, int> matIdx;
    Material defMat;
    defMat.rough = 0.7f;
    int defaultMat = -1;
    for (size_t i = 0; i < data->materials_count; i++) {
        const cgltf_material& m = data->materials[i];
        Material mt;
        // a map with other texture coordinates than the first one would lie anywhere: it stays away (mostly shadows baked for a second set)
        const cgltf_texture_view* lead = leadOf(m);
        const auto map = [&](const cgltf_texture_view& v, bool srgb) {
            if (v.texture && lead && setOf(v) != setOf(*lead)) { note(name + ": a map of the material \"" + (m.name ? m.name : "?") + "\" uses a second set of texture coordinates; it was left out"); return -1; }
            if (v.texture && lead && !asLead(v, *lead)) note(name + ": the maps of the material \"" + (m.name ? m.name : "?") + "\" are scaled or moved in different ways; all follow the first one");
            return tex(v, srgb);
        };
        if (m.has_pbr_metallic_roughness) {
            auto& pb = m.pbr_metallic_roughness;
            mt.base = {pb.base_color_factor[0], pb.base_color_factor[1], pb.base_color_factor[2], pb.base_color_factor[3]};
            mt.metal = pb.metallic_factor;
            mt.rough = pb.roughness_factor;
            mt.texAlbedo = tex(pb.base_color_texture, true);
            mt.texMR = map(pb.metallic_roughness_texture, false);
        } else if (m.has_pbr_specular_glossiness) {
            auto& sg = m.pbr_specular_glossiness;
            mt.base = {sg.diffuse_factor[0], sg.diffuse_factor[1], sg.diffuse_factor[2], sg.diffuse_factor[3]};
            mt.rough = 1 - sg.glossiness_factor;
            mt.texAlbedo = tex(sg.diffuse_texture, true);
        }
        // glTF gives light, the engine keeps colours as on a screen
        for (float* c : {&mt.base.r, &mt.base.g, &mt.base.b}) *c = std::pow(std::max(*c, 0.0f), 1 / 2.2f);
        mt.texNormal = map(m.normal_texture, false);
        mt.normalScale = m.normal_texture.texture ? m.normal_texture.scale : 1;
        mt.texEmissive = map(m.emissive_texture, true);
        mt.texOcc = map(m.occlusion_texture, false);
        mt.emissive = {m.emissive_factor[0], m.emissive_factor[1], m.emissive_factor[2], 1};
        if (m.has_emissive_strength) { mt.emissive.r *= m.emissive_strength.emissive_strength; mt.emissive.g *= m.emissive_strength.emissive_strength; mt.emissive.b *= m.emissive_strength.emissive_strength; }
        mt.alpha = m.alpha_mode == cgltf_alpha_mode_blend ? 2 : m.alpha_mode == cgltf_alpha_mode_mask ? 1 : 0;
        mt.cutoff = m.alpha_cutoff;
        mt.doubleSided = m.double_sided;
        mt.unlit = m.unlit;
        if (m.has_transmission && m.transmission.transmission_factor > 0) {
            // a body with a thickness bends the light, a sheet without one does not
            mt.glass = m.transmission.transmission_factor;
            mt.bend = m.has_volume && m.volume.thickness_factor > 0 ? m.has_ior ? m.ior.ior : 1.5f : 1.0f;
            if (mt.alpha == 2 && mt.base.a > 0.98f) mt.alpha = 0;
        }
        if (m.has_clearcoat) mt.coat = m.clearcoat.clearcoat_factor;
        if (m.has_sheen) mt.velvet = std::max({m.sheen.sheen_color_factor[0], m.sheen.sheen_color_factor[1], m.sheen.sheen_color_factor[2]});
        if (m.has_diffuse_transmission) mt.thin = m.diffuse_transmission.diffuse_transmission_factor;
        else if (mt.alpha == 1 && mt.doubleSided && mt.metal < 0.3f) mt.thin = 0.4f;            // cut out and seen from both sides: leaves, mostly
        matIdx[&m] = sink.addMaterial(mt);
    }

    // ---- meshes
    out.groups.resize(data->meshes_count);
    bool anyBounds = false;
    V3 bmin(1e30f, 1e30f, 1e30f), bmax(-1e30f, -1e30f, -1e30f);
    for (size_t mi = 0; mi < data->meshes_count; mi++) {
        const cgltf_mesh& mesh = data->meshes[mi];
        for (size_t pi = 0; pi < mesh.primitives_count; pi++) {
            const cgltf_primitive& p = mesh.primitives[pi];
            if (p.type != cgltf_primitive_type_triangles) continue;
            const cgltf_accessor *pos = nullptr, *nrm = nullptr, *uv = nullptr, *joints = nullptr, *weights = nullptr, *color = nullptr;
            // one set of texture coordinates goes along: that of the colour, or of the first map there is, already moved, turned and scaled as the material says
            const cgltf_texture_view* lead = p.material ? leadOf(*p.material) : nullptr;
            const int set = lead ? setOf(*lead) : 0;
            for (size_t a = 0; a < p.attributes_count; a++) {
                auto& at = p.attributes[a];
                if (at.type == cgltf_attribute_type_position) pos = at.data;
                else if (at.type == cgltf_attribute_type_normal) nrm = at.data;
                else if (at.type == cgltf_attribute_type_texcoord && (at.index == set || (at.index == 0 && !uv))) uv = at.data;
                else if (at.type == cgltf_attribute_type_color && at.index == 0) color = at.data;
                else if (at.type == cgltf_attribute_type_joints && at.index == 0) joints = at.data;
                else if (at.type == cgltf_attribute_type_weights && at.index == 0) weights = at.data;
            }
            if (!pos) continue;
            size_t n = pos->count;
            if (n > 2'000'000) { err = "mesh too large (more than 2 million vertices)"; return false; }
            MeshData md;
            md.verts.assign(n * 8, 0.0f);
            for (size_t v = 0; v < n; v++) {
                float f[4] = {0, 0, 0, 0};
                cgltf_accessor_read_float(pos, v, f, 3);
                md.verts.own()[v * 8 + 0] = f[0]; md.verts.own()[v * 8 + 1] = f[1]; md.verts.own()[v * 8 + 2] = f[2];
                bmin = {std::min(bmin.x, f[0]), std::min(bmin.y, f[1]), std::min(bmin.z, f[2])};
                bmax = {std::max(bmax.x, f[0]), std::max(bmax.y, f[1]), std::max(bmax.z, f[2])};
                if (nrm) { cgltf_accessor_read_float(nrm, v, f, 3); md.verts.own()[v * 8 + 3] = f[0]; md.verts.own()[v * 8 + 4] = f[1]; md.verts.own()[v * 8 + 5] = f[2]; }
                if (uv) { cgltf_accessor_read_float(uv, v, f, 2); md.verts.own()[v * 8 + 6] = f[0]; md.verts.own()[v * 8 + 7] = f[1]; }
            }
            if (lead && lead->has_transform) {
                const cgltf_texture_transform& t = lead->transform;
                const float c = std::cos(t.rotation), s = std::sin(t.rotation);
                for (size_t v = 0; v < n; v++) {
                    float* q = &md.verts.own()[v * 8 + 6];
                    const float x = q[0] * t.scale[0], y = q[1] * t.scale[1];
                    q[0] = c * x + s * y + t.offset[0]; q[1] = -s * x + c * y + t.offset[1];
                }
            }
            anyBounds = true;
            if (p.indices) {
                md.idx.resize(p.indices->count);
                for (size_t i = 0; i < p.indices->count; i++) md.idx.own()[i] = (uint32_t)cgltf_accessor_read_index(p.indices, i);
            } else {
                md.idx.resize(n);
                for (size_t i = 0; i < n; i++) md.idx.own()[i] = (uint32_t)i;
            }
            if (!nrm) {
                // normals from the triangles
                for (size_t i = 0; i + 2 < md.idx.size(); i += 3) {
                    uint32_t a = md.idx[i], b = md.idx[i + 1], c = md.idx[i + 2];
                    if (a >= n || b >= n || c >= n) continue;
                    V3 A(md.verts[a * 8], md.verts[a * 8 + 1], md.verts[a * 8 + 2]), B(md.verts[b * 8], md.verts[b * 8 + 1], md.verts[b * 8 + 2]),
                        C(md.verts[c * 8], md.verts[c * 8 + 1], md.verts[c * 8 + 2]);
                    V3 fn = (B - A).cross(C - A);
                    for (uint32_t k : {a, b, c}) { md.verts.own()[k * 8 + 3] += fn.x; md.verts.own()[k * 8 + 4] += fn.y; md.verts.own()[k * 8 + 5] += fn.z; }
                }
                for (size_t v = 0; v < n; v++) {
                    V3 nn = V3(md.verts[v * 8 + 3], md.verts[v * 8 + 4], md.verts[v * 8 + 5]).norm();
                    md.verts.own()[v * 8 + 3] = nn.x; md.verts.own()[v * 8 + 4] = nn.y; md.verts.own()[v * 8 + 5] = nn.z;
                }
            }
            for (uint32_t& i : md.idx.own()) if (i >= n) i = 0;
            if (color && color->count >= n) {
                double sum[3] = {};
                for (size_t v = 0; v < n; v++) {
                    float f[4] = {1, 1, 1, 1};
                    cgltf_accessor_read_float(color, v, f, cgltf_num_components(color->type));
                    for (int c = 0; c < 3; c++) sum[c] += std::isfinite(f[c]) ? std::clamp(f[c], 0.0f, 1.0f) : 1;
                    cornerColor(&md.verts.own()[v * 8 + 3], f[0], f[1], f[2]);
                }
                if (n) md.tint = {(float)(sum[0] / (double)n), (float)(sum[1] / (double)n), (float)(sum[2] / (double)n), 1};
            }
            if (joints && weights) {
                md.skin.assign(n * 8, 0.0f);
                for (size_t v = 0; v < n; v++) {
                    cgltf_uint j[4] = {0, 0, 0, 0};
                    float w[4] = {0, 0, 0, 0};
                    cgltf_accessor_read_uint(joints, v, j, 4);
                    cgltf_accessor_read_float(weights, v, w, 4);
                    float s = w[0] + w[1] + w[2] + w[3];
                    if (s <= 1e-6f) { w[0] = 1; s = 1; }
                    for (int k = 0; k < 4; k++) { md.skin.own()[v * 8 + k] = (float)j[k]; md.skin.own()[v * 8 + 4 + k] = w[k] / s; }
                }
            }
            md.bmin = bmin; md.bmax = bmax;
            int mat = p.material ? matIdx[p.material] : (defaultMat < 0 ? (defaultMat = sink.addMaterial(defMat)) : defaultMat);
            out.groups[mi].push_back({sink.addMesh(std::move(md)), mat});
        }
    }

    // ---- nodes
    out.nodes.resize(data->nodes_count);
    for (size_t i = 0; i < data->nodes_count; i++) {
        const cgltf_node& n = data->nodes[i];
        ModelNode& o = out.nodes[i];
        o.name = n.name ? n.name : ("node" + std::to_string(i));
        o.parent = n.parent ? (int)(n.parent - data->nodes) : -1;
        if (n.has_matrix) {
            // decomposition of the matrix into T, R, S
            const float* m = n.matrix;
            o.t = {m[12], m[13], m[14]};
            V3 c0(m[0], m[1], m[2]), c1(m[4], m[5], m[6]), c2(m[8], m[9], m[10]);
            o.s = {c0.len(), c1.len(), c2.len()};
            c0 = c0 * (1 / std::max(o.s.x, 1e-8f)); c1 = c1 * (1 / std::max(o.s.y, 1e-8f)); c2 = c2 * (1 / std::max(o.s.z, 1e-8f));
            float tr = c0.x + c1.y + c2.z;
            Quat q;
            if (tr > 0) { float s = std::sqrt(tr + 1) * 2; q = {(c1.z - c2.y) / s, (c2.x - c0.z) / s, (c0.y - c1.x) / s, 0.25f * s}; }
            else if (c0.x > c1.y && c0.x > c2.z) { float s = std::sqrt(1 + c0.x - c1.y - c2.z) * 2; q = {0.25f * s, (c1.x + c0.y) / s, (c2.x + c0.z) / s, (c1.z - c2.y) / s}; }
            else if (c1.y > c2.z) { float s = std::sqrt(1 + c1.y - c0.x - c2.z) * 2; q = {(c1.x + c0.y) / s, 0.25f * s, (c2.y + c1.z) / s, (c2.x - c0.z) / s}; }
            else { float s = std::sqrt(1 + c2.z - c0.x - c1.y) * 2; q = {(c2.x + c0.z) / s, (c2.y + c1.z) / s, 0.25f * s, (c0.y - c1.x) / s}; }
            o.r = q.norm();
        } else {
            if (n.has_translation) o.t = {n.translation[0], n.translation[1], n.translation[2]};
            if (n.has_rotation) o.r = Quat(n.rotation[0], n.rotation[1], n.rotation[2], n.rotation[3]).norm();
            if (n.has_scale) o.s = {n.scale[0], n.scale[1], n.scale[2]};
        }
        o.group = n.mesh ? (int)(n.mesh - data->meshes) : -1;
        o.skin = n.skin ? (int)(n.skin - data->skins) : -1;
    }

    // ---- szkielety
    for (size_t i = 0; i < data->skins_count; i++) {
        const cgltf_skin& s = data->skins[i];
        ModelSkin sk;
        for (size_t j = 0; j < s.joints_count; j++) {
            sk.joints.push_back((int)(s.joints[j] - data->nodes));
            M4 m = M4::identity();
            if (s.inverse_bind_matrices) cgltf_accessor_read_float(s.inverse_bind_matrices, j, m.m, 16);
            sk.invBind.push_back(m);
        }
        out.skins.push_back(std::move(sk));
    }

    // ---- animacje
    for (size_t i = 0; i < data->animations_count; i++) {
        const cgltf_animation& a = data->animations[i];
        AnimClip clip;
        clip.name = a.name ? a.name : ("anim" + std::to_string(i));
        for (size_t c = 0; c < a.channels_count; c++) {
            const cgltf_animation_channel& ch = a.channels[c];
            if (!ch.target_node || !ch.sampler) continue;
            int path = ch.target_path == cgltf_animation_path_type_translation ? 0 : ch.target_path == cgltf_animation_path_type_rotation ? 1
                     : ch.target_path == cgltf_animation_path_type_scale ? 2 : -1;
            if (path < 0) continue;
            AnimChannel o;
            o.node = (int)(ch.target_node - data->nodes);
            o.path = path;
            o.interp = ch.sampler->interpolation == cgltf_interpolation_type_step ? 1 : ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline ? 2 : 0;
            const cgltf_accessor* in = ch.sampler->input;
            const cgltf_accessor* ov = ch.sampler->output;
            o.times.resize(in->count);
            for (size_t k = 0; k < in->count; k++) cgltf_accessor_read_float(in, k, &o.times[k], 1);
            int comps = path == 1 ? 4 : 3;
            o.values.resize(ov->count * comps);
            for (size_t k = 0; k < ov->count; k++) cgltf_accessor_read_float(ov, k, &o.values[k * comps], comps);
            if (!o.times.empty()) clip.duration = std::max(clip.duration, o.times.back());
            clip.ch.push_back(std::move(o));
        }
        out.clips.push_back(std::move(clip));
    }
    if (anyBounds) { out.bmin = bmin; out.bmax = bmax; }
    // Bounds in model space (with the transforms of the nodes) – computed for meshes without skinning
    {
        std::vector<M4> g(out.nodes.size());
        bool any = false;
        V3 mn(1e30f, 1e30f, 1e30f), mx(-1e30f, -1e30f, -1e30f);
        for (size_t i = 0; i < out.nodes.size(); i++) {
            M4 m = trs(out.nodes[i].t, out.nodes[i].r, out.nodes[i].s);
            g[i] = out.nodes[i].parent >= 0 && out.nodes[i].parent < (int)i ? g[out.nodes[i].parent] * m : m;
        }
        // parents may come after children – repeat until nothing changes
        for (int pass = 0; pass < 8; pass++)
            for (size_t i = 0; i < out.nodes.size(); i++) {
                M4 m = trs(out.nodes[i].t, out.nodes[i].r, out.nodes[i].s);
                g[i] = out.nodes[i].parent >= 0 ? g[out.nodes[i].parent] * m : m;
            }
        for (size_t i = 0; i < out.nodes.size(); i++) {
            const ModelNode& n = out.nodes[i];
            if (n.group < 0) continue;
            const cgltf_mesh& mesh = data->meshes[n.group];
            for (size_t pi = 0; pi < mesh.primitives_count; pi++)
                for (size_t a = 0; a < mesh.primitives[pi].attributes_count; a++) {
                    auto& at = mesh.primitives[pi].attributes[a];
                    if (at.type != cgltf_attribute_type_position || !at.data->has_min || !at.data->has_max) continue;
                    // skinned meshes are in the space of the skeleton – the transform of the node does not apply
                    M4 m = n.skin >= 0 ? M4::identity() : g[i];
                    for (int c = 0; c < 8; c++) {
                        V3 p(c & 1 ? at.data->max[0] : at.data->min[0], c & 2 ? at.data->max[1] : at.data->min[1], c & 4 ? at.data->max[2] : at.data->min[2]);
                        if (n.skin >= 0 && !out.skins.empty()) {
                            // skinned: approximated by the rest pose of the first bone
                            const ModelSkin& sk = out.skins[n.skin];
                            if (!sk.joints.empty()) p = (g[sk.joints[0]] * sk.invBind[0]).point(p);
                        } else p = m.point(p);
                        mn = {std::min(mn.x, p.x), std::min(mn.y, p.y), std::min(mn.z, p.z)};
                        mx = {std::max(mx.x, p.x), std::max(mx.y, p.y), std::max(mx.z, p.z)};
                        any = true;
                    }
                }
        }
        if (any) { out.bmin = mn; out.bmax = mx; }
    }
    return true;
}

// ====================================================================== OBJ + MTL

bool loadObj(const std::string& name, const std::vector<uint8_t>& bytes, const AssetReader& read, Sink& sink, ModelAsset& out, std::string& err) {
    std::string text(bytes.begin(), bytes.end());
    std::vector<V3> P, N;
    std::vector<std::pair<float, float>> T;
    std::map<std::string, int> mats;   // name → material index in the engine
    std::string dir = dirOf(name);
    auto loadMtl = [&](const std::string& file) {
        std::vector<uint8_t> b;
        if (!safeName(dir + file) || !read(dir + file, b)) return;
        std::istringstream in(std::string(b.begin(), b.end()));
        std::string line, cur;
        Material m;
        auto flush = [&]() { if (!cur.empty()) mats[cur] = sink.addMaterial(m); };
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            std::string k;
            ls >> k;
            if (k == "newmtl") { flush(); m = Material(); m.rough = 0.7f; ls >> cur; }
            else if (k == "Kd") ls >> m.base.r >> m.base.g >> m.base.b;
            else if (k == "d") ls >> m.base.a;
            else if (k == "Ke") ls >> m.emissive.r >> m.emissive.g >> m.emissive.b;
            else if (k == "Ns") { float ns; ls >> ns; m.rough = std::max(0.05f, std::min(1.0f, 1.0f - std::sqrt(ns / 1000.0f))); }
            else if (k == "map_Kd" || k == "map_Bump" || k == "bump" || k == "norm") {
                std::string f, rest;
                std::getline(ls, rest);
                // the last word is the file name (options such as -bm are skipped)
                std::istringstream rs(rest);
                while (rs >> rest) f = rest;
                if (f.empty()) continue;
                if (k == "map_Kd") m.texAlbedo = sink.texture(dir + f, true);
                else m.texNormal = sink.texture(dir + f, false);
            }
        }
        flush();
    };
    struct Key { int p, t, n; bool operator<(const Key& o) const { return p != o.p ? p < o.p : t != o.t ? t < o.t : n < o.n; } };
    struct Part { MeshData md; std::map<Key, uint32_t> map; int mat = -1; };
    std::vector<Part> parts(1);
    int defaultMat = -1;
    auto part = [&]() -> Part& { return parts.back(); };
    std::istringstream in(text);
    std::string line;
    V3 bmin(1e30f, 1e30f, 1e30f), bmax(-1e30f, -1e30f, -1e30f);
    size_t faces = 0;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ls(line);
        std::string k;
        ls >> k;
        if (k == "v") { V3 p; ls >> p.x >> p.y >> p.z; P.push_back(p); bmin = {std::min(bmin.x, p.x), std::min(bmin.y, p.y), std::min(bmin.z, p.z)}; bmax = {std::max(bmax.x, p.x), std::max(bmax.y, p.y), std::max(bmax.z, p.z)}; }
        else if (k == "vn") { V3 n; ls >> n.x >> n.y >> n.z; N.push_back(n); }
        else if (k == "vt") { float u = 0, v = 0; ls >> u >> v; T.push_back({u, v}); }
        else if (k == "mtllib") { std::string f; std::getline(ls, f); f.erase(0, f.find_first_not_of(' ')); while (!f.empty() && (f.back() == '\r' || f.back() == ' ')) f.pop_back(); loadMtl(f); }
        else if (k == "usemtl") {
            std::string m; ls >> m;
            if (!part().md.idx.empty()) parts.emplace_back();
            part().mat = mats.count(m) ? mats[m] : -1;
        } else if (k == "f") {
            std::vector<uint32_t> poly;
            std::string tok;
            while (ls >> tok) {
                int vi = 0, ti = 0, ni = 0;
                std::sscanf(tok.c_str(), "%d/%d/%d", &vi, &ti, &ni);
                if (tok.find("//") != std::string::npos) { std::sscanf(tok.c_str(), "%d//%d", &vi, &ni); ti = 0; }
                auto fix = [](int i, size_t n) { return i < 0 ? (int)n + i : i - 1; };
                Key key{fix(vi, P.size()), ti ? fix(ti, T.size()) : -1, ni ? fix(ni, N.size()) : -1};
                if (key.p < 0 || key.p >= (int)P.size()) continue;
                Part& pt = part();
                auto it = pt.map.find(key);
                uint32_t id;
                if (it != pt.map.end()) id = it->second;
                else {
                    V3 p = P[key.p];
                    V3 n = key.n >= 0 && key.n < (int)N.size() ? N[key.n] : V3(0, 0, 0);
                    auto t = key.t >= 0 && key.t < (int)T.size() ? T[key.t] : std::make_pair(0.0f, 0.0f);
                    id = (uint32_t)(pt.md.verts.size() / 8);
                    pt.md.verts.own().insert(pt.md.verts.own().end(), {p.x, p.y, p.z, n.x, n.y, n.z, t.first, 1 - t.second});
                    pt.map[key] = id;
                }
                poly.push_back(id);
            }
            for (size_t i = 1; i + 1 < poly.size(); i++) part().md.idx.own().insert(part().md.idx.own().end(), {poly[0], poly[i], poly[i + 1]});
            if (++faces > 3'000'000) { err = "OBJ model too large"; return false; }
        }
    }
    if (P.empty()) { err = "empty OBJ file"; return false; }
    out.name = name;
    out.groups.emplace_back();
    for (auto& pt : parts) {
        if (pt.md.idx.empty()) continue;
        MeshData& md = pt.md;
        // missing normals → from the triangles
        size_t n = md.verts.size() / 8;
        bool missing = false;
        for (size_t v = 0; v < n && !missing; v++) if (md.verts[v * 8 + 3] == 0 && md.verts[v * 8 + 4] == 0 && md.verts[v * 8 + 5] == 0) missing = true;
        if (missing) {
            for (size_t i = 0; i + 2 < md.idx.size(); i += 3) {
                uint32_t a = md.idx[i], b = md.idx[i + 1], c = md.idx[i + 2];
                V3 A(md.verts[a * 8], md.verts[a * 8 + 1], md.verts[a * 8 + 2]), B(md.verts[b * 8], md.verts[b * 8 + 1], md.verts[b * 8 + 2]),
                    C(md.verts[c * 8], md.verts[c * 8 + 1], md.verts[c * 8 + 2]);
                V3 fn = (B - A).cross(C - A);
                for (uint32_t kk : {a, b, c}) { md.verts.own()[kk * 8 + 3] += fn.x; md.verts.own()[kk * 8 + 4] += fn.y; md.verts.own()[kk * 8 + 5] += fn.z; }
            }
            for (size_t v = 0; v < n; v++) {
                V3 nn = V3(md.verts[v * 8 + 3], md.verts[v * 8 + 4], md.verts[v * 8 + 5]).norm();
                md.verts.own()[v * 8 + 3] = nn.x; md.verts.own()[v * 8 + 4] = nn.y; md.verts.own()[v * 8 + 5] = nn.z;
            }
        }
        md.bmin = bmin; md.bmax = bmax;
        int mat = pt.mat >= 0 ? pt.mat : (defaultMat < 0 ? (defaultMat = sink.addMaterial(Material())) : defaultMat);
        out.groups[0].push_back({sink.addMesh(std::move(md)), mat});
    }
    ModelNode root;
    root.name = "root";
    root.group = 0;
    out.nodes.push_back(root);
    out.bmin = bmin; out.bmax = bmax;
    return true;
}

// ====================================================================== animacje

void sampleClip(const AnimClip& c, float t, std::vector<V3>& T, std::vector<Quat>& R, std::vector<V3>& S) {
    for (const AnimChannel& ch : c.ch) {
        if (ch.node < 0 || ch.node >= (int)T.size() || ch.times.empty()) continue;
        int comps = ch.path == 1 ? 4 : 3;
        size_t n = ch.times.size();
        // key: for cubic (in-tangent, value, out-tangent)
        auto val = [&](size_t k, float* o) {
            size_t base = ch.interp == 2 ? (k * 3 + 1) * comps : k * comps;
            for (int i = 0; i < comps; i++) o[i] = base + i < ch.values.size() ? ch.values[base + i] : 0;
        };
        float a[4], b[4], r[4];
        size_t k1 = std::upper_bound(ch.times.begin(), ch.times.end(), t) - ch.times.begin();
        if (k1 == 0) val(0, r);
        else if (k1 >= n) val(n - 1, r);
        else {
            size_t k0 = k1 - 1;
            float t0 = ch.times[k0], t1 = ch.times[k1];
            float u = t1 > t0 ? (t - t0) / (t1 - t0) : 0;
            val(k0, a); val(k1, b);
            if (ch.interp == 1) std::memcpy(r, a, sizeof a);
            else if (ch.interp == 2) {
                float dt = t1 - t0, u2 = u * u, u3 = u2 * u;
                for (int i = 0; i < comps; i++) {
                    float m0 = ch.values[(k0 * 3 + 2) * comps + i] * dt, m1 = ch.values[(k1 * 3) * comps + i] * dt;
                    r[i] = (2 * u3 - 3 * u2 + 1) * a[i] + (u3 - 2 * u2 + u) * m0 + (-2 * u3 + 3 * u2) * b[i] + (u3 - u2) * m1;
                }
            } else if (ch.path == 1) {
                Quat q = Quat::slerp(Quat(a[0], a[1], a[2], a[3]), Quat(b[0], b[1], b[2], b[3]), u);
                r[0] = q.x; r[1] = q.y; r[2] = q.z; r[3] = q.w;
            } else for (int i = 0; i < comps; i++) r[i] = a[i] + (b[i] - a[i]) * u;
        }
        if (ch.path == 0) T[ch.node] = {r[0], r[1], r[2]};
        else if (ch.path == 1) R[ch.node] = Quat(r[0], r[1], r[2], r[3]).norm();
        else S[ch.node] = {r[0], r[1], r[2]};
    }
}

}  // namespace assets
}  // namespace vxe
