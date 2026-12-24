// A .blend file read without Blender. The format describes itself: the block DNA1 lists every structure with its fields, so the reader asks for
// fields by name and works for old and new files alike. Written from the published description of the format and from test files; no code of Blender.
// Only what a file stores can come along: meshes as they were edited, materials, places. What Blender computes (modifiers, animation) needs Blender.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <unordered_map>

#include "../../../third_party/zstd/zstd_api.h"
#include "interchange.h"

namespace vxe::convert {

namespace {

struct Field { std::string type; size_t at = 0, size = 0; int count = 1; bool pointer = false; };
struct Struct { std::string name; size_t size = 0; std::unordered_map<std::string, Field> fields; };
struct Block { char code[5] = {}; int kind = 0; uint64_t old = 0; size_t at = 0, size = 0; uint32_t group = 0; };

class File;
/** A place in the file, seen as a structure; reads outside of its block give zeros. */
struct Ref {
    const File* f = nullptr;
    const Block* b = nullptr;
    size_t at = 0;                                              // from the start of the block
    const Struct* s = nullptr;
    explicit operator bool() const { return b != nullptr; }
    bool operator==(const Ref& o) const { return b == o.b && at == o.at; }
    const Field* field(const char* n) const { if (!s) return nullptr; const auto i = s->fields.find(n); return i == s->fields.end() ? nullptr : &i->second; }
    bool has(const char* n) const { return field(n) != nullptr; }
    double num(const char* n, int i = 0, double other = 0) const;
    std::string str(const char* n) const;
    uint64_t address(const char* n, int i = 0) const;
    Ref to(const char* n, const char* as = nullptr) const;       // follows a pointer
    Ref item(size_t i, size_t step, const char* as = nullptr) const;   // of an array; new files number their blocks, so addresses cannot be added to
    Ref in(const char* n) const;                                // a structure inside of this one
    std::vector<Ref> list(const char* n, const char* as) const;  // a linked list
    std::string id() const { return in("id").str("name").substr(0, 2).size() == 2 ? in("id").str("name").substr(2) : ""; }
};

class File {
public:
    Bytes d;
    std::vector<Block> blocks;
    std::vector<Struct> structs;                                // as the file numbers them
    std::unordered_map<std::string, int> byName;
    // Blocks by what the file calls them. A name is only certain among the blocks that follow one object ("DATA" belongs to the head before it):
    // the same one comes again elsewhere, and new files simply count from one.
    std::vector<uint32_t> sorted, heads;
    size_t ptr = 8;

    template <class T> T get(size_t at) const { T v{}; if (at <= d.size() && sizeof(T) <= d.size() - at) std::memcpy(&v, d.data() + at, sizeof(T)); return v; }
    uint64_t pointer(size_t at) const { return ptr == 8 ? get<uint64_t>(at) : get<uint32_t>(at); }
    const Struct* named(const char* n) const { const auto i = byName.find(n); return i == byName.end() ? nullptr : &structs[(size_t)i->second]; }

    Ref find(uint64_t address, const char* as, const Block* from) const {
        if (!address) return {};
        const auto look = [&](const std::vector<uint32_t>& in, uint32_t group) -> const Block* {
            auto i = std::upper_bound(in.begin(), in.end(), std::pair{group, address}, [&](const std::pair<uint32_t, uint64_t>& a, uint32_t b) { return a < std::pair{&in == &heads ? 0 : blocks[b].group, blocks[b].old}; });
            if (i == in.begin()) return nullptr;
            const Block& b = blocks[*--i];
            return (&in == &heads || b.group == group) && address - b.old < std::max<size_t>(b.size, 1) ? &b : nullptr;
        };
        const Block* b = look(sorted, from->group);
        if (!b) b = look(heads, 0);
        if (!b) return {};
        const Struct* s = as ? named(as) : (size_t)b->kind < structs.size() ? &structs[(size_t)b->kind] : nullptr;
        return {this, b, (size_t)(address - b->old), s};
    }

    std::string open() {
        if (d.size() >= 4 && get<uint32_t>(0) == 0xFD2FB528u) {   // new files are packed with zstd, in many frames
            Bytes out;
            ZSTD_DStream* z = ZSTD_createDStream();
            ZSTD_inBuffer in{d.data(), d.size(), 0};
            Bytes piece(1 << 20);
            bool good = true;
            while (in.pos < in.size && good) {
                ZSTD_outBuffer o{piece.data(), piece.size(), 0};
                const size_t before = in.pos, r = ZSTD_decompressStream(z, &o, &in);
                if (ZSTD_isError(r) || (in.pos == before && !o.pos)) good = false;
                else if (out.size() + o.pos > ((size_t)4 << 30)) good = false;
                else out.insert(out.end(), piece.begin(), piece.begin() + (ptrdiff_t)o.pos);
            }
            for (bool more = good; more;) {                       // what is still inside after the last byte went in
                ZSTD_outBuffer o{piece.data(), piece.size(), 0};
                const size_t r = ZSTD_decompressStream(z, &o, &in);
                more = !ZSTD_isError(r) && o.pos == piece.size();
                if (!ZSTD_isError(r)) out.insert(out.end(), piece.begin(), piece.begin() + (ptrdiff_t)o.pos);
            }
            ZSTD_freeDStream(z);
            if (!good) return "the file is damaged";
            d.swap(out);
        }
        if (d.size() >= 2 && d[0] == 0x1F && d[1] == 0x8B) { Bytes o; if (!unzip(d, o)) return "the file is damaged"; d.swap(o); }
        if (d.size() < 32 || std::memcmp(d.data(), "BLENDER", 7)) return "this is not a file of Blender";
        size_t p;
        const bool wide = d[7] >= '0' && d[7] <= '9';               // Blender 5: the head says its own length
        if (wide) p = (size_t)(d[7] - '0') * 10 + (size_t)(d[8] - '0');
        else { p = 12; ptr = d[7] == '_' ? 4 : 8; if (d[8] == 'V') return "files from big-endian computers cannot be read"; }
        if (p < 12 || p > 64) return "the file is damaged";
        size_t dna = 0, dnaSize = 0;
        uint32_t group = 0;
        while (p + 20 <= d.size()) {
            Block b;
            std::memcpy(b.code, d.data() + p, 4);
            int64_t size;
            if (wide) { b.kind = get<int32_t>(p + 4); b.old = get<uint64_t>(p + 8); size = get<int64_t>(p + 16); p += 32; }
            else { size = get<int32_t>(p + 4); b.old = pointer(p + 8); b.kind = get<int32_t>(p + 8 + ptr); p += 16 + ptr; }
            if (!std::strncmp(b.code, "ENDB", 4)) break;
            if (size < 0 || (uint64_t)size > d.size() - std::min(p, d.size())) return "the file ends too early";
            b.at = p; b.size = (size_t)size; p += b.size;
            if (!std::strncmp(b.code, "DNA1", 4)) { dna = b.at; dnaSize = b.size; }
            else {
                if (std::strncmp(b.code, "DATA", 4)) group++;
                b.group = group;
                blocks.push_back(b);
            }
        }
        if (!dna) return "the file does not say how it is built";
        // ---- the description of the structures
        const size_t end = dna + dnaSize;
        size_t q = dna + 8;
        const auto count = [&] { const int32_t n = get<int32_t>(q); q += 4; return n < 0 || n > 1000000 ? 0 : n; };
        const auto texts = [&](int n) { std::vector<std::string> v; for (int i = 0; i < n && q < end; i++) { size_t e = q; while (e < end && d[e]) e++; v.emplace_back((const char*)d.data() + q, e - q); q = e + 1; } return v; };
        const auto next = [&] { q = dna + ((q - dna + 3) & ~(size_t)3) + 4; };
        const std::vector<std::string> names = texts(count());
        next();
        const std::vector<std::string> types = texts(count());
        next();
        std::vector<size_t> sizes;
        for (size_t i = 0; i < types.size(); i++, q += 2) sizes.push_back(get<uint16_t>(q));
        next();
        const int n = count();
        for (int i = 0; i < n && q < end; i++) {
            const size_t t = get<uint16_t>(q), c = get<uint16_t>(q + 2);
            q += 4;
            if (t >= types.size()) return "the file is damaged";
            Struct s;
            s.name = types[t]; s.size = sizes[t];
            size_t at = 0;
            for (size_t k = 0; k < c && q < end; k++, q += 4) {
                const size_t ft = get<uint16_t>(q), fn = get<uint16_t>(q + 2);
                if (ft >= types.size() || fn >= names.size()) return "the file is damaged";
                Field f;
                f.type = types[ft]; f.at = at;
                const std::string& w = names[fn];
                f.pointer = w[0] == '*' || w[0] == '(';
                std::string plain;
                for (size_t j = 0; j < w.size(); j++) {
                    if (w[j] == '[') f.count *= std::max(1, std::atoi(w.c_str() + j + 1));
                    if (w[j] == '[' || w[j] == ')') { if (w[j] == ')') break; while (j < w.size() && w[j] != ']') j++; continue; }
                    if (w[j] != '*' && w[j] != '(') plain += w[j];
                }
                f.size = f.pointer ? ptr : sizes[ft];
                at += f.size * (size_t)f.count;
                s.fields[plain] = f;
            }
            byName[s.name] = (int)structs.size();
            structs.push_back(std::move(s));
        }
        for (uint32_t i = 0; i < blocks.size(); i++) if (blocks[i].old) { sorted.push_back(i); if (std::strncmp(blocks[i].code, "DATA", 4)) heads.push_back(i); }
        std::stable_sort(sorted.begin(), sorted.end(), [&](uint32_t a, uint32_t b) { return std::pair{blocks[a].group, blocks[a].old} < std::pair{blocks[b].group, blocks[b].old}; });
        std::stable_sort(heads.begin(), heads.end(), [&](uint32_t a, uint32_t b) { return blocks[a].old < blocks[b].old; });
        return "";
    }

    std::vector<Ref> all(const char* code, const char* as) const {
        std::vector<Ref> v;
        for (const Block& b : blocks) if (!std::strncmp(b.code, code, 4) || (std::strlen(code) == 2 && !std::strncmp(b.code, code, 2) && !b.code[2])) v.push_back({this, &b, 0, named(as)});
        return v;
    }
    static bool unzip(const Bytes& in, Bytes& out);
};

double Ref::num(const char* n, int i, double other) const {
    const Field* g = field(n);
    if (!g || g->pointer || i >= g->count || at + g->at + g->size * (size_t)(i + 1) > b->size) return other;
    const size_t p = b->at + at + g->at + g->size * (size_t)i;
    const std::string& t = g->type;
    if (t == "float") return f->get<float>(p);
    if (t == "double") return f->get<double>(p);
    if (t == "int" || t == "int32_t") return f->get<int32_t>(p);
    if (t == "short") return f->get<int16_t>(p);
    if (t == "ushort" || t == "uint16_t") return f->get<uint16_t>(p);
    if (t == "char" || t == "int8_t") return f->get<int8_t>(p);
    if (t == "uchar" || t == "uint8_t") return f->get<uint8_t>(p);
    if (t == "int64_t") return (double)f->get<int64_t>(p);
    if (g->size == 4) return f->get<uint32_t>(p);
    return other;
}
std::string Ref::str(const char* n) const {
    const Field* g = field(n);
    if (!g) return "";
    if (g->pointer) { const Ref t = to(n); if (!t) return ""; const char* c = (const char*)f->d.data() + t.b->at + t.at; const size_t most = t.b->size - t.at; return std::string(c, strnlen(c, most)); }
    if (at + g->at + (size_t)g->count > b->size) return "";
    const char* c = (const char*)f->d.data() + b->at + at + g->at;
    return std::string(c, strnlen(c, (size_t)g->count));
}
uint64_t Ref::address(const char* n, int i) const {
    const Field* g = field(n);
    if (!g || !g->pointer || at + g->at + g->size * (size_t)(i + 1) > b->size) return 0;
    return f->pointer(b->at + at + g->at + g->size * (size_t)i);
}
Ref Ref::to(const char* n, const char* as) const {
    const uint64_t a = address(n);
    if (!a) return {};
    return f->find(a, as, b);
}
Ref Ref::item(size_t i, size_t step, const char* as) const { return b && i < (b->size - at) / std::max<size_t>(step, 1) ? Ref{f, b, at + i * step, as ? f->named(as) : s} : Ref{}; }
Ref Ref::in(const char* n) const { const Field* g = field(n); return g && !g->pointer ? Ref{f, b, at + g->at, f->named(g->type.c_str())} : Ref{}; }
std::vector<Ref> Ref::list(const char* n, const char* as) const {
    std::vector<Ref> v;
    const Ref l = in(n);
    if (!l) return v;
    std::set<uint64_t> seen;
    for (uint64_t a = l.address("first"); a && seen.insert(a).second;) { const Ref r = f->find(a, as, b); if (!r) break; v.push_back(r); a = r.address("next"); }
    return v;
}

extern "C" char* stbi_zlib_decode_noheader_malloc(char const* buffer, int len, int* outlen);
bool File::unzip(const Bytes& in, Bytes& out) {
    if (in.size() < 20 || in.size() > 0x7FFFFFFF) return false;
    size_t p = 10;
    const uint8_t flags = in[3];
    if (flags & 4) { p += 2 + (size_t)in[10] + ((size_t)in[11] << 8); }
    for (int k : {8, 16}) if (flags & k) { while (p < in.size() && in[p]) p++; p++; }
    if (flags & 2) p += 2;
    if (p >= in.size()) return false;
    int n = 0;
    char* r = stbi_zlib_decode_noheader_malloc((const char*)in.data() + p, (int)(in.size() - p), &n);
    if (!r) return false;
    out.assign((const uint8_t*)r, (const uint8_t*)r + n);
    std::free(r);
    return true;
}

// ---------------------------------------------------------------- materials

struct Look { int index = -1; float scale[2] = {1, 1}, move[2] = {0, 0}; };     // the engine has no tiling inside of a model: it goes into the mesh

class Nodes {
public:
    Nodes(Ref tree) : links(tree.list("links", "bNodeLink")), nodes(tree.list("nodes", "bNode")) {}
    std::vector<Ref> links, nodes;
    static std::string kind(const Ref& n) { return n.str("idname"); }
    Ref input(const Ref& node, std::initializer_list<const char*> names) const {
        if (!node) return {};
        const std::vector<Ref> v = node.list("inputs", "bNodeSocket");
        for (const char* n : names) for (const Ref& s : v) if (s.str("identifier") == n || s.str("name") == n) return s;
        return {};
    }
    /** What is plugged in; `socket`: which output. Through reroutes. */
    Ref from(const Ref& socket, std::string* output = nullptr) const {
        Ref at = socket;
        for (int guard = 0; at && guard < 32; guard++) {
            Ref found;
            for (const Ref& l : links) if (l.to("tosock", "bNodeSocket") == at) { found = l; break; }
            if (!found) return {};
            const Ref n = found.to("fromnode", "bNode");
            if (output) *output = found.to("fromsock", "bNodeSocket").str("name");
            if (kind(n) != "NodeReroute") return n;
            const auto in = n.list("inputs", "bNodeSocket");
            at = in.empty() ? Ref{} : in[0];
        }
        return {};
    }
    static double value(const Ref& socket, int i, double other) {
        if (!socket) return other;
        const Ref v = socket.to("default_value");
        if (!v) return other;
        const std::string k = socket.str("idname");
        const Ref t = v.f->find(socket.address("default_value"), k.find("Color") != std::string::npos ? "bNodeSocketValueRGBA" : k.find("Vector") != std::string::npos ? "bNodeSocketValueVector" : "bNodeSocketValueFloat", socket.b);
        return t.num("value", i, other);
    }
    /** The first picture upstream, and on the way which channel is taken and whether it is turned round. */
    Ref picture(const Ref& socket, int* channel, bool* invert, float* strength, Look* look, int depth = 0) const {
        std::string out;
        const Ref n = from(socket, &out);
        if (!n || depth > 24) return {};
        const std::string k = kind(n);
        if (k == "ShaderNodeTexImage" || k == "ShaderNodeTexEnvironment") {
            if (channel && out == "Alpha") *channel = 3;
            if (look) {
                const Ref m = from(input(n, {"Vector"}));
                if (kind(m) == "ShaderNodeMapping") {
                    const Ref s = input(m, {"Scale"}), l = input(m, {"Location"});
                    for (int i = 0; i < 2; i++) { look->scale[i] = (float)value(s, i, 1); look->move[i] = (float)value(l, i, 0); }
                }
            }
            return n;
        }
        if (channel && (k == "ShaderNodeSeparateColor" || k == "ShaderNodeSeparateRGB")) *channel = out == "Green" || out == "G" ? 1 : out == "Blue" || out == "B" ? 2 : 0;
        if (invert && k == "ShaderNodeInvert") *invert = !*invert;
        if (strength && k == "ShaderNodeNormalMap") *strength = (float)value(input(n, {"Strength"}), 0, 1);
        if (strength && k == "ShaderNodeBump") return {};           // a height, not a normal
        for (const Ref& s : n.list("inputs", "bNodeSocket")) if (const Ref r = picture(s, channel, invert, strength, look, depth + 1)) return r;
        return {};
    }
    /** The shader that says the most, upstream from the output. */
    Ref shader(const Ref& socket, const char* wanted, int depth = 0) const {
        const Ref n = from(socket);
        if (!n || depth > 24) return {};
        const std::string k = kind(n);
        if (k == wanted) return n;
        for (const Ref& s : n.list("inputs", "bNodeSocket")) if (s.str("idname") == "NodeSocketShader") if (const Ref r = shader(s, wanted, depth + 1)) return r;
        return {};
    }
};

class Reader {
public:
    Reader(File& f, const Finder& find, Model& out) : f(f), finder(find), out(out) {}
    File& f;
    const Finder& finder;
    Model& out;
    std::unordered_map<const Block*, Look> looks;
    std::unordered_map<const Block*, int> pictures;
    std::set<std::string> modifiers;
    bool bones = false, moves = false;

    int image(const Ref& node) {
        const Ref im = node ? node.to("id", "Image") : Ref{};
        if (!im) return -1;
        if (const auto i = pictures.find(im.b); i != pictures.end()) return i->second;
        std::string path = im.str("name"), name = im.id();
        Ref packed = im.to("packedfile", "PackedFile");
        if (!packed) for (const Ref& p : im.list("packedfiles", "ImagePackedFile")) if ((packed = p.to("packedfile", "PackedFile"))) break;
        Bytes b;
        if (packed) {
            const Ref data = packed.to("data");
            const size_t n = (size_t)std::max(0.0, packed.num("size"));
            if (data && n <= data.b->size - data.at) b.assign(f.d.data() + data.b->at + data.at, f.d.data() + data.b->at + data.at + n);
        } else if (!path.empty() && finder) {
            if (path.compare(0, 2, "//") == 0) path = path.substr(2);
            finder(path, b);
        }
        const std::string leaf = path.substr(path.find_last_of("/\\") + 1);
        if (b.empty()) out.notes.push_back("The picture " + (leaf.empty() ? name : leaf) + " was not found");
        return pictures[im.b] = b.empty() ? -1 : addImage(out, leaf.empty() ? name : leaf, b);
    }

    Look material(const Ref& m) {
        if (!m) return {};
        if (const auto i = looks.find(m.b); i != looks.end()) return i->second;
        Material a;
        Look look;
        a.name = m.id();
        a.base[0] = (float)m.num("r", 0, 0.8); a.base[1] = (float)m.num("g", 0, 0.8); a.base[2] = (float)m.num("b", 0, 0.8);
        a.rough = (float)m.num("roughness", 0, 0.5); a.metal = (float)m.num("metallic");
        a.twoSided = !((int)m.num("blend_flag") & 4);                // "backface culling" is off as a rule
        if (const Ref tree = m.to("nodetree", "bNodeTree"); tree && m.num("use_nodes", 0, 1)) {
            const Nodes n(tree);
            Ref end;
            for (const Ref& o : n.nodes) if (Nodes::kind(o) == "ShaderNodeOutputMaterial" && (!end || ((int)o.num("flag") & 64))) end = o;
            const Ref surface = n.input(end, {"Surface"});
            Ref s = n.shader(surface, "ShaderNodeBsdfPrincipled");
            const auto colour = [&](const Ref& socket, float* c, int& tex, bool place) {
                for (int i = 0; i < 3; i++) c[i] = (float)Nodes::value(socket, i, c[i]);
                const Ref up = n.from(socket);
                if (!up) return;
                Look l;
                const Ref p = n.picture(socket, nullptr, nullptr, nullptr, &l);
                tex = image(p);
                if (tex >= 0) { c[0] = c[1] = c[2] = 1; if (place) { l.index = look.index; look = l; } }
                else if (Nodes::kind(up) == "ShaderNodeRGB") { const auto o = up.list("outputs", "bNodeSocket"); if (!o.empty()) for (int i = 0; i < 3; i++) c[i] = (float)Nodes::value(o[0], i, c[i]); }
                else if (!p) out.notes.push_back("The colour of " + a.name + " is computed in Blender; bake it into a picture to take it along");
            };
            if (s) {
                colour(n.input(s, {"Base Color"}), a.base, a.baseTex, true);
                a.rough = (float)Nodes::value(n.input(s, {"Roughness"}), 0, 0.5);
                a.metal = (float)Nodes::value(n.input(s, {"Metallic"}), 0, 0);
                a.base[3] = (float)Nodes::value(n.input(s, {"Alpha"}), 0, 1);
                a.coat = (float)Nodes::value(n.input(s, {"Coat Weight", "Clearcoat"}), 0, 0);
                a.sheen = (float)Nodes::value(n.input(s, {"Sheen Weight", "Sheen"}), 0, 0);
                int metalChannel = 0, roughChannel = 0, alphaChannel = 0;
                bool invert = false;
                const int metal = image(n.picture(n.input(s, {"Metallic"}), &metalChannel, nullptr, nullptr, nullptr)), rough = image(n.picture(n.input(s, {"Roughness"}), &roughChannel, &invert, nullptr, nullptr));
                a.metalRoughTex = metalRough(out, metal, metalChannel, rough, roughChannel, invert);
                if (metal >= 0) a.metal = 1;
                if (rough >= 0) a.rough = 1;
                a.normalTex = image(n.picture(n.input(s, {"Normal"}), nullptr, nullptr, &a.normalScale, nullptr));
                const Ref alpha = n.input(s, {"Alpha"});
                if (n.from(alpha) && n.picture(alpha, &alphaChannel, nullptr, nullptr, nullptr)) { a.alpha = (int)m.num("blend_method") == 5 ? 2 : 1; a.base[3] = 1; }
                else if (a.base[3] < 0.999f) a.alpha = 2;
                const double glass = Nodes::value(n.input(s, {"Transmission Weight", "Transmission"}), 0, 0);
                if (glass > 0.01) { a.glass = (float)std::min(glass, 1.0); a.bend = (float)std::clamp(Nodes::value(n.input(s, {"IOR"}), 0, 1.45), 1.0, 4.0); }
                const double power = Nodes::value(n.input(s, {"Emission Strength"}), 0, 1);
                const Ref e = n.input(s, {"Emission Color", "Emission"});
                float c[3] = {0, 0, 0};
                if (power > 0) colour(e, c, a.emissiveTex, false);
                const float most = std::max({c[0], c[1], c[2]});
                if (most * power > 1e-4) { for (int i = 0; i < 3; i++) a.emissive[i] = c[i] * (float)std::min(1.0, power); a.emissivePower = (float)std::max(1.0, power); }
            } else if ((s = n.shader(surface, "ShaderNodeBsdfGlass")) || (s = n.shader(surface, "ShaderNodeBsdfRefraction"))) {
                colour(n.input(s, {"Color"}), a.base, a.baseTex, true);
                a.rough = (float)Nodes::value(n.input(s, {"Roughness"}), 0, 0);
                a.glass = 1;
                a.bend = (float)std::clamp(Nodes::value(n.input(s, {"IOR"}), 0, 1.45), 1.0, 4.0);
            } else if ((s = n.shader(surface, "ShaderNodeEmission"))) {
                float c[3] = {1, 1, 1};
                colour(n.input(s, {"Color"}), c, a.emissiveTex, true);
                const double power = Nodes::value(n.input(s, {"Strength"}), 0, 1);
                for (int i = 0; i < 3; i++) { a.base[i] = 0; a.emissive[i] = c[i] * (float)std::min(1.0, power); }
                a.emissivePower = (float)std::max(1.0, power);
            } else if ((s = n.shader(surface, "ShaderNodeBsdfDiffuse"))) { colour(n.input(s, {"Color"}), a.base, a.baseTex, true); a.rough = 1; }
            else if ((s = n.shader(surface, "ShaderNodeBsdfAnisotropic")) || (s = n.shader(surface, "ShaderNodeBsdfGlossy"))) { colour(n.input(s, {"Color"}), a.base, a.baseTex, true); a.metal = 1; a.rough = (float)Nodes::value(n.input(s, {"Roughness"}), 0, 0.5); }
            else if ((s = n.shader(surface, "ShaderNodeBsdfGlass"))) { colour(n.input(s, {"Color"}), a.base, a.baseTex, true); a.alpha = 2; a.base[3] = 0.15f; a.rough = (float)Nodes::value(n.input(s, {"Roughness"}), 0, 0); }
        }
        look.index = (int)out.materials.size();
        out.materials.push_back(a);
        return looks[m.b] = look;
    }

    // ------------------------------------------------------------ meshes

    struct Layer { const uint8_t* p = nullptr; size_t step = 0; size_t count = 0; explicit operator bool() const { return p != nullptr; } };
    Layer raw(const Ref& r, size_t step) const { Layer l; if (r) { l.p = f.d.data() + r.b->at + r.at; l.step = step; l.count = (r.b->size - r.at) / step; } return l; }
    /** A layer of the old kind, by its number and name ("" = the one in use). */
    Layer custom(const Ref& mesh, const char* domain, int type, const char* name, size_t step) const {
        const Ref c = mesh.in(domain);
        const Ref base = c ? c.to("layers") : Ref{};
        const Struct* s = f.named("CustomDataLayer");
        if (!base || !s) return {};
        int nth = 0;
        Layer first;
        for (int i = 0; i < (int)c.num("totlayer"); i++) {
            const Ref l = base.item((size_t)i, s->size, "CustomDataLayer");
            if (!l || (int)l.num("type") != type || (*name && l.str("name") != name)) continue;
            const Layer a = raw(l.to("data"), step);
            if (*name) return a;
            if (!nth) first = a;
            if (nth++ == (int)l.num("active_rnd")) return a;
        }
        return first;
    }
    /** A layer of the new kind (Blender 5): `domain` 0 corner points, 1 edges, 2 faces, 3 corners. `one`: the same value for all. */
    Layer attribute(const Ref& mesh, int domain, int type, const std::string& name, size_t step, bool& one) const {
        one = false;
        const Ref a = mesh.in("attribute_storage");
        const Struct* s = f.named("Attribute");
        const Ref base = a ? a.to("dna_attributes") : Ref{};
        if (!base || !s) return {};
        Layer first;
        for (int i = 0; i < (int)a.num("dna_attributes_num"); i++) {
            const Ref l = base.item((size_t)i, s->size, "Attribute");
            if (!l || (int)l.num("domain") != domain || (int)l.num("data_type") != type) continue;
            const bool same = !name.empty() && l.str("name") == name;
            if (!name.empty() && !same) continue;
            const bool single = (int)l.num("storage_type") == 1;
            const Ref h = l.to("data", single ? "AttributeSingle" : "AttributeArray");
            const Layer r = raw(h ? h.to("data") : Ref{}, step);
            if (!r) continue;
            if (!first) { first = r; one = single || (h && !single && h.num("is_single") != 0); }
            if (same) return r;
        }
        return first;
    }
    template <class T> static T at(const Layer& l, size_t i, size_t offset = 0) { T v{}; if (i < l.count) std::memcpy(&v, l.p + i * l.step + offset, sizeof(T)); return v; }

    struct Geometry { std::vector<V3> pos; std::vector<uint32_t> start, vert; std::vector<int> material; std::vector<uint8_t> smooth; std::vector<V3> normal; std::vector<float> uv; };

    Geometry geometry(const Ref& m) const {
        Geometry g;
        const size_t nv = (size_t)std::max(0.0, m.num("totvert")), np = (size_t)std::max(0.0, m.num("totpoly")), nl = (size_t)std::max(0.0, m.num("totloop")), ne = (size_t)std::max(0.0, m.num("totedge"));
        if (nv > f.d.size() || np > f.d.size() || nl > f.d.size() || ne > f.d.size()) return g;
        bool one = false, sharpAll = false;
        Layer pos = custom(m, "vdata", 48, "position", 12);
        if (!pos) pos = attribute(m, 0, 7, "position", 12, one);
        if (!pos) { const Struct* s = f.named("MVert"); pos = custom(m, "vdata", 0, "", s ? s->size : 16); if (!pos) pos = raw(m.to("mvert"), s ? s->size : 16); }
        if (pos.count < nv) return g;
        for (size_t i = 0; i < nv; i++) { float v[3]; std::memcpy(v, pos.p + i * pos.step, 12); g.pos.push_back(std::isfinite(v[0] + v[1] + v[2]) ? V3(v[0], v[2], -v[1]) : V3()); }
        // corners
        Layer vert = custom(m, "ldata", 11, ".corner_vert", 4), edge = custom(m, "ldata", 11, ".corner_edge", 4);
        if (!vert) { vert = attribute(m, 3, 3, ".corner_vert", 4, one); edge = attribute(m, 3, 3, ".corner_edge", 4, one); }
        size_t edgeAt = 0;
        if (!vert) { vert = custom(m, "ldata", 26, "", 8); if (!vert) vert = raw(m.to("mloop"), 8); edge = vert; edgeAt = 4; }
        if (vert.count < nl) return g;
        for (size_t i = 0; i < nl; i++) { const uint32_t v = at<uint32_t>(vert, i); if (v >= nv) return {}; g.vert.push_back(v); }
        // faces
        const Struct* mp = f.named("MPoly");
        Layer poly = custom(m, "pdata", 25, "", mp ? mp->size : 12);
        if (!poly && m.address("mpoly")) poly = raw(m.to("mpoly"), mp ? mp->size : 12);
        const Layer offsets = raw(m.to("poly_offset_indices"), 4);
        bool oneMaterial = false;
        Layer mat = custom(m, "pdata", 11, "material_index", 4);
        if (!mat) mat = attribute(m, 2, 3, "material_index", 4, oneMaterial);
        Layer flat = custom(m, "pdata", 50, "sharp_face", 1);
        if (!flat) flat = attribute(m, 2, 0, "sharp_face", 1, sharpAll);
        std::vector<uint32_t> size;
        if (offsets.count > np) for (size_t i = 0; i < np; i++) { g.start.push_back(at<uint32_t>(offsets, i)); size.push_back(at<uint32_t>(offsets, i + 1) - at<uint32_t>(offsets, i)); }
        else if (poly.count >= np) for (size_t i = 0; i < np; i++) { g.start.push_back(at<uint32_t>(poly, i)); size.push_back(at<uint32_t>(poly, i, 4)); }
        else return {};
        for (size_t i = 0; i < np; i++) if (size[i] > nl || g.start[i] > nl - size[i]) return {};
        const bool old = offsets.count <= np;
        for (size_t i = 0; i < np; i++) {
            g.material.push_back(mat ? at<int32_t>(mat, oneMaterial ? 0 : i) : old ? at<int16_t>(poly, i, 8) : 0);
            g.smooth.push_back(flat ? !at<uint8_t>(flat, sharpAll ? 0 : i) : old ? (at<uint8_t>(poly, i, 10) & 1) : 1);
        }
        // ---- normals: corners of smooth faces share one across edges that are not sharp
        std::vector<V3> face(np);
        std::vector<uint32_t> owner(nl, 0);
        for (size_t i = 0; i < np; i++) {
            V3 n;
            for (uint32_t k = 0; k < size[i]; k++) { const V3 a = g.pos[g.vert[g.start[i] + k]], b = g.pos[g.vert[g.start[i] + (k + 1) % size[i]]]; n += V3((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)); owner[g.start[i] + k] = (uint32_t)i; }
            face[i] = n.norm();
        }
        bool oneEdge = false;
        Layer sharp = custom(m, "edata", 50, "sharp_edge", 1);
        if (!sharp) sharp = attribute(m, 1, 0, "sharp_edge", 1, oneEdge);
        const Struct* me = f.named("MEdge");
        const Layer edges = custom(m, "edata", 3, "", me ? me->size : 12);
        const bool byAngle = (int)m.num("flag") & 32;             // before 4.1: smooth only up to an angle
        const float limit = byAngle ? std::cos((float)m.num("smoothresh", 0, 0.5236)) : -2;
        std::vector<uint32_t> join(nl);
        for (size_t i = 0; i < nl; i++) join[i] = (uint32_t)i;
        const auto root = [&](uint32_t i) { while (join[i] != i) i = join[i] = join[join[i]]; return i; };
        std::vector<int64_t> before(ne, -1);
        for (size_t c = 0; c < nl; c++) {
            const uint32_t e = at<uint32_t>(edge, c, edgeAt);
            if (e >= ne) continue;
            if (before[e] < 0) { before[e] = (int64_t)c; continue; }
            const uint32_t o = (uint32_t)before[e], fa = owner[c], fb = owner[o];
            if (!g.smooth[fa] || !g.smooth[fb] || (sharp && at<uint8_t>(sharp, oneEdge ? 0 : e)) || (byAngle && edges && (at<uint16_t>(edges, e, me && me->fields.count("flag") ? me->fields.at("flag").at : 10) & 512)) || (byAngle && face[fa].dot(face[fb]) < limit)) continue;
            const auto next = [&](uint32_t x) { const uint32_t w = owner[x], s = g.start[w]; return s + (x - s + 1) % size[w]; };
            const uint32_t c0 = (uint32_t)c, c1 = next(c0), o0 = o, o1 = next(o0);
            for (const auto& [a, b] : {std::pair{c0, o0}, {c0, o1}, {c1, o0}, {c1, o1}}) if (g.vert[a] == g.vert[b]) join[root(a)] = root(b);
        }
        std::vector<V3> sum(nl);
        for (size_t i = 0; i < np; i++) for (uint32_t k = 0; k < size[i]; k++) {
            const uint32_t c = g.start[i] + k;
            const V3 p = g.pos[g.vert[c]], a = (g.pos[g.vert[g.start[i] + (k + 1) % size[i]]] - p).norm(), b = (g.pos[g.vert[g.start[i] + (k + size[i] - 1) % size[i]]] - p).norm();
            sum[root(c)] += face[i] * std::acos(std::clamp(a.dot(b), -1.0f, 1.0f));
        }
        for (size_t c = 0; c < nl; c++) { V3 n = sum[root((uint32_t)c)].norm(); g.normal.push_back(n.len() > 0.5f ? n : face[owner[c]]); }
        // ---- places on the texture
        Layer uv = custom(m, "ldata", 49, "", 8);
        if (!uv) uv = custom(m, "ldata", 16, "", f.named("MLoopUV") ? f.named("MLoopUV")->size : 12);
        if (!uv) { uv = attribute(m, 3, 6, m.str("default_uv_map_attribute"), 8, one); if (!uv) uv = attribute(m, 3, 6, "", 8, one); }
        if (uv.count >= nl) for (size_t i = 0; i < nl; i++) { g.uv.push_back(at<float>(uv, i)); g.uv.push_back(at<float>(uv, i, 4)); }
        g.start.push_back((uint32_t)nl);                          // the end of the last one, if they follow each other
        for (size_t i = 0; i < np; i++) if (g.start[i] + size[i] != g.start[i + 1]) { g.start.clear(); break; }
        return g;
    }

    /** A face with many corners into triangles, by cutting off ears. */
    static void cut(const Geometry& g, uint32_t from, uint32_t to, V3 n, std::vector<uint32_t>& t) {
        std::vector<uint32_t> v;
        for (uint32_t i = from; i < to; i++) v.push_back(i);
        const auto p = [&](uint32_t c) { return g.pos[g.vert[c]]; };
        if (v.size() == 4) {                                     // the shorter diagonal, unless it lies outside
            const V3 a = p(v[0]), b = p(v[1]), c = p(v[2]), d = p(v[3]);
            const bool ac = (b - a).cross(c - a).dot(n) > 0 && (c - a).cross(d - a).dot(n) > 0, bd = (c - b).cross(d - b).dot(n) > 0 && (d - b).cross(a - b).dot(n) > 0;
            if (ac && (!bd || (c - a).len() <= (d - b).len() * 1.0001f)) { t.insert(t.end(), {v[0], v[1], v[2], v[0], v[2], v[3]}); return; }
            if (bd) { t.insert(t.end(), {v[1], v[2], v[3], v[1], v[3], v[0]}); return; }
        }
        size_t i = 0, idle = 0;
        while (v.size() > 3 && v.size() < 20000) {
            const size_t k = v.size();
            const uint32_t a = v[(i + k - 1) % k], b = v[i % k], c = v[(i + 1) % k];
            const V3 A = p(a), B = p(b), C = p(c);
            bool ear = (B - A).cross(C - A).dot(n) > 0;
            if (ear && idle < k) for (uint32_t q : v) {
                if (q == a || q == b || q == c) continue;
                const V3 P = p(q);
                if ((B - A).cross(P - A).dot(n) > 0 && (C - B).cross(P - B).dot(n) > 0 && (A - C).cross(P - C).dot(n) > 0) { ear = false; break; }
            }
            if (ear || idle > 2 * k) { t.insert(t.end(), {a, b, c}); v.erase(v.begin() + (ptrdiff_t)(i % k)); idle = 0; i = i % k ? i % k - 1 : 0; }
            else { i = (i + 1) % k; idle++; }
        }
        for (size_t k = 1; k + 1 < v.size(); k++) t.insert(t.end(), {v[0], v[k], v[k + 1]});
    }

    std::unordered_map<const Block*, Geometry> shapes;
    std::map<std::pair<const Block*, std::vector<int>>, int> made;

    int mesh(const Ref& object, const Ref& m) {
        // the object may bring materials of its own
        const int slots = std::max((int)m.num("totcol"), (int)object.num("totcol"));
        const Ref own = object.to("mat"), bits = object.to("matbits"), shared = m.to("mat");
        std::vector<Look> look;
        std::vector<int> key;
        for (int i = 0; i < slots && i < 32767; i++) {
            const Ref b = bits.item((size_t)i, 1);
            const bool mine = b && f.d[b.b->at + b.at];
            const Ref slot = (mine ? own : shared).item((size_t)i, f.ptr);
            const Ref a = slot ? f.find(f.pointer(slot.b->at + slot.at), "Material", slot.b) : Ref{};
            look.push_back(material(a));
            key.push_back(look.back().index);
        }
        if (const auto i = made.find({m.b, key}); i != made.end()) return i->second;
        auto g = shapes.find(m.b);
        if (g == shapes.end()) g = shapes.emplace(m.b, geometry(m)).first;
        const Geometry& s = g->second;
        Mesh a;
        a.name = m.id();
        std::map<int, Part> parts;
        std::vector<uint32_t> t;
        for (size_t i = 0; i + 1 < s.start.size(); i++) {
            const int slot = std::clamp(s.material[i], 0, std::max(0, slots - 1));
            const Look l = look.empty() ? Look{} : look[(size_t)slot];
            Part& p = parts[slot];
            p.material = l.index;
            t.clear();
            const uint32_t from = s.start[i], to = s.start[i + 1];
            if (to - from < 3) continue;
            V3 n;
            for (uint32_t c = from; c < to; c++) { const V3 x = s.pos[s.vert[c]], y = s.pos[s.vert[c + 1 < to ? c + 1 : from]]; n += V3((x.y - y.y) * (x.z + y.z), (x.z - y.z) * (x.x + y.x), (x.x - y.x) * (x.y + y.y)); }
            cut(s, from, to, n.norm(), t);
            for (uint32_t c : t) {
                const V3 q = s.pos[s.vert[c]], r = s.normal[c];
                p.pos.insert(p.pos.end(), {q.x, q.y, q.z});
                p.normal.insert(p.normal.end(), {r.x, r.y, r.z});
                if (!s.uv.empty()) p.uv.insert(p.uv.end(), {s.uv[c * 2] * l.scale[0] + l.move[0], 1 - (s.uv[c * 2 + 1] * l.scale[1] + l.move[1])});
                p.index.push_back((uint32_t)p.index.size());
            }
        }
        for (auto& [k, p] : parts) if (!p.index.empty()) { weld(p); a.parts.push_back(std::move(p)); }
        const int at = a.parts.empty() ? -1 : (int)out.meshes.size();
        if (at >= 0) out.meshes.push_back(std::move(a));
        return made[{m.b, key}] = at;
    }

    // ------------------------------------------------------------ places

    static M4 place(const Ref& o) {
        const auto v = [&](const char* n, double d) { return V3((float)o.num(n, 0, d), (float)o.num(n, 1, d), (float)o.num(n, 2, d)); };
        const V3 t = v("loc", 0) + v("dloc", 0), s = v("size", 1) * v("dscale", 1);
        const auto axis = [](V3 a, float r) { const V3 n = a.norm(); const float k = std::sin(r / 2); return Quat(n.x * k, n.y * k, n.z * k, std::cos(r / 2)); };
        const int mode = (int)o.num("rotmode", 0, 1);
        const auto euler = [&](V3 r) {
            const Quat x = axis({1, 0, 0}, r.x), y = axis({0, 1, 0}, r.y), z = axis({0, 0, 1}, r.z);
            switch (mode) { case 2: return y * z * x; case 3: return z * x * y; case 4: return x * z * y; case 5: return y * x * z; case 6: return x * y * z; default: return z * y * x; }
        };
        Quat q;
        if (mode == 0) q = Quat((float)o.num("dquat", 1), (float)o.num("dquat", 2), (float)o.num("dquat", 3), (float)o.num("dquat", 0, 1)).norm() * Quat((float)o.num("quat", 1), (float)o.num("quat", 2), (float)o.num("quat", 3), (float)o.num("quat", 0, 1)).norm();
        else if (mode < 0) q = axis(v("drotAxis", 0), (float)o.num("drotAngle")) * axis(v("rotAxis", 0), (float)o.num("rotAngle"));
        else q = euler(v("drot", 0)) * euler(v("rot", 0));
        return trs(t, q, s);
    }
    /** Z up to Y up on both sides, then into place, turn and size. */
    static void split(const M4& z, Node& n) {
        M4 c = M4::identity(), back = M4::identity();
        c.m[5] = 0; c.m[6] = -1; c.m[9] = 1; c.m[10] = 0;
        back.m[5] = 0; back.m[6] = 1; back.m[9] = -1; back.m[10] = 0;
        const M4 m = c * z * back;
        n.t = V3(m.m[12], m.m[13], m.m[14]);
        V3 x(m.m[0], m.m[1], m.m[2]), y(m.m[4], m.m[5], m.m[6]), w(m.m[8], m.m[9], m.m[10]);
        n.s = V3(x.len(), y.len(), w.len());
        if (x.cross(y).dot(w) < 0) { n.s.x = -n.s.x; x = -x; }
        x = x.norm(); y = (y - x * x.dot(y)).norm(); w = x.cross(y);
        const float tr = x.x + y.y + w.z;
        Quat q;
        if (tr > 0) { const float k = 0.5f / std::sqrt(tr + 1); q = Quat((y.z - w.y) * k, (w.x - x.z) * k, (x.y - y.x) * k, 0.25f / k); }
        else if (x.x > y.y && x.x > w.z) { const float k = 2 * std::sqrt(std::max(1e-9f, 1 + x.x - y.y - w.z)); q = Quat(0.25f * k, (y.x + x.y) / k, (w.x + x.z) / k, (y.z - w.y) / k); }
        else if (y.y > w.z) { const float k = 2 * std::sqrt(std::max(1e-9f, 1 + y.y - x.x - w.z)); q = Quat((y.x + x.y) / k, 0.25f * k, (w.y + y.z) / k, (w.x - x.z) / k); }
        else { const float k = 2 * std::sqrt(std::max(1e-9f, 1 + w.z - x.x - y.y)); q = Quat((w.x + x.z) / k, (w.y + y.z) / k, 0.25f * k, (x.y - y.x) / k); }
        n.r = q.norm();
    }

    void collect(const Ref& c, std::vector<Ref>& objects, int depth) const {
        if (!c || depth > 64 || ((int)c.num("flag") & 4)) return;       // 4: not in renders
        for (const Ref& o : c.list("gobject", "CollectionObject")) { const Ref r = o.to("ob", "Object"); if (r && std::find(objects.begin(), objects.end(), r) == objects.end()) objects.push_back(r); }
        for (const Ref& k : c.list("children", "CollectionChild")) collect(k.to("collection", "Collection"), objects, depth + 1);
    }

    void place(const std::vector<Ref>& objects, int under, V3 origin, int depth) {
        std::unordered_map<const Block*, int> index;
        std::vector<Ref> all = objects;
        for (size_t i = 0; i < all.size(); i++) if (const Ref p = all[i].to("parent", "Object"); p && std::none_of(all.begin(), all.end(), [&](const Ref& r) { return r == p; })) all.push_back(p);
        const size_t first = out.nodes.size();
        for (size_t i = 0; i < all.size(); i++) { index[all[i].b] = (int)(first + i); out.nodes.emplace_back(); }
        for (size_t i = 0; i < all.size(); i++) {
            const Ref& o = all[i];
            Node n;
            n.name = o.id();
            M4 m = place(o);
            const Ref p = o.to("parent", "Object");
            // a parent may not be its own child
            bool ring = false;
            { Ref q = p; for (int k = 0; q && !ring && k < 1000; k++) { if (q == o) ring = true; q = q.to("parent", "Object"); } }
            if (p && !ring) { M4 inv = M4::identity(); if (o.has("parentinv")) for (int k = 0; k < 16; k++) inv.m[k] = (float)o.num("parentinv", k); m = inv * m; n.parent = index[p.b]; }
            else { n.parent = under; m = M4::translate(-origin) * m; }
            split(m, n);
            const int type = (int)o.num("type");
            const bool seen = i < objects.size() && !((int)o.num("restrictflag") & 4);
            const Ref data = o.to("data");
            if (type == 1 && seen && data) n.mesh = mesh(o, {data.f, data.b, data.at, f.named("Mesh")});
            if (type >= 2 && type <= 5 && seen) modifiers.insert("curves and text");
            if (type == 25) bones = true;
            if (seen) for (const Ref& w : o.list("modifiers", "ModifierData")) { if (const std::string s = w.str("name"); !s.empty()) { if (w.b->kind >= 0 && f.structs[(size_t)w.b->kind].name == "ArmatureModifierData") bones = true; else modifiers.insert(s); } }
            if (const Ref a = o.to("adt", "AnimData"); a && a.address("action")) moves = true;
            const int at = (int)(first + i);
            out.nodes[(size_t)at] = n;
            if (const Ref c = o.to("dup_group", "Collection"); c && seen && ((int)o.num("transflag") & 256) && depth < 8 && out.nodes.size() < 200000) {
                std::vector<Ref> v;
                collect(c, v, 0);
                place(v, at, V3((float)c.num("dupli_ofs", 0), (float)c.num("dupli_ofs", 1), (float)c.num("dupli_ofs", 2)), depth + 1);
            }
        }
    }

    std::string read(const std::string& name) {
        std::vector<Ref> objects;
        const auto scenes = f.all("SC", "Scene");
        // the scene that was open; the file says so in its GLOB block
        Ref scene = scenes.empty() ? Ref{} : scenes[0];
        for (const Ref& g : f.all("GLOB", "FileGlobal")) if (const Ref s = g.to("curscene", "Scene")) scene = s;
        if (scene) {
            collect(scene.to("master_collection", "Collection"), objects, 0);
            if (objects.empty()) for (const Ref& b : scene.list("base", "Base")) if (const Ref o = b.to("object", "Object")) objects.push_back(o);
        }
        if (objects.empty()) objects = f.all("OB", "Object");
        Node top;
        top.name = name;
        out.nodes.push_back(top);
        place(objects, 0, V3(), 0);
        if (out.meshes.empty()) return "there are no meshes in this file";
        std::string list;
        for (const std::string& s : modifiers) if (list.size() < 120) list += (list.empty() ? "" : ", ") + s;
        if (!list.empty()) out.notes.push_back("Without Blender these are left out: " + list);
        if (bones || moves) out.notes.push_back("Without Blender the bones and animations are left out");
        std::sort(out.notes.begin(), out.notes.end());
        out.notes.erase(std::unique(out.notes.begin(), out.notes.end()), out.notes.end());
        return "";
    }
};

}  // namespace

std::string readBlend(const Bytes& file, const std::string& name, const Finder& find, Model& out) {
    File f;
    f.d = file;
    if (std::string e = f.open(); !e.empty()) return e;
    return Reader(f, find, out).read(name);
}

}  // namespace vxe::convert
