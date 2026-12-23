#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <initguid.h>
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <codecapi.h>
#endif
#include "video.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "../core/png.h"

namespace fs = std::filesystem;

namespace vxe {

// ---------------------------------------------------------------- JPEG (baseline, all colours at full size)

namespace {

const uint8_t ZIGZAG[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
// tables K.1 to K.6 of the standard (ITU T.81)
const uint8_t LIGHT[64] = {16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62, 18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92, 49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};
const uint8_t TINT[64] = {17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};
const uint8_t DC_BITS[2][16] = {{0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0}, {0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0}};
const uint8_t AC_BITS[2][16] = {{0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d}, {0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77}};
const uint8_t AC_VALS[2][162] = {
    {0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa},
    {0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa}};

struct Code { uint16_t bits = 0; uint8_t size = 0; };
struct Codes {
    Code dc[2][12], ac[2][256];
    Codes() {
        for (int t = 0; t < 2; t++) {
            int code = 0, k = 0;
            for (int n = 0; n < 16; n++, code <<= 1) for (int i = 0; i < DC_BITS[t][n]; i++) dc[t][k++] = {(uint16_t)code++, (uint8_t)(n + 1)};
            code = k = 0;
            for (int n = 0; n < 16; n++, code <<= 1) for (int i = 0; i < AC_BITS[t][n]; i++) ac[t][AC_VALS[t][k++]] = {(uint16_t)code++, (uint8_t)(n + 1)};
        }
    }
};

/** Cosine transform of eight numbers (Arai, Agui, Nakajima: five multiplications, the rest is in the table of quantisation). */
void dct(float* d, int s) {
    const float a0 = d[0] + d[7 * s], a7 = d[0] - d[7 * s], a1 = d[s] + d[6 * s], a6 = d[s] - d[6 * s], a2 = d[2 * s] + d[5 * s], a5 = d[2 * s] - d[5 * s], a3 = d[3 * s] + d[4 * s], a4 = d[3 * s] - d[4 * s];
    float b0 = a0 + a3, b3 = a0 - a3, b1 = a1 + a2, b2 = a1 - a2;
    d[0] = b0 + b1; d[4 * s] = b0 - b1;
    float z = (b2 + b3) * 0.707106781f;
    d[2 * s] = b3 + z; d[6 * s] = b3 - z;
    b0 = a4 + a5; b1 = a5 + a6; b2 = a6 + a7;
    const float z5 = (b0 - b2) * 0.382683433f, z2 = 0.541196100f * b0 + z5, z4 = 1.306562965f * b2 + z5, z3 = b1 * 0.707106781f, u = a7 + z3, v = a7 - z3;
    d[5 * s] = v + z2; d[3 * s] = v - z2; d[s] = u + z4; d[7 * s] = u - z4;
}

void le(std::string& s, uint32_t v, int n = 4) { for (int i = 0; i < n; i++) s += (char)(v >> (8 * i)); }

}  // namespace

std::string jpeg(const uint8_t* rgba, int w, int h, int quality) {
    static const Codes codes;
    quality = std::clamp(quality, 1, 100);
    const int scale = quality < 50 ? 5000 / quality : 200 - quality * 2;
    uint8_t table[2][64];
    float factor[2][64];
    const float aan[8] = {1, 1.387039845f, 1.306562965f, 1.175875602f, 1, 0.785694958f, 0.541196100f, 0.275899379f};
    for (int t = 0; t < 2; t++) for (int i = 0; i < 64; i++) {
        table[t][i] = (uint8_t)std::clamp(((t ? TINT[i] : LIGHT[i]) * scale + 50) / 100, 1, 255);
        factor[t][i] = 1 / ((float)table[t][i] * aan[i / 8] * aan[i % 8] * 8);
    }
    std::string o;
    o.reserve((size_t)w * (size_t)h / 2 + 1024);
    const auto be = [&](int v) { o += (char)(v >> 8); o += (char)v; };
    o.append("\xFF\xD8\xFF\xE0\0\x10JFIF\0\1\1\0\0\1\0\1\0\0", 22);
    o.append("\xFF\xDB", 2); be(132);
    for (int t = 0; t < 2; t++) { o += (char)t; for (int i = 0; i < 64; i++) o += (char)table[t][ZIGZAG[i]]; }
    o.append("\xFF\xC0", 2); be(17); o += (char)8; be(h); be(w); o += (char)3;
    for (int c = 1; c <= 3; c++) { o += (char)c; o += (char)0x11; o += (char)(c > 1); }
    o.append("\xFF\xC4", 2); be(2 + 2 * (17 + 12) + 2 * (17 + 162));
    for (int t = 0; t < 2; t++) {
        o += (char)t; o.append((const char*)DC_BITS[t], 16); for (int i = 0; i < 12; i++) o += (char)i;
        o += (char)(0x10 | t); o.append((const char*)AC_BITS[t], 16); o.append((const char*)AC_VALS[t], 162);
    }
    o.append("\xFF\xDA\0\x0C\3\1\0\2\x11\3\x11\0\x3F\0", 14);

    uint32_t hold = 0;
    int held = 0;
    const auto put = [&](uint32_t bits, int n) {
        held += n;
        hold |= bits << (32 - held);
        while (held >= 8) { const uint8_t b = (uint8_t)(hold >> 24); o += (char)b; if (b == 0xFF) o += (char)0; hold <<= 8; held -= 8; }
    };
    const auto size = [](int v) { v = std::abs(v); int n = 0; while (v) { n++; v >>= 1; } return n; };
    int last[3] = {0, 0, 0};
    float block[3][64];
    for (int by = 0; by < h; by += 8) for (int bx = 0; bx < w; bx += 8) {
        for (int y = 0; y < 8; y++) {
            const uint8_t* row = rgba + (size_t)std::min(by + y, h - 1) * (size_t)w * 4;
            for (int x = 0; x < 8; x++) {
                const uint8_t* p = row + std::min(bx + x, w - 1) * 4;
                const float r = p[0], g = p[1], b = p[2];
                const int i = y * 8 + x;
                block[0][i] = 0.299f * r + 0.587f * g + 0.114f * b - 128;
                block[1][i] = -0.168736f * r - 0.331264f * g + 0.5f * b;
                block[2][i] = 0.5f * r - 0.418688f * g - 0.081312f * b;
            }
        }
        for (int c = 0; c < 3; c++) {
            const int t = c > 0;
            for (int i = 0; i < 8; i++) dct(block[c] + i * 8, 1);
            for (int i = 0; i < 8; i++) dct(block[c] + i, 8);
            int q[64];
            for (int i = 0; i < 64; i++) { const int z = ZIGZAG[i]; const float v = block[c][z] * factor[t][z]; q[i] = (int)(v < 0 ? v - 0.5f : v + 0.5f); }
            const int diff = std::clamp(q[0] - last[c], -2047, 2047), n = size(diff);
            last[c] = last[c] + diff;
            put(codes.dc[t][n].bits, codes.dc[t][n].size);
            if (n) put((uint32_t)(diff < 0 ? diff + (1 << n) - 1 : diff), n);
            int zeros = 0;
            for (int i = 1; i < 64; i++) {
                if (!q[i]) { zeros++; continue; }
                for (; zeros > 15; zeros -= 16) put(codes.ac[t][0xF0].bits, codes.ac[t][0xF0].size);
                const int v = std::clamp(q[i], -1023, 1023), m = size(v);
                const Code& k = codes.ac[t][zeros << 4 | m];
                put(k.bits, k.size);
                put((uint32_t)(v < 0 ? v + (1 << m) - 1 : v), m);
                zeros = 0;
            }
            if (zeros) put(codes.ac[t][0].bits, codes.ac[t][0].size);
        }
    }
    put(0x7F, 7);
    o.append("\xFF\xD9", 2);
    return o;
}

std::string wav(const std::vector<int16_t>& sound, int rate) {
    std::string s = "RIFF";
    const uint32_t bytes = (uint32_t)(sound.size() * 2);
    le(s, 36 + bytes); s += "WAVEfmt "; le(s, 16); le(s, 1, 2); le(s, 2, 2); le(s, (uint32_t)rate); le(s, (uint32_t)rate * 4); le(s, 4, 2); le(s, 16, 2); s += "data"; le(s, bytes);
    s.append((const char*)sound.data(), bytes);
    return s;
}

namespace {

// ---------------------------------------------------------------- AVI

class Avi : public Video {
public:
    VideoOptions o;
    std::ofstream f;
    std::string index;
    uint32_t frames = 0, largest = 0, fileFrames = 0, fileLargest = 0, soundLength = 0, moviAt = 0;
    size_t heard = 0;
    Avi(const std::string& path, VideoOptions opt) : o(std::move(opt)) {
        by = "Motion JPEG";
        f.open(fs::u8path(path), std::ios::binary | std::ios::trunc);
        if (!f) { error = "Cannot write " + path; return; }
        head();
    }
    void head() {
        const bool loud = !o.sound.empty();
        const uint32_t scale = 1000, rate = (uint32_t)std::lround(o.fps * 1000);
        const auto chunk = [](const char* id, const std::string& body) { std::string s = id; le(s, (uint32_t)body.size()); return s + body; };
        const auto list = [&](const char* id, const std::string& body) { return chunk("LIST", id + body); };
        std::string avih, strh, strf;
        le(avih, (uint32_t)std::lround(1e6 / o.fps)); le(avih, 0); le(avih, 0); le(avih, 0x10 | 0x100); le(avih, frames); le(avih, 0); le(avih, loud ? 2 : 1); le(avih, largest); le(avih, (uint32_t)o.width); le(avih, (uint32_t)o.height); avih.append(16, '\0');
        strh = "vidsMJPG"; le(strh, 0); le(strh, 0); le(strh, 0); le(strh, scale); le(strh, rate); le(strh, 0); le(strh, frames); le(strh, largest); le(strh, 0xFFFFFFFF); le(strh, 0); le(strh, 0, 2); le(strh, 0, 2); le(strh, (uint32_t)o.width, 2); le(strh, (uint32_t)o.height, 2);
        le(strf, 40); le(strf, (uint32_t)o.width); le(strf, (uint32_t)o.height); le(strf, 1, 2); le(strf, 24, 2); strf += "MJPG"; le(strf, (uint32_t)(o.width * o.height * 3)); strf.append(16, '\0');
        std::string body = chunk("avih", avih) + list("strl", chunk("strh", strh) + chunk("strf", strf));
        if (loud) {
            std::string ah = "auds", af;
            le(ah, 0); le(ah, 0); le(ah, 0); le(ah, 0); le(ah, 4); le(ah, (uint32_t)o.rate * 4); le(ah, 0); le(ah, soundLength); le(ah, (uint32_t)o.rate * 4); le(ah, 0xFFFFFFFF); le(ah, 4); ah.append(8, '\0');
            le(af, 1, 2); le(af, 2, 2); le(af, (uint32_t)o.rate); le(af, (uint32_t)o.rate * 4); le(af, 4, 2); le(af, 16, 2);
            body += list("strl", chunk("strh", ah) + chunk("strf", af));
        }
        const std::string hdrl = list("hdrl", body);
        const uint32_t end = (uint32_t)f.tellp();
        std::string s = "RIFF";
        le(s, end > 8 ? end - 8 : 0);
        s += "AVI " + hdrl + "LIST";
        const uint32_t movi = (uint32_t)s.size() + 4;
        le(s, moviEnd > movi ? moviEnd - movi : 0);
        s += "movi";
        moviAt = movi;
        f.seekp(0);
        f << s;
        if (end > s.size()) f.seekp(0, std::ios::end);
    }
    uint32_t moviEnd = 0;
    void put(const char* id, const char* data, size_t n, uint32_t flags) {
        index += id; le(index, flags); le(index, (uint32_t)f.tellp() - moviAt); le(index, (uint32_t)n);
        std::string h = id; le(h, (uint32_t)n);
        f.write(h.data(), 8);
        f.write(data, (std::streamsize)n);
        if (n & 1) f.put(0);
    }
    bool frame(const uint8_t* rgba) override {
        if (!error.empty()) return false;
        const std::string j = jpeg(rgba, o.width, o.height, std::clamp(o.quality, 1, 100));
        if ((uint64_t)f.tellp() + j.size() + index.size() + 1000000 > 3900000000ull) { error = "An .avi cannot be larger than 4 GB: choose .mp4 or pictures"; return false; }
        put("00dc", j.data(), j.size(), 0x10);
        largest = std::max(largest, (uint32_t)j.size());
        frames++;
        if (!o.sound.empty()) {
            const size_t to = std::min(o.sound.size() / 2, (size_t)std::llround(frames / o.fps * o.rate));
            if (to > heard) { put("01wb", (const char*)(o.sound.data() + heard * 2), (to - heard) * 4, 0x10); soundLength += (uint32_t)(to - heard); heard = to; }
        }
        if (!f) error = "The disk is full, or the file cannot be written";
        return error.empty();
    }
    std::string close() override {
        if (!f.is_open()) return error;
        moviEnd = (uint32_t)f.tellp();
        std::string s = "idx1"; le(s, (uint32_t)index.size());
        f << s << index;
        head();
        f.close();
        if (!f && error.empty()) error = "The file could not be finished";
        return error;
    }
};

// ---------------------------------------------------------------- pictures

class Pictures : public Video {
public:
    VideoOptions o;
    std::string base;
    int n = 0;
    Pictures(const std::string& path, VideoOptions opt) : o(std::move(opt)), base(path.substr(0, path.size() - 4)) {
        by = "PNG";
        if (!o.sound.empty()) { std::ofstream f(fs::u8path(base + ".wav"), std::ios::binary); f << wav(o.sound, o.rate); if (!f) error = "Cannot write " + base + ".wav"; }
    }
    bool frame(const uint8_t* rgba) override {
        if (!error.empty()) return false;
        char t[16];
        snprintf(t, sizeof t, "_%04d.png", ++n);
        if (!writePng(base + t, o.width, o.height, rgba, false)) error = "Cannot write " + base + t;
        return error.empty();
    }
    std::string close() override { return error; }
};

// ---------------------------------------------------------------- MP4

#ifdef _WIN32
template <class T> struct Com { T* p = nullptr; ~Com() { if (p) p->Release(); } T* operator->() const { return p; } T** operator&() { if (p) { p->Release(); p = nullptr; } return &p; } operator T*() const { return p; } };

struct Mf {
    HMODULE plat = LoadLibraryW(L"mfplat.dll"), rw = LoadLibraryW(L"mfreadwrite.dll");
    template <class F> static F* get(HMODULE m, const char* n) { return m ? reinterpret_cast<F*>(reinterpret_cast<void*>(GetProcAddress(m, n))) : nullptr; }
    decltype(&MFStartup) startup = get<std::remove_pointer_t<decltype(&MFStartup)>>(plat, "MFStartup");
    decltype(&MFCreateMediaType) mediaType = get<std::remove_pointer_t<decltype(&MFCreateMediaType)>>(plat, "MFCreateMediaType");
    decltype(&MFCreateAttributes) attributes = get<std::remove_pointer_t<decltype(&MFCreateAttributes)>>(plat, "MFCreateAttributes");
    decltype(&MFCreateSample) sample = get<std::remove_pointer_t<decltype(&MFCreateSample)>>(plat, "MFCreateSample");
    decltype(&MFCreateMemoryBuffer) buffer = get<std::remove_pointer_t<decltype(&MFCreateMemoryBuffer)>>(plat, "MFCreateMemoryBuffer");
    decltype(&MFCreateSinkWriterFromURL) writer = get<std::remove_pointer_t<decltype(&MFCreateSinkWriterFromURL)>>(rw, "MFCreateSinkWriterFromURL");
    bool ok = false;
    Mf() { ok = startup && mediaType && attributes && sample && buffer && writer && SUCCEEDED(startup(MF_VERSION, MFSTARTUP_LITE)); }
};
Mf& mf() { static Mf m; return m; }

class Mp4 : public Video {
public:
    VideoOptions o;
    int w, h;
    Com<IMFSinkWriter> out;
    DWORD video = 0, audio = 0;
    int64_t n = 0;
    size_t heard = 0;
    bool co = false;
    std::vector<uint8_t> nv12;
    bool check(HRESULT r, const char* what) {
        if (SUCCEEDED(r)) return true;
        char t[160];
        snprintf(t, sizeof t, "%s failed (0x%08lx)", what, (unsigned long)r);
        if (error.empty()) error = t;
        return false;
    }
    LONGLONG at(int64_t frame) const { return (LONGLONG)std::llround((double)frame * 1e7 / o.fps); }
    Mp4(const std::string& path, VideoOptions opt) : o(std::move(opt)), w(o.width & ~1), h(o.height & ~1) {
        by = "H.264";
        co = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        if (!mf().ok) { error = "This Windows has no Media Foundation (the editions N need the Media Feature Pack): choose .avi"; return; }
        Com<IMFAttributes> a;
        if (!check(mf().attributes(&a, 2), "Media Foundation")) return;
        a->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
        a->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
        if (!check(mf().writer(fs::u8path(path).wstring().c_str(), nullptr, a, &out), "Creating the file")) return;
        // the card's own encoder first; one that does not take this size is left out
        if (!types()) return;
        check(out->BeginWriting(), "Beginning the video");
    }
    bool types() {
        const UINT32 num = (UINT32)std::lround(o.fps * 1000), den = 1000;
        const auto common = [&](IMFMediaType* t) {
            t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
            t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
            t->SetUINT64(MF_MT_FRAME_SIZE, (UINT64)w << 32 | (UINT32)h);
            t->SetUINT64(MF_MT_FRAME_RATE, (UINT64)num << 32 | den);
            t->SetUINT64(MF_MT_PIXEL_ASPECT_RATIO, (UINT64)1 << 32 | 1);
            t->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
            t->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
            t->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
            t->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
        };
        Com<IMFMediaType> to, from;
        if (!check(mf().mediaType(&to), "Media type") || !check(mf().mediaType(&from), "Media type")) return false;
        common(to);
        to->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        // bits for a pixel: 0.05 looks like the web, 0.35 like the original
        const double bits = 0.04 + 0.36 * std::pow(std::clamp(o.quality, 1, 100) / 100.0, 2);
        to->SetUINT32(MF_MT_AVG_BITRATE, (UINT32)std::clamp(bits * w * h * o.fps, 1e6, 200e6));
        to->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
        if (!check(out->AddStream(to, &video), "The encoder for H.264")) return false;
        common(from);
        from->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        from->SetUINT32(MF_MT_DEFAULT_STRIDE, (UINT32)w);
        if (!check(out->SetInputMediaType(video, from, nullptr), "The encoder for H.264")) return false;
        if (!o.sound.empty()) {
            Com<IMFMediaType> at, af;
            if (!check(mf().mediaType(&at), "Media type") || !check(mf().mediaType(&af), "Media type")) return false;
            for (IMFMediaType* t : {(IMFMediaType*)at, (IMFMediaType*)af}) {
                t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
                t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
                t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32)o.rate);
                t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
            }
            at->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
            at->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
            af->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            af->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
            af->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32)o.rate * 4);
            if (!check(out->AddStream(at, &audio), "The encoder for AAC") || !check(out->SetInputMediaType(audio, af, nullptr), "The encoder for AAC")) return false;
        }
        return true;
    }
    bool write(DWORD stream, const void* data, size_t bytes, LONGLONG from, LONGLONG len) {
        Com<IMFMediaBuffer> b;
        Com<IMFSample> s;
        BYTE* p = nullptr;
        if (!check(mf().buffer((DWORD)bytes, &b), "Memory for a frame") || !check(b->Lock(&p, nullptr, nullptr), "Memory for a frame")) return false;
        memcpy(p, data, bytes);
        b->Unlock();
        b->SetCurrentLength((DWORD)bytes);
        if (!check(mf().sample(&s), "Memory for a frame")) return false;
        s->AddBuffer(b);
        s->SetSampleTime(from);
        s->SetSampleDuration(len);
        return check(out->WriteSample(stream, s), "Writing the video");
    }
    bool frame(const uint8_t* rgba) override {
        if (!error.empty() || !out.p) return false;
        // BT.709, 16…235; the colours of two by two pixels together
        nv12.resize((size_t)w * (size_t)h * 3 / 2);
        for (int y = 0; y < h; y++) {
            const uint8_t* p = rgba + (size_t)y * (size_t)o.width * 4;
            uint8_t* q = nv12.data() + (size_t)y * (size_t)w;
            for (int x = 0; x < w; x++, p += 4) q[x] = (uint8_t)((11966 * p[0] + 40254 * p[1] + 4064 * p[2] + (16 << 16) + 32768) >> 16);
        }
        for (int y = 0; y < h; y += 2) {
            const uint8_t *p = rgba + (size_t)y * (size_t)o.width * 4, *q = p + (size_t)o.width * 4;
            uint8_t* c = nv12.data() + (size_t)w * (size_t)h + (size_t)(y / 2) * (size_t)w;
            for (int x = 0; x < w; x += 2, p += 8, q += 8) {
                const int r = p[0] + p[4] + q[0] + q[4], g = p[1] + p[5] + q[1] + q[5], b = p[2] + p[6] + q[2] + q[6];
                c[x] = (uint8_t)std::clamp((-6596 * r - 22189 * g + 28784 * b + (128 << 18) + (1 << 17)) >> 18, 0, 255);
                c[x + 1] = (uint8_t)std::clamp((28784 * r - 26145 * g - 2640 * b + (128 << 18) + (1 << 17)) >> 18, 0, 255);
            }
        }
        if (!write(video, nv12.data(), nv12.size(), at(n), at(n + 1) - at(n))) return false;
        n++;
        if (!o.sound.empty()) {
            const size_t to = std::min(o.sound.size() / 2, (size_t)std::llround((double)n / o.fps * o.rate));
            if (to > heard) {
                const auto time = [&](size_t s) { return (LONGLONG)((double)s * 1e7 / o.rate); };
                if (!write(audio, o.sound.data() + heard * 2, (to - heard) * 4, time(heard), time(to) - time(heard))) return false;
                heard = to;
            }
        }
        return true;
    }
    std::string close() override {
        if (out.p && error.empty()) check(out->Finalize(), "Finishing the video");
        if (out.p) { out.p->Release(); out.p = nullptr; }
        if (co) { CoUninitialize(); co = false; }
        return error;
    }
    ~Mp4() override { close(); }
};
#elif !defined(__ANDROID__)
class Mp4 : public Video {
public:
    VideoOptions o;
    FILE* p = nullptr;
    std::string sound;
    static std::string quoted(const std::string& s) { std::string r = "'"; for (char c : s) if (c == '\'') r += "'\\''"; else r += c; return r + "'"; }
    Mp4(const std::string& path, VideoOptions opt) : o(std::move(opt)) {
        by = "H.264 (ffmpeg)";
        std::string cmd = "ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgba -s " + std::to_string(o.width) + "x" + std::to_string(o.height) + " -r " + std::to_string(o.fps) + " -i -";
        if (!o.sound.empty()) {
            sound = path + ".wav.part";
            std::ofstream f(fs::u8path(sound), std::ios::binary);
            f << wav(o.sound, o.rate);
            cmd += " -i " + quoted(sound) + " -c:a aac -b:a 192k";
        }
        const int crf = (int)std::lround(38 - 0.24 * std::clamp(o.quality, 1, 100));
        cmd += " -c:v libx264 -preset medium -crf " + std::to_string(crf) + " -vf 'scale=trunc(iw/2)*2:trunc(ih/2)*2:out_color_matrix=bt709:out_range=tv,format=yuv420p' -colorspace bt709 -color_primaries bt709 -color_trc bt709 -movflags +faststart " + quoted(path);
        p = popen(cmd.c_str(), "w");
        if (!p) error = "ffmpeg does not start";
    }
    bool frame(const uint8_t* rgba) override {
        const size_t n = (size_t)o.width * (size_t)o.height * 4;
        if (error.empty() && (!p || fwrite(rgba, 1, n, p) != n)) error = "ffmpeg stopped";
        return error.empty();
    }
    std::string close() override {
        if (p) { const int r = pclose(p); p = nullptr; if (r && error.empty()) error = "ffmpeg could not make the file"; std::error_code ec; if (!sound.empty()) fs::remove(fs::u8path(sound), ec); }
        return error;
    }
    ~Mp4() override { close(); }
};
#endif

}  // namespace

bool canMp4() {
#ifdef _WIN32
    return mf().ok;
#elif defined(__ANDROID__)
    return false;
#else
    static const bool there = system("ffmpeg -version > /dev/null 2>&1") == 0;
    return there;
#endif
}

std::unique_ptr<Video> openVideo(const std::string& path, VideoOptions o, std::string& err) {
    err.clear();
    const size_t dot = path.find_last_of('.');
    std::string end = dot == std::string::npos ? "" : path.substr(dot);
    for (char& c : end) c = (char)std::tolower((unsigned char)c);
    if (o.width < 2 || o.height < 2 || o.width > 16384 || o.height > 16384 || !(o.fps > 0)) { err = "This size cannot be written"; return nullptr; }
    std::error_code ec;
    if (const fs::path dir = fs::u8path(path).parent_path(); !dir.empty()) fs::create_directories(dir, ec);
    std::unique_ptr<Video> v;
    if (end == ".avi") v = std::make_unique<Avi>(path, std::move(o));
    else if (end == ".png") v = std::make_unique<Pictures>(path, std::move(o));
#ifndef __ANDROID__
    else if (end == ".mp4") {
        if (!canMp4()) { err = "This system cannot make .mp4 (on Linux it needs ffmpeg): choose .avi"; return nullptr; }
        v = std::make_unique<Mp4>(path, std::move(o));
    }
#endif
    else { err = "A film is .mp4, .avi or .png (a picture for every frame)"; return nullptr; }
    if (!v->error.empty()) { err = v->error; return nullptr; }
    return v;
}

}  // namespace vxe
