// Funkcje wbudowane VX (jak w Pythonie), metody napisów/list/słowników i moduły math, random, time.
#include <algorithm>
#include <cmath>
#include <set>
#include <cstring>
#include <random>

#include "ops.h"
#include "unicode.h"
#include "vx.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#ifndef M_E
#define M_E 2.71828182845904523536
#endif

namespace vx {

std::string formatSpec(VM& vm, Value v, const std::string& spec);
std::string asciiRepr(const std::string& s);
bool strMethod(VM& vm, Value recv, const std::string& m, int argc, Value* a, const KwArgs* kw, Value& out);

// Klasy błędów (except ValueError as e: e.message) i zdarzenia gry (on / send / off).
static const char* LANG_PRELUDE = R"VX(
class object: pass
class BaseException:
    message = None
    args = ()
    __cause__ = None
    __context__ = None
    __suppress_context__ = False
    __traceback__ = None
    def __init__(self, *args):
        self.message = "" if not args else str(args[0])
        self.args = args
    def __str__(self):
        a = self.args
        if len(a) > 1:
            return str(a)
        if self.message is not None:
            return self.message
        return str(a[0]) if a else ""
    def __repr__(self):
        a = self.args
        return type(self).__name__ + ("(" + repr(a[0]) + ")" if len(a) == 1 else repr(a))
    def with_traceback(self, tb):
        return self
    def add_note(self, note):
        if "__notes__" not in self.__dict__:
            self.__notes__ = []
        self.__notes__.append(note)

class Exception(BaseException): pass
Error = Exception

class _NotImplementedType:
    def __repr__(self):
        return "NotImplemented"
    def __str__(self):
        return "NotImplemented"
NotImplemented = _NotImplementedType()
class ellipsis:
    def __repr__(self): return "Ellipsis"
Ellipsis = ellipsis()
class GeneratorExit(BaseException): pass
class SystemExit(BaseException):
    def __init__(self, *args):
        BaseException.__init__(self, *args)
        self.code = None if not args else args[0] if len(args) == 1 else args
class KeyboardInterrupt(BaseException): pass

class ArithmeticError(Error): pass
class LookupError(Error): pass
class ValueError(Error): pass
class UnicodeError(ValueError): pass
class UnicodeDecodeError(UnicodeError): pass
class UnicodeEncodeError(UnicodeError): pass
class TypeError(Error): pass
class KeyError(LookupError):
    def __str__(self):
        return repr(self.args[0]) if len(self.args) == 1 else str(self.args) if self.args else ""
class IndexError(LookupError): pass
class RuntimeError(Error): pass
class RecursionError(RuntimeError): pass
class ZeroDivisionError(ArithmeticError): pass
class StopIteration(Error):
    def __init__(self, *args):
        Error.__init__(self, *args)
        self.value = args[0] if args else None
class AttributeError(Error): pass
class NotImplementedError(RuntimeError): pass
class AssertionError(Error): pass
class ImportError(Error): pass
class ModuleNotFoundError(ImportError): pass
class OSError(Error): pass
IOError = OSError
class FileNotFoundError(OSError): pass
class FileExistsError(OSError): pass
class PermissionError(OSError): pass
class IsADirectoryError(OSError): pass
class NotADirectoryError(OSError): pass
class ConnectionError(OSError): pass
class TimeoutError(OSError): pass
class EOFError(Error): pass
class OverflowError(ArithmeticError): pass
class NameError(Error): pass
class UnboundLocalError(NameError): pass
class SyntaxError(Error): pass
class MemoryError(Error): pass
class Warning(Error): pass
class UserWarning(Warning): pass
class DeprecationWarning(Warning): pass
class RuntimeWarning(Warning): pass

def __seq_iter(obj):
    i = 0
    while True:
        try:
            v = obj[i]
        except IndexError:
            return
        yield v
        i += 1

def __call_iter(fn, sentinel):
    while True:
        v = fn()
        if v == sentinel:
            return
        yield v

def __dict_fromkeys(keys, value=None):
    d = {}
    for k in keys:
        d[k] = value
    return d

def __str_maketrans(x, y=None, z=None):
    if y is None:
        return {(ord(k) if isinstance(k, str) else k): v for k, v in x.items()}
    if len(x) != len(y):
        raise ValueError("the first two maketrans arguments must have equal length")
    d = {ord(a): ord(b) for a, b in zip(x, y)}
    for c in z or "":
        d[ord(c)] = None
    return d

def __bytes_fromhex(s):
    s = "".join(s.split())
    if len(s) % 2:
        raise ValueError("non-hexadecimal number found in fromhex() arg")
    return bytes([int(s[i:i + 2], 16) for i in range(0, len(s), 2)])

def __float_fromhex(s):
    raise NotImplementedError("float.fromhex is not supported")

def __int_from_bytes(data, byteorder="big", *, signed=False):
    n = 0
    items = list(data)
    if byteorder == "little":
        items.reverse()
    for b in items:
        n = n * 256 + b
    if signed and items and items[0] >= 128:
        n -= 256 ** len(items)
    return n

class slice:
    def __init__(self, *a):
        if not 1 <= len(a) <= 3:
            raise TypeError("slice expected 1 to 3 arguments")
        self.start, self.stop, self.step = (None, a[0], None) if len(a) == 1 else (a + (None,))[:3]
    def indices(self, n):
        step = 1 if self.step is None else self.step
        if step == 0:
            raise ValueError("slice step cannot be zero")
        lo, hi = (0, n) if step > 0 else (-1, n - 1)
        def fit(v, default):
            if v is None:
                return default
            if v < 0:
                v += n
            return max(lo, min(hi, v))
        return (fit(self.start, lo if step > 0 else hi), fit(self.stop, hi if step > 0 else lo), step)
    def __eq__(self, o):
        return isinstance(o, slice) and (self.start, self.stop, self.step) == (o.start, o.stop, o.step)
    def __repr__(self):
        return f"slice({self.start!r}, {self.stop!r}, {self.step!r})"

def vars(obj):
    return dict(obj.__dict__)

__events = {}

def on(name, fn=None):
    if fn is None:
        def deco(f):
            on(name, f)
            return f
        return deco
    __events.setdefault(name, []).append(fn)
    return fn

def off(name, fn=None):
    if fn is None:
        __events.pop(name, None)
    elif name in __events and fn in __events[name]:
        __events[name].remove(fn)

def send(name, *args, **kw):
    n = 0
    for f in list(__events.get(name, [])):
        f(*args, **kw)
        n += 1
    return n
)VX";

namespace {

ObjStr* asStr(VM& vm, Value v, const char* what) {
    if (!v.isObj() || v.o->type != OT::Str) vm.error(std::string(what) + ": expected a str, got " + vm.typeName(v));
    return (ObjStr*)v.o;
}
ObjList* asList(VM& vm, Value v, const char* what) {
    if (!v.isObj() || v.o->type != OT::List) vm.error(std::string(what) + ": expected a list, got " + vm.typeName(v));
    return (ObjList*)v.o;
}
void needArgs(VM& vm, const char* name, int argc, int lo, int hi) {
    if (argc < lo || argc > hi) {
        vm.error(std::string(name) + "() takes " + (lo == hi ? std::to_string(lo) : std::to_string(lo) + "–" + std::to_string(hi)) +
                 " arguments, got " + std::to_string(argc));
    }
}
Value kwarg(const KwArgs* kw, const char* name) {
    if (kw) for (auto& [k, v] : *kw) if (k->s == name) return v;
    return Value::nil();
}

ValVec toVec(VM& vm, Value v) {
    if (v.isObj() && v.o->type == OT::List) return ((ObjList*)v.o)->v;
    ValVec out;
    Value it = vm.iterate(v);
    vm.roots.push_back(it);
    Value x;
    while (vm.iterNext((ObjIter*)it.o, x)) {
        out.push_back(x);
        if (out.size() > vm.limits.maxCollection) vm.error("Too many items");
        if ((out.size() & 63) == 0) vm.budget(16);      // praca funkcji wbudowanej też liczy się do limitu
    }
    vm.roots.pop_back();
    return out;
}

Value newList(VM& vm, ValVec v, bool tuple = false) {
    ObjList* l = vm.list();
    l->v = std::move(v);
    l->tuple = tuple;
    return Value::obj(l);
}


void sortValues(VM& vm, ValVec& v, Value key, bool reverse) {
    vm.budget((int64_t)v.size() * 2 + 1);
    if (!key.isNil()) {
        std::vector<std::pair<Value, Value>> kv;
        ObjList* keep = vm.list();
        vm.roots.push_back(Value::obj(keep));
        for (auto& x : v) { Value k = vm.callValue(key, 1, &x); keep->v.push_back(k); kv.push_back({k, x}); }
        std::stable_sort(kv.begin(), kv.end(), [&](auto& a, auto& b) { return reverse ? vm.compare(b.first, a.first) < 0 : vm.compare(a.first, b.first) < 0; });
        vm.roots.pop_back();
        for (size_t i = 0; i < v.size(); i++) v[i] = kv[i].second;
        return;
    }
    std::stable_sort(v.begin(), v.end(), [&](const Value& a, const Value& b) { return reverse ? vm.compare(b, a) < 0 : vm.compare(a, b) < 0; });
}

std::string strip(const std::string& s, const std::string& chars, bool l, bool r) {
    size_t a = 0, b = s.size();
    auto in = [&](char c) { return chars.empty() ? std::isspace((unsigned char)c) != 0 : chars.find(c) != std::string::npos; };
    if (l) while (a < b && in(s[a])) a++;
    if (r) while (b > a && in(s[b - 1])) b--;
    return s.substr(a, b - a);
}

void setAdd(VM& vm, ObjDict* d, Value x) {
    if (x.isObj() && x.o->type == OT::List && !((ObjList*)x.o)->tuple) vm.fail("TypeError", "A list cannot be a set element (use a tuple)");
    if (d->keys.size() >= vm.limits.maxCollection) vm.error("Set is too large");
    d->set(x, Value::nil());
}

}  // namespace

// generator methods; kept out of invokeBuiltinMethod so its hot list/str paths stay compact
// method-name test: length first, then bytes; always inlined (std::string == const char* stopped inlining
// once invokeBuiltinMethod grew, costing ~2% on list-heavy code)
template <size_t N>
[[gnu::always_inline]] inline bool meq(const std::string& m, const char (&lit)[N]) {
    return m.size() == N - 1 && std::memcmp(m.data(), lit, N - 1) == 0;
}

[[gnu::noinline]] bool VM::genMethod(ObjGen* g, const std::string& m, int argc, Value* a, Value& result) {
        Value x;
        if (m == "send" || m == "__next__") {
            if (m == "send" && argc != 1) fail("TypeError", "send() takes exactly one argument");
            if (!resumeGen(g, x, m == "send" ? a[0] : Value::nil())) stopIteration(x);
            result = x;
            return true;
        }
        if (m == "throw") {
            if (argc < 1) fail("TypeError", "throw expected at least 1 argument");
            Value exc = a[0];
            if (exc.isObj() && exc.o->type == OT::Class) {
                exc = argc > 1 ? callValue(exc, 1, &a[1]) : callValue(exc, 0, nullptr);
            }
            roots.push_back(exc);
            bool has;
            x = Value::nil();
            try { has = resumeGen(g, x, Value::nil(), &exc); } catch (...) { roots.pop_back(); throw; }
            roots.pop_back();
            if (!has) stopIteration(x);
            result = x;
            return true;
        }
        if (m == "close") {
            if (g->done) { result = Value::nil(); return true; }
            if (g->ip == 0) { g->done = true; g->saved.clear(); { result = Value::nil(); return true; } }
            Value exc = makeError("GeneratorExit", "");
            roots.push_back(exc);
            bool has;
            size_t fr = frames.size(), st = sp, hd = handlers.size();
            try {
                has = resumeGen(g, x, Value::nil(), &exc);
            } catch (VxError& e) {
                roots.pop_back();
                if (!e.fatal && (e.kind == "GeneratorExit" || e.kind == "StopIteration")) {
                    closeUpvals(st);                     // swallowed: VM state back to before the call
                    frames.resize(fr); sp = st; handlers.resize(hd);
                    { result = Value::nil(); return true; }
                }
                throw;
            }
            roots.pop_back();
            if (has) fail("RuntimeError", "generator ignored GeneratorExit");
            { result = Value::nil(); return true; }
        }
    return false;
}

Value VM::invokeBuiltinMethod(Value recv, ObjStr* name, int argc, Value* a, const KwArgs* kw, bool& found) {
    found = true;
    const std::string& m = name->s;
    if (recv.isObj() && recv.o->type == OT::Str) {
        const std::string& s = ((ObjStr*)recv.o)->s;
        if (Value r; strMethod(*this, recv, m, argc, a, kw, r)) return r;
        if (meq(m, "upper") || meq(m, "lower") || meq(m, "swapcase") || meq(m, "casefold")) {
            std::string t;
            t.reserve(s.size());
            for (uint32_t c : uni::decode(s)) {
                if (meq(m, "upper")) { if (c == 0xDF) { t += "SS"; continue; } c = uni::toUpper(c); }
                else if (meq(m, "swapcase")) { if (c == 0xDF) { t += "SS"; continue; } c = uni::isUpper(c) ? uni::toLower(c) : uni::toUpper(c); }
                else { if (meq(m, "casefold") && c == 0xDF) { t += "ss"; continue; } c = uni::toLower(c); }
                uni::encode(t, c);
            }
            return strv(t);
        }
        if (meq(m, "strip") || meq(m, "lstrip") || meq(m, "rstrip")) {
            std::string chars = argc > 0 && !a[0].isNil() ? asStr(*this, a[0], m.c_str())->s : "";
            return strv(strip(s, chars, m != "rstrip", m != "lstrip"));
        }
        if (meq(m, "join")) {
            needArgs(*this, "join", argc, 1, 1);
            std::string out;
            auto items = toVec(*this, a[0]);
            for (size_t i = 0; i < items.size(); i++) { if (i) out += s; out += toStr(items[i]); if (out.size() > limits.maxString) error("String would be too long"); }
            return strv(out);
        }
        if (meq(m, "replace")) {
            needArgs(*this, "replace", argc, 2, 3);
            const std::string& from = asStr(*this, a[0], "replace")->s; const std::string& to = asStr(*this, a[1], "replace")->s;
            if (from.empty()) return recv;
            std::string out; size_t st = 0, k; int64_t limit = argc > 2 ? intArg(a[2], "replace") : -1;
            while ((k = s.find(from, st)) != std::string::npos && limit != 0) { out += s.substr(st, k - st) + to; st = k + from.size(); limit--; if (out.size() > limits.maxString) error("String would be too long"); }
            return strv(out + s.substr(st));
        }
        if (meq(m, "isdigit") || meq(m, "isnumeric") || meq(m, "isdecimal") || meq(m, "isalpha") || meq(m, "isspace") || meq(m, "isalnum")) {
            auto cps = uni::decode(s);
            bool ok = !cps.empty();
            for (uint32_t c : cps) {
                bool r = meq(m, "isalpha") ? uni::isAlpha(c) : meq(m, "isspace") ? uni::isSpace(c) : meq(m, "isalnum") ? (uni::isAlpha(c) || uni::isDigit(c)) : uni::isDigit(c);
                if (!r) { ok = false; break; }
            }
            return Value::boolean(ok);
        }
        if (meq(m, "isupper") || meq(m, "islower")) {
            bool cased = false, ok = true;
            for (uint32_t c : uni::decode(s)) {
                bool up = uni::isUpper(c), lo = uni::isLower(c);
                if (up || lo) cased = true;
                if (meq(m, "isupper") ? lo : up) { ok = false; break; }
            }
            return Value::boolean(ok && cased);
        }
        if (meq(m, "capitalize") || meq(m, "title")) {
            std::string t;
            bool start = true;
            for (uint32_t c : uni::decode(s)) {
                bool letter = uni::isAlpha(c);
                if (meq(m, "capitalize")) { c = start ? uni::toUpper(c) : uni::toLower(c); start = false; }
                else { c = letter ? (start ? uni::toUpper(c) : uni::toLower(c)) : c; start = !letter; }
                uni::encode(t, c);
            }
            return strv(t);
        }
        if (meq(m, "zfill") || meq(m, "ljust") || meq(m, "rjust") || meq(m, "center")) {
            int64_t w = intArg(a[0], m.c_str());
            char fill = meq(m, "zfill") ? '0' : (argc > 1 ? asStr(*this, a[1], m.c_str())->s[0] : ' ');
            int64_t n = length(recv);
            if (w <= n) return recv;
            if (w > (int64_t)limits.maxString) error("String too long");
            std::string pad((size_t)(w - n), fill);
            if (meq(m, "ljust")) return strv(s + pad);
            return strv(pad + s);
        }
        if (meq(m, "encode")) {
            // str.encode(encoding="utf-8", errors="strict") → bytes
            std::string enc = argc > 0 ? asStr(*this, a[0], "encode")->s : "utf-8";
            if (Value e = kwarg(kw, "encoding"); !e.isNil()) enc = asStr(*this, e, "encode")->s;
            for (auto& ch : enc) ch = (char)std::tolower((unsigned char)ch);
            if (enc == "utf-8" || enc == "utf8") return bytes(s);
            if (enc == "ascii" || enc == "latin-1" || enc == "latin1" || enc == "iso-8859-1") {
                unsigned limit = enc == "ascii" ? 0x80 : 0x100;
                std::string out;
                for (uint32_t c : uni::decode(s)) {
                    if (c >= limit) fail("ValueError", "'" + enc + "' codec can't encode character U+" + [&] { char b[12]; snprintf(b, sizeof b, "%04X", c); return std::string(b); }());
                    out += (char)c;
                }
                return bytes(out);
            }
            fail("ValueError", "unknown encoding: " + enc);
        }
    }
    if (recv.isObj() && recv.o->type == OT::List) {
        auto* l = (ObjList*)recv.o;
        auto& v = l->v;
        bool mut = !l->tuple;
        if (meq(m, "count")) { needArgs(*this, "count", argc, 1, 1); int64_t n = 0; for (size_t i = 0; i < v.size(); i++) if (equal(v[i], a[0])) n++; return Value::num((double)n); }
        if (meq(m, "index")) {
            needArgs(*this, "index", argc, 1, 3);
            int64_t n = (int64_t)v.size(), st = argc > 1 ? intArg(a[1], "index") : 0, en = argc > 2 ? intArg(a[2], "index") : n;
            if (st < 0) st = std::max<int64_t>(0, st + n);
            if (en < 0) en += n;
            for (int64_t i = st; i < (int64_t)v.size() && i < en; i++) if (equal(v[i], a[0])) return Value::num((double)i);
            fail("ValueError", toStr(a[0], true) + " is not in list");
        }
        if (mut) {
            if (meq(m, "append")) { needArgs(*this, "append", argc, 1, 1); if (v.size() >= limits.maxCollection) error("List is too large"); v.push_back(a[0]); return Value::nil(); }
            if (meq(m, "extend")) { auto items = toVec(*this, a[0]); if (v.size() + items.size() > limits.maxCollection) error("List is too large"); v.insert(v.end(), items.begin(), items.end()); return Value::nil(); }
            if (meq(m, "insert")) {
                needArgs(*this, "insert", argc, 2, 2);
                int64_t i = intArg(a[0], "insert"), n = (int64_t)v.size();
                if (i < 0) i += n;
                i = std::max<int64_t>(0, std::min<int64_t>(n, i));
                v.insert(v.begin() + i, a[1]);
                return Value::nil();
            }
            if (meq(m, "pop")) {
                if (v.empty()) fail("IndexError", "pop from empty list");
                int64_t i = argc > 0 ? intArg(a[0], "pop") : (int64_t)v.size() - 1, n = (int64_t)v.size();
                if (i < 0) i += n;
                if (i < 0 || i >= n) fail("IndexError", "pop index out of range");
                Value r = v[i];
                v.erase(v.begin() + i);
                return r;
            }
            if (meq(m, "remove")) {
                for (size_t i = 0; i < v.size(); i++) if (equal(v[i], a[0])) { if (i < v.size()) v.erase(v.begin() + i); return Value::nil(); }
                fail("ValueError", "list.remove(x): x not in list");
            }
            if (meq(m, "clear")) { v.clear(); return Value::nil(); }
            if (meq(m, "reverse")) { std::reverse(v.begin(), v.end()); return Value::nil(); }
            if (meq(m, "sort")) {
                ValVec tmp = v;
                sortValues(*this, tmp, kwarg(kw, "key"), truthy(kwarg(kw, "reverse")));
                l->v = tmp;
                return Value::nil();
            }
        }
        if (meq(m, "copy")) return newList(*this, v, l->tuple);
    }
    if (recv.isNum() || recv.isBool() || (recv.isObj() && recv.o->type == OT::BigInt)) {
        const bool isInt = isIntLike(recv);
        if (isInt && meq(m, "bit_length")) return Value::num((double)bitLength(*this, recv));
        if (isInt && meq(m, "bit_count")) { int64_t n; bitLength(*this, recv, &n); return Value::num((double)n); }
        if (meq(m, "is_integer")) return Value::boolean(isInt || (std::isfinite(recv.n) && recv.n == std::floor(recv.n)));
        if (meq(m, "conjugate")) return recv;
        if (meq(m, "as_integer_ratio")) {
            Value num = recv, den = Value::num(1);
            if (!isInt) {
                if (!std::isfinite(recv.n)) fail("ValueError", "cannot convert NaN or infinity to integer ratio");
                int e; double f = std::frexp(recv.n, &e);
                f = std::ldexp(f, 53); e -= 53;                 // recv == f * 2^e, f integral
                while (f != 0 && std::fmod(f, 2) == 0) { f /= 2; e++; }
                num = Value::num(f);
                if (f == 0) e = 0;
                Value p = binary(B_POW, Value::num(2), Value::num(std::abs(e)));
                if (e > 0) num = binary(B_MUL, num, p); else den = p;
            } else if (recv.isBool()) num = Value::num(recv.b);
            return newList(*this, {num, den}, true);
        }
        if (isInt && meq(m, "to_bytes")) {
            Value l = argc > 0 ? a[0] : kwarg(kw, "length"), bo = argc > 1 ? a[1] : kwarg(kw, "byteorder");
            int64_t n = l.isNil() ? 1 : intArg(l, "to_bytes");
            if (n < 0 || n > 65536) fail("ValueError", "to_bytes(): bad length");
            bool sgn = truthy(kwarg(kw, "signed"));
            Value x = recv.isBool() ? Value::num(recv.b) : recv;
            bool neg = compare(x, Value::num(0)) < 0;
            if (neg && !sgn) fail("OverflowError", "can't convert negative int to unsigned");
            Value lim = binary(B_POW, Value::num(2), Value::num((double)(n * 8 - (sgn ? 1 : 0))));
            if (n == 0 ? compare(x, Value::num(0)) != 0 : neg ? compare(binary(B_ADD, x, lim), Value::num(0)) < 0 : compare(x, lim) >= 0) fail("OverflowError", "int too big to convert");
            if (neg) x = binary(B_ADD, x, binary(B_POW, Value::num(2), Value::num((double)(n * 8))));
            bool sign = false;
            std::string h = intDigits(*this, x, 16, sign), out;
            if (n == 0) return bytes("");
            while (h.size() < (size_t)n * 2) h.insert(h.begin(), '0');
            for (size_t i = 0; i < h.size(); i += 2) out += (char)std::stoi(h.substr(i, 2), nullptr, 16);
            if (!bo.isNil() && toStr(bo) == "little") std::reverse(out.begin(), out.end());
            return bytes(out);
        }
    }
    if (recv.isObj() && (recv.o->type == OT::Lazy || recv.o->type == OT::Iter) && (meq(m, "__next__") || meq(m, "__iter__"))) {
        if (meq(m, "__iter__")) return recv;
        Value x = Value::nil();
        ObjIter tmp(recv);
        if (!iterNext(recv.o->type == OT::Iter ? (ObjIter*)recv.o : &tmp, x)) stopIteration(Value::nil());
        return x;
    }
    if (recv.isObj() && recv.o->type == OT::Gen) {
        if (Value r; genMethod((ObjGen*)recv.o, m, argc, a, r)) return r;
    }
    if (recv.isObj() && recv.o->type == OT::Bytes) {
        const std::string& d = ((ObjBytes*)recv.o)->data;
        if (meq(m, "decode")) {
            std::string enc = argc > 0 ? asStr(*this, a[0], "decode")->s : "utf-8";
            std::string errors = argc > 1 ? asStr(*this, a[1], "decode")->s : "strict";
            if (Value e = kwarg(kw, "encoding"); !e.isNil()) enc = asStr(*this, e, "decode")->s;
            if (Value e = kwarg(kw, "errors"); !e.isNil()) errors = asStr(*this, e, "decode")->s;
            for (auto& ch : enc) ch = (char)std::tolower((unsigned char)ch);
            std::string out;
            if (enc == "latin-1" || enc == "latin1" || enc == "iso-8859-1") { for (unsigned char c : d) uni::encode(out, c); return strv(out); }
            if (enc == "ascii") {
                for (unsigned char c : d) { if (c >= 0x80) { if (errors == "strict") fail("ValueError", "'ascii' codec can't decode byte"); if (errors == "replace") uni::encode(out, 0xFFFD); continue; } out += (char)c; }
                return strv(out);
            }
            if (enc != "utf-8" && enc != "utf8") fail("ValueError", "unknown encoding: " + enc);
            // validate UTF-8 (overlong forms, surrogates and out-of-range code points are invalid)
            for (size_t i = 0; i < d.size();) {
                unsigned char c = d[i];
                size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
                bool ok = len > 0 && i + len <= d.size();
                uint32_t cp = 0;
                if (ok && len > 1) {
                    cp = c & (0x7F >> len);
                    for (size_t k = 1; k < len; k++) { unsigned char cc = d[i + k]; if ((cc & 0xC0) != 0x80) { ok = false; break; } cp = (cp << 6) | (cc & 0x3F); }
                    if (ok && ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && cp < 0x10000) || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))) ok = false;
                }
                if (!ok) {
                    if (errors == "strict") fail("ValueError", "'utf-8' codec can't decode byte at position " + std::to_string(i));
                    if (errors == "replace") uni::encode(out, 0xFFFD);
                    i++;
                    continue;
                }
                out.append(d, i, len);
                i += len;
            }
            return strv(out);
        }
        if (meq(m, "hex")) { std::string r; char b[4]; for (unsigned char c : d) { snprintf(b, sizeof b, "%02x", c); r += b; } return strv(r); }
        auto other = [&](int i) -> const std::string& {
            if (i >= argc || !a[i].isObj() || a[i].o->type != OT::Bytes) fail("TypeError", "bytes." + m + "(): expected bytes");
            return ((ObjBytes*)a[i].o)->data;
        };
        if (meq(m, "startswith")) { auto& o = other(0); return Value::boolean(d.compare(0, o.size(), o) == 0 && d.size() >= o.size()); }
        if (meq(m, "endswith")) { auto& o = other(0); return Value::boolean(d.size() >= o.size() && d.compare(d.size() - o.size(), o.size(), o) == 0); }
        if (meq(m, "find")) { size_t p = d.find(other(0)); return Value::num(p == std::string::npos ? -1.0 : (double)p); }
        if (meq(m, "count")) { auto& o = other(0); if (o.empty()) return Value::num((double)d.size() + 1); int64_t n = 0; size_t st = 0, k; while ((k = d.find(o, st)) != std::string::npos) { n++; st = k + o.size(); } return Value::num((double)n); }
        if (meq(m, "split")) {
            auto& sep = other(0);
            if (sep.empty()) fail("ValueError", "empty separator");
            ObjList* l = list(); roots.push_back(Value::obj(l));
            size_t st = 0, k;
            while ((k = d.find(sep, st)) != std::string::npos) { l->v.push_back(bytes(d.substr(st, k - st))); st = k + sep.size(); }
            l->v.push_back(bytes(d.substr(st)));
            roots.pop_back();
            return Value::obj(l);
        }
        if (meq(m, "join")) {
            std::string out;
            for (auto& x : toVec(*this, a[0])) {
                if (!x.isObj() || x.o->type != OT::Bytes) fail("TypeError", "bytes.join(): expected bytes items");
                out += ((ObjBytes*)x.o)->data;
                out += d;
                if (out.size() > limits.maxString) error("bytes object too large");
            }
            if (!out.empty()) out.resize(out.size() - d.size());
            return bytes(out);
        }
        found = false;
        return Value::nil();
    }
    if (recv.isObj() && recv.o->type == OT::Vec) {
        auto* w = (ObjVec*)recv.o;
        auto other = [&](int i) -> ObjVec* {
            if (i >= argc || !a[i].isObj() || a[i].o->type != OT::Vec) fail("TypeError", "Vec3." + m + "(): expected Vec3");
            return (ObjVec*)a[i].o;
        };
        auto len = [](double x, double y, double z) { return std::sqrt(x * x + y * y + z * z); };
        if (meq(m, "length")) return Value::num(len(w->x, w->y, w->z));
        if (meq(m, "length_sq")) return Value::num(w->x * w->x + w->y * w->y + w->z * w->z);
        if (meq(m, "normalized")) { double l = len(w->x, w->y, w->z); return l > 0 ? vec(w->x / l, w->y / l, w->z / l) : vec(0, 0, 0); }
        if (meq(m, "dot")) { auto* o = other(0); return Value::num(w->x * o->x + w->y * o->y + w->z * o->z); }
        if (meq(m, "cross")) { auto* o = other(0); return vec(w->y * o->z - w->z * o->y, w->z * o->x - w->x * o->z, w->x * o->y - w->y * o->x); }
        if (meq(m, "distance")) { auto* o = other(0); return Value::num(len(w->x - o->x, w->y - o->y, w->z - o->z)); }
        if (meq(m, "lerp")) { auto* o = other(0); double t = numArg(argc > 1 ? a[1] : Value::nil(), "lerp"); return vec(w->x + (o->x - w->x) * t, w->y + (o->y - w->y) * t, w->z + (o->z - w->z) * t); }
        if (meq(m, "copy")) return vec(w->x, w->y, w->z);
        if (meq(m, "tuple")) { ObjList* l = list(); l->tuple = true; l->v = {Value::num(w->x), Value::num(w->y), Value::num(w->z)}; return Value::obj(l); }
        found = false;
        return Value::nil();
    }
    if (recv.isObj() && recv.o->type == OT::Dict && ((ObjDict*)recv.o)->isSet) {
        auto* d = (ObjDict*)recv.o;
        if (d->frozen && (meq(m, "add") || meq(m, "remove") || meq(m, "discard") || meq(m, "pop") || meq(m, "clear") || (m.size() >= 6 && m.compare(m.size() - 6, 6, "update") == 0)))
            fail("AttributeError", "'frozenset' object has no attribute '" + m + "'");
        if (meq(m, "copy") && d->frozen) return recv;
        auto other = [&](int i) {
            if (i >= argc) fail("TypeError", m + "(): missing argument");
            ObjDict* o = dict(); o->isSet = true;
            roots.push_back(Value::obj(o));
            for (auto& x : toVec(*this, a[i])) o->set(x, Value::nil());
            roots.pop_back();
            return o;
        };
        auto result = [&](auto keep) {
            ObjDict* r = dict(); r->isSet = true; r->frozen = d->frozen;
            const ValVec ks = d->keys;            // __eq__ of an item may change the set
            for (auto& k : ks) if (keep(k)) r->set(k, Value::nil());
            return r;
        };
        if (meq(m, "add")) { setAdd(*this, d, a[0]); return Value::nil(); }
        if (meq(m, "remove")) { if (!d->erase(a[0])) failKey(a[0], "Item not found: " + toStr(a[0], true) + " in set"); return Value::nil(); }
        if (meq(m, "discard")) { d->erase(a[0]); return Value::nil(); }
        if (meq(m, "has")) return Value::boolean(d->find(a[0]) != nullptr);
        if (meq(m, "pop")) { if (d->keys.empty()) fail("KeyError", "pop from an empty set"); Value k = d->keys.back(); d->erase(k); return k; }
        if (meq(m, "clear")) { d->clear(); return Value::nil(); }
        if (meq(m, "copy")) { ObjDict* c = dict(); c->isSet = true; c->keys = d->keys; c->vals = d->vals; c->index = d->index; return Value::obj(c); }
        if (meq(m, "update")) { for (int i = 0; i < argc; i++) for (auto& x : toVec(*this, a[i])) setAdd(*this, d, x); return Value::nil(); }
        if (meq(m, "union")) { ObjDict* o = other(0); roots.push_back(Value::obj(o)); ObjDict* r = result([](Value) { return true; }); for (auto& k : o->keys) r->set(k, Value::nil()); roots.pop_back(); return Value::obj(r); }
        if (meq(m, "intersection")) { ObjDict* o = other(0); roots.push_back(Value::obj(o)); ObjDict* r = result([&](Value k) { return o->find(k) != nullptr; }); roots.pop_back(); return Value::obj(r); }
        if (meq(m, "difference")) { ObjDict* o = other(0); roots.push_back(Value::obj(o)); ObjDict* r = result([&](Value k) { return o->find(k) == nullptr; }); roots.pop_back(); return Value::obj(r); }
        if (meq(m, "symmetric_difference")) { ObjDict* o = other(0); bool fz = d->frozen; Value r = binary(B_XOR, recv, Value::obj(o)); ((ObjDict*)r.o)->frozen = fz; return r; }
        if (meq(m, "intersection_update") || meq(m, "difference_update") || meq(m, "symmetric_difference_update")) {
            Value r = recv;
            for (int i = 0; i < argc; i++) r = binary(m[0] == 'i' ? B_AND : m[0] == 'd' ? B_SUB : B_XOR, r, Value::obj(other(i)));
            if (argc) { auto* x = (ObjDict*)r.o; d->clear(); for (size_t i = 0; i < x->keys.size(); i++) d->set(x->keys[i], Value::nil()); }
            return Value::nil();
        }
        if (meq(m, "issubset")) { ObjDict* o = other(0); const ValVec ks = d->keys; for (auto& k : ks) if (!o->find(k)) return Value::boolean(false); return Value::boolean(true); }
        if (meq(m, "issuperset")) { ObjDict* o = other(0); for (auto& k : o->keys) if (!d->find(k)) return Value::boolean(false); return Value::boolean(true); }
        if (meq(m, "isdisjoint")) { ObjDict* o = other(0); for (auto& k : o->keys) if (d->find(k)) return Value::boolean(false); return Value::boolean(true); }
        found = false;
        return Value::nil();
    }
    if (recv.isObj() && recv.o->type == OT::Dict) {
        auto* d = (ObjDict*)recv.o;
        if (d->frozen && (meq(m, "pop") || meq(m, "popitem") || meq(m, "setdefault") || meq(m, "update") || meq(m, "clear"))) fail("TypeError", "this mapping is read-only (obj.__dict__ is a snapshot: use setattr)");
        if (meq(m, "popitem")) {
            if (d->keys.empty()) fail("KeyError", "popitem(): dictionary is empty");
            Value k = d->keys.back(), v = d->vals.back();
            d->erase(k);
            return newList(*this, {k, v}, true);
        }
        if (meq(m, "get")) { Value* v = d->find(a[0]); return v ? *v : (argc > 1 ? a[1] : Value::nil()); }
        if (meq(m, "keys")) return newList(*this, d->keys);
        if (meq(m, "values")) return newList(*this, d->vals);
        if (meq(m, "items")) {
            ValVec out;
            ObjList* keep = list();
            roots.push_back(Value::obj(keep));
            for (size_t i = 0; i < d->keys.size(); i++) { Value t = newList(*this, {d->keys[i], d->vals[i]}, true); keep->v.push_back(t); out.push_back(t); }
            roots.pop_back();
            return newList(*this, std::move(out));
        }
        if (meq(m, "pop")) {
            Value* v = d->find(a[0]);
            if (!v) { if (argc > 1) return a[1]; failKey(a[0], "Key not found: " + toStr(a[0], true)); }
            Value r = *v; d->erase(a[0]); return r;
        }
        if (meq(m, "setdefault")) { Value* v = d->find(a[0]); if (v) return *v; Value def = argc > 1 ? a[1] : Value::nil(); d->set(a[0], def); return def; }
        if (meq(m, "update")) {
            if (argc > 0) { if (!a[0].isObj() || a[0].o->type != OT::Dict) { a[0] = callValue(Value::obj(typeObjs["dict"]), 1, a); } auto* o = (ObjDict*)a[0].o; for (size_t i = 0; i < o->keys.size(); i++) d->set(o->keys[i], o->vals[i]); }
            if (kw) for (auto& [k, v] : *kw) d->set(Value::obj(k), v);
            return Value::nil();
        }
        if (meq(m, "clear")) { d->clear(); return Value::nil(); }
        if (meq(m, "copy")) { ObjDict* c = dict(); c->keys = d->keys; c->vals = d->vals; c->index = d->index; return Value::obj(c); }
    }
    found = false;
    return Value::nil();
}

/** Methods of the built-in types, for hasattr() and dir(). */
static const std::vector<std::string>& builtinNames(const std::string& type) {
    static const std::unordered_map<std::string, std::vector<std::string>> names = {
        {"str", {"capitalize", "casefold", "center", "count", "encode", "endswith", "expandtabs", "find", "format", "format_map", "index", "isalnum", "isalpha", "isascii", "isdecimal", "isdigit",
                 "isidentifier", "islower", "isnumeric", "isprintable", "isspace", "istitle", "isupper", "join", "ljust", "lower", "lstrip", "maketrans", "partition", "removeprefix", "removesuffix", "replace", "rfind", "rindex",
                 "rjust", "rpartition", "rsplit", "rstrip", "split", "splitlines", "startswith", "strip", "swapcase", "title", "translate", "upper", "zfill", "__len__", "__iter__", "__getitem__", "__contains__"}},
        {"list", {"append", "clear", "copy", "count", "extend", "index", "insert", "pop", "remove", "reverse", "sort", "__len__", "__iter__", "__getitem__", "__setitem__", "__contains__", "__reversed__"}},
        {"tuple", {"count", "index", "__len__", "__iter__", "__getitem__", "__contains__"}},
        {"dict", {"clear", "copy", "fromkeys", "get", "items", "keys", "pop", "popitem", "setdefault", "update", "values", "__len__", "__iter__", "__getitem__", "__setitem__", "__contains__"}},
        {"mappingproxy", {"copy", "get", "items", "keys", "values", "__len__", "__iter__", "__getitem__", "__contains__"}},
        {"set", {"add", "clear", "copy", "difference", "difference_update", "discard", "intersection", "intersection_update", "isdisjoint", "issubset", "issuperset", "pop", "remove", "symmetric_difference",
                 "symmetric_difference_update", "union", "update", "__len__", "__iter__", "__contains__"}},
        {"frozenset", {"copy", "difference", "intersection", "isdisjoint", "issubset", "issuperset", "symmetric_difference", "union", "__len__", "__iter__", "__contains__"}},
        {"bytes", {"count", "decode", "endswith", "find", "hex", "join", "split", "startswith", "__len__", "__iter__", "__getitem__", "__contains__"}},
        {"generator", {"close", "send", "throw", "__iter__", "__next__"}},
        {"range", {"__len__", "__iter__", "__getitem__", "__contains__", "__reversed__"}},
        {"int", {"as_integer_ratio", "bit_count", "bit_length", "is_integer", "to_bytes"}}, {"bool", {"as_integer_ratio", "bit_count", "bit_length", "is_integer", "to_bytes"}}, {"float", {"as_integer_ratio", "is_integer"}},
        {"map", {"__iter__", "__next__"}}, {"filter", {"__iter__", "__next__"}}, {"zip", {"__iter__", "__next__"}}, {"enumerate", {"__iter__", "__next__"}}, {"object", {"__iter__", "__next__"}},
    };
    static const std::vector<std::string> none;
    auto it = names.find(type);
    return it == names.end() ? none : it->second;
}
bool builtinHas(const std::string& type, const std::string& n) {
    static const std::set<std::string> common = {"__class__", "__str__", "__repr__", "__eq__", "__ne__", "__doc__"};
    if (common.count(n)) return true;
    if (n == "__hash__") return type != "list" && type != "dict" && type != "set";
    auto& v = builtinNames(type);
    return std::find(v.begin(), v.end(), n) != v.end();
}

/** Methods every object has: object.__setattr__(x, name, value), object.__new__(cls), super().__repr__() … */
void VM::installObject() {
    auto m = [&](const char* n, NativeFn f) { objectClass->define(str(n), Value::obj(alloc<ObjNative>(n, std::move(f)))); };
    m("__setattr__", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "__setattr__", argc, 3, 3); vm.setAttrRaw(a[0], asStr(vm, a[1], "__setattr__"), a[2]); return Value::nil(); });
    m("__getattribute__", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "__getattribute__", argc, 2, 2); return vm.getAttr(a[0], asStr(vm, a[1], "__getattribute__")); });
    m("__delattr__", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "__delattr__", argc, 2, 2);
        if (!a[0].isObj() || a[0].o->type != OT::Inst || !((ObjInst*)a[0].o)->fields.erase(asStr(vm, a[1], "__delattr__"))) vm.fail("AttributeError", "no attribute '" + vm.toStr(a[1]) + "'");
        return Value::nil();
    });
    m("__eq__", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "__eq__", argc, 2, 2); return a[0].isObj() && a[1].isObj() && a[0].o == a[1].o ? Value::boolean(true) : vm.notImplemented; });
    m("__ne__", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "__ne__", argc, 2, 2); return Value::boolean(!vm.equal(a[0], a[1])); });
    m("__hash__", [](VM&, int, Value* a, const KwArgs*) { return Value::num((double)((uintptr_t)a[0].o >> 4)); });
    auto repr = [](VM& vm, int, Value* a, const KwArgs*) {
        if (!a[0].isObj() || a[0].o->type != OT::Inst) return vm.strv(vm.toStr(a[0], true));
        auto* c = ((ObjInst*)a[0].o)->cls;
        return vm.strv("<" + (c->module ? c->module->s + "." : "") + c->name->s + " object>");
    };
    m("__repr__", repr);
    m("__str__", [](VM& vm, int, Value* a, const KwArgs*) { return vm.strv(vm.toStr(a[0], true)); });
    m("__format__", [](VM& vm, int, Value* a, const KwArgs*) { return vm.strv(vm.toStr(a[0])); });
    m("__init_subclass__", [](VM&, int, Value*, const KwArgs*) { return Value::nil(); });
    objectClass->define(str("__new__"), Value::obj(alloc<ObjDesc>(ObjDesc::Static, Value::obj(alloc<ObjNative>("__new__", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 1 || !a[0].isObj() || a[0].o->type != OT::Class) vm.fail("TypeError", "object.__new__(X): X is not a type object");
        return Value::obj(vm.alloc<ObjInst>((ObjClass*)a[0].o));
    })))));
}

void VM::builtins() {
    auto def = [this](const char* n, NativeFn f) { defineNative(n, std::move(f)); };

    def("print", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        std::string out;
        Value sep = kwarg(kw, "sep");
        std::string s = sep.isNil() ? " " : vm.toStr(sep);
        for (int i = 0; i < argc; i++) { if (i) out += s; out += vm.toStr(a[i]); }
        Value end = kwarg(kw, "end");
        if (end.isNil()) {
            if (vm.printPending.empty()) vm.print(out);
            else { vm.print(vm.printPending + out); vm.printPending.clear(); }
            return Value::nil();
        }
        // end=: the host receives whole lines; a partial line waits for its newline (or flush=True)
        vm.emitText(out + vm.toStr(end), false, vm.truthy(kwarg(kw, "flush")));
        return Value::nil();
    });
    def("len", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "len", argc, 1, 1); return Value::num((double)vm.length(a[0])); });
    def("range", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "range", argc, 1, 3);
        double st = 0, en, step = 1;
        if (argc == 1) en = (double)vm.intArg(a[0], "range");
        else { st = (double)vm.intArg(a[0], "range"); en = (double)vm.intArg(a[1], "range"); if (argc == 3) step = (double)vm.intArg(a[2], "range"); }
        if (step == 0) vm.error("range(): step must not be zero");
        return Value::obj(vm.alloc<ObjRange>(st, en, step));
    });
    def("int", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (argc == 0) return Value::num(0);
        Value withBase[2] = {a[0], kwarg(kw, "base")};
        if (argc == 1 && !withBase[1].isNil()) { a = withBase; argc = 2; }
        if (a[0].isObj() && a[0].o->type == OT::Str) {
            // int("123"), int(" -42 "), int("1_000"), exact for any size; "3.5" or "12abc" are errors (like Python)
            Value r;
            if (argc > 1) {
                int64_t base = vm.intArg(a[1], "int");
                if (base < 2 || base > 36) vm.fail("ValueError", "int() base must be >= 2 and <= 36");
                std::string s = ((ObjStr*)a[0].o)->s;
                size_t i = 0; while (i < s.size() && std::isspace((unsigned char)s[i])) i++;
                bool neg = false; if (i < s.size() && (s[i] == '-' || s[i] == '+')) neg = s[i++] == '-';
                if (base == 16 && s.compare(i, 2, "0x") == 0) i += 2; else if (base == 2 && s.compare(i, 2, "0b") == 0) i += 2; else if (base == 8 && s.compare(i, 2, "0o") == 0) i += 2;
                Value acc = Value::num(0); size_t nd = 0;
                for (; i < s.size() && !std::isspace((unsigned char)s[i]); i++) {
                    if (s[i] == '_') continue;
                    int d = std::isdigit((unsigned char)s[i]) ? s[i] - '0' : std::isalpha((unsigned char)s[i]) ? std::tolower((unsigned char)s[i]) - 'a' + 10 : 99;
                    if (d >= base) vm.fail("ValueError", "invalid literal for int() with base " + std::to_string(base) + ": " + vm.toStr(a[0], true));
                    acc = vm.binary(B_ADD, vm.binary(B_MUL, acc, Value::num((double)base)), Value::num(d)); nd++;
                }
                if (nd == 0) vm.fail("ValueError", "invalid literal for int() with base " + std::to_string(base) + ": " + vm.toStr(a[0], true));
                return neg ? vm.binary(B_SUB, Value::num(0), acc) : acc;
            }
            if (parseBigInt(vm, ((ObjStr*)a[0].o)->s, r)) return r;
            vm.fail("ValueError", "invalid literal for int(): " + vm.toStr(a[0], true));
        }
        if (a[0].isObj() && a[0].o->type == OT::BigInt) return a[0];
        if (vm.opClass(a[0])) for (const char* n : {"__int__", "__index__", "__trunc__"}) { bool done = false; Value r = vm.instanceOp(a[0], n, Value::nil(), done); if (done) return r; }
        if (!a[0].isNum() && !a[0].isBool()) vm.fail("TypeError", std::string("int() argument must be a string or a real number, not '") + vm.typeName(a[0]) + "'");
        double d = vm.numArg(a[0], "int");
        if (!std::isfinite(d)) vm.fail("OverflowError", "cannot convert float infinity or NaN to integer");
        d = std::trunc(d);
        if (std::fabs(d) >= 9007199254740992.0) { Value r; if (parseBigInt(vm, [&] { char b[64]; snprintf(b, sizeof b, "%.0f", d); return std::string(b); }(), r)) return r; }
        return Value::num(d);
    });
    def("float", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc == 0) return Value::fnum(0);
        if (a[0].isObj() && a[0].o->type == OT::Str) {
            std::string s;
            auto& src = ((ObjStr*)a[0].o)->s;
            for (size_t i = 0; i < src.size(); i++) if (src[i] != '_' || i == 0 || !std::isdigit((unsigned char)src[i - 1])) s += (char)std::tolower((unsigned char)src[i]);
            s = strip(s, "", true, true);
            std::string t = !s.empty() && (s[0] == '-' || s[0] == '+') ? s.substr(1) : s;
            double sg = !s.empty() && s[0] == '-' ? -1 : 1;
            if (t == "inf" || t == "infinity") return Value::fnum(sg * INFINITY);
            if (t == "nan") return Value::fnum(NAN);
            char* end = nullptr;
            double d = t.empty() || t.find_first_not_of("0123456789.e+-") != std::string::npos ? 0 : std::strtod(s.c_str(), &end);
            if (!end || *end) vm.fail("ValueError", "could not convert string to float: " + vm.toStr(a[0], true));
            return Value::fnum(d);
        }
        if (vm.opClass(a[0])) for (const char* n : {"__float__", "__index__"}) { bool done = false; Value r = vm.instanceOp(a[0], n, Value::nil(), done); if (done) return Value::fnum(vm.numArg(r, "float")); }
        if (a[0].isObj() && a[0].o->type == OT::BigInt) return Value::fnum(bigToDouble(a[0]));
        return Value::fnum(vm.numArg(a[0], "float"));
    });
    def("str", [](VM& vm, int argc, Value* a, const KwArgs*) { return argc == 0 ? vm.strv("") : vm.strv(vm.toStr(a[0])); });
    def("format", [](VM& vm, int argc, Value* a, const KwArgs*) {
        std::string spec = argc > 1 ? asStr(vm, a[1], "format")->s : "";
        if (spec.empty() && !(a[0].isObj() && a[0].o->type == OT::Inst)) return vm.strv(vm.toStr(a[0]));
        return vm.strv(formatSpec(vm, a[0], spec));
    });
    def("repr", [](VM& vm, int, Value* a, const KwArgs*) { return vm.strv(vm.toStr(a[0], true)); });
    def("bool", [](VM& vm, int argc, Value* a, const KwArgs*) { return Value::boolean(argc > 0 && vm.truthy(a[0])); });
    def("abs", [](VM& vm, int, Value* a, const KwArgs*) {
        if (a[0].isObj() && a[0].o->type == OT::Inst) { bool done = false; Value r = vm.instanceOp(a[0], "__abs__", Value::nil(), done); if (done) return r; }
        if (a[0].isObj() && a[0].o->type == OT::BigInt) return ((ObjBigInt*)a[0].o)->neg ? vm.binary(B_SUB, Value::num(0), a[0]) : a[0];
        return Value::numf(std::fabs(vm.numArg(a[0], "abs")), a[0].fl);
    });
    auto minmax = [](bool isMax) {
        return [isMax](VM& vm, int argc, Value* a, const KwArgs* kw) {
            ValVec v = argc == 1 ? toVec(vm, a[0]) : ValVec(a, a + argc);
            if (v.empty()) { Value d = kwarg(kw, "default"); if (kw) for (auto& kv : *kw) if (kv.first->s == "default") return d; vm.fail("ValueError", isMax ? "max() iterable argument is empty" : "min() iterable argument is empty"); }
            Value key = kwarg(kw, "key");
            Value best = v[0];
            Value bk = key.isNil() ? best : vm.callValue(key, 1, &best);
            for (size_t i = 1; i < v.size(); i++) {
                Value k = key.isNil() ? v[i] : vm.callValue(key, 1, &v[i]);
                int c = vm.compare(k, bk);
                if (isMax ? c > 0 : c < 0) { best = v[i]; bk = k; }
            }
            return best;
        };
    };
    def("min", minmax(false));
    def("max", minmax(true));
    def("sum", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        Value acc = argc > 1 ? a[1] : Value::num(0);
        if (kw) for (auto& [k, v] : *kw) if (k->s == "start") acc = v;
        for (auto& x : toVec(vm, a[0])) acc = vm.binary(0, acc, x);
        return acc;
    });
    def("round", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (a[0].isObj() && a[0].o->type == OT::BigInt && (argc < 2 || a[1].isNil() || vm.intArg(a[1], "round") >= 0)) return a[0];   // exact int stays exact
        if (a[0].isObj() && a[0].o->type == OT::Inst) { bool done = false; Value r = vm.instanceOp(a[0], "__round__", argc > 1 ? a[1] : Value::nil(), done); if (done) return r; }
        double x = vm.numArg(a[0], "round");
        if (argc > 1 && !a[1].isNil() && a[0].fl && std::isfinite(x)) {
            int64_t nd = vm.intArg(a[1], "round");
            if (nd > 320) return a[0];
            if (nd >= 0) {              // decimal digits of the exact value: 2.675 is below the half, so it rounds down
                char b[700];
                snprintf(b, sizeof b, "%.*f", (int)nd, x);
                return Value::fnum(std::strtod(b, nullptr));
            }
        }
        if (argc > 1 && !a[1].isNil()) { double p = std::pow(10.0, (double)vm.intArg(a[1], "round")); return Value::numf(std::nearbyint(x * p) / p, a[0].fl); }
        return Value::num(std::nearbyint(x));
    });
    def("sorted", [](VM& vm, int, Value* a, const KwArgs* kw) {
        auto v = toVec(vm, a[0]);
        ObjList* l = vm.list();
        vm.roots.push_back(Value::obj(l));
        sortValues(vm, v, kwarg(kw, "key"), vm.truthy(kwarg(kw, "reverse")));
        l->v = std::move(v);
        vm.roots.pop_back();
        return Value::obj(l);
    });
    def("reversed", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "reversed", argc, 1, 1);
        if (vm.opClass(a[0])) { bool done = false; Value r = vm.instanceOp(a[0], "__reversed__", Value::nil(), done); if (done) return r; }
        auto v = toVec(vm, a[0]); std::reverse(v.begin(), v.end()); return vm.iterate(newList(vm, std::move(v))); });
    def("list", [](VM& vm, int argc, Value* a, const KwArgs*) { return argc == 0 ? newList(vm, {}) : newList(vm, toVec(vm, a[0])); });
    def("tuple", [](VM& vm, int argc, Value* a, const KwArgs*) { return argc == 0 ? newList(vm, {}, true) : newList(vm, toVec(vm, a[0]), true); });
    def("set", [](VM& vm, int argc, Value* a, const KwArgs*) {
        // Prawdziwy zbiór (tablica mieszająca, zachowuje kolejność dodawania)
        ObjDict* d = vm.dict(); d->isSet = true;
        vm.roots.push_back(Value::obj(d));
        if (argc > 0) for (auto& x : toVec(vm, a[0])) setAdd(vm, d, x);
        vm.roots.pop_back();
        return Value::obj(d);
    });
    def("frozenset", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc > 0 && a[0].isObj() && a[0].o->type == OT::Dict && ((ObjDict*)a[0].o)->isSet && ((ObjDict*)a[0].o)->frozen) return a[0];
        ObjDict* d = vm.dict(); d->isSet = true;
        vm.roots.push_back(Value::obj(d));
        if (argc > 0) for (auto& x : toVec(vm, a[0])) setAdd(vm, d, x);
        vm.roots.pop_back();
        d->frozen = true;
        return Value::obj(d);
    });
    def("dict", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        ObjDict* d = vm.dict();
        vm.roots.push_back(Value::obj(d));
        if (argc > 0) {
            if (a[0].isObj() && a[0].o->type == OT::Dict) { auto* o = (ObjDict*)a[0].o; for (size_t i = 0; i < o->keys.size(); i++) d->set(o->keys[i], o->vals[i]); }
            else if (a[0].isObj() && a[0].o->type == OT::Inst && ((ObjInst*)a[0].o)->cls->lookup(vm.str("keys"))) {     // any mapping
                Value ks = vm.callValue(vm.getAttr(a[0], vm.str("keys")), 0, nullptr);
                vm.roots.push_back(ks);
                for (auto& k : toVec(vm, ks)) d->set(k, vm.getIndex(a[0], k));
                vm.roots.pop_back();
            }
            else for (auto& p : toVec(vm, a[0])) { auto pv = toVec(vm, p); if (pv.size() != 2) vm.error("dict(): expected pairs"); d->set(pv[0], pv[1]); }
        }
        if (kw) for (auto& [k, v] : *kw) d->set(Value::obj(k), v);
        vm.roots.pop_back();
        return Value::obj(d);
    });
    // map / filter / zip / enumerate are lazy iterators (like Python 3); list(...) materialises them
    auto lazy = [](VM& vm, ObjLazy::Kind k, Value fn, Value* its, int n) {
        auto* z = vm.alloc<ObjLazy>(k);
        Value zv = Value::obj(z);
        vm.roots.push_back(zv);
        z->fn = fn;
        for (int i = 0; i < n; i++) z->its.push_back(vm.iterate(its[i]));
        vm.roots.pop_back();
        return zv;
    };
    def("enumerate", [lazy](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (argc < 1 || argc > 2) vm.fail("TypeError", "enumerate() takes 1 or 2 arguments");
        Value z = lazy(vm, ObjLazy::Enumerate, Value::nil(), a, 1);
        double st = argc > 1 ? vm.numArg(a[1], "enumerate") : 0;
        if (kw) for (auto& [k, v] : *kw) { if (k->s == "start") st = vm.numArg(v, "enumerate"); else vm.fail("TypeError", "enumerate() got an unexpected keyword argument '" + k->s + "'"); }
        ((ObjLazy*)z.o)->counter = st;
        return z;
    });
    def("zip", [lazy](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc > 16) vm.fail("TypeError", "zip() takes at most 16 iterables");
        return lazy(vm, ObjLazy::Zip, Value::nil(), a, argc);
    });
    def("map", [lazy](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 2 || argc > 17) vm.fail("TypeError", "map() takes a function and 1–16 iterables");
        return lazy(vm, ObjLazy::Map, a[0], a + 1, argc - 1);
    });
    def("filter", [lazy](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 2) vm.fail("TypeError", "filter() takes 2 arguments");
        return lazy(vm, ObjLazy::Filter, a[0], a + 1, 1);
    });
    // any / all stop at the first decisive item (work with infinite generators)
    def("any", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 1) vm.fail("TypeError", "any() takes 1 argument");
        Value it = vm.iterate(a[0]); vm.roots.push_back(it); Value x; bool r = false;
        while (vm.iterNext((ObjIter*)it.o, x)) if (vm.truthy(x)) { r = true; break; }
        vm.roots.pop_back(); return Value::boolean(r);
    });
    def("all", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 1) vm.fail("TypeError", "all() takes 1 argument");
        Value it = vm.iterate(a[0]); vm.roots.push_back(it); Value x; bool r = true;
        while (vm.iterNext((ObjIter*)it.o, x)) if (!vm.truthy(x)) { r = false; break; }
        vm.roots.pop_back(); return Value::boolean(r);
    });
    def("isinstance", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "isinstance", argc, 2, 2);
        Value v = a[0], c = a[1];
        ValVec classes = (c.isObj() && c.o->type == OT::List) ? ((ObjList*)c.o)->v : ValVec{c};
        for (auto& k : classes) {
            if (k.isObj() && k.o->type == OT::Class && v.isObj() && v.o->type == OT::Inst)
                if (((ObjInst*)v.o)->cls->isSubclassOf((ObjClass*)k.o)) return Value::boolean(true);
            if (k.isObj() && k.o->type == OT::List) {      // nested tuples of classes
                Value sub[2] = {v, k};
                if (vm.truthy(vm.callValue(vm.global("isinstance"), 2, sub))) return Value::boolean(true);
                continue;
            }
            if (k.isObj() && k.o == vm.objectClass) return Value::boolean(true);
            if (k.isObj() && k.o->type == OT::Class && v.isObj() && v.o->type == OT::Class && ((ObjClass*)v.o)->meta && ((ObjClass*)v.o)->meta->isSubclassOf((ObjClass*)k.o)) return Value::boolean(true);
            if (k.isObj() && k.o->type == OT::Class && ((ObjClass*)k.o)->meta) {
                bool done = false;
                Value r = vm.instanceOp(k, "__instancecheck__", v, done);
                if (done && vm.truthy(r)) return Value::boolean(true);
            }
            if (!k.isObj() || (k.o->type != OT::Class && !(k.o->type == OT::Native && ((ObjNative*)k.o)->isType)))
                vm.fail("TypeError", "isinstance() arg 2 must be a type or a tuple of types");
            if (k.isObj() && k.o->type == OT::Native) {
                auto& n = ((ObjNative*)k.o)->name;
                if (n == "bool" && v.isBool()) return Value::boolean(true);
                if (n == "int" && v.isBool()) return Value::boolean(true);          // bool is a subclass of int
                if (n == "type") { if (v.isObj() && (v.o->type == OT::Class || (v.o->type == OT::Native && ((ObjNative*)v.o)->isType))) return Value::boolean(true); continue; }
                if (n == (v.isNil() ? "NoneType" : vm.typeName(v))) return Value::boolean(true);
            }
        }
        return Value::boolean(false);
    });
    def("type", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc == 3) {                // type(name, bases, dict): a class made at run time
            ObjClass* c = vm.alloc<ObjClass>(asStr(vm, a[0], "type"));
            Value cv = Value::obj(c);
            vm.roots.push_back(cv);
            c->module = asStr(vm, vm.strv("__main__"), "type");
            for (auto& b : asList(vm, a[1], "type")->v) {
                if (!b.isObj() || b.o->type != OT::Class) vm.fail("TypeError", "type(): bases must be classes");
                if (b.o == vm.objectClass) continue;
                auto* bc = (ObjClass*)b.o;
                if (!c->base) c->base = bc;
                c->flags |= bc->flags;
                if (bc->meta) c->meta = bc->meta;
                c->bases.push_back(bc);
            }
            if (!c->bases.empty()) vm.computeMro(c);
            if (!a[2].isObj() || a[2].o->type != OT::Dict || ((ObjDict*)a[2].o)->isSet) vm.fail("TypeError", "type(): the third argument must be a dict");
            auto* d = (ObjDict*)a[2].o;
            for (size_t i = 0; i < d->keys.size(); i++) {
                if (d->vals[i].isObj() && d->vals[i].o->type == OT::Closure && !((ObjClosure*)d->vals[i].o)->owner) ((ObjClosure*)d->vals[i].o)->owner = c;
                vm.setAttrRaw(cv, asStr(vm, d->keys[i], "type"), d->vals[i]);
            }
            vm.finishClass(c, Value::nil());
            vm.roots.pop_back();
            return cv;
        }
        needArgs(vm, "type", argc, 1, 1);
        return vm.typeOf(a[0]);
    });
    def("hasattr", [](VM& vm, int, Value* a, const KwArgs*) {
        ObjStr* n = asStr(vm, a[1], "hasattr");
        if (a[0].isObj() && a[0].o->type == OT::Inst) { auto* in = (ObjInst*)a[0].o; if (in->fields.count(n) || in->cls->lookup(n)) return Value::boolean(true); }
        if (a[0].isObj() && a[0].o->type == OT::Inst) {
            size_t fr = vm.frames.size(), st = vm.sp, hd = vm.handlers.size();
            try { vm.getAttr(a[0], n); return Value::boolean(true); }
            catch (VxError& e) {
                if (e.fatal || e.kind != "AttributeError") throw;
                vm.closeUpvals(st); vm.frames.resize(fr); vm.sp = st; vm.handlers.resize(hd);
                return Value::boolean(false);
            }
        }
        if (a[0].isObj() && a[0].o->type == OT::Dict && !((ObjDict*)a[0].o)->isSet && ((ObjDict*)a[0].o)->find(a[1])) return Value::boolean(true);
        if (a[0].isObj() && a[0].o->type != OT::Class && a[0].o->type != OT::Closure && a[0].o->type != OT::Native && a[0].o->type != OT::Bound && a[0].o->type != OT::Vec && a[0].o->type != OT::Desc)
            return Value::boolean(builtinHas(vm.typeName(a[0]), n->s));
        if (!a[0].isObj()) return Value::boolean(builtinHas(vm.typeName(a[0]), n->s));
        try { vm.getAttr(a[0], n); return Value::boolean(true); } catch (VxError& e) { if (e.fatal || (!e.kind.empty() && e.kind != "AttributeError")) throw; return Value::boolean(false); }
    });
    def("getattr", [](VM& vm, int argc, Value* a, const KwArgs*) {
        size_t fr = vm.frames.size(), st = vm.sp, hd = vm.handlers.size();
        try { return vm.getAttr(a[0], asStr(vm, a[1], "getattr")); }
        catch (VxError& e) {
            if (argc <= 2 || e.fatal || e.kind != "AttributeError") throw;      // only a missing attribute gives the default
            vm.closeUpvals(st); vm.frames.resize(fr); vm.sp = st; vm.handlers.resize(hd);
            return a[2];
        }
    });
    def("setattr", [](VM& vm, int, Value* a, const KwArgs*) { vm.setAttr(a[0], asStr(vm, a[1], "setattr"), a[2]); return Value::nil(); });
    def("chr", [](VM& vm, int, Value* a, const KwArgs*) {
        int64_t c = vm.intArg(a[0], "chr");
        if (c < 0 || c > 0x10FFFF) vm.fail("ValueError", "chr() arg not in range(0x110000)");
        std::string s;
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { s += (char)(0xE0 | (c >> 12)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
        else { s += (char)(0xF0 | (c >> 18)); s += (char)(0x80 | ((c >> 12) & 0x3F)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
        return vm.strv(s);
    });
    def("ord", [](VM& vm, int, Value* a, const KwArgs*) {
        auto& s = asStr(vm, a[0], "ord")->s;
        if (s.empty()) vm.error("ord(): empty string");
        auto b = [&](size_t i) { return (uint32_t)(unsigned char)s[i]; };
        uint32_t c = b(0);
        size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (len == 0 || s.size() < len) vm.fail("ValueError", "ord(): invalid UTF-8");
        // ord() takes exactly one character
        size_t chars = 0;
        for (unsigned char ch : s) if ((ch & 0xC0) != 0x80) chars++;
        if (chars != 1) vm.fail("TypeError", "ord() expected a character, but string of length " + std::to_string(chars) + " found");
        if (len == 1) return Value::num(c);
        if (len == 2) return Value::num(((c & 0x1F) << 6) | (b(1) & 0x3F));
        if (len == 3) return Value::num(((c & 0x0F) << 12) | ((b(1) & 0x3F) << 6) | (b(2) & 0x3F));
        return Value::num(((c & 0x07) << 18) | ((b(1) & 0x3F) << 12) | ((b(2) & 0x3F) << 6) | (b(3) & 0x3F));
    });
    def("divmod", [](VM& vm, int, Value* a, const KwArgs*) { return newList(vm, {vm.binary(4, a[0], a[1]), vm.binary(5, a[0], a[1])}, true); });
    def("pow", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 2 || argc > 3) vm.fail("TypeError", "pow() takes 2 or 3 arguments");
        if (argc == 3) {     // modular power, exact for integers
            if (!isIntLike(a[0]) || !isIntLike(a[1]) || !isIntLike(a[2])) vm.fail("TypeError", "pow() 3-argument form requires integers");
            Value base = vm.binary(B_MOD, a[0], a[2]), e = a[1], r = Value::num(1);
            if (vm.compare(e, Value::num(0)) < 0) vm.fail("ValueError", "pow() negative exponent with modulus is not supported");
            while (vm.compare(e, Value::num(0)) > 0) {
                if (vm.truthy(vm.binary(B_MOD, e, Value::num(2)))) r = vm.binary(B_MOD, vm.binary(B_MUL, r, base), a[2]);
                base = vm.binary(B_MOD, vm.binary(B_MUL, base, base), a[2]);
                e = vm.binary(B_IDIV, e, Value::num(2));
            }
            return r;
        }
        return vm.binary(B_POW, a[0], a[1]);
    });
    // hash: 53 bits (exact in a VX number); equal values hash equally (1 == 1.0, same strings)
    def("hash", [](VM& vm, int, Value* a, const KwArgs*) {
        if (a[0].isObj() && a[0].o->type == OT::Inst) {
            (void)ValueHash()(a[0]);            // TypeError when unhashable
            bool done = false;
            Value r = vm.instanceOp(a[0], "__hash__", Value::nil(), done);
            if (done) { if (!r.isNum() || r.fl) vm.fail("TypeError", "__hash__ method should return an integer"); return r; }
        }
        if (a[0].isBool() || (a[0].isNum() && a[0].n == std::floor(a[0].n) && std::fabs(a[0].n) < 9007199254740992.0)) { double n = a[0].isBool() ? (a[0].b ? 1 : 0) : a[0].n; return Value::num(n == -1 ? -2 : n); }
        size_t h = ValueHash()(a[0]);
        vm.lastKeyHash = h;
        vm.lastHash = (double)(int64_t)(h & ((1ULL << 53) - 1));
        return Value::num(vm.lastHash); });
    // id: unique while the object lives (address; 48-bit on all supported 64-bit platforms)
    def("id", [](VM& vm, int, Value* a, const KwArgs*) { (void)vm; return Value::num(a[0].isObj() ? (double)((uintptr_t)a[0].o & ((1ULL << 53) - 1)) : (double)(int64_t)(ValueHash()(a[0]) & ((1ULL << 53) - 1))); });
    def("ascii", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "ascii", argc, 1, 1); return vm.strv(asciiRepr(vm.toStr(a[0], true))); });
    def("delattr", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "delattr", argc, 2, 2); vm.delAttr(a[0], asStr(vm, a[1], "delattr")); return Value::nil(); });
    def("bin", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "bin", argc, 1, 1); return vm.strv(formatSpec(vm, a[0], "#b")); });
    def("oct", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "oct", argc, 1, 1); return vm.strv(formatSpec(vm, a[0], "#o")); });
    def("hex", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "hex", argc, 1, 1); return vm.strv(formatSpec(vm, a[0], "#x")); });
    // dir(x): attribute names, sorted
    def("dir", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "dir", argc, 1, 1);
        std::set<std::string> names;
        if (a[0].isObj() && a[0].o->type == OT::Inst) for (auto& [k, v] : ((ObjInst*)a[0].o)->fields) names.insert(k->s);
        ObjClass* c = a[0].isObj() && a[0].o->type == OT::Inst ? ((ObjInst*)a[0].o)->cls : a[0].isObj() && a[0].o->type == OT::Class ? (ObjClass*)a[0].o : nullptr;
        if (c) { for (auto* k : c->order) names.insert(k->s); for (auto* b : c->mro) for (auto* k : b->order) names.insert(k->s); }
        else if (a[0].isObj() && a[0].o->type == OT::Dict && !((ObjDict*)a[0].o)->isSet && ((ObjDict*)a[0].o)->find(vm.strv("__name__"))) { for (auto& k : ((ObjDict*)a[0].o)->keys) names.insert(vm.toStr(k)); }
        else for (auto& n : builtinNames(vm.typeName(a[0]))) names.insert(n);
        ObjList* l = vm.list();
        vm.roots.push_back(Value::obj(l));
        for (auto& n : names) l->v.push_back(vm.strv(n));
        vm.roots.pop_back();
        return Value::obj(l);
    });
    def("callable", [](VM& vm, int, Value* a, const KwArgs*) {
        if (a[0].isObj() && a[0].o->type == OT::Inst) return Value::boolean(((ObjInst*)a[0].o)->cls->lookup(vm.str("__call__")) != nullptr);
        return Value::boolean(a[0].isObj() && (a[0].o->type == OT::Closure || a[0].o->type == OT::Native || a[0].o->type == OT::Bound || a[0].o->type == OT::Class));
    });
    def("clamp", [](VM& vm, int, Value* a, const KwArgs*) {
        double x = vm.numArg(a[0], "clamp"), lo = vm.numArg(a[1], "clamp"), hi = vm.numArg(a[2], "clamp");
        return Value::num(std::max(lo, std::min(hi, x)));
    });
    def("lerp", [](VM& vm, int, Value* a, const KwArgs*) {
        if (a[0].isObj() && a[0].o->type == OT::Vec && a[1].isObj() && a[1].o->type == OT::Vec) {
            auto *p = (ObjVec*)a[0].o, *q = (ObjVec*)a[1].o; double t = vm.numArg(a[2], "lerp");
            return vm.vec(p->x + (q->x - p->x) * t, p->y + (q->y - p->y) * t, p->z + (q->z - p->z) * t);
        }
        double x = vm.numArg(a[0], "lerp"), y = vm.numArg(a[1], "lerp"), t = vm.numArg(a[2], "lerp");
        return Value::num(x + (y - x) * t);
    });

    // ---- moduł math
    ObjDict* math = module("math");
    auto mf = [this, math](const char* n, double (*f)(double)) {
        math->set(strv(n), Value::obj(alloc<ObjNative>(n, [f, n](VM& vm, int argc, Value* a, const KwArgs*) {
            needArgs(vm, n, argc, 1, 1);
            double r = f(vm.numArg(a[0], n));
            bool toInt = std::strcmp(n, "floor") == 0 || std::strcmp(n, "ceil") == 0 || std::strcmp(n, "trunc") == 0;
            return Value::numf(r, !toInt);       // math.floor/ceil/trunc → int, the rest → float
        })));
    };
    mf("sqrt", [](double x) { return x < 0 ? NAN : std::sqrt(x); });
    mf("sin", [](double x) { return std::sin(x); }); mf("cos", [](double x) { return std::cos(x); }); mf("tan", [](double x) { return std::tan(x); });
    mf("asin", [](double x) { return std::asin(x); }); mf("acos", [](double x) { return std::acos(x); }); mf("atan", [](double x) { return std::atan(x); });
    mf("floor", [](double x) { return std::floor(x); }); mf("ceil", [](double x) { return std::ceil(x); }); mf("trunc", [](double x) { return std::trunc(x); });
    mf("exp", [](double x) { return std::exp(x); }); mf("fabs", [](double x) { return std::fabs(x); });
    mf("log10", [](double x) { return std::log10(x); }); mf("log2", [](double x) { return std::log2(x); });
    mf("degrees", [](double x) { return x * 180.0 / M_PI; }); mf("radians", [](double x) { return x * M_PI / 180.0; });
    mf("sinh", [](double x) { return std::sinh(x); }); mf("cosh", [](double x) { return std::cosh(x); }); mf("tanh", [](double x) { return std::tanh(x); });
    math->set(strv("log"), Value::obj(alloc<ObjNative>("log", [](VM& vm, int argc, Value* a, const KwArgs*) {
        double x = vm.numArg(a[0], "log");
        return Value::fnum(argc > 1 ? std::log(x) / std::log(vm.numArg(a[1], "log")) : std::log(x));
    })));
    math->set(strv("atan2"), Value::obj(alloc<ObjNative>("atan2", [](VM& vm, int, Value* a, const KwArgs*) { return Value::fnum(std::atan2(vm.numArg(a[0], "atan2"), vm.numArg(a[1], "atan2"))); })));
    math->set(strv("hypot"), Value::obj(alloc<ObjNative>("hypot", [](VM& vm, int argc, Value* a, const KwArgs*) {
        double s = 0; for (int i = 0; i < argc; i++) { double x = vm.numArg(a[i], "hypot"); s += x * x; } return Value::fnum(std::sqrt(s));
    })));
    math->set(strv("copysign"), Value::obj(alloc<ObjNative>("copysign", [](VM& vm, int, Value* a, const KwArgs*) { return Value::fnum(std::copysign(vm.numArg(a[0], "copysign"), vm.numArg(a[1], "copysign"))); })));
    // isclose(a, b, rel_tol=1e-09, abs_tol=0.0) – same rule as Python
    math->set(strv("isclose"), Value::obj(alloc<ObjNative>("isclose", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (argc != 2) vm.fail("TypeError", "isclose() takes 2 positional arguments");
        double x = vm.numArg(a[0], "isclose"), y = vm.numArg(a[1], "isclose"), rel = 1e-9, abs = 0.0;
        if (kw) for (auto& [k, v] : *kw) {
            if (k->s == "rel_tol") rel = vm.numArg(v, "isclose"); else if (k->s == "abs_tol") abs = vm.numArg(v, "isclose");
            else vm.fail("TypeError", "isclose() got an unexpected keyword argument '" + k->s + "'");
        }
        if (rel < 0 || abs < 0) vm.fail("ValueError", "tolerances must be non-negative");
        if (x == y) return Value::boolean(true);
        if (std::isinf(x) || std::isinf(y)) return Value::boolean(false);
        double d = std::fabs(x - y);
        return Value::boolean(d <= std::fabs(rel * y) || d <= std::fabs(rel * x) || d <= abs);
    })));
    auto mn = [this, math](const char* n, int lo, int hi, NativeFn f) {
        math->set(strv(n), Value::obj(alloc<ObjNative>(n, [n, lo, hi, f](VM& vm, int argc, Value* a, const KwArgs* kw) { needArgs(vm, n, argc, lo, hi); return f(vm, argc, a, kw); })));
    };
    mn("isnan", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(std::isnan(vm.numArg(a[0], "isnan"))); });
    mn("isinf", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(std::isinf(vm.numArg(a[0], "isinf"))); });
    mn("isfinite", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(std::isfinite(vm.numArg(a[0], "isfinite"))); });
    auto integer = [](VM& vm, Value v, const char* n) { if (!isIntLike(v)) vm.fail("TypeError", std::string(n) + "(): '" + vm.typeName(v) + "' object cannot be interpreted as an integer"); return v.isBool() ? Value::num(v.b) : v; };
    auto gcd = [](VM& vm, Value x, Value y) {
        const Value zero = Value::num(0);
        if (vm.compare(x, zero) < 0) x = vm.binary(B_SUB, zero, x);
        if (vm.compare(y, zero) < 0) y = vm.binary(B_SUB, zero, y);
        while (vm.truthy(y)) { Value t = vm.binary(B_MOD, x, y); x = y; y = t; vm.budget(1); }
        return x;
    };
    mn("gcd", 0, 10000, [integer, gcd](VM& vm, int argc, Value* a, const KwArgs*) { Value r = Value::num(0); for (int i = 0; i < argc; i++) r = gcd(vm, r, integer(vm, a[i], "gcd")); return r; });
    mn("lcm", 0, 10000, [integer, gcd](VM& vm, int argc, Value* a, const KwArgs*) {
        Value r = Value::num(1);
        for (int i = 0; i < argc; i++) {
            Value x = integer(vm, a[i], "lcm");
            if (!vm.truthy(x)) return Value::num(0);
            r = vm.binary(B_IDIV, vm.binary(B_MUL, r, x), gcd(vm, r, x));
            if (vm.compare(r, Value::num(0)) < 0) r = vm.binary(B_SUB, Value::num(0), r);
        }
        return r;
    });
    auto count = [integer](VM& vm, Value v, const char* n) {
        int64_t k = vm.intArg(integer(vm, v, n), n);
        if (k < 0) vm.fail("ValueError", std::string(n) + "() not defined for negative values");
        if (k > 1000000) vm.fail("OverflowError", std::string(n) + "(): argument too large");
        return k;
    };
    mn("factorial", 1, 1, [count](VM& vm, int, Value* a, const KwArgs*) { int64_t n = count(vm, a[0], "factorial"); Value r = Value::num(1); for (int64_t i = 2; i <= n; i++) r = vm.binary(B_MUL, r, Value::num((double)i)); return r; });
    mn("comb", 2, 2, [count](VM& vm, int, Value* a, const KwArgs*) {
        int64_t n = count(vm, a[0], "comb"), k = count(vm, a[1], "comb");
        if (k > n) return Value::num(0);
        k = std::min(k, n - k);
        Value r = Value::num(1);
        for (int64_t i = 1; i <= k; i++) r = vm.binary(B_IDIV, vm.binary(B_MUL, r, Value::num((double)(n - k + i))), Value::num((double)i));
        return r;
    });
    mn("perm", 1, 2, [count](VM& vm, int argc, Value* a, const KwArgs*) {
        int64_t n = count(vm, a[0], "perm"), k = argc > 1 && !a[1].isNil() ? count(vm, a[1], "perm") : n;
        if (k > n) return Value::num(0);
        Value r = Value::num(1);
        for (int64_t i = n - k + 1; i <= n; i++) r = vm.binary(B_MUL, r, Value::num((double)i));
        return r;
    });
    mn("isqrt", 1, 1, [integer](VM& vm, int, Value* a, const KwArgs*) {
        Value n = integer(vm, a[0], "isqrt");
        if (vm.compare(n, Value::num(0)) < 0) vm.fail("ValueError", "isqrt() argument must be nonnegative");
        if (n.isNum()) { double r = std::floor(std::sqrt(n.n)); while (r * r > n.n) r--; while ((r + 1) * (r + 1) <= n.n) r++; return Value::num(r); }
        Value x = vm.binary(B_POW, Value::num(2), Value::num((double)((bitLength(vm, n) + 1) / 2)));      // Newton from above
        while (true) {
            Value y = vm.binary(B_IDIV, vm.binary(B_ADD, x, vm.binary(B_IDIV, n, x)), Value::num(2));
            if (vm.compare(y, x) >= 0) return x;
            x = y;
        }
    });
    mn("prod", 1, 1, [](VM& vm, int, Value* a, const KwArgs* kw) { Value r = kw && !kw->empty() ? kw->front().second : Value::num(1); for (auto& x : toVec(vm, a[0])) r = vm.binary(B_MUL, r, x); return r; });
    mn("fsum", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        // exact summation: the partial sums never overlap, so no rounding error is lost until the end
        std::vector<double> p;
        double special = 0;
        for (auto& v : toVec(vm, a[0])) {
            double x = vm.numArg(v, "fsum");
            if (!std::isfinite(x)) { special += x; continue; }
            size_t i = 0;
            for (double y : p) {
                if (std::fabs(x) < std::fabs(y)) std::swap(x, y);
                double hi = x + y, lo = y - (hi - x);
                if (lo != 0) p[i++] = lo;
                x = hi;
            }
            p.resize(i);
            p.push_back(x);
        }
        if (special != 0 || std::isnan(special)) return Value::fnum(special);
        if (p.empty()) return Value::fnum(0);
        size_t n = p.size();
        double hi = p[--n], lo = 0;
        while (n > 0) { double x = hi, y = p[--n]; hi = x + y; lo = y - (hi - x); if (lo != 0) break; }
        if (n > 0 && ((lo < 0 && p[n - 1] < 0) || (lo > 0 && p[n - 1] > 0))) { double y = lo * 2, x = hi + y; if (y == x - hi) hi = x; }     // round half to even
        return Value::fnum(hi);
    });
    mn("dist", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        auto p = toVec(vm, a[0]), q = toVec(vm, a[1]);
        if (p.size() != q.size()) vm.fail("ValueError", "both points must have the same number of dimensions");
        double s = 0;
        for (size_t i = 0; i < p.size(); i++) s = std::hypot(s, vm.numArg(p[i], "dist") - vm.numArg(q[i], "dist"));
        return Value::fnum(s);
    });
    mn("pow", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) { return Value::fnum(std::pow(vm.numArg(a[0], "pow"), vm.numArg(a[1], "pow"))); });
    mn("fmod", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) { double y = vm.numArg(a[1], "fmod"); if (y == 0) vm.fail("ValueError", "math domain error"); return Value::fnum(std::fmod(vm.numArg(a[0], "fmod"), y)); });
    mn("remainder", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) { return Value::fnum(std::remainder(vm.numArg(a[0], "remainder"), vm.numArg(a[1], "remainder"))); });
    mn("ldexp", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) { return Value::fnum(std::ldexp(vm.numArg(a[0], "ldexp"), (int)std::clamp<int64_t>(vm.intArg(a[1], "ldexp"), -100000, 100000))); });
    mn("frexp", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { int e = 0; double m = std::frexp(vm.numArg(a[0], "frexp"), &e); return newList(vm, {Value::fnum(m), Value::num(e)}, true); });
    mn("modf", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { double i = 0, f = std::modf(vm.numArg(a[0], "modf"), &i); return newList(vm, {Value::fnum(f), Value::fnum(i)}, true); });
    mf("cbrt", [](double x) { return std::cbrt(x); }); mf("exp2", [](double x) { return std::exp2(x); }); mf("expm1", [](double x) { return std::expm1(x); }); mf("log1p", [](double x) { return std::log1p(x); });
    mf("asinh", [](double x) { return std::asinh(x); }); mf("acosh", [](double x) { return std::acosh(x); }); mf("atanh", [](double x) { return std::atanh(x); });
    mf("erf", [](double x) { return std::erf(x); }); mf("erfc", [](double x) { return std::erfc(x); }); mf("gamma", [](double x) { return std::tgamma(x); }); mf("lgamma", [](double x) { return std::lgamma(x); });
    math->set(strv("nan"), Value::fnum(NAN));
    math->set(strv("pi"), Value::fnum(M_PI));
    math->set(strv("tau"), Value::fnum(2 * M_PI));
    math->set(strv("e"), Value::fnum(M_E));
    math->set(strv("inf"), Value::fnum(INFINITY));
    for (const char* n : {"sqrt", "sin", "cos", "tan", "atan2", "floor", "ceil", "pi", "hypot"}) setGlobal(n, *math->find(strv(n)));

    // ---- moduł random
    ObjDict* rnd = module("random");
    auto rf = [this, rnd](const char* n, NativeFn f) { rnd->set(strv(n), Value::obj(alloc<ObjNative>(n, std::move(f)))); };
    rf("random", [](VM& vm, int, Value*, const KwArgs*) { return Value::fnum(std::uniform_real_distribution<double>(0, 1)(vm.rng)); });
    rf("uniform", [](VM& vm, int, Value* a, const KwArgs*) { double x = vm.numArg(a[0], "uniform"), y = vm.numArg(a[1], "uniform"); return Value::fnum(x + (y - x) * std::uniform_real_distribution<double>(0, 1)(vm.rng)); });
    rf("randint", [](VM& vm, int, Value* a, const KwArgs*) {
        int64_t x = vm.intArg(a[0], "randint"), y = vm.intArg(a[1], "randint");
        if (y < x) vm.error("randint(a, b): b < a");
        return Value::num((double)std::uniform_int_distribution<int64_t>(x, y)(vm.rng));
    });
    rf("randrange", [](VM& vm, int argc, Value* a, const KwArgs*) {
        int64_t x = argc > 1 ? vm.intArg(a[0], "randrange") : 0, y = vm.intArg(a[argc > 1 ? 1 : 0], "randrange");
        if (y <= x) vm.error("randrange(): empty range");
        return Value::num((double)std::uniform_int_distribution<int64_t>(x, y - 1)(vm.rng));
    });
    rf("choice", [](VM& vm, int, Value* a, const KwArgs*) {
        auto v = toVec(vm, a[0]);
        if (v.empty()) vm.error("choice() from an empty list");
        return v[std::uniform_int_distribution<size_t>(0, v.size() - 1)(vm.rng)];
    });
    rf("shuffle", [](VM& vm, int, Value* a, const KwArgs*) { auto* l = asList(vm, a[0], "shuffle"); std::shuffle(l->v.begin(), l->v.end(), vm.rng); return Value::nil(); });
    rf("seed", [](VM& vm, int argc, Value* a, const KwArgs*) { vm.rng.seed(argc > 0 ? (uint64_t)vm.intArg(a[0], "seed") : 12345); return Value::nil(); });
    rf("gauss", [](VM& vm, int, Value* a, const KwArgs*) { return Value::fnum(std::normal_distribution<double>(vm.numArg(a[0], "gauss"), vm.numArg(a[1], "gauss"))(vm.rng)); });
    rf("getrandbits", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "getrandbits", argc, 1, 1);
        int64_t k = vm.intArg(a[0], "getrandbits");
        if (k < 0 || k > 65536) vm.fail("ValueError", "number of bits must be 0..65536");
        Value r = Value::num(0);
        for (; k > 0; k -= 32) { int n = (int)std::min<int64_t>(32, k); r = vm.binary(B_ADD, vm.binary(B_MUL, r, Value::num((double)(1ULL << n))), Value::num((double)(vm.rng() >> (64 - n)))); }
        return r;
    });
    rf("sample", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        Value kv = argc > 1 ? a[1] : kwarg(kw, "k");
        auto v = toVec(vm, a[0]);
        int64_t k = vm.intArg(kv, "sample");
        if (k < 0 || (size_t)k > v.size()) vm.fail("ValueError", "Sample larger than population or is negative");
        for (int64_t i = 0; i < k; i++) std::swap(v[i], v[std::uniform_int_distribution<size_t>((size_t)i, v.size() - 1)(vm.rng)]);
        v.resize((size_t)k);
        return newList(vm, std::move(v));
    });
    rf("choices", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        auto v = toVec(vm, a[0]);
        if (v.empty()) vm.fail("IndexError", "Cannot choose from an empty population");
        Value w = argc > 1 ? a[1] : kwarg(kw, "weights"), cw = kwarg(kw, "cum_weights"), kv = kwarg(kw, "k");
        int64_t k = kv.isNil() ? 1 : vm.intArg(kv, "choices");
        if (k > (int64_t)vm.limits.maxCollection) vm.error("Too many items");
        std::vector<double> sum;
        if (!w.isNil() || !cw.isNil()) {
            for (auto& x : toVec(vm, w.isNil() ? cw : w)) sum.push_back(vm.numArg(x, "choices") + (w.isNil() || sum.empty() ? 0 : sum.back()));
            if (sum.size() != v.size()) vm.fail("ValueError", "The number of weights does not match the population");
            if (!(sum.back() > 0)) vm.fail("ValueError", "Total of weights must be greater than zero");
        }
        ValVec out;
        for (int64_t i = 0; i < k; i++) {
            if (sum.empty()) { out.push_back(v[std::uniform_int_distribution<size_t>(0, v.size() - 1)(vm.rng)]); continue; }
            double x = std::uniform_real_distribution<double>(0, sum.back())(vm.rng);
            out.push_back(v[std::min(v.size() - 1, (size_t)(std::upper_bound(sum.begin(), sum.end(), x) - sum.begin()))]);
        }
        return newList(vm, std::move(out));
    });
    rnd->set(strv("normalvariate"), *rnd->find(strv("gauss")));
    rf("expovariate", [](VM& vm, int argc, Value* a, const KwArgs*) { return Value::fnum(std::exponential_distribution<double>(argc ? vm.numArg(a[0], "expovariate") : 1.0)(vm.rng)); });
    rf("triangular", [](VM& vm, int argc, Value* a, const KwArgs*) {
        double lo = argc > 0 ? vm.numArg(a[0], "triangular") : 0, hi = argc > 1 ? vm.numArg(a[1], "triangular") : 1, m = argc > 2 && !a[2].isNil() ? vm.numArg(a[2], "triangular") : (lo + hi) / 2;
        double u = std::uniform_real_distribution<double>(0, 1)(vm.rng), c = hi == lo ? 0 : (m - lo) / (hi - lo);
        return Value::fnum(u < c ? lo + std::sqrt(u * (hi - lo) * (m - lo)) : hi - std::sqrt((1 - u) * (hi - lo) * (hi - m)));
    });
    for (const char* n : {"random", "randint", "uniform", "choice"}) setGlobal(n, *rnd->find(strv(n)));

    // ---- moduł time (czas gry ustawia silnik przez globalną __time)
    ObjDict* tm = module("time");
    tm->set(strv("time"), Value::obj(alloc<ObjNative>("time", [](VM& vm, int, Value*, const KwArgs*) { Value v = vm.global("__time"); return Value::fnum(v.isNum() ? v.n : 0.0); })));
    tm->set(strv("perf_counter"), *tm->find(strv("time")));

    // ---- descriptors: staticmethod, classmethod, property (with .setter)
    def("staticmethod", [](VM& vm, int argc, Value* a, const KwArgs*) { if (argc != 1) vm.fail("TypeError", "staticmethod() takes 1 argument"); return Value::obj(vm.alloc<ObjDesc>(ObjDesc::Static, a[0])); });
    def("classmethod", [](VM& vm, int argc, Value* a, const KwArgs*) { if (argc != 1) vm.fail("TypeError", "classmethod() takes 1 argument"); return Value::obj(vm.alloc<ObjDesc>(ObjDesc::ClassMethod, a[0])); });
    def("property", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 1 || argc > 2) vm.fail("TypeError", "property() takes 1 or 2 arguments");
        auto* d = vm.alloc<ObjDesc>(ObjDesc::Property, a[0]);
        if (argc > 1) d->setter = a[1];
        return Value::obj(d);
    });
    def("issubclass", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 2 || !a[0].isObj() || a[0].o->type != OT::Class) vm.fail("TypeError", "issubclass() arg 1 must be a class");
        auto test = [&](Value k) { return k.isObj() && k.o->type == OT::Class && ((ObjClass*)a[0].o)->isSubclassOf((ObjClass*)k.o); };
        if (a[1].isObj() && a[1].o->type == OT::List) { for (auto& k : ((ObjList*)a[1].o)->v) if (test(k)) return Value::boolean(true); return Value::boolean(false); }
        return Value::boolean(test(a[1]));
    });

    // ---- bytes(): bytes(), bytes(n), bytes(str, encoding), bytes([ints]), bytes(bytes)
    def("bytes", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc == 0) return vm.bytes("");
        if (a[0].isObj() && a[0].o->type == OT::Bytes) return a[0];
        if (a[0].isObj() && a[0].o->type == OT::Str) {
            if (argc < 2) vm.fail("TypeError", "string argument without an encoding");
            bool found = false;
            Value r = vm.invokeBuiltinMethod(a[0], vm.str("encode"), 1, a + 1, nullptr, found);
            return r;
        }
        if (a[0].isNum()) {
            int64_t n = vm.intArg(a[0], "bytes");
            if (n < 0) vm.fail("ValueError", "negative count");
            if ((uint64_t)n > vm.limits.maxString) vm.error("bytes object too large");
            return vm.bytes(std::string((size_t)n, '\0'));
        }
        std::string out;
        for (auto& x : toVec(vm, a[0])) {
            int64_t b = vm.intArg(x, "bytes");
            if (b < 0 || b > 255) vm.fail("ValueError", "bytes must be in range(0, 256)");
            out += (char)b;
        }
        return vm.bytes(out);
    });

    // ---- helpers used by `match` patterns (generated code; names start with __)
    def("__match_seq", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (!a[0].isObj() || a[0].o->type != OT::List) return Value::boolean(false);     // list/tuple only (not str/bytes)
        int64_t n = (int64_t)((ObjList*)a[0].o)->v.size(), want = vm.intArg(a[1], "match");
        return Value::boolean(vm.truthy(a[2]) ? n >= want : n == want);
    });
    def("__match_map", [](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(a[0].isObj() && a[0].o->type == OT::Dict && !((ObjDict*)a[0].o)->isSet); });
    def("__match_is", [](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(a[0].t == a[1].t && (a[0].isNil() || (a[0].isBool() && a[0].b == a[1].b))); });
    def("__match_arg", [](VM& vm, int, Value* a, const KwArgs*) {
        if (!a[0].isObj() || a[0].o->type != OT::Class) vm.fail("TypeError", "match: class pattern needs a class");
        Value* ma = ((ObjClass*)a[0].o)->lookup(vm.str("__match_args__"));
        int64_t i = vm.intArg(a[1], "match");
        if (!ma || !ma->isObj() || ma->o->type != OT::List || i >= (int64_t)((ObjList*)ma->o)->v.size())
            vm.fail("TypeError", ((ObjClass*)a[0].o)->name->s + "() accepts " + std::to_string(ma && ma->isObj() && ma->o->type == OT::List ? ((ObjList*)ma->o)->v.size() : 0) + " positional sub-patterns (set __match_args__)");
        return ((ObjList*)ma->o)->v[(size_t)i];
    });

    // ---- iterators: iter(x), next(it[, default])
    def("iter", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc == 2) { Value args[2] = {a[0], a[1]}; return vm.callValue(vm.global("__call_iter"), 2, args); }
        if (argc != 1) vm.fail("TypeError", "iter() takes 1 or 2 arguments");
        if (a[0].isObj() && (a[0].o->type == OT::Gen || a[0].o->type == OT::Lazy)) return a[0];
        if (a[0].isObj() && a[0].o->type == OT::Inst) {         // the object's own iterator, so that its other methods stay reachable
            bool done = false;
            Value r = vm.instanceOp(a[0], "__iter__", Value::nil(), done);
            if (done && r.isObj() && r.o->type == OT::Inst) return r;
            if (done) return vm.iterate(r);
        }
        if (a[0].isObj() && a[0].o->type == OT::Iter) return a[0];
        return vm.iterate(a[0]);
    });
    def("next", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 1 || argc > 2) vm.fail("TypeError", "next() takes 1 or 2 arguments");
        Value x = Value::nil();
        bool has;
        if (a[0].isObj() && a[0].o->type == OT::Gen) has = vm.resumeGen((ObjGen*)a[0].o, x);
        else if (a[0].isObj() && a[0].o->type == OT::Iter) has = vm.iterNext((ObjIter*)a[0].o, x);
        else if (a[0].isObj() && a[0].o->type == OT::Lazy) { ObjIter tmp(a[0]); has = vm.iterNext(&tmp, x); }
        else if (a[0].isObj() && a[0].o->type == OT::Inst) {
            if (!((ObjInst*)a[0].o)->cls->lookup(vm.str("__next__"))) vm.fail("TypeError", std::string("'") + vm.typeName(a[0]) + "' object is not an iterator");
            if (argc == 1) { bool done = false; return vm.instanceOp(a[0], "__next__", Value::nil(), done); }
            ObjIter tmp(a[0]);
            has = vm.iterNext(&tmp, x);
        }
        else vm.fail("TypeError", std::string("'") + vm.typeName(a[0]) + "' object is not an iterator");
        if (has) return x;
        if (argc > 1) return a[1];
        vm.stopIteration(a[0].isObj() && a[0].o->type == OT::Gen ? x : Value::nil());
    });

    // ---- Vec3: natywny wektor (Vec3(), Vec3(x, y, z), Vec3((x, y, z)), Vec3(inny))
    def("Vec3", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        double c[3] = {0, 0, 0};
        if (argc == 1 && a[0].isObj() && a[0].o->type == OT::Vec) { auto* w = (ObjVec*)a[0].o; return vm.vec(w->x, w->y, w->z); }
        if (argc == 1 && a[0].isObj() && a[0].o->type == OT::List) {
            auto& l = ((ObjList*)a[0].o)->v;
            if (l.size() != 3) vm.fail("ValueError", "Vec3((x, y, z)): exactly 3 numbers required");
            for (int i = 0; i < 3; i++) c[i] = vm.numArg(l[i], "Vec3");
        } else {
            if (argc > 3) vm.fail("TypeError", "Vec3(x, y, z): too many arguments");
            for (int i = 0; i < argc; i++) c[i] = vm.numArg(a[i], "Vec3");
        }
        if (kw) for (auto& [k, v] : *kw) {
            if (k->s == "x") c[0] = vm.numArg(v, "Vec3"); else if (k->s == "y") c[1] = vm.numArg(v, "Vec3"); else if (k->s == "z") c[2] = vm.numArg(v, "Vec3");
            else vm.fail("TypeError", "Vec3() got an unexpected keyword argument '" + k->s + "'");
        }
        return vm.vec(c[0], c[1], c[2]);
    });

    installJson();

    // ---- część języka napisana w VX: klasy błędów i zdarzenia
    run(LANG_PRELUDE, "vx");
    objectClass = (ObjClass*)global("object").o;
    installObject();
    for (const char* n : {"Error", "RecursionError", "UnicodeDecodeError", "UnicodeEncodeError", "FileExistsError", "PermissionError", "ModuleNotFoundError", "TimeoutError", "ConnectionError", "EOFError", "SyntaxError", "ValueError", "TypeError", "KeyError", "IndexError", "RuntimeError", "ZeroDivisionError",
                          "StopIteration", "AttributeError", "NotImplementedError", "AssertionError", "ImportError", "NameError", "OSError", "FileNotFoundError", "OverflowError", "GeneratorExit", "SystemExit"}) {
        Value c = global(n);
        if (c.isObj() && c.o->type == OT::Class) errClasses[n] = (ObjClass*)c.o;
    }
    notImplemented = global("NotImplemented");
    for (const char* n : {"int", "float", "str", "bool", "list", "tuple", "dict", "set", "frozenset", "range", "bytes", "type", "enumerate", "zip", "map", "filter",
                          "reversed", "property", "staticmethod", "classmethod", "Vec3"}) {
        auto* t = (ObjNative*)global(n).o;
        t->isType = true;
        typeObjs[n] = t;
    }
    module("json")->set(strv("JSONDecodeError"), global("ValueError"));
    setGlobal("__name__", strv("__main__"));
}

}  // namespace vx
