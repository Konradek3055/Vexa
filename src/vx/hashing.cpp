// hashlib for VX: SHA-1, SHA-2, SHA-3, SHAKE, BLAKE2, MD5 (pure computation, available in every profile).
// The Python-style objects (update / digest / hexdigest) are written in VX on top of __hash_bytes(name, data).
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>

#include "vx.h"

namespace vx {

namespace {

uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
uint32_t rotl(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

std::string pad(const std::string& m, bool bigEndian) {
    std::string d = m;
    uint64_t bits = (uint64_t)m.size() * 8;
    d += (char)0x80;
    while (d.size() % 64 != 56) d += '\0';
    for (int i = 0; i < 8; i++) d += (char)(bigEndian ? (bits >> (56 - 8 * i)) : (bits >> (8 * i)));
    return d;
}

std::string sha256(const std::string& m, size_t size = 32) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
        0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
        0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    if (size == 28) { const uint32_t g[8] = {0xc1059ed8, 0x367cd507, 0x3070dd17, 0xf70e5939, 0xffc00b31, 0x68581511, 0x64f98fa7, 0xbefa4fa4}; std::copy(g, g + 8, h); }
    std::string d = pad(m, true);
    for (size_t off = 0; off < d.size(); off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)(unsigned char)d[off + 4 * i] << 24 | (uint32_t)(unsigned char)d[off + 4 * i + 1] << 16 | (uint32_t)(unsigned char)d[off + 4 * i + 2] << 8 | (unsigned char)d[off + 4 * i + 3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3), s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], dd = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25), ch = (e & f) ^ (~e & g), t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22), mj = (a & b) ^ (a & c) ^ (b & c), t2 = S0 + mj;
            hh = g; g = f; f = e; e = dd + t1; dd = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += dd; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    std::string out;
    for (uint32_t x : h) for (int i = 3; i >= 0; i--) out += (char)(x >> (8 * i));
    out.resize(size);
    return out;
}

std::string sha1(const std::string& m) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    std::string d = pad(m, true);
    for (size_t off = 0; off < d.size(); off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)(unsigned char)d[off + 4 * i] << 24 | (uint32_t)(unsigned char)d[off + 4 * i + 1] << 16 | (uint32_t)(unsigned char)d[off + 4 * i + 2] << 8 | (unsigned char)d[off + 4 * i + 3];
        for (int i = 16; i < 80; i++) w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], dd = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & dd); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ dd; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & dd) | (c & dd); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ dd; k = 0xCA62C1D6; }
            uint32_t t = rotl(a, 5) + f + e + k + w[i];
            e = dd; dd = c; c = rotl(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += dd; h[4] += e;
    }
    std::string out;
    for (uint32_t x : h) for (int i = 3; i >= 0; i--) out += (char)(x >> (8 * i));
    return out;
}

std::string md5(const std::string& m) {
    static const uint32_t K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
        0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
        0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
        0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
    static const int R[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
                              4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
    uint32_t h[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
    std::string d = pad(m, false);
    for (size_t off = 0; off < d.size(); off += 64) {
        uint32_t w[16];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)(unsigned char)d[off + 4 * i] | (uint32_t)(unsigned char)d[off + 4 * i + 1] << 8 | (uint32_t)(unsigned char)d[off + 4 * i + 2] << 16 | (uint32_t)(unsigned char)d[off + 4 * i + 3] << 24;
        uint32_t a = h[0], b = h[1], c = h[2], dd = h[3];
        for (int i = 0; i < 64; i++) {
            uint32_t f; int g;
            if (i < 16) { f = (b & c) | (~b & dd); g = i; }
            else if (i < 32) { f = (dd & b) | (~dd & c); g = (5 * i + 1) % 16; }
            else if (i < 48) { f = b ^ c ^ dd; g = (3 * i + 5) % 16; }
            else { f = c ^ (b | ~dd); g = (7 * i) % 16; }
            uint32_t t = dd; dd = c; c = b;
            b = b + rotl(a + f + K[i] + w[g], R[i]);
            a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += dd;
    }
    std::string out;
    for (uint32_t x : h) for (int i = 0; i < 4; i++) out += (char)(x >> (8 * i));
    return out;
}

uint64_t rotr64(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }
/** SHA-512 (size 64) and SHA-384 (size 48). The constants are the first bits of the fractional parts of roots of primes. */
std::string sha512(const std::string& d, size_t size) {
    static const uint64_t K[80] = {
        0x428a2f98d728ae22, 0x7137449123ef65cd, 0xb5c0fbcfec4d3b2f, 0xe9b5dba58189dbbc, 0x3956c25bf348b538, 0x59f111f1b605d019, 0x923f82a4af194f9b, 0xab1c5ed5da6d8118, 0xd807aa98a3030242, 0x12835b0145706fbe,
        0x243185be4ee4b28c, 0x550c7dc3d5ffb4e2, 0x72be5d74f27b896f, 0x80deb1fe3b1696b1, 0x9bdc06a725c71235, 0xc19bf174cf692694, 0xe49b69c19ef14ad2, 0xefbe4786384f25e3, 0x0fc19dc68b8cd5b5, 0x240ca1cc77ac9c65,
        0x2de92c6f592b0275, 0x4a7484aa6ea6e483, 0x5cb0a9dcbd41fbd4, 0x76f988da831153b5, 0x983e5152ee66dfab, 0xa831c66d2db43210, 0xb00327c898fb213f, 0xbf597fc7beef0ee4, 0xc6e00bf33da88fc2, 0xd5a79147930aa725,
        0x06ca6351e003826f, 0x142929670a0e6e70, 0x27b70a8546d22ffc, 0x2e1b21385c26c926, 0x4d2c6dfc5ac42aed, 0x53380d139d95b3df, 0x650a73548baf63de, 0x766a0abb3c77b2a8, 0x81c2c92e47edaee6, 0x92722c851482353b,
        0xa2bfe8a14cf10364, 0xa81a664bbc423001, 0xc24b8b70d0f89791, 0xc76c51a30654be30, 0xd192e819d6ef5218, 0xd69906245565a910, 0xf40e35855771202a, 0x106aa07032bbd1b8, 0x19a4c116b8d2d0c8, 0x1e376c085141ab53,
        0x2748774cdf8eeb99, 0x34b0bcb5e19b48a8, 0x391c0cb3c5c95a63, 0x4ed8aa4ae3418acb, 0x5b9cca4f7763e373, 0x682e6ff3d6b2b8a3, 0x748f82ee5defb2fc, 0x78a5636f43172f60, 0x84c87814a1f0ab72, 0x8cc702081a6439ec,
        0x90befffa23631e28, 0xa4506cebde82bde9, 0xbef9a3f7b2c67915, 0xc67178f2e372532b, 0xca273eceea26619c, 0xd186b8c721c0c207, 0xeada7dd6cde0eb1e, 0xf57d4f7fee6ed178, 0x06f067aa72176fba, 0x0a637dc5a2c898a6,
        0x113f9804bef90dae, 0x1b710b35131c471b, 0x28db77f523047d84, 0x32caab7b40c72493, 0x3c9ebe0a15c9bebc, 0x431d67c49c100d4c, 0x4cc5d4becb3e42b6, 0x597f299cfc657e2a, 0x5fcb6fab3ad6faec, 0x6c44198c4a475817};
    uint64_t h[8] = {0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1, 0x510e527fade682d1, 0x9b05688c2b3e6c1f, 0x1f83d9abfb41bd6b, 0x5be0cd19137e2179};
    if (size == 48) { const uint64_t g[8] = {0xcbbb9d5dc1059ed8, 0x629a292a367cd507, 0x9159015a3070dd17, 0x152fecd8f70e5939, 0x67332667ffc00b31, 0x8eb44a8768581511, 0xdb0c2e0d64f98fa7, 0x47b5481dbefa4fa4}; std::copy(g, g + 8, h); }
    std::string m = d;
    m += (char)0x80;
    while (m.size() % 128 != 112) m += '\0';
    m.append(8, '\0');                         // the length has 128 bits
    for (int i = 7; i >= 0; i--) m += (char)(((uint64_t)d.size() * 8) >> (8 * i));
    for (size_t at = 0; at < m.size(); at += 128) {
        uint64_t w[80];
        for (int i = 0; i < 16; i++) { w[i] = 0; for (int k = 0; k < 8; k++) w[i] = w[i] << 8 | (unsigned char)m[at + (size_t)(i * 8 + k)]; }
        for (int i = 16; i < 80; i++) w[i] = w[i - 16] + (rotr64(w[i - 15], 1) ^ rotr64(w[i - 15], 8) ^ (w[i - 15] >> 7)) + w[i - 7] + (rotr64(w[i - 2], 19) ^ rotr64(w[i - 2], 61) ^ (w[i - 2] >> 6));
        uint64_t v[8];
        std::copy(h, h + 8, v);
        for (int i = 0; i < 80; i++) {
            const uint64_t a = v[7] + (rotr64(v[4], 14) ^ rotr64(v[4], 18) ^ rotr64(v[4], 41)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
            const uint64_t b = (rotr64(v[0], 28) ^ rotr64(v[0], 34) ^ rotr64(v[0], 39)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            for (int k = 7; k > 0; k--) v[k] = v[k - 1];
            v[4] += a;
            v[0] = a + b;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    std::string out;
    for (uint64_t x : h) for (int i = 7; i >= 0; i--) out += (char)(x >> (8 * i));
    out.resize(size);
    return out;
}

uint64_t rotl64(uint64_t x, int n) { return n ? (x << n) | (x >> (64 - n)) : x; }
/** Keccak sponge (FIPS 202). `suffix`: 6 = SHA-3, 0x1f = SHAKE. */
std::string keccak(const std::string& d, size_t rate, unsigned char suffix, size_t size) {
    uint64_t s[25] = {};
    auto permute = [&] {
        uint8_t lfsr = 1;
        for (int round = 0; round < 24; round++) {
            uint64_t c[5];
            for (int x = 0; x < 5; x++) c[x] = s[x] ^ s[x + 5] ^ s[x + 10] ^ s[x + 15] ^ s[x + 20];
            for (int x = 0; x < 5; x++) { const uint64_t t = c[(x + 4) % 5] ^ rotl64(c[(x + 1) % 5], 1); for (int y = 0; y < 25; y += 5) s[x + y] ^= t; }
            int x = 1, y = 0;                           // rho and pi: walk over the lanes
            uint64_t cur = s[1];
            for (int t = 0; t < 24; t++) {
                const int ny = (2 * x + 3 * y) % 5;
                x = y; y = ny;
                std::swap(cur, s[x + 5 * y]);
                s[x + 5 * y] = rotl64(s[x + 5 * y], (t + 1) * (t + 2) / 2 % 64);
            }
            for (int r = 0; r < 25; r += 5) {           // chi
                uint64_t row[5];
                std::copy(s + r, s + r + 5, row);
                for (int k = 0; k < 5; k++) s[r + k] = row[k] ^ (~row[(k + 1) % 5] & row[(k + 2) % 5]);
            }
            for (int j = 0; j < 7; j++) {               // iota: bits of a shift register
                if (lfsr & 1) s[0] ^= 1ull << ((1 << j) - 1);
                lfsr = (uint8_t)(lfsr << 1 ^ (lfsr >> 7) * 0x71);
            }
        }
    };
    auto feed = [&](size_t i, unsigned char c) { s[i / 8] ^= (uint64_t)c << (8 * (i % 8)); };
    size_t at = 0;
    for (; d.size() - at >= rate; at += rate) { for (size_t i = 0; i < rate; i++) feed(i, (unsigned char)d[at + i]); permute(); }
    for (size_t i = 0; at + i < d.size(); i++) feed(i, (unsigned char)d[at + i]);
    feed(d.size() - at, suffix);
    feed(rate - 1, 0x80);
    std::string out;
    while (true) {
        permute();
        for (size_t i = 0; i < rate; i++) { if (out.size() == size) return out; out += (char)(s[i / 8] >> (8 * (i % 8))); }
    }
}

/** BLAKE2 (RFC 7693) with 64-bit (b) or 32-bit (s) words. `param` is the parameter block, `d` begins with the padded key if there is one. */
template <class W> std::string blake2(const std::string& d, const std::string& param, bool lastNode) {
    constexpr bool B = sizeof(W) == 8;
    constexpr size_t BLOCK = 16 * sizeof(W);
    static const uint64_t IVB[8] = {0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1, 0x510e527fade682d1, 0x9b05688c2b3e6c1f, 0x1f83d9abfb41bd6b, 0x5be0cd19137e2179};
    static const uint8_t SIGMA[10][16] = {{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}, {14, 10, 4, 8, 9, 15, 13, 6, 1, 12, 0, 2, 11, 7, 5, 3}, {11, 8, 12, 0, 5, 2, 15, 13, 10, 14, 3, 6, 7, 1, 9, 4},
        {7, 9, 3, 1, 13, 12, 11, 14, 2, 6, 5, 10, 4, 0, 15, 8}, {9, 0, 5, 7, 2, 4, 10, 15, 14, 1, 11, 12, 6, 8, 3, 13}, {2, 12, 6, 10, 0, 11, 8, 3, 4, 13, 7, 5, 15, 14, 1, 9},
        {12, 5, 1, 15, 14, 13, 4, 10, 0, 7, 6, 3, 9, 2, 8, 11}, {13, 11, 7, 14, 12, 1, 3, 9, 5, 0, 15, 4, 8, 6, 2, 10}, {6, 15, 14, 9, 11, 3, 0, 8, 12, 2, 13, 7, 1, 4, 10, 5}, {10, 2, 8, 4, 7, 6, 1, 5, 15, 11, 9, 14, 3, 12, 13, 0}};
    auto word = [](const std::string& s, size_t at) { W w = 0; for (size_t k = 0; k < sizeof(W) && at + k < s.size(); k++) w |= (W)(unsigned char)s[at + k] << (8 * k); return w; };
    auto iv = [](int i) { return B ? (W)IVB[i] : (W)(IVB[i] >> 32); };
    auto rot = [](W x, int n) { return (W)((x >> n) | (x << (8 * sizeof(W) - n))); };
    W h[8];
    for (int i = 0; i < 8; i++) h[i] = iv(i) ^ word(param, (size_t)i * sizeof(W));
    size_t at = 0;
    while (true) {
        const bool last = d.size() - at <= BLOCK;
        const uint64_t count = last ? d.size() : at + BLOCK;
        W m[16], v[16];
        for (int i = 0; i < 16; i++) m[i] = word(d, at + (size_t)i * sizeof(W));
        for (int i = 0; i < 8; i++) { v[i] = h[i]; v[i + 8] = iv(i); }
        v[12] ^= (W)count;
        if (!B) v[13] ^= (W)(count >> 32);
        if (last) { v[14] = ~v[14]; if (lastNode) v[15] = ~v[15]; }
        for (int r = 0; r < (B ? 12 : 10); r++) {
            const uint8_t* s = SIGMA[r % 10];
            auto g = [&](int a, int b, int c, int e, int i) {
                v[a] += v[b] + m[s[2 * i]]; v[e] = rot(v[e] ^ v[a], B ? 32 : 16); v[c] += v[e]; v[b] = rot(v[b] ^ v[c], B ? 24 : 12);
                v[a] += v[b] + m[s[2 * i + 1]]; v[e] = rot(v[e] ^ v[a], B ? 16 : 8); v[c] += v[e]; v[b] = rot(v[b] ^ v[c], B ? 63 : 7);
            };
            g(0, 4, 8, 12, 0); g(1, 5, 9, 13, 1); g(2, 6, 10, 14, 2); g(3, 7, 11, 15, 3); g(0, 5, 10, 15, 4); g(1, 6, 11, 12, 5); g(2, 7, 8, 13, 6); g(3, 4, 9, 14, 7);
        }
        for (int i = 0; i < 8; i++) h[i] ^= v[i] ^ v[i + 8];
        if (last) break;
        at += BLOCK;
    }
    std::string out;
    for (W x : h) for (size_t k = 0; k < sizeof(W); k++) out += (char)(x >> (8 * k));
    out.resize(std::min<size_t>(out.size(), param.empty() ? out.size() : (unsigned char)param[0]));
    return out;
}

/** scrypt (RFC 7914) without the PBKDF2 steps around it: mixes one block of 128 r bytes. */
void scryptMix(std::string& block, size_t n, size_t r) {
    const size_t words = 32 * r;
    std::vector<uint32_t> x(words), y(words), v(words * n);
    for (size_t i = 0; i < words; i++) x[i] = (uint32_t)(unsigned char)block[4 * i] | (uint32_t)(unsigned char)block[4 * i + 1] << 8 | (uint32_t)(unsigned char)block[4 * i + 2] << 16 | (uint32_t)(unsigned char)block[4 * i + 3] << 24;
    auto mix = [&] {
        uint32_t t[16];
        std::copy(x.end() - 16, x.end(), t);
        for (size_t b = 0; b < 2 * r; b++) {
            for (int i = 0; i < 16; i++) t[i] ^= x[b * 16 + (size_t)i];
            uint32_t s[16];
            std::copy(t, t + 16, s);
            auto q = [&](int a, int b, int c, int d) { s[b] ^= rotl(s[a] + s[d], 7); s[c] ^= rotl(s[b] + s[a], 9); s[d] ^= rotl(s[c] + s[b], 13); s[a] ^= rotl(s[d] + s[c], 18); };       // Salsa20
            for (int i = 0; i < 4; i++) { q(0, 4, 8, 12); q(5, 9, 13, 1); q(10, 14, 2, 6); q(15, 3, 7, 11); q(0, 1, 2, 3); q(5, 6, 7, 4); q(10, 11, 8, 9); q(15, 12, 13, 14); }
            for (int i = 0; i < 16; i++) t[i] += s[i];
            std::copy(t, t + 16, y.begin() + (ptrdiff_t)((b / 2 + (b % 2) * r) * 16));
        }
        x.swap(y);
    };
    for (size_t i = 0; i < n; i++) { std::copy(x.begin(), x.end(), v.begin() + (ptrdiff_t)(i * words)); mix(); }
    for (size_t i = 0; i < n; i++) {
        const size_t j = x[words - 16] & (n - 1);
        for (size_t k = 0; k < words; k++) x[k] ^= v[j * words + k];
        mix();
    }
    for (size_t i = 0; i < words; i++) for (int k = 0; k < 4; k++) block[4 * i + (size_t)k] = (char)(x[i] >> (8 * k));
}

}  // namespace
std::string sha256Of(const std::string& s) { return sha256(s); }
std::string sha1Of(const std::string& s) { return sha1(s); }

void VM::installHashNatives() {
    // __hash_more(name, data, size, param, last): the hashes with options
    defineNative("__hash_more", [](VM& vm, int argc, Value* a, const KwArgs*) {
        auto text = [&](int i, OT t) { return i < argc && a[i].isObj() && a[i].o()->type == t; };
        if (argc != 5 || !text(0, OT::Str) || !text(1, OT::Bytes) || !text(3, OT::Bytes)) vm.fail("TypeError", "hash: expected bytes");
        const std::string& n = arg<ObjStr>(a[0])->s;
        const std::string &d = arg<ObjBytes>(a[1])->data, &param = arg<ObjBytes>(a[3])->data;
        const int64_t size = vm.intArg(a[2], "size");
        if (size < 0 || (uint64_t)size > vm.limits.maxString) vm.fail("ValueError", "invalid digest size");
        vm.budget((int64_t)(d.size() + (size_t)size) / 16 + 1);
        if (n == "sha3") { if (size != 28 && size != 32 && size != 48 && size != 64) vm.fail("ValueError", "invalid digest size"); return vm.bytes(keccak(d, 200 - 2 * (size_t)size, 6, (size_t)size)); }
        if (n == "shake_128" || n == "shake_256") return vm.bytes(keccak(d, n == "shake_128" ? 168 : 136, 0x1f, (size_t)size));
        if (n == "blake2b") return vm.bytes(blake2<uint64_t>(d, param, vm.truthy(a[4])));
        if (n == "blake2s") return vm.bytes(blake2<uint32_t>(d, param, vm.truthy(a[4])));
        if (n == "scrypt") {                // size = n, param = r as text
            const size_t r = std::strtoul(param.c_str(), nullptr, 10), N = (size_t)size;
            if (!r || r > 1u << 20 || N < 2 || N > 1u << 24 || (N & (N - 1)) || d.size() % (128 * r) || 128 * r * N > vm.limits.maxStringBytes / 2) vm.fail("ValueError", "invalid scrypt parameters");
            vm.budget((int64_t)(128 * r * N * std::max<size_t>(1, d.size() / (128 * r)) / 4));
            std::string out;
            for (size_t at = 0; at < d.size(); at += 128 * r) { std::string b = d.substr(at, 128 * r); scryptMix(b, N, r); out += b; }
            return vm.bytes(out);
        }
        vm.fail("ValueError", "unsupported hash type " + n);
    });
    // __pbkdf2(hash, password, salt, iterations, dklen)
    defineNative("__pbkdf2", [](VM& vm, int argc, Value* a, const KwArgs*) {
        auto text = [&](int i, OT t) { return i < argc && a[i].isObj() && a[i].o()->type == t; };
        if (argc != 5 || !text(0, OT::Str) || !text(1, OT::Bytes) || !text(2, OT::Bytes)) vm.fail("TypeError", "pbkdf2: expected bytes");
        const std::string n = arg<ObjStr>(a[0])->s, salt = arg<ObjBytes>(a[2])->data;
        std::string key = arg<ObjBytes>(a[1])->data;
        const int64_t rounds = vm.intArg(a[3], "iterations"), len = vm.intArg(a[4], "dklen");
        if (rounds < 1) vm.fail("ValueError", "iteration value must be great than 0.");
        if (len < 1 || (uint64_t)len > vm.limits.maxString) vm.fail("ValueError", "key length must be greater than 0.");
        std::string (*h)(const std::string&) = n == "sha256" ? +[](const std::string& s) { return sha256(s); } : n == "sha224" ? +[](const std::string& s) { return sha256(s, 28); } : n == "sha512" ? +[](const std::string& s) { return sha512(s, 64); }
            : n == "sha384" ? +[](const std::string& s) { return sha512(s, 48); } : n == "sha1" ? sha1 : n == "md5" ? md5 : nullptr;
        if (!h) vm.fail("ValueError", "unsupported hash type " + n);
        const size_t block = n == "sha512" || n == "sha384" ? 128 : 64;
        if (key.size() > block) key = h(key);
        key.resize(block, '\0');
        std::string in = key, outer = key;
        for (char& c : in) c = (char)(c ^ 0x36);
        for (char& c : outer) c = (char)(c ^ 0x5c);
        auto mac = [&](const std::string& m) { return h(outer + h(in + m)); };
        std::string out;
        for (uint32_t i = 1; (int64_t)out.size() < len; i++) {
            std::string u = mac(salt + std::string{(char)(i >> 24), (char)(i >> 16), (char)(i >> 8), (char)i}), t = u;
            for (int64_t k = 1; k < rounds; k++) { if (k % 64 == 0) vm.budget(64 * 40); u = mac(u); for (size_t j = 0; j < t.size(); j++) t[j] = (char)(t[j] ^ u[j]); }
            out += t;
        }
        out.resize((size_t)len);
        return vm.bytes(out);
    });
    defineNative("__hash_bytes", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 2 || !a[1].isObj() || a[1].o()->type != OT::Bytes || !a[0].isObj() || a[0].o()->type != OT::Str) vm.fail("TypeError", "hash: expected bytes");
        const std::string& n = arg<ObjStr>(a[0])->s;
        const std::string& d = arg<ObjBytes>(a[1])->data;
        vm.budget((int64_t)d.size() / 16 + 1);
        if (n == "sha256") return vm.bytes(sha256(d));
        if (n == "sha224") return vm.bytes(sha256(d, 28));
        if (n == "sha512") return vm.bytes(sha512(d, 64));
        if (n == "sha384") return vm.bytes(sha512(d, 48));
        if (n == "sha1") return vm.bytes(sha1(d));
        if (n == "md5") return vm.bytes(md5(d));
        vm.fail("ValueError", "unsupported hash type " + n);
    });
}

}  // namespace vx
