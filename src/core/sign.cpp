#include "sign.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <vector>

#include "json.h"

namespace vx { std::string sha256Of(const std::string& s); }

namespace vxe::sign {

// keys.cpp
std::string rsaPublic(const Key& k);
std::string rsaSign(const Key& k, const std::string& m);
bool rsaVerify(const std::string& pub, const std::string& m, const std::string& s);

namespace {

// ---- numbers of 256 bits, the lowest word first
using N = std::array<uint32_t, 8>;
constexpr N P = {0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0, 0, 1, 0xFFFFFFFF};
constexpr N Q = {0xFC632551, 0xF3B9CAC2, 0xA7179E84, 0xBCE6FAAD, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0xFFFFFFFF};
constexpr N GX = {0xD898C296, 0xF4A13945, 0x2DEB33A0, 0x77037D81, 0x63A440F2, 0xF8BCE6E5, 0xE12C4247, 0x6B17D1F2};
constexpr N GY = {0x37BF51F5, 0xCBB64068, 0x6B315ECE, 0x2BCE3357, 0x7C0F9E16, 0x8EE7EB4A, 0xFE1A7F9B, 0x4FE342E2};
constexpr N B = {0x27D2604B, 0x3BCE3C3E, 0xCC53B0F6, 0x651D06B0, 0x769886BC, 0xB3EBBD55, 0xAA3A93E7, 0x5AC635D8};

bool zero(const N& a) { for (uint32_t x : a) if (x) return false; return true; }
bool less(const N& a, const N& b) { for (int i = 7; i >= 0; i--) if (a[(size_t)i] != b[(size_t)i]) return a[(size_t)i] < b[(size_t)i]; return false; }
uint32_t add(N& a, const N& b) { uint64_t c = 0; for (size_t i = 0; i < 8; i++) { c += (uint64_t)a[i] + b[i]; a[i] = (uint32_t)c; c >>= 32; } return (uint32_t)c; }
void sub(N& a, const N& b) { int64_t c = 0; for (size_t i = 0; i < 8; i++) { c += (int64_t)a[i] - b[i]; a[i] = (uint32_t)c; c >>= 32; } }

/** Counting modulo an odd number, after Montgomery. */
struct Mod {
    N m, one, r2;
    uint32_t inv;
    explicit Mod(const N& mod) : m(mod) {
        inv = 1;
        for (int i = 0; i < 5; i++) inv *= 2 - m[0] * inv;
        inv = ~inv + 1;
        N x = {1};
        for (int i = 0; i < 256; i++) x = plus(x, x);
        one = x;
        for (int i = 0; i < 256; i++) x = plus(x, x);
        r2 = x;
    }
    N plus(N a, const N& b) const { if (add(a, b) || !less(a, m)) sub(a, m); return a; }
    N minus(N a, const N& b) const { if (less(a, b)) { N t = m; sub(t, b); add(a, t); } else sub(a, b); return a; }
    N times(const N& a, const N& b) const {
        uint32_t t[10] = {};
        for (size_t i = 0; i < 8; i++) {
            uint64_t c = 0;
            for (size_t j = 0; j < 8; j++) { c += (uint64_t)a[i] * b[j] + t[j]; t[j] = (uint32_t)c; c >>= 32; }
            c += t[8]; t[8] = (uint32_t)c; t[9] = (uint32_t)(c >> 32);
            const uint32_t q = t[0] * inv;
            c = (uint64_t)q * m[0] + t[0];
            c >>= 32;
            for (size_t j = 1; j < 8; j++) { c += (uint64_t)q * m[j] + t[j]; t[j - 1] = (uint32_t)c; c >>= 32; }
            c += t[8]; t[7] = (uint32_t)c; c >>= 32;
            t[8] = t[9] + (uint32_t)c;
        }
        N r;
        std::copy(t, t + 8, r.begin());
        if (t[8] || !less(r, m)) sub(r, m);
        return r;
    }
    N in(const N& a) const { return times(a, r2); }
    N out(const N& a) const { return times(a, N{1}); }
    N inverse(const N& a) const {                           // a^(m-2)
        N e = m, r = one;
        sub(e, N{2});
        for (int i = 255; i >= 0; i--) { r = times(r, r); if (e[(size_t)i / 32] >> (i % 32) & 1) r = times(r, a); }
        return r;
    }
};
const Mod& fp() { static const Mod m(P); return m; }
const Mod& fq() { static const Mod m(Q); return m; }

struct Point { N x{}, y{}, z{}; };                          // z = 0: the point at infinity
Point twice(const Point& p) {
    const Mod& f = fp();
    if (zero(p.z) || zero(p.y)) return {};
    const N zz = f.times(p.z, p.z), a = f.times(f.minus(p.x, zz), f.plus(p.x, zz)), m = f.plus(f.plus(a, a), a), yy = f.times(p.y, p.y);
    N s = f.times(p.x, yy); s = f.plus(s, s); s = f.plus(s, s);
    Point r;
    r.x = f.minus(f.times(m, m), f.plus(s, s));
    N y4 = f.times(yy, yy); y4 = f.plus(y4, y4); y4 = f.plus(y4, y4); y4 = f.plus(y4, y4);
    r.y = f.minus(f.times(m, f.minus(s, r.x)), y4);
    r.z = f.times(p.y, p.z); r.z = f.plus(r.z, r.z);
    return r;
}
Point sum(const Point& a, const Point& b) {
    const Mod& f = fp();
    if (zero(a.z)) return b;
    if (zero(b.z)) return a;
    const N za = f.times(a.z, a.z), zb = f.times(b.z, b.z), u1 = f.times(a.x, zb), u2 = f.times(b.x, za), s1 = f.times(a.y, f.times(zb, b.z)), s2 = f.times(b.y, f.times(za, a.z));
    const N h = f.minus(u2, u1), r = f.minus(s2, s1);
    if (zero(h)) return zero(r) ? twice(a) : Point{};
    const N hh = f.times(h, h), hhh = f.times(hh, h), v = f.times(u1, hh);
    Point o;
    o.x = f.minus(f.minus(f.times(r, r), hhh), f.plus(v, v));
    o.y = f.minus(f.times(r, f.minus(v, o.x)), f.times(s1, hhh));
    o.z = f.times(f.times(a.z, b.z), h);
    return o;
}
/** Always the same steps, so that the time says nothing about k. */
Point times(const N& k, const Point& p) {
    Point a, b = p;
    for (int i = 255; i >= 0; i--) {
        const bool bit = k[(size_t)i / 32] >> (i % 32) & 1;
        const Point s = sum(a, b);
        if (bit) { a = s; b = twice(b); } else { b = s; a = twice(a); }
    }
    return a;
}
Point base() { return {fp().in(GX), fp().in(GY), fp().one}; }
bool affine(const Point& p, N& x, N& y) {
    if (zero(p.z)) return false;
    const Mod& f = fp();
    const N i = f.inverse(p.z), ii = f.times(i, i);
    x = f.out(f.times(p.x, ii));
    y = f.out(f.times(p.y, f.times(ii, i)));
    return true;
}

N number(const std::string& s) { N n{}; for (size_t i = 0; i < 32; i++) n[(31 - i) / 4] |= (uint32_t)(uint8_t)s[i] << ((31 - i) % 4 * 8); return n; }
std::string bytes(const N& n) { std::string s(32, 0); for (size_t i = 0; i < 32; i++) s[i] = (char)(n[(31 - i) / 4] >> ((31 - i) % 4 * 8)); return s; }
N hashOf(const std::string& m) { N h = number(sha256(m)); if (!less(h, Q)) sub(h, Q); return h; }

// ---- DER
std::string der(int tag, const std::string& s) {
    std::string o(1, (char)tag);
    if (s.size() < 128) o += (char)s.size();
    else if (s.size() < 256) { o += (char)0x81; o += (char)s.size(); }
    else { o += (char)0x82; o += (char)(s.size() >> 8); o += (char)s.size(); }
    return o + s;
}
std::string integer(std::string b) { size_t i = 0; while (i + 1 < b.size() && !b[i]) i++; b.erase(0, i); if ((uint8_t)b[0] & 0x80) b.insert(b.begin(), 0); return der(2, b); }
const std::string EC_KEY("\x06\x07\x2a\x86\x48\xce\x3d\x02\x01", 9), P256("\x06\x08\x2a\x86\x48\xce\x3d\x03\x01\x07", 10), ECDSA_SHA256("\x06\x08\x2a\x86\x48\xce\x3d\x04\x03\x02", 10), CN("\x06\x03\x55\x04\x03", 5);

// ---- the block of the APK
void p32(std::string& s, uint32_t v) { for (int i = 0; i < 4; i++) s += (char)(v >> (i * 8)); }
void p64(std::string& s, uint64_t v) { for (int i = 0; i < 8; i++) s += (char)(v >> (i * 8)); }
std::string lp(const std::string& s) { std::string o; p32(o, (uint32_t)s.size()); return o + s; }

}  // namespace

std::string sha256(const std::string& s) { return vx::sha256Of(s); }

std::string random(size_t n) {
    std::random_device rd;                                  // the generator of the system on every platform of the engine
    std::string s;
    while (s.size() < n) { const uint32_t v = rd(); s.append((const char*)&v, 4); }
    s.resize(n);
    return s;
}

std::string publicKey(const Key& k) {
    if (k.rsa()) return rsaPublic(k);
    N x, y;
    if (k.secret.size() != 32 || !affine(times(number(k.secret), base()), x, y)) return "";
    return der(0x30, der(0x30, EC_KEY + P256) + der(3, std::string("\0\x04", 2) + bytes(x) + bytes(y)));
}

std::string sign(const Key& k, const std::string& message) {
    if (k.rsa()) return rsaSign(k, message);
    const Mod& q = fq();
    const N d = number(k.secret), h = hashOf(message);
    for (;;) {
        // the number that must never come twice: made of the key, the message and chance together
        const N n = number(sha256(k.secret + sha256(message) + random(32)));
        if (zero(n) || !less(n, Q)) continue;
        N x, y;
        if (!affine(times(n, base()), x, y)) continue;
        if (!less(x, Q)) sub(x, Q);
        if (zero(x)) continue;
        const N s = q.out(q.times(q.inverse(q.in(n)), q.plus(q.in(h), q.times(q.in(x), q.in(d)))));
        if (zero(s)) continue;
        return der(0x30, integer(bytes(x)) + integer(bytes(s)));
    }
}

bool verify(const std::string& pub, const std::string& message, const std::string& sig) {
    if (pub.size() < 65 || sig.size() < 8) return false;
    if (pub.size() > 200) return rsaVerify(pub, message, sig);
    const Mod &f = fp(), &q = fq();
    const std::string xy = pub.substr(pub.size() - 64);
    const N x = number(xy), y = number(xy.substr(32));
    if (!less(x, P) || !less(y, P)) return false;
    const Point p{f.in(x), f.in(y), f.one};
    const N left = f.times(p.y, p.y), three = f.plus(f.plus(p.x, p.x), p.x), right = f.plus(f.minus(f.times(f.times(p.x, p.x), p.x), three), f.in(B));
    if (left != right) return false;                        // not on the curve
    size_t at = 2;
    auto part = [&](N& n) {
        if (at + 2 > sig.size() || sig[at] != 2) return false;
        size_t len = (uint8_t)sig[at + 1];
        std::string b = sig.substr(std::min(sig.size(), at + 2), len);
        at += 2 + len;
        if (b.size() != len || len > 33 || (len == 33 && b[0])) return false;
        if (len == 33) b.erase(0, 1);
        b.insert(0, 32 - b.size(), 0);
        n = number(b);
        return !zero(n) && less(n, Q);
    };
    N r, s;
    if (!part(r) || !part(s)) return false;
    const N w = q.inverse(q.in(s)), u = q.out(q.times(q.in(hashOf(message)), w)), v = q.out(q.times(q.in(r), w));
    N rx, ry;
    if (!affine(sum(times(u, base()), times(v, p)), rx, ry)) return false;
    if (!less(rx, Q)) sub(rx, Q);
    return rx == r;
}

Key make(const std::string& name) {
    Key k;
    do k.secret = random(32); while (zero(number(k.secret)) || !less(number(k.secret), Q));
    std::string clean;
    for (char c : name) if (std::isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '.') clean += c;
    if (clean.empty()) clean = "VX game";
    if (clean.size() > 60) clean.resize(60);
    const std::string algorithm = der(0x30, ECDSA_SHA256), who = der(0x30, der(0x31, der(0x30, CN + der(0x0C, clean))));
    std::string serial = random(16);
    serial[0] = (char)((serial[0] & 0x3F) | 0x40);
    const std::string body = der(0x30, der(0xA0, der(2, std::string(1, 2))) + der(2, serial) + algorithm + who + der(0x30, der(0x17, "260101000000Z") + der(0x18, "20560101000000Z")) + who + publicKey(k));
    k.certificate = der(0x30, body + algorithm + der(3, std::string(1, 0) + sign(k, body)));
    return k;
}

static std::string hex(const std::string& s) { std::string o; for (unsigned char c : s) { o += "0123456789abcdef"[c >> 4]; o += "0123456789abcdef"[c & 15]; } return o; }
static std::string unhex(const std::string& s) {
    std::string o;
    auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (size_t i = 0; i + 1 < s.size(); i += 2) { if (v(s[i]) < 0 || v(s[i + 1]) < 0) return ""; o += (char)(v(s[i]) << 4 | v(s[i + 1])); }
    return o;
}
std::string toText(const Key& k) {
    Json j = Json::object();
    j.set("about", "The key that signs your games for Android. Keep a copy, show it to nobody: only with it can a game be updated.");
    j.set("key", hex(k.secret));
    if (k.rsa()) j.set("modulus", hex(k.modulus));
    j.set("certificate", hex(k.certificate));
    return j.dump(2);
}
bool fromText(const std::string& text, Key& out) {
    try {
        const Json j = Json::parse(text);
        Key k{unhex(j["key"].str()), unhex(j["certificate"].str()), unhex(j["modulus"].str())};
        if (k.rsa()) {
            if (k.modulus.size() < 256 || k.secret.size() != k.modulus.size() || !((uint8_t)k.modulus.back() & 1) || k.certificate.find(publicKey(k)) == std::string::npos || !verify(publicKey(k), "test", sign(k, "test"))) return false;
            out = k;
            return true;
        }
        if (k.secret.size() != 32 || zero(number(k.secret)) || !less(number(k.secret), Q)) return false;
        const std::string p = publicKey(k);
        if (k.certificate.find(p) == std::string::npos) return false;
        out = k;
        return true;
    } catch (std::exception&) { return false; }
}

bool apkBlock(const Key& k, const std::string& file, uint64_t files, const std::string& directory, const std::string& end, std::string& out) {
    constexpr size_t PART = 1 << 20;
    std::string sums;
    uint32_t n = 0;
    auto part = [&](const std::string& d) { std::string h(1, (char)0xA5); p32(h, (uint32_t)d.size()); sums += sha256(h + d); n++; };
    std::ifstream f(std::filesystem::u8path(file), std::ios::binary);
    std::string buf;
    for (uint64_t at = 0; at < files;) {
        buf.resize((size_t)std::min<uint64_t>(PART, files - at));
        if (!f.read(buf.data(), (std::streamsize)buf.size())) return false;
        part(buf);
        at += buf.size();
    }
    for (const std::string* s : {&directory, &end}) for (size_t i = 0; i < s->size(); i += PART) part(s->substr(i, PART));
    std::string top(1, (char)0x5A);
    p32(top, n);
    const uint32_t ALGORITHM = k.rsa() ? 0x0103 : 0x0201;   // RSA (PKCS #1) or ECDSA, with SHA-256
    std::string digest, signature;
    p32(digest, ALGORITHM); digest += lp(sha256(top + sums));
    const std::string data = lp(lp(digest)) + lp(lp(k.certificate)) + lp("");
    p32(signature, ALGORITHM); signature += lp(sign(k, data));
    const std::string signer = lp(data) + lp(lp(signature)) + lp(publicKey(k)), value = lp(lp(signer));
    std::string pairs;
    p64(pairs, value.size() + 4); p32(pairs, 0x7109871a); pairs += value;
    out.clear();
    p64(out, pairs.size() + 24);
    out += pairs;
    p64(out, pairs.size() + 24);
    out += "APK Sig Block 42";
    return true;
}

}  // namespace vxe::sign
