#include "unity.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <unordered_map>

#include "../../engine/engine.h"

extern "C" char* stbi_zlib_decode_noheader_malloc(char const* buffer, int len, int* outlen);

namespace vxe::convert {

namespace fs = std::filesystem;

namespace {

std::string low(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32); return s; }
std::string u8(const fs::path& p) { const auto s = p.generic_u8string(); return std::string(s.begin(), s.end()); }
fs::path path8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string leafOf(const std::string& p) { return p.substr(p.find_last_of('/') + 1); }
std::string stemOf(const std::string& p) { const std::string l = leafOf(p); return l.substr(0, l.rfind('.')); }
std::string extOf(const std::string& p) { const std::string l = leafOf(p); const size_t d = l.rfind('.'); return d == std::string::npos ? "" : low(l.substr(d + 1)); }

// ---------------------------------------------------------------- the texts of Unity: a small part of YAML

/** Maps, lists, {a: b} and plain values, as Unity writes them. Everything stays text. */
class Yaml {
public:
    struct Line { size_t indent; std::string text; };
    std::vector<Line> lines;
    size_t at = 0;

    explicit Yaml(const std::string& s) {
        for (size_t i = 0; i < s.size();) {
            size_t e = s.find('\n', i);
            if (e == std::string::npos) e = s.size();
            size_t b = i, z = e;
            while (z > b && (s[z - 1] == '\r' || s[z - 1] == ' ')) z--;
            while (b < z && s[b] == ' ') b++;
            if (b < z) lines.push_back({b - i, s.substr(b, z - b)});
            i = e + 1;
        }
    }
    static std::string plain(std::string s) {
        if (s.size() >= 2 && (s[0] == '\'' || s[0] == '"') && s.back() == s[0]) s = s.substr(1, s.size() - 2);
        return s;
    }
    static Json value(const std::string& s) {
        if (s.empty()) return Json("");
        if (s[0] == '{') {
            Json o = Json::object();
            size_t i = 1;
            while (i < s.size() && s[i] != '}') {
                size_t e = i;
                while (e < s.size() && s[e] != ',' && s[e] != '}') e++;
                std::string one = s.substr(i, e - i);
                while (!one.empty() && one[0] == ' ') one.erase(0, 1);
                if (const size_t c = one.find(':'); c != std::string::npos) o.set(one.substr(0, c), plain(c + 2 <= one.size() ? one.substr(c + 2) : ""));
                i = e + 1;
            }
            return o;
        }
        if (s == "[]") return Json::array();
        return Json(plain(s));
    }
    /** Where the key of "key: value" ends, or npos. */
    static size_t colon(const std::string& s) {
        if (s.empty() || s[0] == '{' || s[0] == '"' || s[0] == '\'') return std::string::npos;
        for (size_t i = 0; i < s.size(); i++) if (s[i] == ':' && (i + 1 == s.size() || s[i + 1] == ' ')) return i;
        return std::string::npos;
    }
    Json block(size_t indent, int depth = 0) {
        if (at >= lines.size() || depth > 60) return Json("");
        if (lines[at].text[0] == '-' && (lines[at].text.size() == 1 || lines[at].text[1] == ' ')) {
            Json a = Json::array();
            while (at < lines.size() && lines[at].indent == indent && lines[at].text[0] == '-' && (lines[at].text.size() == 1 || lines[at].text[1] == ' ')) {
                std::string rest = lines[at].text.size() > 2 ? lines[at].text.substr(2) : "";
                if (rest.empty()) { at++; a.push(at < lines.size() && lines[at].indent > indent ? block(lines[at].indent, depth + 1) : Json("")); }
                else if (colon(rest) != std::string::npos) { lines[at].text = rest; lines[at].indent = indent + 2; a.push(block(indent + 2, depth + 1)); }
                else { at++; a.push(value(join(rest, indent))); }
            }
            return a;
        }
        Json o = Json::object();
        while (at < lines.size() && lines[at].indent == indent) {
            const std::string text = lines[at].text;
            const size_t c = colon(text);
            if (c == std::string::npos) { at++; continue; }
            const std::string key = plain(text.substr(0, c)), rest = c + 2 < text.size() ? text.substr(c + 2) : "";
            at++;
            if (!rest.empty()) { o.set(key, value(join(rest, indent))); continue; }
            if (at < lines.size() && (lines[at].indent > indent || (lines[at].indent == indent && lines[at].text[0] == '-'))) o.set(key, block(lines[at].indent, depth + 1));
            else o.set(key, "");
        }
        while (at < lines.size() && lines[at].indent > indent) at++;        // what does not fit anywhere
        return o;
    }
private:
    /** A long value goes on in the next lines. */
    std::string join(std::string s, size_t indent) {
        const bool map = s[0] == '{' && s.find('}') == std::string::npos, quote = (s[0] == '"' || s[0] == '\'') && (s.size() == 1 || s.back() != s[0]);
        while ((map || quote) && at < lines.size() && lines[at].indent > indent) { s += " " + lines[at].text; at++; if (map ? s.back() == '}' : s.back() == s[0]) break; }
        return s;
    }
};

struct Doc { int type = 0; int64_t id = 0; bool stripped = false; std::string kind; Json data; };
using Docs = std::map<int64_t, Doc>;

double number(const Json& j, double other = 0) { if (j.isNum()) return j.num(); const std::string s = j.str(); if (s.empty()) return other; char* e = nullptr; const double v = std::strtod(s.c_str(), &e); return e == s.c_str() || !std::isfinite(v) ? other : v; }
int64_t whole(const Json& j) { return j.isNum() ? (int64_t)j.num() : (int64_t)std::strtoll(j.str().c_str(), nullptr, 10); }

Docs documents(const Bytes& b) {
    Docs all;
    const std::string s(b.begin(), b.end());
    if (s.compare(0, 5, "%YAML")) return all;
    size_t p = s.find("--- !u!");
    while (p != std::string::npos) {
        const size_t line = s.find('\n', p), next = s.find("\n--- !u!", p);
        if (line == std::string::npos) break;
        Doc d;
        const std::string head = s.substr(p + 7, line - p - 7);
        d.type = std::atoi(head.c_str());
        if (const size_t a = head.find('&'); a != std::string::npos) d.id = (int64_t)std::strtoll(head.c_str() + a + 1, nullptr, 10);
        d.stripped = head.find("stripped") != std::string::npos;
        const std::string body = s.substr(line + 1, next == std::string::npos ? std::string::npos : next - line);
        if (body.size() < ((size_t)8 << 20)) {                  // baked data in scenes can be endless
            Yaml y(body);
            if (!y.lines.empty()) { Json j = y.block(y.lines[0].indent); for (auto& [k, v] : j.fields()) { d.kind = k; d.data = v; break; } }
        }
        all[d.id] = std::move(d);
        p = next == std::string::npos ? next : next + 1;
    }
    return all;
}

/** The number that Unity gives to a mesh inside of a model file: xxHash64 of its kind and name. */
uint64_t xxh64(const std::string& s) {
    const uint64_t P1 = 11400714785074694791ull, P2 = 14029467366897019727ull, P3 = 1609587929392839161ull, P4 = 9650029242287828579ull, P5 = 2870177450012600261ull;
    const auto rot = [](uint64_t x, int r) { return (x << r) | (x >> (64 - r)); };
    const auto r8 = [&](size_t i) { uint64_t v; std::memcpy(&v, s.data() + i, 8); return v; };
    const size_t n = s.size();
    size_t i = 0;
    uint64_t h;
    if (n >= 32) {
        uint64_t v[4] = {P1 + P2, P2, 0, 0 - P1};
        for (; i + 32 <= n; i += 32) for (size_t k = 0; k < 4; k++) v[k] = rot(v[k] + r8(i + k * 8) * P2, 31) * P1;
        h = rot(v[0], 1) + rot(v[1], 7) + rot(v[2], 12) + rot(v[3], 18);
        for (uint64_t k : v) h = (h ^ (rot(k * P2, 31) * P1)) * P1 + P4;
    } else h = P5;
    h += n;
    for (; i + 8 <= n; i += 8) h = rot(h ^ (rot(r8(i) * P2, 31) * P1), 27) * P1 + P4;
    if (i + 4 <= n) { uint32_t v; std::memcpy(&v, s.data() + i, 4); h = rot(h ^ (v * P1), 23) * P2 + P3; i += 4; }
    for (; i < n; i++) h = rot(h ^ ((uint8_t)s[i] * P5), 11) * P1;
    h ^= h >> 33; h *= P2; h ^= h >> 29; h *= P3; h ^= h >> 32;
    return h;
}

struct Item { std::string path; Bytes data, meta; fs::path file, metaFile; };

struct Placed { M4 world; std::string name; int mesh = -1, skin = -1; };

class Importer {
public:
    std::map<std::string, Item> items;                          // by GUID
    UnityResult out;
    Model pool;                                                 // the pictures and materials of all models
    std::map<std::string, int> materials;                       // GUID → place in the pool
    struct Tile { float scale[2] = {1, 1}, move[2] = {0, 0}; };
    std::map<int, Tile> tiles;
    std::map<std::string, Model> models;                        // read .fbx files
    std::map<std::string, Docs> prefabs;
    std::map<std::string, int> pictures;
    std::map<std::string, std::string> written;                 // prefab or model → its .glb
    std::set<std::string> names, missing;
    bool scripts = false, special = false;

    const Bytes& data(Item& i) { if (i.data.empty() && !i.file.empty()) slurp(i.file, i.data); return i.data; }
    static bool slurp(const fs::path& p, Bytes& b) { std::ifstream in(p, std::ios::binary); if (!in) return false; b.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()); return true; }
    Json meta(Item& i) {
        if (i.meta.empty() && !i.metaFile.empty()) slurp(i.metaFile, i.meta);
        Yaml y(std::string(i.meta.begin(), i.meta.end()));
        return y.lines.empty() ? Json::object() : y.block(0);
    }
    /** A name that is still free, without what file systems do not like. */
    std::string fresh(const std::string& wanted, const std::string& ext) {
        std::string s;
        for (char c : wanted) s += (unsigned char)c < 32 || strchr("<>:\"/\\|?*@", c) ? '_' : c;
        if (s.empty()) s = "model";
        std::string n = s + ext;
        for (int i = 2; !names.insert(low(n)).second; i++) n = s + " " + std::to_string(i) + ext;
        return n;
    }

    // ------------------------------------------------------------ pictures and materials

    int picture(const Json& tex) {
        const std::string g = tex["m_Texture"]["guid"].str();
        if (g.empty()) return -1;
        if (const auto i = pictures.find(g); i != pictures.end()) return i->second;
        const auto i = items.find(g);
        if (i == items.end()) { missing.insert("pictures"); return pictures[g] = -1; }
        const std::string leaf = leafOf(i->second.path);
        const size_t before = pool.notes.size();
        const int at = addImage(pool, leaf, data(i->second));
        if (at < 0) { if (pool.notes.size() > before) pool.notes.pop_back(); missing.insert(extOf(leaf) + " pictures"); }
        return pictures[g] = at;
    }

    int material(const std::string& guid) {
        if (guid.empty()) return -1;
        if (const auto i = materials.find(guid); i != materials.end()) return i->second;
        const auto it = items.find(guid);
        if (it == items.end()) return materials[guid] = -1;
        Material a;
        a.name = stemOf(it->second.path);
        Json props;
        std::string words;
        for (auto& [id, d] : documents(data(it->second))) if (d.type == 21) {
            props = d.data["m_SavedProperties"];
            if (!d.data["m_Name"].str().empty()) a.name = d.data["m_Name"].str();
            words = d.data["m_ShaderKeywords"].str();
            for (const Json& k : d.data["m_ValidKeywords"].items()) words += " " + k.str();
        }
        std::map<std::string, Json> tex, floats, colours;
        for (const auto& [from, to] : {std::pair{"m_TexEnvs", &tex}, {"m_Floats", &floats}, {"m_Ints", &floats}, {"m_Colors", &colours}}) for (const Json& e : props[from].items()) for (auto& [k, v] : e.fields()) if (!to->count(k)) (*to)[k] = v;
        const auto f = [&](std::initializer_list<const char*> n, double other) { for (const char* k : n) if (const auto i = floats.find(k); i != floats.end()) return number(i->second, other); return other; };
        const auto t = [&](std::initializer_list<const char*> n) -> const Json* { for (const char* k : n) if (const auto i = tex.find(k); i != tex.end() && !i->second["m_Texture"]["guid"].str().empty()) return &i->second; return nullptr; };
        const auto lin = [](double c) { return (float)(c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4)); };
        for (const char* k : {"_BaseColor", "_Color", "_MainColor", "_TintColor"}) if (const auto i = colours.find(k); i != colours.end()) {
            a.base[0] = lin(number(i->second["r"], 1)); a.base[1] = lin(number(i->second["g"], 1)); a.base[2] = lin(number(i->second["b"], 1)); a.base[3] = (float)number(i->second["a"], 1);
            break;
        }
        Tile tile;
        const Json* main = t({"_BaseMap", "_BaseColorMap", "_MainTex", "_Albedo", "_AlbedoMap", "_Diffuse", "_BaseTex", "_Texture"});
        if (!main) for (auto& [k, v] : tex) if (!v["m_Texture"]["guid"].str().empty() && (low(k).find("albedo") != std::string::npos || low(k).find("base") != std::string::npos || low(k).find("diffuse") != std::string::npos)) { main = &v; break; }
        if (main) {
            a.baseTex = picture(*main);
            tile.scale[0] = (float)number((*main)["m_Scale"]["x"], 1); tile.scale[1] = (float)number((*main)["m_Scale"]["y"], 1);
            tile.move[0] = (float)number((*main)["m_Offset"]["x"], 0); tile.move[1] = (float)number((*main)["m_Offset"]["y"], 0);
        }
        if (const Json* n = t({"_BumpMap", "_NormalMap", "_Normal"})) { a.normalTex = picture(*n); a.normalScale = (float)f({"_BumpScale", "_NormalScale"}, 1); }
        a.metal = (float)std::clamp(f({"_Metallic"}, 0), 0.0, 1.0);
        a.rough = 1 - (float)std::clamp(f({"_Smoothness", "_Glossiness"}, 0.5), 0.0, 1.0);
        if (const Json* m = t({"_MetallicGlossMap", "_MaskMap"})) if (const int p = picture(*m); p >= 0) {
            a.metalRoughTex = metalRough(pool, p, 0, p, 3, true);
            if (a.metalRoughTex >= 0) { a.metal = 1; a.rough = 1; }
        }
        if (const Json* o = t({"_OcclusionMap"})) a.occlusionTex = picture(*o);
        if (words.find("_EMISSION") != std::string::npos || floats.count("_EmissiveIntensity")) {
            for (const char* k : {"_EmissionColor", "_EmissiveColor"}) if (const auto i = colours.find(k); i != colours.end()) {
                const double r = number(i->second["r"]), g = number(i->second["g"]), b = number(i->second["b"]), most = std::max({r, g, b, 1.0});       // HDR colours are light already
                a.emissive[0] = lin(r / most); a.emissive[1] = lin(g / most); a.emissive[2] = lin(b / most); a.emissivePower = (float)std::min(most, 50.0);
                break;
            }
            if (const Json* e = t({"_EmissionMap", "_EmissiveColorMap"})) a.emissiveTex = picture(*e);
        }
        const int mode = (int)f({"_Mode"}, 0);
        if (mode == 1 || f({"_AlphaClip", "_AlphaCutoffEnable"}, 0) > 0.5) { a.alpha = 1; a.cutoff = (float)f({"_Cutoff", "_AlphaCutoff"}, 0.5); }
        else if (mode >= 2 || f({"_Surface", "_SurfaceType"}, 0) > 0.5) a.alpha = 2;
        else a.base[3] = 1;
        a.twoSided = f({"_Cull", "_CullMode"}, 2) < 0.5 || f({"_DoubleSidedEnable"}, 0) > 0.5;
        const int at = (int)pool.materials.size();
        pool.materials.push_back(a);
        tiles[at] = tile;
        return materials[guid] = at;
    }

    // ------------------------------------------------------------ meshes

    /** A model file as it is, with its materials in the pool. */
    Model* model(const std::string& guid) {
        if (const auto i = models.find(guid); i != models.end()) return i->second.meshes.empty() ? nullptr : &i->second;
        const auto it = items.find(guid);
        if (it == items.end() || extOf(it->second.path) != "fbx") return nullptr;
        Model m;
        const std::string err = readFbx(data(it->second), stemOf(it->second.path), [&](const std::string& wanted, Bytes& b) {
            std::string w = wanted;
            std::replace(w.begin(), w.end(), '\\', '/');
            for (auto& [g, i] : items) if (low(leafOf(i.path)) == low(leafOf(w))) { b = data(i); return !b.empty(); }
            return false;
        }, m, true);
        if (!err.empty()) { out.notes.push_back(leafOf(it->second.path) + ": " + err); return models[guid] = Model{}, nullptr; }
        m.notes.clear();
        const Json about = meta(it->second)["ModelImporter"];
        const float size = (float)number(about["meshes"]["globalScale"], 1);
        if (size > 0 && std::fabs(size - 1) > 1e-6f) { for (Mesh& k : m.meshes) for (Part& p : k.parts) for (float& x : p.pos) x *= size; for (Node& n : m.nodes) n.t = n.t * size; for (Skin& s : m.skins) for (M4& b : s.inverseBind) for (int c = 12; c < 15; c++) b.m[c] *= size; for (Animation& a : m.animations) for (Channel& c : a.channels) if (!c.path) for (float& x : c.values) x *= size; }
        // which materials: said in the .meta file, else one of the same name, else the one in the file
        std::map<std::string, std::string> said;
        for (const Json& e : about["externalObjects"].items()) said[e["first"]["name"].str()] = e["second"]["guid"].str();
        std::vector<int> to;
        for (const Material& k : m.materials) {
            std::string g = said.count(k.name) ? said[k.name] : "";
            if (g.empty()) for (auto& [id, i] : items) if (extOf(i.path) == "mat" && low(stemOf(i.path)) == low(k.name)) { g = id; break; }
            int at = material(g);
            if (at < 0) {
                Material own = k;
                for (int* x : {&own.baseTex, &own.normalTex, &own.metalRoughTex, &own.occlusionTex, &own.emissiveTex}) if (*x >= 0) *x = addImage(pool, m.images[(size_t)*x].name, m.images[(size_t)*x].data);
                at = (int)pool.materials.size();
                pool.materials.push_back(own);
            }
            to.push_back(at);
        }
        for (Mesh& k : m.meshes) for (Part& p : k.parts) p.material = p.material >= 0 && p.material < (int)to.size() ? to[(size_t)p.material] : -1;
        m.materials.clear(); m.images.clear();
        // Unity has no root of its own when there is one object at the top; with several it stands straight and they turn
        std::vector<int> top;
        for (size_t i = 1; i < m.nodes.size(); i++) if (m.nodes[i].parent == 0) top.push_back((int)i);
        Node& root = m.nodes[0];
        if (top.size() == 1) {
            const int c = top[0];
            Node& k = m.nodes[(size_t)c];
            root.t = M4(trs(V3(), root.r, {1, 1, 1})).point(k.t); root.r = (root.r * k.r).norm(); root.s = k.s; root.mesh = k.mesh; root.skin = k.skin;
            for (Node& n : m.nodes) if (n.parent == c) n.parent = 0;
            for (Skin& x : m.skins) for (int& j : x.joints) if (j == c) j = 0;
            for (Animation& a : m.animations) for (Channel& x : a.channels) if (x.node == c) x.node = 0;
            k = Node{}; k.parent = 0;
        } else {
            for (int c : top) { Node& k = m.nodes[(size_t)c]; k.t = M4(trs(V3(), root.r, {1, 1, 1})).point(k.t); k.r = (root.r * k.r).norm(); }
            root.r = Quat();
        }
        return &(models[guid] = std::move(m));
    }

    /** The mesh of a file by the number that prefabs use. */
    int meshIn(const std::string& guid, int64_t id, const std::string& object) {
        Model* m = model(guid);
        if (!m) return -1;
        if (m->meshes.size() == 1) return 0;
        std::string name;
        const Json about = meta(items[guid])["ModelImporter"];
        name = about["fileIDToRecycleName"][std::to_string(id)].str();
        if (name.empty()) for (const Json& e : about["internalIDToNameTable"].items()) for (auto& [k, v] : e["first"].fields()) if (k == "43" && whole(v) == id) name = e["second"].str();
        for (size_t i = 0; i < m->nodes.size() && name.empty(); i++) if (m->nodes[i].mesh >= 0) for (const std::string& n : {m->nodes[i].name, m->meshes[(size_t)m->nodes[i].mesh].name}) if ((int64_t)xxh64("Type:Mesh->" + n + "0") == id) name = n;
        for (const std::string& want : {name, object}) if (!want.empty()) {
            for (const Node& n : m->nodes) if (n.mesh >= 0 && n.name == want) return n.mesh;
            for (size_t i = 0; i < m->meshes.size(); i++) if (m->meshes[i].name == want) return (int)i;
        }
        if (id >= 4300000 && id < 4400000 && (size_t)(id - 4300000) / 2 < m->meshes.size()) return (int)((id - 4300000) / 2);
        return 0;
    }

    /** The meshes that Unity itself has. */
    static bool builtin(int64_t id, Mesh& to) {
        struct Kind { int64_t id; int mesh; V3 size; const char* name; };
        static const Kind kinds[] = {{10202, MESH_CUBE, {1, 1, 1}, "Cube"}, {10206, MESH_CYLINDER, {1, 2, 1}, "Cylinder"}, {10207, MESH_SPHERE, {1, 1, 1}, "Sphere"}, {10208, MESH_CAPSULE, {1, 2, 1}, "Capsule"}};
        Part p;
        for (const Kind& k : kinds) if (k.id == id) {
            const MeshData d = buildMesh(k.mesh);
            for (size_t i = 0; i + 8 <= d.verts.size(); i += 8) { p.pos.insert(p.pos.end(), {d.verts[i] * k.size.x, d.verts[i + 1] * k.size.y, d.verts[i + 2] * k.size.z}); p.normal.insert(p.normal.end(), {d.verts[i + 3], d.verts[i + 4], d.verts[i + 5]}); p.uv.insert(p.uv.end(), {d.verts[i + 6], d.verts[i + 7]}); }
            p.index = d.idx;
            to.name = k.name;
        }
        if (id == 10209) { p.pos = {-5, 0, 5, 5, 0, 5, 5, 0, -5, -5, 0, -5}; p.normal = {0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0}; p.uv = {0, 1, 1, 1, 1, 0, 0, 0}; p.index = {0, 1, 2, 0, 2, 3}; to.name = "Plane"; }
        // it looks towards -z, which mirrored is -z again
        if (id == 10210) { p.pos = {0.5f, -0.5f, 0, -0.5f, -0.5f, 0, -0.5f, 0.5f, 0, 0.5f, 0.5f, 0}; p.normal = {0, 0, -1, 0, 0, -1, 0, 0, -1, 0, 0, -1}; p.uv = {0, 1, 1, 1, 1, 0, 0, 0}; p.index = {0, 1, 2, 0, 2, 3}; to.name = "Quad"; }
        if (p.index.empty()) return false;
        to.parts.push_back(std::move(p));
        return true;
    }

    // ------------------------------------------------------------ writing a model

    /** Only the pictures and materials that this one uses; pictures lie beside it, once for all models. */
    std::string write(Model& m, const std::string& name) {
        std::map<int, int> mat, img;
        Model o;
        o.nodes = std::move(m.nodes); o.meshes = std::move(m.meshes); o.skins = std::move(m.skins); o.animations = std::move(m.animations);
        const auto image = [&](int i) {
            if (i < 0) return -1;
            if (const auto k = img.find(i); k != img.end()) return k->second;
            Image& p = pool.images[(size_t)i];
            if (p.file.empty()) {
                const bool jpeg = p.data.size() > 2 && p.data[0] == 0xFF && p.data[1] == 0xD8;
                p.file = fresh(stemOf(p.name), jpeg ? ".jpg" : ".png");
                out.files.push_back({p.file, p.data});
            }
            Image k;
            k.name = p.name; k.file = p.file;
            o.images.push_back(k);
            return img[i] = (int)o.images.size() - 1;
        };
        for (Mesh& k : o.meshes) for (Part& p : k.parts) if (p.material >= 0) {
            const int from = p.material;
            if (!mat.count(from)) {
                Material a = pool.materials[(size_t)from];
                for (int* t : {&a.baseTex, &a.normalTex, &a.metalRoughTex, &a.occlusionTex, &a.emissiveTex}) *t = image(*t);
                mat[from] = (int)o.materials.size();
                o.materials.push_back(a);
            }
            p.material = mat[from];
            if (const auto t = tiles.find(from); t != tiles.end() && (t->second.scale[0] != 1 || t->second.scale[1] != 1 || t->second.move[0] != 0 || t->second.move[1] != 0))
                for (size_t i = 0; i + 1 < p.uv.size(); i += 2) { p.uv[i] = p.uv[i] * t->second.scale[0] + t->second.move[0]; p.uv[i + 1] = 1 - ((1 - p.uv[i + 1]) * t->second.scale[1] + t->second.move[1]); }
        }
        const std::string file = fresh(name, ".glb");
        out.files.push_back({file, writeGlb(o)});
        return file;
    }

    // ------------------------------------------------------------ prefabs and scenes

    Docs& prefab(const std::string& guid) {
        if (const auto i = prefabs.find(guid); i != prefabs.end()) return i->second;
        const auto it = items.find(guid);
        return prefabs[guid] = it == items.end() ? Docs{} : documents(data(it->second));
    }

    static Node local(const Json& t) {
        Node n;
        const Json &p = t["m_LocalPosition"], &r = t["m_LocalRotation"], &s = t["m_LocalScale"];
        n.t = V3(-(float)number(p["x"]), (float)number(p["y"]), (float)number(p["z"]));
        n.r = Quat((float)number(r["x"]), -(float)number(r["y"]), -(float)number(r["z"]), (float)number(r["w"], 1)).norm();
        n.s = V3((float)number(s["x"], 1), (float)number(s["y"], 1), (float)number(s["z"], 1));
        return n;
    }

    /** Sets "a.b.Array.data[3].c" in a document. */
    static void change(Json& j, const std::string& path, const Json& value) {
        Json* at = &j;
        for (size_t i = 0; i < path.size();) {
            size_t e = path.find('.', i);
            if (e == std::string::npos) e = path.size();
            std::string k = path.substr(i, e - i);
            i = e + 1;
            if (k == "Array") continue;
            if (k.compare(0, 5, "data[") == 0) {
                const size_t n = (size_t)std::atoi(k.c_str() + 5);
                if (n > 1000) return;
                if (!at->isArr()) *at = Json::array();
                while (at->size() <= n) at->push(Json::object());
                at = &at->items()[n];
            } else { if (!at->isObj()) *at = Json::object(); at = &at->ref(k); }
        }
        *at = value;
    }

    struct Light { M4 world; Json data; std::string name; float eye = 0; };          // `eye`: a camera with this angle
    struct Thing { std::string name, guid; M4 world; int body = 0; std::vector<std::string> materials; int64_t mesh = 0; };        // of a scene: a prefab, or one mesh

    /** Everything in a list of documents, as nodes of `m` under `parent`. For scenes, prefabs and meshes go into `things` instead. */
    void build(const Docs& docs, Model& m, int parent, int depth, std::vector<Thing>* things, std::vector<Light>* lights, const M4& world) {
        if (depth > 16 || m.nodes.size() > 200000) return;
        std::unordered_map<int64_t, std::vector<const Doc*>> parts;   // object → what it has
        std::set<int64_t> hidden, lower;
        for (auto& [id, d] : docs) {
            if (const int64_t o = whole(d.data["m_GameObject"]["fileID"])) parts[o].push_back(&d);
            if (d.type == 1 && d.data["m_IsActive"].str() == "0") hidden.insert(id);
            if (d.type == 205) { int level = 0; std::set<int64_t> best; for (const Json& l : d.data["m_LODs"].items()) { for (const Json& r : l["renderers"].items()) { const int64_t k = whole(r["renderer"]["fileID"]); if (!level) best.insert(k); else if (!best.count(k)) lower.insert(k); } level++; } }
        }
        std::unordered_map<int64_t, std::vector<const Doc*>> kids, inserted;
        std::vector<const Doc*> roots;
        for (auto& [id, d] : docs) {
            if ((d.type == 4 || d.type == 224) && !d.stripped) { const int64_t f = whole(d.data["m_Father"]["fileID"]); if (f && docs.count(f) && !docs.at(f).stripped) kids[f].push_back(&d); else roots.push_back(&d); }
            if (d.type == 1001 || d.kind == "PrefabInstance" || d.kind == "Prefab") { const int64_t f = whole(d.data["m_Modification"]["m_TransformParent"]["fileID"]); inserted[docs.count(f) && !docs.at(f).stripped ? f : 0].push_back(&d); }
        }
        std::set<int64_t> done;
        std::function<void(const Doc&, int, const M4&)> walk = [&](const Doc& t, int under, const M4& above) {
            if (!done.insert(t.id).second) return;
            const int64_t object = whole(t.data["m_GameObject"]["fileID"]);
            if (hidden.count(object)) return;
            Node n = local(t.data);
            const M4 here = above * trs(n.t, n.r, n.s);
            n.parent = under;
            n.name = docs.count(object) ? docs.at(object).data["m_Name"].str() : "";
            const Doc *filter = nullptr, *renderer = nullptr;
            int body = 0;
            for (const Doc* c : parts[object]) {
                if (c->type == 33) filter = c;
                if (c->type == 137) { filter = renderer = c; }
                if (c->type == 23) renderer = c;
                if (c->type == 64 || c->type == 65 || c->type == 135 || c->type == 136) { if (c->data["m_IsTrigger"].str() != "1") body = std::max(body, 1); }
                if (c->type == 54) body = c->data["m_IsKinematic"].str() == "1" ? 1 : 2;
                if (c->type == 114) scripts = true;
                if (c->type == 198 || c->type == 218 || c->type == 222) special = true;
                if (c->type == 20 && lights) lights->push_back({here, Json(), n.name, c->data["field of view"].isStr() ? (float)number(c->data["field of view"], 60) : 60});
                if (c->type == 108 && lights && c->data["m_Enabled"].str() != "0") lights->push_back({here, c->data, n.name});
            }
            if (filter && renderer && renderer->data["m_Enabled"].str() != "0" && !lower.count(renderer->id)) {
                const Json& ref = filter->data["m_Mesh"];
                std::vector<std::string> mats;
                for (const Json& k : renderer->data["m_Materials"].items()) mats.push_back(k["guid"].str());
                if (things) things->push_back({n.name, ref["guid"].str(), here, body, mats, whole(ref["fileID"])});
                else n.mesh = put(m, ref["guid"].str(), whole(ref["fileID"]), mats, n.name);
            }
            const int at = (int)m.nodes.size();
            m.nodes.push_back(n);
            for (const Doc* k : kids[t.id]) walk(*k, at, here);
            for (const Doc* k : inserted[t.id]) instance(*k, m, at, depth, things, lights, here);
        };
        for (const Doc* t : roots) walk(*t, parent, world);
        for (const Doc* k : inserted[0]) instance(*k, m, parent, depth, things, lights, world);
    }

    int put(Model& m, const std::string& guid, int64_t id, const std::vector<std::string>& mats, const std::string& object) {
        Mesh mesh;
        if (guid.compare(0, 16, "0000000000000000") == 0) { if (!builtin(id, mesh)) return -1; }
        else {
            const int k = meshIn(guid, id, object);
            if (k < 0) { if (!guid.empty()) missing.insert(items.count(guid) ? extOf(items[guid].path) + " meshes" : "models"); return -1; }
            mesh = models[guid].meshes[(size_t)k];
        }
        for (size_t i = 0; i < mesh.parts.size(); i++) { if (!mesh.parts[i].joints.empty()) { mesh.parts[i].joints.clear(); mesh.parts[i].weights.clear(); } if (const int a = material(mats.empty() ? "" : mats[std::min(i, mats.size() - 1)]); a >= 0) mesh.parts[i].material = a; }
        m.meshes.push_back(std::move(mesh));
        return (int)m.meshes.size() - 1;
    }

    void instance(const Doc& d, Model& m, int parent, int depth, std::vector<Thing>* things, std::vector<Light>* lights, const M4& world) {
        const std::string g = d.data["m_SourcePrefab"]["guid"].str().empty() ? d.data["m_ParentPrefab"]["guid"].str() : d.data["m_SourcePrefab"]["guid"].str();
        const auto it = items.find(g);
        if (g.empty()) return;
        if (it == items.end()) { missing.insert("prefabs"); return; }
        const Json& changes = d.data["m_Modification"]["m_Modifications"];
        const auto valueOf = [](const Json& c) { return whole(c["objectReference"]["fileID"]) ? c["objectReference"] : c["value"]; };
        if (extOf(it->second.path) == "prefab") {
            Docs docs = prefab(g);
            const Doc* root = rootOf(docs);
            const int64_t rootId = root ? root->id : 0, object = root ? whole(root->data["m_GameObject"]["fileID"]) : 0;
            bool only = true;                                   // nothing changed inside: a scene can use the model as it is
            for (const Json& c : changes.items()) {
                const auto t = docs.find(whole(c["target"]["fileID"]));
                const std::string p = c["propertyPath"].str();
                if (t == docs.end()) continue;
                change(t->second.data, p, valueOf(c));
                if (t->first != rootId && p.compare(0, 6, "m_Name") && p.find("m_StaticEditorFlags") == std::string::npos && p.find("LocalEulerAnglesHint") == std::string::npos && (p.compare(0, 11, "m_Materials") == 0 || p.compare(0, 7, "m_Local") == 0 || p == "m_IsActive" || p == "m_Enabled" || p == "m_Mesh")) only = false;
            }
            if (object && docs.count(object) && docs[object].data["m_IsActive"].str() == "0") return;
            if (things && only && root) {
                const Node n = local(docs[rootId].data);
                int body = 0;
                for (auto& [k, x] : docs) { if (x.type == 64 || x.type == 65 || x.type == 135 || x.type == 136) body = std::max(body, 1); if (x.type == 54 && x.data["m_IsKinematic"].str() != "1") body = 2; }
                std::string name = object && docs.count(object) ? docs[object].data["m_Name"].str() : "";
                things->push_back({name.empty() ? stemOf(it->second.path) : name, g, world * trs(n.t, n.r, n.s), body, {}, 0});
                if (lights) { std::vector<Thing> none; Model unused; build(docs, unused, -1, depth + 1, &none, lights, world); }
                return;
            }
            build(docs, m, parent, depth + 1, things, lights, world);
            return;
        }
        // a model file
        Model* f = model(g);
        if (!f) { missing.insert(extOf(it->second.path) + " models"); return; }
        Json place = Json::object();
        std::vector<std::string> mats;
        Node n = f->nodes[0];
        n.name = stemOf(it->second.path);
        for (const Json& c : changes.items()) {
            const std::string p = c["propertyPath"].str();
            const int64_t t = whole(c["target"]["fileID"]);
            if ((t == -8679921383154817045ll || t == 400000 || t == 400002) && p.compare(0, 7, "m_Local") == 0) change(place, p, c["value"]);
            if (p == "m_Name" && !c["value"].str().empty()) n.name = c["value"].str();
            if (p.compare(0, 22, "m_Materials.Array.data") == 0 && p.size() > 23) { const size_t i = (size_t)std::atoi(p.c_str() + 23); if (i < 256) { if (mats.size() <= i) mats.resize(i + 1); mats[i] = c["objectReference"]["guid"].str(); } }
        }
        const Node said = local(place);
        if (place["m_LocalPosition"].isObj()) n.t = said.t;
        if (place["m_LocalRotation"].isObj()) n.r = said.r;
        if (const Json& z = place["m_LocalScale"]; z.isObj()) { if (z.has("x")) n.s.x = said.s.x; if (z.has("y")) n.s.y = said.s.y; if (z.has("z")) n.s.z = said.s.z; }
        n.parent = parent;
        const Node& own = f->nodes[0];
        if (things) things->push_back({n.name, g, world * trs(n.t, n.r, n.s) * inverse(trs(V3(), own.r, own.s)), 0, mats, 0});
        else paste(*f, m, n, mats);
    }

    /** A whole model file with this node as its root. */
    void paste(const Model& f, Model& m, const Node& root, const std::vector<std::string>& mats) {
        const int nodes = (int)m.nodes.size(), meshes = (int)m.meshes.size(), skins = (int)m.skins.size();
        for (size_t i = 0; i < f.nodes.size(); i++) { Node n = i ? f.nodes[i] : root; if (i) n.parent += nodes; if (n.mesh >= 0) n.mesh += meshes; if (n.skin >= 0) n.skin += skins; m.nodes.push_back(n); }
        for (Mesh k : f.meshes) { for (size_t i = 0; i < k.parts.size() && i < mats.size(); i++) if (const int a = material(mats[i]); a >= 0) k.parts[i].material = a; m.meshes.push_back(std::move(k)); }
        for (Skin s : f.skins) { for (int& j : s.joints) j += nodes; m.skins.push_back(std::move(s)); }
        for (Animation a : f.animations) { for (Channel& c : a.channels) c.node += nodes; m.animations.push_back(std::move(a)); }
    }

    static const Doc* rootOf(const Docs& docs) {
        for (auto& [id, d] : docs) if ((d.type == 4 || d.type == 224) && !d.stripped && !whole(d.data["m_Father"]["fileID"])) return &d;
        return nullptr;
    }

    static bool shows(const Model& m) { for (const Node& n : m.nodes) if (n.mesh >= 0) return true; return false; }

    /** The .glb for a prefab, a model file, or one mesh with its materials; "" when there is nothing to see. */
    std::string file(const std::string& guid, const std::vector<std::string>& mats = {}, int64_t mesh = 0, const std::string& object = "") {
        std::string key = guid + " " + std::to_string(mesh);
        for (const std::string& s : mats) key += " " + s;
        if (const auto i = written.find(key); i != written.end()) return i->second;
        Model m;
        std::string name = object;
        const auto it = items.find(guid);
        if (mesh) {
            Node n;
            n.mesh = put(m, guid, mesh, mats, object);
            if (n.mesh >= 0) { name = m.meshes[0].name; if (!mats.empty() && items.count(mats[0]) && guid.compare(0, 16, "0000000000000000") == 0) name += " " + stemOf(items[mats[0]].path); n.name = name; m.nodes.push_back(n); }
        } else if (it != items.end() && extOf(it->second.path) == "prefab") {
            name = stemOf(it->second.path);
            Docs docs = prefab(guid);
            // where it stands in its own file does not matter
            if (const Doc* r = rootOf(docs)) { Json& d = docs[r->id].data; d.set("m_LocalPosition", Json::object()); d.set("m_LocalRotation", Json::object()); d.set("m_LocalScale", Json::object()); }
            build(docs, m, -1, 0, nullptr, nullptr, M4::identity());
        } else if (Model* f = model(guid)) {
            name = stemOf(it->second.path);
            Node n = f->nodes[0];
            n.name = name; n.t = V3();
            paste(*f, m, n, mats);
        }
        return written[key] = shows(m) ? write(m, name) : "";
    }

    static std::string hex(double r, double g, double b) { char t[8]; const auto k = [](double x) { return (int)std::lround(std::clamp(x, 0.0, 1.0) * 255); }; snprintf(t, sizeof t, "#%02x%02x%02x", k(r), k(g), k(b)); return t; }
    static Json three(double x, double y, double z) { Json a = Json::array(); a.push(x); a.push(y); a.push(z); return a; }

    Json scene(const Docs& docs) {
        std::vector<Thing> things;
        std::vector<Light> lights;
        Model unused;
        build(docs, unused, -1, 0, &things, &lights, M4::identity());
        Json s = Json::object(), env = Json::object(), all = Json::array();
        env.set("real_sky", true); env.set("auto_exposure", 0.5);
        int id = 1;
        const auto place = [&](Json& e, const M4& w) {
            V3 x(w.m[0], w.m[1], w.m[2]), y(w.m[4], w.m[5], w.m[6]), z(w.m[8], w.m[9], w.m[10]);
            V3 size(x.len(), y.len(), z.len());
            if (x.cross(y).dot(z) < 0) { size.x = -size.x; x = -x; }
            x = x.norm(); y = (y - x * x.dot(y)).norm(); z = x.cross(y);
            // back into yaw, pitch and roll, as M4::rotate has them
            const float d = 57.29577951f, pitch = std::asin(std::clamp(-z.y, -1.0f, 1.0f));
            const bool pole = std::fabs(z.y) > 0.99999f;
            const float yaw = pole ? std::atan2(-x.z, x.x) : std::atan2(z.x, z.z), roll = pole ? 0 : std::atan2(x.y, y.y);
            const auto r = [](float v) { return std::round((double)v * 10000) / 10000; };
            e.set("pos", three(r(w.m[12]), r(w.m[13]), r(w.m[14]))); e.set("rot", three(r(pitch * d), r(yaw * d), r(roll * d))); e.set("scale", three(r(size.x), r(size.y), r(size.z)));
        };
        for (const Thing& t : things) {
            const std::string f = file(t.guid, t.materials, t.mesh, t.name);
            if (f.empty()) continue;
            Json e = Json::object();
            e.set("id", id++); e.set("name", t.name.empty() ? stemOf(f) : t.name); e.set("shape", "cube"); e.set("model", "@" + f);
            place(e, t.world);
            e.set("color", "#ffffff"); e.set("body", t.body == 2 ? "dynamic" : t.body ? "static" : "none");
            if (t.body == 1) e.set("collider", "mesh"); else if (t.body == 2) e.set("collider", "hull");
            all.push(e);
        }
        bool sun = false;
        for (const Light& l : lights) {
            if (l.eye > 0) {
                const V3 at(l.world.m[12], l.world.m[13], l.world.m[14]), to = at + l.world.dir({0, 0, 1}).norm() * 10;
                if (!env.has("camera")) { Json c = Json::object(); c.set("pos", three(at.x, at.y, at.z)); c.set("target", three(to.x, to.y, to.z)); c.set("fov", (double)l.eye); env.set("camera", c); }
                continue;
            }
            const Json& c = l.data["m_Color"];
            const std::string colour = hex(number(c["r"], 1), number(c["g"], 1), number(c["b"], 1));
            const V3 way = l.world.dir({0, 0, 1}).norm();         // it shines along z
            const int type = (int)number(l.data["m_Type"], 2);
            if (type == 1) { if (!sun) { env.set("sun", three(way.x, way.y, way.z)); env.set("sun_color", colour); env.set("sun_power", std::clamp(number(l.data["m_Intensity"], 1), 0.0, 5.0)); } sun = true; continue; }
            Json e = Json::object();
            e.set("id", id++); e.set("name", l.name.empty() ? "Light" : l.name); e.set("shape", "sphere"); e.set("visible", false); e.set("shadow", false); e.set("body", "none"); e.set("color", "#ffffff");
            place(e, l.world);
            e.set("scale", three(0.2, 0.2, 0.2));
            e.set("light", type == 0 ? "spot" : "point"); e.set("light_color", colour); e.set("intensity", std::min(50.0, number(l.data["m_Intensity"], 1) * 3)); e.set("range", number(l.data["m_Range"], 10));
            if (type == 0) e.set("spot_angle", number(l.data["m_SpotAngle"], 30));
            all.push(e);
        }
        if (!env.has("camera")) env.set("camera", Json::parse(R"({"pos":[0,6,12],"target":[0,0,0],"fov":60})"));
        s.set("environment", env); s.set("entities", all);
        return s;
    }

    void finish() {
        if (scripts) out.notes.push_back("Scripts (C#) of Unity do not come along; write them in VX");
        if (special) out.notes.push_back("Particles and interfaces of Unity do not come along");
        if (!missing.empty()) { std::string s; for (const std::string& m : missing) s += (s.empty() ? "" : ", ") + m; out.notes.push_back("Not found or not readable: " + s); }
        if (out.files.empty() && out.scenes.empty() && out.error.empty()) out.error = "there is nothing in it that Vexa could use";
    }

    // ------------------------------------------------------------ where the files come from

    std::string unpack(const std::string& path) {
        Bytes packed;
        if (!slurp(path8(path), packed)) return "Cannot open " + path;
        if (packed.size() < 20 || packed[0] != 0x1F || packed[1] != 0x8B) return "this is not a package of Unity";
        size_t p = 10;
        if (packed[3] & 4) p += 2 + (size_t)packed[10] + ((size_t)packed[11] << 8);
        for (int k : {8, 16}) if (packed[3] & k) { while (p < packed.size() && packed[p]) p++; p++; }
        if (packed[3] & 2) p += 2;
        if (p >= packed.size() || packed.size() > 0x7FFFFFFF) return "the package is damaged or larger than 2 GB";
        int n = 0;
        char* r = stbi_zlib_decode_noheader_malloc((const char*)packed.data() + p, (int)(packed.size() - p), &n);
        if (!r) return "the package is damaged or holds more than 2 GB";
        struct Free { char* p; ~Free() { std::free(p); } } keep{r};
        Bytes().swap(packed);
        const size_t size = (size_t)n;
        std::string longName;
        for (size_t at = 0; at + 512 <= size;) {
            const char* h = r + at;
            if (!h[0]) { at += 512; continue; }
            std::string name(h, strnlen(h, 100));
            if (!std::memcmp(h + 257, "ustar", 5) && h[345]) name = std::string(h + 345, strnlen(h + 345, 155)) + "/" + name;
            const size_t len = (size_t)std::strtoull(std::string(h + 124, 12).c_str(), nullptr, 8);
            const char kind = h[156];
            at += 512;
            if (len > size - at) return "the package ends too early";
            const char* d = r + at;
            at += (len + 511) & ~(size_t)511;
            if (kind == 'L') { longName = std::string(d, strnlen(d, len)); continue; }
            if (!longName.empty()) { name = longName; longName.clear(); }
            if (kind != '0' && kind) continue;
            if (name.compare(0, 2, "./") == 0) name = name.substr(2);
            const size_t s = name.find('/');
            if (s == std::string::npos) continue;
            const std::string guid = name.substr(0, s), what = name.substr(s + 1);
            if (what == "asset") items[guid].data.assign((const uint8_t*)d, (const uint8_t*)d + len);
            else if (what == "asset.meta") items[guid].meta.assign((const uint8_t*)d, (const uint8_t*)d + len);
            else if (what == "pathname") { std::string t(d, len); items[guid].path = t.substr(0, t.find_first_of("\r\n")); }
        }
        for (auto i = items.begin(); i != items.end();) if (i->second.path.empty() || i->second.data.empty()) i = items.erase(i); else ++i;
        return items.empty() ? "the package is empty" : "";
    }

    /** All files of a project of Unity by their .meta files. */
    std::string index(const fs::path& inside, std::string& own) {
        fs::path root;
        for (fs::path p = inside.parent_path(); !p.empty() && p != p.parent_path(); p = p.parent_path()) if (p.filename() == "Assets") root = p;
        if (root.empty()) return "this file has to lie in its project of Unity (a folder named Assets), because it only names the models it uses";
        std::error_code ec;
        size_t count = 0;
        std::vector<fs::path> places = {root, root.parent_path() / "Packages", root.parent_path() / "Library" / "PackageCache"};
        for (const fs::path& place : places) for (auto i = fs::recursive_directory_iterator(place, fs::directory_options::skip_permission_denied, ec); !ec && i != fs::recursive_directory_iterator(); i.increment(ec)) {
            if (i->path().extension() != ".meta" || ++count > 400000) continue;
            std::ifstream in(i->path(), std::ios::binary);
            std::string line;
            for (int k = 0; k < 4 && std::getline(in, line); k++) if (line.compare(0, 6, "guid: ") == 0) {
                std::string g = line.substr(6);
                while (!g.empty() && (g.back() == '\r' || g.back() == ' ')) g.pop_back();
                Item it;
                it.file = i->path().parent_path() / i->path().stem();
                it.metaFile = i->path();
                it.path = u8(it.file);
                std::error_code e2;
                if (fs::equivalent(it.file, inside, e2)) own = g;
                items[g] = std::move(it);
            }
        }
        return "";
    }
};

}  // namespace

UnityResult readUnity(const std::string& path) {
    Importer u;
    std::error_code ec;
    try {
        const std::string ext = extOf(u8(path8(path)));
        if (ext == "unitypackage") {
            u.out.error = u.unpack(path);
            if (!u.out.error.empty()) return std::move(u.out);
            std::set<std::string> inPrefab;
            for (auto& [g, i] : u.items) if (extOf(i.path) == "prefab") {
                if (!u.file(g).empty()) u.out.prefabs++;
                for (auto& [id, d] : u.prefab(g)) for (const char* k : {"m_Mesh", "m_SourcePrefab"}) inPrefab.insert(d.data[k]["guid"].str());
            }
            for (auto& [g, i] : u.items) {
                const std::string e = extOf(i.path);
                if (e == "fbx" && !inPrefab.count(g) && !u.file(g).empty()) u.out.models++;
                if (e == "obj" || e == "stl" || e == "ply" || e == "blend" || e == "glb") {
                    if (e == "glb") { u.out.files.push_back({u.fresh(stemOf(i.path), ".glb"), i.data}); u.out.models++; continue; }
                    if (e == "obj") { u.missing.insert("obj models"); continue; }
                    Model m;
                    const std::string err = e == "stl" ? readStl(i.data, stemOf(i.path), m) : e == "ply" ? readPly(i.data, stemOf(i.path), m) : readBlend(i.data, stemOf(i.path), {}, m);
                    if (err.empty()) { u.out.files.push_back({u.fresh(stemOf(i.path), ".glb"), writeGlb(m)}); u.out.models++; }
                }
                if (e == "wav" || e == "mp3" || e == "ogg" || e == "flac") u.out.files.push_back({u.fresh(stemOf(i.path), "." + e), i.data});
                if (e == "cs") u.scripts = true;
            }
            for (auto& [g, i] : u.items) if (extOf(i.path) == "unity") { Json s = u.scene(documents(i.data)); if (s["entities"].size()) u.out.scenes[stemOf(i.path)] = s; }
            // pictures that no model uses: icons, skies, sprites
            for (auto& [g, i] : u.items) { const std::string e = extOf(i.path); if ((e == "png" || e == "jpg" || e == "jpeg") && !u.pictures.count(g)) u.out.files.push_back({u.fresh(stemOf(i.path), "." + e), i.data}); }
        } else {
            std::string own;
            u.out.error = u.index(fs::absolute(path8(path), ec), own);
            if (!u.out.error.empty()) return std::move(u.out);
            if (own.empty()) { own = "this"; Item it; it.path = path; it.file = path8(path); u.items[own] = it; }
            if (ext == "unity") { Json s = u.scene(documents(u.data(u.items[own]))); if (s["entities"].size()) u.out.scenes[stemOf(u.items[own].path)] = s; }
            else if (!u.file(own).empty()) u.out.prefabs++;
        }
    } catch (const std::exception& e) { u.out.error = e.what(); }
    u.finish();
    return std::move(u.out);
}

}  // namespace vxe::convert
