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
#ifdef __ANDROID__
#include <dlfcn.h>
#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <media/NdkMediaMuxer.h>
#include <unistd.h>
#endif
#include "video.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>

#include "../core/png.h"
#include "mp4join.h"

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
    o.append("\xFF\xD8\xFF\xE0\0\x10JFIF\0\1\1\0\0\1\0\1\0\0", 20);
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
    std::string path;
    int n = 0;
    bool jpg;
    Pictures(const std::string& file, VideoOptions opt) : o(std::move(opt)), path(file), jpg(file.ends_with(".jpg")) {
        by = jpg ? "JPEG" : "PNG";
        const std::string sound = path.substr(0, path.size() - 4) + ".wav";
        if (!o.sound.empty()) { std::ofstream f(fs::u8path(sound), std::ios::binary); f << wav(o.sound, o.rate); if (!f) error = "Cannot write " + sound; }
    }
    bool frame(const uint8_t* rgba) override {
        if (!error.empty()) return false;
        const std::string to = pictureName(path, ++n);
        if (jpg) { std::ofstream f(fs::u8path(to), std::ios::binary); f << jpeg(rgba, o.width, o.height, o.quality); if (!f) error = "Cannot write " + to; }
        else if (!writePng(to, o.width, o.height, rgba, false)) error = "Cannot write " + to;
        return error.empty();
    }
    void skip() override { n++; }
    std::string close() override { return error; }
};

/** The sound of the film and nothing else. */
class OnlySound : public Video {
public:
    OnlySound(const std::string& path, const VideoOptions& o) {
        by = "WAV";
        if (o.sound.empty()) { error = "This film has no sound"; return; }
        std::ofstream f(fs::u8path(path), std::ios::binary);
        f << wav(o.sound, o.rate);
        if (!f) error = "Cannot write " + path;
    }
    bool frame(const uint8_t*) override { return true; }
    std::string close() override { return error; }
};

/** Bits in a second for the picture when the whole file may have so many megabytes. 0: no such wish. */
[[maybe_unused]] double bitsFor(const VideoOptions& o) {
    if (o.megabits > 0) return std::clamp(o.megabits, 0.1, 800.0) * 1e6;
    if (o.megabytes <= 0 || o.frames <= 0) return 0;
    return std::max(100e3, o.megabytes * 8e6 * 0.96 / (o.frames / o.fps) - (o.sound.empty() ? 0 : o.soundKbit * 1e3));
}

// ---------------------------------------------------------------- MP4

/** BT.709, 16…235; the colours of two by two pixels together. `w` and `h` are even, a row of the picture has `wide` pixels. */
[[maybe_unused]] void toNv12(const uint8_t* rgba, int wide, int w, int h, std::vector<uint8_t>& nv12) {
    nv12.resize((size_t)w * (size_t)h * 3 / 2);
    for (int y = 0; y < h; y++) {
        const uint8_t* p = rgba + (size_t)y * (size_t)wide * 4;
        uint8_t* q = nv12.data() + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++, p += 4) q[x] = (uint8_t)((11966 * p[0] + 40254 * p[1] + 4064 * p[2] + (16 << 16) + 32768) >> 16);
    }
    for (int y = 0; y < h; y += 2) {
        const uint8_t *p = rgba + (size_t)y * (size_t)wide * 4, *q = p + (size_t)wide * 4;
        uint8_t* c = nv12.data() + (size_t)w * (size_t)h + (size_t)(y / 2) * (size_t)w;
        for (int x = 0; x < w; x += 2, p += 8, q += 8) {
            const int r = p[0] + p[4] + q[0] + q[4], g = p[1] + p[5] + q[1] + q[5], b = p[2] + p[6] + q[2] + q[6];
            c[x] = (uint8_t)std::clamp((-6596 * r - 22189 * g + 28784 * b + (128 << 18) + (1 << 17)) >> 18, 0, 255);
            c[x + 1] = (uint8_t)std::clamp((28784 * r - 26145 * g - 2640 * b + (128 << 18) + (1 << 17)) >> 18, 0, 255);
        }
    }
}

#ifdef __ANDROID__
/** The encoders of the phone: H.264 or H.265 and AAC, put together by Android itself. */
class PhoneMp4 : public Video {
    struct Piece { std::vector<uint8_t> data; AMediaCodecBufferInfo info; };
    VideoOptions o;
    int w, h, stride, rows;
    bool planes = false, begun = false;
    int fd = -1;
    AMediaCodec* code = nullptr;
    AMediaMuxer* out = nullptr;
    AMediaFormat* soundFormat = nullptr;
    std::deque<Piece> sound;                // finished before the first frame
    size_t videoTrack = 0, soundTrack = 0;
    int64_t n = 0;
    std::vector<uint8_t> nv12;

    bool fail(const std::string& t) { if (error.empty()) error = t; return false; }
    static const char* mime(const std::string& codec) { return codec == "h265" ? "video/hevc" : "video/avc"; }

    bool begin(int color) {
        code = AMediaCodec_createEncoderByType(mime(o.codec));
        if (!code) return fail("This phone has no encoder for " + by);
        const double bits = 0.04 + 0.36 * std::pow(std::clamp(o.quality, 1, 100) / 100.0, 2);
        AMediaFormat* f = AMediaFormat_new();
        AMediaFormat_setString(f, AMEDIAFORMAT_KEY_MIME, mime(o.codec));
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_WIDTH, w);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_HEIGHT, h);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_COLOR_FORMAT, color);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_BIT_RATE, (int32_t)std::clamp(bitsFor(o) > 0 ? bitsFor(o) : bits * (o.codec == "h265" ? 0.6 : 1.0) * w * h * o.fps, 1e6, 100e6));
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_FRAME_RATE, std::max(1, (int)std::lround(o.fps)));
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, o.keys > 0 ? std::max(1, (int)std::lround(o.keys)) : 1);
        AMediaFormat_setInt32(f, "color-standard", 1);              // BT.709, 16…235
        AMediaFormat_setInt32(f, "color-range", 2);
        AMediaFormat_setInt32(f, "color-transfer", 3);
        const bool ok = AMediaCodec_configure(code, f, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) == AMEDIA_OK && AMediaCodec_start(code) == AMEDIA_OK;
        AMediaFormat_delete(f);
        if (!ok) { AMediaCodec_delete(code); code = nullptr; return false; }
        planes = color == 19;
        // how the encoder wants its rows; the function is there since Android 9
        stride = w; rows = h;
        static const auto ask = reinterpret_cast<AMediaFormat* (*)(AMediaCodec*)>(dlsym(RTLD_DEFAULT, "AMediaCodec_getInputFormat"));
        if (AMediaFormat* in = ask ? ask(code) : nullptr) {
            int32_t v = 0;
            if (AMediaFormat_getInt32(in, "stride", &v) && v >= w) stride = v;
            if (AMediaFormat_getInt32(in, "slice-height", &v) && v >= h) rows = v;
            AMediaFormat_delete(in);
        }
        return true;
    }
    /** The whole sound at once: it is short beside the pictures. */
    bool encodeSound() {
        AMediaCodec* c = AMediaCodec_createEncoderByType("audio/mp4a-latm");
        if (!c) return fail("This phone has no encoder for AAC");
        AMediaFormat* f = AMediaFormat_new();
        AMediaFormat_setString(f, AMEDIAFORMAT_KEY_MIME, "audio/mp4a-latm");
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, o.rate);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, 2);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_BIT_RATE, 192000);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_AAC_PROFILE, 2);
        bool ok = AMediaCodec_configure(c, f, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) == AMEDIA_OK && AMediaCodec_start(c) == AMEDIA_OK;
        AMediaFormat_delete(f);
        const size_t all = o.sound.size() / 2;
        size_t at = 0;
        bool given = false, over = false;
        for (int idle = 0; ok && !over && idle < 1000;) {
            idle++;
            if (!given) if (const ssize_t i = AMediaCodec_dequeueInputBuffer(c, 2000); i >= 0) {
                size_t room = 0;
                uint8_t* p = AMediaCodec_getInputBuffer(c, (size_t)i, &room);
                const size_t many = p ? std::min(all - at, room / 4) : 0;
                if (many) memcpy(p, o.sound.data() + at * 2, many * 4);
                const uint64_t t = (uint64_t)((double)at * 1e6 / o.rate);
                at += many;
                given = at >= all || !p;
                ok = AMediaCodec_queueInputBuffer(c, (size_t)i, 0, many * 4, t, given ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0) == AMEDIA_OK;
                idle = 0;
            }
            AMediaCodecBufferInfo info{};
            const ssize_t i = AMediaCodec_dequeueOutputBuffer(c, &info, 2000);
            if (i == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) { if (soundFormat) AMediaFormat_delete(soundFormat); soundFormat = AMediaCodec_getOutputFormat(c); idle = 0; }
            else if (i >= 0) {
                idle = 0;
                size_t room = 0;
                const uint8_t* p = AMediaCodec_getOutputBuffer(c, (size_t)i, &room);
                if (p && info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) { Piece x; x.data.assign(p + info.offset, p + info.offset + info.size); x.info = info; x.info.offset = 0; x.info.flags = 0; sound.push_back(std::move(x)); }
                over = info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM;
                AMediaCodec_releaseOutputBuffer(c, (size_t)i, false);
            }
        }
        AMediaCodec_stop(c);
        AMediaCodec_delete(c);
        return (ok && over && soundFormat) || fail("The encoder for AAC of this phone failed");
    }
    bool soundTo(int64_t until) {
        for (; !sound.empty() && sound.front().info.presentationTimeUs <= until; sound.pop_front())
            if (AMediaMuxer_writeSampleData(out, soundTrack, sound.front().data.data(), &sound.front().info) != AMEDIA_OK) return fail("Writing the video failed: is the memory of the phone full?");
        return true;
    }
    /** Takes what is finished. `end`: until nothing comes any more. */
    bool take(bool end) {
        for (int idle = 0; idle < 2500;) {
            AMediaCodecBufferInfo info{};
            const ssize_t i = AMediaCodec_dequeueOutputBuffer(code, &info, end ? 4000 : 0);
            if (i == AMEDIACODEC_INFO_TRY_AGAIN_LATER) { if (!end) return true; idle++; continue; }
            idle = 0;
            if (i == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
                if (begun) continue;
                AMediaFormat* f = AMediaCodec_getOutputFormat(code);
                const ssize_t v = AMediaMuxer_addTrack(out, f), a = soundFormat ? AMediaMuxer_addTrack(out, soundFormat) : 0;
                AMediaFormat_delete(f);
                if (v < 0 || a < 0 || AMediaMuxer_start(out) != AMEDIA_OK) return fail("Android cannot begin this .mp4");
                videoTrack = (size_t)v; soundTrack = (size_t)a;
                begun = true;
            } else if (i >= 0) {
                size_t room = 0;
                const uint8_t* p = AMediaCodec_getOutputBuffer(code, (size_t)i, &room);
                bool ok = true;
                if (p && info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) {
                    ok = begun ? soundTo(info.presentationTimeUs) && (AMediaMuxer_writeSampleData(out, videoTrack, p, &info) == AMEDIA_OK || fail("Writing the video failed: is the memory of the phone full?")) : fail("The encoder of this phone failed");
                }
                const bool over = info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM;
                AMediaCodec_releaseOutputBuffer(code, (size_t)i, false);
                if (!ok) return false;
                if (over) return true;
            } else if (i != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) return fail("The encoder of this phone failed (" + std::to_string(i) + ")");
        }
        return fail("The encoder of this phone does not answer");
    }
    /** A place for the next frame; what is finished is taken meanwhile. */
    ssize_t place() {
        for (int k = 0; k < 2500; k++) {
            if (!take(false)) return -1;
            if (const ssize_t i = AMediaCodec_dequeueInputBuffer(code, 4000); i >= 0) return i;
        }
        fail("The encoder of this phone does not answer");
        return -1;
    }
    uint64_t at(int64_t frame) const { return (uint64_t)std::llround((double)frame * 1e6 / o.fps); }

public:
    static bool can(const std::string& codec) {
        AMediaCodec* c = AMediaCodec_createEncoderByType(mime(codec));
        if (c) AMediaCodec_delete(c);
        return c != nullptr;
    }
    PhoneMp4(const std::string& path, VideoOptions opt) : o(std::move(opt)), w(o.width & ~1), h(o.height & ~1), stride(w), rows(h) {
        by = o.codec == "h265" ? "H.265" : "H.264";
        fd = ::open(path.c_str(), O_CREAT | O_TRUNC | O_RDWR, 0644);
        if (fd < 0) { fail("The file cannot be written: " + path); return; }
        out = AMediaMuxer_new(fd, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);
        if (!out) { fail("Android cannot begin this .mp4"); return; }
        // the two orders of the colours that phones take
        if (!begin(21) && !begin(19)) { fail("The encoder of this phone does not take " + std::to_string(w) + " x " + std::to_string(h) + ": choose a smaller size, or .avi"); return; }
        if (!o.sound.empty()) encodeSound();
    }
    bool frame(const uint8_t* rgba) override {
        if (!error.empty()) return false;
        toNv12(rgba, o.width, w, h, nv12);
        const ssize_t i = place();
        if (i < 0) return false;
        size_t room = 0;
        uint8_t* p = AMediaCodec_getInputBuffer(code, (size_t)i, &room);
        const size_t need = planes ? (size_t)stride * (size_t)rows + (size_t)(stride / 2) * (size_t)(rows / 2) * 2 : (size_t)stride * (size_t)rows + (size_t)stride * (size_t)(h / 2 - 1) + (size_t)w;
        if (!p || room < need) return fail("The encoder of this phone does not take this size");
        const uint8_t *y = nv12.data(), *c = y + (size_t)w * (size_t)h;
        for (int k = 0; k < h; k++) memcpy(p + (size_t)k * (size_t)stride, y + (size_t)k * (size_t)w, (size_t)w);
        uint8_t* q = p + (size_t)stride * (size_t)rows;
        if (!planes) for (int k = 0; k < h / 2; k++) memcpy(q + (size_t)k * (size_t)stride, c + (size_t)k * (size_t)w, (size_t)w);
        else {
            const size_t half = (size_t)stride / 2;
            uint8_t* v = q + half * (size_t)(rows / 2);
            for (int k = 0; k < h / 2; k++) for (int x = 0; x < w / 2; x++) { q[(size_t)k * half + (size_t)x] = c[(size_t)k * (size_t)w + (size_t)x * 2]; v[(size_t)k * half + (size_t)x] = c[(size_t)k * (size_t)w + (size_t)x * 2 + 1]; }
        }
        if (AMediaCodec_queueInputBuffer(code, (size_t)i, 0, std::min(need, room), at(n), 0) != AMEDIA_OK) return fail("The encoder of this phone failed");
        n++;
        return true;
    }
    std::string close() override {
        if (code && error.empty()) {
            const ssize_t i = place();
            if (i >= 0 && AMediaCodec_queueInputBuffer(code, (size_t)i, 0, 0, at(n), AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) == AMEDIA_OK) { if (take(true) && begun) soundTo((int64_t)at(n)); } else fail("The encoder of this phone failed");
        }
        if (code) { AMediaCodec_stop(code); AMediaCodec_delete(code); code = nullptr; }
        if (out) { if (begun && AMediaMuxer_stop(out) != AMEDIA_OK) fail("Finishing the video failed"); AMediaMuxer_delete(out); out = nullptr; }
        if (soundFormat) { AMediaFormat_delete(soundFormat); soundFormat = nullptr; }
        if (fd >= 0) { ::close(fd); fd = -1; }
        return error;
    }
    ~PhoneMp4() override { close(); }
};
#endif

#ifdef _WIN32
template <class T> struct Com { T* p = nullptr; ~Com() { if (p) p->Release(); } T* operator->() const { return p; } T** operator&() { if (p) { p->Release(); p = nullptr; } return &p; } operator T*() const { return p; } };

const GUID AV1 = {0x31305641, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};                       // MFVideoFormat_AV1, which older headers do not have
const GUID VIDEO_ENCODER = {0xf79eac7d, 0xe545, 0x4387, {0xbd, 0xee, 0xd6, 0x47, 0xd7, 0xbd, 0xe4, 0x2a}};             // MFT_CATEGORY_VIDEO_ENCODER

struct Mf {
    HMODULE plat = LoadLibraryW(L"mfplat.dll"), rw = LoadLibraryW(L"mfreadwrite.dll");
    template <class F> static F* get(HMODULE m, const char* n) { return m ? reinterpret_cast<F*>(reinterpret_cast<void*>(GetProcAddress(m, n))) : nullptr; }
    decltype(&MFStartup) startup = get<std::remove_pointer_t<decltype(&MFStartup)>>(plat, "MFStartup");
    decltype(&MFCreateMediaType) mediaType = get<std::remove_pointer_t<decltype(&MFCreateMediaType)>>(plat, "MFCreateMediaType");
    decltype(&MFCreateAttributes) attributes = get<std::remove_pointer_t<decltype(&MFCreateAttributes)>>(plat, "MFCreateAttributes");
    decltype(&MFCreateSample) sample = get<std::remove_pointer_t<decltype(&MFCreateSample)>>(plat, "MFCreateSample");
    decltype(&MFCreateMemoryBuffer) buffer = get<std::remove_pointer_t<decltype(&MFCreateMemoryBuffer)>>(plat, "MFCreateMemoryBuffer");
    decltype(&MFCreateSinkWriterFromURL) writer = get<std::remove_pointer_t<decltype(&MFCreateSinkWriterFromURL)>>(rw, "MFCreateSinkWriterFromURL");
    decltype(&MFTEnumEx) list = get<std::remove_pointer_t<decltype(&MFTEnumEx)>>(plat, "MFTEnumEx");
    bool ok = false;
    /** Is there an encoder, in the card or in Windows? */
    bool encodes(const GUID& what) const {
        if (!ok || !list) return false;
        MFT_REGISTER_TYPE_INFO to{MFMediaType_Video, what};
        IMFActivate** found = nullptr;
        UINT32 n = 0;
        const bool good = SUCCEEDED(list(VIDEO_ENCODER, MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_ASYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER, nullptr, &to, &found, &n)) && n > 0;
        for (UINT32 i = 0; i < n; i++) found[i]->Release();
        if (found) CoTaskMemFree(found);
        return good;
    }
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
    bool pictures = true;
    Mp4(const std::string& path, VideoOptions opt, bool withPictures = true) : o(std::move(opt)), w(o.width & ~1), h(o.height & ~1), pictures(withPictures) {
        by = o.codec == "h265" ? "H.265" : o.codec == "av1" ? "AV1" : "H.264";
        co = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        if (!mf().ok) { error = "This Windows has no Media Foundation (the editions N need the Media Feature Pack): choose .avi"; return; }
        Com<IMFAttributes> a;
        if (!check(mf().attributes(&a, 2), "Media Foundation")) return;
        a->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, o.encoder != 2);
        a->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
        if (!check(mf().writer(fs::u8path(path).wstring().c_str(), nullptr, a, &out), "Creating the file")) return;
        // the card's own encoder first; one that does not take this size is left out
        if (!types()) return;
        if (pictures) whose();
        check(out->BeginWriting(), "Beginning the video");
    }
    /** Which encoder Windows took: a card's own says whose it is. */
    void whose() {
        Com<IMFSinkWriterEx> x;
        const GUID IID = {0x588d72ab, 0x5bc1, 0x496a, {0x87, 0x14, 0xb7, 0x06, 0x17, 0x14, 0x1b, 0x25}};                       // IMFSinkWriterEx
        const GUID MAKER = {0x3aecb0cc, 0x035b, 0x4bcc, {0x81, 0x85, 0x2b, 0x8d, 0x55, 0x1e, 0xf3, 0xaf}};                     // MFT_ENUM_HARDWARE_VENDOR_ID_Attribute
        const GUID URL = {0x2fb866ac, 0xb078, 0x4942, {0xab, 0x6c, 0x00, 0x3d, 0x05, 0xcd, 0xa6, 0x74}};                       // MFT_ENUM_HARDWARE_URL_Attribute
        if (FAILED(out->QueryInterface(IID, reinterpret_cast<void**>(&x)))) return;
        for (DWORD i = 0; i < 8; i++) {
            GUID kind{};
            Com<IMFTransform> t;
            if (FAILED(x->GetTransformForStream(video, i, &kind, &t))) break;
            if (!IsEqualGUID(kind, VIDEO_ENCODER)) continue;
            Com<IMFAttributes> a;
            wchar_t id[64] = L"";
            UINT32 n = 0;
            if (FAILED(t->GetAttributes(&a))) { onCard = 0; break; }
            const bool maker = SUCCEEDED(a->GetString(MAKER, id, 64, &n)), url = SUCCEEDED(a->GetStringLength(URL, &n));
            onCard = maker || url;
            card = wcsstr(id, L"10DE") ? "NVIDIA" : wcsstr(id, L"1002") ? "AMD" : wcsstr(id, L"8086") ? "Intel" : "GPU";
            break;
        }
        if (onCard >= 0) by += std::string(", ") + (onCard ? card : "CPU");
    }
    int onCard = -1;                        // -1: Windows does not say
    const char* card = "GPU";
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
        if (pictures) {
        Com<IMFMediaType> to, from;
        if (!check(mf().mediaType(&to), "Media type") || !check(mf().mediaType(&from), "Media type")) return false;
        common(to);
        const bool hevc = o.codec == "h265", av1 = o.codec == "av1";
        to->SetGUID(MF_MT_SUBTYPE, hevc ? MFVideoFormat_HEVC : av1 ? AV1 : MFVideoFormat_H264);
        // bits for a pixel: 0.05 looks like the web, 0.35 like the original
        const double bits = 0.04 + 0.36 * std::pow(std::clamp(o.quality, 1, 100) / 100.0, 2);
        if (o.keys > 0) to->SetUINT32(MF_MT_MAX_KEYFRAME_SPACING, (UINT32)std::max(1.0, o.keys * o.fps));
        if (const double wish = bitsFor(o); wish > 0) to->SetUINT32(MF_MT_AVG_BITRATE, (UINT32)std::min(wish, 400e6));
        else to->SetUINT32(MF_MT_AVG_BITRATE, (UINT32)std::clamp(bits * (hevc ? 0.6 : av1 ? 0.5 : 1.0) * w * h * o.fps, 1e6, 240e6));
        if (!hevc && !av1) to->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
        if (!check(out->AddStream(to, &video), ("The encoder for " + by).c_str())) return false;
        common(from);
        from->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        from->SetUINT32(MF_MT_DEFAULT_STRIDE, (UINT32)w);
        if (!check(out->SetInputMediaType(video, from, nullptr), ("The encoder for " + by).c_str())) return false;
        }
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
            at->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, o.soundKbit < 112 ? 12000 : o.soundKbit < 144 ? 16000 : o.soundKbit < 176 ? 20000 : 24000);      // it knows only these four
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
        toNv12(rgba, o.width, w, h, nv12);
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
    /** The whole sound at once, for a file without pictures. */
    void hear() {
        for (size_t all = o.sound.size() / 2; heard < all && error.empty();) {
            const size_t to = std::min(all, heard + (size_t)o.rate);
            const auto time = [&](size_t s) { return (LONGLONG)((double)s * 1e7 / o.rate); };
            if (!write(audio, o.sound.data() + heard * 2, (to - heard) * 4, time(heard), time(to) - time(heard))) return;
            heard = to;
        }
    }
    std::string close() override {
        if (out.p && error.empty()) check(out->Finalize(), "Finishing the video");
        if (out.p) { out.p->Release(); out.p = nullptr; }
        if (co) { CoUninitialize(); co = false; }
        return error;
    }
    ~Mp4() override { close(); }
};
#endif

// ---------------------------------------------------------------- everything else: ffmpeg, a program of its own that gets the pictures through a pipe

#ifndef __ANDROID__
#ifdef _WIN32
/** ffmpeg.exe beside the program, in "ffmpeg" or "upscalers" there, or where Windows looks for programs. */
const std::wstring& ffmpegPath() {
    static const std::wstring found = [] {
        wchar_t me[MAX_PATH * 4] = L"";
        GetModuleFileNameW(nullptr, me, MAX_PATH * 4);
        std::error_code ec;
        for (const wchar_t* d : {L"ffmpeg.exe", L"ffmpeg/ffmpeg.exe", L"ffmpeg/bin/ffmpeg.exe"}) if (const fs::path p = fs::path(me).parent_path() / d; fs::exists(p, ec)) return p.wstring();
        wchar_t out[MAX_PATH * 4] = L"";
        return SearchPathW(nullptr, L"ffmpeg.exe", nullptr, MAX_PATH * 4, out, nullptr) ? std::wstring(out) : std::wstring();
    }();
    return found;
}
#endif
bool hasFfmpeg() {
#ifdef _WIN32
    return !ffmpegPath().empty();
#else
    static const bool there = system("ffmpeg -version > /dev/null 2>&1") == 0;
    return there;
#endif
}

/** Runs ffmpeg with these arguments and waits: did it end well? */
bool ffmpegWorks(const std::string& arguments) {
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE nothing = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = si.hStdOutput = si.hStdError = nothing;
    PROCESS_INFORMATION pi{};
    std::wstring line = L"\"" + ffmpegPath() + L"\" " + fs::u8path(arguments).wstring();
    const bool ok = CreateProcessW(ffmpegPath().c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (nothing != INVALID_HANDLE_VALUE) CloseHandle(nothing);
    if (!ok) return false;
    CloseHandle(pi.hThread);
    DWORD r = 1;
    if (WaitForSingleObject(pi.hProcess, 15000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &r); else TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hProcess);
    return r == 0;
#else
    return system(("ffmpeg " + arguments + " < /dev/null > /dev/null 2>&1").c_str()) == 0;
#endif
}

/** An encoder of a graphics card in ffmpeg. */
struct CardEncoder { std::string arguments, maker; bool surface = false; };
/** The first that really makes a picture of this size here: an ffmpeg knows them all, but the card and its driver decide. */
const CardEncoder* cardEncoder(const std::string& codec, int w, int h, int quality) {
    if (codec != "h264" && codec != "h265" && codec != "av1") return nullptr;
    static std::mutex lock;
    static std::map<std::string, CardEncoder> known;
    const std::lock_guard<std::mutex> l(lock);
    const std::string key = codec + " " + std::to_string(w) + "x" + std::to_string(h) + " " + std::to_string(quality);
    auto it = known.find(key);
    if (it == known.end()) {
        const std::string name = codec == "h265" ? "hevc" : codec, q = std::to_string((int)std::lround(codec == "av1" ? 58 - 0.40 * quality : 40 - 0.24 * quality)), tag = codec == "h265" ? " -tag:v hvc1" : "";
        const std::string rate = std::to_string((int)std::clamp((0.04 + 0.36 * std::pow(quality / 100.0, 2)) * (codec == "h265" ? 0.6 : codec == "av1" ? 0.5 : 1.0) * w * h * 30 / 1000, 1000.0, 240000.0)) + "k";
        const std::vector<CardEncoder> all = {
            {" -c:v " + name + "_nvenc -preset p5 -tune hq -rc vbr -cq " + q + " -b:v 0" + tag, "NVIDIA"},
#ifdef _WIN32
            {" -c:v " + name + "_amf -quality quality" + (codec == "av1" ? " -rc vbr_peak -b:v " + rate : " -rc cqp -qp_i " + q + " -qp_p " + q) + tag, "AMD"},
#else
            {" -c:v " + name + "_vaapi" + (codec == "av1" ? " -b:v " + rate : " -qp " + q) + tag, "VAAPI", true},
#endif
            {" -c:v " + name + "_qsv -preset slow -global_quality " + q + tag, "Intel"},
        };
        CardEncoder found;
        for (const CardEncoder& e : all) {
            const std::string size = std::to_string(w & ~1) + "x" + std::to_string(h & ~1);
            if (ffmpegWorks("-y -loglevel error" + std::string(e.surface ? " -vaapi_device /dev/dri/renderD128" : "") + " -f lavfi -i color=c=gray:s=" + size + ":r=30 -frames:v 3 -vf " + (e.surface ? "format=nv12,hwupload" : "format=nv12") + e.arguments + " -f null -")) { found = e; break; }
        }
        it = known.emplace(key, found).first;
    }
    return it->second.arguments.empty() ? nullptr : &it->second;
}

class Ffmpeg : public Video {
public:
    VideoOptions o;
    std::string sound;
#ifdef _WIN32
    HANDLE pipe = nullptr, process = nullptr;
    static std::string quoted(const std::string& s) { return "\"" + s + "\""; }        // the name of a file has no " in Windows
#else
    FILE* pipe = nullptr;
    static std::string quoted(const std::string& s) { std::string r = "'"; for (char c : s) if (c == '\'') r += "'\\''"; else r += c; return r + "'"; }
#endif
    Ffmpeg(const std::string& path, VideoOptions opt, bool onlySound = false) : o(std::move(opt)) {
        const std::string c = o.codec;
        const int q = std::clamp(o.quality, 1, 100), care = std::clamp(o.care, 0, 2);
        const std::string kbit = std::to_string(std::clamp(o.soundKbit, 32, 512)) + "k";
        const bool deep = o.deep && (c == "h265" || c == "av1");
        const CardEncoder* card = o.encoder == 2 || onlySound ? nullptr : cardEncoder(c, o.width, o.height, q);
        if (o.encoder == 1 && !card && !onlySound && (c == "h264" || c == "h265" || c == "av1")) { error = "The graphics card has no encoder for this: choose the processor"; return; }
        std::string cmd = std::string("ffmpeg -y -loglevel error") + (card && card->surface ? " -vaapi_device /dev/dri/renderD128" : "") + " -f rawvideo -pix_fmt rgba -s " + std::to_string(o.width) + "x" + std::to_string(o.height) + " -r " + std::to_string(o.fps) + " -i -";
        if (!o.sound.empty()) {
            sound = path + ".wav.part";
            std::ofstream f(fs::u8path(sound), std::ios::binary);
            f << wav(o.sound, o.rate);
            cmd += " -i " + quoted(sound) + (c == "prores" || c == "ffv1" ? " -c:a pcm_s16le" : c == "vp9" ? " -c:a libopus -b:a " + kbit : " -c:a aac -b:a " + kbit);
        }
        if (onlySound) {
            cmd = "ffmpeg -y -loglevel error -i " + quoted(sound) + " -c:a aac -b:a " + kbit + " " + quoted(path);
            start(cmd);
            return;
        }
        std::string pix = "yuv420p";
        if (card) { by = c == "h265" ? "H.265" : c == "av1" ? "AV1" : "H.264"; pix = std::string(deep ? "p010le" : "nv12") + (card->surface ? ",hwupload" : ""); cmd += card->arguments; }
        else if (c == "h265") { by = "H.265"; cmd += std::string(" -c:v libx265 -preset ") + (care == 0 ? "fast" : care == 1 ? "medium" : "slow") + " -tag:v hvc1 -x265-params log-level=error -crf " + std::to_string((int)std::lround(41 - 0.24 * q)); }
        else if (c == "av1") { by = "AV1"; cmd += std::string(" -c:v libsvtav1 -preset ") + (care == 0 ? "9" : care == 1 ? "6" : "4") + " -crf " + std::to_string((int)std::lround(60 - 0.42 * q)); }
        else if (c == "vp9") { by = "VP9"; cmd += " -c:v libvpx-vp9 -row-mt 1 -deadline good -cpu-used 3 -b:v 0 -crf " + std::to_string((int)std::lround(56 - 0.4 * q)); }
        else if (c == "prores") { by = "ProRes 422 HQ"; pix = "yuv422p10le"; cmd += " -c:v prores_ks -profile:v 3 -vendor apl0"; }
        else if (c == "ffv1") { by = "FFV1"; pix = "bgr0"; cmd += " -c:v ffv1 -level 3 -slices 16"; }
        else { by = "H.264"; cmd += std::string(" -c:v libx264 -preset ") + (care == 0 ? "fast" : care == 1 ? "medium" : "slow") + " -crf " + std::to_string((int)std::lround(38 - 0.24 * q)); }
        if (const double wish = bitsFor(o); wish > 0 && c != "prores" && c != "ffv1") {
            // the size decides and not the quality
            for (const char* k : {" -crf ", " -cq ", " -qp ", " -qp_i ", " -qp_p ", " -global_quality ", " -b:v ", " -rc ", " -tune "}) if (const size_t at = cmd.rfind(k); at != std::string::npos) cmd.erase(at, cmd.find(' ', at + strlen(k)) - at);
            const std::string k = std::to_string((long long)(wish / 1000)) + "k", twice = std::to_string((long long)(wish / 500)) + "k";
            cmd += " -b:v " + k + (c == "av1" && !card ? "" : " -maxrate " + twice + " -bufsize " + twice);
        }
        if (deep && !card) pix = "yuv420p10le";
        if (o.keys > 0 && c != "prores" && c != "ffv1") cmd += " -g " + std::to_string(std::max(1, (int)std::lround(o.keys * o.fps)));
        by += card ? ", " + card->maker + " (ffmpeg)" : ", CPU (ffmpeg)";
        if (c == "ffv1") cmd += " -pix_fmt bgr0";
        else cmd += " -vf " + quoted("scale=trunc(iw/2)*2:trunc(ih/2)*2:out_color_matrix=bt709:out_range=tv,format=" + pix) + " -colorspace bt709 -color_primaries bt709 -color_trc bt709";
        if (path.size() > 4 && path.substr(path.size() - 4) == ".mp4") cmd += " -movflags +faststart";
        cmd += " " + quoted(path);
        start(cmd);
    }
    void start(const std::string& cmd) {
#ifdef _WIN32
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        HANDLE in = nullptr, nothing = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
        if (!CreatePipe(&in, &pipe, &sa, 1 << 20)) { error = "ffmpeg does not start"; return; }
        SetHandleInformation(pipe, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW si{};
        si.cb = sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = in; si.hStdOutput = nothing; si.hStdError = nothing;
        PROCESS_INFORMATION pi{};
        std::wstring line = L"\"" + ffmpegPath() + L"\"" + fs::u8path(cmd.substr(6)).wstring();
        const bool ok = CreateProcessW(ffmpegPath().c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
        CloseHandle(in);
        if (nothing != INVALID_HANDLE_VALUE) CloseHandle(nothing);
        if (!ok) { error = "ffmpeg does not start"; return; }
        CloseHandle(pi.hThread);
        process = pi.hProcess;
#else
        pipe = popen(cmd.c_str(), "w");
        if (!pipe) error = "ffmpeg does not start";
#endif
    }
    bool frame(const uint8_t* rgba) override {
        if (!error.empty()) return false;
        size_t n = (size_t)o.width * (size_t)o.height * 4;
#ifdef _WIN32
        while (n) { DWORD did = 0; if (!pipe || !WriteFile(pipe, rgba, (DWORD)std::min<size_t>(n, 1 << 24), &did, nullptr) || !did) { error = "ffmpeg stopped"; return false; } rgba += did; n -= did; }
#else
        if (!pipe || fwrite(rgba, 1, n, pipe) != n) error = "ffmpeg stopped";
#endif
        return error.empty();
    }
    std::string close() override {
#ifdef _WIN32
        if (pipe) { CloseHandle(pipe); pipe = nullptr; }
        if (process) { WaitForSingleObject(process, INFINITE); DWORD r = 1; GetExitCodeProcess(process, &r); CloseHandle(process); process = nullptr; if (r && error.empty()) error = "ffmpeg could not make the file: this ffmpeg may lack the encoder"; }
#else
        if (pipe) { const int r = pclose(pipe); pipe = nullptr; if (r && error.empty()) error = "ffmpeg could not make the file: this ffmpeg may lack the encoder"; }
#endif
        std::error_code ec;
        if (!sound.empty()) { fs::remove(fs::u8path(sound), ec); sound.clear(); }
        return error;
    }
    ~Ffmpeg() override { close(); }
};
#endif

// ---------------------------------------------------------------- GIF

/** Every frame has the 256 colours that suit it best, and a fine pattern between them; at most 50 frames in a second, more is not shown by anybody. */
class Gif : public Video {
public:
    VideoOptions o;
    std::ofstream f;
    int64_t n = 0;
    long long told = 0;
    std::vector<uint8_t> px;
    std::string out;
    Gif(const std::string& path, VideoOptions opt) : o(std::move(opt)), f(fs::u8path(path), std::ios::binary) {
        by = "GIF";
        if (o.width > 65535 || o.height > 65535) { error = "This size cannot be written"; return; }
        std::string h = "GIF89a";
        const auto two = [&](int v) { h += (char)(v & 255); h += (char)(v >> 8 & 255); };
        two(o.width); two(o.height);
        h += (char)0x70; h += '\0'; h += '\0';
        h += std::string("\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00", 19);          // for ever
        f << h;
        if (!f) error = "Cannot write " + path;
    }
    bool frame(const uint8_t* rgba) override {
        if (!error.empty()) return false;
        const long long until = std::llround((double)++n * 100 / o.fps), wait = until - told;
        if (wait < 2) return true;
        told = until;
        static const int bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        px.resize((size_t)o.width * (size_t)o.height);
        // colours in 32 steps, counted; boxes of them are cut in two until there are 256 (Heckbert's median cut)
        struct Bin { uint32_t n = 0; uint64_t sum[3] = {}; };
        static thread_local std::vector<Bin> bins;
        bins.assign(32768, {});
        for (size_t i = 0; i < px.size(); i++) { const uint8_t* p = rgba + i * 4; Bin& b = bins[(size_t)(p[0] >> 3) << 10 | (size_t)(p[1] >> 3) << 5 | (size_t)(p[2] >> 3)]; b.n++; for (int k = 0; k < 3; k++) b.sum[k] += p[k]; }
        std::vector<int> used;
        for (int i = 0; i < 32768; i++) if (bins[(size_t)i].n) used.push_back(i);
        struct Box { size_t from, to; double worth; int axis; };
        const auto part = [](int bin, int axis) { return bin >> (10 - 5 * axis) & 31; };
        const auto box = [&](size_t from, size_t to) {
            Box b{from, to, 0, 0};
            for (int k = 0; k < 3; k++) {
                double n = 0, s = 0, q = 0;
                for (size_t i = from; i < to; i++) { const double c = part(used[i], k), w = bins[(size_t)used[i]].n; n += w; s += c * w; q += c * c * w; }
                const double v = (q - s * s / n) * (k == 1 ? 1.6 : k == 0 ? 1.1 : 0.7);
                if (v > b.worth) { b.worth = v; b.axis = k; }
            }
            return b;
        };
        std::vector<Box> all = {box(0, used.size())};
        while (all.size() < 256) {
            const auto it = std::max_element(all.begin(), all.end(), [](const Box& a, const Box& b) { return a.worth < b.worth; });
            if (it->worth <= 0) break;
            const Box b = *it;
            std::sort(used.begin() + (long)b.from, used.begin() + (long)b.to, [&](int x, int y) { const int p = part(x, b.axis), q = part(y, b.axis); return p != q ? p < q : x < y; });
            double n = 0, half = 0;
            for (size_t i = b.from; i < b.to; i++) n += bins[(size_t)used[i]].n;
            size_t cut = b.from;
            while (cut + 1 < b.to && half + bins[(size_t)used[cut]].n * 0.5 < n / 2) half += bins[(size_t)used[cut++]].n;
            cut = std::clamp(cut, b.from + 1, b.to - 1);
            *it = box(b.from, cut);
            all.push_back(box(cut, b.to));
        }
        std::string table(768, '\0');
        static thread_local std::vector<int16_t> which;
        which.assign(32768, -1);
        int colors[256][3] = {};
        for (size_t i = 0; i < all.size(); i++) {
            uint64_t n = 0, s[3] = {};
            for (size_t k = all[i].from; k < all[i].to; k++) { const Bin& b = bins[(size_t)used[k]]; n += b.n; for (int c = 0; c < 3; c++) s[c] += b.sum[c]; }
            for (int c = 0; c < 3; c++) { colors[i][c] = (int)(s[c] / std::max<uint64_t>(n, 1)); table[i * 3 + (size_t)c] = (char)colors[i][c]; }
        }
        for (int y = 0; y < o.height; y++) for (int x = 0; x < o.width; x++) {
            const uint8_t* p = rgba + ((size_t)y * (size_t)o.width + (size_t)x) * 4;
            const int d = bayer[(y & 3) * 4 + (x & 3)] - 7;
            const int q[3] = {std::clamp(p[0] + d, 0, 255), std::clamp(p[1] + d, 0, 255), std::clamp(p[2] + d, 0, 255)};
            int16_t& w = which[(size_t)(q[0] >> 3) << 10 | (size_t)(q[1] >> 3) << 5 | (size_t)(q[2] >> 3)];
            if (w < 0) {
                int best = INT_MAX;
                for (size_t i = 0; i < all.size(); i++) {
                    int e = 0;
                    static const int much[3] = {3, 6, 2};
                    for (int c = 0; c < 3; c++) { const int k = ((q[c] & 0xF8) | 4) - colors[i][c]; e += k * k * much[c]; }
                    if (e < best) { best = e; w = (int16_t)i; }
                }
            }
            px[(size_t)y * (size_t)o.width + (size_t)x] = (uint8_t)w;
        }
        out.clear();
        const auto two = [&](int v) { out += (char)(v & 255); out += (char)(v >> 8 & 255); };
        out += "\x21\xF9\x04"; out += (char)4; two((int)wait); out += '\0'; out += '\0';
        out += ','; two(0); two(0); two(o.width); two(o.height); out += (char)0x87; out += table;
        lzw();
        f << out;
        if (!f) error = "The disk is full, or the file cannot be written";
        return error.empty();
    }
    void lzw() {
        out += (char)8;
        std::string block;
        uint32_t bits = 0;
        int have = 0, size = 9, next = 258;
        const auto put = [&](int code) {
            bits |= (uint32_t)code << have; have += size;
            while (have >= 8) { block += (char)(bits & 255); bits >>= 8; have -= 8; if (block.size() == 255) { out += (char)255; out += block; block.clear(); } }
        };
        static thread_local std::vector<int16_t> child(4096 * 256);
        std::fill(child.begin(), child.end(), (int16_t)-1);
        put(256);
        int now = px[0];
        for (size_t i = 1; i < px.size(); i++) {
            int16_t& c = child[(size_t)now * 256 + px[i]];
            if (c >= 0) { now = c; continue; }
            put(now);
            if (next < 4096) { c = (int16_t)next++; if (next - 1 == 1 << size && size < 12) size++; }
            else { put(256); std::fill(child.begin(), child.end(), (int16_t)-1); size = 9; next = 258; }
            now = px[i];
        }
        put(now);
        put(257);
        if (have) block += (char)(bits & 255);
        if (!block.empty()) { out += (char)block.size(); out += block; }
        out += '\0';
    }
    std::string close() override { if (f.is_open()) { f << ';'; f.close(); if (!f && error.empty()) error = "The file could not be finished"; } return error; }
};

// ---------------------------------------------------------------- what the system has for this kind of file

std::unique_ptr<Video> encoder(const std::string& path, VideoOptions o) {
#ifdef __ANDROID__
    return std::make_unique<PhoneMp4>(path, std::move(o));
#else
#ifdef _WIN32
    const std::string c = o.codec;
    if (mf().ok && (c == "h264" || ((c == "h265" || c == "av1") && mf().encodes(c == "av1" ? AV1 : MFVideoFormat_HEVC)))) {
        std::unique_ptr<Video> v = std::make_unique<Mp4>(path, o);
        // a size that Windows does not take, or its slow way on the processor although the card could do it
        const bool slow = static_cast<Mp4&>(*v).onCard == 0 && v->error.empty() && o.encoder != 2;
        if (slow && o.encoder == 1 && !(hasFfmpeg() && cardEncoder(c, o.width, o.height, std::clamp(o.quality, 1, 100)))) v->error = "The graphics card has no encoder for this: choose the processor";
        if (hasFfmpeg() && (!v->error.empty() || (slow && cardEncoder(c, o.width, o.height, std::clamp(o.quality, 1, 100))))) { v.reset(); v = std::make_unique<Ffmpeg>(path, std::move(o)); }
        return v;
    }
#endif
    return std::make_unique<Ffmpeg>(path, std::move(o));
#endif
}

#ifndef __ANDROID__
/** A long .mp4 in short parts: when the work is interrupted, those that are finished stay, and the next try goes on behind them. At the end they are put together as they are. */
class Parts : public Video {
public:
    static constexpr int LENGTH = 120;
    VideoOptions o;
    std::string path, folder;
    std::vector<std::string> done;
    std::unique_ptr<Video> now;
    int n = 0, inNow = 0;                   // frames so far, and in the part that is being written
    static std::string folderOf(const std::string& path) { return path.substr(0, path.size() - 4) + ".parts"; }
    static std::string name(const std::string& folder, int first) { char t[24]; snprintf(t, sizeof t, "/%07d.mp4", first); return folder + t; }
    std::string writing() const { return folder + "/now.mp4"; }
    Parts(const std::string& file, VideoOptions opt) : o(std::move(opt)), path(file), folder(folderOf(file)) {
        std::error_code ec;
        fs::create_directories(fs::u8path(folder), ec);
        // asked now whether it works, and not after the first frame
        if (begin()) by = now->by;
    }
    bool begin() {
        VideoOptions p = o;
        p.sound.clear();
        now = encoder(writing(), std::move(p));
        inNow = 0;
        if (now->error.empty()) return true;
        error = now->error;
        now.reset();
        return false;
    }
    bool finish() {
        if (!now) return error.empty();
        const std::string e = now->close();
        now.reset();
        std::error_code ec;
        if (!inNow || !e.empty()) { fs::remove(fs::u8path(writing()), ec); if (inNow && error.empty()) error = e; return error.empty(); }
        const std::string to = name(folder, n - inNow + 1);
        fs::rename(fs::u8path(writing()), fs::u8path(to), ec);
        if (ec) { if (error.empty()) error = "Cannot write " + to; return false; }
        done.push_back(to);
        return true;
    }
    bool frame(const uint8_t* rgba) override {
        if (!error.empty() || (!now && !begin())) return false;
        if (!now->frame(rgba)) { error = now->error.empty() ? "The file cannot be written" : now->error; return false; }
        n++;
        return ++inNow < LENGTH || finish();
    }
    void skip() override {
        const std::string part = name(folder, n + 1);
        std::error_code ec;
        if (fs::exists(fs::u8path(part), ec)) done.push_back(part);
        n++;
    }
    std::string close() override {
        if (done.empty() && !now) return error;
        if (!finish() || n < o.frames) {                                               // interrupted: the parts stay
            std::error_code ec;
            if (done.empty()) fs::remove(fs::u8path(folder), ec);
            return error;
        }
        std::string sound;
        if (!o.sound.empty()) {
            sound = folder + "/sound.mp4";
            const std::string e = heard(sound);
            if (!e.empty()) return error = e;
        }
        error = joinMp4(done, sound, o.fps, path);
        if (error.empty()) forgetParts(path);
        done.clear();
        return error;
    }
    std::string heard(const std::string& to) {
#ifdef _WIN32
        if (mf().ok) { Mp4 m(to, o, false); m.hear(); if (const std::string e = m.close(); e.empty() || !hasFfmpeg()) return e; }
#endif
        return Ffmpeg(to, o, true).close();
    }
    ~Parts() override { close(); }
};
#endif

// ---------------------------------------------------------------- a thread of its own for the file: the graphics card goes on with the next frame

class Beside : public Video {
public:
    std::unique_ptr<Video> to;
    size_t bytes;
    std::deque<std::vector<uint8_t>> waiting, spare;
    std::mutex lock;
    std::condition_variable news;
    bool over = false;
    std::string end;
    std::thread work;
    Beside(std::unique_ptr<Video> v, size_t frame) : to(std::move(v)), bytes(frame) {
        by = to->by;
        work = std::thread([this] {
            for (;;) {
                std::vector<uint8_t> f;
                { std::unique_lock l(lock); news.wait(l, [&] { return over || !waiting.empty(); }); if (waiting.empty()) break; f = std::move(waiting.front()); waiting.pop_front(); }
                const bool ok = to->frame(f.data());
                std::lock_guard l(lock);
                if (!ok && end.empty()) end = to->error.empty() ? "The file cannot be written" : to->error;
                spare.push_back(std::move(f));
                news.notify_all();
            }
        });
    }
    bool frame(const uint8_t* rgba) override {
        std::unique_lock l(lock);
        news.wait(l, [&] { return waiting.size() < 3; });
        if (!end.empty()) { error = end; return false; }
        std::vector<uint8_t> f;
        if (!spare.empty()) { f = std::move(spare.front()); spare.pop_front(); }
        f.assign(rgba, rgba + bytes);
        waiting.push_back(std::move(f));
        news.notify_all();
        return true;
    }
    void skip() override { std::unique_lock l(lock); news.wait(l, [&] { return waiting.empty(); }); to->skip(); }        // only before the first frame
    std::string close() override {
        if (work.joinable()) { { std::lock_guard l(lock); over = true; } news.notify_all(); work.join(); const std::string e = to->close(); error = end.empty() ? e : end; }
        return error;
    }
    ~Beside() override { close(); }
};

}  // namespace

const std::vector<VideoKind>& videoKinds() {
    static const std::vector<VideoKind> all = {
        {"h264", ".mp4", "MP4 (H.264): small file, widest compatibility", true},
        {"h265", ".mp4", "MP4 (H.265, HEVC): about half the size, recommended for 4K", true},
        {"av1", ".mp4", "MP4 (AV1): smallest file, requires recent devices", true},
        {"vp9", ".webm", "WebM (VP9): for websites", true},
        {"prores", ".mov", "MOV (ProRes 422 HQ): for video editing", false},
        {"ffv1", ".mkv", "MKV (FFV1): lossless", false},
        {"gif", ".gif", "GIF: short loops without sound", false},
        {"avi", ".avi", "AVI (Motion JPEG): large file, no additional software required", true},
        {"png", ".png", "Image sequence (PNG) and WAV: for post-production", false},
        {"jpg", ".jpg", "Image sequence (JPEG) and WAV: smaller files, resumable", true},
        {"wav", ".wav", "WAV: audio only", false},
    };
    return all;
}

bool canVideo(const std::string& c) {
    if (c == "gif" || c == "avi" || c == "png" || c == "jpg" || c == "wav") return true;
#ifdef __ANDROID__
    static const bool h264 = PhoneMp4::can("h264"), h265 = PhoneMp4::can("h265");
    return c == "h264" ? h264 : c == "h265" && h265;
#else
#ifdef _WIN32
    if (c == "h264" && mf().ok) return true;
    if ((c == "h265" || c == "av1") && mf().encodes(c == "av1" ? AV1 : MFVideoFormat_HEVC)) return true;
#endif
    return hasFfmpeg();
#endif
}

std::string pictureName(const std::string& path, int n) {
    char t[16];
    snprintf(t, sizeof t, "_%04d", n);
    return path.substr(0, path.size() - 4) + t + path.substr(path.size() - 4);
}

int partsThere(const std::string& path, int frames) {
#ifdef __ANDROID__
    (void)path; (void)frames;
    return 0;
#else
    if (path.size() < 5 || !path.ends_with(".mp4")) return 0;
    const std::string folder = Parts::folderOf(path);
    std::error_code ec;
    int n = 0;
    while (n < frames) {
        const std::string part = Parts::name(folder, n + 1);
        const int more = fs::exists(fs::u8path(part), ec) ? mp4Frames(part) : 0;
        if (!more || more > frames - n) break;
        n += more;
    }
    return n;
#endif
}

void forgetParts(const std::string& path) {
#ifndef __ANDROID__
    if (path.size() < 5 || !path.ends_with(".mp4")) return;
    // only what this program has put there
    std::error_code ec;
    const fs::path folder = fs::u8path(Parts::folderOf(path));
    std::vector<fs::path> old;
    for (auto& e : fs::directory_iterator(folder, ec)) {
        const std::string n = e.path().filename().string();
        if (n == "now.mp4" || n == "sound.mp4" || n == "sound.mp4.wav.part" || (n.size() == 11 && n.ends_with(".mp4") && n.find_first_not_of("0123456789") == 7)) old.push_back(e.path());
    }
    for (const fs::path& p : old) fs::remove(p, ec);
    fs::remove(folder, ec);
#endif
}

bool inParts(const std::string& path, int frames) {
#ifdef __ANDROID__
    (void)path; (void)frames;
    return false;
#else
    return path.ends_with(".mp4") && frames > Parts::LENGTH;
#endif
}

bool canMp4() { return canVideo("h264"); }

std::unique_ptr<Video> openVideo(const std::string& path, VideoOptions o, std::string& err) {
    err.clear();
    const size_t dot = path.find_last_of('.');
    std::string end = dot == std::string::npos ? "" : path.substr(dot);
    for (char& c : end) c = (char)std::tolower((unsigned char)c);
    if (o.width < 2 || o.height < 2 || o.width > 16384 || o.height > 16384 || !(o.fps > 0)) { err = "This size cannot be written"; return nullptr; }
    std::error_code ec;
    if (const fs::path dir = fs::u8path(path).parent_path(); !dir.empty()) fs::create_directories(dir, ec);
    if (o.codec.empty() || end != std::string([&] { for (const VideoKind& k : videoKinds()) if (o.codec == k.codec) return k.end; return ""; }())) {
        o.codec.clear();
        for (const VideoKind& k : videoKinds()) if (o.codec.empty() && end == k.end) o.codec = k.codec;
    }
    if (o.codec.empty()) { err = "A film is .mp4, .mov, .webm, .mkv, .gif, .avi, .wav (its sound), or .png and .jpg (a picture for every frame)"; return nullptr; }
    const std::string c = o.codec;
    if (!canVideo(c)) { err = c == "h264" || c == "h265" || c == "av1" ? "This system has no encoder for this .mp4: put ffmpeg beside the program, or choose .avi" : "This kind of file needs ffmpeg: install it, or put it beside the program"; return nullptr; }
    const size_t bytes = (size_t)o.width * (size_t)o.height * 4;
    std::unique_ptr<Video> v;
    if (c == "avi") v = std::make_unique<Avi>(path, std::move(o));
    else if (c == "wav") v = std::make_unique<OnlySound>(path, o);
    else if (c == "png" || c == "jpg") v = std::make_unique<Pictures>(path, std::move(o));
    else if (c == "gif") v = std::make_unique<Gif>(path, std::move(o));
    else {
#ifndef __ANDROID__
        if (o.frames > Parts::LENGTH && end == ".mp4") v = std::make_unique<Parts>(path, std::move(o)); else
#endif
        v = encoder(path, std::move(o));
    }
    if (!v->error.empty()) { err = v->error; return nullptr; }
    return std::make_unique<Beside>(std::move(v), bytes);
}

}  // namespace vxe
