/** Case and normal forms of whole texts, and the natives of the module `unicodedata`. */
#include "unicode.h"

#include "vx.h"

namespace vx::uni {

namespace {

bool put(std::vector<uint32_t>& out, const Expansion* e) { if (!e) return false; for (uint32_t k = 0; k < e->n; k++) out.push_back(POOL[e->at + k]); return true; }
std::string text(const std::vector<uint32_t>& v) { std::string s; s.reserve(v.size()); for (uint32_t c : v) encode(s, c); return s; }
bool ascii(const std::string& s) { for (unsigned char c : s) if (c > 127) return false; return true; }

bool cased(uint32_t c) { return flags(c) & (F_LOWER | F_UPPER | F_TITLE); }
/** Marks and signs that do not separate the letters of a word when its final sigma is looked for. */
bool ignorable(uint32_t c) {
    if (c == '\'' || c == '.' || c == ':' || c == '^' || c == '`' || c == 0xA8 || c == 0xAD || c == 0xAF || c == 0xB4 || c == 0xB7 || c == 0xB8 || c == 0x2019 || c == 0x2018 || c == 0x2027) return true;
    if (c < 128) return false;
    const std::string cat = CATEGORIES[run(CATEGORY, CATEGORY_N, c)];
    return cat == "Mn" || cat == "Me" || cat == "Cf" || cat == "Lm" || cat == "Sk";
}
void lowerTo(std::vector<uint32_t>& out, const std::vector<uint32_t>& s, size_t i) {
    const uint32_t c = s[i];
    if (c == 0x3A3) {                       // Σ at the end of a word is ς
        size_t a = i, b = i + 1;
        while (a > 0 && ignorable(s[a - 1])) a--;
        while (b < s.size() && ignorable(s[b])) b++;
        out.push_back(a > 0 && cased(s[a - 1]) && !(b < s.size() && cased(s[b])) ? 0x3C2 : 0x3C3);
    } else if (c < 128 || !put(out, expansion(LOWER_FULL, LOWER_FULL_N, c))) out.push_back(toLower(c));
}
void upperTo(std::vector<uint32_t>& out, uint32_t c) { if (c < 128 || !put(out, expansion(UPPER_FULL, UPPER_FULL_N, c))) out.push_back(toUpper(c)); }
void titleTo(std::vector<uint32_t>& out, uint32_t c) { if (c < 128 || !put(out, expansion(TITLE_FULL, TITLE_FULL_N, c))) out.push_back(toTitle(c)); }

}  // namespace

std::string upper(const std::string& s) {
    if (ascii(s)) { std::string t = s; for (char& c : t) if (c >= 'a' && c <= 'z') c = (char)(c - 32); return t; }
    std::vector<uint32_t> out;
    for (uint32_t c : decode(s)) upperTo(out, c);
    return text(out);
}
std::string lower(const std::string& s) {
    if (ascii(s)) { std::string t = s; for (char& c : t) if (c >= 'A' && c <= 'Z') c = (char)(c + 32); return t; }
    const auto v = decode(s);
    std::vector<uint32_t> out;
    for (size_t i = 0; i < v.size(); i++) lowerTo(out, v, i);
    return text(out);
}
std::string title(const std::string& s) {
    const auto v = decode(s);
    std::vector<uint32_t> out;
    bool inWord = false;
    for (size_t i = 0; i < v.size(); i++) { if (inWord) lowerTo(out, v, i); else titleTo(out, v[i]); inWord = cased(v[i]); }
    return text(out);
}
std::string capitalize(const std::string& s) {
    const auto v = decode(s);
    std::vector<uint32_t> out;
    for (size_t i = 0; i < v.size(); i++) if (i) lowerTo(out, v, i); else titleTo(out, v[i]);
    return text(out);
}
std::string swapcase(const std::string& s) {
    const auto v = decode(s);
    std::vector<uint32_t> out;
    for (size_t i = 0; i < v.size(); i++) if (isUpper(v[i])) lowerTo(out, v, i); else if (isLower(v[i])) upperTo(out, v[i]); else out.push_back(v[i]);
    return text(out);
}
std::string casefold(const std::string& s) {
    if (ascii(s)) return lower(s);
    std::vector<uint32_t> out;
    for (uint32_t c : decode(s)) if (c < 128 || !put(out, expansion(FOLD, FOLD_N, c))) { if (c < 128 || !put(out, expansion(LOWER_FULL, LOWER_FULL_N, c))) out.push_back(toLower(c)); }
    return text(out);
}

namespace {
constexpr uint32_t SB = 0xAC00, LB = 0x1100, VB = 0x1161, TB = 0x11A7, LN = 19, VN = 21, TN = 28;     // Hangul syllables are computed
void decompose(uint32_t c, bool compat, std::vector<uint32_t>& out) {
    if (c < 0xA0) { out.push_back(c); return; }
    if (c >= SB && c < SB + LN * VN * TN) {
        const uint32_t s = c - SB;
        out.push_back(LB + s / (VN * TN));
        out.push_back(VB + s % (VN * TN) / TN);
        if (s % TN) out.push_back(TB + s % TN);
        return;
    }
    const Expansion* e = expansion(CANON, CANON_N, c);
    if (!e && compat) e = expansion(COMPAT, COMPAT_N, c);
    if (!e) { out.push_back(c); return; }
    for (uint32_t k = 0; k < e->n; k++) decompose(POOL[e->at + k], compat, out);
}
uint32_t compose(uint32_t a, uint32_t b) {
    if (a >= LB && a < LB + LN && b >= VB && b < VB + VN) return SB + ((a - LB) * VN + (b - VB)) * TN;
    if (a >= SB && a < SB + LN * VN * TN && (a - SB) % TN == 0 && b > TB && b < TB + TN) return a + (b - TB);
    size_t lo = 0, hi = COMPOSE_N;
    while (lo < hi) { const size_t mid = (lo + hi) / 2; if (COMPOSE[mid].a < a || (COMPOSE[mid].a == a && COMPOSE[mid].b < b)) lo = mid + 1; else hi = mid; }
    return lo < COMPOSE_N && COMPOSE[lo].a == a && COMPOSE[lo].b == b ? COMPOSE[lo].c : 0;
}
}  // namespace

std::vector<uint32_t> normalize(const std::vector<uint32_t>& s, bool comp, bool compat) {
    std::vector<uint32_t> v;
    for (uint32_t c : s) decompose(c, compat, v);
    std::vector<uint8_t> cls(v.size());
    for (size_t i = 0; i < v.size(); i++) cls[i] = v[i] < 0x300 ? 0 : (uint8_t)run(COMBINING, COMBINING_N, v[i]);
    for (size_t i = 0; i < v.size();) {             // marks in canonical order
        if (!cls[i]) { i++; continue; }
        size_t j = i;
        while (j < v.size() && cls[j]) j++;
        std::vector<std::pair<uint8_t, uint32_t>> m;
        for (size_t k = i; k < j; k++) m.push_back({cls[k], v[k]});
        std::stable_sort(m.begin(), m.end(), [](auto& x, auto& y) { return x.first < y.first; });
        for (size_t k = i; k < j; k++) { cls[k] = m[k - i].first; v[k] = m[k - i].second; }
        i = j;
    }
    if (!comp) return v;
    std::vector<uint32_t> out;
    size_t starter = SIZE_MAX;
    int last = -1;                                  // class of the character kept last after the starter
    for (size_t i = 0; i < v.size(); i++) {
        if (starter != SIZE_MAX && (last == -1 || last < cls[i]) && !(last == 0)) {
            if (const uint32_t c = compose(out[starter], v[i])) { out[starter] = c; continue; }
        }
        if (cls[i] == 0) { starter = out.size(); last = -1; } else last = cls[i];
        out.push_back(v[i]);
    }
    return out;
}

// ---------------------------------------------------------------- names
namespace {
inline uint32_t byteAt(const uint64_t* d, size_t i) { return (uint32_t)(d[i >> 3] >> (56 - 8 * (i & 7))) & 255u; }

struct Names {
    std::vector<std::string> words;
    std::vector<std::pair<uint32_t, uint32_t>> marks;        // every 64th name: its character and its place in NAME_DATA
    Names() {
        std::string w;
        for (size_t i = 0; i < NAME_WORDS_N; i++) { const char c = (char)byteAt(NAME_WORDS, i); if (c == '\n') { words.push_back(w); w.clear(); } else w += c; }
        size_t n = 0;
        walk(0, 0, [&](uint32_t c, size_t from, size_t) { if (n++ % 64 == 0) marks.push_back({c, (uint32_t)from}); return true; });
    }
    /** Calls f(character, first byte of its words, end) until it returns false. `c`: the character at `i` when there is no gap mark. */
    template <class F> static void walk(size_t i, uint32_t c, F f) {
        while (i < NAME_DATA_N) {
            if (byteAt(NAME_DATA, i) == 254) { c = byteAt(NAME_DATA, i + 1) << 16 | byteAt(NAME_DATA, i + 2) << 8 | byteAt(NAME_DATA, i + 3); i += 4; }
            const size_t from = i;
            for (uint32_t b; (b = byteAt(NAME_DATA, i)) != 255; i++) if (b >= NAME_ONE) i++;
            if (!f(c, from, i)) return;
            i++;
            c++;
        }
    }
    static uint32_t word(size_t& i) {
        const uint32_t b = byteAt(NAME_DATA, i++);
        return b < NAME_ONE ? b : NAME_ONE + ((b - NAME_ONE) << 8 | byteAt(NAME_DATA, i++));
    }
};
const Names& names() { static const Names n; return n; }

constexpr const char* HL[] = {"G", "GG", "N", "D", "DD", "R", "M", "B", "BB", "S", "SS", "", "J", "JJ", "C", "K", "T", "P", "H"};
constexpr const char* HV[] = {"A", "AE", "YA", "YAE", "EO", "E", "YEO", "YE", "O", "WA", "WAE", "OE", "YO", "U", "WEO", "WE", "WI", "YU", "EU", "YI", "I"};
constexpr const char* HT[] = {"", "G", "GG", "GS", "N", "NJ", "NH", "D", "L", "LG", "LM", "LB", "LS", "LT", "LP", "LH", "M", "B", "BS", "S", "SS", "NG", "J", "C", "K", "T", "P", "H"};
std::string hex(uint32_t c) { char b[12]; snprintf(b, sizeof b, "%04X", c); return b; }
std::string encoded(uint32_t c) { std::string s; encode(s, c); return s; }
}  // namespace

std::string nameOf(uint32_t c) {
    if (c >= 0xAC00 && c <= 0xD7A3) { const uint32_t i = c - 0xAC00; return std::string("HANGUL SYLLABLE ") + HL[i / 588] + HV[i % 588 / 28] + HT[i % 28]; }
    for (size_t i = 0; i < NAME_RANGES_N; i++) if (c >= NAME_RANGES[i].from && c <= NAME_RANGES[i].to) return NAME_RANGES[i].prefix + hex(c);
    const Names& n = names();
    auto it = std::upper_bound(n.marks.begin(), n.marks.end(), c, [](uint32_t x, const auto& m) { return x < m.first; });
    if (it == n.marks.begin()) return "";
    std::string out;
    Names::walk((it - 1)->second, (it - 1)->first, [&](uint32_t k, size_t i, size_t end) {
        if (k < c) return true;
        if (k == c) while (i < end) { if (!out.empty()) out += ' '; out += n.words[Names::word(i)]; }
        return false;
    });
    return out;
}
std::string byName(const std::string& given, bool sequences) {
    std::string s = given;
    if (s.size() > 256) return "";
    for (char& c : s) if (c >= 'a' && c <= 'z') c -= 32;
    {
        size_t lo = 0, hi = NAME_ALIASES_N;
        while (lo < hi) { const size_t mid = (lo + hi) / 2; if (s.compare(NAME_ALIASES[mid].name) > 0) lo = mid + 1; else hi = mid; }
        if (lo < NAME_ALIASES_N && s == NAME_ALIASES[lo].name) {
            const std::string t = NAME_ALIASES[lo].text[0] ? NAME_ALIASES[lo].text : std::string(1, '\0');
            size_t chars = 0;
            for (char c : t) chars += ((unsigned char)c & 0xC0) != 0x80;
            return chars == 1 || sequences ? t : "";
        }
    }
    const size_t dash = s.rfind('-');
    if (dash != std::string::npos && s.size() - dash - 1 >= 4 && s.size() - dash - 1 <= 6) {
        const uint32_t c = (uint32_t)strtoul(s.c_str() + dash + 1, nullptr, 16);
        for (size_t i = 0; i < NAME_RANGES_N; i++) if (c >= NAME_RANGES[i].from && c <= NAME_RANGES[i].to && s == NAME_RANGES[i].prefix + hex(c)) return encoded(c);
    }
    if (s.rfind("HANGUL SYLLABLE ", 0) == 0) { for (uint32_t c = 0xAC00; c <= 0xD7A3; c++) if (nameOf(c) == s) return encoded(c); return ""; }
    const Names& n = names();
    std::vector<uint32_t> want;
    for (size_t i = 0; i <= s.size();) {
        const size_t e = std::min(s.find(' ', i), s.size());
        const std::string w = s.substr(i, e - i);
        const size_t k = (size_t)(std::find(n.words.begin(), n.words.end(), w) - n.words.begin());
        if (k == n.words.size()) return "";
        want.push_back((uint32_t)k);
        i = e + 1;
    }
    std::string out;
    Names::walk(0, 0, [&](uint32_t c, size_t i, size_t end) {
        for (uint32_t w : want) if (i >= end || Names::word(i) != w) return true;
        if (i != end) return true;
        out = encoded(c);
        return false;
    });
    return out;
}

}  // namespace vx::uni

namespace vx {

/** __uni(what, character or text, …) for unicodedata.vx */
void VM::installUnicodeNatives() {
    defineNative("__uni", [](VM& vm, int argc, Value* a, const KwArgs*) {
        const int64_t what = vm.intArg(a[0], "unicodedata");
        if (argc < 2 || !a[1].isObj() || a[1].o()->type != OT::Str) vm.fail("TypeError", "argument must be a unicode character, not " + std::string(vm.typeName(a[1])));
        const auto v = uni::decode(((ObjStr*)a[1].o())->s);
        vm.budget((int64_t)v.size() + 1);
        if (what == 9) {                            // normal form
            const int64_t form = vm.intArg(a[2], "form");
            std::string s;
            for (uint32_t c : uni::normalize(v, form & 1, form & 2)) uni::encode(s, c);
            if (s.size() > vm.limits.maxString) vm.error("String would be too long");
            return vm.strv(s);
        }
        if (what == 12) { vm.budget(20000); const std::string t = uni::byName(((ObjStr*)a[1].o())->s, true); return t.empty() ? Value::nil() : vm.strv(t); }
        if (v.size() != 1) vm.fail("TypeError", "argument must be a unicode character, not a string of length " + std::to_string(v.size()));
        const uint32_t c = v[0];
        switch (what) {
            case 0: return vm.strv(uni::CATEGORIES[uni::run(uni::CATEGORY, uni::CATEGORY_N, c)]);
            case 1: return Value::num(uni::run(uni::COMBINING, uni::COMBINING_N, c));
            case 2: return vm.strv(uni::WIDTHS[uni::run(uni::WIDTH, uni::WIDTH_N, c)]);
            case 3: return vm.strv(uni::BIDIS[uni::run(uni::BIDI, uni::BIDI_N, c)]);
            case 4: return Value::num(uni::run(uni::MIRRORED, uni::MIRRORED_N, c));
            case 5: { const int d = uni::decimal(c); return d < 0 ? Value::nil() : Value::num(d); }
            case 6: { const int d = uni::decimal(c); if (d >= 0) return Value::num(d); auto* n = uni::numeric(c); return n && n->digit ? Value::num((double)n->n) : Value::nil(); }
            case 7: { const int d = uni::decimal(c); if (d >= 0) return Value::fnum(d); auto* n = uni::numeric(c); return n ? Value::fnum((double)n->n / n->d) : Value::nil(); }
            case 11: { const std::string n = uni::nameOf(c); return n.empty() ? Value::nil() : vm.strv(n); }
            case 8: {
                std::string s;
                auto* e = uni::expansion(uni::CANON, uni::CANON_N, c);
                if (!e) { e = uni::expansion(uni::COMPAT, uni::COMPAT_N, c); if (e) s = uni::COMPAT_KINDS[uni::COMPAT_KIND[e - uni::COMPAT]]; }
                char b[16];
                if (e) for (uint32_t k = 0; k < e->n; k++) { snprintf(b, sizeof b, "%s%04X", s.empty() ? "" : " ", uni::POOL[e->at + k]); s += b; }
                return vm.strv(s);
            }
            default: return vm.strv(uni::VERSION);
        }
    });
}

}  // namespace vx
