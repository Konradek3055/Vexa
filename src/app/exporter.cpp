#include "exporter.h"
#include "bundle.h"
#include "signing.h"

#include <mutex>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>

#include "../core/parallel.h"
#include "../core/png.h"
#include "../core/sign.h"
#include "../core/zip.h"
#include "../engine/preload.h"
#include "project.h"
#include "project_list.h"
#include "video.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace vx {
std::string deflateRaw(const std::string& d, int level);
uint32_t crcOf(const std::string& d, uint32_t before);
}

namespace vxe::exporter {

namespace {

std::string u8(const fs::path& p) { const auto s = p.u8string(); return std::string(s.begin(), s.end()); }
bool slurp(const fs::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) return false;
    out.resize((size_t)f.tellg());
    f.seekg(0);
    return out.empty() || (bool)f.read(out.data(), (std::streamsize)out.size());
}
uint32_t g16(const std::string& s, size_t i) { return (uint32_t)(uint8_t)s[i] | (uint32_t)(uint8_t)s[i + 1] << 8; }
uint32_t g32(const std::string& s, size_t i) { return g16(s, i) | g16(s, i + 2) << 16; }
void p16(std::string& s, uint32_t v) { s += (char)v; s += (char)(v >> 8); }
void p32(std::string& s, uint32_t v) { p16(s, v & 0xFFFF); p16(s, v >> 16); }
void s16(std::string& s, size_t i, uint32_t v) { s[i] = (char)v; s[i + 1] = (char)(v >> 8); }
void s32(std::string& s, size_t i, uint32_t v) { s16(s, i, v & 0xFFFF); s16(s, i + 2, v >> 16); }
std::u16string wide(const std::string& s) {
    std::u16string o;
    for (size_t i = 0; i < s.size();) {
        const auto c = (unsigned char)s[i];
        const size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        uint32_t u = n == 1 ? c : c & (0xFFu >> (n + 1));
        for (size_t k = 1; k < n && i + k < s.size(); k++) u = u << 6 | ((unsigned char)s[i + k] & 63u);
        i += n;
        if (u >= 0x10000) { o += (char16_t)(0xD800 + ((u - 0x10000) >> 10 & 0x3FF)); o += (char16_t)(0xDC00 + (u & 0x3FF)); } else o += (char16_t)u;
    }
    return o;
}
/** Pictures and sounds are packed already. */
bool packs(const std::string& name) {
    static const char* done[] = {"png", "jpg", "jpeg", "ogg", "mp3", "flac", "so", "arsc"};
    const std::string e = assets::ext(name);
    return std::none_of(std::begin(done), std::end(done), [&](const char* d) { return e == d; });
}

// ---------------------------------------------------------------------------------------------- the icon

/** The middle of a picture as a square of n pixels; `border`: a part around it that some phones cut away. */
std::vector<uint8_t> square(const TextureData& t, int n, float border = 0) {
    std::vector<uint8_t> o((size_t)n * (size_t)n * 4);
    const int side = std::min(t.w, t.h);
    const float ox = (float)(t.w - side) / 2, oy = (float)(t.h - side) / 2, step = (float)side / ((float)n * (1 - 2 * border));
    const int sub = std::clamp((int)std::ceil(step), 1, 8);
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        float sum[4] = {};
        for (int j = 0; j < sub; j++) for (int i = 0; i < sub; i++) {
            const float u = ox + ((float)x - (float)n * border + ((float)i + 0.5f) / (float)sub) * step - 0.5f, v = oy + ((float)y - (float)n * border + ((float)j + 0.5f) / (float)sub) * step - 0.5f;
            const int x0 = (int)std::floor(u), y0 = (int)std::floor(v);
            const float fx = u - (float)x0, fy = v - (float)y0;
            for (int k = 0; k < 4; k++) {
                const uint8_t* p = &t.rgba[((size_t)std::clamp(y0 + (k >> 1), 0, t.h - 1) * (size_t)t.w + (size_t)std::clamp(x0 + (k & 1), 0, t.w - 1)) * 4];
                const float w = (k & 1 ? fx : 1 - fx) * (k >> 1 ? fy : 1 - fy) * (float)p[3];
                for (int c = 0; c < 3; c++) sum[c] += (float)p[c] * w;
                sum[3] += w;
            }
        }
        uint8_t* p = &o[((size_t)y * (size_t)n + (size_t)x) * 4];
        for (int c = 0; c < 3; c++) p[c] = (uint8_t)std::clamp(sum[3] > 0 ? sum[c] / sum[3] + 0.5f : 0.0f, 0.0f, 255.0f);
        p[3] = (uint8_t)std::clamp(sum[3] / (float)(sub * sub) + 0.5f, 0.0f, 255.0f);
    }
    return o;
}

/** `made`: there was none, an orange tile stands in. `picture`: rather the picture of the project than the icon that was chosen. */
TextureData iconOf(const Options& o, const Json& project, const fs::path& path, bool picture = false, bool* made = nullptr) {
    TextureData t;
    if (made) *made = false;
    std::string err;
    std::vector<uint8_t> b;
    const AssetReader read = project::folderReader(u8(path));
    std::string s;
    if (picture && o.picture.empty() && slurp(path.parent_path() / ".vx" / fs::u8path(u8(path.stem()) + ".png"), s)) b.assign(s.begin(), s.end());
    for (const std::string& n : {picture ? o.picture : std::string(), o.icon}) if (b.empty() && !n.empty() && assets::safeName(n)) {
        const Json& own = project["assets"][n]["data"];
        if (own.isStr()) { const std::string d = assets::base64Decode(own.str()); b.assign(d.begin(), d.end()); } else read(n, b);
    }
    if (b.empty() && slurp(path.parent_path() / ".vx" / fs::u8path(u8(path.stem()) + ".png"), s)) b.assign(s.begin(), s.end());
    if (!b.empty() && assets::decodeImage(b, t, err) && t.w > 0 && t.h > 0) return t;
    // nothing to show yet: an orange tile on grey
    if (made) *made = true;
    t.w = t.h = 64;
    t.rgba.assign(64 * 64 * 4, 255);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        const bool in = x > 16 && x < 47 && y > 16 && y < 47;
        const uint8_t c[3] = {uint8_t(in ? 255 : 32), uint8_t(in ? 138 : 36), uint8_t(in ? 61 : 43)};
        std::copy(c, c + 3, &t.rgba.own()[(size_t)(y * 64 + x) * 4]);
    }
    return t;
}

// ---------------------------------------------------------------------------------------------- Windows programs

struct Resource { std::u16string type, name; uint32_t typeId = 0, nameId = 0, lang = 0; std::string data; };

/** The program without a signature of others, as a window program, with the icon and the name of the game. */
std::string windowsProgram(std::string exe, const TextureData& icon, const Options& o, std::string& err) {
    if (exe.size() < 1024 || exe.compare(0, 2, "MZ") != 0) { err = "The player for Windows is damaged"; return ""; }
    const size_t pe = g32(exe, 0x3C);
    if (pe + 264 > exe.size() || exe.compare(pe, 4, std::string("PE\0\0", 4)) != 0 || g16(exe, pe + 24) != 0x20B) { err = "The player for Windows is damaged"; return ""; }
    const size_t opt = pe + 24, dirs = opt + 112, sections = opt + g16(exe, pe + 20);
    uint32_t n = g16(exe, pe + 6);
    s16(exe, opt + 68, 2);                                  // no console window
    s32(exe, opt + 64, 0);
    // the signature is of the engine, not of this game, and would be broken now
    if (const uint32_t at = g32(exe, dirs + 32), size = g32(exe, dirs + 36); at) { if ((size_t)at + size + 8 >= exe.size() && at < exe.size()) exe.resize(at); s32(exe, dirs + 32, 0); s32(exe, dirs + 36, 0); }
    if (sections + (size_t)(n + 1) * 40 > g32(exe, opt + 60) || sections + (size_t)(n + 1) * 40 > exe.size()) return exe;       // no room for one more section: it stays without an icon

    // ---- what is there already
    std::vector<Resource> list;
    auto at = [&](uint32_t rva) -> size_t {
        for (uint32_t i = 0; i < n; i++) { const size_t s = sections + i * 40; const uint32_t va = g32(exe, s + 12), size = g32(exe, s + 16); if (rva >= va && rva < va + size) return g32(exe, s + 20) + (rva - va); }
        return 0;
    };
    if (const size_t root = g32(exe, dirs + 16) ? at(g32(exe, dirs + 16)) : 0) {
        std::function<void(size_t, int, Resource)> walk = [&](size_t dir, int level, Resource r) {
            if (level > 2 || dir + 16 > exe.size()) return;
            const uint32_t count = g16(exe, dir + 12) + g16(exe, dir + 14);
            for (uint32_t i = 0; i < count && dir + 24 + i * 8 <= exe.size(); i++) {
                const uint32_t id = g32(exe, dir + 16 + i * 8), to = g32(exe, dir + 20 + i * 8);
                std::u16string s;
                if (id >> 31) { const size_t p = root + (id & 0x7FFFFFFF); if (p + 2 > exe.size()) return; for (uint32_t k = 0; k < g16(exe, p) && p + 4 + k * 2 <= exe.size(); k++) s += (char16_t)g16(exe, p + 2 + k * 2); }
                Resource x = r;
                if (level == 0) { x.type = s; x.typeId = s.empty() ? id : 0; } else if (level == 1) { x.name = s; x.nameId = s.empty() ? id : 0; } else x.lang = id;
                if (to >> 31) walk(root + (to & 0x7FFFFFFF), level + 1, x);
                else if (root + to + 16 <= exe.size()) { const size_t d = at(g32(exe, root + to)); const uint32_t size = g32(exe, root + to + 4); if (d && d + size <= exe.size()) { x.data = exe.substr(d, size); list.push_back(x); } }
            }
        };
        walk(root, 0, {});
    }
    constexpr uint32_t ICON = 3, GROUP = 14, VERSION = 16;
    list.erase(std::remove_if(list.begin(), list.end(), [](const Resource& r) { return r.type.empty() && (r.typeId == ICON || r.typeId == GROUP || r.typeId == VERSION); }), list.end());
    // ---- the icon in its sizes
    std::string group;
    p16(group, 0); p16(group, 1); p16(group, 6);
    uint32_t id = 0;
    for (const int s : {256, 64, 48, 32, 24, 16}) {
        const std::vector<uint8_t> px = square(icon, s);
        std::string d;
        if (s == 256) d = pngBytes(s, s, px.data(), false, true);
        else {
            p32(d, 40); p32(d, (uint32_t)s); p32(d, (uint32_t)s * 2); p16(d, 1); p16(d, 32);
            for (int k = 0; k < 6; k++) p32(d, 0);
            for (int y = s - 1; y >= 0; y--) for (int x = 0; x < s; x++) { const uint8_t* p = &px[(size_t)(y * s + x) * 4]; d += (char)p[2]; d += (char)p[1]; d += (char)p[0]; d += (char)p[3]; }
            d.append((size_t)((s + 31) / 32 * 4 * s), 0);
        }
        Resource r; r.typeId = ICON; r.nameId = ++id; r.lang = 1033; r.data = d;
        list.push_back(r);
        group += (char)(s & 255); group += (char)(s & 255); group += '\0'; group += '\0'; p16(group, 1); p16(group, 32); p32(group, (uint32_t)d.size()); p16(group, id);
    }
    { Resource r; r.typeId = GROUP; r.nameId = 1; r.lang = 1033; r.data = group; list.push_back(r); }
    // ---- name and version, for the explorer and the task manager
    {
        auto node = [](const std::string& key, uint32_t type, const std::string& value, uint32_t valueLen, const std::vector<std::string>& in) {
            std::string b;
            p16(b, 0); p16(b, valueLen); p16(b, type);
            for (char c : key) p16(b, (uint32_t)(uint8_t)c);
            p16(b, 0);
            while (b.size() % 4) b += '\0';
            b += value;
            for (const std::string& c : in) { while (b.size() % 4) b += '\0'; b += c; }
            s16(b, 0, (uint32_t)b.size());
            return b;
        };
        auto text = [&](const char* key, const std::string& v) { std::string d; const std::u16string w = wide(v); for (char16_t c : w) p16(d, c); p16(d, 0); return node(key, 1, d, (uint32_t)w.size() + 1, {}); };
        uint32_t v[4] = {};
        size_t k = 0;
        for (char c : o.version) { if (c == '.') { if (++k > 3) break; } else if (c >= '0' && c <= '9' && v[k] < 6500) v[k] = v[k] * 10 + (uint32_t)(c - '0'); }
        std::string fixed;
        for (uint32_t x : {0xFEEF04BDu, 0x10000u, v[0] << 16 | v[1], v[2] << 16 | v[3], v[0] << 16 | v[1], v[2] << 16 | v[3], 0x3Fu, 0u, 0x40004u, 1u, 0u, 0u, 0u}) p32(fixed, x);
        std::string tr; p16(tr, 1033); p16(tr, 1200);
        Resource r; r.typeId = VERSION; r.nameId = 1; r.lang = 1033;
        r.data = node("VS_VERSION_INFO", 0, fixed, (uint32_t)fixed.size(), {
            node("StringFileInfo", 1, "", 0, {node("040904B0", 1, "", 0, {text("FileDescription", o.title), text("FileVersion", o.version), text("ProductName", o.title), text("ProductVersion", o.version), text("Comments", "Made with VX Engine")})}),
            node("VarFileInfo", 1, "", 0, {node("Translation", 0, tr, 4, {})})});
        list.push_back(r);
    }
    // ---- a new section with all of it; the tree is sorted: names first, then numbers
    std::map<std::pair<bool, std::pair<std::u16string, uint32_t>>, std::map<std::pair<bool, std::pair<std::u16string, uint32_t>>, std::map<uint32_t, const Resource*>>> tree;
    for (const Resource& r : list) tree[{r.type.empty(), {r.type, r.typeId}}][{r.name.empty(), {r.name, r.nameId}}][r.lang] = &r;
    size_t dirBytes = 16 + tree.size() * 8, leaves = 0;
    for (auto& [t, names] : tree) { dirBytes += 16 + names.size() * 8; for (auto& [m, langs] : names) { dirBytes += 16 + langs.size() * 8; leaves += langs.size(); } }
    const uint32_t align = g32(exe, opt + 32), fileAlign = g32(exe, opt + 36);
    uint32_t va = 0;
    for (uint32_t i = 0; i < n; i++) { const size_t s = sections + i * 40; va = std::max(va, g32(exe, s + 12) + std::max(g32(exe, s + 8), g32(exe, s + 16))); }
    va = (va + align - 1) / align * align;
    std::string dir(dirBytes, 0), entries, strings, data;
    const size_t entryAt = dirBytes, stringAt = entryAt + leaves * 16;
    for (const Resource& r : list) (void)r;
    size_t stringBytes = 0;
    for (auto& [t, names] : tree) { if (!t.first) stringBytes += 2 + t.second.first.size() * 2; for (auto& [m, l] : names) if (!m.first) stringBytes += 2 + m.second.first.size() * 2; }
    const size_t dataAt = (stringAt + stringBytes + 15) / 16 * 16;
    size_t next = 0;
    auto open = [&](size_t named, size_t ids) { const size_t p = next; next += 16 + (named + ids) * 8; s16(dir, p + 12, (uint32_t)named); s16(dir, p + 14, (uint32_t)ids); return p + 16; };
    auto idOf = [&](const std::pair<bool, std::pair<std::u16string, uint32_t>>& k) -> uint32_t {
        if (k.first) return k.second.second;
        const uint32_t p = (uint32_t)(stringAt + strings.size());
        p16(strings, (uint32_t)k.second.first.size());
        for (char16_t c : k.second.first) p16(strings, c);
        return p | 1u << 31;
    };
    auto named = [](const auto& m) { return (size_t)std::count_if(m.begin(), m.end(), [](const auto& x) { return !x.first.first; }); };
    size_t p0 = open(named(tree), tree.size() - named(tree));
    for (auto& [t, names] : tree) {
        s32(dir, p0, idOf(t)); s32(dir, p0 + 4, (uint32_t)next | 1u << 31); p0 += 8;
        size_t p1 = open(named(names), names.size() - named(names));
        for (auto& [m, langs] : names) {
            s32(dir, p1, idOf(m)); s32(dir, p1 + 4, (uint32_t)next | 1u << 31); p1 += 8;
            size_t p2 = open(0, langs.size());
            for (auto& [lang, r] : langs) {
                s32(dir, p2, lang); s32(dir, p2 + 4, (uint32_t)(entryAt + entries.size())); p2 += 8;
                p32(entries, va + (uint32_t)(dataAt + data.size())); p32(entries, (uint32_t)r->data.size()); p32(entries, 0); p32(entries, 0);
                data += r->data;
                while (data.size() % 16) data += '\0';
            }
        }
    }
    std::string sec = dir + entries + strings;
    sec.resize(dataAt, 0);
    sec += data;
    const auto size = (uint32_t)sec.size();
    while (exe.size() % fileAlign) exe += '\0';
    const auto raw = (uint32_t)exe.size();
    sec.resize((sec.size() + fileAlign - 1) / fileAlign * fileAlign, 0);
    const size_t h = sections + (size_t)n * 40;
    std::string head(".vxgame", 7);
    head += '\0';
    p32(head, size); p32(head, va); p32(head, (uint32_t)sec.size()); p32(head, raw);
    p32(head, 0); p32(head, 0); p32(head, 0); p32(head, 0x40000040);
    std::copy(head.begin(), head.end(), exe.begin() + (std::ptrdiff_t)h);
    s16(exe, pe + 6, n + 1);
    s32(exe, opt + 56, (va + size + align - 1) / align * align);
    s32(exe, dirs + 16, va); s32(exe, dirs + 20, size);
    exe += sec;
    return exe;
}

// ---------------------------------------------------------------------------------------------- Android apps

/** The manifest of an app in the binary form of Android, with the values of the game. */
std::string androidManifest(const std::string& in, const Options& o, std::string& err) {
    auto bad = [&] { err = "The player for Android is damaged"; return std::string(); };
    if (in.size() < 36 || g16(in, 0) != 3 || g16(in, 8) != 1) return bad();
    const size_t pool = 8, poolSize = g32(in, pool + 4);
    if (pool + poolSize > in.size()) return bad();
    const uint32_t count = g32(in, pool + 8);
    const bool utf8 = g32(in, pool + 16) & 0x100;
    const size_t text = pool + g32(in, pool + 20), index = pool + g16(in, pool + 2);
    std::vector<std::u16string> strings;
    for (uint32_t i = 0; i < count; i++) {
        if (index + i * 4 + 4 > in.size()) return bad();
        size_t p = text + g32(in, index + i * 4);
        if (p + 4 > in.size()) return bad();
        if (utf8) {
            p += (uint8_t)in[p] & 0x80 ? 2 : 1;
            size_t n = (uint8_t)in[p++];
            if (n & 0x80) n = (n & 0x7F) << 8 | (uint8_t)in[p++];
            if (p + n > in.size()) return bad();
            strings.push_back(wide(in.substr(p, n)));
        } else {
            size_t n = g16(in, p); p += 2;
            if (n & 0x8000) { n = (n & 0x7FFF) << 16 | g16(in, p); p += 2; }
            if (p + n * 2 > in.size()) return bad();
            std::u16string s;
            for (size_t k = 0; k < n; k++) s += (char16_t)g16(in, p + k * 2);
            strings.push_back(s);
        }
    }
    auto add = [&](const std::string& s) { strings.push_back(wide(s)); return (uint32_t)strings.size() - 1; };
    auto is = [&](uint32_t i, const char16_t* s) { return i < strings.size() && strings[i] == s; };
    constexpr uint32_t NONE = 0xFFFFFFFF, REFERENCE = 1, TEXT = 3;
    std::string body;
    uint32_t icon = 0;
    size_t iconAt = 0, dropped = 0;
    bool named = false, shown = false;
    std::vector<bool> drop;
    for (size_t p = pool + poolSize; p + 8 <= in.size();) {
        const uint32_t type = g16(in, p), size = g32(in, p + 4);
        if (size < 8 || p + size > in.size()) return bad();
        std::string c = in.substr(p, size);
        p += size;
        if (type == 0x0102 && size >= 36) {
            const uint32_t element = g32(c, 20), attrs = g16(c, 28);
            const size_t first = 16 + g16(c, 24);
            if (first + attrs * 20 > c.size()) return bad();
            auto attr = [&](const char16_t* name) -> size_t { for (uint32_t i = 0; i < attrs; i++) if (is(g32(c, first + i * 20 + 4), name)) return first + i * 20; return 0; };
            auto put = [&](size_t a, uint32_t t, uint32_t v) { s32(c, a + 8, t == TEXT ? v : NONE); s32(c, a + 12, 8 | t << 24); s32(c, a + 16, v); };
            bool away = false;
            if (is(element, u"manifest")) {
                if (const size_t a = attr(u"package")) { put(a, TEXT, add(o.package)); named = true; }
                if (const size_t a = attr(u"versionName")) put(a, TEXT, add(o.version));
                if (const size_t a = attr(u"versionCode")) put(a, 0x10, (uint32_t)o.code);
            } else if (is(element, u"uses-permission")) { const size_t a = attr(u"name"); away = !(o.internet && a && is(g32(c, a + 8), u"android.permission.INTERNET")); }       // a game has no rights, but the internet when its project names hosts for download()
            else if (is(element, u"meta-data")) {
                const size_t a = attr(u"name"), r = attr(u"resource");
                if (a && r && is(g32(c, a + 8), u"vexa.game_icon")) { icon = g32(c, r + 16); away = true; }
            } else if (is(element, u"application")) {
                if (const size_t a = attr(u"label")) { put(a, TEXT, add(o.title)); shown = true; }
                if (const size_t a = attr(u"icon")) iconAt = body.size() + a;
                if (const size_t a = attr(u"isGame")) put(a, 0x12, NONE);
                if (const size_t a = attr(u"appCategory")) put(a, 0x10, 0);
            } else if (is(element, u"activity")) {
                if (const size_t a = attr(u"screenOrientation")) put(a, 0x10, o.turn == 1 ? 6u : o.turn == 2 ? 7u : 10u);
            }
            drop.push_back(away);
            if (away) { dropped++; continue; }
        } else if (type == 0x0103) {
            if (drop.empty()) return bad();
            const bool away = drop.back();
            drop.pop_back();
            if (away) continue;
        }
        body += c;
    }
    if (!named || !shown) return bad();
    if (icon && iconAt) { s32(body, iconAt + 8, NONE); s32(body, iconAt + 12, 8 | REFERENCE << 24); s32(body, iconAt + 16, icon); }
    std::string offsets, chars;
    for (const std::u16string& s : strings) {
        p32(offsets, (uint32_t)chars.size());
        if (s.size() > 0x7FFF) return bad();
        p16(chars, (uint32_t)s.size());
        for (char16_t c : s) p16(chars, c);
        p16(chars, 0);
    }
    while (chars.size() % 4) chars += '\0';
    std::string out;
    p16(out, 3); p16(out, 8); p32(out, (uint32_t)(8 + 28 + offsets.size() + chars.size() + body.size()));
    p16(out, 1); p16(out, 28); p32(out, (uint32_t)(28 + offsets.size() + chars.size())); p32(out, (uint32_t)strings.size()); p32(out, 0); p32(out, 0); p32(out, (uint32_t)(28 + offsets.size())); p32(out, 0);
    return out + offsets + chars + body;
}

// ---------------------------------------------------------------------------------------------- the files of the game

/** A PNG that is really packed (the one in png.h is only for speed). */
std::string pngOf(const std::vector<uint8_t>& rgba, int w, int h, bool alpha) {
    const size_t c = alpha ? 4 : 3, row = (size_t)w * c;
    std::string raw;
    raw.reserve((row + 1) * (size_t)h);
    std::vector<uint8_t> now(row), before(row, 0), tried(row), best(row);
    for (int y = 0; y < h; y++) {
        for (size_t x = 0; x < (size_t)w; x++) for (size_t k = 0; k < c; k++) now[x * c + k] = rgba[((size_t)y * (size_t)w + x) * 4 + k];
        long long least = -1;
        int kind = 0;
        for (int f : {0, 1, 2, 4}) {                            // what is left after guessing from the neighbours: the smaller, the better it packs
            long long sum = 0;
            for (size_t i = 0; i < row; i++) {
                const int a = i >= c ? now[i - c] : 0, b = before[i], d = i >= c ? before[i - c] : 0, p = a + b - d, pa = std::abs(p - a), pb = std::abs(p - b), pd = std::abs(p - d);
                const int guess = f == 0 ? 0 : f == 1 ? a : f == 2 ? b : pa <= pb && pa <= pd ? a : pb <= pd ? b : d;
                tried[i] = (uint8_t)(now[i] - guess);
                sum += std::abs((int)(int8_t)tried[i]);
            }
            if (least < 0 || sum < least) { least = sum; kind = f; best = tried; }
        }
        raw += (char)kind;
        raw.append((const char*)best.data(), row);
        std::swap(now, before);
    }
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw.size(); i++) { a = (a + (uint8_t)raw[i]) % 65521; b = (b + a) % 65521; }
    std::string out("\x89PNG\r\n\x1a\n", 8);
    const auto big = [](uint32_t v) { std::string t; for (int k = 24; k >= 0; k -= 8) t += (char)(v >> k); return t; };
    const auto chunk = [&](const std::string& n, const std::string& d) { out += big((uint32_t)d.size()) + n + d + big(vx::crcOf(n + d, 0)); };
    chunk("IHDR", big((uint32_t)w) + big((uint32_t)h) + (char)8 + (char)(alpha ? 6 : 2) + std::string(3, 0));
    chunk("IDAT", std::string("\x78\x9c", 2) + vx::deflateRaw(raw, 6) + big(b << 16 | a));
    chunk("IEND", "");
    return out;
}

/** A picture whose longer side is at most `most`: every pixel is the mean of a square of them. Empty: it stays as it is. */
std::string smaller(const std::string& name, const std::string& d, int most) {
    const bool jpg = d.size() > 3 && !d.compare(0, 2, "\xFF\xD8"), png = d.size() > 8 && !d.compare(1, 3, "PNG");
    if (!jpg && !png) return "";
    TextureData t;
    std::string err;
    if (!assets::decodeImage(std::vector<uint8_t>(d.begin(), d.end()), t, err) || std::max(t.w, t.h) <= most) return "";
    int k = 1;
    while (std::max(t.w, t.h) / k > most) k *= 2;                       // halves, so that what repeats still fits
    const int w = std::max(1, t.w / k), h = std::max(1, t.h / k);
    const std::vector<uint8_t>& px = t.rgba.all();
    std::vector<uint8_t> o((size_t)w * (size_t)h * 4);
    bool alpha = false;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        uint64_t sum[3] = {}, part = 0;
        for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) {
            const uint8_t* p = &px[((size_t)std::min(y * k + j, t.h - 1) * (size_t)t.w + (size_t)std::min(x * k + i, t.w - 1)) * 4];
            const uint64_t weight = p[3] + 1ull;                        // what cannot be seen gives next to no colour
            for (int c = 0; c < 3; c++) sum[c] += p[c] * weight;
            part += weight;
        }
        uint8_t* q = &o[((size_t)y * (size_t)w + (size_t)x) * 4];
        const uint64_t n = (uint64_t)k * (uint64_t)k;
        for (int c = 0; c < 3; c++) q[c] = (uint8_t)((sum[c] + part / 2) / part);
        q[3] = (uint8_t)((part - n + n / 2) / n);
        alpha |= q[3] < 255;
    }
    const std::string out = jpg ? jpeg(o.data(), w, h, 92) : pngOf(o, w, h, alpha);
    (void)name;
    return out.size() < d.size() ? out : "";
}

/** The same for all pictures inside of a GLB. */
std::string smallerGlb(const std::string& d, int most) {
    if (d.size() < 28 || d.compare(0, 4, "glTF")) return "";
    const uint64_t text = g32(d, 12), bin = 28 + text;
    if (bin > d.size() || d.compare(16, 4, "JSON")) return "";
    Json j;
    try { j = Json::parse(d.substr(20, (size_t)text)); } catch (std::exception&) { return ""; }
    std::map<size_t, std::string> fresh;
    for (Json& i : j.ref("images").items()) {
        if (!i["bufferView"].isNum()) continue;
        const size_t v = (size_t)i["bufferView"].num();
        if (v >= j["bufferViews"].size() || fresh.count(v)) continue;
        const Json& q = j["bufferViews"][v];
        const double at = q["byteOffset"].num(0), n = q["byteLength"].num(0);
        if (q["buffer"].num(0) != 0 || at < 0 || n < 1 || (double)bin + at + n > (double)d.size()) return "";
        if (std::string s = smaller("", d.substr((size_t)bin + (size_t)at, (size_t)n), most); !s.empty()) fresh[v] = std::move(s);
    }
    if (fresh.empty()) return "";
    std::string b;
    size_t v = 0;
    for (Json& q : j.ref("bufferViews").items()) {
        const double at = q["byteOffset"].num(0), n = q["byteLength"].num(0);
        if (q["buffer"].num(0) != 0 || at < 0 || (double)bin + at + n > (double)d.size()) return "";       // something else than what is made here: hands off
        while (b.size() % 8) b += (char)0;
        const auto f = fresh.find(v++);
        q.set("byteOffset", (double)b.size());
        if (f != fresh.end()) { q.set("byteLength", (double)f->second.size()); b += f->second; } else b.append(d, (size_t)bin + (size_t)at, (size_t)n);
    }
    while (b.size() % 4) b += (char)0;
    if (j["buffers"].size() != 1) return "";
    j.ref("buffers").at(0).set("byteLength", (double)b.size());
    std::string t = j.dump(), out = "glTF";
    while (t.size() % 4) t += ' ';
    p32(out, 2); p32(out, (uint32_t)(28 + t.size() + b.size())); p32(out, (uint32_t)t.size()); out += "JSON"; out += t; p32(out, (uint32_t)b.size()); out += std::string("BIN\0", 4); out += b;
    return out;
}

/** A picture made smaller; every new point is the mean of what it covers. */
std::vector<uint8_t> shrunk(const TextureData& t, int w, int h) {
    std::vector<uint8_t> o((size_t)w * (size_t)h * 4);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const int x0 = (int)((int64_t)x * t.w / w), x1 = std::max(x0 + 1, (int)((int64_t)(x + 1) * t.w / w)), y0 = (int)((int64_t)y * t.h / h), y1 = std::max(y0 + 1, (int)((int64_t)(y + 1) * t.h / h));
        uint64_t sum[4] = {};
        for (int v = y0; v < y1; v++) for (int u = x0; u < x1; u++) for (int c = 0; c < 4; c++) sum[c] += t.rgba[((size_t)v * (size_t)t.w + (size_t)u) * 4 + (size_t)c];
        for (int c = 0; c < 4; c++) o[((size_t)y * (size_t)w + (size_t)x) * 4 + (size_t)c] = (uint8_t)(sum[c] / (uint64_t)((x1 - x0) * (y1 - y0)));
    }
    return o;
}
}  // namespace

LaunchPictures launchPictures(const Json& project, const std::string& projectPath) {
    LaunchPictures l;
    const Options o = Options::of(project);
    bool none = false;
    const TextureData p = iconOf(o, project, fs::u8path(projectPath), true, &none);
    if (none) return l;
    const int w = std::min(1280, p.w), h = std::max(1, (int)((int64_t)p.h * w / p.w));
    l.picture = pngBytes(w, h, shrunk(p, w, h).data());
    l.icon = pngBytes(256, 256, square(iconOf(o, project, fs::u8path(projectPath)), 256).data(), false, true);
    return l;
}

namespace {
using Files = std::vector<std::pair<std::string, std::string>>;
/** Calls `f` with all files of the game, some at a time: they are read, made smaller and packed on all cores. */
std::string files(const Json& project, const fs::path& path, const Options& o, int most, const std::function<std::string(Files&)>& f) {
    Json p = project;
    p.set("export", o.json());
    // where a model came from is nobody's business but that of its maker
    std::vector<std::string> made;
    for (auto& [n, a] : p["assets"].fields()) if (a.has("source")) made.push_back(n);
    for (const std::string& n : made) { p.ref("assets").ref(n).remove("source"); p.ref("assets").ref(n).remove("source_time"); }
    { Files one{{"game.vxp", p.dump()}}; if (std::string e = f(one); !e.empty()) return e; }
    if (const LaunchPictures l = launchPictures(project, u8(path)); !l.picture.empty()) { Files two{{LAUNCH_PICTURE, l.picture}, {LAUNCH_ICON, l.icon}}; if (std::string e = f(two); !e.empty()) return e; }
    std::error_code ec;
    const fs::path root = path.parent_path();
    std::vector<std::string> names;
    // of a plugin only what the game uses: a library of materials has a hundred pictures, a game shows five of them
    std::string spoken;
    if (project["plugins"].size()) {
        Json rest = project;
        rest.remove("plugins"); rest.remove("materials");
        spoken = rest.dump();
        const auto used = usedMaterials(project);
        for (auto& [n, m] : project["materials"].fields()) {
            bool own = true;                                 // one that the user has made counts always
            for (auto& [id, q] : project["plugins"].fields()) own = own && !q["shared"]["materials"].has(n);
            if (own || used.count(n)) spoken += m.dump();
        }
    }
    std::set<std::string> away;                                       // settings, "leave_out": files that lie in the folder but not in the game
    for (const Json& n : project["settings"]["leave_out"].items()) away.insert(n.str());
    const auto needed = [&](const std::string& n) {
        if (n.rfind("plugins/", 0) || spoken.empty() || project::assetKind(n) == "model" || spoken.find(n) != std::string::npos) return true;
        const std::string e = assets::ext(n), dir = n.substr(0, n.rfind('/') + 1);
        if (e == "bin" || e == "mtl") return true;
        for (auto& [k, s] : project["scripts"].fields()) if (s.str().find(dir) != std::string::npos) return true;      // a script that puts names together
        // pictures beside a model belong to it
        std::error_code no;
        for (const auto& x : fs::directory_iterator((root / fs::u8path(n)).parent_path(), no)) if (project::assetKind(u8(x.path().filename())) == "model") return true;
        return false;
    };
    for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const std::string leaf = u8(it->path().filename());
        if (it->is_directory(ec)) { if (it.depth() > 6 || leaf[0] == '.' || (it.depth() == 0 && leaf == "build") || project::isCountry(it->path())) it.disable_recursion_pending(); continue; }
        const std::string rel = u8(fs::relative(it->path(), root, ec)), kind = project::assetKind(rel), e = assets::ext(rel);
        std::string name = rel;
        std::replace(name.begin(), name.end(), '\\', '/');
        if (leaf[0] == '.' || !assets::safeName(name) || (kind != "model" && kind != "image" && kind != "sound" && kind != "look" && kind != "sky" && e != "bin" && e != "mtl")) continue;
        if (!needed(name) || away.count(name)) continue;
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    for (size_t i = 0; i < names.size();) {
        Files some;
        uint64_t bytes = 0;
        for (; i < names.size() && some.size() < 64 && (some.empty() || bytes < 160ull << 20); i++) { bytes += fs::file_size(root / fs::u8path(names[i]), ec); some.push_back({names[i], ""}); }
        std::vector<char> bad(some.size(), 0);
        parallelFor(some.size(), [&](size_t k) {
            auto& [n, d] = some[k];
            if (!slurp(root / fs::u8path(n), d)) { bad[k] = 1; return; }
            if (most <= 0) return;
            const std::string kind = project::assetKind(n), e = assets::ext(n);
            std::string s = e == "glb" ? smallerGlb(d, most) : kind == "image" ? smaller(n, d, most) : "";
            if (!s.empty()) d = std::move(s);
        });
        for (size_t k = 0; k < some.size(); k++) if (bad[k]) return "Cannot read " + some[k].first;
        if (std::string e = f(some); !e.empty()) return e;
    }
    return "";
}

/** Where a file can be cut so that what several files have in common becomes a piece of its own: the pictures and numbers of a GLB. */
std::vector<size_t> cuts(const std::string& name, const std::string& d) {
    std::vector<size_t> c;
    if (assets::ext(name) == "glb" && d.size() > 28 && !d.compare(0, 4, "glTF")) {
        const uint64_t text = g32(d, 12), bin = 28 + text;
        if (bin < d.size()) try {
            const Json head = Json::parse(d.substr(20, (size_t)text));
            for (const Json& v : head["bufferViews"].items()) {
                const double at = v["byteOffset"].num(0), n = v["byteLength"].num(0);
                if (n < 16384 || at < 0 || (double)bin + at + n > (double)d.size()) continue;            // small ones stay together
                c.push_back((size_t)bin + (size_t)at); c.push_back((size_t)bin + (size_t)(at + n));
            }
        } catch (std::exception&) { c.clear(); }                 // not what it says: it stays whole
    }
    std::sort(c.begin(), c.end());
    std::vector<size_t> out{0};
    for (size_t x : c) if (x > out.back() && x < d.size()) out.push_back(x);
    out.push_back(d.size());
    return out;
}
/** Is it worth packing? A bit of its middle is tried: pictures and sounds are packed already, numbers of a mesh are not. */
bool shrinks(const std::string& d) {
    const std::string some = d.size() <= 65536 ? d : d.substr(d.size() / 2, 65536);
    int n[256] = {};
    for (char c : some) n[(uint8_t)c]++;
    double bits = 0;
    for (int k : n) if (k) bits -= k * std::log2((double)k / (double)some.size());
    return bits < 7.5 * (double)some.size();
}

const char* const CONTENT = "Content";
const char* const ENGINE = "Engine";
const char* const PACK = ".vxpak";

std::string hex(const std::string& s) { std::string o; for (unsigned char c : s) { o += "0123456789abcdef"[c >> 4]; o += "0123456789abcdef"[c & 15]; } return o; }
/** In which pack a piece lies. */
const char* packKind(const std::string& file, const std::string& piece) {
    const auto begins = [&](const char* m, size_t n) { return piece.size() > n && !piece.compare(0, n, m, n); };
    if (begins("\x89PNG", 4) || begins("\xff\xd8\xff", 3) || begins("\xabKTX", 4)) return "textures";
    const std::string kind = project::assetKind(file);
    return kind == "image" || kind == "sky" ? "textures" : kind == "sound" ? "sounds" : "models";
}
Json manifestOf(const fs::path& folder) {
    std::string s;
    if (slurp(folder / "manifest.json", s)) try { Json j = Json::parse(s); if (j["format"].str() == "vexa-game") return j; } catch (std::exception&) {}
    return Json::object();
}

std::string zipped(ZipWriter& z, const std::string& before, const Files& l) {
    std::vector<ZipWriter::Packed> p(l.size());
    parallelFor(l.size(), [&](size_t i) { p[i] = ZipWriter::packed(l[i].second, packs(l[i].first)); });
    for (size_t i = 0; i < l.size() && z.error.empty(); i++) z.add(before + l[i].first, p[i]);
    return z.error;
}

/** The folder of a finished game:
 *    Game.exe                  the player with the icon; it stays the same when only the game changes
 *    Content/manifest.json     what belongs to the game: every pack, how large it is and what is in it
 *    Content/game.vxpak        scenes, scripts, settings, and which file is made of which pieces
 *    Content/models_000.vxpak, textures_000.vxpak, sounds_000.vxpak, …
 *    Engine/                   libraries and licences of the engine
 *  Texture data is taken out of the models and lies with the textures, once, however many models carry it.
 *  A pack in which nothing has changed is not written again: an update of a game is only what is new. */
std::string withFolder(const std::string& program, const Options& o, const Json& project, const fs::path& path, const fs::path& out, uint64_t& total) {
    constexpr uint64_t MOST = 512ull << 20;
    std::error_code ec;
    const fs::path folder = out.parent_path() / CONTENT, fresh_ = out.parent_path() / "Content.part";
    fs::remove_all(fresh_, ec);
    fs::create_directories(fresh_, ec);
    if (ec) return "Cannot write " + u8(fresh_);
    struct Pack { std::ofstream f; std::unique_ptr<ZipWriter> z; int part = -1; std::string name, keys; };
    std::map<std::string, Pack> packs;                            // by kind; one of each is open
    std::string err, game;
    std::map<std::string, std::string> known;                     // what is in a piece → where it lies
    Json index = Json::object(), list = Json::object();
    const auto close = [&](Pack& p) {
        if (!p.z) return;
        p.z->finish();
        p.f.close();
        if (err.empty()) err = !p.z->error.empty() ? p.z->error : p.f ? "" : "Writing failed: is the disk full?";
        Json e = Json::object();
        const uint64_t size = fs::file_size(fresh_ / fs::u8path(p.name), ec);
        e.set("size", (double)size); e.set("id", hex(sign::sha256(p.keys)));
        list.set(p.name, e);
        total += size;
        p.z.reset();
        p.keys.clear();
    };
    const auto open = [&](Pack& p, const std::string& name) -> std::string {
        p.name = name;
        p.f.open(fresh_ / fs::u8path(name), std::ios::binary | std::ios::trunc);
        if (!p.f) return "Cannot write " + u8(fresh_ / fs::u8path(name));
        p.z = std::make_unique<ZipWriter>(p.f);
        return "";
    };
    err = files(project, path, o, o.texture, [&](Files& l) -> std::string {
        if (l.size() == 1 && l[0].first == "game.vxp") { game = l[0].second; return ""; }
        struct Piece { const char* kind; std::string s, key; ZipWriter::Packed packed; };
        std::vector<std::vector<Piece>> of(l.size());
        parallelFor(l.size(), [&](size_t i) {
            const std::string& d = l[i].second;
            const std::vector<size_t> at = cuts(l[i].first, d);
            for (size_t k = 0; k + 1 < at.size(); k++) of[i].push_back({"", d.substr(at[k], at[k + 1] - at[k]), "", {}});
            for (Piece& p : of[i]) { p.kind = packKind(l[i].first, p.s); p.key = hex(sign::sha256(p.s)).substr(0, 32); }
        });
        std::vector<Piece*> fresh;
        std::set<std::string> seen;
        for (auto& pieces : of) for (Piece& p : pieces) if (!known.count(p.key) && seen.insert(p.key).second) fresh.push_back(&p);
        parallelFor(fresh.size(), [&](size_t i) { fresh[i]->packed = ZipWriter::packed(fresh[i]->s, shrinks(fresh[i]->s)); });
        for (Piece* p : fresh) {
            Pack& to = packs[p->kind];
            if (!to.z || to.z->size() + p->packed.bytes.size() > MOST) {
                close(to);
                if (!err.empty()) return err;
                char n[16];
                snprintf(n, sizeof n, "_%03d", ++to.part);
                if (std::string e = open(to, std::string(p->kind) + n + PACK); !e.empty()) return e;
            }
            known[p->key] = to.name + "/" + p->key;
            to.keys += p->key;
            to.z->add(p->key, p->packed);
            if (!to.z->error.empty()) return to.z->error;
            if (!to.f) return "Writing failed: is the disk full?";
        }
        for (size_t i = 0; i < l.size(); i++) { Json pieces = Json::array(); for (const Piece& p : of[i]) pieces.push(known[p.key]); index.set(l[i].first, pieces); }
        return "";
    });
    const std::string before = err;
    for (auto& [k, p] : packs) close(p);
    if (!before.empty()) err = before;
    if (err.empty()) {
        Pack g;
        const std::string all = index.dump();
        if ((err = open(g, std::string("game") + PACK)).empty()) { g.z->add("game.vxp", game, true); g.z->add("files.json", all, true); g.keys = game + all; close(g); }
    }
    if (err.empty()) {
        Json m = Json::object();
        m.set("format", "vexa-game"); m.set("layout", 1); m.set("title", o.title); m.set("version", o.version); m.set("packs", list);
        std::ofstream f(fresh_ / "manifest.json", std::ios::binary | std::ios::trunc);
        f << m.dump(1) << "\n";
        f.close();
        std::ofstream e(out, std::ios::binary | std::ios::trunc);
        e.write(program.data(), (std::streamsize)program.size());
        ZipWriter x(e);
        x.add("player.json", std::string("{\"content\": \"") + CONTENT + "\"}", true);
        x.finish();
        e.close();
        err = !x.error.empty() ? x.error : e && f ? "" : "Writing failed: is the disk full?";
        total += fs::file_size(out, ec);
    }
    if (err.empty()) {
        // the old files go only now, and only those that this made
        const Json had = manifestOf(folder);
        fs::create_directories(folder, ec);
        for (const auto& [n, e] : list.fields()) {
            const fs::path to = folder / fs::u8path(n), from = fresh_ / fs::u8path(n);
            if (had["packs"][n]["id"].str() == e["id"].str() && (double)fs::file_size(to, ec) == e["size"].num()) continue;       // the same as before
            fs::rename(from, to, ec);
            if (ec) { err = "Cannot replace " + u8(to) + ": is the game still running?"; break; }
        }
        if (err.empty()) {
            fs::rename(fresh_ / "manifest.json", folder / "manifest.json", ec);
            if (ec) err = "Cannot replace " + u8(folder / "manifest.json") + ": is the game still running?";
        }
        if (err.empty()) {
            std::vector<fs::path> old;
            for (const auto& q : fs::directory_iterator(folder, ec)) if (u8(q.path().extension()) == PACK && !list.has(u8(q.path().filename()))) old.push_back(q.path());
            // before this layout the packs lay in "data"
            if (const fs::path was = out.parent_path() / "data"; fs::exists(was, ec)) for (const auto& q : fs::directory_iterator(was, ec)) if (q.path().extension() == ".vxd") old.push_back(q.path());
            for (const fs::path& q : old) fs::remove(q, ec);
            if (fs::is_empty(out.parent_path() / "data", ec) && !ec) fs::remove(out.parent_path() / "data", ec);
        }
    }
    fs::remove_all(fresh_, ec);
    return err;
}

/** Libraries and papers that go with a game. */
std::string besides(Target t, const Options& o, const fs::path& self, const fs::path& game, const fs::path& to, bool folder) {
    std::error_code ec;
    const auto copy = [&](const fs::path& a, const fs::path& b) {
        if (ec) return;
        std::error_code none;
        if (fs::exists(b, none)) {
            if (fs::file_size(a, none) == fs::file_size(b, none) && fs::last_write_time(b, none) >= fs::last_write_time(a, none)) return;
            fs::remove(b, ec);
        }
        if (!ec) fs::copy_file(a, b, ec);
    };
    if (const fs::path papers = self / "LICENCES.txt"; folder && fs::exists(papers, ec)) { fs::create_directories(to / ENGINE, ec); copy(papers, to / ENGINE / "LICENCES.txt"); }
    // and what plugins say of theirs
    if (std::error_code no; folder && fs::is_directory(game / "plugins", no)) for (const auto& d : fs::directory_iterator(game / "plugins", no)) for (const auto& q : fs::directory_iterator(d.path(), no)) {
        const std::string n = u8(q.path().stem()), e = assets::ext(u8(q.path().filename()));
        if ((e != "txt" && e != "md") || (n.rfind("LICEN", 0) != 0 && n.rfind("CREDITS", 0) != 0)) continue;
        fs::create_directories(to / ENGINE, ec);
        copy(q.path(), to / ENGINE / fs::u8path(n + " " + u8(d.path().filename()) + ".txt"));
    }
    if (folder) for (const auto& q : fs::directory_iterator(game, ec)) {
        // who made what: such files of a project belong to the game
        std::string n = u8(q.path().stem());
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return (char)std::toupper(c); });
        const std::string e = u8(q.path().extension());
        if ((e == ".txt" || e == ".md") && (n.rfind("CREDITS", 0) == 0 || n.rfind("LICENSE", 0) == 0 || n.rfind("LICENCE", 0) == 0 || n.rfind("README", 0) == 0)) copy(q.path(), to / q.path().filename());
        if (ec) break;
    }
    if (ec) return "The game is ready, but its licences could not be put beside it: " + ec.message();
    const fs::path from = self / "upscalers", old = to / "upscalers", there = to / ENGINE / "Upscalers";
    if (t != Target::Windows || !o.upscalers || !fs::exists(from, ec)) return "";
    ec.clear();
    fs::create_directories(there, ec);
    for (const auto& f : fs::directory_iterator(from, ec)) { if (ec) break; copy(f.path(), there / f.path().filename()); }
    if (ec) return "The game is ready, but the upscalers could not be put beside it: " + ec.message();
    if (fs::exists(old, ec) && !fs::equivalent(old, from, ec)) { for (const auto& f : fs::directory_iterator(from, ec)) fs::remove(old / f.path().filename(), ec); if (fs::is_empty(old, ec) && !ec) fs::remove(old, ec); }
    return "";
}

/** Files that are equal go into a game once; SAME_FILES says which name stands for which. */
struct Once {
    std::map<std::string, std::string> had;             // what is in a file → its name
    Json same = Json::object();
    void operator()(Files& l) {
        Files rest;
        for (auto& f : l) {
            if (f.second.size() >= 4096) if (const auto [it, fresh] = had.emplace(sign::sha256(f.second), f.first); !fresh) { same.set(f.first, it->second); continue; }
            rest.push_back(std::move(f));
        }
        l.swap(rest);
    }
    std::string finish(ZipWriter& z, const std::string& before) { if (same.size()) z.add(before + SAME_FILES, same.dump(), true); return z.error; }
};

std::string withGame(const std::string& program, const Options& o, const Json& project, const fs::path& path, const fs::path& out) {
    std::ofstream f(out, std::ios::binary | std::ios::trunc);
    if (!f) return "Cannot write " + u8(out);
    f.write(program.data(), (std::streamsize)program.size());
    ZipWriter z(f);
    Once once;
    if (std::string e = files(project, path, o, o.texture, [&](Files& l) { once(l); return zipped(z, "", l); }); !e.empty()) return e;
    if (std::string e = once.finish(z, ""); !e.empty()) return e;
    z.finish();
    f.close();
    return !z.error.empty() ? z.error : f ? "" : "Writing failed: is the disk full?";
}

/** The key of the user, made when there is none yet. */
std::string userKey(const std::string& keyFile, sign::Key& key) {
    if (std::string s; slurp(fs::u8path(keyFile), s)) return sign::fromText(s, key) ? "" : "The key in " + keyFile + " is damaged. Put a copy of it back: with a new key nobody can update your games.";
    key = sign::makeRsa("VX Engine user");                  // no name of a person: everybody who has the game can read it
    std::ofstream k(fs::u8path(keyFile), std::ios::binary);
    k << sign::toText(key);
    k.close();
    if (!k) return "Cannot write the key " + keyFile;
    std::error_code ec;
    fs::permissions(fs::u8path(keyFile), fs::perms::owner_read | fs::perms::owner_write, ec);
    return "";
}

/** For Google Play. It signs the apps that people get with a key of its own and wants an RSA key for what is sent to it. */
std::string androidBundle(const Options& o, const Json& project, const fs::path& path, const std::string& apk, const std::string& keyFile, const fs::path& out) {
    ZipReader in;
    if (!in.open(apk)) return "The player for Android is missing";
    const std::string PROTO = "assets/players/bundle/";
    std::string err, d;
    if (!in.read(PROTO + "AndroidManifest.xml", d)) return "The player for Android in this installation is too old for app bundles";
    const std::string manifest = bundle::manifest(d, {o.package, o.title, o.version, o.code, o.turn, o.internet}, err);
    if (!err.empty()) return err;
    sign::Key key;
    if (err = userKey(keyFile, key); !err.empty()) return err;
    if (!key.rsa()) if (err = userKey(u8(fs::u8path(keyFile).replace_filename("upload_key.json")), key); !err.empty()) return err;        // a key of an older version: another one for sending
    // how much the game has beside the program decides where it goes
    uint64_t all = 0;
    if (const std::string e = files(project, path, o, o.texture ? o.texture : 2048, [&](Files& l) { for (const auto& f : l) all += f.second.size(); return std::string(); }); !e.empty()) return e;
    const bool apart = all > 120ull << 20;
    if (all > 1000ull << 20) return "Google Play takes at most 1 GB of files with an app. This game has " + std::to_string(all >> 20) + " MB: choose smaller textures";
    std::ofstream f(out, std::ios::binary | std::ios::trunc);
    if (!f) return "Cannot write " + u8(out);
    bundle::Writer z(f);
    z.add("BundleConfig.pb", bundle::config(), false);
    z.add("base/manifest/AndroidManifest.xml", manifest, true);
    for (const ZipReader::Entry& e : in.entries()) {
        const std::string& n = e.name;
        const auto under = [&](const std::string& s) { return n.rfind(s, 0) == 0; };
        std::string to;
        if (n.empty() || n.back() == '/') continue;
        if (under(PROTO)) { to = n.substr(PROTO.size()); if (to == "AndroidManifest.xml") continue; to = "base/" + to; }
        else if (under("lib/")) to = "base/" + n;
        else if (assets::ext(n) == "dex") to = "base/dex/" + n;
        else if (n == "assets/LICENCES.txt") to = "base/" + n;
        else continue;
        if (!in.read(e, d)) return "The player for Android is damaged: " + n;
        if (n.find("game_icon") != std::string::npos) { const std::vector<uint8_t> px = square(iconOf(o, project, path), 432, 1 / 6.0f); d = pngBytes(432, 432, px.data()); }
        z.add(to, d, assets::ext(n) != "png");
        if (!z.error().empty()) return z.error();
    }
    const std::string PACK_NAME = "game_files", to = (apart ? PACK_NAME : "base") + "/assets/game/";
    if (apart) z.add(PACK_NAME + "/manifest/AndroidManifest.xml", bundle::packManifest(o.package, PACK_NAME), true);
    Once once;
    if (std::string e = files(project, path, o, o.texture ? o.texture : 2048, [&](Files& l) {
            once(l);
            std::vector<ZipWriter::Packed> p(l.size());
            std::vector<std::string> sums(l.size());
            parallelFor(l.size(), [&](size_t i) { p[i] = ZipWriter::packed(l[i].second, packs(l[i].first)); sums[i] = sign::sha256(l[i].second); });
            for (size_t i = 0; i < l.size() && z.error().empty(); i++) z.add(to + l[i].first, p[i], sums[i]);
            return z.error();
        }); !e.empty()) return e;
    if (once.same.size()) z.add(to + SAME_FILES, once.same.dump(), true);
    if (const std::string e = z.finish(key); !e.empty()) return e;
    f.close();
    return f ? "" : "Writing failed: is the disk full?";
}

std::string androidApp(const Options& o, const Json& project, const fs::path& path, const std::string& apk, const std::string& keyFile, const fs::path& out) {
    ZipReader in;
    if (!in.open(apk)) return "The player for Android is missing";
    std::string err, d;
    if (!in.read("AndroidManifest.xml", d)) return "The player for Android is damaged";
    const std::string manifest = androidManifest(d, o, err);
    if (!err.empty()) return err;
    sign::Key key;
    if (err = userKey(keyFile, key); !err.empty()) return err;
    std::ofstream f(out, std::ios::binary | std::ios::trunc);
    if (!f) return "Cannot write " + u8(out);
    ZipWriter z(f);
    for (const ZipReader::Entry& e : in.entries()) {
        const std::string& n = e.name;
        auto under = [&](const char* s) { return n.rfind(s, 0) == 0; };
        if (under("META-INF/") || under("assets/examples") || under("assets/players/") || under("assets/game/")) continue;
        if (n == "AndroidManifest.xml") z.add(n, manifest, true);
        else if (under("res/") && n.find("game_icon") != std::string::npos && assets::ext(n) == "png") { const std::vector<uint8_t> px = square(iconOf(o, project, path), 432, 1 / 6.0f); z.add(n, pngBytes(432, 432, px.data()), true); }
        else {
            if (!in.raw(e, d)) return "The player for Android is damaged: " + n;
            z.copy(e, d, assets::ext(n) == "so" ? 16384 : 4);
        }
        if (!z.error.empty()) return z.error;
    }
    Once once;
    if (std::string e = files(project, path, o, o.texture ? o.texture : 2048, [&](Files& l) { once(l); return zipped(z, "assets/game/", l); }); !e.empty()) return e;
    if (std::string e = once.finish(z, "assets/game/"); !e.empty()) return e;
    f.flush();
    if (!f) return "Writing failed: is the disk full?";
    std::string block;
    if (!sign::apkBlock(key, u8(out), z.size(), z.directory(), z.end(z.size()), block)) return "The app could not be read back";
    const std::string end = z.end(z.size() + block.size()), dir = z.directory();
    f.write(block.data(), (std::streamsize)block.size());
    f.write(dir.data(), (std::streamsize)dir.size());
    f.write(end.data(), (std::streamsize)end.size());
    f.close();
    return f ? "" : "Writing failed: is the disk full?";
}

}  // namespace

const char* nameOf(Target t) { return t == Target::Windows ? "Windows" : t == Target::Linux ? "Linux" : "Android"; }

std::string packageFor(const std::string& title) {
    std::string s;
    for (char c : title) if (std::isalnum((unsigned char)c) && (unsigned char)c < 128) s += (char)std::tolower((unsigned char)c);
    if (s.empty() || std::isdigit((unsigned char)s[0])) s = "game" + s;
    return "my.games." + s;
}

std::string checkPackage(const std::string& p) {
    int parts = 1;
    bool first = true;
    if (p.size() > 100) return "too long";
    for (char c : p) {
        if (c == '.') { if (first) return "a dot too many"; parts++; first = true; continue; }
        if (first && !(c >= 'a' && c <= 'z')) return "every part begins with a small letter";
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return "only a-z, 0-9 and _ between the dots";
        first = false;
    }
    if (first || parts < 2) return "it looks like my.games.name";
    if (p == "dev.vexa.engine") return "this is the name of VX Engine itself";
    return "";
}

Options Options::of(const Json& project) {
    Options o;
    const Json& e = project["export"];
    o.title = e["title"].str().empty() ? project["name"].str("Game") : e["title"].str();
    if (o.title.empty()) o.title = "Game";
    o.package = e["package"].str().empty() ? packageFor(o.title) : e["package"].str();
    o.version = e["version"].str().empty() ? "1.0" : e["version"].str();
    o.icon = e["icon"].str();
    o.picture = e["picture"].str();
    o.code = std::clamp((int)e["code"].num(1), 1, 2000000000);
    o.turn = std::clamp((int)e["turn"].num(0), 0, 2);
    o.packages = std::clamp((int)e["packages"].num(0), 0, 2);
    o.fullscreen = e["fullscreen"].boolean();
    o.upscalers = e["upscalers"].boolean();
    o.development = e["development"].boolean();
    o.parts = std::clamp((int)e["parts"].num(0), 0, 2);
    o.texture = std::clamp((int)e["texture"].num(0), 0, 16384);
    if (o.texture && o.texture < 64) o.texture = 64;
    o.intro = e["intro"].boolean(true);
    o.raise = e["raise"].boolean(true);
    o.internet = project["settings"]["internet"].size() > 0;
    return o;
}
void Options::next() { version = project::nextVersion(version); if (code < 2000000000) code++; }
Json Options::json() const {
    Json e = Json::object();
    if (!raise) e.set("raise", false);
    if (development) e.set("development", true);
    if (packages) e.set("packages", packages);
    e.set("title", title); e.set("package", package); e.set("version", version); e.set("icon", icon); if (!picture.empty()) e.set("picture", picture); e.set("code", code); e.set("turn", turn); e.set("fullscreen", fullscreen); e.set("upscalers", upscalers); if (parts) e.set("parts", parts); if (texture) e.set("texture", texture); e.set("intro", intro);
    return e;
}

std::string selfPath() {
#ifdef _WIN32
    wchar_t s[4096];
    const DWORD n = GetModuleFileNameW(nullptr, s, 4096);
    return u8(fs::path(std::wstring(s, n)));
#else
    std::error_code ec;
    return u8(fs::read_symlink("/proc/self/exe", ec));
#endif
}

Players players(const std::string& folder) {
    Players p;
    p.self = selfPath();
    std::error_code ec;
    for (const char* n : {"players/vxengine.apk", "VXEngine-android-arm64.apk"}) if (const fs::path f = fs::u8path(folder) / n; fs::exists(f, ec)) { p.apk = u8(f); break; }
    return p;
}

static const char* inside(Target t) { return t == Target::Windows ? "assets/players/windows-x64.exe" : "assets/players/linux-x64"; }
static bool own(Target t) {
#if defined(_WIN32)
    return t == Target::Windows;
#elif defined(__linux__) && !defined(__ANDROID__) && defined(__x86_64__)
    return t == Target::Linux;
#else
    (void)t;
    return false;
#endif
}

bool possible(Target t, const Players& p) {
    if (own(t)) return true;
    ZipReader z;
    return !p.apk.empty() && z.open(p.apk) && z.find(t == Target::Android ? "AndroidManifest.xml" : inside(t));
}

std::string fileName(Target t, const Options& o) {
    std::string s;
    for (char c : o.title) if ((unsigned char)c >= 32 && !strchr("<>:\"/\\|?*", c)) s += c;
    while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
    if (s.empty() || s[0] == '.') s = "Game" + s;
    if (o.development) s += " Development";
    return s + (t == Target::Windows ? ".exe" : t == Target::Linux ? "-linux-x64" : o.packages == 1 ? ".aab" : ".apk");
}

std::string run(Target t, const Options& o, const Json& project, const std::string& projectPath, const Players& p, const std::string& keyFile, const std::string& outPath, std::pair<std::string, uint64_t>* made, std::string* said) {
    const fs::path path = fs::u8path(projectPath);
    if (std::error_code no; !projectPath.empty() && path.is_relative()) if (const fs::path full = fs::absolute(path, no); !no) return run(t, o, project, u8(full), p, keyFile, outPath, made, said);         // what lies beside it is found by its folder
    fs::path out = fs::u8path(outPath);
    bool folder = o.parts == 2;
    if (o.parts == 0 && t != Target::Android) {
        std::error_code no;
        uint64_t all = 0;
        for (auto it = fs::recursive_directory_iterator(path.parent_path(), fs::directory_options::skip_permission_denied, no); !no && it != fs::recursive_directory_iterator(); it.increment(no)) {
            if (it->is_directory(no)) { if (const std::string leaf = u8(it->path().filename()); it.depth() > 6 || leaf[0] == '.' || (it.depth() == 0 && leaf == "build") || project::isCountry(it->path())) it.disable_recursion_pending(); }
            else if (project::assetKind(u8(it->path().filename())) != "") all += it->file_size(no);
        }
        folder = all > 100ull << 20;
    }
    if (t == Target::Android) folder = false;
    if (folder) out = out.parent_path() / (out.extension() == ".exe" ? out.stem() : fs::path(u8(out.filename()) + "-game")) / out.filename();
    const fs::path part = fs::path(out).concat(".part");
    uint64_t total = 0;
    const Json checked = project::check(project);
    for (auto& [file, e] : checked.fields()) if (!e.str().empty()) return file + ": " + e.str();
    if (t == Target::Android) if (const std::string e = checkPackage(o.package); !e.empty()) return "Package name: " + e;
    std::error_code ec;
    if (!out.parent_path().empty()) fs::create_directories(out.parent_path(), ec);
    std::string err;
    if (t == Target::Android) {
        err = o.packages == 1 ? androidBundle(o, project, path, p.apk, keyFile, part) : androidApp(o, project, path, p.apk, keyFile, part);
        if (err.empty() && o.packages == 2) {
            const fs::path second = fs::path(out).replace_extension(".aab"), new_ = fs::path(second).concat(".part");
            if (err = androidBundle(o, project, path, p.apk, keyFile, new_); err.empty()) { fs::rename(new_, second, ec); if (ec) err = "Cannot replace " + u8(second); }
            if (!err.empty()) fs::remove(new_, ec);
        }
    }
    else {
        std::string exe;
        if (own(t)) { if (!slurp(fs::u8path(p.self), exe)) return "Cannot read " + p.self; }
        else { ZipReader z; if (p.apk.empty() || !z.open(p.apk) || !z.read(inside(t), exe)) return std::string("The player for ") + nameOf(t) + " is not in this installation"; }
        if (t == Target::Windows) exe = windowsProgram(std::move(exe), iconOf(o, project, path), o, err);
        if (err.empty()) err = folder ? withFolder(exe, o, project, path, part, total) : withGame(exe, o, project, path, part);
        if (err.empty() && t == Target::Linux) fs::permissions(part, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec | fs::perms::others_read | fs::perms::others_exec, ec);
    }
    if (err.empty()) { fs::rename(part, out, ec); if (ec) err = "Cannot replace " + u8(out) + ": is the game still running?"; }
    if (!err.empty()) fs::remove(part, ec);
    if (made) *made = {u8(out), total ? total : err.empty() ? (uint64_t)fs::file_size(out, ec) : 0};
    std::string signedBy, note;
    if (err.empty() && t == Target::Windows && !o.certificate.empty()) {
        if (const std::string e = signing::sign(u8(out), o.certificate, signedBy, note); !e.empty()) err = "The game was exported to " + u8(out) + ", but it is not signed: " + e;
        else if (made && !total) made->second = (uint64_t)fs::file_size(out, ec);
    }
    if (said) *said = note;
    if (err.empty()) {
        // what this file is, for whoever gets it or has to find out later
        Json b = Json::object(), by = Json::object();
        b.set("game", o.title); b.set("version", o.version); b.set("kind", std::string(o.development ? "development" : "release")); b.set("system", std::string(nameOf(t))); b.set("engine", std::string("Vexa ") + VXE_VERSION);
        if (t == Target::Android) { b.set("package", o.package); b.set("build", o.code); }
        char when[32];
        const std::time_t now = std::time(nullptr);
        std::tm utc{};
#ifdef _WIN32
        gmtime_s(&utc, &now);
#else
        gmtime_r(&now, &utc);
#endif
        std::strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%SZ", &utc);
        b.set("made", std::string(when));
        const auto hex = [](const std::string& d) { std::string h; char c[3]; for (unsigned char x : d) { snprintf(c, sizeof c, "%02x", x); h += c; } return h; };
        if (std::string all; slurp(out, all)) { b.set("file", u8(out.filename())); b.set("bytes", (double)all.size()); b.set("sha256", hex(sign::sha256(all))); }
        if (!signedBy.empty()) { by.set("by", signedBy); by.set("certificate", o.certificate); if (!note.empty()) by.set("note", note); }
        if (std::string k; t == Target::Android && slurp(fs::u8path(keyFile), k)) if (sign::Key key; sign::fromText(k, key)) { by.set("by", std::string("your own key")); by.set("certificate_sha256", hex(sign::sha256(key.certificate))); }
        b.set("signature", by.size() ? by : Json());
        std::ofstream f(fs::path(out).replace_filename(u8(out.stem()) + ".build.json"), std::ios::binary);
        f << b.dump(2) << "\n";
    }
    if (err.empty() && t != Target::Android) err = besides(t, o, fs::u8path(p.self).parent_path(), path.parent_path().empty() ? fs::path(".") : path.parent_path(), out.parent_path(), folder);
    return err;
}

std::map<std::string, std::string> sameFiles(const std::string& json) {
    std::map<std::string, std::string> m;
    if (!json.empty()) try { const Json j = Json::parse(json); for (auto& [n, v] : j.fields()) m[n] = v.str(); } catch (std::exception&) {}
    return m;
}

std::unique_ptr<Carried> carried() {
    auto z = std::make_shared<ZipReader>();
    std::string s;
    if (!z->open(selfPath())) return nullptr;
    // what stream_world() reads is not packed: its folder lies beside the program
    const auto beside = [next = project::folderReader(selfPath())](const std::string& n, std::vector<uint8_t>& out) { return n.find('/') != std::string::npos && assets::safeName(n) && next(n, out); };
    auto c = std::make_unique<Carried>();
    if (std::string player; z->read("player.json", player)) {
        // the game lies in packs beside the program
        struct Parts { std::map<std::string, std::vector<std::pair<int, std::string>>> of; std::vector<std::unique_ptr<ZipReader>> z; std::vector<std::unique_ptr<std::mutex>> one; };
        auto p = std::make_shared<Parts>();
        const fs::path folder = fs::u8path(selfPath()).parent_path() / CONTENT;
        const Json m = manifestOf(folder);
        const auto lacks = [&](const std::string& n) { if (c->missing.empty()) c->missing = std::string(CONTENT) + "/" + n; };
        if (!m.has("packs")) { lacks("manifest.json"); return c; }
        std::map<std::string, int> at;
        ZipReader* game = nullptr;
        for (auto& [n, e] : m["packs"].fields()) {
            if (!assets::safeName(n) || n.find('/') != std::string::npos) return nullptr;
            at[n] = (int)p->z.size();
            p->z.push_back(std::make_unique<ZipReader>());
            p->one.push_back(std::make_unique<std::mutex>());
            std::error_code ec;
            // a pack that is cut short (a broken download, a full disk) is said here and not in the middle of the game
            if ((double)fs::file_size(folder / fs::u8path(n), ec) != e["size"].num() || ec || !p->z.back()->open(u8(folder / fs::u8path(n)))) lacks(n);
            if (n == std::string("game") + PACK) game = p->z.back().get();
        }
        if (!game) lacks(std::string("game") + PACK);
        if (!c->missing.empty()) return c;
        std::string list;
        try {
            if (!game->read("game.vxp", s) || !game->read("files.json", list)) { lacks(std::string("game") + PACK); return c; }
            c->project = Json::parse(s);
            const Json all = Json::parse(list);
            for (auto& [n, l] : all.fields()) for (const Json& w : l.items()) {
                const std::string& q = w.str();
                const size_t cut = q.find('/');
                const auto pack = cut == std::string::npos ? at.end() : at.find(q.substr(0, cut));
                if (pack == at.end()) { lacks(q.substr(0, cut)); return c; }
                p->of[n].push_back({pack->second, q.substr(cut + 1)});
            }
        } catch (std::exception&) { lacks(std::string("game") + PACK); return c; }
        c->read = [p, beside](const std::string& n, std::vector<uint8_t>& out) {
            const auto it = p->of.find(n);
            if (it == p->of.end()) return beside(n, out);
            out.clear();
            std::string d;
            for (auto& [i, e] : it->second) {
                { const std::lock_guard<std::mutex> l(*p->one[(size_t)i]); if (!p->z[(size_t)i]->read(e, d)) return false; }
                out.insert(out.end(), d.begin(), d.end());
            }
            return true;
        };
        return c;
    }
    if (!z->read("game.vxp", s)) return nullptr;
    try { c->project = Json::parse(s); } catch (std::exception&) { return nullptr; }
    c->read = [z, beside, same = sameFiles([&] { std::string d; return z->read(SAME_FILES, d) ? d : std::string(); }()), one = std::make_shared<std::mutex>()](const std::string& n, std::vector<uint8_t>& out) { const std::lock_guard<std::mutex> l(*one); std::string d; const auto it = same.find(n); if (!z->read(it == same.end() ? n : it->second, d)) return beside(n, out); out.assign(d.begin(), d.end()); return true; };
    return c;
}

}  // namespace vxe::exporter
