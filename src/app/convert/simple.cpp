// STL and PLY: triangles and little else. Both mostly come from programs where Z is up.
#include <cmath>
#include <cstring>
#include <locale>
#include <sstream>
#include <unordered_map>

#include "interchange.h"

namespace vxe::convert {

namespace {

std::string stem(const std::string& n) { const size_t a = n.find_last_of("/\\"), b = n.find_last_of('.'); const size_t from = a == std::string::npos ? 0 : a + 1; return n.substr(from, b == std::string::npos || b < from ? std::string::npos : b - from); }

/** Soft where faces meet at a small angle, sharp elsewhere: vertices are shared by faces that look nearly the same way. */
void smooth(Part& p, float degrees) {
    struct At { int x, y, z; bool operator==(const At& o) const { return x == o.x && y == o.y && z == o.z; } };
    struct Hash { size_t operator()(const At& a) const { return (size_t)((uint32_t)a.x * 73856093u ^ (uint32_t)a.y * 19349663u ^ (uint32_t)a.z * 83492791u); } };
    std::unordered_map<At, std::vector<uint32_t>, Hash> faces;
    const size_t n = p.index.size() / 3;
    std::vector<V3> normal(n);
    const auto key = [&](uint32_t v) { At a; int k[3]; for (int c = 0; c < 3; c++) { float f = p.pos[(size_t)v * 3 + (size_t)c]; if (f == 0) f = 0; std::memcpy(&k[c], &f, 4); } a = {k[0], k[1], k[2]}; return a; };
    const auto at = [&](uint32_t v) { return V3(p.pos[(size_t)v * 3], p.pos[(size_t)v * 3 + 1], p.pos[(size_t)v * 3 + 2]); };
    for (size_t f = 0; f < n; f++) {
        const uint32_t* k = &p.index[f * 3];
        normal[f] = (at(k[1]) - at(k[0])).cross(at(k[2]) - at(k[0]));          // as long as the face is large
        for (int c = 0; c < 3; c++) faces[key(k[c])].push_back((uint32_t)f);
    }
    Part o;
    o.material = p.material;
    const float least = std::cos(degrees * 0.0174533f);
    for (size_t f = 0; f < n; f++) {
        const V3 own = normal[f].norm();
        for (int c = 0; c < 3; c++) {
            const uint32_t v = p.index[f * 3 + (size_t)c];
            V3 sum = normal[f];
            const auto& round = faces[key(v)];
            if (round.size() < 64) { sum = V3(); for (uint32_t g : round) if (normal[g].norm().dot(own) >= least) sum += normal[g]; }
            const V3 q = at(v), m = sum.len() > 1e-20f ? sum.norm() : own;
            o.pos.insert(o.pos.end(), {q.x, q.y, q.z}); o.normal.insert(o.normal.end(), {m.x, m.y, m.z});
            if (p.uv.size() / 2 == p.pos.size() / 3) o.uv.insert(o.uv.end(), {p.uv[(size_t)v * 2], p.uv[(size_t)v * 2 + 1]});
            o.index.push_back((uint32_t)o.index.size());
        }
    }
    weld(o);
    p = std::move(o);
}

void finish(Part&& p, const std::string& name, const float* color, Model& out) {
    Material m;
    m.name = name;
    if (color) for (int i = 0; i < 3; i++) m.base[i] = std::pow(color[i], 2.2f);
    out.materials.push_back(m);
    p.material = 0;
    out.meshes.push_back({name, {std::move(p)}});
    Node n;
    n.name = name; n.mesh = 0;
    n.r = Quat(-0.70710678f, 0, 0, 0.70710678f);            // Z up → Y up
    out.nodes.push_back(n);
}

}  // namespace

std::string readStl(const Bytes& b, const std::string& name, Model& out) {
    Part p;
    uint32_t count = 0;
    if (b.size() >= 84) std::memcpy(&count, &b[80], 4);
    if (b.size() >= 84 && (uint64_t)count * 50 + 84 <= b.size() && (std::memcmp(b.data(), "solid", 5) != 0 || (uint64_t)count * 50 + 84 == b.size())) {
        p.pos.reserve((size_t)count * 9);
        for (uint32_t i = 0; i < count; i++) {
            float f[9];
            std::memcpy(f, &b[84 + (size_t)i * 50 + 12], 36);
            for (float x : f) if (!std::isfinite(x)) return "the file is broken";
            p.pos.insert(p.pos.end(), f, f + 9);
        }
    } else {
        std::istringstream in(std::string(b.begin(), b.end()));
        in.imbue(std::locale::classic());
        for (std::string w; in >> w;) if (w == "vertex") { float x, y, z; if (!(in >> x >> y >> z)) return "the file is broken"; p.pos.insert(p.pos.end(), {x, y, z}); }
        p.pos.resize(p.pos.size() / 9 * 9);
    }
    if (p.pos.empty()) return "there are no triangles in this file";
    for (size_t i = 0; i < p.pos.size() / 3; i++) p.index.push_back((uint32_t)i);
    smooth(p, 40);
    finish(std::move(p), stem(name), nullptr, out);
    return "";
}

std::string readPly(const Bytes& b, const std::string& name, Model& out) {
    // ---- the header says what follows
    struct Field { std::string name; int type = 0, listType = -1; };
    struct Kind { std::string name; uint64_t count = 0; std::vector<Field> fields; };
    std::vector<Kind> kinds;
    size_t at = 0;
    int format = -1;                                            // 0 text, 1 little, 2 big
    const auto typeOf = [](const std::string& t) { static const std::map<std::string, int> all = {{"char", 0}, {"int8", 0}, {"uchar", 1}, {"uint8", 1}, {"short", 2}, {"int16", 2}, {"ushort", 3}, {"uint16", 3}, {"int", 4}, {"int32", 4}, {"uint", 5}, {"uint32", 5}, {"float", 6}, {"float32", 6}, {"double", 7}, {"float64", 7}}; const auto i = all.find(t); return i == all.end() ? -1 : i->second; };
    if (b.size() < 4 || std::memcmp(b.data(), "ply", 3)) return "this is not a PLY file";
    for (bool end = false; !end;) {
        std::string line;
        while (at < b.size() && b[at] != '\n') line += (char)b[at++];
        if (at++ >= b.size() || line.size() > 4096) return "the header has no end";
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream in(line);
        std::string w;
        in >> w;
        if (w == "format") { in >> w; format = w == "ascii" ? 0 : w == "binary_little_endian" ? 1 : w == "binary_big_endian" ? 2 : -1; }
        else if (w == "element") { Kind k; in >> k.name >> k.count; kinds.push_back(k); }
        else if (w == "property" && !kinds.empty()) { Field f; std::string t; in >> t; if (t == "list") { std::string c; in >> c >> t; f.listType = typeOf(c); if (f.listType < 0) return "an unknown kind of number"; } f.type = typeOf(t); if (f.type < 0) return "an unknown kind of number"; in >> f.name; kinds.back().fields.push_back(f); }
        else if (w == "end_header") end = true;
    }
    if (format < 0) return "an unknown kind of PLY";
    std::istringstream text(format ? std::string() : std::string(b.begin() + (std::ptrdiff_t)std::min(at, b.size()), b.end()));
    text.imbue(std::locale::classic());
    bool broken = false;
    const auto number = [&](int type) -> double {
        if (!format) { double v = 0; if (!(text >> v)) broken = true; return v; }
        static const int size[] = {1, 1, 2, 2, 4, 4, 4, 8};
        const size_t n = (size_t)size[type];
        if (at + n > b.size()) { broken = true; return 0; }
        uint8_t q[8];
        for (size_t i = 0; i < n; i++) q[i] = b[format == 1 ? at + i : at + n - 1 - i];
        at += n;
        switch (type) {
            case 0: return (int8_t)q[0];
            case 1: return q[0];
            case 2: { int16_t v; std::memcpy(&v, q, 2); return v; }
            case 3: { uint16_t v; std::memcpy(&v, q, 2); return v; }
            case 4: { int32_t v; std::memcpy(&v, q, 4); return v; }
            case 5: { uint32_t v; std::memcpy(&v, q, 4); return v; }
            case 6: { float v; std::memcpy(&v, q, 4); return v; }
            default: { double v; std::memcpy(&v, q, 8); return v; }
        }
    };
    Part p;
    double color[3] = {}, colors = 0;
    for (const Kind& k : kinds) {
        const bool vertex = k.name == "vertex", face = k.name == "face";
        for (uint64_t i = 0; i < k.count && !broken; i++) {
            float pos[3] = {}, nr[3] = {}, uv[2] = {};
            bool hasN = false, hasUv = false;
            for (const Field& f : k.fields) {
                if (f.listType >= 0) {
                    const double n = number(f.listType);
                    if (n < 0 || n > 1e6) { broken = true; break; }
                    std::vector<uint32_t> l;
                    for (int c = 0; c < (int)n && !broken; c++) l.push_back((uint32_t)std::max(0.0, number(f.type)));
                    if (face && (f.name == "vertex_indices" || f.name == "vertex_index")) for (size_t c = 2; c < l.size(); c++) p.index.insert(p.index.end(), {l[0], l[c - 1], l[c]});
                    continue;
                }
                const double v = number(f.type);
                if (!vertex) continue;
                if (f.name == "x" || f.name == "y" || f.name == "z") pos[f.name[0] - 'x'] = (float)v;
                else if (f.name == "nx" || f.name == "ny" || f.name == "nz") { nr[f.name[1] - 'x'] = (float)v; hasN = true; }
                else if (f.name == "u" || f.name == "s" || f.name == "texture_u") { uv[0] = (float)v; hasUv = true; }
                else if (f.name == "v" || f.name == "t" || f.name == "texture_v") { uv[1] = 1 - (float)v; hasUv = true; }
                else if (f.name == "red" || f.name == "green" || f.name == "blue") { color[f.name == "red" ? 0 : f.name == "green" ? 1 : 2] += f.type == 1 ? v / 255 : v; colors += 1.0 / 3; }
            }
            if (!vertex) continue;
            for (float x : pos) if (!std::isfinite(x)) return "the file is broken";
            p.pos.insert(p.pos.end(), pos, pos + 3);
            if (hasN) p.normal.insert(p.normal.end(), nr, nr + 3);
            if (hasUv) p.uv.insert(p.uv.end(), uv, uv + 2);
        }
    }
    if (broken) return "the file ends too early";
    const uint32_t n = (uint32_t)(p.pos.size() / 3);
    for (uint32_t i : p.index) if (i >= n) return "a triangle has a corner that is not there";
    if (p.index.empty()) return "there are only points in this file, no triangles";
    if (p.normal.size() != p.pos.size()) { p.normal.clear(); smooth(p, 40); }
    float c[3];
    if (colors > 0) { for (int i = 0; i < 3; i++) c[i] = (float)(color[i] / colors); out.notes.push_back("Colours of single points became one colour"); }
    finish(std::move(p), stem(name), colors > 0 ? c : nullptr, out);
    return "";
}

}  // namespace vxe::convert
