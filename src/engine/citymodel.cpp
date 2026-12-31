// Houses of a real country from the files that its survey gives away: CityGML 2.0 with solids of the level LoD1, packed in ZIP files, become the small files that stream_world() reads.
#include "citymodel.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>

#include "../core/zip.h"

namespace vxe {
namespace fs = std::filesystem;
namespace {

struct Point { double e, n; };

/** The numbers of a list between two places of a text. */
void numbers(const char* p, const char* end, std::vector<double>& out) {
    out.clear();
    while (p < end) {
        while (p < end && (*p <= ' ' || *p == '+')) p++;
        if (p >= end) break;
        char t[40];
        size_t n = 0;
        while (p < end && *p > ' ') { if (n < sizeof t - 1) t[n++] = *p; p++; }
        t[n] = 0;
        const double v = std::strtod(t, nullptr);                // the engine runs in the locale "C"
        if (!std::isfinite(v)) { out.clear(); return; }
        out.push_back(v);
    }
}

std::string_view between(std::string_view s, std::string_view tag, size_t& at) {
    const size_t a = s.find(tag, at);
    if (a == std::string_view::npos) { at = s.size(); return {}; }
    const size_t b = s.find('>', a), c = b == std::string_view::npos ? b : s.find('<', b);
    if (c == std::string_view::npos) { at = s.size(); return {}; }
    at = c;
    return s.substr(b + 1, c - b - 1);
}

}  // namespace

size_t readBuildings(std::string_view gml, const CityGrid& g, CityTiles& out) {
    size_t made = 0;
    std::vector<double> l, floor;
    for (size_t at = 0;;) {
        const size_t from = gml.find("<bldg:Building ", at);
        if (from == std::string_view::npos) break;
        const size_t to = gml.find("</bldg:Building>", from);
        if (to == std::string_view::npos) break;
        const std::string_view b = gml.substr(from, to - from);
        at = to;
        double low = 1e9, top = -1e9, ground = 1e9;
        floor.clear();
        for (size_t k = 0; k < b.size();) {
            const std::string_view t = between(b, "<gml:posList", k);
            if (t.empty()) continue;
            numbers(t.data(), t.data() + t.size(), l);
            if (l.size() < 12 || l.size() % 3) continue;
            double a = 1e9, c = -1e9;
            for (size_t i = 2; i < l.size(); i += 3) { a = std::min(a, l[i]); c = std::max(c, l[i]); }
            low = std::min(low, a); top = std::max(top, c);
            if (c - a < 0.05 && a < ground) { ground = a; floor = l; }                                   // the lowest level face is the outline on the ground
        }
        if (floor.size() < 12) continue;
        size_t k = 0;
        std::vector<double> h;
        const std::string_view said = between(b, "<bldg:measuredHeight", k);
        numbers(said.data(), said.data() + said.size(), h);
        const double high = !h.empty() && h[0] > 1.5 ? h[0] : std::max(2.5, top - low);
        std::vector<Point> p;
        for (size_t i = 0; i + 3 < floor.size(); i += 3) p.push_back({floor[i], floor[i + 1]});             // the last one is the first again
        double area = 0, e = 1e12, n = -1e12;                          // the tile of the corner in the west and north: a house may reach over its edge there, not back
        for (size_t i = 0; i < p.size(); i++) { const Point &q = p[i], &r = p[(i + 1) % p.size()]; area += (q.e - p[0].e) * (r.n - p[0].n) - (r.e - p[0].e) * (q.n - p[0].n); e = std::min(e, q.e); n = std::max(n, q.n); }
        area = std::fabs(area) / 2;
        if (area < 14 || p.size() > 250) continue;                                                       // sheds
        const double tx = std::floor((e - g.west) / g.tile), tz = std::floor((g.north - n) / g.tile);
        if (!(tx >= 0 && tz >= 0 && tx < 1 << 20 && tz < 1 << 20)) continue;
        std::string& o = out[{(int)tx, (int)tz}];
        const auto u16 = [&](double v) { const unsigned q = (unsigned)std::clamp(std::lround(v), 0l, 65535l); o.push_back((char)(q & 255)); o.push_back((char)(q >> 8)); };
        o.push_back((char)p.size());
        o.push_back((char)(p.size() == 4 && high < 13 && area < 420 ? 1 : 0));
        u16(std::min(4000.0, high * 10));
        for (const Point& q : p) { u16((q.e - g.west - tx * g.tile) * 10); u16((g.north - tz * g.tile - q.n) * 10); }
        made++;
    }
    return made;
}

std::string storeBuildings(const std::string& zip, const std::string& folder, const CityGrid& g, size_t& made) {
    made = 0;
    ZipReader z;
    if (!z.open(zip)) return "This is no ZIP file";
    CityTiles t;
    uint64_t all = 0;
    for (const ZipReader::Entry& e : z.entries()) {
        if (e.name.size() < 5 || (e.name.compare(e.name.size() - 4, 4, ".gml") != 0 && e.name.compare(e.name.size() - 4, 4, ".xml") != 0) || e.size > 512u << 20) continue;
        if ((all += e.size) > 16ull << 30) return "The file is too large";
        std::string s;
        if (!z.read(e, s)) return "The file is damaged";
        made += readBuildings(s, g, t);
    }
    // two districts share the tiles on their border
    static std::mutex one;
    const std::lock_guard l(one);
    std::error_code ec;
    fs::create_directories(fs::u8path(folder), ec);
    for (const auto& [at, bytes] : t) {
        const fs::path f = fs::u8path(folder + "/" + std::to_string(at.first) + "_" + std::to_string(at.second) + ".vxb"), part = fs::u8path(folder + "/new.part");
        std::string old;
        if (std::ifstream in(f, std::ios::binary); in) old.assign(std::istreambuf_iterator<char>(in), {});
        const auto count = [](const std::string& s) {
            uint32_t n = 0;
            for (size_t i = 0; i + 4 <= s.size();) { const size_t c = (uint8_t)s[i]; i += 4 + c * 4; if (i > s.size()) break; n++; }
            return n;
        };
        const bool has = old.size() >= 8 && old.compare(0, 4, "VXB1") == 0;
        const std::string body = (has ? old.substr(8) : std::string()) + bytes;
        const uint32_t n = count(body);
        std::ofstream o(part, std::ios::binary);
        o.write("VXB1", 4);
        const char c[4] = {(char)(n & 255), (char)(n >> 8 & 255), (char)(n >> 16 & 255), (char)(n >> 24)};
        o.write(c, 4);
        o.write(body.data(), (std::streamsize)body.size());
        o.close();
        if (!o) { fs::remove(part, ec); return "There is no room for the file"; }
        fs::rename(part, f, ec);
        if (ec) return "The file cannot be written";
    }
    return "";
}

}  // namespace vxe
