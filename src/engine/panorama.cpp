#include "panorama.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <thread>

#include "assets.h"

namespace vxe {

namespace {

constexpr float PI = 3.14159265f;

uint16_t half(float f) {
    uint32_t x;
    std::memcpy(&x, &f, 4);
    const uint32_t s = x >> 16 & 0x8000, e = x >> 23 & 0xff, m = x & 0x7fffff;
    if (e >= 143) return (uint16_t)(s | 0x7bff);                    // too large, or no number at all: the largest there is
    if (e <= 112) { if (e < 103) return (uint16_t)s; return (uint16_t)(s | ((m | 0x800000) >> (126 - e))); }
    return (uint16_t)(s | (((e - 112) << 10 | m >> 13) + (m >> 12 & 1)));
}

void eachRow(int rows, const std::function<void(int)>& f) {
    std::atomic<int> next{0};
    const auto work = [&] { for (int y; (y = next.fetch_add(16)) < rows;) for (int k = y; k < std::min(rows, y + 16); k++) f(k); };
    std::vector<std::thread> t;
    for (unsigned i = 1; i < std::clamp(std::thread::hardware_concurrency(), 1u, 16u); i++) t.emplace_back(work);
    work();
    for (std::thread& x : t) x.join();
}

/** The file format of Radiance: a few lines of text, then rows of colours with a common exponent, packed by runs. */
bool readHdr(const std::vector<uint8_t>& b, int& w, int& h, std::vector<float>& out, std::string& err) {
    size_t at = 0;
    const auto line = [&](std::string& l) { l.clear(); while (at < b.size() && b[at] != '\n') { if (l.size() > 4096) return false; l += (char)b[at++]; } if (at >= b.size()) return false; at++; return true; };
    std::string l;
    if (!line(l) || l.compare(0, 2, "#?") != 0) { err = "no .hdr file"; return false; }
    while (line(l) && !l.empty()) if (l.compare(0, 7, "FORMAT=") == 0 && l.find("32-bit_rle_rgbe") == std::string::npos) { err = "colours in another form than RGBE"; return false; }
    if (!line(l) || std::sscanf(l.c_str(), "-Y %d +X %d", &h, &w) != 2) { err = "the picture lies on its side"; return false; }
    if (w < 8 || h < 4 || w > 32768 || h > 16384) { err = "no size for a picture"; return false; }
    if (b.size() - at < (size_t)h * 4) { err = "it ends too early"; return false; }
    out.resize((size_t)w * (size_t)h * 3);
    std::vector<uint8_t> row((size_t)w * 4);
    for (int y = 0; y < h; y++) {
        if (at + 4 > b.size()) { err = "it ends too early"; return false; }
        if (w < 32768 && b[at] == 2 && b[at + 1] == 2 && (b[at + 2] << 8 | b[at + 3]) == w) {
            at += 4;
            for (int c = 0; c < 4; c++) for (int x = 0; x < w;) {
                if (at + 2 > b.size()) { err = "it ends too early"; return false; }
                int n = b[at++];
                const bool run = n > 128;
                if (run) n -= 128;
                if (n == 0 || x + n > w || at + (run ? 1 : (size_t)n) > b.size()) { err = "it is damaged"; return false; }
                for (int k = 0; k < n; k++) row[(size_t)(x + k) * 4 + (size_t)c] = b[run ? at : at + (size_t)k];
                at += run ? 1 : (size_t)n;
                x += n;
            }
        } else {
            if (at + row.size() > b.size()) { err = "it ends too early"; return false; }
            std::memcpy(row.data(), &b[at], row.size());
            at += row.size();
        }
        float* o = &out[(size_t)y * (size_t)w * 3];
        for (int x = 0; x < w; x++) { const uint8_t* p = &row[(size_t)x * 4]; const float s = p[3] ? std::ldexp(1.0f, p[3] - 136) : 0; for (int c = 0; c < 3; c++) *o++ = p[c] ? ((float)p[c] + 0.5f) * s : 0; }
    }
    return true;
}

float bright(const float* p) { return p[0] * 0.2126f + p[1] * 0.7152f + p[2] * 0.0722f; }

}  // namespace

V3 Panorama::direction(float u, float v) { const float a = (u - 0.5f) * 2 * PI, b = v * PI; return V3(std::sin(a) * std::sin(b), std::cos(b), -std::cos(a) * std::sin(b)); }

std::shared_ptr<const Panorama> readPanorama(const std::vector<uint8_t>& bytes, const std::string& name, int most, std::string& err) {
    int w = 0, h = 0;
    std::vector<float> p;
    if (bytes.size() > 2 && bytes[0] == '#' && bytes[1] == '?') { if (!readHdr(bytes, w, h, p, err)) return nullptr; }
    else {
        TextureData t;
        if (!assets::decodeImage(bytes, t, err)) return nullptr;
        w = t.w; h = t.h;
        float light[256];
        for (int i = 0; i < 256; i++) { const float c = (float)i / 255; light[i] = std::pow(c, 2.2f) * (1 + 3 * std::pow(c, 12.0f)); }          // what is white in a photograph was brighter
        p.resize((size_t)w * (size_t)h * 3);
        for (size_t i = 0; i < p.size() / 3; i++) for (size_t c = 0; c < 3; c++) p[i * 3 + c] = light[t.rgba[i * 4 + c]];
    }
    if (std::abs(w - 2 * h) > w / 50) { err = "a picture of all that is around is twice as wide as high"; return nullptr; }
    while (w > most || w % 2 || h % 2) {
        if (w <= most && (w % 2 || h % 2)) { err = "its size is an odd number"; return nullptr; }
        const int W = w / 2, H = h / 2;
        std::vector<float> q((size_t)W * (size_t)H * 3);
        eachRow(H, [&](int y) { for (int x = 0; x < W; x++) for (int c = 0; c < 3; c++) { const size_t a = ((size_t)(y * 2) * (size_t)w + (size_t)(x * 2)) * 3 + (size_t)c, b = a + (size_t)w * 3; q[((size_t)y * (size_t)W + (size_t)x) * 3 + (size_t)c] = (p[a] + p[a + 3] + p[b] + p[b + 3]) / 4; } });
        p.swap(q); w = W; h = H;
    }
    auto o = std::make_shared<Panorama>();
    o->name = name; o->w = w; o->h = h;
    // ---- the sun: the brightest place, when it is far brighter than what is around it
    size_t top = 0;
    float peak = 0;
    double sum = 0, solid = 0;
    for (int y = 0; y < h; y++) {
        const double area = std::sin(((double)y + 0.5) / h * PI);
        double row = 0;
        for (int x = 0; x < w; x++) { const size_t i = (size_t)y * (size_t)w + (size_t)x; const float b = bright(&p[i * 3]); if (b > peak) { peak = b; top = i; } row += std::min(b, 1e6f); }
        sum += row * area; solid += area * w;
    }
    const double mean = sum / std::max(solid, 1.0);
    if (!(mean > 1e-9)) { err = "it is black"; return nullptr; }
    const V3 to = Panorama::direction(((float)(top % (size_t)w) + 0.5f) / (float)w, ((float)(top / (size_t)w) + 0.5f) / (float)h);
    const double cell = 2 * PI / w * PI / h;                     // solid angle of a point at the horizon
    double ring = 0, ringSize = 0, got[3] = {}, spot = 0, weight = 0;
    V3 middle;
    const int y0 = (int)(top / (size_t)w), wide = std::max(2, h / 30);                                                                                    // 6 degrees
    const auto near6 = [&](const std::function<void(const float*, V3, double, float)>& f) {
        for (int y = std::max(0, y0 - wide); y <= std::min(h - 1, y0 + wide); y++) for (int x = 0; x < w; x++) {
            const V3 d = Panorama::direction(((float)x + 0.5f) / (float)w, ((float)y + 0.5f) / (float)h);
            const float c = d.dot(to);
            if (c > 0.9945f) f(&p[((size_t)y * (size_t)w + (size_t)x) * 3], d, cell * std::sin(((double)y + 0.5) / h * PI), c);
        }
    };
    near6([&](const float* q, V3, double a, float c) { if (c < 0.9976f) { ring += bright(q) * a; ringSize += a; } });                                     // between 4 and 6 degrees from it
    const double beside = ring / std::max(ringSize, 1e-9);
    near6([&](const float* q, V3 d, double a, float) {
        const double b = bright(q), over = b - beside * 1.5;
        if (over <= 0) return;
        for (int c = 0; c < 3; c++) got[c] += q[c] * over / b * a;
        middle += d * (float)(over * a); weight += over * a;
        if (b > peak * 0.1) spot += a;
    });
    const double sunPower = got[0] * 0.2126 + got[1] * 0.7152 + got[2] * 0.0722, sky = mean * 4 * PI;
    const bool sun = peak > beside * 8 && sunPower > 0.06 * sky && spot < 0.02 && to.y > 0.02f;
    // ---- as bright as other skies of the engine
    double without = std::max(sum / std::max(solid, 1.0) - (sun ? sunPower / (4 * PI) : 0), mean * 0.02);
    const float scale = (float)(0.42 / without);
    if (sun) {
        o->sun = middle.norm();
        for (int c = 0; c < 3; c++) o->sunLight[c] = (float)(got[c] * scale / PI / 0.42 * 0.8);
        const float full = std::max({o->sunLight[0], o->sunLight[1], o->sunLight[2]});
        if (full > 14) for (float& c : o->sunLight) c *= 14 / full;                                                                                    // some pictures were measured with the sun ten times as strong as it is
        o->aroundSun = (float)(beside * scale * 2);
    }
    double low[3] = {}, lowSize = 0, high[3] = {}, highSize = 0;
    for (int y = 0; y < h; y += 2) {
        const float up = std::cos(((float)y + 0.5f) / (float)h * PI);
        const double a = std::fabs(up) * std::sin(((double)y + 0.5) / h * PI);
        for (int x = 0; x < w; x += 2) for (int c = 0; c < 3; c++) (up > 0 ? high : low)[c] += std::min(p[((size_t)y * (size_t)w + (size_t)x) * 3 + (size_t)c] * scale, up > 0 && sun ? std::max(o->aroundSun, 4.0f) : 100.0f) * a;
        (up > 0 ? highSize : lowSize) += a * ((w + 1) / 2);
    }
    for (int c = 0; c < 3; c++) o->ground[c] = (float)std::clamp(low[c] / std::max(lowSize, 1e-9) / std::max(high[c] / std::max(highSize, 1e-9) + (sun ? o->sunLight[c] * 0.42 * o->sun.y : 0), 1e-4), 0.03, 0.8);
    // ---- every mip as half floats
    size_t all = 0;
    for (int a = w, b = h; o->mips < 12 && b > 4; o->mips++) { all += (size_t)a * (size_t)b; a /= 2; b /= 2; if (a % 2 || b % 2) break; }
    all += (size_t)(w >> (o->mips - 1)) * (size_t)(h >> (o->mips - 1));
    o->px.reserve(all * 4);
    for (float& f : p) f = std::isfinite(f) ? std::clamp(f * scale, 0.0f, 60000.0f) : 0;
    for (int m = 0; m < o->mips; m++) {
        const size_t from = o->px.size();
        o->px.resize(from + (size_t)w * (size_t)h * 4);
        eachRow(h, [&](int y) { uint16_t* q = &o->px[from + (size_t)y * (size_t)w * 4]; const float* f = &p[(size_t)y * (size_t)w * 3]; for (int x = 0; x < w; x++, f += 3) { *q++ = half(f[0]); *q++ = half(f[1]); *q++ = half(f[2]); *q++ = 0x3c00; } });
        if (m + 1 == o->mips) break;
        const int W = w / 2, H = h / 2;
        std::vector<float> n((size_t)W * (size_t)H * 3);
        eachRow(H, [&](int y) { for (int x = 0; x < W; x++) for (int c = 0; c < 3; c++) { const size_t a = ((size_t)(y * 2) * (size_t)w + (size_t)(x * 2)) * 3 + (size_t)c, b = a + (size_t)w * 3; n[((size_t)y * (size_t)W + (size_t)x) * 3 + (size_t)c] = (p[a] + p[a + 3] + p[b] + p[b + 3]) / 4; } });
        p.swap(n); w = W; h = H;
    }
    static std::atomic<int> count{0};
    o->version = ++count;
    return o;
}

std::shared_ptr<const Panorama> keptPanorama(const std::vector<uint8_t>& b, const std::string& name, std::string& err) {
    struct Kept { uint64_t what; size_t size; std::shared_ptr<const Panorama> p; };
    static std::mutex lock;
    static std::vector<Kept> kept;
#ifdef __ANDROID__
    const int most = 2048;
#else
    const int most = 8192;
#endif
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i + 8 <= b.size(); i += 8) { uint64_t v; std::memcpy(&v, &b[i], 8); h = (h ^ v) * 1099511628211ull; h ^= h >> 29; }
    const std::lock_guard<std::mutex> hold(lock);
    for (const Kept& k : kept) if (k.what == h && k.size == b.size()) return k.p;
    const std::shared_ptr<const Panorama> p = readPanorama(b, name, most, err);
    if (p) { if (kept.size() >= 2) kept.erase(kept.begin()); kept.push_back({h, b.size(), p}); }
    return p;
}

}  // namespace vxe
