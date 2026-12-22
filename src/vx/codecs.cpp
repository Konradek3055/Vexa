// Text encodings: str.encode(), bytes.decode().
#include <algorithm>
#include <map>

#include "codepages.h"
#include "native.h"
#include "unicode.h"

namespace vx {
namespace {

enum class Enc { Utf8, Utf8Sig, Ascii, Latin1, Utf16, Utf16le, Utf16be, Utf32, Utf32le, Utf32be, Page, Unknown };
struct Codec { Enc e; const uint16_t* high = nullptr; };           // high: characters 0x80-0xFF of a single-byte page, 0 = undefined

Codec lookup(const std::string& name) {
    std::string n;
    for (char c : name) if (std::isalnum((unsigned char)c)) n += (char)std::tolower((unsigned char)c);
    static const std::map<std::string, Enc> names = {
        {"utf8", Enc::Utf8}, {"u8", Enc::Utf8}, {"utf", Enc::Utf8}, {"cp65001", Enc::Utf8}, {"utf8sig", Enc::Utf8Sig}, {"ascii", Enc::Ascii}, {"usascii", Enc::Ascii}, {"us", Enc::Ascii}, {"646", Enc::Ascii}, {"iso646us", Enc::Ascii}, {"ansix341968", Enc::Ascii},
        {"latin1", Enc::Latin1}, {"iso88591", Enc::Latin1}, {"88591", Enc::Latin1}, {"l1", Enc::Latin1}, {"latin", Enc::Latin1}, {"cp819", Enc::Latin1},
        {"utf16", Enc::Utf16}, {"u16", Enc::Utf16}, {"utf16le", Enc::Utf16le}, {"utf16be", Enc::Utf16be}, {"utf32", Enc::Utf32}, {"u32", Enc::Utf32}, {"utf32le", Enc::Utf32le}, {"utf32be", Enc::Utf32be}};
    if (auto it = names.find(n); it != names.end()) return {it->second};
    const auto* end = CODE_PAGE_NAMES + CODE_PAGE_NAMES_N;
    const auto* p = std::lower_bound(CODE_PAGE_NAMES, end, n, [](const CodePageName& x, const std::string& y) { return x.name < y; });
    if (p != end && n == p->name) return {Enc::Page, CODE_PAGES[p->page].high};
    return {Enc::Unknown};
}
const char* title(Enc e) {
    switch (e) {
        case Enc::Utf8: case Enc::Utf8Sig: return "utf-8";
        case Enc::Ascii: return "ascii";
        case Enc::Latin1: return "latin-1";
        case Enc::Utf16: return "utf-16";
        case Enc::Utf16le: return "utf-16-le";
        case Enc::Utf16be: return "utf-16-be";
        case Enc::Utf32: return "utf-32";
        case Enc::Utf32le: return "utf-32-le";
        case Enc::Utf32be: return "utf-32-be";
        default: return "charmap";
    }
}
Value makeError(VM& vm, bool decode, Enc e, Value obj, size_t from, size_t to, const std::string& reason) {
    Value args[5] = {vm.strv(title(e)), obj, Value::num((double)from), Value::num((double)to), vm.strv(reason)};
    return vm.callValue(Value::obj(vm.errClasses[decode ? "UnicodeDecodeError" : "UnicodeEncodeError"]), 5, args);
}
/** An error handler registered with codecs.register_error(): (replacement, position to go on from). */
Value askHandler(VM& vm, const std::string& errors, Value error, int64_t length, size_t& next, std::string* data = nullptr) {
    const size_t keep = vm.roots.size();
    vm.roots.push_back(error);
    Value args[2] = {vm.strv(errors), error};
    Value r = vm.callValue(vm.getAttr(vm.importModule(vm.str("codecs")), vm.str("_handle")), 2, args);
    vm.roots.resize(keep + 1);
    if (!r.isObj() || r.o()->type != OT::List || ((ObjList*)r.o())->v.size() != 2) vm.fail("TypeError", "error handler must return (str/bytes, int) tuple");
    int64_t at = vm.intArg(((ObjList*)r.o())->v[1], "position");
    if (data) {                     // the handler may have put other data into the exception
        const Value v = ((ObjList*)r.o())->v[0];
        vm.roots.push_back(v);
        if (const Value now = vm.getAttr(error, vm.str("object")); now.isObj() && now.o()->type == OT::Bytes) *data = ((ObjBytes*)now.o())->data;
        else vm.fail("TypeError", "object attribute must be bytes");
        vm.roots.resize(keep);
        length = (int64_t)data->size();
        next = (size_t)(at < 0 ? at + length : at);
        if (at + (at < 0 ? length : 0) < 0 || (int64_t)next > length) vm.fail("IndexError", "position " + std::to_string(at) + " from error handler out of bounds");
        return v;
    }
    if (at < 0) at += length;
    if (at < 0 || at > length) vm.fail("IndexError", "position " + std::to_string(at) + " from error handler out of bounds");
    next = (size_t)at;
    vm.roots.resize(keep);
    return ((ObjList*)r.o())->v[0];
}
std::string hex(const char* f, uint32_t c) { char b[16]; snprintf(b, sizeof b, f, c); return b; }
std::string escaped(uint32_t c) { return c < 0x100 ? hex("\\x%02x", c) : c < 0x10000 ? hex("\\u%04x", c) : hex("\\U%08x", c); }

/** Encodings written in VX (codecs.vx): punycode, idna, unicode_escape, those registered by the program. */
Value otherCodec(VM& vm, const char* f, Value obj, const std::string& encoding, const std::string& errors) {
    Value args[3] = {obj, vm.strv(encoding), vm.strv(errors)};
    return vm.callValue(vm.getAttr(vm.importModule(vm.str("codecs")), vm.str(f)), 3, args);
}

}  // namespace

bool knownEncoding(const std::string& name) { return lookup(name).e != Enc::Unknown; }

std::string encodeText(VM& vm, Value sv, const std::string& encoding, const std::string& errors) {
    const Codec codec = lookup(encoding);
    const Enc e = codec.e;
    if (e == Enc::Unknown) {
        Value r = otherCodec(vm, "_encode_text", sv, encoding, errors);
        if (!r.isObj() || r.o()->type != OT::Bytes) vm.fail("TypeError", "'" + encoding + "' encoder returned '" + vm.typeName(r) + "' instead of 'bytes'; use codecs.encode() to encode to arbitrary types");
        return ((ObjBytes*)r.o())->data;
    }
    const std::string& s = ((ObjStr*)sv.o())->s;
    if (e == Enc::Utf8 || e == Enc::Utf8Sig) {
        size_t i = 0;                                           // text is UTF-8 already; only lone surrogates (ED A0..BF) are special
        while ((i = s.find('\xED', i)) != std::string::npos && !(i + 1 < s.size() && (unsigned char)s[i + 1] >= 0xA0)) i++;
        if (i == std::string::npos) return e == Enc::Utf8 ? s : "\xEF\xBB\xBF" + s;
    }
    std::string out;
    std::map<uint32_t, char> back;                              // character → byte of the page
    if (e == Enc::Page) for (int i = 0; i < 128; i++) if (codec.high[i]) back.emplace(codec.high[i], (char)(128 + i));
    const bool be16 = e == Enc::Utf16be, be32 = e == Enc::Utf32be;
    auto put16 = [&](uint32_t u) { char a = (char)(u & 0xFF), b = (char)(u >> 8); if (be16) std::swap(a, b); out += a; out += b; };
    auto put32 = [&](uint32_t u) { for (int i = 0; i < 4; i++) out += (char)(u >> (be32 ? 24 - 8 * i : 8 * i)); };
    /** false: the encoding has no such character */
    auto put = [&](uint32_t c) {
        switch (e) {
            case Enc::Utf8: case Enc::Utf8Sig: if (c >= 0xD800 && c < 0xE000) return false; uni::encode(out, c); return true;
            case Enc::Utf16: case Enc::Utf16le: case Enc::Utf16be:
                if (c >= 0xD800 && c < 0xE000) return false;
                if (c >= 0x10000) { put16(0xD800 + ((c - 0x10000) >> 10)); put16(0xDC00 + ((c - 0x10000) & 0x3FF)); } else put16(c);
                return true;
            case Enc::Utf32: case Enc::Utf32le: case Enc::Utf32be: if (c >= 0xD800 && c < 0xE000) return false; put32(c); return true;
            case Enc::Latin1: if (c > 0xFF) return false; out += (char)c; return true;
            default:
                if (c < 0x80) { out += (char)c; return true; }
                if (auto it = back.find(c); it != back.end()) { out += it->second; return true; }
                return false;
        }
    };
    if (e == Enc::Utf8Sig) out = "\xEF\xBB\xBF";
    if (e == Enc::Utf16) put16(0xFEFF);
    if (e == Enc::Utf32) put32(0xFEFF);
    const auto text = uni::decode(s);
    const bool wide = e >= Enc::Utf16 && e <= Enc::Utf32be, utf = wide || e == Enc::Utf8 || e == Enc::Utf8Sig;
    for (size_t pos = 0; pos < text.size();) {
        if (put(text[pos])) { pos++; continue; }
        if (out.size() > vm.limits.maxString) vm.error("bytes object too large");
        size_t end = pos + 1;                                   // all the characters in a row that cannot be written
        auto fits = [&](uint32_t c) { const size_t n = out.size(); const bool ok = put(c); out.resize(n); return ok; };
        while (end < text.size() && !fits(text[end])) end++;
        auto lone = [&](uint32_t c, uint32_t lo, uint32_t hi) { return c >= lo && c <= hi; };
        auto fail = [&](size_t from) { vm.throwValue(makeError(vm, false, e, sv, from, end, utf ? "surrogates not allowed" : e == Enc::Ascii ? "ordinal not in range(128)" : e == Enc::Latin1 ? "ordinal not in range(256)" : "character maps to <undefined>")); };
        std::string r;
        bool raw = false;
        if (errors == "strict") fail(pos);
        else if (errors == "ignore") {}
        else if (errors == "replace") r.assign(end - pos, '?');
        else if (errors == "xmlcharrefreplace") for (size_t i = pos; i < end; i++) r += "&#" + std::to_string(text[i]) + ";";
        else if (errors == "backslashreplace") for (size_t i = pos; i < end; i++) r += escaped(text[i]);
        else if (errors == "surrogateescape") {
            raw = true;
            for (size_t i = pos; i < end; i++) { if (!lone(text[i], 0xDC80, 0xDCFF) || wide) fail(i); r += (char)(text[i] - 0xDC00); }
        } else if (errors == "surrogatepass" && utf) {
            raw = true;
            for (size_t i = pos; i < end; i++) {
                if (!wide) uni::encode(r, text[i]);
                else { const size_t n = out.size(); if (e <= Enc::Utf16be) put16(text[i]); else put32(text[i]); r += out.substr(n); out.resize(n); }
            }
        } else if (errors == "surrogatepass") fail(pos);
        else {
            Value v = askHandler(vm, errors, makeError(vm, false, e, sv, pos, end, utf ? "surrogates not allowed" : e == Enc::Ascii ? "ordinal not in range(128)" : e == Enc::Latin1 ? "ordinal not in range(256)" : "character maps to <undefined>"), (int64_t)text.size(), end);
            if (v.isObj() && v.o()->type == OT::Bytes) { raw = true; r = ((ObjBytes*)v.o())->data; }
            else if (v.isObj() && v.o()->type == OT::Str) r = ((ObjStr*)v.o())->s;
            else vm.fail("TypeError", "encoding error handler must return (str/bytes, int) tuple");
        }
        if (raw) out += r;
        else for (uint32_t c : uni::decode(r)) if (!put(c)) fail(pos);
        pos = end;
    }
    if (out.size() > vm.limits.maxString) vm.error("bytes object too large");
    return out;
}

std::string decodeText(VM& vm, Value bv, const std::string& encoding, const std::string& errors) {
    const Codec codec = lookup(encoding);
    Enc e = codec.e;
    if (e == Enc::Unknown) {
        Value r = otherCodec(vm, "_decode_text", bv, encoding, errors);
        if (!r.isObj() || r.o()->type != OT::Str) vm.fail("TypeError", "'" + encoding + "' decoder returned '" + vm.typeName(r) + "' instead of 'str'; use codecs.decode() to decode to arbitrary types");
        return ((ObjStr*)r.o())->s;
    }
    std::string d = ((ObjBytes*)bv.o())->data;                    // a copy: an error handler may change a bytearray, or put other data into the exception
    std::string out;
    size_t i = 0;
    /** Bytes from..to are wrong: writes the replacement and sets the position to go on from. */
    auto bad = [&](size_t from, size_t to, const std::string& reason) {
        i = to;
        if (errors == "strict") vm.throwValue(makeError(vm, true, e, bv, from, to, reason));
        if (errors == "ignore") return;
        if (errors == "replace") { uni::encode(out, 0xFFFD); return; }
        if (errors == "backslashreplace") { for (size_t k = from; k < to; k++) out += hex("\\x%02x", (unsigned char)d[k]); return; }
        if (errors == "surrogateescape") {
            size_t k = from;
            for (; k < to && (unsigned char)d[k] >= 0x80; k++) uni::encode(out, 0xDC00 + (unsigned char)d[k]);
            if (k == from) vm.throwValue(makeError(vm, true, e, bv, from, to, reason));
            i = k;
            return;
        }
        if (errors == "surrogatepass") {
            const size_t n = e == Enc::Utf8 ? 3 : e <= Enc::Utf16be ? 2 : 4;
            uint32_t c = 0;
            if (from + n <= d.size()) {
                auto b = [&](size_t k) { return (uint32_t)(unsigned char)d[from + k]; };
                if (n == 3) { if ((b(0) & 0xF0) == 0xE0 && (b(1) & 0xC0) == 0x80 && (b(2) & 0xC0) == 0x80) c = (b(0) & 15) << 12 | (b(1) & 63) << 6 | (b(2) & 63); }
                else for (size_t k = 0; k < n; k++) c |= b(k) << 8 * (e == Enc::Utf16be || e == Enc::Utf32be ? n - 1 - k : k);
            }
            if (c < 0xD800 || c > 0xDFFF) vm.throwValue(makeError(vm, true, e, bv, from, to, reason));
            uni::encode(out, c);
            i = from + n;
            return;
        }
        Value v = askHandler(vm, errors, makeError(vm, true, e, bv, from, to, reason), 0, i, &d);
        if (out.size() > vm.limits.maxString) vm.error("String would be too long");
        if (!v.isObj() || v.o()->type != OT::Str) vm.fail("TypeError", "decoding error handler must return (str, int) tuple");
        out += ((ObjStr*)v.o())->s;
    };
    if (e == Enc::Utf8Sig) { if (d.rfind("\xEF\xBB\xBF", 0) == 0) i = 3; e = Enc::Utf8; }
    if (e == Enc::Utf8) {
        // overlong forms, surrogates and out-of-range code points are invalid
        while (i < d.size()) {
            const unsigned char c = (unsigned char)d[i];
            if (c < 0x80) { size_t k = i; while (k < d.size() && (unsigned char)d[k] < 0x80) k++; out.append(d, i, k - i); i = k; continue; }
            const size_t len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
            if (len == 0 || c == 0xC0 || c == 0xC1 || c > 0xF4) { bad(i, i + 1, "invalid start byte"); continue; }
            size_t k = 1;
            for (; k < len && i + k < d.size(); k++) {
                const unsigned char x = (unsigned char)d[i + k];
                if ((x & 0xC0) != 0x80 || (k == 1 && ((c == 0xE0 && x < 0xA0) || (c == 0xED && x > 0x9F) || (c == 0xF0 && x < 0x90) || (c == 0xF4 && x > 0x8F)))) break;
            }
            if (k < len) { bad(i, i + k, i + k >= d.size() ? "unexpected end of data" : "invalid continuation byte"); continue; }
            out.append(d, i, len);
            i += len;
        }
        return out;
    }
    if (e >= Enc::Utf16 && e <= Enc::Utf16be) {
        bool be = e == Enc::Utf16be;
        if (e == Enc::Utf16 && d.size() >= 2) { if (d.rfind("\xFF\xFE", 0) == 0) { i = 2; e = Enc::Utf16le; } else if (d.rfind("\xFE\xFF", 0) == 0) { i = 2; be = true; e = Enc::Utf16be; } }
        if (e == Enc::Utf16) e = Enc::Utf16le;
        auto unit = [&](size_t p) { return be ? (uint32_t)(unsigned char)d[p] << 8 | (unsigned char)d[p + 1] : (uint32_t)(unsigned char)d[p + 1] << 8 | (unsigned char)d[p]; };
        while (i < d.size()) {
            if (i + 1 >= d.size()) { bad(i, i + 1, "truncated data"); continue; }
            const uint32_t u = unit(i);
            if (u >= 0xD800 && u < 0xDC00) {
                if (i + 3 >= d.size()) { bad(i, d.size(), "unexpected end of data"); continue; }
                const uint32_t v = unit(i + 2);
                if (v >= 0xDC00 && v < 0xE000) { uni::encode(out, 0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00)); i += 4; continue; }
                bad(i, i + 2, "illegal UTF-16 surrogate");
            } else if (u >= 0xDC00 && u < 0xE000) bad(i, i + 2, "illegal encoding");
            else { uni::encode(out, u); i += 2; }
        }
        return out;
    }
    if (e >= Enc::Utf32 && e <= Enc::Utf32be) {
        bool be = e == Enc::Utf32be;
        if (e == Enc::Utf32 && d.size() >= 4) { if (d.compare(0, 4, std::string("\xFF\xFE\0\0", 4)) == 0) i = 4; else if (d.compare(0, 4, std::string("\0\0\xFE\xFF", 4)) == 0) { i = 4; be = true; } }
        if (e == Enc::Utf32) e = be ? Enc::Utf32be : Enc::Utf32le;
        while (i < d.size()) {
            if (i + 4 > d.size()) { bad(i, d.size(), "truncated data"); continue; }
            uint32_t u = 0;
            for (int k = 0; k < 4; k++) u |= (uint32_t)(unsigned char)d[i + (size_t)k] << (be ? 24 - 8 * k : 8 * k);
            if (u > 0x10FFFF) bad(i, i + 4, "code point not in range(0x110000)");
            else if (u >= 0xD800 && u < 0xE000) bad(i, i + 4, "code point in surrogate code point range(0xd800, 0xe000)");
            else { uni::encode(out, u); i += 4; }
        }
        return out;
    }
    while (i < d.size()) {
        const unsigned char c = (unsigned char)d[i];
        if (c < 0x80) { out += (char)c; i++; continue; }
        if (e == Enc::Ascii) { bad(i, i + 1, "ordinal not in range(128)"); continue; }
        const uint32_t cp = e == Enc::Latin1 ? c : codec.high[c - 0x80];
        if (!cp) { bad(i, i + 1, "character maps to <undefined>"); continue; }
        uni::encode(out, cp);
        i++;
    }
    return out;
}

/** What codecs.vx needs: __known_encoding(name). */
void VM::installCodecNatives() {
    defineNative("__known_encoding", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 1 || !a[0].isObj() || a[0].o()->type != OT::Str) vm.fail("TypeError", "encoding must be str");
        return Value::boolean(knownEncoding(arg<ObjStr>(a[0])->s));
    });
}

/** __base64(op, data): 0 = encode, 1 = decode and skip foreign characters, 2 = decode strictly. The text of an error is returned as str. */
void VM::installBase64Natives() {
    defineNative("__base64", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 2 || !a[1].isObj() || a[1].o()->type != OT::Bytes) vm.fail("TypeError", "base64: expected bytes");
        static const char TABLE[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        const int64_t op = vm.intArg(a[0], "op");
        const std::string& d = arg<ObjBytes>(a[1])->data;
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
