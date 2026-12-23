// DEFLATE compression and decompression (RFC 1951), CRC-32 and Adler-32: the core of zlib, gzip and zipfile. Pure computation.
#include <algorithm>
#include <array>
#include <cstring>

#include "native.h"

namespace vx {
namespace {

const uint16_t LEN_BASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const uint8_t LEN_EXTRA[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const uint16_t DIST_BASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const uint8_t DIST_EXTRA[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
const uint8_t CL_ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

// ---------------------------------------------------------------- decompression

/** Canonical Huffman code: how many codes of each length, symbols ordered by code. */
struct Huffman {
    uint16_t count[16] = {}, symbol[288] = {};
    bool build(const uint8_t* len, int n) {
        std::fill(count, count + 16, (uint16_t)0);
        for (int i = 0; i < n; i++) count[len[i]]++;
        int left = 1;
        for (int l = 1; l < 16; l++) { left = left * 2 - count[l]; if (left < 0) return false; }       // more codes than fit
        uint16_t at[16] = {};
        for (int l = 1; l < 15; l++) at[l + 1] = (uint16_t)(at[l] + count[l]);
        for (int i = 0; i < n; i++) if (len[i]) symbol[at[len[i]]++] = (uint16_t)i;
        count[0] = 0;
        return true;
    }
};

struct Inflater {
    const uint8_t* in;
    size_t n, i = 0;
    uint64_t bits = 0;
    int have = 0;
    std::string out;
    size_t limit;
    const char* error = nullptr;
    size_t cap = SIZE_MAX;      // the caller wants no more than this: stop early, it is not an error
    bool truncated = false;
    bool full() { if (out.size() <= cap) return false; truncated = true; return true; }

    int get(int k) {
        while (have < k) {
            if (i >= n) { truncated = true; return -1; }
            bits |= (uint64_t)in[i++] << have;
            have += 8;
        }
        const int v = (int)(bits & ((1ULL << k) - 1));
        bits >>= k;
        have -= k;
        return v;
    }
    int decode(const Huffman& h) {
        int code = 0, first = 0, index = 0;
        for (int l = 1; l < 16; l++) {
            const int b = get(1);
            if (b < 0) return -1;
            code |= b;
            const int c = h.count[l];
            if (code - c < first) return h.symbol[index + (code - first)];
            index += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        error = "invalid code";
        return -1;
    }
    bool block(const Huffman& lit, const Huffman& dist) {
        while (true) {
            const int s = decode(lit);
            if (s < 0) return false;
            if (s < 256) { out += (char)s; if (full()) return false; if (out.size() > limit) { error = "output too large"; return false; } continue; }
            if (s == 256) return true;
            if (s > 285) { error = "invalid literal/length code"; return false; }
            const int e = get(LEN_EXTRA[s - 257]);
            if (e < 0) return false;
            const size_t len = (size_t)LEN_BASE[s - 257] + (size_t)e;
            const int d = decode(dist);
            if (d < 0) return false;
            if (d > 29) { error = "invalid distance code"; return false; }
            const int de = get(DIST_EXTRA[d]);
            if (de < 0) return false;
            const size_t back = (size_t)DIST_BASE[d] + (size_t)de;
            if (back > out.size()) { error = "invalid distance too far back"; return false; }
            if (out.size() + len > limit) { error = "output too large"; return false; }
            const size_t from = out.size() - back;
            for (size_t k = 0; k < len; k++) out += out[from + k];       // may overlap: one byte at a time
            if (full()) return false;
        }
    }
    bool run() {
        static const auto fixed = [] {
            std::pair<Huffman, Huffman> p;
            uint8_t l[288], d[30];
            for (int k = 0; k < 288; k++) l[k] = k < 144 ? 8 : k < 256 ? 9 : k < 280 ? 7 : 8;
            std::fill(d, d + 30, (uint8_t)5);
            p.first.build(l, 288);
            p.second.build(d, 30);
            return p;
        }();
        while (true) {
            const int last = get(1), type = last < 0 ? -1 : get(2);
            if (type < 0) return false;
            if (type == 0) {
                bits = 0; have = 0;
                if (i + 4 > n) { truncated = true; return false; }
                const size_t len = in[i] | (size_t)in[i + 1] << 8, inv = in[i + 2] | (size_t)in[i + 3] << 8;
                if ((len ^ 0xFFFF) != inv) { error = "invalid stored block lengths"; return false; }
                i += 4;
                if (i + len > n) { truncated = true; return false; }
                if (out.size() + len > limit) { error = "output too large"; return false; }
                out.append((const char*)in + i, len);
                if (full()) return false;
                i += len;
            } else if (type == 1) { if (!block(fixed.first, fixed.second)) return false; }
            else if (type == 2) {
                const int nl = get(5), nd = get(5), nc = get(4);
                if (nl < 0 || nd < 0 || nc < 0) return false;
                if (nl > 29 || nd > 29) { error = "too many length or distance symbols"; return false; }
                uint8_t len[320] = {}, cl[19] = {};
                for (int k = 0; k < nc + 4; k++) { const int v = get(3); if (v < 0) return false; cl[CL_ORDER[k]] = (uint8_t)v; }
                Huffman hc, hl, hd;
                if (!hc.build(cl, 19)) { error = "invalid code lengths set"; return false; }
                const int total = nl + 257 + nd + 1;
                for (int k = 0; k < total;) {
                    const int s = decode(hc);
                    if (s < 0) return false;
                    if (s < 16) { len[k++] = (uint8_t)s; continue; }
                    int rep, v = 0;
                    if (s == 16) { if (!k) { error = "invalid bit length repeat"; return false; } v = len[k - 1]; rep = get(2); if (rep >= 0) rep += 3; }
                    else if (s == 17) { rep = get(3); if (rep >= 0) rep += 3; }
                    else { rep = get(7); if (rep >= 0) rep += 11; }
                    if (rep < 0) return false;
                    if (k + rep > total) { error = "invalid bit length repeat"; return false; }
                    while (rep--) len[k++] = (uint8_t)v;
                }
                if (!len[256]) { error = "invalid code -- missing end-of-block"; return false; }
                if (!hl.build(len, nl + 257) || !hd.build(len + nl + 257, nd + 1)) { error = "invalid code set"; return false; }
                if (!block(hl, hd)) return false;
            } else { error = "invalid block type"; return false; }
            if (last) break;
        }
        i -= (size_t)(have / 8);            // whole bytes read ahead belong to what follows
        return true;
    }
};

// ---------------------------------------------------------------- compression

struct BitWriter {
    std::string out;
    uint64_t bits = 0;
    int have = 0;
    void put(uint32_t v, int k) { bits |= (uint64_t)v << have; have += k; while (have >= 8) { out += (char)bits; bits >>= 8; have -= 8; } }
    void align() { if (have) { out += (char)bits; bits = 0; have = 0; } }
};

/** Code lengths (at most `max` bits) for the given symbol counts. */
void codeLengths(const std::vector<uint32_t>& freq, int max, std::vector<uint8_t>& len) {
    const int n = (int)freq.size();
    len.assign((size_t)n, 0);
    std::vector<std::pair<uint64_t, int>> heap;
    std::vector<int> parent;
    for (int i = 0; i < n; i++) if (freq[(size_t)i]) heap.push_back({freq[(size_t)i], (int)parent.size()}), parent.push_back(-1);
    if (heap.empty()) return;
    std::vector<int> syms;
    for (int i = 0; i < n; i++) if (freq[(size_t)i]) syms.push_back(i);
    if (heap.size() == 1) { len[(size_t)syms[0]] = 1; return; }
    auto more = [](auto& a, auto& b) { return a > b; };
    std::make_heap(heap.begin(), heap.end(), more);
    while (heap.size() > 1) {
        std::pop_heap(heap.begin(), heap.end(), more); auto a = heap.back(); heap.pop_back();
        std::pop_heap(heap.begin(), heap.end(), more); auto b = heap.back(); heap.pop_back();
        const int id = (int)parent.size();
        parent.push_back(-1);
        parent[(size_t)a.second] = parent[(size_t)b.second] = id;
        heap.push_back({a.first + b.first, id});
        std::push_heap(heap.begin(), heap.end(), more);
    }
    std::vector<int> depth(parent.size(), 0);
    for (int i = (int)parent.size() - 2; i >= 0; i--) depth[(size_t)i] = depth[(size_t)parent[(size_t)i]] + 1;
    // too long codes are cut to `max`; then others get longer until the lengths form a valid code again
    std::vector<int> order(syms.size());
    uint64_t used = 0;
    for (size_t i = 0; i < syms.size(); i++) { depth[i] = std::min(depth[i], max); used += 1ULL << (max - depth[i]); order[i] = (int)i; }
    std::sort(order.begin(), order.end(), [&](int a, int b) { return freq[(size_t)syms[(size_t)a]] < freq[(size_t)syms[(size_t)b]]; });
    while (used > (1ULL << max)) for (int k : order) if (depth[(size_t)k] < max && used > (1ULL << max)) { depth[(size_t)k]++; used -= 1ULL << (max - depth[(size_t)k]); }
    for (size_t i = syms.size(); i-- > 0;) { const size_t k = (size_t)order[i]; while (depth[k] > 1 && used + (1ULL << (max - depth[k])) <= (1ULL << max)) { used += 1ULL << (max - depth[k]); depth[k]--; } }
    for (size_t i = 0; i < syms.size(); i++) len[(size_t)syms[i]] = (uint8_t)depth[i];
}
void codes(const std::vector<uint8_t>& len, std::vector<uint16_t>& code) {
    uint32_t count[16] = {}, next[16] = {}, c = 0;
    for (auto l : len) count[l]++;
    count[0] = 0;
    for (int b = 1; b < 16; b++) next[b] = c = (c + count[b - 1]) << 1;
    code.assign(len.size(), 0);
    for (size_t i = 0; i < len.size(); i++) if (len[i]) { uint32_t v = next[len[i]]++, r = 0; for (int b = 0; b < len[i]; b++) { r = r << 1 | (v & 1); v >>= 1; } code[i] = (uint16_t)r; }
}

std::string deflate(const std::string& d, int level) {
    BitWriter w;
    const size_t n = d.size();
    const auto* in = (const uint8_t*)d.data();
    if (level == 0 || n == 0) {
        size_t i = 0;
        do {
            const size_t len = std::min<size_t>(65535, n - i);
            w.put(i + len == n, 1); w.put(0, 2); w.align();
            w.put((uint32_t)len, 16); w.put((uint32_t)len ^ 0xFFFF, 16);
            w.align();
            w.out.append(d, i, len);
            i += len;
        } while (i < n);
        return w.out;
    }
    const int chain = level < 3 ? 8 : level < 6 ? 32 : level < 8 ? 128 : 1024;
    std::vector<int32_t> head(1 << 15, -1), prev(n < 32768 ? 32768 : n, -1);
    auto hash = [&](size_t i) { return ((uint32_t)in[i] << 10 ^ (uint32_t)in[i + 1] << 5 ^ in[i + 2]) & 0x7FFF; };
    auto longest = [&](size_t i, size_t& back) {
        size_t best = 2;
        if (i + 3 > n) return (size_t)0;
        const size_t max = std::min<size_t>(258, n - i);
        int tries = chain;
        for (int32_t c = head[hash(i)]; c >= 0 && i - (size_t)c <= 32768 && tries--; c = prev[(size_t)c]) {
            if (best < max && in[(size_t)c + best] != in[i + best]) continue;
            size_t l = 0;
            while (l < max && in[(size_t)c + l] == in[i + l]) l++;
            if (l > best) { best = l; back = i - (size_t)c; if (l == max) break; }
        }
        return best > 2 ? best : 0;
    };
    auto insert = [&](size_t i) { if (i + 3 <= n) { const auto h = hash(i); prev[i] = head[h]; head[h] = (int32_t)i; } };
    struct Sym { uint16_t len, dist; };         // dist 0: a literal in len
    std::vector<Sym> syms;
    size_t i = 0;
    while (i < n) {
        syms.clear();
        std::vector<uint32_t> fl(286, 0), fd(30, 0);
        const size_t from = i;
        while (i < n && syms.size() < 50000 && i - from < 400000) {
            size_t back = 0, len = longest(i, back);
            if (len) {
                insert(i);
                if (level >= 4 && len < 64) { size_t b2 = 0; if (longest(i + 1, b2) > len) len = 0; }        // a longer match starts at the next byte
                if (len) {
                    syms.push_back({(uint16_t)len, (uint16_t)(back == 32768 ? 0xFFFF : back)});
                    fl[(size_t)(257 + (std::upper_bound(LEN_BASE, LEN_BASE + 29, len) - LEN_BASE - 1))]++;
                    fd[(size_t)(std::upper_bound(DIST_BASE, DIST_BASE + 30, back) - DIST_BASE - 1)]++;
                    for (size_t k = 1; k < len; k++) insert(i + k);
                    i += len;
                    continue;
                }
            } else insert(i);
            syms.push_back({in[i], 0});
            fl[in[i]]++;
            i++;
        }
        fl[256] = 1;
        std::vector<uint8_t> ll, ld, lc;
        std::vector<uint16_t> cl, cd, cc;
        codeLengths(fl, 15, ll);
        codeLengths(fd, 15, ld);
        if (std::all_of(ld.begin(), ld.end(), [](uint8_t x) { return !x; })) ld[0] = 1;
        size_t nl = 286, nd = 30;
        while (nl > 257 && !ll[nl - 1]) nl--;
        while (nd > 1 && !ld[nd - 1]) nd--;
        std::vector<uint8_t> all(ll.begin(), ll.begin() + (std::ptrdiff_t)nl);
        all.insert(all.end(), ld.begin(), ld.begin() + (std::ptrdiff_t)nd);
        std::vector<std::pair<uint8_t, uint8_t>> rle;       // (symbol, value of its extra bits)
        std::vector<uint32_t> fc(19, 0);
        for (size_t k = 0; k < all.size();) {
            size_t run = 1;
            while (k + run < all.size() && all[k + run] == all[k]) run++;
            const uint8_t v = all[k];
            k += run;
            if (v) { rle.push_back({v, 0}); run--; }
            while (run >= 3) {
                if (v) { const size_t r = std::min<size_t>(6, run); rle.push_back({16, (uint8_t)(r - 3)}); run -= r; }
                else if (run > 10) { const size_t r = std::min<size_t>(138, run); rle.push_back({18, (uint8_t)(r - 11)}); run -= r; }
                else { rle.push_back({17, (uint8_t)(run - 3)}); run = 0; }
            }
            while (run--) rle.push_back({v, 0});
        }
        for (auto& r : rle) fc[r.first]++;
        codeLengths(fc, 7, lc);
        codes(ll, cl); codes(ld, cd); codes(lc, cc);
        size_t nc = 19;
        while (nc > 4 && !lc[CL_ORDER[nc - 1]]) nc--;
        // the smallest of three kinds of blocks: own codes, the codes of the standard, or the bytes as they are
        uint64_t own = 14 + 3 * nc, fixed = 0;
        for (auto& r : rle) own += lc[r.first] + (r.first < 16 ? 0u : r.first == 16 ? 2u : r.first == 17 ? 3u : 7u);
        auto standard = [](size_t k) { return (uint8_t)(k < 144 ? 8 : k < 256 ? 9 : k < 280 ? 7 : 8); };
        for (size_t k = 0; k < 286; k++) { own += (uint64_t)fl[k] * ll[k]; fixed += (uint64_t)fl[k] * standard(k); }
        for (size_t k = 0; k < 30; k++) { own += (uint64_t)fd[k] * ld[k]; fixed += (uint64_t)fd[k] * 5; }
        uint64_t extra = 0;
        for (size_t k = 0; k < 29; k++) extra += (uint64_t)fl[257 + k] * LEN_EXTRA[k];
        for (size_t k = 0; k < 30; k++) extra += (uint64_t)fd[k] * DIST_EXTRA[k];
        if ((i - from) * 8 + ((i - from) / 65535 + 1) * 40 <= std::min(own, fixed) + extra) {
            for (size_t k = from; k < i;) {
                const size_t len = std::min<size_t>(65535, i - k);
                w.put(k + len == n, 1); w.put(0, 2); w.align();
                w.put((uint32_t)len, 16); w.put((uint32_t)len ^ 0xFFFF, 16); w.align();
                w.out.append(d, k, len);
                k += len;
            }
            continue;
        }
        const bool std_ = fixed <= own;
        if (std_) {
            ll.assign(288, 0);
            for (size_t k = 0; k < 288; k++) ll[k] = standard(k);
            ld.assign(30, 5);
            codes(ll, cl); codes(ld, cd);
        }
        w.put(i >= n, 1); w.put(std_ ? 1 : 2, 2);
        if (!std_) {
        w.put((uint32_t)nl - 257, 5); w.put((uint32_t)nd - 1, 5); w.put((uint32_t)nc - 4, 4);
        for (size_t k = 0; k < nc; k++) w.put(lc[CL_ORDER[k]], 3);
        for (auto& r : rle) { w.put(cc[r.first], lc[r.first]); if (r.first >= 16) w.put(r.second, r.first == 16 ? 2 : r.first == 17 ? 3 : 7); }
        }
        for (auto& s : syms) {
            if (!s.dist) { w.put(cl[s.len], ll[s.len]); continue; }
            const size_t back = s.dist == 0xFFFF ? 32768 : s.dist;
            const size_t a = (size_t)(std::upper_bound(LEN_BASE, LEN_BASE + 29, s.len) - LEN_BASE - 1), b = (size_t)(std::upper_bound(DIST_BASE, DIST_BASE + 30, back) - DIST_BASE - 1);
            w.put(cl[257 + a], ll[257 + a]); w.put((uint32_t)(s.len - LEN_BASE[a]), LEN_EXTRA[a]);
            w.put(cd[b], ld[b]); w.put((uint32_t)(back - DIST_BASE[b]), DIST_EXTRA[b]);
        }
        w.put(cl[256], ll[256]);
    }
    w.align();
    return w.out;
}

uint32_t crc32(const std::string& d, uint32_t c) {
    static const auto table = [] { std::array<uint32_t, 256> t; for (uint32_t i = 0; i < 256; i++) { uint32_t x = i; for (int k = 0; k < 8; k++) x = x & 1 ? 0xEDB88320u ^ (x >> 1) : x >> 1; t[i] = x; } return t; }();
    c = ~c;
    for (unsigned char b : d) c = table[(c ^ b) & 255] ^ (c >> 8);
    return ~c;
}
uint32_t adler32(const std::string& d, uint32_t x) {
    uint32_t a = x & 0xFFFF, b = x >> 16;
    for (size_t i = 0; i < d.size();) { const size_t e = std::min(d.size(), i + 5000); for (; i < e; i++) { a += (unsigned char)d[i]; b += a; } a %= 65521; b %= 65521; }
    return b << 16 | a;
}

}  // namespace

/** For the engine: exported games are ZIP files (src/core/zip.cpp). */
std::string deflateRaw(const std::string& d, int level) { return deflate(d, level); }
uint32_t crcOf(const std::string& d, uint32_t before) { return crc32(d, before); }

/** Unpacks a deflate stream that has `size` bytes when it is unpacked. */
bool inflateRaw(const char* data, size_t n, size_t size, std::string& out) {
    Inflater f;
    f.in = (const uint8_t*)data;
    f.n = n;
    f.limit = size;
    f.out.reserve(size);
    if (!f.run() || f.out.size() != size) return false;
    out = std::move(f.out);
    return true;
}

void installZlib(VM& vm) {
    ObjDict* m = vm.module("_deflate");
    put(vm, m, "deflate", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "deflate", argc, 2, 2);
        const std::string& d = bytesArg(vm, a[0], "compress");
        const int64_t level = vm.intArg(a[1], "level");
        vm.budget((int64_t)d.size() / 4 + 1);
        return vm.bytes(deflate(d, level < 0 ? 6 : (int)std::min<int64_t>(level, 9)));
    });
    // inflate(data, start, max) → (output, position after the stream or -1 when the data ends too early)
    put(vm, m, "inflate", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "inflate", argc, 3, 3);
        const std::string& d = bytesArg(vm, a[0], "decompress");
        const int64_t from = vm.intArg(a[1], "start"), max = vm.intArg(a[2], "max_length");
        if (from < 0 || from > (int64_t)d.size()) vm.fail("ValueError", "bad start");
        Inflater f;
        f.in = (const uint8_t*)d.data();
        f.n = d.size();
        f.i = (size_t)from;
        // the work is paid for by the size of the output, so a small "zip bomb" cannot escape the limits
        f.limit = std::min<size_t>(vm.limits.maxString, (size_t)std::max<int64_t>(0, std::min<int64_t>(vm.instructionsLeft, INT64_MAX / 8)) * 8);
        if (max > 0) f.cap = (size_t)max;
        const bool ok = f.run();
        if (f.out.size() > f.cap) f.out.resize(f.cap);
        vm.budget((int64_t)f.out.size() / 8 + 1);
        if (!ok && !f.truncated) vm.fail("ValueError", f.error ? f.error : "invalid data");
        Value o = vm.bytes(std::move(f.out));
        return tuple(vm, {o, Value::num(ok ? (double)f.i : -1)});
    });
    put(vm, m, "crc32", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "crc32", argc, 1, 2); const auto& d = bytesArg(vm, a[0], "crc32"); vm.budget((int64_t)d.size() / 64 + 1); return Value::num(crc32(d, argc > 1 ? (uint32_t)vm.intArg(a[1], "crc32") : 0)); });
    put(vm, m, "adler32", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "adler32", argc, 1, 2); const auto& d = bytesArg(vm, a[0], "adler32"); vm.budget((int64_t)d.size() / 64 + 1); return Value::num(adler32(d, argc > 1 ? (uint32_t)vm.intArg(a[1], "adler32") : 1)); });
}

}  // namespace vx
