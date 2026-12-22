// The bzip2 and xz/LZMA formats: bz2 and lzma are built on these functions. Everything works on whole strings; the
// output is limited by the string limit of the VM, so a small file cannot fill the memory.
#include <algorithm>
#include <array>
#include <cstring>

#include "native.h"

namespace vx {
namespace {

struct Bad { const char* what; bool more; };          // more: the data stops too early

// ---------------------------------------------------------------- bzip2
uint32_t bzTable(int i) {
    static const auto t = [] {
        std::array<uint32_t, 256> a{};
        for (uint32_t k = 0; k < 256; k++) { uint32_t c = k << 24; for (int j = 0; j < 8; j++) c = c & 0x80000000u ? (c << 1) ^ 0x04C11DB7u : c << 1; a[k] = c; }
        return a;
    }();
    return t[(size_t)i];
}
uint32_t bzCrc(uint32_t c, const uint8_t* p, size_t n) { for (size_t i = 0; i < n; i++) c = (c << 8) ^ bzTable((int)((c >> 24) ^ p[i])); return c; }

struct BitIn {
    const uint8_t* d; size_t n; size_t pos = 0; uint64_t buf = 0; int have = 0;
    uint32_t bits(int k) {
        while (have < k) { if (pos >= n) throw Bad{"", true}; buf = (buf << 8) | d[pos++]; have += 8; }
        have -= k;
        return (uint32_t)((buf >> have) & ((1ull << k) - 1));
    }
};
constexpr uint64_t BZ_BLOCK = 0x314159265359ull, BZ_END = 0x177245385090ull;

/** One stream. `used`: bytes of the input that belong to it. */
std::string bzDecode(const std::string& in, size_t limit, size_t& used) {
    BitIn b{(const uint8_t*)in.data(), in.size()};
    if (b.bits(8) != 'B' || b.bits(8) != 'Z' || b.bits(8) != 'h') throw Bad{"Invalid data stream", false};
    const int level = (int)b.bits(8) - '0';
    if (level < 1 || level > 9) throw Bad{"Invalid data stream", false};
    const size_t blockMax = (size_t)level * 100000;
    std::string out;
    uint32_t total = 0;
    std::vector<uint32_t> tt(blockMax);
    while (true) {
        const uint64_t magic = (uint64_t)b.bits(24) << 24 | b.bits(24);
        if (magic == BZ_END) {
            const uint32_t want = b.bits(16) << 16 | b.bits(16);
            if (want != total) throw Bad{"Invalid data stream", false};
            used = b.pos - (size_t)(b.have / 8);
            return out;
        }
        if (magic != BZ_BLOCK) throw Bad{"Invalid data stream", false};
        const uint32_t want = b.bits(16) << 16 | b.bits(16);
        if (b.bits(1)) throw Bad{"Invalid data stream", false};            // the old random mode
        const uint32_t start = b.bits(24);
        uint8_t syms[256];
        int nsym = 0;
        const uint32_t groups16 = b.bits(16);
        for (int i = 0; i < 16; i++) if (groups16 >> (15 - i) & 1) { const uint32_t m = b.bits(16); for (int j = 0; j < 16; j++) if (m >> (15 - j) & 1) syms[nsym++] = (uint8_t)(i * 16 + j); }
        if (!nsym) throw Bad{"Invalid data stream", false};
        const int ntab = (int)b.bits(3), alpha = nsym + 2;
        const int nsel = (int)b.bits(15);
        if (ntab < 2 || ntab > 6 || nsel < 1) throw Bad{"Invalid data stream", false};
        std::vector<uint8_t> sel((size_t)nsel);
        uint8_t order[6] = {0, 1, 2, 3, 4, 5};
        for (auto& s : sel) {
            int j = 0;
            while (b.bits(1)) if (++j >= ntab) throw Bad{"Invalid data stream", false};
            const uint8_t v = order[j];
            for (; j > 0; j--) order[j] = order[j - 1];
            s = order[0] = v;
        }
        struct Table { int limit[22], base[22], perm[258], minLen; } tab[6];
        for (int t = 0; t < ntab; t++) {
            uint8_t len[258];
            int l = (int)b.bits(5);
            for (int i = 0; i < alpha; i++) {
                while (true) {
                    if (l < 1 || l > 20) throw Bad{"Invalid data stream", false};
                    if (!b.bits(1)) break;
                    l += b.bits(1) ? -1 : 1;
                }
                len[i] = (uint8_t)l;
            }
            auto& T = tab[t];
            int count[22] = {}, p = 0;
            for (int i = 0; i < alpha; i++) count[len[i]]++;
            for (int n = 1; n <= 20; n++) for (int i = 0; i < alpha; i++) if (len[i] == n) T.perm[p++] = i;
            int code = 0, at = 0;
            T.minLen = 1;
            while (T.minLen < 20 && !count[T.minLen]) T.minLen++;
            for (int n = 1; n <= 20; n++) { T.base[n] = at - code; code += count[n]; at += count[n]; T.limit[n] = code - 1; code <<= 1; }
        }
        uint8_t mtf[256];
        std::memcpy(mtf, syms, (size_t)nsym);
        size_t n = 0;
        uint32_t freq[256] = {};
        int si = 0, left = 0;
        const Table* T = nullptr;
        size_t run = 0, weight = 1;
        while (true) {
            if (!left) { if (si >= nsel) throw Bad{"Invalid data stream", false}; T = &tab[sel[(size_t)si++]]; left = 50; }
            left--;
            int l = T->minLen, code = (int)b.bits(l);
            while (code > T->limit[l]) { if (++l > 20) throw Bad{"Invalid data stream", false}; code = code << 1 | (int)b.bits(1); }
            const int k = code + T->base[l];
            if (k < 0 || k >= alpha) throw Bad{"Invalid data stream", false};
            const int s = T->perm[k];
            if (s <= 1) { if (weight > 2 * blockMax) throw Bad{"Invalid data stream", false}; run += weight << s; weight <<= 1; continue; }
            if (run) {
                if (n + run > blockMax) throw Bad{"Invalid data stream", false};
                freq[mtf[0]] += (uint32_t)run;
                for (; run; run--) tt[n++] = mtf[0];
            }
            weight = 1;
            if (s == alpha - 1) break;
            if (n >= blockMax) throw Bad{"Invalid data stream", false};
            const uint8_t v = mtf[s - 1];
            std::memmove(mtf + 1, mtf, (size_t)(s - 1));
            mtf[0] = v;
            freq[v]++;
            tt[n++] = v;
        }
        if (start >= n) throw Bad{"Invalid data stream", false};
        uint32_t sum[256], acc = 0;
        for (int i = 0; i < 256; i++) { sum[i] = acc; acc += freq[i]; }
        for (size_t i = 0; i < n; i++) tt[sum[tt[i] & 0xFF]++] |= (uint32_t)i << 8;
        const size_t from = out.size();
        uint32_t p = tt[start] >> 8;
        int same = 0, last = -1;
        for (size_t i = 0; i < n; i++) {                       // the first coding: four equal bytes and a count
            const uint32_t e = tt[p];
            const uint8_t c = (uint8_t)e;
            p = e >> 8;
            if (same == 4) { out.append((size_t)c, (char)last); same = 0; last = -1; }
            else { out += (char)c; same = c == last ? same + 1 : 1; last = c; }
            if (out.size() > limit) throw Bad{"the result is too big", false};
        }
        const uint32_t crc = ~bzCrc(0xFFFFFFFFu, (const uint8_t*)out.data() + from, out.size() - from);
        if (crc != want) throw Bad{"Invalid data stream", false};
        total = (total << 1 | total >> 31) ^ crc;
    }
}

struct BitOut {
    std::string out; uint64_t buf = 0; int have = 0;
    void bits(int k, uint32_t v) { buf = buf << k | v; have += k; while (have >= 8) { have -= 8; out += (char)(buf >> have); } }
    void flush() { if (have) bits(8 - have, 0); }
};
/** Order of all rotations of s (prefix doubling with counting sort). */
void rotations(const std::vector<uint8_t>& s, std::vector<uint32_t>& sa) {
    const uint32_t n = (uint32_t)s.size();
    sa.resize(n);
    std::vector<uint32_t> rank(n), tmp(n), cnt(std::max<uint32_t>(256, n) + 1);
    for (uint8_t c : s) cnt[c + 1u]++;
    for (int i = 0; i < 256; i++) cnt[(size_t)i + 1] += cnt[(size_t)i];
    for (uint32_t i = 0; i < n; i++) sa[cnt[s[i]]++] = i;
    uint32_t classes = 1;
    rank[sa[0]] = 0;
    for (uint32_t i = 1; i < n; i++) { if (s[sa[i]] != s[sa[i - 1]]) classes++; rank[sa[i]] = classes - 1; }
    for (uint32_t h = 1; h < n && classes < n; h <<= 1) {
        for (uint32_t i = 0; i < n; i++) tmp[i] = sa[i] >= h ? sa[i] - h : sa[i] + n - h;
        std::fill(cnt.begin(), cnt.begin() + classes + 1, 0);
        for (uint32_t i = 0; i < n; i++) cnt[rank[i] + 1]++;
        for (uint32_t i = 0; i < classes; i++) cnt[i + 1] += cnt[i];
        for (uint32_t i = 0; i < n; i++) sa[cnt[rank[tmp[i]]]++] = tmp[i];
        uint32_t c = 1;
        tmp[sa[0]] = 0;
        auto second = [&](uint32_t i) { const uint32_t k = i + h; return rank[k >= n ? k - n : k]; };
        for (uint32_t i = 1; i < n; i++) { if (rank[sa[i]] != rank[sa[i - 1]] || second(sa[i]) != second(sa[i - 1])) c++; tmp[sa[i]] = c - 1; }
        rank.swap(tmp);
        classes = c;
    }
}
/** Lengths of Huffman codes, at most `most` bits. */
void codeLengths(const uint32_t* freq, int n, int most, uint8_t* len) {
    std::vector<uint64_t> w((size_t)n);
    for (int i = 0; i < n; i++) w[(size_t)i] = std::max<uint32_t>(1, freq[i]);
    while (true) {
        std::vector<std::pair<uint64_t, int>> heap;
        std::vector<int> parent((size_t)n, -1);
        for (int i = 0; i < n; i++) heap.push_back({w[(size_t)i], i});
        auto more = [](auto& a, auto& b) { return a > b; };
        std::make_heap(heap.begin(), heap.end(), more);
        auto take = [&] { std::pop_heap(heap.begin(), heap.end(), more); auto t = heap.back(); heap.pop_back(); return t; };
        while (heap.size() > 1) {
            auto a = take(), b = take();
            const int id = (int)parent.size();
            parent.push_back(-1);
            parent[(size_t)a.second] = parent[(size_t)b.second] = id;
            heap.push_back({a.first + b.first, id});
            std::push_heap(heap.begin(), heap.end(), more);
        }
        int top = 0;
        for (int i = 0; i < n; i++) { int l = 0; for (int p = parent[(size_t)i]; p >= 0; p = parent[(size_t)p]) l++; len[i] = (uint8_t)std::max(l, 1); top = std::max(top, l); }
        if (top <= most) return;
        for (auto& x : w) x = x / 2 + 1;
    }
}
void bzBlock(BitOut& o, const std::vector<uint8_t>& s, uint32_t crc) {
    std::vector<uint32_t> sa;
    rotations(s, sa);
    const size_t n = s.size();
    bool used[256] = {};
    for (uint8_t c : s) used[c] = true;
    uint8_t mtf[256];
    int nsym = 0;
    for (int i = 0; i < 256; i++) if (used[i]) mtf[nsym++] = (uint8_t)i;
    const int alpha = nsym + 2;
    std::vector<uint16_t> code;
    code.reserve(n);
    uint32_t start = 0;
    size_t run = 0;
    auto endRun = [&] { while (run) { code.push_back(run & 1 ? 0 : 1); run = (run - 1) >> 1; } };
    for (size_t i = 0; i < n; i++) {
        if (!sa[i]) start = (uint32_t)i;
        const uint8_t c = s[sa[i] ? sa[i] - 1 : n - 1];
        if (mtf[0] == c) { run++; continue; }
        endRun();
        int j = 1;
        while (mtf[j] != c) j++;
        std::memmove(mtf + 1, mtf, (size_t)j);
        mtf[0] = c;
        code.push_back((uint16_t)(j + 1));
    }
    endRun();
    code.push_back((uint16_t)(alpha - 1));
    const int ntab = code.size() < 200 ? 2 : code.size() < 600 ? 3 : code.size() < 1200 ? 4 : code.size() < 2400 ? 5 : 6;
    const size_t nsel = (code.size() + 49) / 50;
    std::vector<uint8_t> sel(nsel);
    uint8_t len[6][258];
    {   // the first tables: each cheap for a part of the alphabet
        std::vector<uint32_t> f((size_t)alpha);
        for (auto c : code) f[c]++;
        size_t left = code.size();
        int from = 0;
        for (int t = 0; t < ntab; t++) {
            const size_t aim = left / (size_t)(ntab - t);
            size_t got = 0;
            int to = from;
            while (to < alpha && (got < aim || to == from)) got += f[(size_t)to++];
            for (int i = 0; i < alpha; i++) len[t][i] = i >= from && i < to ? 1 : 15;
            from = to;
            left -= std::min(left, got);
        }
    }
    for (int round = 0; round < 4; round++) {
        std::vector<std::vector<uint32_t>> f((size_t)ntab, std::vector<uint32_t>((size_t)alpha));
        for (size_t g = 0; g < nsel; g++) {
            const size_t a = g * 50, z = std::min(a + 50, code.size());
            uint32_t best = UINT32_MAX;
            for (int t = 0; t < ntab; t++) { uint32_t cost = 0; for (size_t i = a; i < z; i++) cost += len[t][code[i]]; if (cost < best) { best = cost; sel[g] = (uint8_t)t; } }
            for (size_t i = a; i < z; i++) f[sel[g]][code[i]]++;
        }
        for (int t = 0; t < ntab; t++) codeLengths(f[(size_t)t].data(), alpha, 17, len[t]);
    }
    o.bits(24, 0x314159); o.bits(24, 0x265359); o.bits(16, crc >> 16); o.bits(16, crc & 0xFFFF); o.bits(1, 0); o.bits(24, start);
    uint32_t groups = 0;
    for (int i = 0; i < 256; i++) if (used[i]) groups |= 0x8000u >> (i / 16);
    o.bits(16, groups);
    for (int g = 0; g < 16; g++) if (groups >> (15 - g) & 1) { uint32_t m = 0; for (int j = 0; j < 16; j++) if (used[g * 16 + j]) m |= 0x8000u >> j; o.bits(16, m); }
    o.bits(3, (uint32_t)ntab); o.bits(15, (uint32_t)nsel);
    uint8_t order[6] = {0, 1, 2, 3, 4, 5};
    for (uint8_t t : sel) { int j = 0; while (order[j] != t) j++; for (int k = 0; k < j; k++) o.bits(1, 1); o.bits(1, 0); for (; j > 0; j--) order[j] = order[j - 1]; order[0] = t; }
    uint32_t codes[6][258];
    for (int t = 0; t < ntab; t++) {
        int l = len[t][0];
        o.bits(5, (uint32_t)l);
        for (int i = 0; i < alpha; i++) { while (l < len[t][i]) { o.bits(2, 2); l++; } while (l > len[t][i]) { o.bits(2, 3); l--; } o.bits(1, 0); }
        uint32_t c = 0;
        for (int b = 1; b <= 20; b++) { for (int i = 0; i < alpha; i++) if (len[t][i] == b) codes[t][i] = c++; c <<= 1; }
    }
    for (size_t i = 0; i < code.size(); i++) { const int t = sel[i / 50]; o.bits(len[t][code[i]], codes[t][code[i]]); }
}
std::string bzEncode(const std::string& in, int level) {
    BitOut o;
    o.out = "BZh";
    o.out += (char)('0' + level);
    const size_t most = (size_t)level * 100000 - 19;
    uint32_t total = 0;
    std::vector<uint8_t> s;
    size_t i = 0;
    while (i < in.size()) {
        s.clear();
        const size_t from = i;
        while (i < in.size() && s.size() < most) {
            const char c = in[i];
            size_t r = 1;
            while (r < 259 && i + r < in.size() && in[i + r] == c) r++;
            for (size_t k = 0; k < std::min<size_t>(r, 4); k++) s.push_back((uint8_t)c);
            if (r >= 4) s.push_back((uint8_t)(r - 4));
            i += r;
        }
        const uint32_t crc = ~bzCrc(0xFFFFFFFFu, (const uint8_t*)in.data() + from, i - from);
        total = (total << 1 | total >> 31) ^ crc;
        bzBlock(o, s, crc);
    }
    o.bits(24, 0x177245); o.bits(24, 0x385090); o.bits(16, total >> 16); o.bits(16, total & 0xFFFF);
    o.flush();
    return std::move(o.out);
}

// ---------------------------------------------------------------- LZMA
uint32_t crc32(const uint8_t* p, size_t n, uint32_t c = 0) {
    static const auto t = [] { std::array<uint32_t, 256> a{}; for (uint32_t k = 0; k < 256; k++) { uint32_t x = k; for (int j = 0; j < 8; j++) x = x & 1 ? x >> 1 ^ 0xEDB88320u : x >> 1; a[k] = x; } return a; }();
    c = ~c;
    for (size_t i = 0; i < n; i++) c = c >> 8 ^ t[(c ^ p[i]) & 255];
    return ~c;
}
uint64_t crc64(const uint8_t* p, size_t n) {
    static const auto t = [] { std::array<uint64_t, 256> a{}; for (uint64_t k = 0; k < 256; k++) { uint64_t x = k; for (int j = 0; j < 8; j++) x = x & 1 ? x >> 1 ^ 0xC96C5795D7870F42ull : x >> 1; a[(size_t)k] = x; } return a; }();
    uint64_t c = ~0ull;
    for (size_t i = 0; i < n; i++) c = c >> 8 ^ t[(c ^ p[i]) & 255];
    return ~c;
}
constexpr int STATES = 12, POS = 16, LEN_LOW = 8, MIN_MATCH = 2;
struct LenProbs { uint16_t choice, choice2, low[POS][8], mid[POS][8], high[256]; };
struct Probs {
    uint16_t isMatch[STATES][POS], isRep[STATES], isRepG0[STATES], isRepG1[STATES], isRepG2[STATES], isRep0Long[STATES][POS];
    uint16_t slot[4][64], special[115], align[16];
    LenProbs len, rep;
    std::vector<uint16_t> lit;
    void reset(int lclp) {
        auto fill = [](void* p, size_t bytes) { auto* q = (uint16_t*)p; for (size_t i = 0; i < bytes / 2; i++) q[i] = 1024; };
        fill(isMatch, sizeof isMatch); fill(isRep, sizeof isRep); fill(isRepG0, sizeof isRepG0); fill(isRepG1, sizeof isRepG1); fill(isRepG2, sizeof isRepG2); fill(isRep0Long, sizeof isRep0Long);
        fill(slot, sizeof slot); fill(special, sizeof special); fill(align, sizeof align); fill(&len, sizeof len); fill(&rep, sizeof rep);
        lit.assign((size_t)0x300 << lclp, 1024);
    }
};
struct Props { int lc = 3, lp = 0, pb = 2; };

struct LzmaDecoder {
    const uint8_t* d; size_t n, pos = 0;
    uint32_t range = 0, code = 0;
    Probs p;
    Props pr;
    int state = 0;
    uint32_t rep[4] = {};
    std::string out;
    size_t base = 0;                    // where the dictionary starts in `out`
    uint32_t dict = 0;
    size_t limit;
    void startRange() {
        if (pos + 5 > n) throw Bad{"", true};
        if (d[pos] != 0) throw Bad{"Corrupt input data", false};
        code = (uint32_t)d[pos + 1] << 24 | (uint32_t)d[pos + 2] << 16 | (uint32_t)d[pos + 3] << 8 | d[pos + 4];
        range = 0xFFFFFFFFu;
        pos += 5;
    }
    void resetState() { state = 0; rep[0] = rep[1] = rep[2] = rep[3] = 0; p.reset(pr.lc + pr.lp); }
    void norm() { if (range < 1u << 24) { if (pos >= n) throw Bad{"", true}; range <<= 8; code = code << 8 | d[pos++]; } }
    int bit(uint16_t& q) {
        norm();
        const uint32_t b = (range >> 11) * q;
        if (code < b) { range = b; q = (uint16_t)(q + ((2048 - q) >> 5)); return 0; }
        range -= b; code -= b; q = (uint16_t)(q - (q >> 5));
        return 1;
    }
    int tree(uint16_t* q, int bits) { int m = 1; for (int i = 0; i < bits; i++) m = m << 1 | bit(q[m]); return m - (1 << bits); }
    int rtree(uint16_t* q, int bits) { int m = 1, r = 0; for (int i = 0; i < bits; i++) { const int b = bit(q[m]); m = m << 1 | b; r |= b << i; } return r; }
    int length(LenProbs& l, int ps) {
        if (!bit(l.choice)) return tree(l.low[ps] , 3);
        if (!bit(l.choice2)) return 8 + tree(l.mid[ps], 3);
        return 16 + tree(l.high, 8);
    }
    /** Decodes until `out` has `end` bytes (or the end mark when allowed). True: the end mark came. */
    bool run(size_t end, bool mark) {
        while (true) {
            const size_t at = out.size() - base;
            if (out.size() >= end && !mark) return false;
            if (out.size() >= end && mark && end != SIZE_MAX) return false;
            const int ps = (int)(at & ((1u << pr.pb) - 1));
            if (!bit(p.isMatch[state][ps])) {
                const uint8_t prev = at ? (uint8_t)out.back() : 0;
                uint16_t* q = &p.lit[(size_t)0x300 * (((at & ((1u << pr.lp) - 1)) << pr.lc) + (prev >> (8 - pr.lc)))];
                int m = 1;
                if (state >= 7) {
                    if (rep[0] >= at) throw Bad{"Corrupt input data", false};
                    int match = (uint8_t)out[out.size() - rep[0] - 1];
                    while (m < 0x100) { const int mb = match >> 7 & 1; match <<= 1; const int b = bit(q[((1 + mb) << 8) + m]); m = m << 1 | b; if (mb != b) break; }
                }
                while (m < 0x100) m = m << 1 | bit(q[m]);
                if (out.size() >= limit) throw Bad{"the result is too big", false};
                out += (char)m;
                state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
                continue;
            }
            int len;
            if (bit(p.isRep[state])) {
                if (!at) throw Bad{"Corrupt input data", false};
                if (!bit(p.isRepG0[state])) {
                    if (!bit(p.isRep0Long[state][ps])) {
                        if (rep[0] >= at || rep[0] >= dict) throw Bad{"Corrupt input data", false};
                        state = state < 7 ? 9 : 11;
                        if (out.size() >= limit) throw Bad{"the result is too big", false};
                        out += out[out.size() - rep[0] - 1];
                        continue;
                    }
                } else {
                    uint32_t r;
                    if (!bit(p.isRepG1[state])) r = rep[1];
                    else { if (!bit(p.isRepG2[state])) r = rep[2]; else { r = rep[3]; rep[3] = rep[2]; } rep[2] = rep[1]; }
                    rep[1] = rep[0];
                    rep[0] = r;
                }
                len = length(p.rep, ps);
                state = state < 7 ? 8 : 11;
            } else {
                rep[3] = rep[2]; rep[2] = rep[1]; rep[1] = rep[0];
                len = length(p.len, ps);
                state = state < 7 ? 7 : 10;
                const int slot = tree(p.slot[std::min(len, 3)], 6);
                uint32_t dist = (uint32_t)slot;
                if (slot >= 4) {
                    const int bits = (slot >> 1) - 1;
                    dist = (2u | (slot & 1)) << bits;
                    if (slot < 14) dist += (uint32_t)rtree(p.special + dist - slot, bits);
                    else {
                        uint32_t r = 0;
                        for (int i = 0; i < bits - 4; i++) { norm(); range >>= 1; const uint32_t t = (code - range) >> 31; code -= range & (t - 1); r = r << 1 | (1 - t); }
                        dist += r << 4;
                        dist += (uint32_t)rtree(p.align, 4);
                    }
                }
                rep[0] = dist;
                if (dist == 0xFFFFFFFFu) { if (!mark) throw Bad{"Corrupt input data", false}; norm(); return true; }
            }
            len += MIN_MATCH;
            if (rep[0] >= at || rep[0] >= dict) throw Bad{"Corrupt input data", false};
            if ((size_t)len > end - out.size() && end != SIZE_MAX) throw Bad{"Corrupt input data", false};
            if (out.size() + (size_t)len > limit) throw Bad{"the result is too big", false};
            for (size_t k = out.size() - rep[0] - 1; len; len--) out += out[k++];
        }
    }
    void setProps(int b) {
        if (b >= 9 * 5 * 5) throw Bad{"Unsupported filter chain", false};
        pr.lc = b % 9; b /= 9; pr.lp = b % 5; pr.pb = b / 5;
    }
};
uint32_t le32(const uint8_t* p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

std::string aloneDecode(const std::string& in, size_t limit, size_t& used) {
    const auto* d = (const uint8_t*)in.data();
    if (in.size() < 13) throw Bad{"", true};
    LzmaDecoder z{d, in.size()};
    z.limit = limit;
    z.setProps(d[0]);
    if (z.pr.lc + z.pr.lp > 4) throw Bad{"Input format not supported by decoder", false};
    z.dict = std::max<uint32_t>(4096, le32(d + 1));
    const uint64_t size = le32(d + 5) | (uint64_t)le32(d + 9) << 32;
    z.pos = 13;
    z.startRange();
    z.resetState();
    if (size == UINT64_MAX) { if (!z.run(SIZE_MAX, true)) throw Bad{"Corrupt input data", false}; }
    else {
        if (size > limit) throw Bad{"the result is too big", false};
        z.run((size_t)size, true);
        if (z.code != 0) { z.norm(); if (z.code != 0) z.run(SIZE_MAX, true); }         // an end mark after a known size
    }
    used = z.pos;
    return std::move(z.out);
}
void lzma2(LzmaDecoder& z) {
    bool needDict = true, needProps = true, needState = true;
    while (true) {
        if (z.pos >= z.n) throw Bad{"", true};
        const int c = z.d[z.pos++];
        if (c == 0) return;
        if (c == 1 || c == 2) {
            if (c == 1) { z.base = z.out.size(); needDict = false; needState = true; }
            else if (needDict) throw Bad{"Corrupt input data", false};
            if (z.pos + 2 > z.n) throw Bad{"", true};
            const size_t size = ((size_t)z.d[z.pos] << 8 | z.d[z.pos + 1]) + 1;
            z.pos += 2;
            if (z.pos + size > z.n) throw Bad{"", true};
            if (z.out.size() + size > z.limit) throw Bad{"the result is too big", false};
            z.out.append((const char*)z.d + z.pos, size);
            z.pos += size;
            continue;
        }
        if (c < 0x80) throw Bad{"Corrupt input data", false};
        if (z.pos + 4 > z.n) throw Bad{"", true};
        const size_t full = ((size_t)(c & 31) << 16 | (size_t)z.d[z.pos] << 8 | z.d[z.pos + 1]) + 1, packed = ((size_t)z.d[z.pos + 2] << 8 | z.d[z.pos + 3]) + 1;
        z.pos += 4;
        const int reset = c >> 5 & 3;
        if (reset == 3) { z.base = z.out.size(); needDict = false; }
        else if (needDict) throw Bad{"Corrupt input data", false};
        if (reset >= 2) {
            if (z.pos >= z.n) throw Bad{"", true};
            z.setProps(z.d[z.pos++]);
            if (z.pr.lc + z.pr.lp > 4) throw Bad{"Corrupt input data", false};
            needProps = false;
        }
        if (reset >= 1) { if (needProps) throw Bad{"Corrupt input data", false}; z.resetState(); needState = false; }
        if (needProps || needState) throw Bad{"Corrupt input data", false};
        if (z.pos + packed > z.n) throw Bad{"", true};
        const size_t all = z.n, end = z.pos + packed;
        z.n = end;
        try { z.startRange(); z.run(z.out.size() + full, false); z.norm(); }
        catch (Bad& b) { if (b.more) throw Bad{"Corrupt input data", false}; throw; }
        if (z.pos != end || z.code != 0) throw Bad{"Corrupt input data", false};
        z.n = all;
    }
}
uint64_t varint(const uint8_t* d, size_t n, size_t& pos) {
    uint64_t v = 0;
    for (int i = 0; i < 9; i++) { if (pos >= n) throw Bad{"", true}; const uint8_t b = d[pos++]; v |= (uint64_t)(b & 127) << (7 * i); if (!(b & 128)) { if (!b && i) throw Bad{"Corrupt input data", false}; return v; } }
    throw Bad{"Corrupt input data", false};
}
constexpr char XZ_MAGIC[] = "\xFD" "7zXZ";
std::string xzDecode(const std::string& in, size_t limit, size_t& used, int& check, std::string (*sha)(const std::string&)) {
    const auto* d = (const uint8_t*)in.data();
    const size_t n = in.size();
    if (std::memcmp(d, XZ_MAGIC, std::min<size_t>(n, 6)) != 0) throw Bad{"Input format not supported by decoder", false};
    if (n < 12) throw Bad{"", true};
    if (d[6] != 0 || d[7] > 15) throw Bad{"Unsupported integrity check", false};
    if (crc32(d + 6, 2) != le32(d + 8)) throw Bad{"Corrupt input data", false};
    check = d[7];
    static const int sizes[16] = {0, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 32, 64, 64, 64};
    std::string out;
    size_t pos = 12;
    std::vector<std::pair<uint64_t, uint64_t>> blocks;
    while (true) {
        if (pos >= n) throw Bad{"", true};
        if (d[pos] == 0) break;                          // the index
        const size_t head = ((size_t)d[pos] + 1) * 4, start = pos;
        if (pos + head > n) throw Bad{"", true};
        if (crc32(d + pos, head - 4) != le32(d + pos + head - 4)) throw Bad{"Corrupt input data", false};
        const int flags = d[pos + 1];
        size_t q = pos + 2;
        const size_t hend = pos + head - 4;
        if (flags & 0x3C) throw Bad{"Unsupported options", false};
        uint64_t wantIn = UINT64_MAX, wantOut = UINT64_MAX;
        if (flags & 0x40) wantIn = varint(d, hend, q);
        if (flags & 0x80) wantOut = varint(d, hend, q);
        LzmaDecoder z{d, n};
        z.limit = limit > out.size() ? limit - out.size() : 0;
        size_t delta = 0;
        for (int f = 0, nf = (flags & 3) + 1; f < nf; f++) {
            const uint64_t id = varint(d, hend, q), size = varint(d, hend, q);
            if (q + size > hend) throw Bad{"Corrupt input data", false};
            if (id == 0x21 && size == 1 && f == nf - 1) {
                const int b = d[q];
                if (b > 40) throw Bad{"Unsupported options", false};
                z.dict = b == 40 ? 0xFFFFFFFFu : (2u | (b & 1)) << (b / 2 + 11);
            } else if (id == 3 && size == 1 && f < nf - 1 && !delta) delta = (size_t)d[q] + 1;
            else throw Bad{"Unsupported filter chain", false};
            q += (size_t)size;
        }
        if (!z.dict) throw Bad{"Unsupported filter chain", false};
        z.pos = pos + head;
        lzma2(z);
        const uint64_t packed = z.pos - pos - head;
        if ((wantIn != UINT64_MAX && wantIn != packed) || (wantOut != UINT64_MAX && wantOut != z.out.size())) throw Bad{"Corrupt input data", false};
        pos = z.pos;
        if (delta) for (size_t i = delta; i < z.out.size(); i++) z.out[i] = (char)(z.out[i] + z.out[i - delta]);
        while ((pos - start) % 4) { if (pos >= n) throw Bad{"", true}; if (d[pos++]) throw Bad{"Corrupt input data", false}; }
        const size_t cs = (size_t)sizes[check];
        if (pos + cs > n) throw Bad{"", true};
        const auto* o = (const uint8_t*)z.out.data();
        if (check == 1 && crc32(o, z.out.size()) != le32(d + pos)) throw Bad{"Corrupt input data", false};
        if (check == 4) { const uint64_t c = crc64(o, z.out.size()); if ((uint32_t)c != le32(d + pos) || (uint32_t)(c >> 32) != le32(d + pos + 4)) throw Bad{"Corrupt input data", false}; }
        if (check == 10 && std::memcmp(sha(z.out).data(), d + pos, 32) != 0) throw Bad{"Corrupt input data", false};
        pos += cs;
        blocks.push_back({head + packed + cs, z.out.size()});
        out += z.out;
    }
    const size_t index = pos++;
    if (varint(d, n, pos) != blocks.size()) throw Bad{"Corrupt input data", false};
    for (auto& [a, b] : blocks) { const uint64_t x = varint(d, n, pos), y = varint(d, n, pos); if (x != a || y != b) throw Bad{"Corrupt input data", false}; }
    while ((pos - index) % 4) { if (pos >= n) throw Bad{"", true}; if (d[pos++]) throw Bad{"Corrupt input data", false}; }
    if (pos + 16 > n) throw Bad{"", true};
    if (crc32(d + index, pos - index) != le32(d + pos)) throw Bad{"Corrupt input data", false};
    pos += 4;
    if (d[pos + 10] != 'Y' || d[pos + 11] != 'Z' || crc32(d + pos + 4, 6) != le32(d + pos) || ((uint64_t)le32(d + pos + 4) + 1) * 4 != pos - index || d[pos + 8] != 0 || d[pos + 9] != check) throw Bad{"Corrupt input data", false};
    used = pos + 12;
    return out;
}

/** Greedy LZMA with one step of looking ahead and chains of hashes. */
struct LzmaEncoder {
    const uint8_t* d; size_t n;
    Props pr;
    Probs p;
    uint32_t dict;
    int depth, nice;
    std::string out;                    // of the range coder
    uint64_t low = 0; uint32_t range = 0xFFFFFFFFu; uint8_t cache = 0; uint64_t cacheSize = 1;
    int state = 0;
    uint32_t rep[4] = {};
    std::vector<int32_t> head, prev;
    size_t hashed = 0;
    LzmaEncoder(const uint8_t* d_, size_t n_, uint32_t dict_, int depth_, int nice_) : d(d_), n(n_), dict(dict_), depth(depth_), nice(nice_), head(1u << 16, -1), prev(n_, -1) {}
    void resetState() { state = 0; std::fill(rep, rep + 4, 0); p.reset(pr.lc + pr.lp); }
    void resetRange() { out.clear(); low = 0; range = 0xFFFFFFFFu; cache = 0; cacheSize = 1; }
    void shiftLow() {
        if ((uint32_t)low < 0xFF000000u || (low >> 32)) { do { out += (char)(uint8_t)(cache + (uint8_t)(low >> 32)); cache = 0xFF; } while (--cacheSize); cache = (uint8_t)(low >> 24); }
        cacheSize++;
        low = (uint32_t)low << 8;
        low &= 0xFFFFFFFFull;
    }
    void bit(uint16_t& q, int b) {
        const uint32_t m = (range >> 11) * q;
        if (!b) { range = m; q = (uint16_t)(q + ((2048 - q) >> 5)); } else { low += m; range -= m; q = (uint16_t)(q - (q >> 5)); }
        while (range < 1u << 24) { range <<= 8; shiftLow(); }
    }
    void flush() { for (int i = 0; i < 5; i++) shiftLow(); }
    void tree(uint16_t* q, int bits, int v) { int m = 1; for (int i = bits; i-- > 0;) { const int b = v >> i & 1; bit(q[m], b); m = m << 1 | b; } }
    void rtree(uint16_t* q, int bits, int v) { int m = 1; for (int i = 0; i < bits; i++) { const int b = v >> i & 1; bit(q[m], b); m = m << 1 | b; } }
    void length(LenProbs& l, int v, int ps) {
        if (v < 8) { bit(l.choice, 0); tree(l.low[ps], 3, v); }
        else if (v < 16) { bit(l.choice, 1); bit(l.choice2, 0); tree(l.mid[ps], 3, v - 8); }
        else { bit(l.choice, 1); bit(l.choice2, 1); tree(l.high, 8, v - 16); }
    }
    static uint32_t hash(const uint8_t* q) { return ((q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16) * 2654435761u) >> 16; }
    void insertTo(size_t at) { for (; hashed < at; hashed++) if (hashed + 3 <= n) { const uint32_t h = hash(d + hashed); prev[hashed] = head[h]; head[h] = (int32_t)hashed; } }
    int same(size_t a, size_t b, size_t most) const { size_t k = 0; while (k < most && d[a + k] == d[b + k]) k++; return (int)k; }
    int find(size_t at, uint32_t& dist) {
        insertTo(at);
        const size_t most = std::min<size_t>(273, n - at);
        int best = 0;
        if (most < 3) return 0;
        int32_t c = head[hash(d + at)];
        for (int k = depth; c >= 0 && k > 0 && at - (size_t)c <= dict; k--, c = prev[(size_t)c]) {
            if (best && d[(size_t)c + (size_t)best] != d[at + (size_t)best]) continue;
            const int l = same((size_t)c, at, most);
            if (l > best && l >= 3) { best = l; dist = (uint32_t)(at - (size_t)c - 1); if (l >= nice || (size_t)l == most) break; }
        }
        if (best == 3 && dist > 1u << 12) return 0;                  // longer to write than the bytes themselves
        return best;
    }
    void literal(size_t at) {
        const int ps = (int)(at & ((1u << pr.pb) - 1));
        bit(p.isMatch[state][ps], 0);
        const uint8_t before = at ? d[at - 1] : 0, c = d[at];
        uint16_t* q = &p.lit[(size_t)0x300 * (((at & ((1u << pr.lp) - 1)) << pr.lc) + (before >> (8 - pr.lc)))];
        int m = 1, i = 7;
        if (state >= 7) {
            const int match = d[at - rep[0] - 1];
            for (; i >= 0; i--) { const int mb = match >> i & 1, b = c >> i & 1; bit(q[((1 + mb) << 8) + m], b); m = m << 1 | b; if (mb != b) { i--; break; } }
        }
        for (; i >= 0; i--) { const int b = c >> i & 1; bit(q[m], b); m = m << 1 | b; }
        state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
    }
    void repeat(size_t at, int which, int len) {
        const int ps = (int)(at & ((1u << pr.pb) - 1));
        bit(p.isMatch[state][ps], 1); bit(p.isRep[state], 1);
        if (which == 0) { bit(p.isRepG0[state], 0); bit(p.isRep0Long[state][ps], len > 1); }
        else {
            bit(p.isRepG0[state], 1);
            if (which == 1) bit(p.isRepG1[state], 0); else { bit(p.isRepG1[state], 1); bit(p.isRepG2[state], which - 2); }
            const uint32_t r = rep[which];
            for (int k = which; k > 0; k--) rep[k] = rep[k - 1];
            rep[0] = r;
        }
        if (len == 1) { state = state < 7 ? 9 : 11; return; }
        length(p.rep, len - MIN_MATCH, ps);
        state = state < 7 ? 8 : 11;
    }
    void match(size_t at, uint32_t dist, int len) {
        const int ps = (int)(at & ((1u << pr.pb) - 1));
        bit(p.isMatch[state][ps], 1); bit(p.isRep[state], 0);
        length(p.len, len - MIN_MATCH, ps);
        state = state < 7 ? 7 : 10;
        int slot = (int)dist;
        if (dist >= 4) { const int top = std::bit_width(dist) - 1; slot = top << 1 | (int)(dist >> (top - 1) & 1); }
        tree(p.slot[std::min(len - MIN_MATCH, 3)], 6, slot);
        if (slot >= 4) {
            const int bits = (slot >> 1) - 1;
            const uint32_t b = (2u | (slot & 1)) << bits, r = dist - b;
            if (slot < 14) rtree(p.special + b - slot, bits, (int)r);
            else {
                for (int i = bits; i-- > 4;) { range >>= 1; if (r >> i & 1) low += range; while (range < 1u << 24) { range <<= 8; shiftLow(); } }
                rtree(p.align, 4, (int)(r & 15));
            }
        }
        rep[3] = rep[2]; rep[2] = rep[1]; rep[1] = rep[0]; rep[0] = dist;
    }
    /** Writes from `at` up to `end`, or stops when the output is nearly `room` bytes; returns the new position. */
    size_t run(size_t at, size_t end, size_t room) {
        uint32_t dist = 0, nextDist = 0;
        int next = -1;
        while (at < end && out.size() + (size_t)cacheSize + 64 < room) {
            const size_t most = std::min<size_t>({273, n - at, end - at});
            int bestRep = 0, which = 0;
            for (int k = 0; k < 4; k++) if (rep[k] < at) { const int l = same(at - rep[k] - 1, at, most); if (l > bestRep) { bestRep = l; which = k; } }
            int len = next >= 0 ? next : find(at, dist);
            if (next >= 0) dist = nextDist;
            next = -1;
            len = (int)std::min<size_t>((size_t)len, most);
            if (bestRep >= 2 && (bestRep + 1 >= len || (bestRep + 2 >= len && dist > 1u << 9) || (bestRep + 3 >= len && dist > 1u << 15))) { repeat(at, which, bestRep); at += (size_t)bestRep; continue; }
            if (len >= 3 && len < nice && at + 1 < end) {           // is it better to start one byte later?
                next = find(at + 1, nextDist);
                if (next > len || (next == len && nextDist < dist >> 7)) len = 0;
                else next = -1;
            }
            if (len >= 3) { match(at, dist, len); at += (size_t)len; continue; }
            if (at && rep[0] < at && d[at] == d[at - rep[0] - 1] && bestRep == 1 && which == 0) repeat(at, 0, 1);
            else literal(at);
            at++;
        }
        return at;
    }
};
void put32(std::string& s, uint32_t v) { for (int i = 0; i < 4; i++) s += (char)(v >> (8 * i)); }
void putVar(std::string& s, uint64_t v) { while (v >= 128) { s += (char)(v | 128); v >>= 7; } s += (char)v; }
int dictByte(uint32_t dict) { int b = 0; while (b < 40 && ((2u | (b & 1)) << (b / 2 + 11)) < dict) b++; return b; }
std::string lzma2Encode(const std::string& in, LzmaEncoder& z) {
    std::string o;
    size_t at = 0;
    bool first = true, needState = true;
    while (at < in.size()) {
        const size_t end = std::min(in.size(), at + (1u << 21));
        const Probs saved = z.p;
        const int state = z.state;
        uint32_t rep[4];
        std::copy(z.rep, z.rep + 4, rep);
        if (needState) z.resetState();
        z.resetRange();
        size_t to = z.run(at, end, 65536);
        z.flush();
        if (z.out.size() >= to - at || z.out.size() > 65536) {       // not worth it: plain bytes
            to = std::min(to, at + 65536);
            o += (char)(first ? 1 : 2);
            o += (char)((to - at - 1) >> 8); o += (char)(to - at - 1);
            o.append(in, at, to - at);
            z.p = saved; z.state = state;
            std::copy(rep, rep + 4, z.rep);
            needState = true;
        } else {
            const size_t full = to - at - 1, packed = z.out.size() - 1;
            o += (char)(0x80 | (first ? 3 : needState ? 2 : 0) << 5 | (full >> 16));
            o += (char)(full >> 8); o += (char)full; o += (char)(packed >> 8); o += (char)packed;
            if (first || needState) o += (char)((z.pr.pb * 5 + z.pr.lp) * 9 + z.pr.lc);
            o += z.out;
            needState = false;
        }
        first = false;
        at = to;
    }
    o += '\0';
    return o;
}
struct Preset { uint32_t dict; int depth, nice; };
Preset preset(int level) { static const Preset t[10] = {{1u << 18, 4, 32}, {1u << 20, 8, 48}, {1u << 21, 16, 64}, {1u << 22, 24, 96}, {1u << 22, 48, 128}, {1u << 23, 96, 192}, {1u << 23, 160, 273}, {1u << 24, 256, 273}, {1u << 25, 400, 273}, {1u << 26, 600, 273}}; return t[level]; }
std::string xzEncode(const std::string& in, int check, int level, std::string (*sha)(const std::string&)) {
    std::string o(XZ_MAGIC, 6);
    std::string flags{'\0', (char)check};
    o += flags;
    put32(o, crc32((const uint8_t*)flags.data(), 2));
    std::vector<std::pair<uint64_t, uint64_t>> blocks;
    if (!in.empty()) {
        const Preset pre = preset(level);
        const uint32_t dict = std::max<uint32_t>(4096, (uint32_t)std::min<size_t>(pre.dict, std::bit_ceil(in.size())));
        std::string head{'\x02', '\0', '\x21', '\x01', (char)dictByte(dict), '\0', '\0', '\0'};
        put32(head, crc32((const uint8_t*)head.data(), head.size()));
        LzmaEncoder z((const uint8_t*)in.data(), in.size(), dict, pre.depth, pre.nice);
        const std::string body = lzma2Encode(in, z);
        o += head + body;
        while (o.size() % 4) o += '\0';
        size_t cs = 0;
        if (check == 1) { put32(o, crc32((const uint8_t*)in.data(), in.size())); cs = 4; }
        else if (check == 4) { const uint64_t c = crc64((const uint8_t*)in.data(), in.size()); put32(o, (uint32_t)c); put32(o, (uint32_t)(c >> 32)); cs = 8; }
        else if (check == 10) { o += sha(in); cs = 32; }
        blocks.push_back({head.size() + body.size() + cs, in.size()});
    }
    std::string index(1, '\0');
    putVar(index, blocks.size());
    for (auto& [a, b] : blocks) { putVar(index, a); putVar(index, b); }
    while (index.size() % 4) index += '\0';
    put32(index, crc32((const uint8_t*)index.data(), index.size()));
    o += index;
    std::string foot;
    put32(foot, (uint32_t)(index.size() / 4 - 1));
    foot += flags;
    put32(o, crc32((const uint8_t*)foot.data(), foot.size()));
    return o + foot + "YZ";
}
std::string aloneEncode(const std::string& in, int level, bool raw) {
    const Preset pre = preset(level);
    std::string o;
    LzmaEncoder z((const uint8_t*)in.data(), in.size(), pre.dict, pre.depth, pre.nice);
    o += (char)((z.pr.pb * 5 + z.pr.lp) * 9 + z.pr.lc);
    put32(o, pre.dict);
    o.append(8, '\xFF');
    z.resetState();
    z.run(0, in.size(), SIZE_MAX);
    // the end mark: a match with the distance 2^32
    const int ps = (int)(in.size() & 3);
    z.bit(z.p.isMatch[z.state][ps], 1); z.bit(z.p.isRep[z.state], 0);
    z.length(z.p.len, 0, ps);
    z.tree(z.p.slot[0], 6, 63);
    for (int i = 0; i < 26; i++) { z.range >>= 1; z.low += z.range; while (z.range < 1u << 24) { z.range <<= 8; z.shiftLow(); } }
    z.rtree(z.p.align, 4, 15);
    z.flush();
    (void)raw;
    return o + z.out;
}
}  // namespace

std::string sha256Of(const std::string& s);

void installPack(VM& vm) {
    ObjDict* m = vm.module("_pack");
    auto def = [&](const char* name, NativeFn fn) { m->set(vm.strv(name), Value::obj(vm.alloc<ObjNative>(name, fn))); };
    auto data = [](VM& vm, Value v) -> const std::string& { if (!isType(v, OT::Bytes)) vm.fail("TypeError", "a bytes-like object is required"); return ((ObjBytes*)v.o())->data; };
    // work is paid for by the sizes, so a small "bomb" cannot escape the limits
    static const auto room = [](VM& vm) { return std::min<size_t>(vm.limits.maxString, (size_t)std::max<int64_t>(0, std::min<int64_t>(vm.instructionsLeft, INT64_MAX / 4)) * 4); };
    auto result = [](VM& vm, std::string s, size_t used, int extra) {
        ObjList* l = vm.list();
        l->tuple = true;
        vm.budget((int64_t)s.size() / 4 + (int64_t)used / 4 + 1);
        VM::RootScope keep(vm);
        vm.roots.push_back(Value::obj(l));
        l->v.push_back(vm.bytes(std::move(s)));
        l->v.push_back(Value::num((double)used));
        l->v.push_back(Value::num(extra));
        return Value::obj(l);
    };
    auto broken = [](VM& vm, const Bad& b) -> Value { if (b.more) return Value::nil(); vm.fail(std::string(b.what) == "the result is too big" ? "MemoryError" : "ValueError", b.what); };
    def("bz2_encode", [data](VM& vm, int, Value* a, const KwArgs*) { vm.budget((int64_t)data(vm, a[0]).size() / 2 + 1); return vm.bytes(bzEncode(data(vm, a[0]), (int)vm.intArg(a[1], "compress"))); });
    def("bz2_decode", [data, result, broken](VM& vm, int, Value* a, const KwArgs*) {        // (data, bytes used, 0), None: more input is needed
        size_t used = 0;
        try { std::string o = bzDecode(data(vm, a[0]), room(vm), used); return result(vm, std::move(o), used, 0); } catch (Bad& b) { return broken(vm, b); }
    });
    def("bz2_ends", [data](VM& vm, int, Value* a, const KwArgs*) {        // can a stream end in this piece?
        uint64_t w = 0;
        for (unsigned char c : data(vm, a[0])) { for (int i = 7; i >= 0; i--) { w = (w << 1 | (c >> i & 1)) & 0xFFFFFFFFFFFFull; if (w == BZ_END) return Value::boolean(true); } }
        return Value::boolean(false);
    });
    def("lzma_encode", [data](VM& vm, int, Value* a, const KwArgs*) {      // data, alone?, check, preset
        const int check = (int)vm.intArg(a[2], "compress"), level = (int)vm.intArg(a[3], "compress") & 31;
        if (level > 9) vm.fail("ValueError", "Invalid or unsupported options");
        const std::string& s = data(vm, a[0]);
        vm.budget((int64_t)s.size() + 1);
        if (s.size() >= INT32_MAX) vm.fail("MemoryError", "too much data");
        return vm.bytes(vm.truthy(a[1]) ? aloneEncode(s, level, false) : xzEncode(s, check, level, sha256Of));
    });
    def("lzma_decode", [data, result, broken](VM& vm, int, Value* a, const KwArgs*) {       // data, alone? → (data, bytes used, check)
        size_t used = 0;
        int check = 0;
        const std::string& s = data(vm, a[0]);
        try { std::string o = vm.truthy(a[1]) ? aloneDecode(s, room(vm), used) : xzDecode(s, room(vm), used, check, sha256Of); return result(vm, std::move(o), used, check); }
        catch (Bad& b) { return broken(vm, b); }
    });
}

}  // namespace vx
