// A .blend file read without Blender. The format describes itself: the block DNA1 lists every structure with its fields, so the reader asks for
// fields by name and works for old and new files alike. Written from the published description of the format and from test files; no code of Blender.
// The usual modifiers, skeletons and actions are worked out here; constraints, drivers, geometry nodes and simulations need Blender itself.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>

#include "../../../third_party/zstd/zstd_api.h"
#include "interchange.h"
#include "shape.h"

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

    /** The mesh as it lies in the file, before its modifiers. */
    Shape geometry(const Ref& m) const {
        Shape g;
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
        if (vert.count < nl) return Shape{};
        for (size_t i = 0; i < nl; i++) if (at<uint32_t>(vert, i) >= nv) return Shape{};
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
        // places on the texture
        Layer uv = custom(m, "ldata", 49, "", 8);
        if (!uv) uv = custom(m, "ldata", 16, "", f.named("MLoopUV") ? f.named("MLoopUV")->size : 12);
        if (!uv) { uv = attribute(m, 3, 6, m.str("default_uv_map_attribute"), 8, one); if (!uv) uv = attribute(m, 3, 6, "", 8, one); }
        const bool uvs = uv.count >= nl && nl;
        // edges that show, and those that hold when the mesh is made smooth
        bool oneEdge = false, oneCrease = false;
        Layer sharp = custom(m, "edata", 50, "sharp_edge", 1);
        if (!sharp) sharp = attribute(m, 1, 0, "sharp_edge", 1, oneEdge);
        const Struct* me = f.named("MEdge");
        const Layer edges = custom(m, "edata", 3, "", me ? me->size : 12);
        Layer crease = custom(m, "edata", 10, "crease_edge", 4);
        if (!crease) crease = custom(m, "edata", 30, "", 4);
        if (!crease) crease = attribute(m, 1, 5, "crease_edge", 4, oneCrease);
        const size_t flagAt = me && me->fields.count("flag") ? me->fields.at("flag").at : 10, creaseAt = me && me->fields.count("crease") ? me->fields.at("crease").at : 0;
        const bool byAngle = (int)m.num("flag") & 32;             // before 4.1: smooth only up to an angle
        g.limit = byAngle ? std::cos((float)m.num("smoothresh", 0, 0.5236)) : -2;
        const bool old = offsets.count <= np;
        if (old && poly.count < np) return Shape{};
        for (size_t i = 0; i < np; i++) {
            const uint32_t from = old ? at<uint32_t>(poly, i) : at<uint32_t>(offsets, i), size = old ? at<uint32_t>(poly, i, 4) : at<uint32_t>(offsets, i + 1) - from;
            if (size > nl || from > nl - size) return Shape{};
            if (size < 3) continue;
            for (uint32_t k = 0; k < size; k++) {
                const uint32_t c = from + k, v = at<uint32_t>(vert, c), w = at<uint32_t>(vert, from + (k + 1) % size), e = at<uint32_t>(edge, c, edgeAt);
                g.vert.push_back(v);
                if (uvs) { g.uv.push_back(at<float>(uv, c)); g.uv.push_back(at<float>(uv, c, 4)); }
                if (e >= ne) continue;
                if ((sharp && at<uint8_t>(sharp, oneEdge ? 0 : e)) || (byAngle && edges && (at<uint16_t>(edges, e, flagAt) & 512))) g.sharp[Shape::edge(v, w)] = true;
                const float x = crease ? at<float>(crease, oneCrease ? 0 : e) : edges && creaseAt ? (float)at<uint8_t>(edges, e, creaseAt) / 255.0f : 0;
                if (x > 0.004f && std::isfinite(x)) g.crease[Shape::edge(v, w)] = std::min(1.0f, x);
            }
            g.start.push_back((uint32_t)g.vert.size());
            g.material.push_back(mat ? at<int32_t>(mat, oneMaterial ? 0 : i) : old ? at<int16_t>(poly, i, 8) : 0);
            g.smooth.push_back(flat ? !at<uint8_t>(flat, sharpAll ? 0 : i) : old ? (at<uint8_t>(poly, i, 10) & 1) : 1);
        }
        // groups of vertices: which bone holds how much
        const Struct* dv = f.named("MDeformVert");
        const Struct* dw = f.named("MDeformWeight");
        if (dv && dw) {
            Ref base = m.to("dvert", "MDeformVert");
            if (!base) if (const Ref c = m.in("vdata")) { const Ref layers = c.to("layers"); const Struct* ls = f.named("CustomDataLayer"); if (layers && ls) for (int i = 0; i < (int)c.num("totlayer") && !base; i++) if (const Ref l = layers.item((size_t)i, ls->size, "CustomDataLayer"); l && (int)l.num("type") == 2) base = l.to("data", "MDeformVert"); }
            if (base) {
                g.weights.resize(nv);
                for (size_t i = 0; i < nv; i++) {
                    const Ref v = base.item(i, dv->size, "MDeformVert");
                    if (!v) break;
                    const Ref l = v.to("dw", "MDeformWeight");
                    for (int k = 0; l && k < std::min(256, (int)v.num("totweight")); k++) if (const Ref w = l.item((size_t)k, dw->size, "MDeformWeight")) { const float x = (float)w.num("weight"); if (x > 0 && std::isfinite(x)) g.weights[i].push_back({(int)w.num("def_nr"), x}); }
                }
            }
        }
        return g;
    }

    /** Forms that were laid over the mesh (a smile, closed eyes), as strong as they are at this moment. */
    void forms(const Ref& m, Shape& g) {
        const Ref k = m.to("key", "Key");
        if (!k || g.pos.empty()) return;
        const std::vector<Ref> all = k.list("block", "KeyBlock");
        const Ref ka = k.to("adt", "AnimData") ? k.to("adt", "AnimData").to("action", "bAction") : Ref{};
        const Action* act = ka ? &action(ka, (int64_t)k.to("adt", "AnimData").num("slot_handle")) : nullptr;
        if (ka) shapes = true;
        const auto points = [&](const Ref& b) { const Layer l = raw(b.to("data"), 12); return l.count >= g.pos.size() && (size_t)b.num("totelem") == g.pos.size() ? l : Layer{}; };
        const auto point = [&](const Layer& l, size_t i) { const V3 v(at<float>(l, i), at<float>(l, i, 4), at<float>(l, i, 8)); return V3(v.x, v.z, -v.y); };
        if (all.empty() || !(int)k.num("type")) return;
        if (const Layer base = points(all[0])) for (size_t i = 0; i < g.pos.size(); i++) g.pos[i] = point(base, i);
        for (size_t n = 1; n < all.size(); n++) {
            const Ref& b = all[n];
            const float much = (float)value(act, now, "key_blocks[\"" + b.str("name") + "\"].value", 0, b.num("curval"));
            const size_t from = (size_t)std::clamp(b.num("relative"), 0.0, (double)all.size() - 1);
            if (((int)b.num("flag") & 1) || std::fabs(much) < 1e-6f || from == n) continue;
            const Layer a = points(b), base = points(all[from]);
            if (a && base) for (size_t i = 0; i < g.pos.size(); i++) g.pos[i] += (point(a, i) - point(base, i)) * much;
        }
    }

    std::vector<std::string> groups(const Ref& object, const Ref& m) const {
        std::vector<std::string> v;
        for (const Ref& g : m.list("vertex_group_names", "bDeformGroup")) v.push_back(g.str("name"));
        if (v.empty()) for (const Ref& g : object.list("defbase", "bDeformGroup")) v.push_back(g.str("name"));
        return v;
    }
    static const M4& up() { static const M4 c = [] { M4 m = M4::identity(); m.m[5] = 0; m.m[6] = -1; m.m[9] = 1; m.m[10] = 0; return m; }(); return c; }
    /** From Blender's axes to ours: the same movement. */
    static M4 turned(const M4& z) { static const M4 back = inverse(up()); return up() * z * back; }

    static bool active(const Ref& w) { return (int)w.num("mode") & 3; }                       // in the view or in renders
    static std::string kindOf(const Ref& w) { return w.b->kind >= 0 ? w.f->structs[(size_t)w.b->kind].name : ""; }
    std::vector<Ref> stack(const Ref& o) const {
        std::vector<Ref> v;
        // every modifier begins with the same head; the block says which one it is
        for (const Ref& w : o.list("modifiers", "ModifierData")) { const Ref h = w.in("modifier"); const Ref all{w.f, w.b, w.at, w.b->kind >= 0 ? &f.structs[(size_t)w.b->kind] : w.s}; const Ref& head = h ? h : w; (void)head; v.push_back(all); }
        return v;
    }
    static Ref head(const Ref& w) { const Ref h = w.in("modifier"); return h ? h : w; }

    /** What the modifiers of an object make of its mesh. */
    void modify(const Ref& o, const Ref& m, Shape& g) {
        for (const Ref& w : stack(o)) {
            const std::string k = kindOf(w), name = head(w).str("name");
            if (!active(head(w))) continue;
            if (g.vert.size() > 3000000) { modifiers.insert(name); continue; }
            if (k == "MirrorModifierData") {
                const int flag = (int)w.num("flag");
                const Ref by = w.to("mirror_ob", "Object");
                const M4 to = by ? turned(inverse(world(o, now)) * world(by, now)) : M4::identity();
                std::vector<int> other;
                const std::vector<std::string> names = groups(o, m);
                for (size_t i = 0; i < names.size(); i++) { const auto j = std::find(names.begin(), names.end(), opposite(names[i])); other.push_back(flag & 64 && j != names.end() ? (int)(j - names.begin()) : (int)i); }
                const float merge = flag & 128 ? 0.0f : std::max(1e-6f, (float)w.num("tolerance", 0, 0.001));
                for (int axis = 0; axis < 3; axis++) {
                    if (!(flag & (8 << axis))) continue;
                    V3 n(axis == 0 ? 1.0f : 0.0f, axis == 2 ? 1.0f : 0.0f, axis == 1 ? -1.0f : 0.0f);
                    if (flag & (256 << axis)) {                  // what lies on the wrong side goes first
                        const V3 c = to.point(V3()), q = (inverseTranspose(to, n) * (flag & (2048 << axis) ? -1.0f : 1.0f)).norm();
                        g.slice(q, q.dot(c));
                    }
                    M4 r = M4::identity();
                    (axis == 0 ? r.m[0] : axis == 2 ? r.m[5] : r.m[10]) = -1;
                    g.mirror(to * r * inverse(to), merge, flag & 2, flag & 4, other);
                }
            } else if (k == "SubsurfModifierData") {
                int levels = (int)w.num("levels");
                if (levels < 1 || !((int)head(w).num("mode") & 1)) levels = std::min(2, (int)w.num("renderLevels"));      // only for pictures
                while (levels > 1 && g.vert.size() * std::pow(4.0, levels) > 1.2e6) levels--;
                if (w.has("flags") && !((int)w.num("flags") & 16)) g.crease.clear();
                g.subdivide(std::clamp(levels, 0, 6), (int)w.num("subdivType") == 1, !((int)w.num("flags") & 64), (int)w.num("boundary_smooth") == 1);
            } else if (k == "ArrayModifierData") array(o, w, g);
            else if (k == "SolidifyModifierData") {
                const int flag = (int)w.num("flag");
                g.thicken((float)w.num("offset"), (float)w.num("offset_fac", 0, -1), flag & 1, flag & 16, (int)w.num("mat_ofs"), (int)w.num("mat_ofs_rim"));
            } else if (k == "WeldModifierData") g.join((float)w.num("merge_dist", 0, 0.001));
            else if (k == "EdgeSplitModifierData") { if ((int)w.num("flags") & 2) g.limit = std::max(g.limit, std::cos((float)w.num("split_angle", 0, 0.5236))); }
            else if (k == "ArmatureModifierData" || k == "TriangulateModifierData" || k == "WeightedNormalModifierData" || k == "ParticleSystemModifierData" || k == "CollisionModifierData") {}
            else if (k == "NodesModifierData" && (name.find("Smooth by Angle") != std::string::npos || w.to("node_group", "bNodeTree").id().find("Smooth by Angle") != std::string::npos)) { if (g.limit < -1.5f) g.limit = std::cos(0.5236f); }
            else modifiers.insert(name);
        }
    }
    static V3 inverseTranspose(const M4& m, V3 n) { const M4 i = inverse(m); return V3(i.m[0] * n.x + i.m[1] * n.y + i.m[2] * n.z, i.m[4] * n.x + i.m[5] * n.y + i.m[6] * n.z, i.m[8] * n.x + i.m[9] * n.y + i.m[10] * n.z); }
    /** "Arm.L" and "Arm.R", as Blender names what lies on both sides. */
    static std::string opposite(const std::string& n) {
        std::string s = n, tail;
        if (const size_t d = s.rfind('.'); d != std::string::npos && s.size() - d == 4 && std::all_of(s.begin() + (ptrdiff_t)d + 1, s.end(), [](unsigned char c) { return std::isdigit(c); })) { tail = s.substr(d); s = s.substr(0, d); }
        const auto turn = [](char c) { return c == 'L' ? 'R' : c == 'R' ? 'L' : c == 'l' ? 'r' : 'l'; };
        const auto side = [](char c) { return c == 'L' || c == 'R' || c == 'l' || c == 'r'; };
        const auto mark = [](char c) { return c == '.' || c == '_' || c == '-' || c == ' '; };
        if (s.size() > 2 && side(s.back()) && mark(s[s.size() - 2])) { s.back() = turn(s.back()); return s + tail; }
        if (s.size() > 2 && side(s[0]) && mark(s[1])) { s[0] = turn(s[0]); return s + tail; }
        for (const auto& [a, b] : {std::pair<const char*, const char*>{"left", "right"}, {"right", "left"}, {"Left", "Right"}, {"Right", "Left"}, {"LEFT", "RIGHT"}, {"RIGHT", "LEFT"}}) if (const size_t p = s.find(a); p != std::string::npos) return s.replace(p, std::strlen(a), b) + tail;
        return n;
    }
    void array(const Ref& o, const Ref& w, Shape& g) {
        V3 lo(1e30f, 1e30f, 1e30f), hi(-1e30f, -1e30f, -1e30f);
        for (const V3& p : g.pos) { const V3 q(p.x, -p.z, p.y); lo = V3(std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)); hi = V3(std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)); }
        if (g.pos.empty()) return;
        const int how = (int)w.num("offset_type"), fit = (int)w.num("fit_type");
        const auto v = [&](const char* n) { return V3((float)w.num(n, 0), (float)w.num(n, 1), (float)w.num(n, 2)); };
        V3 step;
        if (how & 1) step += v("offset");
        if (how & 2) step += v("scale") * (hi - lo);
        M4 one = M4::translate(step);
        if (const Ref by = w.to("offset_ob", "Object"); by && (how & 4)) one = one * (inverse(world(o, now)) * world(by, now));
        int count = (int)w.num("count", 0, 1);
        if (fit == 1) { const float d = V3(one.m[12], one.m[13], one.m[14]).len(); count = d > 1e-5f ? (int)((float)w.num("length") / d) + 1 : 1; }
        if (fit == 2) { modifiers.insert(head(w).str("name")); return; }
        count = std::clamp(count, 1, 10000);
        while (count > 1 && (double)g.vert.size() * count > 4e6) count /= 2;
        std::vector<M4> at;
        M4 m = M4::identity();
        for (int i = 0; i < count; i++) { at.push_back(turned(m)); m = m * one; }
        g.copies(at, (int)w.num("flags") & 1 ? (float)w.num("merge_dist", 0, 0.01) : 0.0f);
    }

    /** A face with many corners into triangles, by cutting off ears. */
    static void cut(const Shape& g, uint32_t from, uint32_t to, V3 n, std::vector<uint32_t>& t) {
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

    std::map<std::tuple<const Block*, const Block*, std::vector<int>>, int> made;

    /** `bones`: which bone holds a group of vertices; empty when nothing holds it. */
    int mesh(const Ref& object, const Ref& m, const Ref& skeleton) {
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
        const auto list = stack(object);
        const bool alone = skeleton || std::any_of(list.begin(), list.end(), [](const Ref& w) { return active(head(w)); });
        const auto id = std::tuple{m.b, alone ? object.b : nullptr, key};
        if (const auto i = made.find(id); i != made.end()) return i->second;
        Shape s = geometry(m);
        forms(m, s);
        modify(object, m, s);
        if (!skeleton) s.weights.clear();
        const std::vector<V3> normal = s.normals();
        std::vector<int> joint;                                  // of a group: its place among the bones of the skeleton
        if (skeleton) { const std::vector<std::string> names = groups(object, m); const auto& r = rig(skeleton); for (const std::string& n : names) { const auto i = r.index.find(n); joint.push_back(i == r.index.end() ? -1 : i->second); } }
        Mesh a;
        a.name = m.id();
        std::map<int, Part> parts;
        std::vector<uint32_t> t;
        for (size_t i = 0; i < s.faces(); i++) {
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
                const V3 q = s.pos[s.vert[c]], r = normal[c];
                p.pos.insert(p.pos.end(), {q.x, q.y, q.z});
                p.normal.insert(p.normal.end(), {r.x, r.y, r.z});
                if (!s.uv.empty()) p.uv.insert(p.uv.end(), {s.uv[c * 2] * l.scale[0] + l.move[0], 1 - (s.uv[c * 2 + 1] * l.scale[1] + l.move[1])});
                if (skeleton) {                                  // the four bones that hold it most; nothing holds it: the skeleton itself
                    std::vector<std::pair<float, int>> w;
                    if (s.vert[c] < s.weights.size()) for (const auto& [g, x] : s.weights[s.vert[c]]) if (g >= 0 && g < (int)joint.size() && joint[(size_t)g] >= 0) w.push_back({x, joint[(size_t)g]});
                    std::sort(w.rbegin(), w.rend());
                    if (w.size() > 4) w.resize(4);
                    float sum = 0;
                    for (const auto& x : w) sum += x.first;
                    if (w.empty()) { w.push_back({1.0f, (int)rig(skeleton).bones.size()}); sum = 1; }
                    for (size_t k = 0; k < 4; k++) { p.joints.push_back(k < w.size() ? (uint16_t)w[k].second : (uint16_t)0); p.weights.push_back(k < w.size() ? w[k].first / sum : 0.0f); }
                }
                p.index.push_back((uint32_t)p.index.size());
            }
        }
        for (auto& [k, p] : parts) if (!p.index.empty()) { weld(p); a.parts.push_back(std::move(p)); }
        const int at = a.parts.empty() ? -1 : (int)out.meshes.size();
        if (at >= 0) out.meshes.push_back(std::move(a));
        return made[id] = at;
    }

    // ------------------------------------------------------------ places

    static Quat axis(V3 a, float r) { const V3 n = a.norm(); const float k = std::sin(r / 2); return Quat(n.x * k, n.y * k, n.z * k, std::cos(r / 2)); }
    static Quat euler(V3 r, int mode) {
        const Quat x = axis({1, 0, 0}, r.x), y = axis({0, 1, 0}, r.y), z = axis({0, 0, 1}, r.z);
        switch (mode) { case 2: return y * z * x; case 3: return z * x * y; case 4: return x * z * y; case 5: return y * x * z; case 6: return x * y * z; default: return z * y * x; }
    }

    // ---- curves of an action: what they move, and its value at a frame
    struct Knot { double x, y, lx, ly, rx, ry; int way; };
    struct Move { std::vector<Knot> k; bool lines = false; int before = 0, after = 0;
        double at(double x) const {
            if (k.empty()) return 0;
            double lift = 0;
            const double a = k.front().x, b = k.back().x, span = b - a;
            const int how = x < a ? before : x > b ? after : 0;
            if (how && span > 1e-6) {                             // it goes round
                const double n = std::floor((x - a) / span);
                x = a + (x - a) - n * span;
                if (how == 2) lift = n * (k.back().y - k.front().y);
                if (how == 3 && std::fmod(std::fabs(n), 2) > 0.5) x = b - (x - a);
            }
            const auto slope = [](double x0, double y0, double x1, double y1) { return std::fabs(x1 - x0) > 1e-9 ? (y1 - y0) / (x1 - x0) : 0.0; };
            if (x <= a) { double s = 0; if (lines && k.size() > 1) s = k[0].way == 1 ? slope(k[0].x, k[0].y, k[1].x, k[1].y) : slope(k[0].lx, k[0].ly, k[0].x, k[0].y); return k[0].y + (x - a) * s + lift; }
            if (x >= b) { double s = 0; const size_t n = k.size(); if (lines && n > 1) s = k[n - 2].way == 1 ? slope(k[n - 2].x, k[n - 2].y, k[n - 1].x, k[n - 1].y) : slope(k[n - 1].x, k[n - 1].y, k[n - 1].rx, k[n - 1].ry); return k.back().y + (x - b) * s + lift; }
            const size_t i = (size_t)(std::upper_bound(k.begin(), k.end(), x, [](double v, const Knot& q) { return v < q.x; }) - k.begin());
            const Knot &p = k[i - 1], &q = k[i];
            const double w = q.x - p.x, t = w > 1e-9 ? (x - p.x) / w : 1;
            if (p.way == 0) return p.y + lift;
            if (p.way == 1) return p.y + (q.y - p.y) * t + lift;
            // handles that reach further than the next key are cut, as Blender does it
            double hx = p.rx - p.x, hy = p.ry - p.y, gx = q.x - q.lx, gy = q.y - q.ly;
            const double sum = std::fabs(hx) + std::fabs(gx);
            if (sum > w && sum > 1e-12) { const double c = w / sum; hx *= c; hy *= c; gx *= c; gy *= c; }
            const double x1 = p.x + hx, x2 = q.x - gx, y1 = p.y + hy, y2 = q.y - gy;
            double lo = 0, hi = 1;
            for (int n = 0; n < 40; n++) { const double m = (lo + hi) / 2, r = 1 - m, v = r * r * r * p.x + 3 * r * r * m * x1 + 3 * r * m * m * x2 + m * m * m * q.x; (v < x ? lo : hi) = m; }
            const double m = (lo + hi) / 2, r = 1 - m;
            return r * r * r * p.y + 3 * r * r * m * y1 + 3 * r * m * m * y2 + m * m * m * q.y + lift;
        }
    };
    using Action = std::map<std::string, std::map<int, Move>>;    // path, number → curve
    std::map<std::pair<const Block*, int64_t>, Action> actions;

    void curve(const Ref& c, Action& a) const {
        const std::string path = c.str("rna_path");
        const Struct* s = f.named("BezTriple");
        const Ref l = c.to("bezt", "BezTriple");
        if (path.empty() || !s || !l) return;
        Move m;
        m.lines = (int)c.num("extend") == 1;
        const size_t n = (size_t)std::clamp(c.num("totvert"), 0.0, 1e6);
        for (size_t i = 0; i < n; i++) {
            const Ref k = l.item(i, s->size, "BezTriple");
            if (!k) break;
            const auto v = [&](int p, int q) { return k.num("vec", p * 3 + q); };
            const Knot q{v(1, 0), v(1, 1), v(0, 0), v(0, 1), v(2, 0), v(2, 1), std::min(2, (int)k.num("ipo"))};
            if (std::isfinite(q.x + q.y + q.lx + q.ly + q.rx + q.ry)) m.k.push_back(q);
        }
        std::stable_sort(m.k.begin(), m.k.end(), [](const Knot& x, const Knot& y) { return x.x < y.x; });
        for (const Ref& w : c.list("modifiers", "FModifier")) if ((int)w.num("type") == 4 && !((int)w.num("flag") & 1)) if (const Ref d = w.to("data", "FMod_Cycles")) { m.before = (int)d.num("before_mode"); m.after = (int)d.num("after_mode"); }
        if (!m.k.empty()) a[path][(int)c.num("array_index")] = std::move(m);
    }
    /** `slot`: which part of a new action belongs to the object; 0: the first one. */
    const Action& action(const Ref& r, int64_t slot) {
        const auto [i, fresh] = actions.try_emplace({r.b, slot});
        if (!fresh) return i->second;
        Action& a = i->second;
        for (const Ref& c : r.list("curves", "FCurve")) curve(c, a);
        const auto each = [&](const Ref& of, const char* array, const char* count, const char* as, const std::function<void(const Ref&)>& f_) {
            const Ref l = of.to(array);
            for (int k = 0; l && k < std::min(100000, (int)of.num(count)); k++) if (const Ref p = Ref{l.f, l.b, l.at, nullptr}.item((size_t)k, f.ptr)) if (const Ref x = f.find(f.pointer(p.b->at + p.at), as, p.b)) f_(x);
        };
        if (a.empty()) each(r, "strip_keyframe_data_array", "strip_keyframe_data_array_num", "ActionStripKeyframeData", [&](const Ref& d) {
            const char* bag = f.named("ActionChannelbag") ? "ActionChannelbag" : "ActionChannelBag";
            const bool lower = d.has("channelbag_array");
            each(d, lower ? "channelbag_array" : "channel_bags_array", lower ? "channelbag_array_num" : "channel_bags_array_num", bag, [&](const Ref& b) {
                if (slot && (int64_t)b.num("slot_handle") != slot) return;
                each(b, "fcurve_array", "fcurve_array_num", "FCurve", [&](const Ref& c) { curve(c, a); });
            });
        });
        return a;
    }

    /** Which action moves an object, and at which of its frames it is: the one it has, or the strips of its tracks. */
    std::pair<const Action*, double> moving(const Ref& o, double frame) {
        const Ref a = o.to("adt", "AnimData");
        if (!a) return {nullptr, frame};
        if (given.first == o.b) return {given.second, frame};
        if (const Ref r = a.to("action", "bAction")) return {&action(r, (int64_t)a.num("slot_handle")), frame};
        std::pair<const Action*, double> best{nullptr, frame};
        for (const Ref& t : a.list("nla_tracks", "NlaTrack")) {
            if ((int)t.num("flag") & 4) continue;                 // silent
            for (const Ref& s : t.list("strips", "NlaStrip")) {
                const double from = s.num("start"), to = s.num("end");
                const Ref r = s.to("act", "bAction");
                if (!r || frame < from - 1e-4 || (frame > to + 1e-4 && (int)s.num("extendmode") == 2)) continue;
                const double p = s.num("actstart"), q = s.num("actend"), k = std::max(1e-6, s.num("scale", 0, 1));
                double x = (std::min(frame, to) - from) / k;
                if (q > p) { const double span = q - p; if (x > span + 1e-6) x = s.num("repeat", 0, 1) > 1 && std::fmod(x, span) > 1e-6 ? std::fmod(x, span) : span; }
                best = {&action(r, (int64_t)s.num("action_slot_handle")), p + x};
            }
        }
        return best;
    }
    std::pair<const Block*, const Action*> given{nullptr, nullptr};                          // an action tried on an object that has another one

    double value(const Action* a, double frame, const std::string& path, int i, double other) const {
        if (!a) return other;
        const auto p = a->find(path);
        if (p == a->end()) return other;
        const auto c = p->second.find(i);
        return c == p->second.end() ? other : c->second.at(frame);
    }

    /** Place, turn and size of an object against its parent, without what the parent adds. */
    M4 place(const Ref& o, double frame) {
        const auto [a, at] = moving(o, frame);
        const Action* act = a;
        const double x = at;
        const auto n = [&](const char* field, const char* path, int i, double d) { return (float)value(act, x, path, i, o.num(field, i, d)); };
        const auto v = [&](const char* field, const char* path, double d) { return V3(n(field, path, 0, d), n(field, path, 1, d), n(field, path, 2, d)); };
        const V3 t = v("loc", "location", 0) + v("dloc", "delta_location", 0), s = v("size", "scale", 1) * v("dscale", "delta_scale", 1);
        const int mode = (int)value(act, x, "rotation_mode", 0, o.num("rotmode", 0, 1));
        Quat q;
        const auto quat = [&](const char* field, const char* path) { return Quat(n(field, path, 1, 0), n(field, path, 2, 0), n(field, path, 3, 0), n(field, path, 0, 1)).norm(); };
        if (mode == 0) q = quat("dquat", "delta_rotation_quaternion") * quat("quat", "rotation_quaternion");
        else if (mode < 0) {
            const V3 w((float)value(act, x, "rotation_axis_angle", 1, o.num("rotAxis", 0)), (float)value(act, x, "rotation_axis_angle", 2, o.num("rotAxis", 1)), (float)value(act, x, "rotation_axis_angle", 3, o.num("rotAxis", 2)));
            q = axis(V3((float)o.num("drotAxis", 0), (float)o.num("drotAxis", 1), (float)o.num("drotAxis", 2)), (float)o.num("drotAngle")) * axis(w, (float)value(act, x, "rotation_axis_angle", 0, o.num("rotAngle")));
        } else q = euler(v("drot", "delta_rotation_euler", 0), mode) * euler(v("rot", "rotation_euler", 0), mode);
        return trs(t, q, s);
    }

    // ---- skeletons
    struct Bone { std::string name; int parent = -1; M4 rest; float length = 0; bool joined = false; Ref pose; };
    struct Rig { std::vector<Bone> bones; std::unordered_map<std::string, int> index; bool resting = false, solved = false; };
    std::map<const Block*, Rig> rigs;                             // of an object with a skeleton

    const Rig& rig(const Ref& o) {
        const auto [i, fresh] = rigs.try_emplace(o.b);
        Rig& r = i->second;
        if (!fresh) return r;
        const Ref data = o.to("data", "bArmature") ? o.to("data", "bArmature") : o.to("data", "Armature");
        if (!data) return r;
        r.resting = (int)data.num("flag") & 1;
        std::unordered_map<std::string, Ref> poses;
        if (const Ref p = o.to("pose", "bPose")) for (const Ref& c : p.list("chanbase", "bPoseChannel")) poses[c.str("name")] = c;
        const std::function<void(const std::vector<Ref>&, int, int)> add = [&](const std::vector<Ref>& l, int parent, int depth) {
            for (const Ref& b : l) {
                if (depth > 500 || r.bones.size() > 20000) return;
                Bone n;
                n.name = b.str("name"); n.parent = parent;
                for (int k = 0; k < 16; k++) n.rest.m[k] = (float)b.num("arm_mat", k, k % 5 ? 0 : 1);
                const auto p = [&](const char* f_) { return V3((float)b.num(f_, 0), (float)b.num(f_, 1), (float)b.num(f_, 2)); };
                n.length = (p("arm_tail") - p("arm_head")).len();
                n.joined = parent >= 0 && ((int)b.num("flag") & 16);
                if (const auto q = poses.find(n.name); q != poses.end()) { n.pose = q->second; if (!n.pose.list("constraints", "bConstraint").empty()) r.solved = true; }
                const int at = (int)r.bones.size();
                r.index[n.name] = at;
                r.bones.push_back(n);
                add(b.list("childbase", "Bone"), at, depth + 1);
            }
        };
        add(data.list("bonebase", "Bone"), -1, 0);
        return r;
    }
    /** How a bone is turned against its place at rest. */
    M4 basis(const Ref& o, const Bone& b, double frame) {
        if (!b.pose || rig(o).resting) return M4::identity();
        const auto [a, at] = moving(o, frame);
        const Action* act = a;
        const double x = at;
        const std::string head = "pose.bones[\"" + b.name + "\"].";
        const auto n = [&](const char* field, const char* path, int i, double d) { return (float)value(act, x, head + path, i, b.pose.num(field, i, d)); };
        const V3 t(n("loc", "location", 0, 0), n("loc", "location", 1, 0), n("loc", "location", 2, 0)), s(n("size", "scale", 0, 1), n("size", "scale", 1, 1), n("size", "scale", 2, 1));
        const int mode = (int)b.pose.num("rotmode");
        Quat q;
        if (mode == 0) q = Quat(n("quat", "rotation_quaternion", 1, 0), n("quat", "rotation_quaternion", 2, 0), n("quat", "rotation_quaternion", 3, 0), n("quat", "rotation_quaternion", 0, 1)).norm();
        else if (mode < 0) q = axis(V3((float)value(act, x, head + "rotation_axis_angle", 1, b.pose.num("rotAxis", 0)), (float)value(act, x, head + "rotation_axis_angle", 2, b.pose.num("rotAxis", 1)), (float)value(act, x, head + "rotation_axis_angle", 3, b.pose.num("rotAxis", 2))), (float)value(act, x, head + "rotation_axis_angle", 0, b.pose.num("rotAngle")));
        else q = euler(V3(n("eul", "rotation_euler", 0, 0), n("eul", "rotation_euler", 1, 0), n("eul", "rotation_euler", 2, 0)), mode);
        return trs(b.joined ? V3() : t, q, s);
    }
    /** A bone against its parent bone. When constraints hold the skeleton and no action moves it, the file knows best where the bones came to lie. */
    M4 local(const Ref& o, int i, double frame) {
        const Rig& r = rig(o);
        const Bone& b = r.bones[(size_t)i];
        const M4 rest = b.parent >= 0 ? inverse(r.bones[(size_t)b.parent].rest) * b.rest : b.rest;
        if (r.solved && !r.resting && b.pose && !moving(o, frame).first) {
            const auto lies = [&](const Bone& q) { M4 m; for (int k = 0; k < 16; k++) m.m[k] = (float)q.pose.num("pose_mat", k); return m; };
            const M4 m = lies(b);
            const auto good = [](const M4& q) { return V3(q.m[0], q.m[1], q.m[2]).len() > 1e-5f && std::fabs(q.m[15] - 1) < 1e-3f; };
            if (b.parent < 0 && good(m)) return m;
            if (b.parent >= 0 && r.bones[(size_t)b.parent].pose) if (const M4 p = lies(r.bones[(size_t)b.parent]); good(m) && good(p)) return inverse(p) * m;
        }
        return rest * basis(o, b, frame);
    }
    M4 lies(const Ref& o, int i, double frame) { M4 m = M4::identity(); for (int guard = 0; i >= 0 && guard < 600; guard++) { m = local(o, i, frame) * m; i = rig(o).bones[(size_t)i].parent; } return m; }

    static bool ring(const Ref& o) { Ref q = o.to("parent", "Object"); for (int k = 0; q && k < 1000; k++) { if (q == o) return true; q = q.to("parent", "Object"); } return false; }
    /** The bone that carries an object, or -1. */
    int carrier(const Ref& o) {
        const Ref p = o.to("parent", "Object");
        if (!p || (int)o.num("partype") != 7 || (int)p.num("type") != 25) return -1;
        const Rig& r = rig(p);
        const auto i = r.index.find(o.str("parsubstr"));
        return i == r.index.end() ? -1 : i->second;
    }
    /** An object against what carries it. */
    M4 against(const Ref& o, double frame) {
        const Ref p = o.to("parent", "Object");
        M4 m = place(o, frame);
        if (!p || ring(o)) return m;
        if (o.has("parentinv")) { M4 inv; for (int k = 0; k < 16; k++) inv.m[k] = (float)o.num("parentinv", k); m = inv * m; }
        if (const int b = carrier(o); b >= 0) m = M4::translate(V3(0, rig(p).bones[(size_t)b].length, 0)) * m;        // the tip of the bone carries it
        return m;
    }
    M4 world(const Ref& o, double frame) {
        M4 m = against(o, frame);
        Ref q = o;
        for (int k = 0; k < 1000; k++) {
            const Ref p = q.to("parent", "Object");
            if (!p || ring(q)) break;
            if (const int b = carrier(q); b >= 0) m = lies(p, b, frame) * m;
            m = against(p, frame) * m;
            q = p;
        }
        return m;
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

    struct Placed { Ref object; int node; };
    std::vector<Placed> placed;
    std::map<const Block*, std::vector<int>> joints;              // of a skeleton: the nodes of its bones

    void place(const std::vector<Ref>& objects, int under, V3 origin, int depth) {
        std::unordered_map<const Block*, int> index;
        std::vector<Ref> all = objects;
        for (size_t i = 0; i < all.size(); i++) if (const Ref p = all[i].to("parent", "Object"); p && std::none_of(all.begin(), all.end(), [&](const Ref& r) { return r == p; })) all.push_back(p);
        const size_t first = out.nodes.size();
        for (size_t i = 0; i < all.size(); i++) { index[all[i].b] = (int)(first + i); out.nodes.emplace_back(); }
        std::map<const Block*, std::vector<int>> bones;           // here: a skeleton may stand in several places
        for (const Ref& o : all) if ((int)o.num("type") == 25) {
            const Rig& r = rig(o);
            std::vector<int>& v = bones[o.b];
            for (size_t k = 0; k < r.bones.size(); k++) {
                Node n;
                n.name = r.bones[k].name;
                n.parent = r.bones[k].parent >= 0 ? v[(size_t)r.bones[k].parent] : index[o.b];
                split(local(o, (int)k, now), n);
                v.push_back((int)out.nodes.size());
                out.nodes.push_back(n);
            }
            if (!joints.count(o.b)) joints[o.b] = v;
        }
        for (size_t i = 0; i < all.size(); i++) {
            const Ref& o = all[i];
            Node n;
            n.name = o.id();
            M4 m = against(o, now);
            const Ref p = o.to("parent", "Object");
            if (p && !ring(o)) { const int b = carrier(o); n.parent = b >= 0 ? bones[p.b][(size_t)b] : index[p.b]; }
            else { n.parent = under; m = M4::translate(-origin) * m; }
            split(m, n);
            const int type = (int)o.num("type");
            const bool seen = i < objects.size() && !((int)o.num("restrictflag") & 4);
            const Ref data = o.to("data");
            if (type == 1 && seen && data) {
                Ref skeleton;
                for (const Ref& w : stack(o)) if (kindOf(w) == "ArmatureModifierData" && active(head(w))) if (const Ref a = w.to("object", "Object"); a && bones.count(a.b) && !rig(a).bones.empty()) skeleton = a;
                if (!skeleton && (int)o.num("partype") == 1 && p && bones.count(p.b) && !rig(p).bones.empty()) skeleton = p;
                n.mesh = mesh(o, {data.f, data.b, data.at, f.named("Mesh")}, skeleton);
                if (skeleton && n.mesh >= 0) {
                    Skin k;
                    const Rig& r = rig(skeleton);
                    const M4 stands = world(skeleton, now), mine = world(o, now);
                    k.joints = bones[skeleton.b];
                    k.joints.push_back(index[skeleton.b]);
                    for (const Bone& b : r.bones) k.inverseBind.push_back(turned(inverse(stands * b.rest) * mine));
                    k.inverseBind.push_back(turned(inverse(stands) * mine));
                    n.skin = (int)out.skins.size();
                    out.skins.push_back(std::move(k));
                }
            }
            if (type >= 2 && type <= 5 && seen) modifiers.insert("curves and text");
            if (!o.list("constraints", "bConstraint").empty()) held = true;
            if (type == 25 && rig(o).solved) held = true;
            if (const Ref a = o.to("adt", "AnimData"); a && !a.list("drivers", "FCurve").empty()) held = true;
            const int at = (int)(first + i);
            out.nodes[(size_t)at] = n;
            if (!depth) placed.push_back({o, at});
            if (const Ref c = o.to("dup_group", "Collection") ? o.to("dup_group", "Collection") : o.to("instance_collection", "Collection"); c && seen && ((int)o.num("transflag") & 256) && depth < 8 && out.nodes.size() < 200000) {
                std::vector<Ref> v;
                collect(c, v, 0);
                place(v, at, V3((float)c.num("dupli_ofs", 0), (float)c.num("dupli_ofs", 1), (float)c.num("dupli_ofs", 2)), depth + 1);
            }
        }
    }

    // ------------------------------------------------------------ movement

    /** Keys between which the way is straight are left out. */
    static void keep(Channel& c, size_t n, float close) {
        std::vector<float> t, v;
        const size_t k = c.times.size();
        size_t last = 0;
        const auto take = [&](size_t i) { t.push_back(c.times[i]); v.insert(v.end(), c.values.begin() + (ptrdiff_t)(i * n), c.values.begin() + (ptrdiff_t)((i + 1) * n)); last = i; };
        take(0);
        for (size_t i = 2; i <= k; i++) {
            bool straight = i < k && i - last < 120;
            for (size_t j = last + 1; j < i && straight; j++) { const float q = (c.times[j] - c.times[last]) / (c.times[i] - c.times[last]); for (size_t p = 0; p < n; p++) straight &= std::fabs(c.values[last * n + p] + (c.values[i * n + p] - c.values[last * n + p]) * q - c.values[j * n + p]) <= close; }
            if (!straight) take(i - 1);
        }
        c.times = std::move(t); c.values = std::move(v);
    }
    /** One node through all frames. */
    void follow(Animation& a, int node, double from, double to, const std::function<M4(double)>& where) {
        Channel c[3];
        Quat was;
        const int frames = (int)std::clamp(to - from, 0.0, 20000.0);
        float big = 0;
        for (int i = 0; i <= frames; i++) {
            Node n;
            split(where(from + i), n);
            if (i && n.r.dot(was) < 0) n.r = Quat(-n.r.x, -n.r.y, -n.r.z, -n.r.w);
            was = n.r;
            const float t = (float)(i / fps);
            for (Channel& x : c) x.times.push_back(t);
            c[0].values.insert(c[0].values.end(), {n.t.x, n.t.y, n.t.z});
            c[1].values.insert(c[1].values.end(), {n.r.x, n.r.y, n.r.z, n.r.w});
            c[2].values.insert(c[2].values.end(), {n.s.x, n.s.y, n.s.z});
            big = std::max(big, n.t.len());
        }
        const Node& still = out.nodes[(size_t)node];
        const float rest[3][4] = {{still.t.x, still.t.y, still.t.z, 0}, {still.r.x, still.r.y, still.r.z, still.r.w}, {still.s.x, still.s.y, still.s.z, 0}};
        for (int p = 0; p < 3; p++) {
            const size_t n = p == 1 ? 4 : 3;
            const float close = p == 0 ? std::max(1e-6f, big * 2e-5f) : 2e-5f;
            bool same = true;
            float sign = 0;
            for (size_t k = 0; k < n; k++) sign += rest[p][k] * c[p].values[k];
            for (size_t i = 0; i < c[p].values.size() && same; i++) same = std::fabs(c[p].values[i] - rest[p][i % n] * (p == 1 && sign < 0 ? -1.0f : 1.0f)) <= close;
            if (same) continue;
            keep(c[p], n, close);
            c[p].node = node; c[p].path = p;
            a.channels.push_back(std::move(c[p]));
        }
    }

    static std::pair<double, double> span(const Action& a) { double lo = 1e30, hi = -1e30; for (const auto& [p, l] : a) for (const auto& [i, m] : l) { lo = std::min(lo, m.k.front().x); hi = std::max(hi, m.k.back().x); } return {lo, hi}; }

    void movement(double start, double end) {
        // all together, as the scene plays
        Animation all;
        std::set<std::string> used;
        std::set<const Block*> worn;
        for (const Placed& p : placed) {
            const Ref a = p.object.to("adt", "AnimData");
            if (!a) continue;
            if (const Ref r = a.to("action", "bAction")) { used.insert(r.id()); worn.insert(r.b); }
            bool any = (bool)a.to("action", "bAction");
            for (const Ref& t : a.list("nla_tracks", "NlaTrack")) any |= !t.list("strips", "NlaStrip").empty();
            if (!any) continue;
            const Ref o = p.object;
            follow(all, p.node, start, end, [&](double x) { return against(o, x); });
            if (const auto j = joints.find(o.b); j != joints.end()) for (size_t k = 0; k < j->second.size(); k++) follow(all, j->second[k], start, end, [&](double x) { return local(o, (int)k, x); });
        }
        if (!all.channels.empty()) { all.name = used.size() == 1 ? *used.begin() : "Scene"; out.stage.clip = all.name; out.animations.push_back(std::move(all)); }
        // the other actions of a skeleton: walk, run, jump
        size_t made_ = 0;
        for (const Placed& p : placed) {
            const auto j = joints.find(p.object.b);
            if (j == joints.end() || j->second.empty()) continue;
            for (const Ref& r : f.all("AC", "bAction")) {
                if (worn.count(r.b) && used.size() == 1) continue;
                const Action& a = action(r, 0);
                bool fits = false;
                for (const auto& [path, l] : a) if (path.rfind("pose.bones[\"", 0) == 0) { const size_t e = path.find("\"]", 12); fits |= e != std::string::npos && rig(p.object).index.count(path.substr(12, e - 12)); }
                if (!fits || ++made_ > 200) continue;
                const auto [lo, hi] = span(a);
                Animation n;
                n.name = r.id();
                given = {p.object.b, &a};
                for (size_t k = 0; k < j->second.size(); k++) follow(n, j->second[k], lo, hi, [&](double x) { return local(p.object, (int)k, x); });
                given = {nullptr, nullptr};
                if (!n.channels.empty()) out.animations.push_back(std::move(n));
            }
        }
    }

    static double blurOf(double mm, double stop, double focus, double tall) { return mm * mm / (2 * std::max(0.05, stop) * std::max(1.0, focus * 1000 - mm) * tall); }

    /** The cameras, the lamps and the cuts of the scene, for a film. */
    void stage(const Ref& scene, double start, double end) {
        Stage& s = out.stage;
        s.there = true; s.fps = fps; s.length = std::max(1.0, end - start + 1) / fps;
        const Ref r = scene.in("r");
        const double percent = r.num("size", 0, 100) / 100;
        s.width = (int)std::lround(r.num("xsch", 0, 1920) * percent); s.height = (int)std::lround(r.num("ysch", 0, 1080) * percent);
        const Ref main = scene.to("camera", "Object");
        const auto colour = [&](const Ref& a, const char* n, float* c) { for (int i = 0; i < 3; i++) c[i] = (float)a.num(n, i, 1); };
        for (const Placed& p : placed) {
            const Ref o = p.object, data = o.to("data");
            const int type = (int)o.num("type");
            if (!data || (type != 11 && type != 10)) continue;
            const bool moves = [&] { Ref q = o; for (int k = 0; q && k < 1000; k++) { if (const Ref a = q.to("adt", "AnimData"); a && (a.address("action") || !a.list("nla_tracks", "NlaTrack").empty())) return true; q = q.to("parent", "Object"); } return false; }();
            Eye e;
            e.name = o.id();
            const Ref c{data.f, data.b, data.at, f.named(type == 11 ? "Camera" : f.named("Light") ? "Light" : "Lamp")};
            const Ref ca = c.to("adt", "AnimData") ? c.to("adt", "AnimData").to("action", "bAction") : Ref{};
            const Action* lens = ca ? &action(ca, (int64_t)c.to("adt", "AnimData").num("slot_handle")) : nullptr;
            const int frames = moves || lens ? (int)std::clamp(end - start, 0.0, 20000.0) : 0;
            for (int i = 0; i <= frames; i++) {
                const double x = moves || lens ? start + i : now;
                Pose q;
                q.t = i / fps;
                q.m = up() * world(o, x);                         // looks along its -Z, as a camera of the engine does
                if (type == 11) {
                    // the width of the film, or its height when the picture stands upright
                    const double wide = std::max(1e-3, value(lens, x, "sensor_width", 0, c.num("sensor_x", 0, 36))), mm = std::max(1e-3, value(lens, x, "lens", 0, c.num("lens", 0, 50)));
                    const double aspect = (double)std::max(1, s.width) / std::max(1, s.height);
                    const int fit = (int)c.num("sensor_fit");
                    const double tall = fit == 2 ? c.num("sensor_y", 0, 24) : fit == 1 || aspect >= 1 ? wide / aspect : wide;
                    q.fov = (float)(2 * std::atan(tall / 2 / mm) * 57.29577951308232);
                    if (const Ref d = c.in("dof"); d && ((int)d.num("flag") & 1)) {
                        q.focus = (float)value(lens, x, "dof.focus_distance", 0, d.num("focus_distance", 0, 10));
                        if (const Ref by = d.to("focus_object", "Object")) { const M4 e_ = inverse(world(o, x)) * world(by, x); q.focus = std::fabs(e_.m[14]); }
                        q.blur = (float)blurOf(mm, value(lens, x, "dof.aperture_fstop", 0, d.num("aperture_fstop", 0, 2.8)), q.focus, tall);
                    }
                }
                e.keys.push_back(q);
            }
            if (type == 11) { if (o == main) s.cameras.insert(s.cameras.begin(), e); else s.cameras.push_back(e); continue; }
            Lamp l;
            l.eye = std::move(e);
            l.kind = (int)c.num("type");                          // 0 point, 1 sun, 2 spot, 4 area
            const float k = (float)c.num("energy", 0, 1);
            const bool has = c.has("energy_new");
            colour(c, "r", l.color);
            if (!c.has("r")) for (int i = 0; i < 3; i++) l.color[i] = 1; else { l.color[0] = (float)c.num("r"); l.color[1] = (float)c.num("g"); l.color[2] = (float)c.num("b"); }
            l.power = has && c.num("energy_new") > 0 ? (float)c.num("energy_new") : k;
            l.angle = (float)(c.num("spotsize", 0, 0.785) * 57.29577951308232);
            l.size = (float)c.num("area_size", 0, 1);
            s.lamps.push_back(std::move(l));
        }
        for (const Ref& m : scene.list("markers", "TimeMarker")) if (const Ref c = m.to("camera", "Object")) s.cuts.push_back({std::max(0.0, (m.num("frame") - start) / fps), c.id()});
        std::sort(s.cuts.begin(), s.cuts.end());
        if (const Ref w = scene.to("world", "World")) {
            s.sky[0] = (float)w.num("horr", 0, 0.05); s.sky[1] = (float)w.num("horg", 0, 0.05); s.sky[2] = (float)w.num("horb", 0, 0.05);
            if (const Ref t = w.to("nodetree", "bNodeTree")) { Nodes n(t); for (const Ref& x : n.nodes) if (Nodes::kind(x) == "ShaderNodeBackground") { const Ref c = n.input(x, {"Color"}); const float k = (float)Nodes::value(n.input(x, {"Strength"}), 0, 1); for (int i = 0; i < 3; i++) s.sky[i] = (float)Nodes::value(c, i, 0.05) * k; } else if (Nodes::kind(x).rfind("ShaderNodeTexSky", 0) == 0 || Nodes::kind(x) == "ShaderNodeTexEnvironment") s.realSky = true; }
        }
    }

    double now = 1, fps = 24;
    bool held = false, shapes = false;

    std::string read(const std::string& name) {
        std::vector<Ref> objects;
        const auto scenes = f.all("SC", "Scene");
        // the scene that was open; the file says so in its GLOB block
        Ref scene = scenes.empty() ? Ref{} : scenes[0];
        for (const Ref& g : f.all("GLOB", "FileGlobal")) if (const Ref s = g.to("curscene", "Scene")) scene = s;
        double start = 1, end = 1;
        if (scene) {
            const Ref r = scene.in("r");
            now = r.num("cfra", 0, 1); start = r.num("sfra", 0, 1); end = std::max(start, r.num("efra", 0, 250));
            fps = std::clamp(r.num("frs_sec", 0, 24) / std::max(1e-3, r.num("frs_sec_base", 0, 1)), 1.0, 240.0);
            collect(scene.to("master_collection", "Collection"), objects, 0);
            if (objects.empty()) for (const Ref& b : scene.list("base", "Base")) if (const Ref o = b.to("object", "Object")) objects.push_back(o);
        }
        if (objects.empty()) objects = f.all("OB", "Object");
        Node top;
        top.name = name;
        out.nodes.push_back(top);
        place(objects, 0, V3(), 0);
        if (out.meshes.empty()) return "there are no meshes in this file";
        movement(start, end);
        if (scene) stage(scene, start, end);
        std::string list;
        for (const std::string& s : modifiers) if (list.size() < 120) list += (list.empty() ? "" : ", ") + s;
        if (!list.empty()) out.notes.push_back("Without Blender these are left out: " + list);
        if (held) out.notes.push_back("Constraints and drivers are kept as they stood when the file was saved; with Blender installed they move");
        if (shapes) out.notes.push_back("Animated shape keys do not move; the mesh has the form of the current frame");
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
