// Keys of users for finished games: RSA, and the files in which others keep their keys (PEM, PKCS #12: .p12, .pfx and the .jks and .keystore of Android Studio since 2017).
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

#include "sign.h"

namespace vx { std::string sha1Of(const std::string& s); }

namespace vxe::sign {

namespace {

using Big = std::vector<uint32_t>;                          // the lowest word first

Big big(const std::string& s) { Big b((s.size() + 3) / 4); for (size_t i = 0; i < s.size(); i++) b[(s.size() - 1 - i) / 4] |= (uint32_t)(uint8_t)s[i] << ((s.size() - 1 - i) % 4 * 8); while (b.size() > 1 && !b.back()) b.pop_back(); return b; }
std::string text(const Big& b, size_t n) { std::string s(n, 0); for (size_t i = 0; i < n; i++) { const size_t k = n - 1 - i; if (k / 4 < b.size()) s[i] = (char)(b[k / 4] >> (k % 4 * 8)); } return s; }
bool none(const Big& a) { return std::all_of(a.begin(), a.end(), [](uint32_t x) { return !x; }); }
int compare(const Big& a, const Big& b) { for (size_t i = std::max(a.size(), b.size()); i--;) { const uint32_t x = i < a.size() ? a[i] : 0, y = i < b.size() ? b[i] : 0; if (x != y) return x < y ? -1 : 1; } return 0; }
void take(Big& a, const Big& b) { int64_t c = 0; for (size_t i = 0; i < a.size(); i++) { c += (int64_t)a[i] - (i < b.size() ? b[i] : 0); a[i] = (uint32_t)c; c >>= 32; } }
Big product(const Big& a, const Big& b) { Big r(a.size() + b.size()); for (size_t i = 0; i < a.size(); i++) { uint64_t c = 0; for (size_t j = 0; j < b.size(); j++) { c += (uint64_t)a[i] * b[j] + r[i + j]; r[i + j] = (uint32_t)c; c >>= 32; } r[i + b.size()] = (uint32_t)c; } while (r.size() > 1 && !r.back()) r.pop_back(); return r; }
uint32_t rest(const Big& a, uint32_t m) { uint64_t r = 0; for (size_t i = a.size(); i--;) r = (r << 32 | a[i]) % m; return (uint32_t)r; }
size_t bits(const Big& a) { for (size_t i = a.size() * 32; i--;) if (a[i / 32] >> (i % 32) & 1) return i + 1; return 0; }

/** a^e mod m, m odd, after Montgomery. */
Big power(const Big& a, const Big& e, const Big& m) {
    const size_t n = m.size();
    uint32_t inv = 1;
    for (int i = 0; i < 5; i++) inv *= 2 - m[0] * inv;
    inv = ~inv + 1;
    const auto times = [&](const Big& x, const Big& y) {
        Big t(n + 2);
        for (size_t i = 0; i < n; i++) {
            uint64_t c = 0;
            for (size_t j = 0; j < n; j++) { c += (uint64_t)x[i] * y[j] + t[j]; t[j] = (uint32_t)c; c >>= 32; }
            c += t[n]; t[n] = (uint32_t)c; t[n + 1] = (uint32_t)(c >> 32);
            const uint32_t q = t[0] * inv;
            c = ((uint64_t)q * m[0] + t[0]) >> 32;
            for (size_t j = 1; j < n; j++) { c += (uint64_t)q * m[j] + t[j]; t[j - 1] = (uint32_t)c; c >>= 32; }
            c += t[n]; t[n - 1] = (uint32_t)c; c >>= 32;
            t[n] = t[n + 1] + (uint32_t)c;
        }
        t.pop_back();
        if (compare(t, m) >= 0) take(t, m);
        t.resize(n);
        return t;
    };
    Big x(n + 1);
    x[0] = 1;
    Big one;
    for (size_t i = 0; i < n * 64; i++) {                   // doubled again and again: R, then R²
        if (i == n * 32) one = Big(x.begin(), x.begin() + (long)n);
        uint32_t up = 0;
        for (uint32_t& w : x) { const uint32_t h = w >> 31; w = w << 1 | up; up = h; }
        if (compare(x, m) >= 0) take(x, m);
    }
    x.resize(n);
    Big b = a;
    b.resize(std::max(n, a.size()));
    b.resize(n);
    b = times(b, x);
    Big r = one;                               // always the same steps: the time says nothing about e
    for (size_t i = e.size() * 32; i--;) {
        r = times(r, r);
        Big with = times(r, b);
        if (e[i / 32] >> (i % 32) & 1) r.swap(with);
    }
    Big unit(n);
    unit[0] = 1;
    return times(r, unit);
}

/** 1 / a mod m (both without a common factor). */
Big inverse(const Big& a, const Big& m) {
    // a * x = 1 + k * m with a small: k is found by counting on, as a is 65537 here
    const uint32_t e = a[0];
    const uint32_t r = rest(m, e);
    uint32_t k = 0;
    for (uint64_t s = 1; s % e; s += r) k++;
    Big t = product(m, Big{k});
    for (size_t i = 0;; i++) { if (i == t.size()) t.push_back(0); if (++t[i]) break; }
    Big q(t.size());
    uint64_t c = 0;
    for (size_t i = t.size(); i--;) { c = c << 32 | t[i]; q[i] = (uint32_t)(c / e); c %= e; }
    while (q.size() > 1 && !q.back()) q.pop_back();
    return q;
}

Big prime(size_t n) {
    static const std::vector<uint32_t> small = [] { std::vector<uint32_t> p; for (uint32_t i = 3; i < 8000; i += 2) if (std::none_of(p.begin(), p.end(), [&](uint32_t q) { return i % q == 0; })) p.push_back(i); return p; }();
    for (;;) {
        std::string s = random(n / 8);
        s[0] = (char)((uint8_t)s[0] | 0xC0);                // so that the product of two has all its bits
        s.back() = (char)((uint8_t)s.back() | 1);
        const Big p = big(s);
        if (std::any_of(small.begin(), small.end(), [&](uint32_t q) { return rest(p, q) == 0; }) || rest(p, 65537) == 1) continue;
        Big less = p;
        less[0] -= 1;
        Big odd = less;
        size_t twos = 0;
        while (!(odd[0] & 1)) { for (size_t i = 0; i < odd.size(); i++) odd[i] = odd[i] >> 1 | (i + 1 < odd.size() ? odd[i + 1] << 31 : 0); twos++; }
        bool good = true;
        for (int t = 0; t < 24 && good; t++) {              // Miller and Rabin
            std::string w = random(n / 8);
            w[0] = (char)(w[0] & 0x3F); w.back() = (char)((uint8_t)w.back() | 2);
            Big x = power(big(w), odd, p);
            Big one{1};
            if (!compare(x, one) || !compare(x, less)) continue;
            good = false;
            for (size_t i = 1; i < twos && !good; i++) { x = power(x, Big{2}, p); good = !compare(x, less); }
        }
        if (good) return p;
    }
}

// ---- reading DER
struct Part { int tag = -1; std::string body; };
bool next(const std::string& s, size_t& at, Part& p) {
    if (at + 2 > s.size()) return false;
    p.tag = (uint8_t)s[at];
    size_t n = (uint8_t)s[at + 1], i = at + 2;
    if (n == 0x80) {                                        // without a length, to two zeros (BER)
        p.body.clear();
        for (;;) {
            if (i + 2 > s.size()) return false;
            if (!s[i] && !s[i + 1]) { at = i + 2; return true; }
            const size_t from = i;
            Part inner;
            if (!next(s, i, inner)) return false;
            p.body += s.substr(from, i - from);
        }
    }
    if (n > 0x80) { size_t k = n - 0x80; if (k > 4 || i + k > s.size()) return false; for (n = 0; k--; i++) n = n << 8 | (uint8_t)s[i]; }
    if (n > s.size() - i) return false;
    p.body = s.substr(i, n);
    at = i + n;
    return true;
}
std::vector<Part> parts(const std::string& s) { std::vector<Part> v; Part p; for (size_t at = 0; at < s.size() && next(s, at, p);) v.push_back(p); return v; }
/** The bytes of a text of bytes, also of one in pieces. */
std::string octets(const Part& p) { if (!(p.tag & 0x20)) return p.body; std::string o; for (const Part& q : parts(p.body)) o += octets(q); return o; }
std::string der(int tag, const std::string& s) {
    std::string o(1, (char)tag);
    if (s.size() < 128) o += (char)s.size();
    else if (s.size() < 256) { o += (char)0x81; o += (char)s.size(); }
    else { o += (char)0x82; o += (char)(s.size() >> 8); o += (char)s.size(); }
    return o + s;
}
std::string integer(std::string b) { size_t i = 0; while (i + 1 < b.size() && !b[i]) i++; b.erase(0, i); if ((uint8_t)b[0] & 0x80) b.insert(b.begin(), 0); return der(2, b); }
#define OID(x) std::string(x, sizeof(x) - 1)
const std::string RSA = OID("\x2a\x86\x48\x86\xf7\x0d\x01\x01\x01"), RSA_SHA256 = OID("\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0b"), SHA256 = OID("\x60\x86\x48\x01\x65\x03\x04\x02\x01"), DATA = OID("\x2a\x86\x48\x86\xf7\x0d\x01\x07\x01"),
    SIGNED = OID("\x2a\x86\x48\x86\xf7\x0d\x01\x07\x02"), ENCRYPTED = OID("\x2a\x86\x48\x86\xf7\x0d\x01\x07\x06"), EC = OID("\x2a\x86\x48\xce\x3d\x02\x01"), P256 = OID("\x2a\x86\x48\xce\x3d\x03\x01\x07"),
    KEY_BAG = OID("\x2a\x86\x48\x86\xf7\x0d\x01\x0c\x0a\x01\x01"), HIDDEN_BAG = OID("\x2a\x86\x48\x86\xf7\x0d\x01\x0c\x0a\x01\x02"), CERT_BAG = OID("\x2a\x86\x48\x86\xf7\x0d\x01\x0c\x0a\x01\x03"), PBES2 = OID("\x2a\x86\x48\x86\xf7\x0d\x01\x05\x0d"),
    OLD_3DES = OID("\x2a\x86\x48\x86\xf7\x0d\x01\x0c\x01\x03"), HMAC_SHA256 = OID("\x2a\x86\x48\x86\xf7\x0d\x02\x09"), AES128 = OID("\x60\x86\x48\x01\x65\x03\x04\x01\x02"), AES192 = OID("\x60\x86\x48\x01\x65\x03\x04\x01\x16"),
    AES256 = OID("\x60\x86\x48\x01\x65\x03\x04\x01\x2a"), DES3 = OID("\x2a\x86\x48\x86\xf7\x0d\x03\x07"), CN = OID("\x55\x04\x03");
std::string named(const std::string& oid, bool nothing = true) { return der(0x30, der(6, oid) + (nothing ? der(5, "") : "")); }

// ---- what hides the key in a file
std::string hmac(const std::string& key, const std::string& m, bool wide) {
    const auto hash = [&](const std::string& s) { return wide ? sha256(s) : vx::sha1Of(s); };
    std::string k = key.size() > 64 ? hash(key) : key;
    k.resize(64);
    std::string a = k, b = k;
    for (char& c : a) c ^= 0x36;
    for (char& c : b) c ^= 0x5C;
    return hash(b + hash(a + m));
}
std::string stretched(const std::string& password, const std::string& salt, int rounds, size_t n, bool wide) {          // PBKDF2
    std::string o;
    for (uint32_t i = 1; o.size() < n; i++) {
        std::string u = hmac(password, salt + std::string{(char)(i >> 24), (char)(i >> 16), (char)(i >> 8), (char)i}, wide), t = u;
        for (int r = 1; r < rounds; r++) { u = hmac(password, u, wide); for (size_t k = 0; k < t.size(); k++) t[k] ^= u[k]; }
        o += t;
    }
    return o.substr(0, n);
}
/** The older way of PKCS #12 (appendix B of RFC 7292), SHA-1. id 1: key, 2: start, 3: proof. */
std::string stretchedOld(const std::string& password, const std::string& salt, int rounds, size_t n, int id) {
    std::string p, o;
    for (char c : password) { p += '\0'; p += c; }
    p += std::string(2, 0);
    const auto fill = [](const std::string& s) { std::string f; if (!s.empty()) while (f.size() < (s.size() + 63) / 64 * 64) f += s[f.size() % s.size()]; return f; };
    std::string in = fill(salt) + fill(p);
    while (o.size() < n) {
        std::string a = vx::sha1Of(std::string(64, (char)id) + in);
        for (int i = 1; i < rounds; i++) a = vx::sha1Of(a);
        o += a;
        std::string b = fill(a).substr(0, 64);
        for (size_t j = 0; j < in.size(); j += 64) { uint32_t c = 1; for (size_t k = 64; k--;) { c += (uint32_t)(uint8_t)in[j + k] + (uint8_t)b[k]; in[j + k] = (char)c; c >>= 8; } }
    }
    return o.substr(0, n);
}
std::string aes(const std::string& key, const std::string& iv, const std::string& in) {          // CBC, backwards
    static uint8_t S[256], I[256];
    static const bool ready = [] {
        uint8_t p = 1, q = 1;
        do {
            p = (uint8_t)(p ^ (p << 1) ^ (p & 0x80 ? 0x1B : 0));
            q ^= (uint8_t)(q << 1); q ^= (uint8_t)(q << 2); q ^= (uint8_t)(q << 4); if (q & 0x80) q ^= 0x09;
            const auto rot = [&](int n) { return (uint8_t)(q << n | q >> (8 - n)); };
            S[p] = (uint8_t)(q ^ rot(1) ^ rot(2) ^ rot(3) ^ rot(4) ^ 0x63);
        } while (p != 1);
        S[0] = 0x63;
        for (int i = 0; i < 256; i++) I[S[i]] = (uint8_t)i;
        return true;
    }();
    (void)ready;
    const size_t nk = key.size() / 4, rounds = nk + 6;
    std::vector<std::array<uint8_t, 4>> w(4 * (rounds + 1));
    uint8_t rc = 1;
    for (size_t i = 0; i < w.size(); i++) {
        if (i < nk) { for (size_t k = 0; k < 4; k++) w[i][k] = (uint8_t)key[i * 4 + k]; continue; }
        std::array<uint8_t, 4> t = w[i - 1];
        if (i % nk == 0) { t = {(uint8_t)(S[t[1]] ^ rc), S[t[2]], S[t[3]], S[t[0]]}; rc = (uint8_t)(rc << 1 ^ (rc & 0x80 ? 0x1B : 0)); }
        else if (nk > 6 && i % nk == 4) t = {S[t[0]], S[t[1]], S[t[2]], S[t[3]]};
        for (size_t k = 0; k < 4; k++) w[i][k] = w[i - nk][k] ^ t[k];
    }
    const auto mul = [](uint8_t a, int b) { uint8_t r = 0; for (; b; b >>= 1) { if (b & 1) r ^= a; a = (uint8_t)(a << 1 ^ (a & 0x80 ? 0x1B : 0)); } return r; };
    std::string out, last = iv;
    for (size_t at = 0; at + 16 <= in.size(); at += 16) {
        uint8_t s[16];
        std::memcpy(s, in.data() + at, 16);
        const auto add = [&](size_t r) { for (size_t i = 0; i < 16; i++) s[i] ^= w[r * 4 + i / 4][i % 4]; };
        add(rounds);
        for (size_t r = rounds; r--;) {
            uint8_t t[16];
            for (size_t c = 0; c < 4; c++) for (size_t y = 0; y < 4; y++) t[(c + y) % 4 * 4 + y] = I[s[c * 4 + y]];
            std::memcpy(s, t, 16);
            add(r);
            if (r) for (size_t c = 0; c < 4; c++) { uint8_t* q = s + c * 4; const uint8_t a = q[0], b = q[1], d = q[2], e = q[3]; q[0] = mul(a, 14) ^ mul(b, 11) ^ mul(d, 13) ^ mul(e, 9); q[1] = mul(a, 9) ^ mul(b, 14) ^ mul(d, 11) ^ mul(e, 13); q[2] = mul(a, 13) ^ mul(b, 9) ^ mul(d, 14) ^ mul(e, 11); q[3] = mul(a, 11) ^ mul(b, 13) ^ mul(d, 9) ^ mul(e, 14); }
        }
        for (size_t i = 0; i < 16; i++) out += (char)(s[i] ^ last[i]);
        last = in.substr(at, 16);
    }
    return out;
}
std::string des3(const std::string& key, const std::string& iv, const std::string& in) {         // CBC, backwards
    static const uint8_t IP[] = {58,50,42,34,26,18,10,2,60,52,44,36,28,20,12,4,62,54,46,38,30,22,14,6,64,56,48,40,32,24,16,8,57,49,41,33,25,17,9,1,59,51,43,35,27,19,11,3,61,53,45,37,29,21,13,5,63,55,47,39,31,23,15,7},
        FP[] = {40,8,48,16,56,24,64,32,39,7,47,15,55,23,63,31,38,6,46,14,54,22,62,30,37,5,45,13,53,21,61,29,36,4,44,12,52,20,60,28,35,3,43,11,51,19,59,27,34,2,42,10,50,18,58,26,33,1,41,9,49,17,57,25},
        E[] = {32,1,2,3,4,5,4,5,6,7,8,9,8,9,10,11,12,13,12,13,14,15,16,17,16,17,18,19,20,21,20,21,22,23,24,25,24,25,26,27,28,29,28,29,30,31,32,1}, PP[] = {16,7,20,21,29,12,28,17,1,15,23,26,5,18,31,10,2,8,24,14,32,27,3,9,19,13,30,6,22,11,4,25},
        C1[] = {57,49,41,33,25,17,9,1,58,50,42,34,26,18,10,2,59,51,43,35,27,19,11,3,60,52,44,36,63,55,47,39,31,23,15,7,62,54,46,38,30,22,14,6,61,53,45,37,29,21,13,5,28,20,12,4},
        C2[] = {14,17,11,24,1,5,3,28,15,6,21,10,23,19,12,4,26,8,16,7,27,20,13,2,41,52,31,37,47,55,30,40,51,45,33,48,44,49,39,56,34,53,46,42,50,36,29,32}, ROT[] = {1,1,2,2,2,2,2,2,1,2,2,2,2,2,2,1};
    static const char* const SB[8] = {"E4D12FB83A6C59070F74E2D1A6CB953841E8D62BFC973A50FC8249175B3EA06D", "F18E6B34972DC05A3D47F28EC01A69B50E7BA4D158C6932FD8A13F42B67C05E9", "A09E63F51DC7B428D709346A285ECBF1D6498F30B12C5AE71AD069874FE3B52C", "7DE3069A1285BC4FD8B56F03472C1AE9A690CB7DF13E52843F06A1D8945BC72E",
        "2C417AB6853FD0E9EB2C47D150FA3986421BAD78F9C5630EB8C71E2D6F09A453", "C1AF92680D34E75BAF427C9561DE0B389EF528C3704A1DB6432C95FABE17608D", "4B2EF08D3C975A61D0B7491AE35C2F8614BDC37EAF6805926BD814A7950FE23C", "D2846FB1A93E50C71FD8A374C56B0E927B419CE206ADF35821E74A8DFC90356B"};
    static const auto boxes = [] { std::array<std::array<uint8_t, 64>, 8> b{}; for (size_t i = 0; i < 8; i++) { size_t k = 0; for (const char* p = SB[i]; *p && k < 64; p++) if (*p != ' ') b[i][k++] = (uint8_t)(*p <= '9' ? *p - '0' : *p - 'A' + 10); } return b; }();
    const auto mix = [](uint64_t v, int width, const uint8_t* t, int n) { uint64_t o = 0; for (int i = 0; i < n; i++) o = o << 1 | (v >> (width - t[i]) & 1); return o; };
    const auto word = [](const std::string& s, size_t at) { uint64_t v = 0; for (size_t i = 0; i < 8; i++) v = v << 8 | (uint8_t)s[at + i]; return v; };
    const auto block = [&](uint64_t v, uint64_t k, bool back) {
        uint64_t sub[16], cd = mix(k, 64, C1, 56);
        uint32_t c = (uint32_t)(cd >> 28), d = (uint32_t)(cd & 0xFFFFFFF);
        for (int i = 0; i < 16; i++) { const int n = ROT[i]; c = (c << n | c >> (28 - n)) & 0xFFFFFFF; d = (d << n | d >> (28 - n)) & 0xFFFFFFF; sub[i] = mix((uint64_t)c << 28 | d, 56, C2, 48); }
        v = mix(v, 64, IP, 64);
        uint32_t l = (uint32_t)(v >> 32), r = (uint32_t)v;
        for (int i = 0; i < 16; i++) {
            const uint64_t e = mix(r, 32, E, 48) ^ sub[back ? 15 - i : i];
            uint32_t f = 0;
            for (size_t b = 0; b < 8; b++) { const uint32_t six = (uint32_t)(e >> (42 - b * 6)) & 63; f = f << 4 | boxes[b][(six & 32) | (six & 1) << 4 | (six >> 1 & 15)]; }
            const uint32_t t = l ^ (uint32_t)mix(f, 32, PP, 32);
            l = r; r = t;
        }
        return mix((uint64_t)r << 32 | l, 64, FP, 64);
    };
    const uint64_t a = word(key, 0), b = word(key, 8), c = word(key, 16);
    uint64_t last = word(iv, 0);
    std::string out;
    for (size_t at = 0; at + 8 <= in.size(); at += 8) { const uint64_t x = word(in, at), y = block(block(block(x, c, true), b, false), a, true) ^ last; last = x; for (int i = 56; i >= 0; i -= 8) out += (char)(y >> i); }
    return out;
}
std::string trimmed(std::string s, size_t block) { const size_t n = s.empty() ? 0 : (uint8_t)s.back(); if (!n || n > block || n > s.size()) return ""; for (size_t i = 0; i < n; i++) if ((uint8_t)s[s.size() - 1 - i] != n) return ""; s.resize(s.size() - n); return s; }

/** Opens what was encrypted with a password: `how` is the AlgorithmIdentifier. "" = the password is wrong or the way is not known. */
std::string opened(const std::string& how, const std::string& data, const std::string& password, bool& known) {
    const std::vector<Part> a = parts(how);
    known = true;
    if (a.size() < 2) { known = false; return ""; }
    const auto count = [](const std::string& s) { int n = 0; for (char c : s) n = n << 8 | (uint8_t)c; return std::clamp(n, 1, 10000000); };
    const std::vector<Part> p = parts(a[1].body);
    if (a[0].body == OLD_3DES && p.size() >= 2) return trimmed(des3(stretchedOld(password, p[0].body, count(p[1].body), 24, 1), stretchedOld(password, p[0].body, count(p[1].body), 8, 2), data), 8);
    if (a[0].body == PBES2 && p.size() >= 2) {
        const std::vector<Part> kdf = parts(p[0].body), cipher = parts(p[1].body);
        if (kdf.size() >= 2 && cipher.size() >= 2) {
            const std::vector<Part> k = parts(kdf[1].body);
            bool wide = false;
            for (const Part& q : k) if (q.tag == 0x30) { const auto h = parts(q.body); wide = !h.empty() && h[0].body == HMAC_SHA256; if (!wide && !h.empty() && h[0].body != OID("\x2a\x86\x48\x86\xf7\x0d\x02\x07")) { known = false; return ""; } }
            const size_t n = cipher[0].body == AES256 ? 32 : cipher[0].body == AES192 || cipher[0].body == DES3 ? 24 : cipher[0].body == AES128 ? 16 : 0;
            if (k.size() >= 2 && n) {
                const std::string key = stretched(password, octets(k[0]), count(k[1].body), n, wide), iv = octets(cipher[1]);
                if (cipher[0].body == DES3) return iv.size() == 8 ? trimmed(des3(key, iv, data), 8) : "";
                return iv.size() == 16 ? trimmed(aes(key, iv, data), 16) : "";
            }
        }
    }
    known = false;
    return "";
}

/** PKCS #8 → key. */
bool fromPkcs8(const std::string& s, Key& k) {
    const std::vector<Part> top = parts(s);
    if (top.size() != 1) return false;
    const std::vector<Part> p = parts(top[0].body);
    if (p.size() < 3) return false;
    const std::vector<Part> how = parts(p[1].body), in = parts(octets(p[2]));
    if (how.empty() || in.empty()) return false;
    const std::vector<Part> v = parts(in[0].body);
    if (how[0].body == RSA && v.size() >= 4) { k.modulus = text(big(v[1].body), (bits(big(v[1].body)) + 7) / 8); k.secret = text(big(v[3].body), k.modulus.size()); return big(v[2].body) == Big{65537}; }
    if (how[0].body == EC && how.size() > 1 && how[1].body == P256 && v.size() >= 2) { k.modulus.clear(); k.secret = v[1].body; k.secret.insert(0, 32 - std::min<size_t>(32, k.secret.size()), 0); return k.secret.size() == 32; }
    return false;
}

std::string base64(const std::string& s) {
    std::string o;
    uint32_t v = 0;
    int n = 0;
    for (char c : s) {
        const int x = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (x < 0) continue;
        v = v << 6 | (uint32_t)x;
        if ((n += 6) >= 8) { n -= 8; o += (char)(v >> n); }
    }
    return o;
}

struct Found { Key key; std::vector<std::string> certificates; bool has = false, unknown = false, wrong = false; };
void look(const std::string& safe, const std::string& password, Found& f) {
    const std::vector<Part> all = parts(safe);
    if (all.empty()) return;
    for (const Part& bag : parts(all[0].body)) {
        const std::vector<Part> b = parts(bag.body);
        if (b.size() < 2) continue;
        if (b[0].body == KEY_BAG && !f.has) f.has = fromPkcs8(b[1].body, f.key);
        else if (b[0].body == HIDDEN_BAG && !f.has) {
            const auto e = parts(b[1].body);
            const auto q = e.empty() ? e : parts(e[0].body);
            if (q.size() < 2) continue;
            bool known = false;
            const std::string plain = opened(q[0].body, octets(q[1]), password, known);
            if (!known) f.unknown = true; else if (plain.empty()) f.wrong = true; else f.has = fromPkcs8(plain, f.key);
        } else if (b[0].body == CERT_BAG) {
            const auto c = parts(b[1].body);
            const auto q = c.empty() ? c : parts(c[0].body);
            if (q.size() >= 2) { const auto o = parts(q[1].body); if (!o.empty()) f.certificates.push_back(octets(o[0])); }
        }
    }
}

}  // namespace

std::string fromFile(const std::string& file, const std::string& password, Key& out) {
    Found f;
    if (const size_t at = file.find("-----BEGIN "); at != std::string::npos) {
        for (size_t i = at; i != std::string::npos; i = file.find("-----BEGIN ", i + 5)) {
            const size_t name = i + 11, e = file.find("-----", name), end = file.find("-----END ", name);
            if (e == std::string::npos || end == std::string::npos) break;
            const std::string what = file.substr(name, e - name), body = base64(file.substr(e + 5, end - e - 5));
            if (what == "CERTIFICATE") f.certificates.push_back(body);
            else if (what == "PRIVATE KEY") f.has = fromPkcs8(body, f.key);
            else if (what == "RSA PRIVATE KEY") f.has = fromPkcs8(der(0x30, der(2, std::string(1, 0)) + named(RSA) + der(4, body)), f.key);
            else if (what == "ENCRYPTED PRIVATE KEY") {
                const auto t = parts(body);
                const auto q = t.empty() ? t : parts(t[0].body);
                bool known = false;
                const std::string plain = q.size() < 2 ? "" : opened(q[0].body, octets(q[1]), password, known);
                if (!known) f.unknown = true; else if (plain.empty()) f.wrong = true; else f.has = fromPkcs8(plain, f.key);
            }
        }
    } else if (file.size() > 4 && !file.compare(0, 4, "\xFE\xED\xFE\xED", 4)) {
        return "This is an old Java key store. Convert it once: keytool -importkeystore -srckeystore old.jks -destkeystore new.p12 -deststoretype pkcs12";
    } else {
        const auto top = parts(file);
        const auto pfx = top.size() && top[0].tag == 0x30 ? parts(top[0].body) : std::vector<Part>();
        if (pfx.size() < 2) return "This is no key file: .p12, .pfx, .jks, .keystore or .pem is expected";
        const auto outer = parts(pfx[1].body);
        const auto data = outer.size() > 1 ? parts(outer[1].body) : std::vector<Part>();
        if (data.empty()) return "The key file is damaged";
        const auto safe = parts(octets(data[0]));
        if (safe.empty()) return "The key file is damaged";
        for (const Part& c : parts(safe[0].body)) {
            const auto q = parts(c.body);
            if (q.size() < 2) continue;
            if (q[0].body == DATA) { const auto d = parts(q[1].body); if (!d.empty()) look(octets(d[0]), password, f); }
            else if (q[0].body == ENCRYPTED) {
                const auto d = parts(q[1].body);
                const auto e = d.empty() ? d : parts(d[0].body);
                const auto info = e.size() > 1 ? parts(e[1].body) : std::vector<Part>();
                if (info.size() < 3) continue;
                bool known = false;
                const std::string plain = opened(info[1].body, octets(info[2]), password, known);
                if (!known) f.unknown = true; else if (plain.empty()) f.wrong = true; else look(plain, password, f);
            }
        }
    }
    if (!f.has) return f.wrong ? "The password is not right" : f.unknown ? "The key is hidden in a way that is not supported. Convert it once: openssl pkcs12 -in key.p12 -out key.pem -nodes" : "There is no usable key in this file (RSA or P-256)";
    const std::string pub = publicKey(f.key);
    for (const std::string& c : f.certificates) if (c.find(pub) != std::string::npos) { f.key.certificate = c; break; }
    if (f.key.certificate.empty()) return "The certificate that belongs to the key is missing in this file";
    if (f.key.rsa() && (f.key.modulus.size() < 256 || sign(f.key, "test").empty() || !verify(pub, "test", sign(f.key, "test")))) return "The key is too short or damaged: RSA needs 2048 bits or more";
    out = f.key;
    return "";
}

// ---- RSA behind the functions of sign.h
std::string rsaPublic(const Key& k) { return der(0x30, named(RSA) + der(3, std::string(1, 0) + der(0x30, integer(k.modulus) + integer(std::string("\1\0\1", 3))))); }
static std::string padded(const std::string& m, size_t n) { const std::string h = der(0x30, named(SHA256) + der(4, sha256(m))); return std::string("\0\1", 2) + std::string(n - h.size() - 3, (char)0xFF) + std::string(1, 0) + h; }
std::string rsaSign(const Key& k, const std::string& m) { return text(power(big(padded(m, k.modulus.size())), big(k.secret), big(k.modulus)), k.modulus.size()); }
bool rsaVerify(const std::string& pub, const std::string& m, const std::string& s) {
    const auto top = parts(pub);
    const auto p = top.empty() ? top : parts(top[0].body);
    if (p.size() < 2 || p[1].body.size() < 2) return false;
    const auto q = parts(p[1].body.substr(1));
    const auto n = q.empty() ? q : parts(q[0].body);
    if (n.size() < 2) return false;
    const Big mod = big(n[0].body), b = big(s);
    return !none(mod) && (mod[0] & 1) && compare(b, mod) < 0 && text(power(b, big(n[1].body), mod), s.size()) == padded(m, s.size());
}
Key makeRsa(const std::string& name) {
    Key k;
    for (;;) {
        const Big p = prime(1024), q = prime(1024), n = product(p, q);
        if (!compare(p, q) || bits(n) != 2048) continue;
        Big a = p, b = q;
        a[0] -= 1; b[0] -= 1;
        k.modulus = text(n, 256);
        k.secret = text(inverse(Big{65537}, product(a, b)), 256);
        break;
    }
    std::string clean;
    for (char c : name) if (std::isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '.') clean += c;
    if (clean.empty()) clean = "VX game";
    clean.resize(std::min<size_t>(clean.size(), 60));
    std::string serial = random(16);
    serial[0] = (char)((serial[0] & 0x3F) | 0x40);
    const std::string who = der(0x30, der(0x31, der(0x30, der(6, CN) + der(0x0C, clean))));
    const std::string body = der(0x30, der(0xA0, der(2, std::string(1, 2))) + der(2, serial) + named(RSA_SHA256) + who + der(0x30, der(0x17, "260101000000Z") + der(0x18, "20560101000000Z")) + who + rsaPublic(k));
    k.certificate = der(0x30, body + named(RSA_SHA256) + der(3, std::string(1, 0) + rsaSign(k, body)));
    return k;
}
std::string pkcs7(const Key& k, const std::string& message) {
    const auto top = parts(k.certificate);
    const auto c = top.empty() ? top : parts(top[0].body);
    const auto t = c.empty() ? c : parts(c[0].body);
    const size_t at = !t.empty() && t[0].tag == 0xA0 ? 1 : 0;
    if (!k.rsa() || t.size() < at + 3) return "";
    const std::string signer = der(0x30, der(2, std::string(1, 1)) + der(0x30, der(0x30, t[at + 2].body) + der(2, t[at].body)) + named(SHA256) + named(RSA) + der(4, rsaSign(k, message)));
    return der(0x30, der(6, SIGNED) + der(0xA0, der(0x30, der(2, std::string(1, 1)) + der(0x31, named(SHA256)) + der(0x30, der(6, DATA)) + der(0xA0, k.certificate) + der(0x31, signer))));
}

}  // namespace vxe::sign
