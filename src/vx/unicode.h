// Unicode: UTF-8, properties of characters, case and normal forms. The tables in unidata.cpp are generated (tools/gen_unicode.py).
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vx {
size_t findIn(std::string_view h, std::string_view n, size_t from = 0);                    // text.cpp
size_t rfindIn(std::string_view h, std::string_view n, size_t last);
}
namespace vx::uni {

inline std::vector<uint32_t> decode(const std::string& s) {
    std::vector<uint32_t> out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp;
        size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
        if (i + len > s.size()) len = 1;
        if (len == 1) cp = c;
        else {
            cp = c & (0x7F >> len);
            for (size_t k = 1; k < len; k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        }
        out.push_back(cp);
        i += len;
    }
    return out;
}

inline void encode(std::string& out, uint32_t c) {
    if (c < 0x80) out += (char)c;
    else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 63)); out += (char)(0x80 | (c & 63)); }
    else { out += (char)(0xF0 | (c >> 18)); out += (char)(0x80 | ((c >> 12) & 63)); out += (char)(0x80 | ((c >> 6) & 63)); out += (char)(0x80 | (c & 63)); }
}

// ---- tables of unidata.cpp (generated)
struct CaseRun { uint32_t first, last, step; int32_t distance; };
struct Expansion { uint32_t c, at, n; };
struct Pair { uint32_t a, b, c; };
struct Numeric { uint32_t c; int64_t n; int32_t d, digit; };
extern const char* const VERSION;
extern const char* const CATEGORIES[]; extern const char* const WIDTHS[]; extern const char* const BIDIS[]; extern const char* const COMPAT_KINDS[];
extern const uint32_t CATEGORY[], FLAGS[], COMBINING[], WIDTH[], BIDI[], MIRRORED[], ZEROS[], POOL[];
extern const size_t CATEGORY_N, FLAGS_N, COMBINING_N, WIDTH_N, BIDI_N, MIRRORED_N, ZEROS_N;
extern const CaseRun UPPER[], LOWER[], TITLE[];
extern const size_t UPPER_N, LOWER_N, TITLE_N;
extern const Expansion UPPER_FULL[], LOWER_FULL[], TITLE_FULL[], FOLD[], CANON[], COMPAT[];
extern const size_t UPPER_FULL_N, LOWER_FULL_N, TITLE_FULL_N, FOLD_N, CANON_N, COMPAT_N;
extern const uint8_t COMPAT_KIND[];
extern const Pair COMPOSE[];
extern const size_t COMPOSE_N;
extern const Numeric NUMERIC[];
extern const size_t NUMERIC_N;

/** Value of the run that holds c in a table of (start << 8 | value). */
inline uint32_t run(const uint32_t* t, size_t n, uint32_t c) {
    size_t lo = 0, hi = n;
    while (hi - lo > 1) { const size_t mid = (lo + hi) / 2; if (t[mid] >> 8 <= c) lo = mid; else hi = mid; }
    return t[lo] & 255;
}
inline uint32_t mapped(const CaseRun* t, size_t n, uint32_t c) {
    size_t lo = 0, hi = n;
    while (lo < hi) { const size_t mid = (lo + hi) / 2; if (t[mid].last < c) lo = mid + 1; else hi = mid; }
    return lo < n && c >= t[lo].first && (c - t[lo].first) % t[lo].step == 0 ? (uint32_t)((int32_t)c + t[lo].distance) : c;
}
inline const Expansion* expansion(const Expansion* t, size_t n, uint32_t c) {
    size_t lo = 0, hi = n;
    while (lo < hi) { const size_t mid = (lo + hi) / 2; if (t[mid].c < c) lo = mid + 1; else hi = mid; }
    return lo < n && t[lo].c == c ? &t[lo] : nullptr;
}
enum Flag : uint32_t { F_LOWER = 1, F_UPPER = 2, F_TITLE = 4, F_PRINT = 8, F_SPACE = 16, F_START = 32, F_CONTINUE = 64, F_ALPHA = 128 };
uint32_t flagsSlow(uint32_t c);
inline uint32_t flags(uint32_t c) {
    if (c < 128) {
        if (c >= 'a' && c <= 'z') return F_LOWER | F_PRINT | F_START | F_CONTINUE | F_ALPHA;
        if (c >= 'A' && c <= 'Z') return F_UPPER | F_TITLE | F_PRINT | F_START | F_CONTINUE | F_ALPHA;
        if (c >= '0' && c <= '9') return F_PRINT | F_CONTINUE;
        if (c == '_') return F_PRINT | F_START | F_CONTINUE;
        return (c >= 32 && c < 127 ? F_PRINT : 0u) | (c == ' ' || (c >= 9 && c <= 13) || (c >= 28 && c <= 31) ? F_SPACE : 0u);
    }
    return run(FLAGS, FLAGS_N, c);
}
/** One character to one character; upper() and lower() of whole texts are in text.cpp (ß → SS). */
inline uint32_t toUpper(uint32_t c) { return c < 128 ? (c >= 'a' && c <= 'z' ? c - 32 : c) : mapped(UPPER, UPPER_N, c); }
inline uint32_t toLower(uint32_t c) { return c < 128 ? (c >= 'A' && c <= 'Z' ? c + 32 : c) : c == 0x130 ? 'i' : mapped(LOWER, LOWER_N, c); }
inline uint32_t toTitle(uint32_t c) { return c < 128 ? toUpper(c) : mapped(TITLE, TITLE_N, c); }
inline bool isAlpha(uint32_t c) { return flags(c) & F_ALPHA; }
inline bool isUpper(uint32_t c) { return flags(c) & F_UPPER; }
inline bool isLower(uint32_t c) { return flags(c) & F_LOWER; }
inline bool isSpace(uint32_t c) { return flags(c) & F_SPACE; }
inline bool isPrintable(uint32_t c) { return flags(c) & F_PRINT; }
/** Value of a decimal digit of any script, or -1. */
inline int decimal(uint32_t c) {
    if (c < 128) return c >= '0' && c <= '9' ? (int)(c - '0') : -1;
    size_t lo = 0, hi = ZEROS_N;
    while (hi - lo > 1) { const size_t mid = (lo + hi) / 2; if (ZEROS[mid] <= c) lo = mid; else hi = mid; }
    return c >= ZEROS[lo] && c - ZEROS[lo] < 10 ? (int)(c - ZEROS[lo]) : -1;
}
inline bool isDecimal(uint32_t c) { return decimal(c) >= 0; }
inline const Numeric* numeric(uint32_t c) {
    if (c < 128) return nullptr;
    size_t lo = 0, hi = NUMERIC_N;
    while (lo < hi) { const size_t mid = (lo + hi) / 2; if (NUMERIC[mid].c < c) lo = mid + 1; else hi = mid; }
    return lo < NUMERIC_N && NUMERIC[lo].c == c ? &NUMERIC[lo] : nullptr;
}
inline bool isNumber(uint32_t c) { return numeric(c) != nullptr; }
inline bool isDigit(uint32_t c) { if (isDecimal(c)) return true; auto* n = numeric(c); return n && n->digit; }

std::string upper(const std::string& s);
std::string lower(const std::string& s);
std::string title(const std::string& s);
std::string capitalize(const std::string& s);
std::string swapcase(const std::string& s);
std::string casefold(const std::string& s);
/** Names of characters (uninames.cpp). */
struct NameRange { uint32_t from, to; const char* prefix; };
struct NameAlias { const char *name, *text; };
extern const uint32_t NAME_ONE;
extern const size_t NAME_WORDS_N, NAME_DATA_N, NAME_RANGES_N, NAME_ALIASES_N;
extern const uint64_t NAME_WORDS[], NAME_DATA[];
extern const NameRange NAME_RANGES[];
extern const NameAlias NAME_ALIASES[];
/** The name of a character, "" when it has none. */
std::string nameOf(uint32_t c);
/** The text (UTF-8) with this name or alias in any case, "" when there is none. sequences: names of several characters count too. */
std::string byName(const std::string& name, bool sequences);
/** NFC, NFD, NFKC or NFKD. */
std::vector<uint32_t> normalize(const std::vector<uint32_t>& s, bool compose, bool compat);

}  // namespace vx::uni
