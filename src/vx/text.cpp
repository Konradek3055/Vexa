// Text formatting and the less frequent str methods: format specifications (f-strings, format(), str.format),
// the % operator, search with character positions, splitting, translation.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "unicode.h"
#include "vx.h"

namespace vx {

std::string asciiRepr(const std::string& s);
std::string formatSpec(VM& vm, Value v, const std::string& spec);

/** Position of `n` in `h` from `from` on, or npos. Long needles are searched for in linear time (Knuth, Morris, Pratt): with the plain
    way a program could keep the host busy for minutes inside one call, where no instruction is counted. */
size_t findIn(std::string_view h, std::string_view n, size_t from) {
    if (n.size() < 48) return h.find(n, from);
    if (from > h.size() || h.size() - from < n.size()) return std::string_view::npos;
    std::vector<uint32_t> back(n.size());               // sizes are far below 2^32
    for (size_t i = 1, k = 0; i < n.size(); i++) {
        while (k && n[i] != n[k]) k = back[k - 1];
        if (n[i] == n[k]) k++;
        back[i] = (uint32_t)k;
    }
    for (size_t i = from, k = 0; i < h.size(); i++) {
        if (!k) { i = h.find(n[0], i); if (i == std::string_view::npos) return i; }
        while (k && h[i] != n[k]) k = back[k - 1];
        if (h[i] == n[k] && ++k == n.size()) return i + 1 - k;
    }
    return std::string_view::npos;
}
/** The last position ≤ `last` where `n` starts in `h`, or npos. */
size_t rfindIn(std::string_view h, std::string_view n, size_t last) {
    if (n.size() < 48) return h.rfind(n, last);
    if (h.size() < n.size()) return std::string_view::npos;
    const size_t end = std::min(last, h.size() - n.size()) + n.size(), m = n.size();
    std::vector<uint32_t> back(m);
    for (size_t i = 1, k = 0; i < m; i++) {
        while (k && n[m - 1 - i] != n[m - 1 - k]) k = back[k - 1];
        if (n[m - 1 - i] == n[m - 1 - k]) k++;
        back[i] = (uint32_t)k;
    }
    for (size_t i = end, k = 0; i-- > 0;) {
        while (k && h[i] != n[m - 1 - k]) k = back[k - 1];
        if (h[i] == n[m - 1 - k] && ++k == m) return i;
    }
    return std::string_view::npos;
}

namespace {

constexpr int MAX_WIDTH = 100000, MAX_PREC = 1000;

bool isStr(Value v) { return v.isObj() && v.o()->type == OT::Str; }
const std::string& S(Value v) { return ((ObjStr*)v.o())->s; }
const std::string& strArg(VM& vm, int argc, Value* a, int i, const char* what) {
    if (i >= argc) vm.fail("TypeError", std::string(what) + "() missing an argument");
    if (!isStr(a[i])) vm.fail("TypeError", std::string(what) + "() argument must be str, not " + vm.typeName(a[i]));
    return S(a[i]);
}
size_t charCount(const std::string& s) { size_t n = 0; for (unsigned char c : s) n += (c & 0xC0) != 0x80; return n; }
bool isAscii(const std::string& s) { return ObjStr::plain(s); }
/** Byte offset of character number `ch` (at most the end of the text). */
size_t byteAt(const std::string& s, size_t ch) {
    size_t i = 0;
    while (i < s.size() && ch > 0) { i++; while (i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) i++; ch--; }
    return i;
}

struct Spec {
    std::string fill = " ";
    char align = 0, sign = '-', group = 0, type = 0;
    bool alt = false, zero = false;
    int width = 0, prec = -1;
};

[[noreturn]] void badType(VM& vm, char t, Value v) {
    vm.fail("ValueError", std::string("Unknown format code '") + t + "' for object of type '" + vm.typeName(v) + "'");
}

/** digits → sign, prefix, thousands separators, padding. `tail` is the part after the integer digits (".50", "e+10"). */
std::string finishNumber(const Spec& f, bool neg, const std::string& prefix, std::string digits, const std::string& tail, bool canZero) {
    std::string sg = neg ? "-" : f.sign == '+' ? "+" : f.sign == ' ' ? " " : "";
    const size_t step = f.type == 'b' || f.type == 'o' || f.type == 'x' || f.type == 'X' ? 4 : 3;
    auto grouped = [&](const std::string& d) {
        if (!f.group) return d;
        std::string r;
        for (size_t i = 0; i < d.size(); i++) { if (i && (d.size() - i) % step == 0) r += f.group; r += d[i]; }
        return r;
    };
    std::string body = grouped(digits);
    char align = f.align ? f.align : f.zero ? '=' : '>';
    const std::string fill = f.zero && f.fill == " " ? "0" : f.fill;
    size_t len = sg.size() + prefix.size() + body.size() + tail.size();
    if ((size_t)f.width <= len) return sg + prefix + body + tail;
    if (align == '=' && fill == "0" && f.group && canZero) {          // zeros take part in the grouping: 0,001,234
        while (sg.size() + prefix.size() + body.size() + tail.size() < (size_t)f.width) { digits.insert(digits.begin(), '0'); body = grouped(digits); }
        return sg + prefix + body + tail;
    }
    size_t pad = f.width - len;
    auto rep = [&](size_t n) { std::string r; r.reserve(n * fill.size()); while (n--) r += fill; return r; };
    switch (align) {
        case '<': return sg + prefix + body + tail + rep(pad);
        case '^': return rep(pad / 2) + sg + prefix + body + tail + rep(pad - pad / 2);
        case '=': return sg + prefix + rep(pad) + body + tail;
        default: return rep(pad) + sg + prefix + body + tail;
    }
}

std::string printfDouble(const char* flags, char type, int prec, double d) {
    char fmt[16], small[64];
    snprintf(fmt, sizeof fmt, "%%%s.*%c", flags, type);
    int n = snprintf(small, sizeof small, fmt, prec, d);
    if (n < (int)sizeof small) return small;
    std::string big((size_t)n + 1, 0);
    snprintf(big.data(), big.size(), fmt, prec, d);
    big.resize((size_t)n);
    return big;
}

std::string formatFloat(const Spec& f, double d) {
    char t = f.type;
    bool neg = std::signbit(d) && !std::isnan(d);
    double x = std::fabs(d);
    if (!std::isfinite(d)) {
        std::string r = std::isnan(d) ? "nan" : "inf";
        if (t == 'F' || t == 'E' || t == 'G') for (auto& c : r) c = (char)std::toupper((unsigned char)c);
        if (t == '%') r += '%';
        return finishNumber(f, neg, "", r, "", false);
    }
    std::string s;
    if (t == 0 || t == 'n') {
        if (t == 0 && f.prec < 0) { s = x == 0 && std::signbit(x) ? "-0" : fmtNum(x); if (s.find_first_of(".e") == std::string::npos) s += ".0"; }
        else {
            int p = f.prec < 0 ? 6 : std::max(1, f.prec);
            if (t == 0) {          // like 'g', but always shows that it is a float: 3.0, 1.5, 1e+02
                int exp10 = x == 0 ? 0 : std::atoi(printfDouble("", 'e', p - 1, x).substr(printfDouble("", 'e', p - 1, x).find('e') + 1).c_str());
                if (exp10 < -4 || exp10 + 1 > p - 1) {
                    s = printfDouble("", 'e', p - 1, x);
                    size_t e = s.find('e');
                    std::string m = s.substr(0, e);
                    if (m.find('.') != std::string::npos) { while (m.back() == '0') m.pop_back(); if (m.back() == '.') m.pop_back(); }
                    s = m + s.substr(e);
                } else { s = printfDouble("", 'g', p, x); if (s.find('.') == std::string::npos) s += ".0"; }
            } else s = printfDouble(f.alt ? "#" : "", 'g', p, x);
        }
    } else {
        int p = f.prec < 0 ? 6 : f.prec;
        if (t == '%') s = printfDouble(f.alt ? "#" : "", 'f', p, x * 100) + "%";
        else s = printfDouble(f.alt ? "#" : "", t, (t == 'g' || t == 'G') && p == 0 ? 1 : p, x);
    }
    size_t k = 0;
    while (k < s.size() && std::isdigit((unsigned char)s[k])) k++;
    return finishNumber(f, neg, "", s.substr(0, k), s.substr(k), true);
}

std::string formatInt(VM& vm, const Spec& f, Value v) {
    int base = f.type == 'b' ? 2 : f.type == 'o' ? 8 : f.type == 'x' || f.type == 'X' ? 16 : 10;
    bool neg = false;
    std::string d = intDigits(vm, v, base, neg);
    if (f.type == 'X') for (auto& c : d) c = (char)std::toupper((unsigned char)c);
    std::string prefix = !f.alt || base == 10 ? "" : std::string("0") + f.type;
    return finishNumber(f, neg, prefix, d, "", true);
}

std::string pad(const Spec& f, const std::string& s, char def) {
    size_t len = charCount(s);
    if ((size_t)f.width <= len) return s;
    size_t n = f.width - len;
    auto rep = [&](size_t k) { std::string r; r.reserve(k * f.fill.size()); while (k--) r += f.fill; return r; };
    char al = f.align ? f.align : def;
    return al == '<' ? s + rep(n) : al == '^' ? rep(n / 2) + s + rep(n - n / 2) : rep(n) + s;
}

int readNumber(VM& vm, const std::string& s, size_t& i, int limit, const char* what) {
    int64_t n = 0;
    while (i < s.size() && std::isdigit((unsigned char)s[i])) { n = n * 10 + (s[i++] - '0'); if (n > limit) vm.fail("ValueError", std::string("format: ") + what + " too large"); }
    return (int)n;
}

}  // namespace

/** format(v, spec) – the format mini-language of Python. */
std::string formatSpec(VM& vm, Value v, const std::string& spec) {
    if (vm.opClass(v)) {        // __format__ (datetime: f"{d:%Y-%m-%d}")
        bool done = false;
        Value r = vm.instanceOp(v, "__format__", vm.strv(spec), done);
        if (done) {
            if (!isStr(r)) vm.fail("TypeError", "__format__ must return a str");
            return S(r);
        }
    }
    if (spec.empty()) return vm.toStr(v);
    Spec f;
    size_t i = 0;
    size_t fl = byteAt(spec, 1);             // the fill character may be any Unicode character
    if (fl < spec.size() && std::strchr("<>^=", spec[fl])) { f.fill = spec.substr(0, fl); f.align = spec[fl]; i = fl + 1; }
    else if (std::strchr("<>^=", spec[0])) { f.align = spec[0]; i = 1; }
    auto at = [&](char c) { return i < spec.size() && spec[i] == c; };
    if (at('+') || at('-') || at(' ')) f.sign = spec[i++];
    if (at('#')) { f.alt = true; i++; }
    if (at('0')) { f.zero = true; i++; }
    f.width = readNumber(vm, spec, i, MAX_WIDTH, "width");
    if (at(',') || at('_')) f.group = spec[i++];
    if (at('.')) {
        i++;
        if (i >= spec.size() || !std::isdigit((unsigned char)spec[i])) vm.fail("ValueError", "Format specifier missing precision");
        f.prec = readNumber(vm, spec, i, MAX_PREC, "precision");
    }
    if (i < spec.size()) f.type = spec[i++];
    if (i < spec.size()) vm.fail("ValueError", "Invalid format specifier '" + spec + "' for object of type '" + vm.typeName(v) + "'");
    const bool isInt = isIntLike(v) && !v.isBool();
    if (isInt || v.isNum() || (v.isBool() && f.type)) {
        if (f.type == 0 && isInt && f.prec < 0) return formatInt(vm, f, v);
        if (f.type && std::strchr("bcdoxXn", f.type) && (isInt || v.isBool())) {
            if (f.prec >= 0) vm.fail("ValueError", "Precision not allowed in integer format specifier");
            if (f.type == 'c') { std::string c; uni::encode(c, (uint32_t)vm.intArg(v, "c")); return pad(f, c, '<'); }
            return formatInt(vm, f, v);
        }
        if (f.type && !std::strchr("eEfFgG%n", f.type)) badType(vm, f.type, v);
        if (f.type == 0 && isInt) vm.fail("ValueError", "Precision not allowed in integer format specifier");
        return formatFloat(f, v.isObj() ? bigToDouble(v) : vm.numArg(v, "format"));
    }
    if (f.type && f.type != 's') badType(vm, f.type, v);
    std::string s = vm.toStr(v);
    if (f.prec >= 0) s = s.substr(0, byteAt(s, (size_t)f.prec));
    if (isStr(v) && f.align == '=') vm.fail("ValueError", "'=' alignment not allowed in string format specifier");
    if (f.zero && f.fill == " ") f.fill = "0";
    return pad(f, s, '<');
}

/** Length of the white space character at byte i, or 0; and of the one that ends before byte e. */
static size_t spaceAt(const std::string& s, size_t i) {
    if (i >= s.size()) return 0;
    const unsigned char c = (unsigned char)s[i];
    if (c < 0xC2) return c == ' ' || (c >= 9 && c <= 13) || (c >= 28 && c <= 31) ? 1 : 0;
    const size_t n = c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    if (i + n > s.size()) return 0;
    const auto cp = uni::decode(s.substr(i, n));
    return cp.size() == 1 && uni::isSpace(cp[0]) ? n : 0;
}
static size_t spaceBefore(const std::string& s, size_t e) {
    if (e == 0) return 0;
    size_t i = e - 1;
    while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80 && e - i < 4) i--;
    return i + spaceAt(s, i) == e ? e - i : 0;
}

/** "…" % args */
std::string percentFormat(VM& vm, const std::string& fmt, Value args, bool raw) {      // raw: b"…" % args
    Rooted<ValVec> a(vm);
    const bool tuple = args.isObj() && args.o()->type == OT::List && ((ObjList*)args.o())->tuple;
    const bool mapping = args.isObj() && ((args.o()->type == OT::Dict && !((ObjDict*)args.o())->isSet) || (args.o()->type == OT::Inst && ((ObjInst*)args.o())->cls->lookup(vm.str("__getitem__"))));
    if (tuple) a = ((ObjList*)args.o())->v; else a.push_back(args);
    VM::RootScope roots(vm);
    std::string out;
    size_t k = 0;
    bool named = false;
    auto take = [&]() -> Value {
        if (k >= a.size()) vm.fail("TypeError", "not enough arguments for format string");
        return a[k++];
    };
    for (size_t i = 0; i < fmt.size(); i++) {
        if (fmt[i] != '%') { out += fmt[i]; continue; }
        i++;
        if (i < fmt.size() && fmt[i] == '%') { out += '%'; continue; }
        Value v;
        bool have = false;
        if (i < fmt.size() && fmt[i] == '(') {
            size_t e = fmt.find(')', i);
            if (e == std::string::npos) vm.fail("ValueError", "incomplete format key");
            if (!mapping) vm.fail("TypeError", "format requires a mapping");
            v = vm.getIndex(args, raw ? vm.bytes(fmt.substr(i + 1, e - i - 1)) : vm.strv(fmt.substr(i + 1, e - i - 1)));
            if (args.o()->type == OT::Inst) vm.roots.push_back(v);
            have = named = true;
            i = e + 1;
        }
        Spec f;
        bool left = false;
        for (; i < fmt.size() && std::strchr("#0- +", fmt[i]); i++) {
            if (fmt[i] == '#') f.alt = true;
            else if (fmt[i] == '0') f.zero = true;
            else if (fmt[i] == '-') left = true;
            else if (fmt[i] == '+' || f.sign != '+') f.sign = fmt[i];
        }
        if (i < fmt.size() && fmt[i] == '*') { i++; int64_t w = vm.intArg(take(), "*"); if (w < 0) { left = true; w = -w; } if (w > MAX_WIDTH) vm.fail("ValueError", "%: width too long"); f.width = (int)w; }
        else {
            size_t st = i;
            while (i < fmt.size() && std::isdigit((unsigned char)fmt[i])) i++;
            if (i - st > 5) vm.fail("ValueError", "%: format specification too long");
            if (i > st) f.width = std::min(MAX_WIDTH, std::atoi(fmt.substr(st, i - st).c_str()));
        }
        if (i < fmt.size() && fmt[i] == '.') {
            i++;
            if (i < fmt.size() && fmt[i] == '*') { i++; f.prec = (int)std::clamp<int64_t>(vm.intArg(take(), "*"), 0, MAX_PREC); }
            else f.prec = readNumber(vm, fmt, i, MAX_PREC, "precision");
        }
        while (i < fmt.size() && std::strchr("hlL", fmt[i])) i++;
        if (i >= fmt.size()) vm.fail("ValueError", "incomplete format");
        if (!have) v = take();
        char t = fmt[i];
        if (left) { f.align = '<'; f.zero = false; }
        auto number = [&]() {
            if (v.isObj() && v.o()->type == OT::Inst) {
                const bool real = std::strchr("eEfFgG", t), whole = std::strchr("diu", t);
                for (const char* n : {real ? "__float__" : whole ? "__int__" : "__index__", "__index__"}) if (Value* m = ((ObjInst*)v.o())->cls->lookup(vm.str(n))) {
                    v = vm.callValue(vm.bindMember(v, *m, ((ObjInst*)v.o())->cls), 0, nullptr);
                    vm.roots.push_back(v);
                    break;
                }
            }
            if (!(v.isNum() || v.isBool() || isIntLike(v))) vm.fail("TypeError", std::string("%") + t + (std::strchr("xXo", t) ? " format: an integer is required, not " : " format: a real number is required, not ") + vm.typeName(v));
        };
        switch (t) {
            case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': {
                number();
                if (!isIntLike(v)) {
                    if (t == 'x' || t == 'X' || t == 'o') vm.fail("TypeError", std::string("%") + t + " format: an integer is required, not float");
                    v = vm.callValue(Value::obj(vm.typeObjs["int"]), 1, &v);
                }
                f.type = t == 'i' || t == 'u' ? 'd' : t;
                if (f.prec >= 0) {          // %.3d: at least 3 digits
                    bool neg = false;
                    std::string d = intDigits(vm, v, t == 'o' ? 8 : t == 'x' || t == 'X' ? 16 : 10, neg);
                    while ((int)d.size() < f.prec) d.insert(d.begin(), '0');
                    out += finishNumber(f, neg, "", d, "", false);
                } else out += formatInt(vm, f, v);
                break;
            }
            case 'e': case 'E': case 'f': case 'F': case 'g': case 'G':
                number();
                f.type = t;
                out += formatFloat(f, v.isObj() ? bigToDouble(v) : vm.numArg(v, "%f"));
                break;
            case 'c': {
                std::string c;
                if (raw) {
                    if (v.isObj() && v.o()->type == OT::Bytes && ((ObjBytes*)v.o())->data.size() == 1) c = ((ObjBytes*)v.o())->data;
                    else if (isIntLike(v) && !v.isObj() && vm.intArg(v, "%c") >= 0 && vm.intArg(v, "%c") < 256) c = (char)vm.intArg(v, "%c");
                    else vm.fail("TypeError", "%c requires an integer in range(256) or a single byte");
                } else if (isStr(v)) c = S(v); else uni::encode(c, (uint32_t)vm.intArg(v, "%c"));
                out += pad(f, c, '>');
                break;
            }
            case 'b':
                if (!raw) vm.fail("ValueError", "unsupported format character 'b' (0x62) at index " + std::to_string(i));
                [[fallthrough]];
            case 's': case 'r': case 'a': {
                if (raw && (t == 's' || t == 'b')) {
                    if (v.isObj() && v.o()->type != OT::Bytes && vm.opClass(v)) { bool done = false; Value r = vm.instanceOp(v, "__bytes__", Value::nil(), done); if (done) v = r; }
                    if (!v.isObj() || v.o()->type != OT::Bytes) vm.fail("TypeError", std::string("%b requires a bytes-like object, or an object that implements __bytes__, not '") + vm.typeName(v) + "'");
                    std::string s = ((ObjBytes*)v.o())->data;
                    if (f.prec >= 0) s = s.substr(0, (size_t)f.prec);
                    if ((int)s.size() < f.width) s = f.align == '<' ? s + std::string((size_t)f.width - s.size(), ' ') : std::string((size_t)f.width - s.size(), ' ') + s;
                    out += s;
                    break;
                }
                std::string s = vm.toStr(v, t != 's');
                if (t == 'a' || (raw && t == 'r')) s = asciiRepr(s);
                if (f.prec >= 0) s = s.substr(0, byteAt(s, (size_t)f.prec));
                out += pad(f, s, '>');
                break;
            }
            default: vm.fail("ValueError", std::string("unsupported format character '") + t + "'");
        }
        if (out.size() > vm.limits.maxString) vm.error("String would be too long");
    }
    if (!named && !mapping && k < a.size()) vm.fail("TypeError", "not all arguments converted during string formatting");
    return out;
}

/** str.format / format_map: {} {0} {name} {a.b} {a[k]} {x!r:>{w}} */
static std::string strFormat(VM& vm, const std::string& s, int argc, Value* a, const KwArgs* kw, Value map, int& autoIdx, int depth) {
    if (depth > 4) vm.fail("ValueError", "Max string recursion exceeded");
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        if (c == '{' && i + 1 < s.size() && s[i + 1] == '{') { out += '{'; i++; continue; }
        if (c == '}') { if (i + 1 < s.size() && s[i + 1] == '}') { out += '}'; i++; continue; } vm.fail("ValueError", "Single '}' encountered in format string"); }
        if (c != '{') { out += c; continue; }
        size_t j = i + 1;
        int d = 1;
        for (; j < s.size(); j++) { if (s[j] == '{') d++; else if (s[j] == '}' && --d == 0) break; }
        if (j >= s.size()) vm.fail("ValueError", "expected '}' before end of string");
        std::string inner = s.substr(i + 1, j - i - 1);
        i = j;
        size_t e = 0;
        for (int br = 0; e < inner.size(); e++) { if (inner[e] == '[') br++; else if (inner[e] == ']') br--; else if (br == 0 && (inner[e] == ':' || inner[e] == '!')) break; }
        std::string field = inner.substr(0, e), spec;
        char conv = 0;
        if (e < inner.size() && inner[e] == '!') {
            conv = e + 1 < inner.size() ? inner[e + 1] : 0;
            if (!conv || !std::strchr("rsa", conv)) vm.fail("ValueError", "Unknown conversion specifier");
            e += 2;
        }
        if (e < inner.size() && inner[e] == ':') spec = inner.substr(e + 1);
        size_t h = field.find_first_of(".[");
        std::string head = field.substr(0, h);
        Value v;
        if (head.empty() || std::isdigit((unsigned char)head[0])) {
            int64_t idx = 0;
            if (head.empty()) idx = autoIdx++;
            else for (char ch : head) { if (!std::isdigit((unsigned char)ch) || idx > 100000) vm.fail("ValueError", "format(): bad index"); idx = idx * 10 + (ch - '0'); }
            if (idx >= argc) vm.fail("IndexError", "Replacement index " + std::to_string(idx) + " out of range for positional args tuple");
            v = a[idx];
        } else if (!map.isNil()) v = vm.getIndex(map, vm.strv(head));
        else {
            bool found = false;
            if (kw) for (auto& [k, x] : *kw) if (k->s == head) { v = x; found = true; }
            if (!found) vm.failKey(vm.strv(head), "'" + head + "'");
        }
        while (h != std::string::npos && h < field.size()) {
            if (field[h] == '.') {
                size_t n = field.find_first_of(".[", h + 1);
                std::string name = field.substr(h + 1, n == std::string::npos ? n : n - h - 1);
                if (name.compare(0, 1, "_") == 0) vm.fail("AttributeError", "format(): private attributes are not available");
                v = vm.getAttr(v, vm.str(name));
                h = n;
            } else {
                size_t n = field.find(']', h);
                if (n == std::string::npos) vm.fail("ValueError", "Missing ']' in format string");
                std::string key = field.substr(h + 1, n - h - 1);
                bool num = !key.empty() && key.size() < 10 && std::all_of(key.begin(), key.end(), [](unsigned char ch) { return std::isdigit(ch); });
                v = vm.getIndex(v, num ? Value::num(std::atoi(key.c_str())) : vm.strv(key));
                h = n + 1;
            }
        }
        if (spec.find('{') != std::string::npos) spec = strFormat(vm, spec, argc, a, kw, map, autoIdx, depth + 1);
        if (conv) { std::string t = vm.toStr(v, conv != 's'); v = vm.strv(conv == 'a' ? asciiRepr(t) : t); }
        out += formatSpec(vm, v, spec);
        if (out.size() > vm.limits.maxString) vm.error("String is too long");
    }
    return out;
}

/** str methods that need character positions, several separators or optional arguments. false = not handled here. */
bool strMethod(VM& vm, Value recv, const std::string& m, int argc, Value* a, const KwArgs* kw, Value& out) {
    const std::string& s = S(recv);
    auto named = [&](const char* n, int pos) -> Value {
        if (pos < argc) return a[pos];
        if (kw) for (auto& [k, v] : *kw) if (k->s == n) return v;
        return Value::nil();
    };
    auto listOf = [&](std::vector<std::string> parts, bool tuple = false) {
        ObjList* l = vm.list();
        l->tuple = tuple;
        if (parts.size() > vm.limits.maxCollection) vm.error("Too many items");
        l->v.reserve(parts.size());
        for (auto& p : parts) l->v.push_back(vm.strv(p));
        return Value::obj(l);
    };
    // [start, end) in characters → bytes; false when the range is empty in a way that cannot match
    auto range = [&](int first, size_t& lo, size_t& hi) {
        lo = 0; hi = s.size();
        if (argc <= first) return true;
        auto* str = (ObjStr*)recv.o();
        int64_t n = (int64_t)str->chars(), st = a[first].isNil() ? 0 : vm.sizeArg(a[first], m.c_str()), en = argc > first + 1 && !a[first + 1].isNil() ? vm.sizeArg(a[first + 1], m.c_str()) : n;
        if (st < 0) st = std::max<int64_t>(0, st + n);
        if (en < 0) en += n;
        en = std::min(en, n);
        if (st > n || en < st) return false;
        lo = str->byteAt((size_t)st); hi = str->byteAt((size_t)en);
        return true;
    };
    switch (m[0]) {
        case 's':
            if (m == "startswith") break;
            if (m == "split") {
                Value sep = named("sep", 0), mx = named("maxsplit", 1);
                int64_t left = mx.isNil() ? -1 : vm.sizeArg(mx, "split");
                std::vector<std::string> r;
                if (sep.isNil()) {
                    size_t i = 0;
                    while (true) {
                        while (size_t n = spaceAt(s, i)) i += n;
                        if (i >= s.size()) break;
                        if (left == 0) { size_t e = s.size(); while (size_t n = e > i ? spaceBefore(s, e) : 0) e -= n; r.push_back(s.substr(i, mx.isNil() ? e - i : std::string::npos)); break; }
                        size_t st = i;
                        while (i < s.size() && !spaceAt(s, i)) i++;
                        r.push_back(s.substr(st, i - st));
                        left--;
                    }
                } else {
                    if (!isStr(sep)) vm.fail("TypeError", std::string("must be str or None, not ") + vm.typeName(sep));
                    const std::string& p = S(sep);
                    if (p.empty()) vm.fail("ValueError", "empty separator");
                    size_t st = 0, k;
                    while (left != 0 && (k = findIn(s, p, st)) != std::string::npos) { r.push_back(s.substr(st, k - st)); st = k + p.size(); left--; }
                    r.push_back(s.substr(st));
                }
                out = listOf(std::move(r));
                return true;
            }
            if (m == "splitlines") {
                bool keep = vm.truthy(named("keepends", 0));
                std::vector<std::string> r;
                size_t st = 0;
                for (size_t i = 0; i < s.size(); i++) {
                    const unsigned char c = (unsigned char)s[i];
                    const size_t e = i;
                    if (c == 0xC2 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0x85) i++;                                  // next line
                    else if (c == 0xE2 && i + 2 < s.size() && (unsigned char)s[i + 1] == 0x80 && ((unsigned char)s[i + 2] | 1) == 0xA9) i += 2;       // line and paragraph separator
                    else if (!((c >= 10 && c <= 13) || (c >= 28 && c <= 30))) continue;
                    if (c == '\r' && i + 1 < s.size() && s[i + 1] == '\n') i++;
                    r.push_back(s.substr(st, (keep ? i + 1 : e) - st));
                    st = i + 1;
                }
                if (st < s.size()) r.push_back(s.substr(st));
                out = listOf(std::move(r));
                return true;
            }
            return false;
        case 'r':
            if (m == "rsplit") {
                Value sep = named("sep", 0), mx = named("maxsplit", 1);
                int64_t left = mx.isNil() ? -1 : vm.sizeArg(mx, "rsplit");
                std::vector<std::string> r;
                if (sep.isNil()) {
                    size_t e = s.size();
                    while (true) {
                        while (size_t n = spaceBefore(s, e)) e -= n;
                        if (e == 0) break;
                        if (left == 0) { size_t b = 0; while (size_t n = spaceAt(s, b)) b += n; r.push_back(s.substr(mx.isNil() ? b : 0, e - (mx.isNil() ? b : 0))); break; }
                        size_t st = e;
                        while (st > 0 && !spaceBefore(s, st)) st--;
                        r.push_back(s.substr(st, e - st));
                        e = st;
                        left--;
                    }
                } else {
                    const std::string& p = isStr(sep) ? S(sep) : strArg(vm, argc, a, 0, "rsplit");
                    if (p.empty()) vm.fail("ValueError", "empty separator");
                    size_t e = s.size(), k;
                    while (left != 0 && e >= p.size() && (k = rfindIn(s, p, e - p.size())) != std::string::npos) { r.push_back(s.substr(k + p.size(), e - k - p.size())); e = k; left--; }
                    r.push_back(s.substr(0, e));
                }
                std::reverse(r.begin(), r.end());
                out = listOf(std::move(r));
                return true;
            }
            if (m == "rpartition") {
                const std::string& p = strArg(vm, argc, a, 0, "rpartition");
                if (p.empty()) vm.fail("ValueError", "empty separator");
                size_t k = rfindIn(s, p, s.size());
                out = k == std::string::npos ? listOf({"", "", s}, true) : listOf({s.substr(0, k), p, s.substr(k + p.size())}, true);
                return true;
            }
            if (m == "removeprefix") { auto& p = strArg(vm, argc, a, 0, "removeprefix"); out = s.compare(0, p.size(), p) == 0 ? vm.strv(s.substr(p.size())) : recv; return true; }
            if (m == "removesuffix") { auto& p = strArg(vm, argc, a, 0, "removesuffix"); out = s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0 ? vm.strv(s.substr(0, s.size() - p.size())) : recv; return true; }
            if (m == "replace") {
                auto &from = strArg(vm, argc, a, 0, "replace"), &to = strArg(vm, argc, a, 1, "replace");
                if (!from.empty()) return false;
                int64_t left = argc > 2 ? vm.sizeArg(a[2], "replace") : -1;         // between every two characters
                std::string r;
                for (size_t i = 0; i <= s.size(); i++) {
                    if ((i == s.size() || ((unsigned char)s[i] & 0xC0) != 0x80) && left != 0) { r += to; left--; }
                    if (i < s.size()) r += s[i];
                    if (r.size() > vm.limits.maxString) vm.error("String would be too long");
                }
                out = vm.strv(r);
                return true;
            }
            [[fallthrough]];
        case 'f': case 'i': case 'c':
            if (m == "find" || m == "index" || m == "rfind" || m == "rindex") {
                auto& p = strArg(vm, argc, a, 0, m.c_str());
                size_t lo, hi, k = std::string::npos;
                if (range(1, lo, hi) && p.size() <= hi - lo) {
                    if (m[0] == 'r') { k = rfindIn(s, p, hi - p.size()); if (k != std::string::npos && k < lo) k = std::string::npos; }
                    else { k = findIn(std::string_view(s).substr(0, hi), p, lo); if (k == std::string_view::npos) k = std::string::npos; }
                }
                if (k == std::string::npos) { if (m == "index" || m == "rindex") vm.fail("ValueError", "substring not found"); out = Value::num(-1); return true; }
                out = Value::num((double)((ObjStr*)recv.o())->charAt(k));         // in characters, not bytes
                return true;
            }
            if (m == "count") {
                auto& p = strArg(vm, argc, a, 0, "count");
                size_t lo, hi;
                if (!range(1, lo, hi)) { out = Value::num(0); return true; }
                if (p.empty()) { out = Value::num((double)charCount(s.substr(lo, hi - lo)) + 1); return true; }
                int64_t n = 0;
                for (size_t k = lo; (k = findIn(std::string_view(s).substr(0, hi), p, k)) != std::string_view::npos; k += p.size()) n++;
                out = Value::num((double)n);
                return true;
            }
            if (m == "format") { int idx = 0; out = vm.strv(strFormat(vm, s, argc, a, kw, Value::nil(), idx, 0)); return true; }
            if (m == "format_map") { if (argc != 1) vm.fail("TypeError", "format_map() takes exactly one argument"); int idx = 0; out = vm.strv(strFormat(vm, s, 0, nullptr, nullptr, a[0], idx, 0)); return true; }
            if (m == "isascii") { out = Value::boolean(((ObjStr*)recv.o())->isAscii()); return true; }
            if (m == "isidentifier") {
                bool ok = !s.empty(), first = true;
                for (uint32_t c : uni::decode(s)) { ok = ok && (uni::flags(c) & (first ? uni::F_START : uni::F_CONTINUE)); first = false; }
                out = Value::boolean(ok);
                return true;
            }
            if (m == "isprintable") { bool ok = true; for (uint32_t c : uni::decode(s)) ok = ok && uni::isPrintable(c); out = Value::boolean(ok); return true; }
            if (m == "istitle") {
                bool prev = false, any = false, ok = true;
                for (uint32_t c : uni::decode(s)) {
                    if (uni::flags(c) & (uni::F_UPPER | uni::F_TITLE)) { ok = ok && !prev; prev = any = true; }
                    else if (uni::isLower(c)) { ok = ok && prev; prev = any = true; }
                    else prev = false;
                }
                out = Value::boolean(ok && any);
                return true;
            }
            if (m == "center") {
                int64_t w = argc > 0 ? vm.intArg(a[0], "center") : 0, n = (int64_t)charCount(s);
                if (w <= n) { out = recv; return true; }
                if (w > (int64_t)vm.limits.maxString) vm.error("String too long");
                std::string fill = argc > 1 ? strArg(vm, argc, a, 1, "center") : " ", r;
                int64_t p = w - n, l = p / 2 + (p & w & 1);
                for (int64_t i = 0; i < l; i++) r += fill;
                r += s;
                for (int64_t i = l; i < p; i++) r += fill;
                out = vm.strv(r);
                return true;
            }
            return false;
        case 'p':
            if (m == "partition") {
                const std::string& p = strArg(vm, argc, a, 0, "partition");
                if (p.empty()) vm.fail("ValueError", "empty separator");
                size_t k = findIn(s, p);
                out = k == std::string::npos ? listOf({s, "", ""}, true) : listOf({s.substr(0, k), p, s.substr(k + p.size())}, true);
                return true;
            }
            return false;
        case 'e':
            if (m == "endswith") break;
            if (m == "expandtabs") {
                Value t = named("tabsize", 0);
                int64_t w = t.isNil() ? 8 : std::clamp<int64_t>(vm.intArg(t, "expandtabs"), 0, 1000);
                std::string r;
                int64_t col = 0;
                for (char c : s) {
                    if (c == '\t') { int64_t n = w ? w - col % w : 0; r.append((size_t)n, ' '); col += n; }
                    else { r += c; if (c == '\n' || c == '\r') col = 0; else if (((unsigned char)c & 0xC0) != 0x80) col++; }
                    if (r.size() > vm.limits.maxString) vm.error("String would be too long");
                }
                out = vm.strv(r);
                return true;
            }
            return false;
        case 't':
            if (m == "translate") {
                if (argc != 1) vm.fail("TypeError", "translate() takes exactly one argument");
                std::string r;
                const bool dict = a[0].isObj() && a[0].o()->type == OT::Dict;
                if (!dict) vm.fail("TypeError", "translate() needs a dict (see str.maketrans)");
                for (uint32_t c : uni::decode(s)) {
                    Value* v = arg<ObjDict>(a[0])->find(Value::num(c));
                    if (!v) uni::encode(r, c);
                    else if (isStr(*v)) r += S(*v);
                    else if (!v->isNil()) uni::encode(r, (uint32_t)vm.intArg(*v, "translate"));
                    if (r.size() > vm.limits.maxString) vm.error("String would be too long");
                }
                out = vm.strv(r);
                return true;
            }
            return false;
        case 'z':
            if (m == "zfill" && argc == 1 && !s.empty() && (s[0] == '-' || s[0] == '+')) {
                int64_t w = vm.intArg(a[0], "zfill"), n = (int64_t)charCount(s);
                if (w > (int64_t)vm.limits.maxString) vm.error("String too long");
                out = w <= n ? recv : vm.strv(s.substr(0, 1) + std::string((size_t)(w - n), '0') + s.substr(1));
                return true;
            }
            return false;
        default: return false;
    }
    // startswith / endswith (text or tuple of texts, optional range)
    size_t lo, hi;
    if (argc < 1) vm.fail("TypeError", m + "() takes at least 1 argument");
    bool in = range(1, lo, hi), ok = false;
    Rooted<ValVec> opts(vm, a[0].isObj() && a[0].o()->type == OT::List && arg<ObjList>(a[0])->tuple ? arg<ObjList>(a[0])->v : ValVec{a[0]});
    for (auto& x : opts) {
        if (!isStr(x)) vm.fail("TypeError", m + " first arg must be str or a tuple of str, not " + vm.typeName(x));
        auto& p = S(x);
        if (in && p.size() <= hi - lo && s.compare(m[0] == 's' ? lo : hi - p.size(), p.size(), p) == 0) { ok = true; break; }
    }
    out = Value::boolean(ok);
    return true;
}

}  // namespace vx
