/**
 * Binary data for the module `struct`: format string ↔ bytes. Works on memory only, so every profile may use it.
 */
#include <bit>
#include <cmath>
#include <cstring>

#include "vx.h"

namespace vx {

namespace {

struct Item { char code; size_t count, size, align; };
struct Layout { std::vector<Item> items; bool big = false; size_t total = 0; std::vector<size_t> at; };

[[noreturn]] void bad(VM& vm, const std::string& m) {
    Value text = vm.text(m);
    vm.throwValue(vm.callValue(vm.getAttr(vm.importModule(vm.str("struct")), vm.str("error")), 1, &text));
}

Layout parse(VM& vm, const std::string& f) {
    Layout l;
    size_t i = 0;
    bool native = true;
    if (!f.empty() && std::string("@=<>!").find(f[0]) != std::string::npos) { native = f[0] == '@'; l.big = f[0] == '>' || f[0] == '!'; i = 1; }
    for (; i < f.size(); i++) {
        if (isspace((unsigned char)f[i])) continue;
        size_t n = 0;
        bool given = false;
        while (i < f.size() && isdigit((unsigned char)f[i])) { n = n * 10 + (size_t)(f[i++] - '0'); given = true; if (n > (1u << 30)) bad(vm, "total struct size too long"); }
        if (i >= f.size()) bad(vm, "repeat count given without format specifier");
        if (!given) n = 1;
        const char c = f[i];
        size_t size = 0;
        switch (c) {
            case 'x': case 'c': case 'b': case 'B': case '?': case 's': case 'p': size = 1; break;
            case 'h': case 'H': case 'e': size = 2; break;
            case 'i': case 'I': case 'f': size = 4; break;
            case 'l': case 'L': size = native ? 8 : 4; break;
            case 'q': case 'Q': case 'd': size = 8; break;
            case 'n': case 'N': case 'P': if (native) size = 8; break;
            default: break;
        }
        if (!size) bad(vm, "bad char in struct format");
        const size_t align = native ? size : 1;
        l.total = (l.total + align - 1) / align * align;
        l.items.push_back({c, n, size, align});
        l.at.push_back(l.total);
        l.total += n * size;
        if (l.total > (1u << 30)) bad(vm, "total struct size too long");
    }
    return l;
}
size_t values(const Layout& l) {
    size_t n = 0;
    for (auto& it : l.items) n += it.code == 'x' ? 0 : it.code == 's' || it.code == 'p' ? 1 : it.count;
    return n;
}

void put(std::string& out, size_t at, uint64_t v, size_t size, bool big) { for (size_t k = 0; k < size; k++) out[at + (big ? size - 1 - k : k)] = (char)(v >> (8 * k)); }
uint64_t get(const std::string& d, size_t at, size_t size, bool big) { uint64_t v = 0; for (size_t k = 0; k < size; k++) v |= (uint64_t)(unsigned char)d[at + (big ? size - 1 - k : k)] << (8 * k); return v; }

uint16_t toHalf(VM& vm, double d) {
    if (std::isnan(d)) return 0x7E00 | (std::signbit(d) ? 0x8000 : 0);
    const uint16_t s = std::signbit(d) ? 0x8000 : 0;
    d = std::fabs(d);
    if (std::isinf(d)) return s | 0x7C00;
    if (d == 0) return s;
    int e;
    std::frexp(d, &e);          // d = m · 2^e, m in [0.5, 1)
    e = std::max(e - 1, -14);
    double m = std::nearbyint(std::ldexp(d, 10 - e));       // 10 bits after the point, ties to even
    if (m >= 2048) { m /= 2; e++; }
    if (e > 15) vm.fail("OverflowError", "float too large to pack with e format");
    const auto bits = (uint16_t)m;
    return s | (bits < 1024 ? bits : (uint16_t)(((e + 15) << 10) | (bits - 1024)));
}
double fromHalf(uint16_t h) {
    const int e = (h >> 10) & 31, m = h & 1023;
    const double v = e == 31 ? (m ? NAN : INFINITY) : e ? std::ldexp(1024 + m, e - 25) : std::ldexp(m, -24);
    return h & 0x8000 ? -v : v;
}

/** An integer of any size → 64 bits; false when it does not fit. */
bool toInt(VM& vm, Value v, bool isSigned, size_t size, uint64_t& out) {
    if (v.isBool()) { out = v.b(); return true; }
    if (!isIntLike(v)) {
        if (vm.opClass(v)) { bool done = false; Value r = vm.instanceOp(v, "__index__", Value::nil(), done); if (done && isIntLike(r)) return toInt(vm, r, isSigned, size, out); }
        bad(vm, "required argument is not an integer");
    }
    bool neg;
    if (v.isNum()) { neg = v.n() < 0; out = neg ? (uint64_t)(int64_t)v.n() : (uint64_t)v.n(); }
    else {
        const auto* b = (ObjBigInt*)v.o();
        neg = b->neg;
        if (b->mag.size() > 2) return false;
        uint64_t m = 0;
        for (size_t i = b->mag.size(); i-- > 0;) m = m << 32 | b->mag[i];
        if (neg && m > (1ull << 63)) return false;
        if (!neg && isSigned && m >= (1ull << 63)) return false;
        out = neg ? ~m + 1 : m;
    }
    if (neg && !isSigned) return false;
    const unsigned bits = (unsigned)size * 8;
    if (bits == 64) return isSigned || !neg ? !(isSigned && !neg && out >> 63) : false;
    if (isSigned) { const int64_t x = (int64_t)out; return x >= -(1ll << (bits - 1)) && x < (1ll << (bits - 1)); }
    return out < (1ull << bits);
}
Value fromInt(VM& vm, uint64_t v, size_t size, bool isSigned) {
    if (isSigned) {
        const int shift = 64 - (int)size * 8;
        const int64_t x = (int64_t)(v << shift) >> shift;
        if (x > -(int64_t)INT_LIMIT && x < (int64_t)INT_LIMIT) return Value::num((double)x);
        Value r;
        parseBigInt(vm, std::to_string(x), r);
        return r;
    }
    if (v < (uint64_t)INT_LIMIT) return Value::num((double)v);
    Value r;
    parseBigInt(vm, std::to_string(v), r);
    return r;
}
const std::string& data(VM& vm, Value v) {
    if (!v.isObj() || v.o()->type != OT::Bytes) vm.fail("TypeError", std::string("a bytes-like object is required, not '") + vm.typeName(v) + "'");
    return ((ObjBytes*)v.o())->data;
}
const std::string& format(VM& vm, Value v) {
    if (v.isObj() && v.o()->type == OT::Bytes) return ((ObjBytes*)v.o())->data;
    if (!v.isObj() || v.o()->type != OT::Str) vm.fail("TypeError", "Struct() argument 1 must be a str or bytes object");
    return ((ObjStr*)v.o())->s;
}

}  // namespace

void VM::installStructNatives() {
    defineNative("__struct_size", [](VM& vm, int argc, Value* a, const KwArgs*) { if (argc != 1) vm.fail("TypeError", "calcsize() takes 1 argument"); return Value::num((double)parse(vm, format(vm, a[0])).total); });
    // (format, tuple of values) → bytes
    defineNative("__struct_pack", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 2 || !a[1].isObj() || a[1].o()->type != OT::List) vm.fail("TypeError", "pack: expected a tuple");
        const Layout l = parse(vm, format(vm, a[0]));
        const Rooted<ValVec> v(vm, arg<ObjList>(a[1])->v);           // a copy: __index__ may run VX code
        if (values(l) != v.size()) bad(vm, "pack expected " + std::to_string(values(l)) + " items for packing (got " + std::to_string(v.size()) + ")");
        vm.budget((int64_t)l.total / 8 + 1);
        if (l.total > vm.limits.maxString) vm.outOfMemory();
        std::string out(l.total, '\0');
        size_t k = 0;
        for (size_t i = 0; i < l.items.size(); i++) {
            const Item& it = l.items[i];
            size_t at = l.at[i];
            if (it.code == 'x') continue;
            if (it.code == 's' || it.code == 'p') {
                if (!v[k].isObj() || v[k].o()->type != OT::Bytes) bad(vm, std::string("argument for '") + it.code + "' must be a bytes object");
                const std::string& s = ((ObjBytes*)v[k++].o())->data;
                if (it.code == 's') std::memcpy(out.data() + at, s.data(), std::min(s.size(), it.count));
                else if (it.count) { const size_t n = std::min<size_t>({s.size(), it.count - 1, 255}); out[at] = (char)n; std::memcpy(out.data() + at + 1, s.data(), n); }
                continue;
            }
            for (size_t r = 0; r < it.count; r++, at += it.size) {
                Value x = v[k++];
                switch (it.code) {
                    case 'c': if (!x.isObj() || x.o()->type != OT::Bytes || ((ObjBytes*)x.o())->data.size() != 1) bad(vm, "char format requires a bytes object of length 1"); out[at] = ((ObjBytes*)x.o())->data[0]; break;
                    case '?': out[at] = vm.truthy(x) ? 1 : 0; break;
                    case 'e': case 'f': case 'd': {
                        if (!x.isNum() && !x.isBool() && !isIntLike(x) && !vm.opClass(x)) bad(vm, "required argument is not a float");
                        const double d = vm.numArg(x, "pack");
                        if (it.code == 'e') put(out, at, toHalf(vm, d), 2, l.big);
                        else if (it.code == 'f') {
                            const float f = (float)d;
                            if (std::isinf(f) && !std::isinf(d)) vm.fail("OverflowError", "float too large to pack with f format");
                            put(out, at, std::bit_cast<uint32_t>(f), 4, l.big);
                        } else put(out, at, std::bit_cast<uint64_t>(d), 8, l.big);
                        break;
                    }
                    default: {
                        const bool sg = it.code >= 'a' && it.code <= 'z';
                        uint64_t n = 0;
                        if (!toInt(vm, x, sg, it.size, n)) {
                            const int bits = (int)it.size * 8;
                            if (bits == 64) bad(vm, std::string("'") + it.code + "' format requires " + (sg ? "-9223372036854775808 <= number <= 9223372036854775807" : "0 <= number <= 18446744073709551615"));
                            bad(vm, std::string("'") + it.code + "' format requires " + (sg ? std::to_string(-(1ll << (bits - 1))) : "0") + " <= number <= " + std::to_string(sg ? (1ll << (bits - 1)) - 1 : (1ll << bits) - 1));
                        }
                        put(out, at, n, it.size, l.big);
                    }
                }
            }
        }
        return vm.bytes(std::move(out));
    });
    // (format, bytes, offset, whole) → tuple; whole: the size must match exactly
    defineNative("__struct_unpack", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 4) vm.fail("TypeError", "unpack: expected 4 arguments");
        const Layout l = parse(vm, format(vm, a[0]));
        const std::string d = data(vm, a[1]);
        int64_t from = vm.intArg(a[2], "offset");
        if (vm.truthy(a[3])) { if (d.size() != l.total) bad(vm, "unpack requires a buffer of " + std::to_string(l.total) + " bytes"); }
        else {
            if (from < 0) from += (int64_t)d.size();
            if (from < 0 || from > (int64_t)d.size() || l.total > d.size() - (size_t)from) bad(vm, "unpack_from requires a buffer of at least " + std::to_string((int64_t)l.total + std::max<int64_t>(from, 0)) + " bytes for unpacking " + std::to_string(l.total) + " bytes at offset " + std::to_string(from) + " (actual buffer size is " + std::to_string(d.size()) + ")");
        }
        vm.budget((int64_t)values(l) + 1);
        ObjList* out = vm.list();
        out->tuple = true;
        vm.roots.push_back(Value::obj(out));
        out->v.reserve(std::min<size_t>(values(l), d.size() + 1));
        for (size_t i = 0; i < l.items.size(); i++) {
            const Item& it = l.items[i];
            size_t at = (size_t)from + l.at[i];
            if (it.code == 'x') continue;
            if (it.code == 's') { out->v.push_back(vm.bytes(d.substr(at, it.count))); continue; }
            if (it.code == 'p') { out->v.push_back(vm.bytes(it.count ? d.substr(at + 1, std::min<size_t>((unsigned char)d[at], it.count - 1)) : "")); continue; }
            for (size_t r = 0; r < it.count; r++, at += it.size) {
                switch (it.code) {
                    case 'c': out->v.push_back(vm.bytes(d.substr(at, 1))); break;
                    case '?': out->v.push_back(Value::boolean(d[at] != 0)); break;
                    case 'e': out->v.push_back(Value::fnum(fromHalf((uint16_t)get(d, at, 2, l.big)))); break;
                    case 'f': out->v.push_back(Value::fnum(std::bit_cast<float>((uint32_t)get(d, at, 4, l.big)))); break;
                    case 'd': out->v.push_back(Value::fnum(std::bit_cast<double>(get(d, at, 8, l.big)))); break;
                    default: out->v.push_back(fromInt(vm, get(d, at, it.size, l.big), it.size, it.code >= 'a' && it.code <= 'z'));
                }
            }
        }
        vm.roots.pop_back();
        return Value::obj(out);
    });
}

}  // namespace vx
