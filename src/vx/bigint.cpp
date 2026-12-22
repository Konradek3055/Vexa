// Exact integers beyond 2^51 (Python-style arbitrary precision).
//
// Small integers stay plain numbers in Value (fast path, exact up to 2^51). When an integer operation leaves that
// range, the VM switches to ObjBigInt: sign + magnitude in base 2^32. Results that fit back into 2^51 become plain
// numbers again. Size is limited (MAX_WORDS) and the work is charged to the VM budget, so the sandbox stays safe.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

#include "ops.h"
#include "vx.h"

namespace vx {

namespace {

constexpr double SAFE = INT_LIMIT;

using Mag = Words;

[[noreturn]] void tooLarge(VM& vm) { vm.fail("OverflowError", "integer too large (limit about " + std::to_string(vm.limits.maxIntWords * 32 * 30103 / 100000 / 1000) + "000 digits)"); }

void trim(Mag& m) { while (!m.empty() && m.back() == 0) m.pop_back(); }

int cmpMag(const Mag& a, const Mag& b) {
    if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
    for (size_t i = a.size(); i-- > 0;) if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}

Mag addMag(const Mag& a, const Mag& b) {
    Mag r(std::max(a.size(), b.size()) + 1, 0);
    uint64_t carry = 0;
    for (size_t i = 0; i < r.size(); i++) {
        uint64_t s = carry + (i < a.size() ? a[i] : 0) + (i < b.size() ? b[i] : 0);
        r[i] = (uint32_t)s;
        carry = s >> 32;
    }
    trim(r);
    return r;
}

Mag subMag(const Mag& a, const Mag& b) {   // |a| >= |b|
    Mag r(a.size(), 0);
    int64_t borrow = 0;
    for (size_t i = 0; i < a.size(); i++) {
        int64_t s = (int64_t)a[i] - borrow - (i < b.size() ? b[i] : 0);
        borrow = s < 0;
        r[i] = (uint32_t)(s + (borrow << 32));
    }
    trim(r);
    return r;
}

/** r[0 .. n + m) = a × b, digit by digit. */
void mulPlain(const uint32_t* a, size_t n, const uint32_t* b, size_t m, uint32_t* r) {
    std::memset(r, 0, (n + m) * sizeof *r);
    for (size_t i = 0; i < n; i++) {
        uint64_t carry = 0;
        for (size_t j = 0; j < m; j++) {
            const uint64_t t = (uint64_t)a[i] * b[j] + r[i + j] + carry;
            r[i + j] = (uint32_t)t;
            carry = t >> 32;
        }
        r[i + m] = (uint32_t)carry;
    }
}

/** Two numbers of n digits; from KARATSUBA digits on three products of half the size replace four. */
constexpr size_t KARATSUBA = 40;
void mulSame(const uint32_t* a, const uint32_t* b, size_t n, uint32_t* r) {
    if (n < KARATSUBA) return mulPlain(a, n, b, n, r);
    const size_t h = n / 2, k = n - h;              // low half h digits, high half k >= h digits
    mulSame(a, b, h, r);
    mulSame(a + h, b + h, k, r + 2 * h);
    // (a0 + a1)(b0 + b1): sums of k + 1 digits
    Mag scratch(4 * (k + 1));
    uint32_t *s = scratch.data(), *u = s + k + 1, *mid = u + k + 1;
    auto sum = [&](const uint32_t* x, uint32_t* out) {
        uint64_t c = 0;
        for (size_t i = 0; i < k; i++) { c += (uint64_t)x[h + i] + (i < h ? x[i] : 0); out[i] = (uint32_t)c; c >>= 32; }
        out[k] = (uint32_t)c;
    };
    sum(a, s); sum(b, u);
    mulSame(s, u, k + 1, mid);
    auto take = [&](const uint32_t* x, size_t m) {
        int64_t c = 0;
        for (size_t i = 0; i < 2 * (k + 1); i++) { c += (int64_t)mid[i] - (i < m ? x[i] : 0); mid[i] = (uint32_t)c; c >>= 32; }
    };
    take(r, 2 * h); take(r + 2 * h, 2 * k);
    uint64_t c = 0;
    for (size_t i = 0; h + i < 2 * n; i++) { c += (uint64_t)r[h + i] + (i < 2 * (k + 1) ? mid[i] : 0); r[h + i] = (uint32_t)c; c >>= 32; }
}

Mag mulMag(const Mag& a, const Mag& b) {
    if (a.empty() || b.empty()) return {};
    const Mag &x = a.size() >= b.size() ? a : b, &y = a.size() >= b.size() ? b : a;
    const size_t n = x.size(), m = y.size();
    Mag r(n + m, 0);
    if (m < KARATSUBA) { mulPlain(x.data(), n, y.data(), m, r.data()); trim(r); return r; }
    // the longer number in pieces as long as the shorter one
    Mag part(2 * m), tail(m);
    for (size_t at = 0; at < n; at += m) {
        const uint32_t* p = x.data() + at;
        if (at + m > n) { std::fill(tail.begin(), tail.end(), 0); std::copy(p, x.data() + n, tail.begin()); p = tail.data(); }
        mulSame(p, y.data(), m, part.data());
        uint64_t c = 0;
        for (size_t i = 0; at + i < r.size() && (i < 2 * m || c); i++) { c += (uint64_t)r[at + i] + (i < 2 * m ? part[i] : 0); r[at + i] = (uint32_t)c; c >>= 32; }
    }
    trim(r);
    return r;
}

// divide magnitude by a small number, returns remainder
uint32_t divSmall(Mag& a, uint32_t d) {
    uint64_t rem = 0;
    for (size_t i = a.size(); i-- > 0;) {
        uint64_t cur = (rem << 32) | a[i];
        a[i] = (uint32_t)(cur / d);
        rem = cur % d;
    }
    trim(a);
    return (uint32_t)rem;
}

/** Long division of magnitudes (Knuth, algorithm D): q = a / b, r = a % b. */
void divMag(const Mag& a, const Mag& b, Mag& q, Mag& r) {
    q.clear();
    r.clear();
    if (cmpMag(a, b) < 0) { r = a; return; }
    if (b.size() == 1) {
        q = a;
        const uint32_t rem = divSmall(q, b[0]);
        if (rem) r.push_back(rem);
        return;
    }
    const size_t n = b.size(), m = a.size() - n;
    const int s = std::countl_zero(b.back());
    auto shifted = [s](const Mag& x, size_t len) {
        Mag o(len, 0);
        for (size_t i = 0; i < x.size(); i++) {
            o[i] |= x[i] << s;
            if (s && i + 1 < len) o[i + 1] = x[i] >> (32 - s);
        }
        return o;
    };
    const Mag v = shifted(b, n);
    Mag u = shifted(a, a.size() + 1);
    q.assign(m + 1, 0);
    for (size_t j = m + 1; j-- > 0;) {
        const uint64_t top = (uint64_t)u[j + n] << 32 | u[j + n - 1];
        uint64_t d = top / v[n - 1], rem = top % v[n - 1];
        while (d >> 32 || d * v[n - 2] > (rem << 32 | u[j + n - 2])) { d--; rem += v[n - 1]; if (rem >> 32) break; }
        int64_t borrow = 0;
        uint64_t carry = 0;
        for (size_t i = 0; i < n; i++) {
            const uint64_t p = d * v[i] + carry;
            carry = p >> 32;
            const int64_t t = (int64_t)u[i + j] - (int64_t)(uint32_t)p + borrow;
            u[i + j] = (uint32_t)t;
            borrow = t >> 32;
        }
        const int64_t t = (int64_t)u[j + n] - (int64_t)carry + borrow;
        u[j + n] = (uint32_t)t;
        if (t < 0) {                    // one too many: add the divisor back
            d--;
            uint64_t c = 0;
            for (size_t i = 0; i < n; i++) { c += (uint64_t)u[i + j] + v[i]; u[i + j] = (uint32_t)c; c >>= 32; }
            u[j + n] += (uint32_t)c;
        }
        q[j] = (uint32_t)d;
    }
    r.assign(n, 0);
    for (size_t i = 0; i < n; i++) r[i] = u[i] >> s | (s ? (uint32_t)((uint64_t)u[i + 1] << (32 - s)) : 0);
    trim(q);
    trim(r);
}

size_t bitsOf(const Mag& m) { return m.empty() ? 0 : m.size() * 32 - (size_t)std::countl_zero(m.back()); }

/** (m + sticky) × 2^e as the nearest double, ties to even. `sticky`: something below the lowest bit was dropped. */
double scaled(const Mag& m, bool sticky, int64_t e) {
    const size_t n = bitsOf(m);
    if (!n) return 0.0;
    if ((int64_t)n + e > 1024) return INFINITY;
    int64_t keep = 53;                                              // fewer bits for subnormal numbers
    if ((int64_t)n + e < -1021) keep = 53 - (-1021 - ((int64_t)n + e));
    if (keep < 0) return 0.0;
    const size_t drop = (int64_t)n > keep ? n - (size_t)keep : 0;
    auto bit = [&](size_t i) { return (m[i / 32] >> (i % 32)) & 1; };
    uint64_t top = 0;
    for (size_t i = n; i-- > drop;) top = top << 1 | bit(i);
    if (drop) {
        const bool half = bit(drop - 1);
        for (size_t i = 0; i + 1 < drop && !sticky; i++) if (i % 32 == 0 && i + 32 < drop && !m[i / 32]) i += 31; else sticky = bit(i);
        if (half && (sticky || (top & 1))) top++;
    }
    return std::ldexp((double)top, (int)(e + (int64_t)drop));
}

Mag shiftLeft(const Mag& x, size_t n) {
    Mag r(n / 32, 0);
    const int bits = (int)(n % 32);
    uint32_t carry = 0;
    for (uint32_t w : x) { r.push_back(bits ? w << bits | carry : w); carry = bits ? w >> (32 - bits) : 0; }
    if (carry) r.push_back(carry);
    return r;
}

/** a / b as the nearest double. */
double divide(const Mag& a, const Mag& b) {
    const int64_t shift = 66 - ((int64_t)bitsOf(a) - (int64_t)bitsOf(b));           // the quotient gets at least 65 bits
    Mag q, r;
    if (shift >= 0) divMag(shiftLeft(a, (size_t)shift), b, q, r); else divMag(a, shiftLeft(b, (size_t)-shift), q, r);
    return scaled(q, !r.empty(), -shift);
}

struct Big { bool neg = false; Mag mag; };

Big fromDouble(double d) {      // d is integral
    Big b;
    b.neg = d < 0;
    double x = std::fabs(d);
    while (x >= 1) {
        double hi = std::floor(x / 4294967296.0);
        b.mag.push_back((uint32_t)(x - hi * 4294967296.0));
        x = hi;
    }
    trim(b.mag);
    return b;
}

double toDouble(const Big& b) {
    double r = 0;
    if (b.mag.size() <= 1) r = b.mag.empty() ? 0 : b.mag[0];
    else if (b.mag.size() == 2) r = (double)((uint64_t)b.mag[1] << 32 | b.mag[0]);
    else r = scaled(b.mag, false, 0);
    return b.neg ? -r : r;
}

Big toBig(VM& vm, Value v) {
    if (v.isObj() && v.o()->type == OT::BigInt) { auto* o = (ObjBigInt*)v.o(); return {o->neg, o->mag}; }
    if (v.isBool()) return fromDouble(v.b() ? 1 : 0);
    if (!v.isNum() || v.fl() || v.n() != std::floor(v.n())) vm.fail("TypeError", "big int operation needs integers");
    return fromDouble(v.n());
}

Value make(VM& vm, Big b) {
    trim(b.mag);
    if (b.mag.size() > vm.limits.maxIntWords) tooLarge(vm);
    if (b.mag.size() <= 1 || (b.mag.size() == 2 && b.mag[1] < (1u << 19))) return Value::num(b.mag.empty() ? 0.0 : toDouble(b));
    auto* o = vm.alloc<ObjBigInt>();
    o->neg = b.neg && !b.mag.empty();
    o->mag = std::move(b.mag);
    return Value::obj(o);
}

Big addBig(const Big& a, const Big& b) {
    if (a.neg == b.neg) return {a.neg, addMag(a.mag, b.mag)};
    int c = cmpMag(a.mag, b.mag);
    if (c == 0) return {};
    if (c > 0) return {a.neg, subMag(a.mag, b.mag)};
    return {b.neg, subMag(b.mag, a.mag)};
}

}  // namespace

bool isIntLike(Value v) {
    return (v.isNum() && !v.fl() && v.n() == std::floor(v.n())) || v.isBool() || (v.isObj() && v.o()->type == OT::BigInt);
}

double bigToDouble(Value v) { auto* o = (ObjBigInt*)v.o(); return toDouble({o->neg, o->mag}); }

// Integer arithmetic with exact results. Returns false when the operation is not an exact integer operation
// (then the caller uses floats or reports a type error).
Value intOf(VM& vm, double whole) { return make(vm, fromDouble(whole)); }
Value bigValue(double v) {
    MemCount* c = MemCount::current();
    return std::isfinite(v) && v == std::floor(v) && c && c->vm ? intOf(*c->vm, v) : Value::fnum(v);
}
Value makeInt(VM& vm, bool neg, Words mag) { return make(vm, {neg, std::move(mag)}); }

bool bigArith(VM& vm, int op, Value a, Value b, Value& out) {
    if (!isIntLike(a) || !isIntLike(b)) return false;
    Big x = toBig(vm, a), y = toBig(vm, b);
    {
        const double n = (double)std::max(x.mag.size(), y.mag.size()) + 1, m = (double)std::min(x.mag.size(), y.mag.size()) + 1;
        vm.budget((int64_t)(op == B_ADD || op == B_SUB ? n / 4 : op == B_MUL && m > KARATSUBA ? n * std::pow(m, 0.585) * 2 : n * m / 4) + 1);
    }
    switch (op) {
        case B_ADD: out = make(vm, addBig(x, y)); return true;
        case B_SUB: y.neg = !y.neg && !y.mag.empty(); out = make(vm, addBig(x, y)); return true;
        case B_MUL: out = make(vm, {x.neg != y.neg, mulMag(x.mag, y.mag)}); return true;
        case B_DIV: {
            if (y.mag.empty()) vm.fail("ZeroDivisionError", "division by zero");
            const double r = divide(x.mag, y.mag);
            if (std::isinf(r)) vm.fail("OverflowError", "integer division result too large for a float");
            out = Value::fnum(x.neg != y.neg ? -r : r);
            return true;
        }
        case B_IDIV: case B_MOD: {
            if (y.mag.empty()) vm.fail("ZeroDivisionError", "integer division or modulo by zero");
            Mag q, r;
            divMag(x.mag, y.mag, q, r);
            Big Q{x.neg != y.neg, q}, R{x.neg, r};
            // Python floor semantics: remainder has the sign of the divisor
            if (!R.mag.empty() && x.neg != y.neg) {
                Q = addBig(Q, {true, {1}});
                R = addBig(R, y);
            }
            out = make(vm, op == B_IDIV ? Q : R);
            return true;
        }
        case B_POW: {
            if (y.neg) return false;                  // negative exponent → float
            if (y.mag.size() > 1) vm.fail("OverflowError", "exponent too large");
            uint32_t e = y.mag.empty() ? 0 : y.mag[0];
            Big r{false, {1}}, base = x;
            while (e) {
                if (e & 1) { r = {r.neg != base.neg, mulMag(r.mag, base.mag)}; if (r.mag.size() > vm.limits.maxIntWords) tooLarge(vm); }
                e >>= 1;
                if (e) { base = {false, mulMag(base.mag, base.mag)}; if (base.mag.size() > vm.limits.maxIntWords) tooLarge(vm); }
                vm.budget((int64_t)(2 * std::pow((double)std::max(r.mag.size(), base.mag.size()), 1.585)) + 1);
            }
            out = make(vm, r);
            return true;
        }
        default: return false;
    }
}

int bigCompare(VM& vm, Value a, Value b) {
    if (!isIntLike(a) || !isIntLike(b)) {       // big int vs float
        const bool left = isIntLike(a);
        const double f = vm.numArg(left ? b : a, "compare");
        const Big n = toBig(vm, left ? a : b);
        int c;                                  // the integer compared with the float, exactly
        if (!std::isfinite(f)) c = f > 0 ? -1 : 1;
        else {
            const Big t = fromDouble(std::trunc(f));
            c = n.neg != t.neg && !(n.mag.empty() && t.mag.empty()) ? (n.neg ? -1 : 1) : cmpMag(n.mag, t.mag) * (n.neg ? -1 : 1);
            if (!c && f != std::trunc(f)) c = f > 0 ? -1 : 1;
        }
        return left ? c : -c;
    }
    Big x = toBig(vm, a), y = toBig(vm, b);
    if (x.neg != y.neg) return x.neg ? -1 : 1;
    int c = cmpMag(x.mag, y.mag);
    return x.neg ? -c : c;
}

bool bigEquals(Value v, double d) {
    if (!std::isfinite(d) || d != std::floor(d)) return false;
    auto* o = (ObjBigInt*)v.o();
    const Big b = fromDouble(d);
    return b.neg == o->neg && b.mag == o->mag;
}

std::string bigToString(Value v) {
    auto* o = (ObjBigInt*)v.o();
    Mag m = o->mag;
    std::string digits;
    while (!m.empty()) {
        uint32_t r = divSmall(m, 1000000000);
        char buf[16];
        snprintf(buf, sizeof buf, m.empty() ? "%u" : "%09u", r);
        const size_t n = std::strlen(buf);
        for (size_t i = n; i-- > 0;) digits += buf[i];
    }
    if (digits.empty()) digits = "0";
    std::reverse(digits.begin(), digits.end());
    return o->neg ? "-" + digits : digits;
}

size_t bigHash(Value v) {
    auto* o = (ObjBigInt*)v.o();
    const double d = bigToDouble(v);
    if (std::isfinite(d)) {
        size_t low = 0;                         // a value that a float holds exactly has the hash of that float
        while (!o->mag[low / 32]) low += 32;
        low += (size_t)std::countr_zero(o->mag[low / 32]);
        if (bitsOf(o->mag) - low <= 53) return std::hash<double>()(d);
    }
    size_t h = o->neg ? 0x9e3779b97f4a7c15ull : 0;
    for (uint32_t w : o->mag) h = h * 1000003 ^ w;
    return h;
}

std::string intDigits(VM& vm, Value v, int base, bool& neg) {
    if (base == 10 && v.isObj()) { std::string s = bigToString(v); neg = s[0] == '-'; return neg ? s.substr(1) : s; }
    Big b = toBig(vm, v);
    neg = b.neg && !b.mag.empty();
    const uint32_t chunk = base == 10 ? 1000000000u : base == 8 ? 1u << 30 : base == 2 ? 1u << 31 : 1u << 28;
    const int digits = base == 10 ? 9 : base == 8 ? 10 : base == 2 ? 31 : 7;
    std::string r;
    while (!b.mag.empty()) {
        uint32_t d = divSmall(b.mag, chunk);
        for (int i = 0; i < digits && (d || !b.mag.empty()); i++) { r += "0123456789abcdef"[d % base]; d /= base; }
    }
    if (r.empty()) r = "0";
    std::reverse(r.begin(), r.end());
    return r;
}

int64_t bitLength(VM& vm, Value v, int64_t* ones) {
    Big b = toBig(vm, v);
    if (ones) { *ones = 0; for (uint32_t w : b.mag) *ones += std::popcount(w); }
    if (b.mag.empty()) return 0;
    int64_t n = (int64_t)(b.mag.size() - 1) * 32;
    for (uint32_t w = b.mag.back(); w; w >>= 1) n++;
    return n;
}

Value bigBits(VM& vm, int op, Value a, Value b) {
    Big x = toBig(vm, a), y = toBig(vm, b);
    vm.budget((int64_t)(x.mag.size() + y.mag.size()) / 4 + 1);
    if (op == B_SHL || op == B_SHR) {
        if (y.neg) vm.fail("ValueError", "negative shift count");
        if (x.mag.empty()) return Value::num(0);
        if (y.mag.size() > 1 || (op == B_SHL && y.mag.size() == 1 && y.mag[0] > vm.limits.maxIntWords * 32)) {
            if (op == B_SHR) return Value::num(x.neg ? -1 : 0);
            tooLarge(vm);
        }
        uint32_t n = y.mag.empty() ? 0 : y.mag[0];
        size_t words = n / 32, bits = n % 32;
        if (op == B_SHL) {
            Mag r(words, 0);
            uint32_t carry = 0;
            for (uint32_t w : x.mag) { r.push_back(bits ? (w << bits) | carry : w); carry = bits ? w >> (32 - bits) : 0; }
            if (carry) r.push_back(carry);
            return make(vm, {x.neg, r});
        }
        bool lost = false;              // a negative number rounds down: -5 >> 1 == -3
        for (size_t i = 0; i < x.mag.size() && i < words; i++) lost |= x.mag[i] != 0;
        if (words < x.mag.size() && bits) lost |= (x.mag[words] & ((1u << bits) - 1)) != 0;
        Mag r;
        for (size_t i = words; i < x.mag.size(); i++) r.push_back(bits ? (x.mag[i] >> bits) | (i + 1 < x.mag.size() ? x.mag[i + 1] << (32 - bits) : 0) : x.mag[i]);
        trim(r);
        Big q{x.neg, r};
        if (x.neg && lost) q = addBig(q, {true, {1}});
        return make(vm, q);
    }
    const size_t n = std::max(x.mag.size(), y.mag.size()) + 1;
    auto twos = [n](Big& v) {
        v.mag.resize(n, 0);
        if (!v.neg) return;
        uint64_t c = 1;
        for (auto& w : v.mag) { c += (uint32_t)~w; w = (uint32_t)c; c >>= 32; }
    };
    twos(x); twos(y);
    Big r;
    r.mag.resize(n);
    for (size_t i = 0; i < n; i++) r.mag[i] = op == B_AND ? x.mag[i] & y.mag[i] : op == B_OR ? x.mag[i] | y.mag[i] : x.mag[i] ^ y.mag[i];
    r.neg = r.mag.back() >> 31;
    if (r.neg) { uint64_t c = 1; for (auto& w : r.mag) { c += (uint32_t)~w; w = (uint32_t)c; c >>= 32; } }
    return make(vm, r);
}

/** int(text, base): 0 takes the base from the prefix. false: this is not a number. */
bool parseInt(VM& vm, const std::string& s, int base, Value& out) {
    size_t i = 0, end = s.size();
    auto space = [](char c) { return c == ' ' || (c >= '\t' && c <= '\r'); };
    while (i < end && space(s[i])) i++;
    while (end > i && space(s[end - 1])) end--;
    bool neg = false;
    if (i < end && (s[i] == '+' || s[i] == '-')) neg = s[i++] == '-';
    bool prefix = false, zeros = false;
    if (i + 1 < end && s[i] == '0') {
        const char c = (char)(s[i + 1] | 32);
        const int b = c == 'x' ? 16 : c == 'o' ? 8 : c == 'b' ? 2 : 0;
        if (b && (base == 0 || base == b)) { base = b; i += 2; prefix = true; }
        else if (base == 0) zeros = true;           // 0 and 00 are numbers, 010 is not
    }
    if (base == 0) base = 10;
    if (i < end && s[i] == '_' && prefix) i++;
    if (i >= end || s[i] == '_' || s[end - 1] == '_') return false;
    Big b;
    const int bits = base == 2 ? 1 : base == 4 ? 2 : base == 8 ? 3 : base == 16 ? 4 : base == 32 ? 5 : 0;
    std::vector<uint8_t> digits;
    digits.reserve(end - i);
    for (; i < end; i++) {
        const char c = s[i];
        if (c == '_') { if (s[i - 1] == '_') return false; continue; }
        const int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'z' ? (c | 32) - 'a' + 10 : 99;
        if (d >= base) return false;
        digits.push_back((uint8_t)d);
    }
    if (zeros) for (uint8_t d : digits) if (d) return false;
    auto check = [&] { if (b.mag.size() > vm.limits.maxIntWords) vm.fail("ValueError", "integer string too long"); };
    if (bits) {                                     // the digits are the bits
        uint64_t acc = 0;
        int have = 0;
        vm.budget((int64_t)digits.size() / 16);
        for (size_t k = digits.size(); k--;) {
            acc |= (uint64_t)digits[k] << have;
            have += bits;
            if (have >= 32) { b.mag.push_back((uint32_t)acc); acc >>= 32; have -= 32; }
        }
        if (acc) b.mag.push_back((uint32_t)acc);
        check();
    } else {
        for (size_t k = 0; k < digits.size();) {
            uint32_t chunk = 0, scale = 1;          // as many digits at a time as fit
            while (k < digits.size() && (uint64_t)scale * base <= UINT32_MAX) { chunk = chunk * base + digits[k++]; scale *= base; }
            uint64_t carry = chunk;
            for (auto& w : b.mag) { const uint64_t t = (uint64_t)w * scale + carry; w = (uint32_t)t; carry = t >> 32; }
            if (carry) b.mag.push_back((uint32_t)carry);
            vm.budget((int64_t)b.mag.size() / 8);
            check();
        }
    }
    while (!b.mag.empty() && !b.mag.back()) b.mag.pop_back();
    b.neg = neg && !b.mag.empty();
    out = make(vm, b);
    return true;
}

// int("123…") for long decimal literals and strings
bool parseBigInt(VM& vm, const std::string& s, Value& out) {
    size_t i = 0;
    bool neg = false;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) i++;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) neg = s[i++] == '-';
    Big b;
    size_t digits = 0;
    uint32_t chunk = 0, scale = 1;                  // nine digits at a time
    auto add = [&] {
        uint64_t carry = chunk;
        for (auto& w : b.mag) { uint64_t t = (uint64_t)w * scale + carry; w = (uint32_t)t; carry = t >> 32; }
        if (carry) b.mag.push_back((uint32_t)carry);
        chunk = 0;
        scale = 1;
    };
    for (; i < s.size(); i++) {
        if (s[i] == '_') continue;
        if (s[i] == ' ' || s[i] == '\t' || s[i] == '\n') break;
        if (s[i] < '0' || s[i] > '9') return false;
        chunk = chunk * 10 + (uint32_t)(s[i] - '0');
        scale *= 10;
        if (++digits % 9 == 0) {
            add();
            vm.budget((int64_t)b.mag.size() / 8);
            if (b.mag.size() > vm.limits.maxIntWords) vm.fail("ValueError", "integer string too long");
        }
    }
    add();
    for (; i < s.size(); i++) if (s[i] != ' ' && s[i] != '\t' && s[i] != '\n') return false;
    if (digits == 0) return false;
    b.neg = neg;
    out = make(vm, b);
    return true;
}

}  // namespace vx
