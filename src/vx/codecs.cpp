// Text encodings: str.encode(), bytes.decode().
#include <algorithm>
#include <map>

#include "native.h"
#include "unicode.h"

namespace vx {
namespace {

enum class Enc { Utf8, Utf8Sig, Ascii, Latin1, Utf16, Utf16le, Utf16be, Utf32, Utf32le, Utf32be, Cp1250, Cp1252, Cp437 };

// characters 0x80–0xFF of the single-byte pages; 0 = undefined
const uint16_t CP1252[32] = {0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0, 0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};
const uint16_t CP1250[128] = {
    0x20AC, 0, 0x201A, 0, 0x201E, 0x2026, 0x2020, 0x2021, 0, 0x2030, 0x0160, 0x2039, 0x015A, 0x0164, 0x017D, 0x0179, 0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0, 0x2122, 0x0161, 0x203A, 0x015B, 0x0165, 0x017E, 0x017A,
    0xA0, 0x02C7, 0x02D8, 0x0141, 0xA4, 0x0104, 0xA6, 0xA7, 0xA8, 0xA9, 0x015E, 0xAB, 0xAC, 0xAD, 0xAE, 0x017B, 0xB0, 0xB1, 0x02DB, 0x0142, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0x0105, 0x015F, 0xBB, 0x013D, 0x02DD, 0x013E, 0x017C,
    0x0154, 0xC1, 0xC2, 0x0102, 0xC4, 0x0139, 0x0106, 0xC7, 0x010C, 0xC9, 0x0118, 0xCB, 0x011A, 0xCD, 0xCE, 0x010E, 0x0110, 0x0143, 0x0147, 0xD3, 0xD4, 0x0150, 0xD6, 0xD7, 0x0158, 0x016E, 0xDA, 0x0170, 0xDC, 0xDD, 0x0162, 0xDF,
    0x0155, 0xE1, 0xE2, 0x0103, 0xE4, 0x013A, 0x0107, 0xE7, 0x010D, 0xE9, 0x0119, 0xEB, 0x011B, 0xED, 0xEE, 0x010F, 0x0111, 0x0144, 0x0148, 0xF3, 0xF4, 0x0151, 0xF6, 0xF7, 0x0159, 0x016F, 0xFA, 0x0171, 0xFC, 0xFD, 0x0163, 0x02D9};
const uint16_t CP437[128] = {
    0xC7, 0xFC, 0xE9, 0xE2, 0xE4, 0xE0, 0xE5, 0xE7, 0xEA, 0xEB, 0xE8, 0xEF, 0xEE, 0xEC, 0xC4, 0xC5, 0xC9, 0xE6, 0xC6, 0xF4, 0xF6, 0xF2, 0xFB, 0xF9, 0xFF, 0xD6, 0xDC, 0xA2, 0xA3, 0xA5, 0x20A7, 0x0192,
    0xE1, 0xED, 0xF3, 0xFA, 0xF1, 0xD1, 0xAA, 0xBA, 0xBF, 0x2310, 0xAC, 0xBD, 0xBC, 0xA1, 0xAB, 0xBB, 0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
    0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567, 0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
    0x03B1, 0xDF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0xB5, 0x03C4, 0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229, 0x2261, 0xB1, 0x2265, 0x2264, 0x2320, 0x2321, 0xF7, 0x2248, 0xB0, 0x2219, 0xB7, 0x221A, 0x207F, 0xB2, 0x25A0, 0xA0};

Enc lookup(VM& vm, const std::string& name) {
    std::string n;
    for (char c : name) if (std::isalnum((unsigned char)c)) n += (char)std::tolower((unsigned char)c);
    static const std::map<std::string, Enc> names = {
        {"utf8", Enc::Utf8}, {"u8", Enc::Utf8}, {"cp65001", Enc::Utf8}, {"utf8sig", Enc::Utf8Sig}, {"ascii", Enc::Ascii}, {"usascii", Enc::Ascii}, {"latin1", Enc::Latin1}, {"iso88591", Enc::Latin1}, {"l1", Enc::Latin1}, {"latin", Enc::Latin1},
        {"utf16", Enc::Utf16}, {"utf16le", Enc::Utf16le}, {"utf16be", Enc::Utf16be}, {"utf32", Enc::Utf32}, {"utf32le", Enc::Utf32le}, {"utf32be", Enc::Utf32be},
        {"cp1250", Enc::Cp1250}, {"windows1250", Enc::Cp1250}, {"cp1252", Enc::Cp1252}, {"windows1252", Enc::Cp1252}, {"cp437", Enc::Cp437}, {"437", Enc::Cp437}};
    auto it = names.find(n);
    if (it == names.end()) vm.fail("LookupError", "unknown encoding: " + name);
    return it->second;
}
const char* title(Enc e) {
    switch (e) {
        case Enc::Utf8: case Enc::Utf8Sig: return "utf-8";
        case Enc::Ascii: return "ascii";
        case Enc::Latin1: return "latin-1";
        case Enc::Utf16: case Enc::Utf16le: case Enc::Utf16be: return "utf-16";
        case Enc::Utf32: case Enc::Utf32le: case Enc::Utf32be: return "utf-32";
        default: return "charmap";
    }
}
uint32_t pageChar(Enc e, unsigned char c) {
    if (c < 0x80) return c;
    if (e == Enc::Cp1250) return CP1250[c - 0x80];
    if (e == Enc::Cp437) return CP437[c - 0x80];
    return c < 0xA0 ? CP1252[c - 0x80] : c;
}
[[noreturn]] void codecError(VM& vm, bool decode, Enc e, Value obj, size_t from, size_t to, const std::string& reason) {
    Value args[5] = {vm.strv(title(e)), obj, Value::num((double)from), Value::num((double)to), vm.strv(reason)};
    vm.throwValue(vm.callValue(Value::obj(vm.errClasses[decode ? "UnicodeDecodeError" : "UnicodeEncodeError"]), 5, args));
}
std::string hex(const char* f, uint32_t c) { char b[16]; snprintf(b, sizeof b, f, c); return b; }

}  // namespace

std::string encodeText(VM& vm, Value sv, const std::string& encoding, const std::string& errors) {
    const Enc e = lookup(vm, encoding);
    const std::string& s = ((ObjStr*)sv.o)->s;
    if (e == Enc::Utf8) return s;
    if (e == Enc::Utf8Sig) return "\xEF\xBB\xBF" + s;
    std::string out;
    auto put16 = [&](uint32_t u) { char a = (char)(u & 0xFF), b = (char)(u >> 8); if (e == Enc::Utf16be) std::swap(a, b); out += a; out += b; };
    auto put32 = [&](uint32_t u) { for (int i = 0; i < 4; i++) out += (char)(u >> (e == Enc::Utf32be ? 24 - 8 * i : 8 * i)); };
    if (e == Enc::Utf16) put16(0xFEFF);
    if (e == Enc::Utf32) put32(0xFEFF);
    size_t pos = 0;
    for (uint32_t c : uni::decode(s)) {
        if (e >= Enc::Utf16 && e <= Enc::Utf16be) { if (c >= 0x10000) { put16(0xD800 + ((c - 0x10000) >> 10)); put16(0xDC00 + ((c - 0x10000) & 0x3FF)); } else put16(c); }
        else if (e >= Enc::Utf32 && e <= Enc::Utf32be) put32(c);
        else {
            int b = -1;
            if (c < 0x80) b = (int)c;
            else if (e == Enc::Latin1) { if (c < 0x100) b = (int)c; }
            else if (e != Enc::Ascii) for (int i = 0x80; i < 0x100; i++) if (pageChar(e, (unsigned char)i) == c) { b = i; break; }
            if (b >= 0) out += (char)b;
            else if (errors == "ignore") {}
            else if (errors == "replace") out += '?';
            else if (errors == "xmlcharrefreplace") out += "&#" + std::to_string(c) + ";";
            else if (errors == "backslashreplace") out += c < 0x100 ? hex("\\x%02x", c) : c < 0x10000 ? hex("\\u%04x", c) : hex("\\U%08x", c);
            else codecError(vm, false, e, sv, pos, pos + 1, e == Enc::Ascii ? "ordinal not in range(128)" : e == Enc::Latin1 ? "ordinal not in range(256)" : "character maps to <undefined>");
        }
        if (out.size() > vm.limits.maxString) vm.error("bytes object too large");
        pos++;
    }
    return out;
}

std::string decodeText(VM& vm, Value bv, const std::string& encoding, const std::string& errors) {
    Enc e = lookup(vm, encoding);
    const std::string& d = ((ObjBytes*)bv.o)->data;
    std::string out;
    auto bad = [&](size_t from, size_t to, const std::string& reason) {
        if (errors == "ignore") return;
        if (errors == "replace") { uni::encode(out, 0xFFFD); return; }
        if (errors == "backslashreplace") { for (size_t i = from; i < to; i++) out += hex("\\x%02x", (unsigned char)d[i]); return; }
        codecError(vm, true, e, bv, from, to, reason);
    };
    size_t i = 0;
    if (e == Enc::Utf8Sig) { if (d.rfind("\xEF\xBB\xBF", 0) == 0) i = 3; e = Enc::Utf8; }
    if (e == Enc::Utf8) {
        // overlong forms, surrogates and out-of-range code points are invalid
        while (i < d.size()) {
            const unsigned char c = (unsigned char)d[i];
            if (c < 0x80) { size_t k = i; while (k < d.size() && (unsigned char)d[k] < 0x80) k++; out.append(d, i, k - i); i = k; continue; }
            const size_t len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
            if (len == 0 || c == 0xC0 || c == 0xC1 || c > 0xF4) { bad(i, i + 1, "invalid start byte"); i++; continue; }
            uint32_t cp = c & (0x7F >> len);
            size_t k = 1;
            for (; k < len && i + k < d.size(); k++) {
                const unsigned char x = (unsigned char)d[i + k];
                if ((x & 0xC0) != 0x80 || (k == 1 && ((c == 0xE0 && x < 0xA0) || (c == 0xED && x > 0x9F) || (c == 0xF0 && x < 0x90) || (c == 0xF4 && x > 0x8F)))) break;
                cp = (cp << 6) | (x & 0x3F);
            }
            if (k < len) { bad(i, i + k, i + k >= d.size() ? "unexpected end of data" : "invalid continuation byte"); i += k; continue; }
            out.append(d, i, len);
            i += len;
        }
        return out;
    }
    if (e >= Enc::Utf16 && e <= Enc::Utf16be) {
        bool be = e == Enc::Utf16be;
        if (e == Enc::Utf16 && d.size() >= 2) { if (d.rfind("\xFF\xFE", 0) == 0) i = 2; else if (d.rfind("\xFE\xFF", 0) == 0) { i = 2; be = true; } }
        auto unit = [&](size_t p) { return be ? (uint32_t)(unsigned char)d[p] << 8 | (unsigned char)d[p + 1] : (uint32_t)(unsigned char)d[p + 1] << 8 | (unsigned char)d[p]; };
        while (i < d.size()) {
            if (i + 1 >= d.size()) { bad(i, i + 1, "truncated data"); break; }
            uint32_t u = unit(i);
            if (u >= 0xD800 && u < 0xDC00) {
                if (i + 3 >= d.size()) { bad(i, d.size(), "unexpected end of data"); break; }
                const uint32_t v = unit(i + 2);
                if (v >= 0xDC00 && v < 0xE000) { uni::encode(out, 0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00)); i += 4; continue; }
                bad(i, i + 2, "illegal UTF-16 surrogate");
            } else if (u >= 0xDC00 && u < 0xE000) bad(i, i + 2, "illegal encoding");
            else uni::encode(out, u);
            i += 2;
        }
        return out;
    }
    if (e >= Enc::Utf32 && e <= Enc::Utf32be) {
        bool be = e == Enc::Utf32be;
        if (e == Enc::Utf32 && d.size() >= 4) { if (d.compare(0, 4, std::string("\xFF\xFE\0\0", 4)) == 0) i = 4; else if (d.compare(0, 4, std::string("\0\0\xFE\xFF", 4)) == 0) { i = 4; be = true; } }
        while (i < d.size()) {
            if (i + 4 > d.size()) { bad(i, d.size(), "truncated data"); break; }
            uint32_t u = 0;
            for (int k = 0; k < 4; k++) u |= (uint32_t)(unsigned char)d[i + (size_t)k] << (be ? 24 - 8 * k : 8 * k);
            if (u > 0x10FFFF || (u >= 0xD800 && u < 0xE000)) bad(i, i + 4, "code point not in range(0x110000)");
            else uni::encode(out, u);
            i += 4;
        }
        return out;
    }
    for (; i < d.size(); i++) {
        const unsigned char c = (unsigned char)d[i];
        if (e == Enc::Ascii && c >= 0x80) { bad(i, i + 1, "ordinal not in range(128)"); continue; }
        const uint32_t cp = e == Enc::Latin1 || e == Enc::Ascii ? c : pageChar(e, c);
        if (!cp && c) bad(i, i + 1, "character maps to <undefined>");
        else uni::encode(out, cp);
    }
    return out;
}

/** __base64(op, data): 0 = encode, 1 = decode and skip foreign characters, 2 = decode strictly. The text of an error is returned as str. */
void VM::installBase64Natives() {
    defineNative("__base64", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 2 || !a[1].isObj() || a[1].o->type != OT::Bytes) vm.fail("TypeError", "base64: expected bytes");
        static const char TABLE[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        const int64_t op = vm.intArg(a[0], "op");
        const std::string& d = ((ObjBytes*)a[1].o)->data;
        vm.budget((int64_t)d.size() / 16 + 1);
        std::string out;
        if (op == 0) {
            out.reserve((d.size() + 2) / 3 * 4);
            for (size_t i = 0; i < d.size(); i += 3) {
                const size_t n = std::min<size_t>(3, d.size() - i);
                uint32_t v = 0;
                for (size_t k = 0; k < 3; k++) v = v << 8 | (k < n ? (unsigned char)d[i + k] : 0u);
                for (size_t k = 0; k < 4; k++) out += k <= n ? TABLE[v >> (18 - 6 * k) & 63] : '=';
            }
            return vm.bytes(out);
        }
        const bool strict = op == 2;
        int at = 0, pads = 0;                       // position in the group of four
        bool padding = false;
        uint32_t v = 0;
        size_t chars = 0;
        for (size_t i = 0; i < d.size(); i++) {
            const char c = d[i];
            if (c == '=') {
                padding = true;
                if (strict && at == 0) return vm.strv(i == 0 ? "Leading padding not allowed" : "Excess padding not allowed");
                if (at >= 2) pads++;
                if (strict && at + pads >= 4 && i + 1 < d.size()) return vm.strv("Excess data after padding");
                continue;
            }
            const int x = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
            if (x < 0) { if (strict) return vm.strv("Only base64 data is allowed"); continue; }
            if (strict && padding) return vm.strv("Discontinuous padding not allowed");
            pads = 0;
            chars++;
            v = v << 6 | (uint32_t)x;
            if (++at == 4) { out += (char)(v >> 16); out += (char)(v >> 8); out += (char)v; at = 0; v = 0; }
        }
        if (at == 1) return vm.text("Invalid base64-encoded string: number of data characters (" + std::to_string(chars) + ") cannot be 1 more than a multiple of 4");
        if (at && at + pads < 4) return vm.strv("Incorrect padding");
        if (at) {
            v <<= 6 * (4 - at);
            out += (char)(v >> 16);
            if (at == 3) out += (char)(v >> 8);
        }
        return vm.bytes(out);
    });
}

}  // namespace vx
