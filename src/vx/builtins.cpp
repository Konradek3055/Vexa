// Built-in functions, methods of str/list/dict/set and the modules math, random and time.
#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>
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
std::string encodeText(VM& vm, Value s, const std::string& encoding, const std::string& errors);
std::string decodeText(VM& vm, Value b, const std::string& encoding, const std::string& errors);
bool strMethod(VM& vm, Value recv, const std::string& m, int argc, Value* a, const KwArgs* kw, Value& out);

// Error classes (except ValueError as e: e.message) and events (on / send / off).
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
        __exc_init(self, args)
    def __str__(self):
        a = self.args
        return str(a) if len(a) > 1 else str(a[0]) if a else ""
    def __repr__(self):
        a = self.args
        return type(self).__name__ + ("(" + repr(a[0]) + ")" if len(a) == 1 else repr(a))
    def with_traceback(self, tb):
        __exc_set_trace(self, tb)
        return self
    def add_note(self, note):
        if not isinstance(note, str):
            raise TypeError("note must be a str, not '" + type(note).__name__ + "'")
        if getattr(self, "__notes__", None) is None:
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
class FloatingPointError(ArithmeticError): pass
class BufferError(Error): pass
class ReferenceError(Error): pass
class SystemError(Error): pass
class StopAsyncIteration(Error): pass
class LookupError(Error): pass
class ValueError(Error): pass
class UnicodeError(ValueError): pass
class UnicodeDecodeError(UnicodeError):
    def __init__(self, encoding, object, start, end, reason):
        ValueError.__init__(self, encoding, object, start, end, reason)
        self.encoding, self.object, self.start, self.end, self.reason = encoding, object, start, end, reason
    def __str__(self):
        if self.end == self.start + 1 and self.start < len(self.object):
            c = self.object[self.start]
            what = f"byte 0x{c:02x}" if isinstance(c, int) else "character " + (f"'\\x{ord(c):02x}'" if ord(c) < 256 else f"'\\u{ord(c):04x}'" if ord(c) < 65536 else f"'\\U{ord(c):08x}'")
            return f"{self.encoding!r} codec can't {self._verb} {what} in position {self.start}: {self.reason}"
        return f"{self.encoding!r} codec can't {self._verb} {self._unit} in position {self.start}-{self.end - 1}: {self.reason}"
    _verb, _unit = "decode", "bytes"
class UnicodeEncodeError(UnicodeError):
    _verb, _unit = "encode", "characters"
    __init__ = UnicodeDecodeError.__init__
    __str__ = UnicodeDecodeError.__str__
class UnicodeTranslateError(UnicodeError): pass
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
class AttributeError(Error):
    name = obj = None
    def __init__(self, *args, name=None, obj=None):
        Error.__init__(self, *args)
        self.name, self.obj = name, obj
class NotImplementedError(RuntimeError): pass
class AssertionError(Error): pass
class ImportError(Error):
    name = path = msg = name_from = None
    def __init__(self, *args, name=None, path=None):
        Error.__init__(self, *args)
        self.name, self.path = name, path
        self.msg = self.message
class ModuleNotFoundError(ImportError): pass
class OSError(Error):
    errno = None
    strerror = None
    filename = None
    def __init__(self, *args):
        Error.__init__(self, *args)
        if 2 <= len(args) <= 5:
            self.errno, self.strerror = args[0], args[1]
            self.filename = args[2] if len(args) > 2 else None
    def __str__(self):
        if self.strerror is None:
            return Error.__str__(self)
        return f"[Errno {self.errno}] {self.strerror}" + ("" if self.filename is None else f": {self.filename!r}")
IOError = EnvironmentError = OSError
class FileNotFoundError(OSError): pass
class FileExistsError(OSError): pass
class PermissionError(OSError): pass
class IsADirectoryError(OSError): pass
class NotADirectoryError(OSError): pass
class ConnectionError(OSError): pass
class BrokenPipeError(ConnectionError): pass
class ConnectionAbortedError(ConnectionError): pass
class ConnectionRefusedError(ConnectionError): pass
class ConnectionResetError(ConnectionError): pass
class BlockingIOError(OSError): pass
class ChildProcessError(OSError): pass
class InterruptedError(OSError): pass
class ProcessLookupError(OSError): pass
class TimeoutError(OSError): pass
class EOFError(Error): pass
class OverflowError(ArithmeticError): pass
class NameError(Error):
    name = None
    def __init__(self, *args, name=None):
        Error.__init__(self, *args)
        self.name = name
class UnboundLocalError(NameError): pass
class SyntaxError(Error):
    msg = filename = lineno = offset = text = end_lineno = end_offset = print_file_and_line = None
    def __init__(self, *args):
        Error.__init__(self, *args)
        if args: self.msg = args[0]
        if len(args) == 2:
            d = tuple(args[1])
            if len(d) not in (4, 6): raise TypeError(f"function takes at least 4 arguments ({len(d)} given)" if len(d) < 4 else "end_offset must be provided when end_lineno is provided")
            self.filename, self.lineno, self.offset, self.text = d[:4]
            if len(d) == 6: self.end_lineno, self.end_offset = d[4:]
    def __str__(self):
        if self.filename is not None and self.lineno is not None: return f"{self.msg} ({self.filename.replace(chr(92), '/').rpartition('/')[2]}, line {self.lineno})"
        if self.filename is not None: return f"{self.msg} ({self.filename})"
        return f"{self.msg} (line {self.lineno})" if self.lineno is not None else str(self.msg)
class IndentationError(SyntaxError): pass
class TabError(IndentationError): pass
class MemoryError(Error): pass
class Warning(Error): pass
class UserWarning(Warning): pass
class DeprecationWarning(Warning): pass
class RuntimeWarning(Warning): pass
class PendingDeprecationWarning(Warning): pass
class FutureWarning(Warning): pass
class SyntaxWarning(Warning): pass
class ImportWarning(Warning): pass
class ResourceWarning(Warning): pass
class BytesWarning(Warning): pass
class UnicodeWarning(Warning): pass
class EncodingWarning(Warning): pass

def __seq_iter(obj):
    i = 0
    while True:
        try:
            v = obj[i]
        except IndexError:
            return
        yield v
        i += 1

def breakpoint(*args, **kws):
    import sys
    return sys.breakpointhook(*args, **kws)

def __call_iter(fn, sentinel):
    while True:
        v = fn()
        if v == sentinel:
            return
        yield v

@staticmethod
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

def __bytes_maketrans(x, y):
    if len(x) != len(y):
        raise ValueError("maketrans arguments must have same length")
    t = bytearray(range(256))
    for a, b in zip(x, y):
        t[a] = b
    return bytes(t)

def __bytes_fromhex(s):
    if not isinstance(s, str): raise TypeError(f"fromhex() argument must be str, not {type(s).__name__}")
    s = "".join(s.split())
    if len(s) % 2:
        raise ValueError("non-hexadecimal number found in fromhex() arg")
    return bytes([int(s[i:i + 2], 16) for i in range(0, len(s), 2)])

def __float_getformat(kind):
    if kind not in ("double", "float"): raise ValueError("__getformat__() argument 1 must be 'double' or 'float'")
    return "IEEE, little-endian"
def __bytearray_fromhex(s): return bytearray(__bytes_fromhex(s))

def __float_hex(x):
    if x != x or x in (float("inf"), float("-inf")): return str(x)
    import math
    sign = "-" if math.copysign(1.0, x) < 0 else ""
    if x == 0: return sign + "0x0.0p+0"
    m, e = math.frexp(abs(x))
    m, e = int(m * (1 << 53)), e - 1
    if e < -1022: m, e = m >> -1022 - e, -1022
    return f"{sign}0x{m >> 52}.{m & (1 << 52) - 1:013x}p{e:+d}"
def __float_fromhex(s):
    if not isinstance(s, str): raise TypeError("bad argument type for built-in operation")
    t = s.strip().lower()
    neg = t.startswith("-")
    t = t.lstrip("+-")
    if t in ("inf", "infinity", "nan"):
        return -float(t) if neg else float(t)
    t = t.removeprefix("0x")
    mant, _, e = t.partition("p")
    whole, _, frac = mant.partition(".")
    digits = whole + frac
    if not digits or not all(c in "0123456789abcdef" for c in digits):
        raise ValueError("invalid hexadecimal floating-point string")
    n = int(digits, 16)
    p = (int(e) if e else 0) - 4 * len(frac)
    v = float(n * 2 ** p) if p >= 0 else n / 2 ** -p
    return -v if neg else v

async def __anext_default(it, default):
    try:
        return await it.__anext__()
    except StopAsyncIteration:
        return default

def __type_param(name, star, bound, default):          # T of def f[T](x), class Box[T]
    import typing
    return typing._type_param(name, star, bound, default)
def __type_base(params):
    import typing
    return typing.Generic[tuple([typing._unpacked(p) if isinstance(p, typing.TypeVarTuple) else p for p in params])]
def __display(v):
    import sys
    sys.displayhook(v)
def __type_alias(name, value, params):
    import typing
    return typing.TypeAliasType._make(name, value, params)

def __int_from_bytes(data, byteorder="big", *, signed=False):
    if not isinstance(byteorder, str): raise TypeError(f"from_bytes() argument 'byteorder' must be str, not {type(byteorder).__name__}")
    if byteorder not in ("big", "little"): raise ValueError("byteorder must be either 'little' or 'big'")
    if isinstance(data, (str, int, float)): raise TypeError(f"cannot convert '{type(data).__name__}' object to bytes")
    n = 0
    items = list(bytes(data))
    if byteorder == "little":
        items.reverse()
    for b in items:
        n = n * 256 + b
    if signed and items and items[0] >= 128:
        n -= 256 ** len(items)
    return n

class slice:
    __slots__ = ("start", "stop", "step")
    __hash__ = None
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

bool is(Value v, OT t) { return v.isObj() && v.o()->type == t; }
ObjStr* asStr(VM& vm, Value v, const char* what) {
    if (!v.isObj() || v.o()->type != OT::Str) vm.fail("TypeError", std::string(what) + ": expected a str, got " + (v.isNil() ? "NoneType" : vm.typeName(v)));
    return (ObjStr*)v.o();
}
ObjList* asList(VM& vm, Value v, const char* what) {
    if (!v.isObj() || v.o()->type != OT::List) vm.fail("TypeError", std::string(what) + ": expected a list, got " + (v.isNil() ? "NoneType" : vm.typeName(v)));
    return (ObjList*)v.o();
}
/** The name given to getattr(), setattr() … */
ObjStr* attrName(VM& vm, Value v) {
    if (Value t = unbox(v); is(t, OT::Str)) return (ObjStr*)t.o();
    vm.fail("TypeError", std::string("attribute name must be string, not '") + (v.isNil() ? "NoneType" : vm.typeName(v)) + "'");
}
void needArgs(VM& vm, const char* name, int argc, int lo, int hi) {
    if (argc >= lo && argc <= hi) return;
    const std::string n = name, got = std::to_string(argc);
    auto many = [](int k) { return std::to_string(k) + (k == 1 ? " argument" : " arguments"); };
    if (!hi) vm.fail("TypeError", n + "() takes no arguments (" + got + " given)");
    if (lo == hi && lo == 1) vm.fail("TypeError", n + "() takes exactly one argument (" + got + " given)");
    vm.fail("TypeError", n + " expected " + (lo == hi ? "" : argc < lo ? "at least " : "at most ") + many(argc < lo ? lo : hi) + ", got " + got);
}
Value kwarg(const KwArgs* kw, const char* name) {
    if (kw) for (auto& [k, v] : *kw) if (k->s == name) return v;
    return Value::nil();
}

/** Digits and spaces of other scripts → ASCII, for int() and float(). False: the text is ASCII already. */
bool asciiDigits(VM& vm, Value v, Value& out) {
    if (!is(v, OT::Str)) return false;
    const std::string& s = ((ObjStr*)v.o())->s;
    if (std::all_of(s.begin(), s.end(), [](char c) { return (unsigned char)c < 128; })) return false;
    std::string t;
    for (uint32_t c : uni::decode(s)) { const int d = uni::decimal(c); if (d >= 0) t += (char)('0' + d); else if (c > 127 && uni::isSpace(c)) t += ' '; else uni::encode(t, c); }
    out = vm.text(t);
    return true;
}

ValVec toVec(VM& vm, Value v) {
    if (v.isObj() && v.o()->type == OT::List) return ((ObjList*)v.o())->v;
    Rooted<ValVec> out(vm);
    Value it = vm.iterate(v);
    vm.roots.push_back(it);
    Value x;
    while (vm.iterNext((ObjIter*)it.o(), x)) {
        out.push_back(x);
        if (out.size() > vm.limits.maxCollection) vm.error("Too many items");
        if ((out.size() & 63) == 0) vm.budget(16);      // work done by a built-in counts towards the limit too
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


/** Stable merge sort on indices. Unlike std::stable_sort it never leaves the array when `less` is inconsistent
 *  (a script's __lt__ may return anything). Ordered input costs n comparisons. */
template <class Less> void safeSort(std::vector<uint32_t>& ix, Less less) {
    const size_t n = ix.size(), RUN = 12;
    if (n < 2) return;
    size_t k = 1;
    while (k < n && !less(ix[k], ix[k - 1])) k++;
    if (k == n) return;                                     // already ordered
    if (k == 1) {
        while (k < n && less(ix[k], ix[k - 1])) k++;
        if (k == n) { std::reverse(ix.begin(), ix.end()); return; }         // strictly descending
    }
    for (size_t lo = 0; lo < n; lo += RUN)
        for (size_t i = lo + 1; i < std::min(n, lo + RUN); i++) {
            uint32_t x = ix[i];
            size_t j = i;
            while (j > lo && less(x, ix[j - 1])) { ix[j] = ix[j - 1]; j--; }
            ix[j] = x;
        }
    std::vector<uint32_t> tmp(n);
    for (size_t w = RUN; w < n; w *= 2) {
        for (size_t lo = 0; lo < n; lo += 2 * w) {
            const size_t mid = std::min(n, lo + w), hi = std::min(n, lo + 2 * w);
            if (mid >= hi || !less(ix[mid], ix[mid - 1])) { std::copy(ix.begin() + lo, ix.begin() + hi, tmp.begin() + lo); continue; }
            size_t a = lo, b = mid, o = lo;
            while (a < mid && b < hi) tmp[o++] = less(ix[b], ix[a]) ? ix[b++] : ix[a++];
            while (a < mid) tmp[o++] = ix[a++];
            while (b < hi) tmp[o++] = ix[b++];
        }
        ix.swap(tmp);
    }
}

}  // namespace

void sortValues(VM& vm, ValVec& v, Value key, bool reverse) {
    vm.budget((int64_t)v.size() * 2 + 1);
    Rooted<ValVec> keys(vm);
    if (!key.isNil()) {
        ObjList* keep = vm.list();
        vm.roots.push_back(Value::obj(keep));
        for (auto& x : v) { Value k = vm.callValue(key, 1, &x); keep->v.push_back(k); }
        vm.roots.pop_back();
        keys = keep->v;
    }
    const ValVec& ks = key.isNil() ? v : keys;
    std::vector<uint32_t> ix(v.size());
    for (size_t i = 0; i < ix.size(); i++) ix[i] = (uint32_t)i;
    bool nums = true, strs = true;
    for (auto& k : ks) { nums = nums && k.isNum(); strs = strs && k.isObj() && k.o()->type == OT::Str && !k.o()->sub; }
    // reverse keeps the order of equal items: sort the reversed list, then reverse it
    if (reverse) std::reverse(ix.begin(), ix.end());
    if (nums) safeSort(ix, [&](uint32_t a, uint32_t b) { return ks[a].n() < ks[b].n(); });
    else if (strs) safeSort(ix, [&](uint32_t a, uint32_t b) { return ((ObjStr*)ks[a].o())->s < ((ObjStr*)ks[b].o())->s; });
    else safeSort(ix, [&](uint32_t a, uint32_t b) { return vm.richCompare(C_LT, ks[a], ks[b]); });
    if (reverse) std::reverse(ix.begin(), ix.end());
    Rooted<ValVec> out(vm, v.size());
    for (size_t i = 0; i < ix.size(); i++) out[i] = v[ix[i]];
    v = out;
}

namespace {

std::string strip(const std::string& s, const std::string& chars, bool l, bool r) {
    size_t a = 0, b = s.size();
    auto in = [&](char c) { return chars.empty() ? std::isspace((unsigned char)c) != 0 : chars.find(c) != std::string::npos; };
    if (l) while (a < b && in(s[a])) a++;
    if (r) while (b > a && in(s[b - 1])) b--;
    return s.substr(a, b - a);
}

void setAdd(VM& vm, ObjDict* d, Value x) {
    if (x.isObj() && x.o()->type == OT::List && !((ObjList*)x.o())->tuple) vm.fail("TypeError", "A list cannot be a set element (use a tuple)");
    if (d->size() >= vm.limits.maxCollection) vm.error("Set is too large");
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
        const auto kind = g->cl->fn->async;
        if (m == "gi_running" || m == "cr_running" || m == "gi_frame" || m == "cr_frame") return false;
        if (kind == ObjFunc::AsyncGen) {
            if (m == "__aiter__") { result = Value::obj(g); return true; }
            const int op = m == "__anext__" || m == "asend" ? 0 : m == "athrow" ? 1 : m == "aclose" ? 2 : -1;
            if (op < 0) return false;
            if ((m == "asend" || m == "athrow") && argc < 1) fail("TypeError", m + "() missing argument");
            auto* z = alloc<ObjLazy>(ObjLazy::AGen);
            z->its.push_back(Value::obj(g));
            z->counter = op;
            z->fn = op == 2 ? makeError("GeneratorExit", "") : argc ? a[0] : Value::nil();
            if (op == 1 && z->fn.isObj() && z->fn.o()->type == OT::Class) z->fn = callValue(z->fn, argc > 1 ? 1 : 0, argc > 1 ? &a[1] : nullptr);
            result = Value::obj(z);
            return true;
        }
        if (m == "__await__" && kind == ObjFunc::Coroutine) { result = Value::obj(alloc<ObjIter>(Value::obj(g))); return true; }
        if (m == "__iter__") { if (kind) return false; result = Value::obj(g); return true; }
        if (m == "send" || m == "__next__") {
            if (m == "send" && argc != 1) fail("TypeError", "send() takes exactly one argument");
            if (!resumeGen(g, x, m == "send" ? a[0] : Value::nil())) stopIteration(x);
            result = x;
            return true;
        }
        if (m == "throw") {
            if (argc < 1) fail("TypeError", "throw expected at least 1 argument");
            Value exc = a[0];
            if (exc.isObj() && exc.o()->type == OT::Class) {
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
            if (g->running) fail("ValueError", "generator already executing");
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
                if (errorIs(e, "GeneratorExit") || errorIs(e, "StopIteration")) {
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

/** Methods of bytes and bytearray that work like the ones of str (on single bytes), and the changing ones of bytearray. */
[[gnu::noinline]] bool VM::bytesMethod(ObjBytes* b, const std::string& m, int argc, Value* a, const KwArgs* kw, Value& out) {
    std::string& d = b->data;
    auto same = [&](std::string t) { Value r = bytes(std::move(t)); ((ObjBytes*)r.o())->mut = b->mut; return r; };
    auto byteArg = [&](Value v) { int64_t x = intArg(v, m.c_str()); if (x < 0 || x > 255) fail("ValueError", "byte must be in range(0, 256)"); return (char)x; };
    auto data = [&](int i) -> std::string {
        if (i >= argc) fail("TypeError", m + "(): missing argument");
        if ((a[i].isNum() || a[i].isBool()) && (m == "find" || m == "rfind" || m == "index" || m == "rindex" || m == "count")) return std::string(1, byteArg(a[i]));
        if (a[i].isObj() && a[i].o()->type == OT::Inst) a[i] = asBytes(a[i]);
        if (!a[i].isObj() || a[i].o()->type != OT::Bytes) fail("TypeError", "a bytes-like object is required, not '" + std::string(typeName(a[i])) + "'");
        return ((ObjBytes*)a[i].o())->data;
    };
    auto up = [](char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; };
    auto low = [](char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; };
    auto alpha = [&](char c) { return up(c) >= 'A' && up(c) <= 'Z'; };
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    auto space = [](char c) { return c == ' ' || (c >= 9 && c <= 13); };
    if (b->mut) {
        if (m == "append") { d += byteArg(argc ? a[0] : Value::nil()); if (d.size() > limits.maxString) error("bytearray too large"); out = Value::nil(); return true; }
        if (m == "extend") {
            std::string add;
            if (argc && a[0].isObj() && a[0].o()->type == OT::Bytes) add = arg<ObjBytes>(a[0])->data;
            else for (auto& x : Rooted<ValVec>(*this, toVec(*this, argc ? a[0] : Value::nil()))) add += byteArg(x);
            if (d.size() + add.size() > limits.maxString) error("bytearray too large");
            d += add; out = Value::nil(); return true;
        }
        if (m == "insert") { int64_t i = intArg(a[0], "insert"); const char b = byteArg(argc > 1 ? a[1] : Value::nil()); const int64_t n = (int64_t)d.size(); if (i < 0) i += n; i = std::max<int64_t>(0, std::min(i, n)); d.insert(d.begin() + i, b); out = Value::nil(); return true; }
        if (m == "pop") {
            if (d.empty()) fail("IndexError", "pop from empty bytearray");
            int64_t i = argc ? intArg(a[0], "pop") : -1, n = (int64_t)d.size();
            if (i < 0) i += n;
            if (i < 0 || i >= n) fail("IndexError", "pop index out of range");
            out = Value::num((unsigned char)d[(size_t)i]);
            d.erase((size_t)i, 1);
            return true;
        }
        if (m == "remove") { size_t p = d.find(byteArg(argc ? a[0] : Value::nil())); if (p == std::string::npos) fail("ValueError", "value not found in bytearray"); d.erase(p, 1); out = Value::nil(); return true; }
        if (m == "clear") { d.clear(); out = Value::nil(); return true; }
        if (m == "reverse") { std::reverse(d.begin(), d.end()); out = Value::nil(); return true; }
        if (m == "copy") { out = same(d); return true; }
    }
    if (m == "upper" || m == "lower" || m == "swapcase" || m == "title" || m == "capitalize") {
        std::string t = d;
        bool start = true;
        for (char& c : t) {
            if (m == "upper") c = up(c);
            else if (m == "lower") c = low(c);
            else if (m == "swapcase") c = up(c) == c ? low(c) : up(c);
            else { c = start ? up(c) : low(c); start = m == "title" ? !alpha(c) : false; }
        }
        out = same(t);
        return true;
    }
    if (m == "strip" || m == "lstrip" || m == "rstrip") {
        std::string set = argc && !a[0].isNil() ? data(0) : "";
        size_t lo = 0, hi = d.size();
        auto in = [&](char c) { return argc && !a[0].isNil() ? set.find(c) != std::string::npos : space(c); };
        if (m != "rstrip") while (lo < hi && in(d[lo])) lo++;
        if (m != "lstrip") while (hi > lo && in(d[hi - 1])) hi--;
        out = same(d.substr(lo, hi - lo));
        return true;
    }
    if (m.rfind("is", 0) == 0) {
        bool ok = !d.empty(), cased = false, inWord = false;
        for (char c : d) {
            if (m == "isdigit") ok = ok && digit(c);
            else if (m == "isalpha") ok = ok && alpha(c);
            else if (m == "isalnum") ok = ok && (alpha(c) || digit(c));
            else if (m == "isspace") ok = ok && space(c);
            else if (m == "isupper" || m == "islower") { cased = cased || alpha(c); ok = ok && (m == "isupper" ? up(c) == c : low(c) == c); }
            else if (m == "isascii") ok = ok && (unsigned char)c < 0x80;
            else if (m == "istitle") { ok = ok && !(up(c) == c && alpha(c) && inWord) && !(low(c) == c && alpha(c) && !inWord); inWord = alpha(c); cased = cased || alpha(c); }
            else return false;
        }
        out = Value::boolean(m == "isascii" ? ok || d.empty() : m == "isupper" || m == "islower" || m == "istitle" ? ok && cased : ok);
        return true;
    }
    if (m == "translate") {
        std::string table = argc && !a[0].isNil() ? data(0) : "", del = argc > 1 ? data(1) : "", t;
        if (!table.empty() && table.size() != 256) fail("ValueError", "translation table must be 256 characters long");
        if (Value dv = kwarg(kw, "delete"); dv.isObj() && dv.o()->type == OT::Bytes) del = ((ObjBytes*)dv.o())->data;
        for (char c : d) if (del.find(c) == std::string::npos) t += table.empty() ? c : table[(unsigned char)c];
        out = same(t);
        return true;
    }
    // searching: on the bytes themselves, nothing is copied
    if (argc >= 1 && argc <= 3 && !kw && a[0].isObj() && a[0].o()->type == OT::Bytes) {
        static constexpr std::string_view names[] = {"find", "index", "rfind", "rindex", "count", "startswith", "endswith"};
        int which = 0;
        while (which < 7 && names[which] != m) which++;
        if (which < 7) {
            NativeScope scope(*this);
            int64_t lim[2] = {0, INT64_MAX};
            for (int i = 1; i < argc; i++) if (!a[i].isNil()) lim[i - 1] = sizeArg(a[i], m.c_str());          // may run program code: before the sizes are looked at
            const std::string_view sub = ((ObjBytes*)a[0].o())->data;
            const int64_t n = (int64_t)d.size();
            for (auto& x : lim) { if (x < 0) x += n; if (x < 0) x = 0; }
            const bool past = lim[0] > n;
            const int64_t to = std::min(lim[1], n), from = std::min(lim[0], n);
            const std::string_view part = to > from ? std::string_view(d).substr((size_t)from, (size_t)(to - from)) : std::string_view();
            const bool room = !past && (to >= from || !sub.empty()) && part.size() >= sub.size() && to >= from;
            if (which == 5) { out = Value::boolean(room && part.substr(0, sub.size()) == sub); return true; }
            if (which == 6) { out = Value::boolean(room && part.substr(part.size() - sub.size()) == sub); return true; }
            if (which == 4) {
                double c = 0;
                if (room) { if (sub.empty()) c = (double)part.size() + 1; else for (size_t k = 0; (k = findIn(part, sub, k)) != std::string_view::npos; k += sub.size()) c++; }
                out = Value::num(c);
                return true;
            }
            const size_t k = !room ? std::string_view::npos : which < 2 ? findIn(part, sub) : rfindIn(part, sub, part.size());
            if (k == std::string_view::npos && (which & 1)) fail("ValueError", "subsection not found");
            out = Value::num(k == std::string_view::npos ? -1.0 : (double)(from + (int64_t)k));
            return true;
        }
    }
    if (argc && a[0].isObj() && a[0].o()->type == OT::Str && (m == "find" || m == "index" || m == "rfind" || m == "rindex" || m == "count"))
        fail("TypeError", "argument should be integer or bytes-like object, not 'str'");
    // the rest: as text with one character per byte
    static const std::set<std::string> viaStr = {"startswith", "endswith", "find", "rfind", "index", "rindex", "count", "split", "rsplit", "splitlines", "replace", "partition", "rpartition",
        "removeprefix", "removesuffix", "ljust", "rjust", "center", "zfill", "expandtabs"};
    if (!viaStr.count(m)) return false;
    auto toText = [&](const std::string& x) { std::string t; for (unsigned char c : x) uni::encode(t, c); return text(t); };
    std::function<Value(Value)> conv = [&](Value v) -> Value {
        if (v.isObj() && v.o()->type == OT::Inst) v = asBytes(v);
        if (v.isObj() && v.o()->type == OT::Bytes) return toText(((ObjBytes*)v.o())->data);
        if (v.isNum() && viaStr.count(m) && (m == "find" || m == "rfind" || m == "index" || m == "rindex" || m == "count") ) return v;
        if (v.isObj() && v.o()->type == OT::Str) fail("TypeError", "a bytes-like object is required, not 'str'");
        if (v.isObj() && v.o()->type == OT::List) { ObjList* l = list(); l->tuple = ((ObjList*)v.o())->tuple; for (auto& x : ((ObjList*)v.o())->v) l->v.push_back(conv(x)); return Value::obj(l); }
        return v;
    };
    NativeScope ns(*this);
    Rooted<std::vector<Value>> args(*this);
    for (int i = 0; i < argc; i++) args.push_back(i == 0 && a[0].isNum() && (m.find("find") != std::string::npos || m.find("index") != std::string::npos || m == "count") ? toText(data(0)) : conv(a[i]));
    args.resize(args.size() + 4);               // missing arguments read as None
    Rooted<KwArgs> k2(*this);
    if (kw) for (auto& [k, v] : *kw) k2.push_back({k, conv(v)});
    bool f;
    Value r = invokeBuiltinMethod(toText(d), str(m), argc, args.data(), kw ? &k2 : nullptr, f);
    auto back = [&](Value v) {
        if (!v.isObj() || v.o()->type != OT::Str) return v;
        std::string t;
        for (uint32_t c : uni::decode(((ObjStr*)v.o())->s)) t += (char)c;
        return same(t);
    };
    if (r.isObj() && r.o()->type == OT::List) { for (auto& x : ((ObjList*)r.o())->v) x = back(x); out = r; }
    else out = back(r);
    return true;
}

/** Does the error match the built-in class `kind` (also as a subclass)? Fatal errors never do. */
bool VM::errorIs(const VxError& e, const char* kind) {
    if (e.fatal) return false;
    if (e.payload.isObj() && e.payload.o()->type == OT::Inst) { auto it = errClasses.find(kind); return it != errClasses.end() && ((ObjInst*)e.payload.o())->cls->isSubclassOf(it->second); }
    if (e.kind == kind) return true;
    auto a = errClasses.find(e.kind), b = errClasses.find(kind);
    return a != errClasses.end() && b != errClasses.end() && a->second->isSubclassOf(b->second);
}

bool VM::isInstance(Value v, Value k) {
    if (isInstanceOf(v, k)) return true;
    // a proxy: its property __class__ names the class it stands for
    if (!v.isObj() || v.o()->type != OT::Inst || (k.isObj() && k.o()->type == OT::List)) return false;
    auto* in = (ObjInst*)v.o();
    ObjStr* n = str("__class__");
    Value* m = in->cls->lookup(n);
    if (!m || !m->isObj() || (m->o()->type != OT::Desc && m->o()->type != OT::Inst)) return false;
    const Value c = getAttr(v, n);
    return c.isObj() && (c.o()->type == OT::Class || c.o()->type == OT::Native) && c.o() != in->cls && isSubclass(c, k);
}
bool VM::isInstanceOf(Value v, Value k) {
    if (k.isObj() && k.o()->type == OT::List && ((ObjList*)k.o())->tuple) {      // tuples of classes, also nested
        DepthGuard g(dataDepth);
        if (dataDepth > 100) fail("RecursionError", "isinstance(): tuples nested too deeply");
        for (Value x : Rooted<ValVec>(*this, ((ObjList*)k.o())->v)) if (isInstance(v, x)) return true;
        return false;
    }
    if (k.isObj() && k.o()->type == OT::Class) {
        auto* c = (ObjClass*)k.o();
        if (c == objectClass) return true;
        if (v.isObj()) {
            if (v.o()->type == OT::Class) { if (((ObjClass*)v.o())->meta && ((ObjClass*)v.o())->meta->isSubclassOf(c)) return true; }
            else if (ObjClass* vc = opClass(v); vc && vc->isSubclassOf(c)) return true;
        }
        if (c->meta) { bool done = false; Value r = instanceOp(k, "__instancecheck__", v, done); if (done) return truthy(r); }
        return false;
    }
    if (k.isObj() && k.o()->type == OT::Native && ((ObjNative*)k.o())->isType) {
        auto& n = ((ObjNative*)k.o())->name;
        if (n == "type") return v.isObj() && (v.o()->type == OT::Class || (v.o()->type == OT::Native && ((ObjNative*)v.o())->isType));
        if (n == "int" && v.isBool()) return true;          // bool is a subclass of int
        if (v.isObj() && v.o()->type == OT::Inst) { Value* s = ((ObjInst*)v.o())->cls->lookup(str("__stands_for__")); return s && equal(*s, strv(n)); }       // class X(property)
        if (v.isObj() && v.o()->sub == 1) return ((ObjNative*)k.o())->name == subInfo(v.o())->cls->nat->name;
        Value t = typeOf(v);
        return t.isObj() && (t.o() == k.o() || (t.o()->type == OT::Native && ((ObjNative*)t.o())->name == n));
    }
    if (k.isObj() && k.o()->type == OT::Inst) { bool done = false; Value r = instanceOp(k, "__instancecheck__", v, done); if (done) return truthy(r); }     // int | str, typing objects
    fail("TypeError", "isinstance() arg 2 must be a type, a tuple of types, or a union");
}

bool VM::isSubclass(Value c, Value k) {
    if (k.isObj() && k.o()->type == OT::List && ((ObjList*)k.o())->tuple) {
        DepthGuard g(dataDepth);
        if (dataDepth > 100) fail("RecursionError", "issubclass(): tuples nested too deeply");
        for (Value x : Rooted<ValVec>(*this, ((ObjList*)k.o())->v)) if (isSubclass(c, x)) return true;
        return false;
    }
    if (k.isObj() && k.o() == objectClass) return true;
    auto nativeIs = [](ObjNative* a, ObjNative* b) { return a == b || a->name == b->name || (a->name == "bool" && b->name == "int"); };
    if (k.isObj() && k.o()->type == OT::Native && ((ObjNative*)k.o())->isType) {
        auto* kn = (ObjNative*)k.o();
        if (c.o()->type == OT::Native) return nativeIs((ObjNative*)c.o(), kn);
        auto* cc = (ObjClass*)c.o();
        if (Value* s = cc->lookup(str("__stands_for__")); s && equal(*s, strv(kn->name))) return true;
        return (cc->nat && nativeIs(cc->nat, kn)) || (kn->name == "type" && (cc->flags & ObjClass::F_ISMETA));
    }
    if (k.isObj() && k.o()->type == OT::Class) {
        if (c.o()->type == OT::Class && ((ObjClass*)c.o())->isSubclassOf((ObjClass*)k.o())) return true;
        if (((ObjClass*)k.o())->meta) { bool done = false; Value r = instanceOp(k, "__subclasscheck__", c, done); if (done) return truthy(r); }
        return false;
    }
    if (k.isObj() && k.o()->type == OT::Inst) { bool done = false; Value r = instanceOp(k, "__subclasscheck__", c, done); if (done) return truthy(r); }
    fail("TypeError", "issubclass() arg 2 must be a class, a tuple of classes, or a union");
}

Value VM::invokeBuiltinMethod(Value recv, ObjStr* name, int argc, Value* a, const KwArgs* kw, bool& found) {
    found = true;
    const std::string& m = name->s;
    recv = unbox(recv);
    checkCount(recv, name, argc, kw && !kw->empty());
    if (recv.isObj() && recv.o()->type == OT::Str) {
        const std::string& s = ((ObjStr*)recv.o())->s;
        if (Value r; strMethod(*this, recv, m, argc, a, kw, r)) return r;
        if (meq(m, "upper") || meq(m, "lower") || meq(m, "swapcase") || meq(m, "casefold")) {
            budget((int64_t)s.size() / 16);
            return text(meq(m, "upper") ? uni::upper(s) : meq(m, "lower") ? uni::lower(s) : meq(m, "swapcase") ? uni::swapcase(s) : uni::casefold(s));
        }
        if (meq(m, "strip") || meq(m, "lstrip") || meq(m, "rstrip")) {
            std::string chars = argc > 0 && !a[0].isNil() ? asStr(*this, a[0], m.c_str())->s : "";
            const bool l = m[0] != 'r', r = m[0] != 'l';
            if (chars.empty() && argc > 0 && !a[0].isNil()) return text(s);
            bool plain = true;
            for (const std::string* x : {&s, (const std::string*)&chars}) for (unsigned char c : *x) if (c > 127) plain = false;
            if (plain && !chars.empty()) return text(strip(s, chars, l, r));
            const auto v = uni::decode(s), cs = uni::decode(chars);
            size_t from = 0, to = v.size();
            auto in = [&](uint32_t c) { return cs.empty() ? uni::isSpace(c) : std::find(cs.begin(), cs.end(), c) != cs.end(); };
            if (l) while (from < to && in(v[from])) from++;
            if (r) while (to > from && in(v[to - 1])) to--;
            if (from == 0 && to == v.size()) return text(s);
            std::string t;
            for (size_t k = from; k < to; k++) uni::encode(t, v[k]);
            return text(t);
        }
        if (meq(m, "join")) {
            needArgs(*this, "join", argc, 1, 1);
            std::string out;
            Rooted<ValVec> items(*this, toVec(*this, a[0]));
            for (size_t i = 0; i < items.size(); i++) { if (i) out += s; if (items[i].isObj() && items[i].o()->type == OT::Str) out += ((ObjStr*)items[i].o())->s; else out += toStr(items[i]); if (out.size() > limits.maxString) error("String would be too long"); }
            return text(out);
        }
        if (meq(m, "replace")) {
            needArgs(*this, "replace", argc, 2, 3);
            const std::string& from = asStr(*this, a[0], "replace")->s; const std::string& to = asStr(*this, a[1], "replace")->s;
            if (from.empty()) {              // between all characters
                std::string r;
                int64_t left = argc > 2 ? sizeArg(a[2], "replace") : -1;
                if ((s.size() + 1) * (to.size() + 1) > limits.maxString * 2) error("String would be too long");
                for (size_t i = 0; i <= s.size(); i++) {
                    if ((i == s.size() || ((unsigned char)s[i] & 0xC0) != 0x80) && left != 0) { r += to; left--; }
                    if (i < s.size()) r += s[i];
                }
                return text(r);
            }
            std::string out; size_t st = 0, k; int64_t limit = argc > 2 ? sizeArg(a[2], "replace") : -1;
            while ((k = findIn(s, from, st)) != std::string::npos && limit != 0) { out.append(s, st, k - st).append(to); st = k + from.size(); limit--; if (out.size() > limits.maxString) error("String would be too long"); }
            return text(out + s.substr(st));
        }
        if (meq(m, "isdigit") || meq(m, "isnumeric") || meq(m, "isdecimal") || meq(m, "isalpha") || meq(m, "isspace") || meq(m, "isalnum")) {
            auto cps = uni::decode(s);
            bool ok = !cps.empty();
            for (uint32_t c : cps) {
                bool r = meq(m, "isalpha") ? uni::isAlpha(c) : meq(m, "isspace") ? uni::isSpace(c) : meq(m, "isalnum") ? (uni::isAlpha(c) || uni::isDecimal(c) || uni::isNumber(c)) : meq(m, "isdecimal") ? uni::isDecimal(c) : meq(m, "isdigit") ? uni::isDigit(c) : uni::isDecimal(c) || uni::isNumber(c);
                if (!r) { ok = false; break; }
            }
            return Value::boolean(ok);
        }
        if (meq(m, "isupper") || meq(m, "islower")) {
            bool cased = false, ok = true;
            for (uint32_t c : uni::decode(s)) {
                const bool up = uni::isUpper(c), lo = uni::isLower(c), ti = !up && (uni::flags(c) & uni::F_TITLE);
                if (up || lo) cased = true;
                if (ti || (meq(m, "isupper") ? lo : up)) { ok = false; break; }
            }
            return Value::boolean(ok && cased);
        }
        if (meq(m, "capitalize") || meq(m, "title")) {
            return text(meq(m, "title") ? uni::title(s) : uni::capitalize(s));
        }
        if (meq(m, "zfill") || meq(m, "ljust") || meq(m, "rjust") || meq(m, "center")) {
            int64_t w = intArg(a[0], m.c_str());
            char fill = meq(m, "zfill") ? '0' : (argc > 1 ? asStr(*this, a[1], m.c_str())->s[0] : ' ');
            int64_t n = length(recv);
            if (w <= n) return recv;
            if (w > (int64_t)limits.maxString) error("String too long");
            std::string pad((size_t)(w - n), fill);
            if (meq(m, "ljust")) return text(s + pad);
            return text(pad + s);
        }
        if (meq(m, "encode")) {
            // str.encode(encoding="utf-8", errors="strict") → bytes
            std::string enc = argc > 0 && !a[0].isNil() ? asStr(*this, a[0], "encode")->s : "utf-8", errors = argc > 1 && !a[1].isNil() ? asStr(*this, a[1], "encode")->s : "strict";
            if (Value e = kwarg(kw, "encoding"); !e.isNil()) enc = asStr(*this, e, "encode")->s;
            if (Value e = kwarg(kw, "errors"); !e.isNil()) errors = asStr(*this, e, "encode")->s;
            return bytes(encodeText(*this, recv, enc, errors));
        }
    }
    if (recv.isObj() && recv.o()->type == OT::List) {
        auto* l = (ObjList*)recv.o();
        auto& v = l->v;
        bool mut = !l->tuple;
        if (meq(m, "count")) { needArgs(*this, "count", argc, 1, 1); int64_t n = 0; for (size_t i = 0; i < v.size(); i++) if (equal(v[i], a[0])) n++; return Value::num((double)n); }
        if (meq(m, "index")) {
            needArgs(*this, "index", argc, 1, 3);
            int64_t st = argc > 1 ? intArg(a[1], "index") : 0, en = argc > 2 ? intArg(a[2], "index") : INT64_MAX, n = (int64_t)v.size();
            if (st < 0) st = std::max<int64_t>(0, st + n);
            if (en < 0) en += n;
            for (int64_t i = st; i < (int64_t)v.size() && i < en; i++) if (equal(v[i], a[0])) return Value::num((double)i);
            fail("ValueError", toStr(a[0], true) + " is not in list");
        }
        if (mut) {
            if (meq(m, "append")) { needArgs(*this, "append", argc, 1, 1); if (v.size() >= limits.maxCollection) error("List is too large"); v.push_back(a[0]); return Value::nil(); }
            if (meq(m, "extend")) { needArgs(*this, "extend", argc, 1, 1); Rooted<ValVec> items(*this, toVec(*this, a[0])); if (v.size() + items.size() > limits.maxCollection) error("List is too large"); v.insert(v.end(), items.begin(), items.end()); return Value::nil(); }
            if (meq(m, "insert")) {
                needArgs(*this, "insert", argc, 2, 2);
                int64_t i = intArg(a[0], "insert"), n = (int64_t)v.size();
                if (i < 0) i += n;
                i = std::max<int64_t>(0, std::min<int64_t>(n, i));
                v.insert(v.begin() + i, a[1]);
                return Value::nil();
            }
            if (meq(m, "pop")) {
                needArgs(*this, "pop", argc, 0, 1);
                if (v.empty()) fail("IndexError", "pop from empty list");
                int64_t i = argc > 0 ? intArg(a[0], "pop") : -1, n = (int64_t)v.size();
                if (i < 0) i += n;
                if (i < 0 || i >= n) fail("IndexError", "pop index out of range");
                Value r = v[i];
                v.erase(v.begin() + i);
                return r;
            }
            if (meq(m, "remove")) {
                needArgs(*this, "remove", argc, 1, 1);
                for (size_t i = 0; i < v.size(); i++) if (equal(v[i], a[0])) { if (i < v.size()) v.erase(v.begin() + i); return Value::nil(); }
                fail("ValueError", "list.remove(x): x not in list");
            }
            if (meq(m, "clear")) { needArgs(*this, "clear", argc, 0, 0); v.clear(); return Value::nil(); }
            if (meq(m, "reverse")) { needArgs(*this, "reverse", argc, 0, 0); std::reverse(v.begin(), v.end()); return Value::nil(); }
            if (meq(m, "sort")) {
                if (argc) fail("TypeError", "sort() takes no positional arguments");
                if (kw) for (auto& [k, x] : *kw) if (k->s != "key" && k->s != "reverse") fail("TypeError", "sort() got an unexpected keyword argument '" + k->s + "'");
                Rooted<ValVec> tmp(*this, std::move(v));        // empty while it is sorted: key() and __lt__ of the program do not see it half sorted
                l->v = ValVec();
                auto finish = [&] { const bool touched = !l->v.empty(); l->v = std::move((ValVec&)tmp); return touched; };
                try { sortValues(*this, tmp, kwarg(kw, "key"), truthy(kwarg(kw, "reverse"))); }
                catch (...) { finish(); throw; }
                if (finish()) fail("ValueError", "list modified during sort");
                return Value::nil();
            }
        }
        if (meq(m, "copy") && mut) { needArgs(*this, "copy", argc, 0, 0); return newList(*this, v, false); }
    }
    if (recv.isNum() || recv.isBool() || (recv.isObj() && recv.o()->type == OT::BigInt)) {
        const bool isInt = isIntLike(recv);
        if (isInt && meq(m, "bit_length")) return Value::num((double)bitLength(*this, recv));
        if (isInt && meq(m, "bit_count")) { int64_t n; bitLength(*this, recv, &n); return Value::num((double)n); }
        if (meq(m, "hex") && !isInt) { Value x = recv; return callValue(global("__float_hex"), 1, &x); }
        if (meq(m, "is_integer")) return Value::boolean(isInt || (std::isfinite(recv.n()) && recv.n() == std::floor(recv.n())));
        if (meq(m, "conjugate")) return recv;
        if (meq(m, "as_integer_ratio")) {
            Value num = recv, den = Value::num(1);
            if (!isInt) {
                if (!std::isfinite(recv.n())) fail("ValueError", "cannot convert NaN or infinity to integer ratio");
                int e; double f = std::frexp(recv.n(), &e);
                f = std::ldexp(f, 53); e -= 53;                 // recv == f * 2^e, f integral
                while (f != 0 && std::fmod(f, 2) == 0) { f /= 2; e++; }
                num = Value::num(f);
                if (f == 0) e = 0;
                Value p = binary(B_POW, Value::num(2), Value::num(std::abs(e)));
                if (e > 0) num = binary(B_MUL, num, p); else den = p;
            } else if (recv.isBool()) num = Value::num(recv.b());
            return newList(*this, {num, den}, true);
        }
        if (isInt && meq(m, "to_bytes")) {
            Value l = argc > 0 ? a[0] : kwarg(kw, "length"), bo = argc > 1 ? a[1] : kwarg(kw, "byteorder");
            int64_t n = l.isNil() ? 1 : intArg(l, "to_bytes");
            if (n < 0 || n > 65536) fail("ValueError", "to_bytes(): bad length");
            bool sgn = truthy(kwarg(kw, "signed"));
            Value x = recv.isBool() ? Value::num(recv.b()) : recv;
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
    if (recv.isObj() && (recv.o()->type == OT::Lazy || recv.o()->type == OT::Iter) && (meq(m, "__next__") || meq(m, "__iter__") || meq(m, "__await__") || meq(m, "send") || meq(m, "throw") || meq(m, "close"))) {
        const bool agen = recv.o()->type == OT::Lazy && ((ObjLazy*)recv.o())->kind == ObjLazy::AGen;
        if (agen || (recv.o()->type == OT::Iter && ((ObjIter*)recv.o())->src.isObj() && ((ObjIter*)recv.o())->src.o()->type == OT::Gen)) {
            // the awaitable of an async generator step, or coroutine.__await__()
            if (meq(m, "close")) return Value::nil();
            if (meq(m, "__await__")) return recv;
            if (meq(m, "send") || meq(m, "throw")) {
                needArgs(*this, m.c_str(), argc, 1, 3);
                Value exc = a[0], x;
                if (meq(m, "throw") && exc.isObj() && exc.o()->type == OT::Class) exc = callValue(exc, 0, nullptr);
                ObjIter tmp(recv);
                if (!resumeIter(recv.o()->type == OT::Iter ? (ObjIter*)recv.o() : &tmp, x, meq(m, "send") ? a[0] : Value::nil(), meq(m, "throw") ? &exc : nullptr)) stopIteration(x);
                return x;
            }
        } else if (!meq(m, "__next__") && !meq(m, "__iter__")) { found = false; return Value::nil(); }
        if (meq(m, "__iter__")) return recv;
        Value x = Value::nil();
        ObjIter tmp(recv);
        if (!iterNext(recv.o()->type == OT::Iter ? (ObjIter*)recv.o() : &tmp, x)) stopIteration(x);
        return x;
    }
    if (recv.isObj() && recv.o()->type == OT::Gen) {
        if (Value r; genMethod((ObjGen*)recv.o(), m, argc, a, r)) return r;
    }
    if (recv.isObj() && recv.o()->type == OT::Bytes) {
        const std::string& d = ((ObjBytes*)recv.o())->data;
        if (meq(m, "decode")) {
            std::string enc = argc > 0 && !a[0].isNil() ? asStr(*this, a[0], "decode")->s : "utf-8", errors = argc > 1 && !a[1].isNil() ? asStr(*this, a[1], "decode")->s : "strict";
            if (Value e = kwarg(kw, "encoding"); !e.isNil()) enc = asStr(*this, e, "decode")->s;
            if (Value e = kwarg(kw, "errors"); !e.isNil()) errors = asStr(*this, e, "decode")->s;
            return text(decodeText(*this, recv, enc, errors));
        }
        if (meq(m, "hex")) {
            std::string r, sep = !argc ? "" : is(a[0], OT::Bytes) ? arg<ObjBytes>(a[0])->data : asStr(*this, a[0], "hex")->s;
            if (argc && sep.size() != 1) fail("ValueError", (unsigned char)(sep.empty() ? 0 : sep[0]) > 127 ? "sep must be ASCII." : "sep must be length 1.");
            const int64_t each = argc > 1 ? intArg(a[1], "hex") : 1, n = (int64_t)d.size();
            for (int64_t i = 0; i < n; i++) {
                if (i && !sep.empty() && each && (each > 0 ? (n - i) % each : i % -each) == 0) r += sep;
                r += "0123456789abcdef"[(unsigned char)d[(size_t)i] >> 4];
                r += "0123456789abcdef"[d[(size_t)i] & 15];
            } return text(r); }
        const bool isMut = ((ObjBytes*)recv.o())->mut;
        auto same = [&](std::string t) { Value r = bytes(std::move(t)); ((ObjBytes*)r.o())->mut = isMut; return r; };
        if (meq(m, "join")) {
            std::string out;
            for (auto& x : Rooted<ValVec>(*this, toVec(*this, a[0]))) {
                if (x.isObj() && x.o()->type == OT::Inst) x = asBytes(x);
                if (!x.isObj() || x.o()->type != OT::Bytes) fail("TypeError", "sequence item: expected a bytes-like object, " + std::string(typeName(x)) + " found");
                out += ((ObjBytes*)x.o())->data;
                out += d;
                if (out.size() > limits.maxString) error("bytes object too large");
            }
            if (!out.empty()) out.resize(out.size() - d.size());
            return same(out);
        }
        Value r;
        if (bytesMethod((ObjBytes*)recv.o(), m, argc, a, kw, r)) return r;
        found = false;
        return Value::nil();
    }
    if (recv.isObj() && recv.o()->type == OT::Vec) {
        auto* w = (ObjVec*)recv.o();
        auto other = [&](int i) -> ObjVec* {
            if (i >= argc || !a[i].isObj() || a[i].o()->type != OT::Vec) fail("TypeError", "Vec3." + m + "(): expected Vec3");
            return (ObjVec*)a[i].o();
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
    if (recv.isObj() && recv.o()->type == OT::View) {
        Value r;
        if (viewMethod((ObjView*)recv.o(), m, argc, a, r)) return r;
        found = false;
        return Value::nil();
    }
    if (recv.isObj() && recv.o()->type == OT::Range && (meq(m, "index") || meq(m, "count"))) {
        needArgs(*this, m.c_str(), argc, 1, 1);
        auto* r = (ObjRange*)recv.o();
        const bool in = contains(recv, a[0]);
        if (meq(m, "count")) return Value::num(in ? 1 : 0);
        if (!in) fail("ValueError", toStr(a[0], true) + " is not in range");
        return Value::num((a[0].n() - r->start) / r->step);
    }
    if (recv.isObj() && recv.o()->type == OT::Dict && ((ObjDict*)recv.o())->isSet) {
        auto* d = (ObjDict*)recv.o();
        if (d->frozen && (meq(m, "add") || meq(m, "remove") || meq(m, "discard") || meq(m, "pop") || meq(m, "clear") || (m.size() >= 6 && m.compare(m.size() - 6, 6, "update") == 0)))
            fail("AttributeError", "'frozenset' object has no attribute '" + m + "'");
        if (meq(m, "copy") && d->frozen) return recv;
        /** An argument that is a set stands for the frozenset with the same items: {frozenset([1])}.remove({1}) */
        auto item = [&](Value x) {
            if (!is(x, OT::Dict) || !((ObjDict*)x.o())->isSet || ((ObjDict*)x.o())->frozen || (x.o()->sub == 1 && subInfo(x.o())->cls->lookup(str("__hash__")))) return x;
            ObjDict* f = dict(); f->isSet = f->frozen = true; f->copyFrom((ObjDict*)x.o()); f->isSet = f->frozen = true;
            return Value::obj(f);
        };
        auto other = [&](int i) {
            if (i >= argc) fail("TypeError", m + "(): missing argument");
            ObjDict* o = dict(); o->isSet = true;
            roots.push_back(Value::obj(o));
            const Rooted<ValVec> items(*this, toVec(*this, a[i]));
            for (auto& x : items) setAdd(*this, o, x);
            roots.pop_back();
            return o;
        };
        auto result = [&](auto keep) {
            ObjDict* r = dict(); r->isSet = true; r->frozen = d->frozen;
            const Rooted<ValVec> ks(*this, d->keys());            // __eq__ of an item may change the set
            for (auto& k : ks) if (keep(k)) r->set(k, Value::nil());
            return r;
        };
        const RootScope scope(*this);
        if (meq(m, "add")) { needArgs(*this, "add", argc, 1, 1); setAdd(*this, d, a[0]); return Value::nil(); }
        if (meq(m, "remove")) { needArgs(*this, "remove", argc, 1, 1); if (!d->erase(item(a[0]))) failKey(a[0], "Item not found: " + toStr(a[0], true) + " in set"); return Value::nil(); }
        if (meq(m, "discard")) { needArgs(*this, "discard", argc, 1, 1); d->erase(item(a[0])); return Value::nil(); }
        if (meq(m, "has")) return Value::boolean(argc && d->find(a[0]) != nullptr);
        if (meq(m, "pop")) { needArgs(*this, "pop", argc, 0, 0); if (d->empty()) fail("KeyError", "pop from an empty set"); Value k = d->rawKey(d->rawSize() - 1); d->erase(k); return k; }
        if (meq(m, "clear")) { needArgs(*this, "clear", argc, 0, 0); d->clear(); return Value::nil(); }
        if (meq(m, "copy")) { needArgs(*this, "copy", argc, 0, 0); ObjDict* c = dict(); c->isSet = true; c->copyFrom(d); return Value::obj(c); }
        if (meq(m, "update")) { for (int i = 0; i < argc; i++) { const Rooted<ValVec> items(*this, toVec(*this, a[i])); for (auto& x : items) setAdd(*this, d, x); } return Value::nil(); }
        if (meq(m, "union") || meq(m, "intersection") || meq(m, "difference")) {
            ObjDict* r = result([](Value) { return true; });
            roots.push_back(Value::obj(r));
            for (int i = 0; i < argc; i++) {
                ObjDict* o = other(i);
                roots.push_back(Value::obj(o));
                const Rooted<ValVec> ks(*this, m[0] == 'u' ? o->keys() : r->keys());
                if (m[0] == 'u') { for (auto& k : ks) r->set(k, Value::nil()); continue; }
                for (auto& k : ks) if ((o->find(k) != nullptr) == (m[0] == 'd')) r->erase(k);
            }
            return Value::obj(r);
        }
        if (meq(m, "symmetric_difference")) { needArgs(*this, "symmetric_difference", argc, 1, 1); ObjDict* o = other(0); roots.push_back(Value::obj(o)); bool fz = d->frozen; Value r = binary(B_XOR, recv, Value::obj(o)); ((ObjDict*)r.o())->frozen = fz; return r; }
        if (meq(m, "intersection_update") || meq(m, "difference_update") || meq(m, "symmetric_difference_update")) {
            if (m[0] == 's') needArgs(*this, "symmetric_difference_update", argc, 1, 1);
            Value r = recv;
            for (int i = 0; i < argc; i++) {
                const Value o = Value::obj(other(i));
                roots.push_back(o); roots.push_back(r);
                r = binary(m[0] == 'i' ? B_AND : m[0] == 'd' ? B_SUB : B_XOR, r, o);
            }
            if (argc) { roots.push_back(r); const Rooted<ValVec> ks(*this, ((ObjDict*)r.o())->keys()); d->clear(); for (auto& k : ks) d->set(k, Value::nil()); }
            return Value::nil();
        }
        if (meq(m, "issubset") || meq(m, "issuperset") || meq(m, "isdisjoint")) {
            needArgs(*this, m.c_str(), argc, 1, 1);
            ObjDict* o = other(0);
            roots.push_back(Value::obj(o));
            const bool sub = m[2] == 's' && m[4] == 'b', none = m[2] == 'd';
            const Rooted<ValVec> ks(*this, sub ? d->keys() : o->keys());
            for (auto& k : ks) if (((sub ? o : d)->find(k) != nullptr) == none) return Value::boolean(false);
            return Value::boolean(true);
        }
        found = false;
        return Value::nil();
    }
    if (recv.isObj() && recv.o()->type == OT::Dict) {
        auto* d = (ObjDict*)recv.o();
        if (kw && !kw->empty() && meq(m, "get") && argc == 1) fail("TypeError", "dict.get() takes no keyword arguments");
        if (argc == 0 && (meq(m, "get") || meq(m, "pop") || meq(m, "setdefault"))) fail("TypeError", m + " expected at least 1 argument, got 0");
        if (d->owner && (meq(m, "pop") || meq(m, "get") || meq(m, "setdefault")) && a[0].isObj() && a[0].o()->type == OT::Str) a[0] = Value::obj(intern(arg<ObjStr>(a[0])));
        if (d->frozen && (meq(m, "pop") || meq(m, "popitem") || meq(m, "setdefault") || meq(m, "update") || meq(m, "clear"))) fail("TypeError", "this mapping is read-only (the __dict__ of a class: use setattr)");
        if (meq(m, "popitem")) {
            needArgs(*this, "popitem", argc, 0, 0);
            if (d->empty()) fail("KeyError", "popitem(): dictionary is empty");
            Value k = d->rawKey(d->rawSize() - 1), v = d->rawVal(d->rawSize() - 1);
            d->erase(k);
            return newList(*this, {k, v}, true);
        }
        if (meq(m, "get")) { needArgs(*this, "get", argc, 1, 2); Value* v = d->find(a[0]); return v ? *v : (argc > 1 ? a[1] : Value::nil()); }
        if (meq(m, "keys")) { needArgs(*this, "keys", argc, 0, 0); return Value::obj(alloc<ObjView>(ObjView::Keys, d)); }
        if (meq(m, "values")) { needArgs(*this, "values", argc, 0, 0); return Value::obj(alloc<ObjView>(ObjView::Values, d)); }
        if (meq(m, "items")) { needArgs(*this, "items", argc, 0, 0); return Value::obj(alloc<ObjView>(ObjView::Items, d)); }
        if (meq(m, "pop")) {
            Value* v = d->find(a[0]);
            if (!v) { if (argc > 1) return a[1]; failKey(a[0], "Key not found: " + toStr(a[0], true)); }
            Value r = *v; d->erase(a[0]); return r;
        }
        if (meq(m, "setdefault")) { needArgs(*this, "setdefault", argc, 1, 2); Value* v = d->find(a[0]); if (v) return *v; Value def = argc > 1 ? a[1] : Value::nil(); d->set(a[0], def); return def; }
        if (meq(m, "update")) {
            needArgs(*this, "update", argc, 0, 1);
            if (argc > 0) { if (!a[0].isObj() || a[0].o()->type != OT::Dict || arg<ObjDict>(a[0])->isSet) { a[0] = callValue(Value::obj(typeObjs["dict"]), 1, a); } auto* o = arg<ObjDict>(a[0]); const ValVec ks = o->keys(), vs = o->vals(); for (size_t i = 0; i < ks.size(); i++) d->set(ks[i], vs[i]); if (d->size() > limits.maxCollection) error("Dict is too large"); }
            if (kw) for (auto& [k, v] : *kw) d->set(Value::obj(k), v);
            return Value::nil();
        }
        if (meq(m, "clear")) { needArgs(*this, "clear", argc, 0, 0); d->clear(); return Value::nil(); }
        if (meq(m, "copy")) { needArgs(*this, "copy", argc, 0, 0); ObjDict* c = dict(); c->copyFrom(d); return Value::obj(c); }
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
        {"bytes", {"capitalize", "center", "count", "decode", "endswith", "expandtabs", "find", "fromhex", "hex", "index", "isalnum", "isalpha", "isascii", "isdigit", "islower", "isspace", "istitle", "isupper", "join", "ljust", "lower", "lstrip", "maketrans", "partition", "removeprefix", "removesuffix",
                   "replace", "rfind", "rindex", "rjust", "rpartition", "rsplit", "rstrip", "split", "splitlines", "startswith", "strip", "swapcase", "title", "translate", "upper", "zfill", "__len__", "__iter__", "__getitem__", "__contains__"}},
        {"bytearray", {"append", "capitalize", "center", "clear", "copy", "count", "decode", "endswith", "expandtabs", "extend", "find", "fromhex", "hex", "index", "insert", "isalnum", "isalpha", "isascii", "isdigit", "islower", "isspace", "istitle", "isupper", "join", "ljust", "lower", "lstrip", "maketrans",
                       "partition", "pop", "remove", "removeprefix", "removesuffix", "replace", "reverse", "rfind", "rindex", "rjust", "rpartition", "rsplit", "rstrip", "split", "splitlines", "startswith", "strip", "swapcase", "title", "translate", "upper", "zfill", "__len__", "__iter__", "__getitem__", "__setitem__", "__contains__"}},
        {"generator", {"close", "send", "throw", "__iter__", "__next__", "gi_running", "gi_frame"}}, {"coroutine", {"close", "send", "throw", "__await__", "cr_running", "cr_frame"}},
        {"async_generator", {"aclose", "asend", "athrow", "__aiter__", "__anext__"}},
        {"dict_keys", {"isdisjoint", "mapping", "__len__", "__iter__", "__contains__"}}, {"dict_values", {"mapping", "__len__", "__iter__", "__contains__"}}, {"dict_items", {"isdisjoint", "mapping", "__len__", "__iter__", "__contains__"}},
        {"range", {"count", "index", "__len__", "__iter__", "__getitem__", "__contains__", "__reversed__"}},
        {"int", {"as_integer_ratio", "bit_count", "bit_length", "conjugate", "denominator", "from_bytes", "imag", "is_integer", "numerator", "real", "to_bytes"}}, {"bool", {"as_integer_ratio", "bit_count", "bit_length", "conjugate", "denominator", "from_bytes", "imag", "is_integer", "numerator", "real", "to_bytes"}}, {"float", {"as_integer_ratio", "conjugate", "fromhex", "hex", "imag", "is_integer", "real"}},
        {"map", {"__iter__", "__next__"}}, {"filter", {"__iter__", "__next__"}}, {"zip", {"__iter__", "__next__"}}, {"enumerate", {"__iter__", "__next__"}}, {"object", {"__iter__", "__next__"}},
    };
    static const std::vector<std::string> none, iterator = {"__iter__", "__length_hint__", "__next__", "__setstate__"};
    auto it = names.find(type);
    if (it == names.end() && type.size() > 8 && type.compare(type.size() - 8, 8, "iterator") == 0) return iterator;
    return it == names.end() ? none : it->second;
}
bool builtinHas(const std::string& type, const std::string& n) {
    static const std::set<std::string> common = {"__class__", "__str__", "__repr__", "__eq__", "__ne__", "__doc__"};
    if (common.count(n)) return true;
    if (n == "__hash__") return type != "list" && type != "dict" && type != "set" && type != "bytearray";
    static std::unordered_map<std::string, std::unordered_map<std::string, bool>> none;
    auto& v = builtinNames(type);
    return std::find(v.begin(), v.end(), n) != v.end();
}

/** Methods every object has: object.__setattr__(x, name, value), object.__new__(cls), super().__repr__() … */
void VM::installObject() {
    auto m = [&](const char* n, NativeFn f) { objectClass->define(str(n), Value::obj(alloc<ObjNative>(n, std::move(f)))); };
    m("__setattr__", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "__setattr__", argc, 3, 3); vm.setAttrRaw(a[0], vm.intern(asStr(vm, a[1], "__setattr__")), a[2]); return Value::nil(); });
    m("__getattribute__", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "__getattribute__", argc, 2, 2); ObjStr* n = vm.intern(asStr(vm, a[1], "__getattribute__")); vm.skipGetattr = true; return vm.getAttrRaw(a[0], n); });
    m("__delattr__", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "__delattr__", argc, 2, 2);
        ObjStr* n = vm.intern(asStr(vm, a[1], "__delattr__"));
        if (a[0].isObj() && a[0].o()->type == OT::Inst) vm.delAttrRaw(a[0], n);
        else if (a[0].isObj() && a[0].o()->sub == 1 && subInfo(a[0].o())->attrs && subInfo(a[0].o())->attrs->fields.erase(n)) {}
        else vm.fail("AttributeError", "no attribute '" + n->s + "'");
        return Value::nil();
    });
    m("__eq__", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "__eq__", argc, 2, 2); return a[0].isObj() && a[1].isObj() && a[0].o() == a[1].o() ? Value::boolean(true) : vm.notImplemented; });
    m("__ne__", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "__ne__", argc, 2, 2); return Value::boolean(!vm.equal(a[0], a[1])); });
    m("__hash__", [](VM&, int, Value* a, const KwArgs*) { return Value::num((double)((uintptr_t)a[0].o() >> 4)); });
    for (const char* n : {"__lt__", "__le__", "__gt__", "__ge__", "__subclasshook__"}) m(n, [](VM& vm, int, Value*, const KwArgs*) { return vm.notImplemented; });
    auto repr = [](VM& vm, int, Value* a, const KwArgs*) {
        if (!a[0].isObj() || a[0].o()->type != OT::Inst) return vm.text(vm.toStr(a[0], true));
        auto* c = arg<ObjInst>(a[0])->cls;
        return vm.text("<" + (c->module ? c->module->s + "." : "") + c->qualname()->s + " object>");
    };
    m("__repr__", repr);
    m("__str__", [](VM& vm, int, Value* a, const KwArgs*) { return vm.text(vm.toStr(a[0], true)); });
    m("__format__", [](VM& vm, int, Value* a, const KwArgs*) { return vm.text(vm.toStr(a[0])); });
    m("__init__", [](VM&, int, Value*, const KwArgs*) { return Value::nil(); });
    for (const char* n : {"__reduce__", "__reduce_ex__", "__getstate__"})          // copy and pickle: written in VX
        m(n, [n](VM& vm, int argc, Value* a, const KwArgs* kw) { return vm.callValue(vm.getAttr(vm.importModule(vm.str("copyreg")), vm.str(std::string("_object") + n)), argc, a, kw); });
    m("__sizeof__", [](VM&, int, Value*, const KwArgs*) { return Value::num(56); });
    m("__dir__", [](VM& vm, int, Value* a, const KwArgs*) { return vm.callValue(vm.global("dir"), 1, a); });
    m("__init_subclass__", [](VM&, int, Value*, const KwArgs*) { return Value::nil(); });
    objectClass->define(str("__new__"), Value::obj(alloc<ObjDesc>(ObjDesc::Static, Value::obj(alloc<ObjNative>("__new__", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 1 || !a[0].isObj() || a[0].o()->type != OT::Class) vm.fail("TypeError", "object.__new__(X): X is not a type object");
        auto* c = arg<ObjClass>(a[0]);
        if (c->nat) vm.fail("TypeError", "object.__new__(" + c->name->s + ") is not safe, use " + c->nat->name + ".__new__()");
        return Value::obj(vm.newInst(c));
    })))));
}

/** The float a math function works with. */
static double realArg(VM& vm, const Value& v, const char*) {
    if (v.isNum()) [[likely]] return v.n();
    if (v.isBool()) return v.b();
    if (is(v, OT::BigInt)) {
        const double d = bigToDouble(v);
        if (!std::isfinite(d)) vm.fail("OverflowError", "int too large to convert to float");
        return d;
    }
    if (vm.opClass(v)) for (const char* n : {"__float__", "__index__"}) {
        bool done = false;
        Value r = vm.instanceOp(v, n, Value::nil(), done);
        if (done) return vm.numArg(r, "float");
    }
    if (is(v, OT::NumBox)) return vm.numArg(v, "float");
    vm.fail("TypeError", std::string("must be real number, not ") + vm.typeName(v));
}

void VM::builtins() {
    auto def = [this](const char* n, NativeFn f) { defineNative(n, std::move(f)); };

    def("print", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        std::string out;
        if (kw) for (auto& [k, v] : *kw) {
            if (k->s == "file" || k->s == "flush") continue;
            if (k->s != "sep" && k->s != "end") vm.fail("TypeError", "print() got an unexpected keyword argument '" + k->s + "'");
            if (!v.isNil() && !(v.isObj() && v.o()->type == OT::Str)) vm.fail("TypeError", k->s + " must be None or a string, not " + vm.typeName(v));
        }
        Value sep = kwarg(kw, "sep");
        std::string s = sep.isNil() ? " " : vm.toStr(sep);
        for (int i = 0; i < argc; i++) { if (i) out += s; out += vm.toStr(a[i]); }
        Value end = kwarg(kw, "end");
        if (Value file = kwarg(kw, "file"); !file.isNil()) {
            Value s2 = vm.text(out + (end.isNil() ? "\n" : vm.toStr(end)));
            vm.callValue(vm.getAttr(file, vm.str("write")), 1, &s2);
            if (vm.truthy(kwarg(kw, "flush"))) vm.callValue(vm.getAttr(file, vm.str("flush")), 0, nullptr);
            return Value::nil();
        }
        if (!vm.stdoutObj.isNil()) {            // sys.stdout was replaced (contextlib.redirect_stdout)
            Value s2 = vm.text(out + (end.isNil() ? "\n" : vm.toStr(end)));
            vm.callValue(vm.getAttr(vm.stdoutObj, vm.str("write")), 1, &s2);
            if (vm.truthy(kwarg(kw, "flush"))) vm.callValue(vm.getAttr(vm.stdoutObj, vm.str("flush")), 0, nullptr);
            return Value::nil();
        }
        if (vm.writeRaw) { vm.writeRaw(out + (end.isNil() ? "\n" : vm.toStr(end)), false); if (vm.truthy(kwarg(kw, "flush"))) vm.emitText("", false, true); return Value::nil(); }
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
        for (int i = 0; i < argc; i++) {        // numbers beyond ±2^51: exact integers, in VX
            if (vm.opClass(a[i])) { bool done = false; Value r = vm.instanceOp(a[i], "__index__", Value::nil(), done); if (done) a[i] = r; }
            if (is(a[i], OT::BigInt)) return vm.callValue(*vm.lazyGlobal(vm.str("_big_range")), argc, a);
        }
        if (argc == 1) en = (double)vm.intArg(a[0], "range");
        else { st = (double)vm.intArg(a[0], "range"); en = (double)vm.intArg(a[1], "range"); if (argc == 3) step = (double)vm.intArg(a[2], "range"); }
        if (step == 0) vm.fail("ValueError", "range() arg 3 must not be zero");
        return Value::obj(vm.alloc<ObjRange>(st, en, step));
    });
    def("int", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (kw) for (auto& [k, v] : *kw) {
            if (k->s != "base") vm.fail("TypeError", "int() got an unexpected keyword argument '" + k->s + "'");
            if (!argc) vm.fail("TypeError", "int() missing string argument");
        }
        if (argc == 0) return Value::num(0);
        if (argc > 1 && !is(unbox(a[0]), OT::Str) && !is(unbox(a[0]), OT::Bytes)) {
            const int64_t base = is(a[1], OT::BigInt) ? -1 : vm.intArg(a[1], "int");
            if (base != 0 && (base < 2 || base > 36)) vm.fail("ValueError", "int() base must be >= 2 and <= 36, or 0");
            vm.fail("TypeError", "int() can't convert non-string with explicit base");
        }
        if (is(a[0], OT::Inst) && vm.opClass(a[0])->lookup(vm.str("__buffer__"))) a[0] = vm.asBytes(a[0]);
        if (a[0].isObj() && a[0].o()->type == OT::Bytes) { Value t[2] = {vm.text(arg<ObjBytes>(a[0])->data), argc > 1 ? a[1] : Value::nil()}; return vm.callValue(vm.global("int"), std::min(argc, 2), t, kw); }
        Value ascii[2] = {a[0], argc > 1 ? a[1] : Value::nil()};
        if (asciiDigits(vm, a[0], ascii[0])) a = ascii;
        Value withBase[2] = {a[0], kwarg(kw, "base")};
        if (argc == 1 && !withBase[1].isNil()) { a = withBase; argc = 2; }
        if (a[0].isObj() && a[0].o()->type == OT::Str) {
                        Value r;
            if (argc > 1) {
                int64_t base = is(a[1], OT::BigInt) ? -1 : vm.intArg(a[1], "int");
                if (base != 0 && (base < 2 || base > 36)) vm.fail("ValueError", "int() base must be >= 2 and <= 36, or 0");
                if (parseInt(vm, arg<ObjStr>(a[0])->s, (int)base, r)) return r;
                vm.fail("ValueError", "invalid literal for int() with base " + std::to_string(base) + ": " + vm.toStr(a[0], true));
            }
            if (parseInt(vm, arg<ObjStr>(a[0])->s, 10, r)) return r;
            vm.fail("ValueError", "invalid literal for int() with base 10: " + vm.toStr(a[0], true));
        }
        if (a[0].isObj() && a[0].o()->type == OT::BigInt) return a[0];
        if (vm.opClass(a[0])) for (const char* n : {"__int__", "__index__", "__trunc__"}) { bool done = false; Value r = vm.instanceOp(a[0], n, Value::nil(), done);
            if (!done) continue;
            const Value plain = unbox(r);
            if (plain.isBool()) return Value::num(plain.b());
            if (!(plain.isNum() && !plain.fl()) && !is(plain, OT::BigInt)) vm.fail("TypeError", std::string(n) + " returned non-int (type " + (r.isNil() ? "NoneType" : vm.typeName(r)) + ")");
            return plain;
        }
        a[0] = unbox(a[0]);
        if (a[0].isObj() && a[0].o()->type == OT::BigInt) return a[0];
        if (!a[0].isNum() && !a[0].isBool()) vm.fail("TypeError", std::string("int() argument must be a string, a bytes-like object or a real number, not '") + (a[0].isNil() ? "NoneType" : vm.typeName(a[0])) + "'");
        double d = vm.numArg(a[0], "int");
        if (std::isnan(d)) vm.fail("ValueError", "cannot convert float NaN to integer");
        if (std::isinf(d)) vm.fail("OverflowError", "cannot convert float infinity to integer");
        d = std::trunc(d);
        if (std::fabs(d) >= INT_LIMIT) return intOf(vm, d);
        return Value::num(d);
    });
    def("float", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc == 0) return Value::fnum(0);
        if (is(a[0], OT::Bytes)) { Value t = vm.text(arg<ObjBytes>(a[0])->data); return vm.callValue(vm.global("float"), 1, &t); }
        Value ascii;
        if (asciiDigits(vm, a[0], ascii)) a = &ascii;
        if (a[0].isObj() && a[0].o()->type == OT::Str) {
            std::string s;
            auto& src = arg<ObjStr>(a[0])->s;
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
        if (a[0].isObj() && a[0].o()->type == OT::Bytes) { Value t = vm.text(arg<ObjBytes>(a[0])->data); return vm.callValue(vm.global("float"), 1, &t); }
        if (vm.opClass(a[0])) for (const char* n : {"__float__", "__index__"}) { bool done = false; Value r = vm.instanceOp(a[0], n, Value::nil(), done); if (done) return Value::fnum(vm.numArg(r, "float")); }
        if (a[0].isObj() && a[0].o()->type == OT::BigInt) {
            const double d = bigToDouble(a[0]);
            if (std::isinf(d)) vm.fail("OverflowError", "int too large to convert to float");
            return Value::fnum(d);
        }
        return Value::fnum(vm.numArg(a[0], "float"));
    });
    def("str", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (kw) for (auto& [k, v] : *kw) if (k->s != "encoding" && k->s != "errors" && k->s != "object") vm.fail("TypeError", "str() got an unexpected keyword argument '" + k->s + "'");
        if (argc == 0) return vm.text("");
        if (argc > 1 || (kw && !kw->empty())) {         // str(b"…", "utf-8")
            if (a[0].isObj() && a[0].o()->type == OT::Inst) a[0] = vm.asBytes(a[0]);
            if (!a[0].isObj() || a[0].o()->type != OT::Bytes) vm.fail("TypeError", "decoding to str: need a bytes-like object, " + std::string(vm.typeName(a[0])) + " found");
            bool f;
            return vm.invokeBuiltinMethod(a[0], vm.str("decode"), argc - 1, a + 1, kw, f);
        }
        if (a[0].isObj() && a[0].o()->type == OT::Str && !a[0].o()->sub) return a[0];
        return vm.text(vm.toStr(a[0]));
    });
    def("format", [](VM& vm, int argc, Value* a, const KwArgs*) {
        std::string spec = argc > 1 ? asStr(vm, a[1], "format")->s : "";
        if (spec.empty() && !vm.opClass(a[0])) return vm.text(vm.toStr(a[0]));
        return vm.text(formatSpec(vm, a[0], spec));
    });
    def("repr", [](VM& vm, int, Value* a, const KwArgs*) { return vm.text(vm.toStr(a[0], true)); });
    def("bool", [](VM& vm, int argc, Value* a, const KwArgs*) { return Value::boolean(argc > 0 && vm.truthy(a[0])); });
    def("abs", [](VM& vm, int, Value* a, const KwArgs*) {
        if (vm.opClass(a[0])) { bool done = false; Value r = vm.instanceOp(a[0], "__abs__", Value::nil(), done); if (done) return r; }
        a[0] = unbox(a[0]);
        if (a[0].isObj() && a[0].o()->type == OT::BigInt) return arg<ObjBigInt>(a[0])->neg ? vm.binary(B_SUB, Value::num(0), a[0]) : a[0];
        return Value::numf(std::fabs(vm.numArg(a[0], "abs")), a[0].fl());
    });
    auto minmax = [](bool isMax) {
        return [isMax](VM& vm, int argc, Value* a, const KwArgs* kw) {
            if (kw) for (const auto& kv : *kw) {
                const std::string& k = kv.first->s;
                if (k != "key" && k != "default") vm.fail("TypeError", std::string(isMax ? "max" : "min") + "() got an unexpected keyword argument '" + k + "'");
                if (k == "default" && argc > 1) vm.fail("TypeError", std::string("Cannot specify a default for ") + (isMax ? "max" : "min") + "() with multiple positional arguments");
            }
            Rooted<ValVec> v(vm, argc == 1 ? toVec(vm, a[0]) : ValVec(a, a + argc));
            if (v.empty()) { Value d = kwarg(kw, "default"); if (kw) for (auto& kv : *kw) if (kv.first->s == "default") return d; vm.fail("ValueError", isMax ? "max() iterable argument is empty" : "min() iterable argument is empty"); }
            Value key = kwarg(kw, "key");
            Value best = v[0];
            Value bk = key.isNil() ? best : vm.callValue(key, 1, &best);
            for (size_t i = 1; i < v.size(); i++) {
                Value k = key.isNil() ? v[i] : vm.callValue(key, 1, &v[i]);
                const bool better = k.isNum() && bk.isNum() ? (isMax ? k.n() > bk.n() : k.n() < bk.n()) : vm.richCompare(isMax ? C_GT : C_LT, k, bk);
                if (better) { best = v[i]; bk = k; }
            }
            return best;
        };
    };
    def("min", minmax(false));
    def("max", minmax(true));
    def("sum", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        Value acc = argc > 1 ? a[1] : Value::num(0);
        if (kw) for (auto& [k, v] : *kw) if (k->s == "start") acc = v;
        const Rooted<ValVec> v(vm, toVec(vm, a[0]));
        size_t i = 0;
        if (acc.isNum()) {
            while (i < v.size() && !acc.fl() && v[i].isNum() && !v[i].fl() && acc.isNum()) acc = vm.binary(B_ADD, acc, v[i++]);
            if (acc.isNum() && i < v.size() && v[i].isNum() && (acc.fl() || v[i].fl())) {        // floats: compensated summation, the same result as CPython 3.12+
                double s = acc.n(), c = 0;
                for (; i < v.size() && v[i].isNum(); i++) {
                    const double x = v[i].n(), t = s + x;
                    if (v[i].fl()) c += std::fabs(s) >= std::fabs(x) ? (s - t) + x : (x - t) + s;
                    s = t;
                }
                acc = Value::fnum(c != 0 && std::isfinite(c) ? s + c : s);
            }
        }
        if (acc.isObj() && acc.o()->type == OT::Str) vm.fail("TypeError", "sum() can't sum strings [use ''.join(seq) instead]");
        if (acc.isObj() && acc.o()->type == OT::Bytes) vm.fail("TypeError", ((ObjBytes*)acc.o())->mut ? "sum() can't sum bytearray [use b''.join(seq) instead]" : "sum() can't sum bytes [use b''.join(seq) instead]");
        for (; i < v.size(); i++) {
            if (is(v[i], OT::Str) && !v[i].o()->sub && (acc.isNum() || acc.isBool())) vm.fail("TypeError", std::string("unsupported operand type(s) for +: '") + vm.typeName(acc) + "' and 'str'");
            acc = vm.binary(B_ADD, acc, v[i]);
        }
        return acc;
    });
    def("round", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (a[0].isObj() && a[0].o()->type == OT::BigInt && (argc < 2 || a[1].isNil() || vm.intArg(a[1], "round") >= 0)) return a[0];   // exact int stays exact
        if (vm.opClass(a[0])) { bool done = false; Value r = vm.instanceOp(a[0], "__round__", argc > 1 ? a[1] : Value::nil(), done); if (done) return r; }
        a[0] = unbox(a[0]);
        const bool whole = a[0].isInt() || a[0].isBool() || (a[0].isObj() && a[0].o()->type == OT::BigInt);
        if (whole && argc > 1 && !a[1].isNil()) {               // exact: to the nearest multiple of 10^k, halves to the even one
            const int64_t nd = vm.intArg(a[1], "round");
            const Value n = vm.binary(B_ADD, a[0], Value::whole(0));
            if (nd >= 0) return n;
            if (n.isInt() ? nd < -16 : -nd > (int64_t)((ObjBigInt*)n.o())->mag.size() * 10) return Value::whole(0);
            Rooted<ValVec> t(vm);
            t.push_back(vm.binary(B_POW, Value::whole(10), Value::whole(-nd)));
            t.push_back(vm.binary(B_MOD, n, t[0]));
            t.push_back(vm.binary(B_SUB, n, t[1]));
            const int c = vm.compare(vm.binary(B_MUL, t[1], Value::whole(2)), t[0]);
            const bool odd = vm.truthy(vm.binary(B_MOD, vm.binary(B_IDIV, t[2], t[0]), Value::whole(2)));
            return c > 0 || (c == 0 && odd) ? vm.binary(B_ADD, t[2], t[0]) : t[2];
        }
        double x = vm.numArg(a[0], "round");
        if ((argc < 2 || a[1].isNil()) && (!std::isfinite(x) || std::fabs(x) >= INT_LIMIT)) return vm.callValue(vm.global("int"), 1, a);
        if (argc > 1 && !a[1].isNil() && a[0].fl() && std::isfinite(x)) {
            int64_t nd = vm.intArg(a[1], "round");
            if (nd > 320) return a[0];
            if (nd >= 0) {              // decimal digits of the exact value: 2.675 is below the half, so it rounds down
                char b[700];
                snprintf(b, sizeof b, "%.*f", (int)nd, x);
                return Value::fnum(std::strtod(b, nullptr));
            }
        }
        if (argc > 1 && !a[1].isNil()) { double p = std::pow(10.0, (double)vm.intArg(a[1], "round")); return Value::numf(std::nearbyint(x * p) / p, a[0].fl()); }
        return Value::num(std::nearbyint(x));
    });
    def("sorted", [](VM& vm, int, Value* a, const KwArgs* kw) {
        Rooted<ValVec> v(vm, toVec(vm, a[0]));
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
        if (is(a[0], OT::Iter) || is(a[0], OT::Gen) || is(a[0], OT::Lazy) || (is(a[0], OT::Dict) && arg<ObjDict>(a[0])->isSet)) vm.fail("TypeError", std::string("'") + vm.typeName(a[0]) + "' object is not reversible");
        Rooted<ValVec> v(vm, toVec(vm, a[0])); std::reverse(v.begin(), v.end()); Value it = vm.iterate(newList(vm, std::move(v))); arg<ObjIter>(it)->reversed = true; return it; });
    /** What an iterator has left, for copy and pickle: (constructor, arguments, position or None) */
    def("__iter_parts", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "__iter_parts", argc, 1, 1);
        const RootScope scope(vm);
        auto keep = [&](Value v) { vm.roots.push_back(v); return v; };
        auto parts = [&](Value make, ValVec args, Value at) { Value t = keep(newList(vm, std::move(args), true)); return newList(vm, {make, t, at}, true); };
        auto inner = [](Value v) { while (is(v, OT::Iter) && is(((ObjIter*)v.o())->src, OT::Inst)) v = ((ObjIter*)v.o())->src; return v; };
        Value v = a[0];
        while (is(v, OT::Iter) && (is(((ObjIter*)v.o())->src, OT::Iter) || is(((ObjIter*)v.o())->src, OT::Lazy))) v = ((ObjIter*)v.o())->src;
        if (is(v, OT::Lazy) && ((ObjLazy*)v.o())->kind != ObjLazy::AGen) {
            auto* z = (ObjLazy*)v.o();
            ValVec args;
            if (z->kind == ObjLazy::Map || z->kind == ObjLazy::Filter) args.push_back(z->fn);
            for (Value x : z->its) args.push_back(inner(x));
            if (z->kind == ObjLazy::Enumerate) args.push_back(Value::num(z->counter));
            return parts(vm.global(vm.rawTypeName(v)), std::move(args), Value::nil());
        }
        auto* it = arg<ObjIter>(v);
        if (!it->src.isObj()) return Value::nil();
        const Value iter = vm.global("iter");
        const bool ended = it->i == INT64_MAX;
        switch (it->src.o()->type) {
            case OT::List:
                if (it->reversed) {
                    const ValVec& items = ((ObjList*)it->src.o())->v;
                    ValVec left(items.begin() + (ptrdiff_t)std::min<int64_t>(it->i, (int64_t)items.size()), items.end());
                    std::reverse(left.begin(), left.end());
                    return parts(vm.global("reversed"), {keep(newList(vm, std::move(left)))}, Value::nil());
                }
                if (ended) return parts(iter, {keep(newList(vm, {}, ((ObjList*)it->src.o())->tuple))}, Value::nil());
                return parts(iter, {it->src}, Value::num((double)it->i));
            case OT::Bytes: return ended ? parts(iter, {keep(newList(vm, {}, true))}, Value::nil()) : parts(iter, {it->src}, Value::num((double)it->i));
            case OT::Range: {
                auto* r = (ObjRange*)it->src.o();
                return parts(iter, {keep(Value::obj(vm.alloc<ObjRange>(r->start + (double)std::min(it->i, r->size()) * r->step, r->stop, r->step)))}, Value::nil());
            }
            case OT::Str: {
                const std::string& s = ((ObjStr*)it->src.o())->s;
                int64_t at = 0;
                for (int64_t k = 0; k < it->i && k < (int64_t)s.size(); k++) at += ((unsigned char)s[k] & 0xC0) != 0x80;
                return parts(iter, {it->src}, Value::num((double)at));
            }
            case OT::Dict: case OT::View: {
                auto* rest = vm.alloc<ObjIter>(it->src);
                keep(Value::obj(rest));
                rest->i = it->i; rest->seen = it->seen; rest->epoch = it->epoch; rest->n = it->n;
                Rooted<ValVec> left(vm, ValVec());
                for (Value x; vm.iterNext(rest, x);) left.push_back(x);
                return parts(iter, {keep(newList(vm, std::move(left)))}, Value::nil());
            }
            default: return Value::nil();
        }
    });
    def("list", [](VM& vm, int argc, Value* a, const KwArgs*) { return argc == 0 ? newList(vm, {}) : newList(vm, toVec(vm, a[0])); });
    def("tuple", [](VM& vm, int argc, Value* a, const KwArgs*) { return argc == 0 ? newList(vm, {}, true) : newList(vm, toVec(vm, a[0]), true); });
    def("set", [](VM& vm, int argc, Value* a, const KwArgs*) {
        // A real set (hash table that keeps insertion order)
        ObjDict* d = vm.dict(); d->isSet = true;
        vm.roots.push_back(Value::obj(d));
        if (argc > 0) for (auto& x : Rooted<ValVec>(vm, toVec(vm, a[0]))) setAdd(vm, d, x);
        vm.roots.pop_back();
        return Value::obj(d);
    });
    def("frozenset", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc > 0 && a[0].isObj() && a[0].o()->type == OT::Dict && arg<ObjDict>(a[0])->isSet && arg<ObjDict>(a[0])->frozen) return a[0];
        ObjDict* d = vm.dict(); d->isSet = true;
        vm.roots.push_back(Value::obj(d));
        if (argc > 0) for (auto& x : Rooted<ValVec>(vm, toVec(vm, a[0]))) setAdd(vm, d, x);
        vm.roots.pop_back();
        d->frozen = true;
        return Value::obj(d);
    });
    def("dict", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        ObjDict* d = vm.dict();
        vm.roots.push_back(Value::obj(d));
        if (argc > 0) {
            if (a[0].isObj() && a[0].o()->type == OT::Dict && !arg<ObjDict>(a[0])->isSet) { auto* o = arg<ObjDict>(a[0]); d->copyFrom(o); }
            else if (a[0].isObj() && a[0].o()->type == OT::Inst && arg<ObjInst>(a[0])->cls->lookup(vm.str("keys"))) {     // any mapping
                Value ks = vm.callValue(vm.getAttr(a[0], vm.str("keys")), 0, nullptr);
                vm.roots.push_back(ks);
                for (auto& k : Rooted<ValVec>(vm, toVec(vm, ks))) d->set(k, vm.getIndex(a[0], k));
                vm.roots.pop_back();
            }
            else for (auto& p : Rooted<ValVec>(vm, toVec(vm, a[0]))) { Rooted<ValVec> pv(vm, toVec(vm, p)); if (pv.size() != 2) vm.fail("ValueError", "dictionary update sequence element has length " + std::to_string(pv.size()) + "; 2 is required"); d->set(pv[0], pv[1]); }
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
        ((ObjLazy*)z.o())->counter = st;
        return z;
    });
    def("zip", [lazy](VM& vm, int argc, Value* a, const KwArgs* kw) {
        bool strict = false;
        if (kw) for (auto& [k, v] : *kw) { if (k->s != "strict") vm.fail("TypeError", "zip() got an unexpected keyword argument '" + k->s + "'"); strict = vm.truthy(v); }
        Value z = lazy(vm, ObjLazy::Zip, Value::nil(), a, argc);
        arg<ObjLazy>(z)->strict = strict;
        return z;
    });
    def("map", [lazy](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 2) vm.fail("TypeError", "map() must have at least two arguments.");
        return lazy(vm, ObjLazy::Map, a[0], a + 1, argc - 1);
    });
    def("filter", [lazy](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "filter", argc, 2, 2);
        return lazy(vm, ObjLazy::Filter, a[0], a + 1, 1);
    });
    // any / all stop at the first decisive item (work with infinite generators)
    def("any", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 1) vm.fail("TypeError", "any() takes 1 argument");
        Value it = vm.iterate(a[0]); vm.roots.push_back(it); Value x; bool r = false;
        while (vm.iterNext((ObjIter*)it.o(), x)) if (vm.truthy(x)) { r = true; break; }
        vm.roots.pop_back(); return Value::boolean(r);
    });
    def("all", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 1) vm.fail("TypeError", "all() takes 1 argument");
        Value it = vm.iterate(a[0]); vm.roots.push_back(it); Value x; bool r = true;
        while (vm.iterNext((ObjIter*)it.o(), x)) if (!vm.truthy(x)) { r = false; break; }
        vm.roots.pop_back(); return Value::boolean(r);
    });
    def("isinstance", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "isinstance", argc, 2, 2); return Value::boolean(vm.isInstance(a[0], a[1])); });
    def("issubclass", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "issubclass", argc, 2, 2);
        if (a[1].isObj() && a[1].o()->type == OT::Inst && vm.opClass(a[1])) {         // a class of CPython decides itself
            bool done = false;
            const Value r = vm.instanceOp(a[1], "__subclasscheck__", a[0], done);
            if (done) return Value::boolean(vm.truthy(r));
        }
        if (!a[0].isObj() || !(a[0].o()->type == OT::Class || (a[0].o()->type == OT::Native && arg<ObjNative>(a[0])->isType))) vm.fail("TypeError", "issubclass() arg 1 must be a class");
        return Value::boolean(vm.isSubclass(a[0], a[1]));
    });
    def("type", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (argc == 3) {                    // type(name, bases, dict): a class made at run time, by the metaclass of its bases
            ObjClass* meta = nullptr;
            if (is(a[1], OT::List)) for (auto& b : arg<ObjList>(a[1])->v) if (is(b, OT::Class)) if (auto* m = ((ObjClass*)b.o())->meta; m && (!meta || m->isSubclassOf(meta))) meta = m;
            return meta ? vm.instantiate(meta, argc, a, kw) : vm.makeClass(nullptr, argc, a, kw);
        }
        needArgs(vm, "type", argc, 1, 1);
        return vm.typeOf(a[0]);
    });
    def("hasattr", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "hasattr", argc, 2, 2);
        ObjStr* n = vm.intern(attrName(vm, a[1]));
        if (a[0].isObj() && a[0].o()->type == OT::Inst && !a[0].o()->sub) { auto* in = arg<ObjInst>(a[0]); if (in->fields.count(n)) return Value::boolean(true); }
        Value v;
        return Value::boolean(vm.findAttr(a[0], n, v));
    });
    def("getattr", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "getattr", argc, 2, 3);
        ObjStr* n = vm.intern(attrName(vm, a[1]));
        if (argc <= 2) return vm.getAttr(a[0], n);
        Value v;
        return vm.findAttr(a[0], n, v) ? v : a[2];           // only a missing attribute gives the default
    });
    def("setattr", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "setattr", argc, 3, 3); vm.setAttr(a[0], vm.intern(attrName(vm, a[1])), a[2]); return Value::nil(); });
    def("chr", [](VM& vm, int, Value* a, const KwArgs*) {
        int64_t c = vm.intArg(a[0], "chr");
        if (c < 0 || c > 0x10FFFF) vm.fail("ValueError", "chr() arg not in range(0x110000)");
        std::string s;
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { s += (char)(0xE0 | (c >> 12)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
        else { s += (char)(0xF0 | (c >> 18)); s += (char)(0x80 | ((c >> 12) & 0x3F)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
        return vm.text(s);
    });
    def("vars", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "vars", argc, 0, 1);
        if (!argc) return vm.callValue(vm.global("locals"), 0, nullptr);
        try { return vm.getAttr(a[0], vm.str("__dict__")); }
        catch (VxError& e) { if (e.fatal || e.kind != "AttributeError") throw; }
        vm.fail("TypeError", "vars() argument must have __dict__ attribute");
    });
    def("ord", [](VM& vm, int, Value* a, const KwArgs*) {
        if (is(a[0], OT::Bytes)) {
            const std::string& d = arg<ObjBytes>(a[0])->data;
            if (d.size() != 1) vm.fail("TypeError", "ord() expected a character, but string of length " + std::to_string(d.size()) + " found");
            return Value::num((unsigned char)d[0]);
        }
        auto& s = asStr(vm, a[0], "ord")->s;
        if (s.empty()) vm.fail("TypeError", "ord() expected a character, but string of length 0 found");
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
        if (vm.opClass(a[0]) && (a[0].o()->type != OT::Class || vm.opClass(a[0])->lookup(vm.str("__hash__")))) {
            if (!vm.opClass(a[0])->lookup(vm.str("__hash__")) || vm.opClass(a[0])->lookup(vm.str("__hash__"))->isNil()) (void)ValueHash()(a[0]);            // TypeError when unhashable
            bool done = false;
            Value r = vm.instanceOp(a[0], "__hash__", Value::nil(), done);
            if (done) { r = unbox(r); if (!isIntLike(r)) vm.fail("TypeError", "__hash__ method should return an integer"); return r; }
            a[0] = unbox(a[0]);
        }
        if (a[0].isBool() || (a[0].isNum() && a[0].n() == std::floor(a[0].n()) && std::fabs(a[0].n()) < INT_LIMIT)) { double n = a[0].isBool() ? (a[0].b() ? 1 : 0) : a[0].n(); return Value::num(n == -1 ? -2 : n); }
        size_t h = ValueHash()(a[0]);
        vm.lastKeyHash = h;
        vm.lastHash = (double)(int64_t)(h & ((1ULL << 51) - 1));
        return Value::num(vm.lastHash); });
    // id: unique while the object lives (address; 48-bit on all supported 64-bit platforms)
    def("id", [](VM& vm, int, Value* a, const KwArgs*) { (void)vm; return Value::num(a[0].isObj() ? (double)((uintptr_t)a[0].o() & ((1ULL << 51) - 1)) : (double)(int64_t)(ValueHash()(a[0]) & ((1ULL << 51) - 1))); });
    def("ascii", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "ascii", argc, 1, 1); return vm.text(asciiRepr(vm.toStr(a[0], true))); });
    def("delattr", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "delattr", argc, 2, 2); vm.delAttr(a[0], vm.intern(attrName(vm, a[1]))); return Value::nil(); });
    def("bin", [](VM& vm, int argc, Value* a, const KwArgs*) { if (!a[0].isBool() && !(a[0].isNum() && !a[0].fl()) && !is(a[0], OT::BigInt)) { bool done = false; if (vm.opClass(a[0])) a[0] = vm.instanceOp(a[0], "__index__", Value::nil(), done); if (!done) vm.fail("TypeError", std::string("'") + vm.typeName(a[0]) + "' object cannot be interpreted as an integer"); } return vm.text(formatSpec(vm, a[0], "#b")); });
    def("oct", [](VM& vm, int argc, Value* a, const KwArgs*) { if (!a[0].isBool() && !(a[0].isNum() && !a[0].fl()) && !is(a[0], OT::BigInt)) { bool done = false; if (vm.opClass(a[0])) a[0] = vm.instanceOp(a[0], "__index__", Value::nil(), done); if (!done) vm.fail("TypeError", std::string("'") + vm.typeName(a[0]) + "' object cannot be interpreted as an integer"); } return vm.text(formatSpec(vm, a[0], "#o")); });
    def("hex", [](VM& vm, int argc, Value* a, const KwArgs*) { if (!a[0].isBool() && !(a[0].isNum() && !a[0].fl()) && !is(a[0], OT::BigInt)) { bool done = false; if (vm.opClass(a[0])) a[0] = vm.instanceOp(a[0], "__index__", Value::nil(), done); if (!done) vm.fail("TypeError", std::string("'") + vm.typeName(a[0]) + "' object cannot be interpreted as an integer"); } return vm.text(formatSpec(vm, a[0], "#x")); });
    // dir(x): attribute names, sorted
    def("dir", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "dir", argc, 0, 1);
        if (argc == 0) { Value names = vm.callValue(vm.global("locals"), 0, nullptr); return vm.callValue(vm.global("sorted"), 1, &names); }
        std::set<std::string> names;
        if (is(a[0], OT::Class) && arg<ObjClass>(a[0])->meta) if (Value* dm = arg<ObjClass>(a[0])->meta->lookup(vm.str("__dir__"))) {
            Value r = vm.callValue(*dm, 1, a);
            return vm.callValue(vm.global("sorted"), 1, &r);
        }
        if (vm.opClass(a[0])) if (Value* dm = vm.opClass(a[0])->lookup(vm.str("__dir__")); dm && a[0].o()->type != OT::Class && !(vm.objectClass && vm.objectClass->lookup(vm.str("__dir__")) && dm->isObj() && dm->o() == vm.objectClass->lookup(vm.str("__dir__"))->o())) {
            Value r = vm.callValue(vm.bindMember(a[0], *dm, vm.opClass(a[0])), 0, nullptr);
            return vm.callValue(vm.global("sorted"), 1, &r);
        }
        if (a[0].isObj() && a[0].o()->type == OT::Inst) for (auto kv : arg<ObjInst>(a[0])->fields) names.insert(kv.first->s);
        ObjClass* c = a[0].isObj() && a[0].o()->type == OT::Inst ? arg<ObjInst>(a[0])->cls : a[0].isObj() && a[0].o()->type == OT::Class ? arg<ObjClass>(a[0]) : nullptr;
        if (a[0].isObj() && a[0].o()->sub == 1) {               // class X(dict): its attributes, its class, and what the built-in type has
            c = vm.opClass(a[0]);
            if (auto* own = subInfo(a[0].o())->attrs) for (auto kv : own->fields) names.insert(kv.first->s);
            for (auto& n : builtinNames(vm.rawTypeName(a[0]))) names.insert(n);
        }
        if (c) for (auto* b : c->mro.empty() ? std::vector<ObjClass*>{c} : c->mro) for (auto* k : b->slots) names.insert(k->s);
        if (c) { for (auto* k : c->order) names.insert(k->s); for (auto* b : c->mro) for (auto* k : b->order) names.insert(k->s); }
        else if (a[0].isObj() && a[0].o()->type == OT::Dict && !arg<ObjDict>(a[0])->isSet && arg<ObjDict>(a[0])->find(vm.strv("__name__"))) { for (auto& k : arg<ObjDict>(a[0])->keys()) names.insert(vm.toStr(k)); }
        else if (ObjDict* md = moduleDict(a[0])) { for (auto& k : md->keys()) names.insert(vm.toStr(k)); }
        else for (auto& n : builtinNames(vm.typeName(a[0]))) names.insert(n);
        ObjList* l = vm.list();
        vm.roots.push_back(Value::obj(l));
        for (auto& n : names) l->v.push_back(vm.strv(n));
        vm.roots.pop_back();
        return Value::obj(l);
    });
    // ---- helpers of library modules that make very many small objects
    static const auto setField = [](VM& vm, Value o, Value name, Value v) {
        auto* in = (ObjInst*)o.o();
        if (o.o()->sub || in->cls->anyProp()) vm.setAttr(o, (ObjStr*)name.o(), v); else in->fields[vm.intern((ObjStr*)name.o())] = v;
    };
    static const auto names = [](VM& vm, Value cls, const char* what) {
        const Value v = vm.getAttr(cls, vm.str(what));
        if (!v.isObj() || v.o()->type != OT::List) vm.fail("TypeError", std::string(what) + " must be a tuple");
        for (const Value& x : std::as_const(((ObjList*)v.o())->v)) if (!x.isObj() || x.o()->type != OT::Str) vm.fail("TypeError", std::string(what) + " must hold names");
        return (ObjList*)v.o();
    };
    // __tree_init(node, args, kwargs): AST.__init__. True: the field `ctx` is still missing
    defineNative("__tree_init", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "__tree_init", argc, 3, 3);
        if (!a[0].isObj() || a[0].o()->type != OT::Inst || !is(a[1], OT::List) || !is(a[2], OT::Dict)) vm.fail("TypeError", "a node, a tuple and a dict are needed");
        const Value cls = Value::obj(arg<ObjInst>(a[0])->cls);
        ObjList* fields = names(vm, a[0], "_fields");
        const auto& f = std::as_const(fields->v);
        const auto& given = std::as_const(arg<ObjList>(a[1])->v);
        const std::string cn = arg<ObjInst>(a[0])->cls->name->s;
        if (given.size() > f.size()) vm.fail("TypeError", cn + " constructor takes at most " + std::to_string(f.size()) + " positional argument" + (f.size() != 1 ? "s" : ""));
        for (const Value& n : std::as_const(names(vm, cls, "_optional")->v)) setField(vm, a[0], n, Value::nil());
        for (const Value& n : std::as_const(names(vm, cls, "_lists")->v)) setField(vm, a[0], n, Value::obj(vm.list()));
        for (size_t i = 0; i < given.size(); i++) setField(vm, a[0], f[i], given[i]);
        auto* kw = arg<ObjDict>(a[2]);
        bool ctx = false, has = false;
        for (size_t i = 0; i < f.size(); i++) { const bool c = ((ObjStr*)f[i].o())->s == "ctx"; ctx = ctx || c; has = has || (c && i < given.size()); }
        const ValVec ks = kw->keys(), vs = kw->vals();
        for (size_t k = 0; k < ks.size(); k++) {
            if (!ks[k].isObj() || ks[k].o()->type != OT::Str) vm.fail("TypeError", "keywords must be strings");
            const std::string& n = ((ObjStr*)ks[k].o())->s;
            for (size_t i = 0; i < given.size(); i++) if (((ObjStr*)f[i].o())->s == n) vm.fail("TypeError", cn + " got multiple values for argument '" + n + "'");
            has = has || n == "ctx";
            vm.setAttr(a[0], vm.intern((ObjStr*)ks[k].o()), vs[k]);
        }
        return Value::boolean(ctx && !has);
    });
    // __set_fields(object, names, values): object.name = value for each
    defineNative("__set_fields", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "__set_fields", argc, 3, 3);
        if (!a[0].isObj() || a[0].o()->type != OT::Inst || !is(a[1], OT::List) || !is(a[2], OT::List)) vm.fail("TypeError", "an object and two tuples are needed");
        const auto& n = std::as_const(arg<ObjList>(a[1])->v);
        const auto& v = std::as_const(arg<ObjList>(a[2])->v);
        for (size_t i = 0; i < n.size() && i < v.size(); i++) { if (!is(n[i], OT::Str)) vm.fail("TypeError", "attribute names must be strings"); setField(vm, a[0], n[i], v[i]); }
        return Value::nil();
    });
    // __lacks(object, names): the first name that is no attribute of the object, or None
    defineNative("__lacks", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "__lacks", argc, 2, 2);
        if (!is(a[1], OT::List)) vm.fail("TypeError", "a tuple of names is needed");
        const ValVec n = arg<ObjList>(a[1])->v;
        for (size_t i = 0; i < n.size(); i++) {
            if (!is(n[i], OT::Str)) vm.fail("TypeError", "attribute names must be strings");
            auto* k = vm.intern((ObjStr*)n[i].o());
            if (a[0].isObj() && a[0].o()->type == OT::Inst && !a[0].o()->sub) { auto& fl = arg<ObjInst>(a[0])->fields; if (fl.index(k) != fl.size()) continue; }
            Value v;
            if (!vm.findAttr(a[0], k, v)) return n[i];
        }
        return Value::nil();
    });
    // __make(class, values…): an object with these values in the slots of the class, without __init__
    defineNative("__make", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 1 || !is(a[0], OT::Class) || arg<ObjClass>(a[0])->flags || arg<ObjClass>(a[0])->nat) vm.fail("TypeError", "__make() needs a plain class");
        auto* c = arg<ObjClass>(a[0]);
        if (c->slots.size() != (size_t)argc - 1) vm.fail("TypeError", "__make() needs a value for every slot");
        ObjInst* in = vm.newInst(c);
        for (int i = 1; i < argc; i++) in->fields[c->slots[(size_t)i - 1]] = a[i];
        if (in->fields.n > c->fieldHint) c->fieldHint = in->fields.n;
        return Value::obj(in);
    });
    defineNative("__exc_init", [](VM& vm, int, Value* a, const KwArgs*) {        // self.args = args; self.message = the text of the first one (VX), whatever the class calls `message`
        auto* in = arg<ObjInst>(a[0]);
        auto& v = arg<ObjList>(a[1])->v;
        in->fields[vm.str("args")] = a[1];
        const Value m = v.empty() ? vm.strv("") : is(v[0], OT::Str) ? v[0] : vm.text(vm.toStr(v[0]));
        Value* cm = in->cls->lookup(vm.str("message"));
        if (!cm || cm->isNil()) in->fields[vm.str("message")] = m;
        return Value::nil();
    });
    def("callable", [](VM& vm, int, Value* a, const KwArgs*) {
        if (a[0].isObj() && a[0].o()->type != OT::Class && vm.opClass(a[0])) return Value::boolean(vm.opClass(a[0])->lookup(vm.str("__call__")) != nullptr || vm.opClass(a[0])->slotAllowed(vm.str("__call__")));
        return Value::boolean(a[0].isObj() && (a[0].o()->type == OT::Closure || a[0].o()->type == OT::Native || a[0].o()->type == OT::Bound || a[0].o()->type == OT::Class || (a[0].o()->type == OT::Desc && arg<ObjDesc>(a[0])->kind == ObjDesc::Static)));
    });
    def("clamp", [](VM& vm, int, Value* a, const KwArgs*) {
        double x = vm.numArg(a[0], "clamp"), lo = vm.numArg(a[1], "clamp"), hi = vm.numArg(a[2], "clamp");
        return Value::num(std::max(lo, std::min(hi, x)));
    });
    def("lerp", [](VM& vm, int, Value* a, const KwArgs*) {
        if (a[0].isObj() && a[0].o()->type == OT::Vec && a[1].isObj() && a[1].o()->type == OT::Vec) {
            auto *p = arg<ObjVec>(a[0]), *q = arg<ObjVec>(a[1]); double t = vm.numArg(a[2], "lerp");
            return vm.vec(p->x + (q->x - p->x) * t, p->y + (q->y - p->y) * t, p->z + (q->z - p->z) * t);
        }
        double x = vm.numArg(a[0], "lerp"), y = vm.numArg(a[1], "lerp"), t = vm.numArg(a[2], "lerp");
        return Value::num(x + (y - x) * t);
    });

    // ---- module math
    ObjDict* math = module("math");
    static const auto domain = [](VM& vm) { vm.fail("ValueError", "math domain error"); };
    static const auto range = [](VM& vm) { vm.fail("OverflowError", "math range error"); };
    /** A function of one float with the errors of Python: no result → ValueError, infinite from finite → OverflowError (a pole → ValueError). */
    auto mf = [this, math](const char* n, double (*f)(double), bool pole = false) {
        math->set(strv(n), Value::obj(alloc<ObjNative>(n, [f, n, pole](VM& vm, int argc, Value* a, const KwArgs*) {
            needArgs(vm, n, argc, 1, 1);
            const double x = realArg(vm, a[0], n), r = f(x);
            if (!std::isfinite(r) && !std::isnan(x)) [[unlikely]] {
                if (std::isnan(r)) domain(vm);
                if (std::isfinite(x)) { if (pole) domain(vm); range(vm); }
            }
            return Value::fnum(r);
        })));
    };
    /** floor, ceil, trunc: an int of any size; other number classes have their own methods. */
    auto toWhole = [this, math](const char* n, const char* method, double (*f)(double)) {
        math->set(strv(n), Value::obj(alloc<ObjNative>(n, [f, n, method](VM& vm, int argc, Value* a, const KwArgs*) {
            needArgs(vm, n, argc, 1, 1);
            if (isIntLike(a[0])) return a[0].isBool() ? Value::num(a[0].b()) : a[0];
            if (vm.opClass(a[0])) { bool done = false; Value r = vm.instanceOp(a[0], method, Value::nil(), done); if (done) return r; }
            const double r = f(realArg(vm, a[0], n));
            if (std::fabs(r) < INT_LIMIT) return Value::num(r);
            Value v = Value::fnum(r);
            return vm.callValue(vm.global("int"), 1, &v);
        })));
    };
    toWhole("floor", "__floor__", [](double x) { return std::floor(x); }); toWhole("ceil", "__ceil__", [](double x) { return std::ceil(x); }); toWhole("trunc", "__trunc__", [](double x) { return std::trunc(x); });
    mf("sqrt", [](double x) { return x < 0 ? NAN : std::sqrt(x); });
    mf("sin", [](double x) { return std::sin(x); }); mf("cos", [](double x) { return std::cos(x); }); mf("tan", [](double x) { return std::tan(x); });
    mf("asin", [](double x) { return std::asin(x); }); mf("acos", [](double x) { return std::acos(x); }); mf("atan", [](double x) { return std::atan(x); });
    mf("exp", [](double x) { return std::exp(x); }); mf("fabs", [](double x) { return std::fabs(x); });
    mf("degrees", [](double x) { return x * (180.0 / M_PI); }); mf("radians", [](double x) { return x * (M_PI / 180.0); });
    mf("sinh", [](double x) { return std::sinh(x); }); mf("cosh", [](double x) { return std::cosh(x); }); mf("tanh", [](double x) { return std::tanh(x); });
    // logarithms: also of integers that do not fit in a float
    static const auto logOf = [](VM& vm, Value v, double (*f)(double), const char* n) {
        if (is(v, OT::BigInt) && !std::isfinite(bigToDouble(v))) {
            if (((ObjBigInt*)v.o())->neg) domain(vm);
            const auto& m = ((ObjBigInt*)v.o())->mag;
            const size_t k = m.size();
            int e = 0;
            const double top = std::frexp((m[k - 1] * 4294967296.0 + m[k - 2]) * 4294967296.0 + m[k - 3], &e);          // × 2^(32 (k - 3))
            return f(top) + f(2.0) * ((double)e + 32.0 * (double)(k - 3));
        }
        const double x = realArg(vm, v, n);
        if (x <= 0) domain(vm);
        return f(x);
    };
    for (auto [n, f] : {std::pair<const char*, double (*)(double)>{"log2", [](double x) { return std::log2(x); }}, {"log10", [](double x) { return std::log10(x); }}})
        math->set(strv(n), Value::obj(alloc<ObjNative>(n, [n, f](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, n, argc, 1, 1); return Value::fnum(logOf(vm, a[0], f, n)); })));
    math->set(strv("log"), Value::obj(alloc<ObjNative>("log", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "log", argc, 1, 2);
        double (*ln)(double) = [](double x) { return std::log(x); };
        const double x = logOf(vm, a[0], ln, "log");
        if (argc < 2) return Value::fnum(x);
        const double y = logOf(vm, a[1], ln, "log");
        if (y == 0) vm.fail("ZeroDivisionError", "division by zero");
        return Value::fnum(x / y);
    })));
    math->set(strv("atan2"), Value::obj(alloc<ObjNative>("atan2", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "atan2", argc, 2, 2); return Value::fnum(std::atan2(realArg(vm, a[0], "atan2"), realArg(vm, a[1], "atan2"))); })));
    /** Length of a vector, scaled so that nothing overflows, with the rounding error of the squares added back. */
    static const auto length = [](std::vector<double>& v) {
        double top = 0;
        bool nan = false;
        for (double& x : v) { x = std::fabs(x); if (std::isinf(x)) return (double)INFINITY; if (std::isnan(x)) nan = true; else top = std::max(top, x); }
        if (nan) return (double)NAN;
        if (top == 0 || v.size() == 1) return top;
        int e = 0;
        std::frexp(top, &e);
        double sum = 0, lost = 0;
        for (double x : v) {
            x = std::ldexp(x, -e);
            const double q = x * x, err = std::fma(x, x, -q), t = sum + q;
            lost += (std::fabs(sum) >= q ? (sum - t) + q : (q - t) + sum) + err;
            sum = t;
        }
        double h = std::sqrt(sum + lost);
        const double q = h * h, err = std::fma(h, h, -q);
        h += ((sum - q) - err + lost) / (2 * h);
        return std::ldexp(h, e);
    };
    math->set(strv("hypot"), Value::obj(alloc<ObjNative>("hypot", [](VM& vm, int argc, Value* a, const KwArgs*) {
        std::vector<double> v;
        for (int i = 0; i < argc; i++) v.push_back(realArg(vm, a[i], "hypot"));
        return Value::fnum(length(v));
    })));
    math->set(strv("copysign"), Value::obj(alloc<ObjNative>("copysign", [](VM& vm, int, Value* a, const KwArgs*) { return Value::fnum(std::copysign(realArg(vm, a[0], "copysign"), realArg(vm, a[1], "copysign"))); })));
    // isclose(a, b, rel_tol=1e-09, abs_tol=0.0) – same rule as Python
    math->set(strv("isclose"), Value::obj(alloc<ObjNative>("isclose", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        Value both[2] = {argc > 0 ? a[0] : kwarg(kw, "a"), argc > 1 ? a[1] : kwarg(kw, "b")};
        if (argc > 2 || both[0].isNil() || both[1].isNil()) vm.fail("TypeError", "isclose() takes exactly 2 positional arguments (" + std::to_string(argc) + " given)");
        a = both;
        double x = realArg(vm, a[0], "isclose"), y = realArg(vm, a[1], "isclose"), rel = 1e-9, abs = 0.0;
        if (kw) for (auto& [k, v] : *kw) {
            if ((k->s == "a" && argc < 1) || (k->s == "b" && argc < 2)) continue;
            if (k->s == "rel_tol") rel = realArg(vm, v, "isclose"); else if (k->s == "abs_tol") abs = realArg(vm, v, "isclose");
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
    mn("isnan", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(std::isnan(realArg(vm, a[0], "isnan"))); });
    mn("isinf", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(std::isinf(realArg(vm, a[0], "isinf"))); });
    mn("isfinite", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(std::isfinite(realArg(vm, a[0], "isfinite"))); });
    auto integer = [](VM& vm, Value v, const char* n) { if (!isIntLike(v)) vm.fail("TypeError", std::string(n) + "(): '" + vm.typeName(v) + "' object cannot be interpreted as an integer"); return v.isBool() ? Value::num(v.b()) : v; };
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
        if (n.isNum()) { double r = std::floor(std::sqrt(n.n())); while (r * r > n.n()) r--; while ((r + 1) * (r + 1) <= n.n()) r++; return Value::num(r); }
        Value x = vm.binary(B_POW, Value::num(2), Value::num((double)((bitLength(vm, n) + 1) / 2)));      // Newton from above
        while (true) {
            Value y = vm.binary(B_IDIV, vm.binary(B_ADD, x, vm.binary(B_IDIV, n, x)), Value::num(2));
            if (vm.compare(y, x) >= 0) return x;
            x = y;
        }
    });
    mn("prod", 1, 1, [](VM& vm, int, Value* a, const KwArgs* kw) { Value r = kw && !kw->empty() ? kw->front().second : Value::num(1); for (auto& x : Rooted<ValVec>(vm, toVec(vm, a[0]))) r = vm.binary(B_MUL, r, x); return r; });
    mn("fsum", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        // exact summation: the partial sums never overlap, so no rounding error is lost until the end
        std::vector<double> p;
        double special = 0;
        for (auto& v : Rooted<ValVec>(vm, toVec(vm, a[0]))) {
            double x = realArg(vm, v, "fsum");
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
        Rooted<ValVec> p(vm, toVec(vm, a[0])), q(vm, toVec(vm, a[1]));
        if (p.size() != q.size()) vm.fail("ValueError", "both points must have the same number of dimensions");
        std::vector<double> d;
        for (size_t i = 0; i < p.size(); i++) d.push_back(realArg(vm, p[i], "dist") - realArg(vm, q[i], "dist"));
        return Value::fnum(length(d));
    });
    mn("pow", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        const double x = realArg(vm, a[0], "pow"), y = realArg(vm, a[1], "pow"), r = std::pow(x, y);
        if (!std::isfinite(r) && std::isfinite(x) && std::isfinite(y)) { if (std::isnan(r) || x == 0) domain(vm); range(vm); }
        return Value::fnum(r);
    });
    auto two = [mn](const char* n, double (*f)(double, double)) {
        mn(n, 2, 2, [n, f](VM& vm, int, Value* a, const KwArgs*) {
            const double x = realArg(vm, a[0], n), y = realArg(vm, a[1], n), r = f(x, y);
            if (std::isnan(r) && !std::isnan(x) && !std::isnan(y)) domain(vm);
            return Value::fnum(r);
        });
    };
    two("fmod", [](double x, double y) { return std::isinf(y) && std::isfinite(x) ? x : std::fmod(x, y); });
    two("remainder", [](double x, double y) { return std::remainder(x, y); });
    mn("nextafter", 2, 2, [](VM& vm, int, Value* a, const KwArgs* kw) {
        double x = realArg(vm, a[0], "nextafter"), y = realArg(vm, a[1], "nextafter");
        const Value s = kwarg(kw, "steps");
        if (s.isNil()) return Value::fnum(std::nextafter(x, y));
        int64_t n = vm.intArg(s, "nextafter");
        if (n < 0) vm.fail("ValueError", "steps must be a non-negative integer");
        for (; n > 0 && x != y && !std::isnan(x + y); n--) { x = std::nextafter(x, y); vm.budget(1); }
        return Value::fnum(std::isnan(y) ? y : x);
    });
    mn("ulp", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        const double x = std::fabs(realArg(vm, a[0], "ulp"));
        if (!std::isfinite(x)) return Value::fnum(x);
        const double up = std::nextafter(x, INFINITY);
        return Value::fnum(std::isinf(up) ? x - std::nextafter(x, 0) : up - x);
    });
    mn("fma", 3, 3, [](VM& vm, int, Value* a, const KwArgs*) {
        const double x = realArg(vm, a[0], "fma"), y = realArg(vm, a[1], "fma"), z = realArg(vm, a[2], "fma"), r = std::fma(x, y, z);
        if (std::isnan(r) && !std::isnan(x) && !std::isnan(y) && !std::isnan(z)) vm.fail("ValueError", "invalid operation in fma");
        if (std::isinf(r) && std::isfinite(x) && std::isfinite(y) && std::isfinite(z)) vm.fail("OverflowError", "overflow in fma");
        return Value::fnum(r);
    });
    mn("sumprod", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        Rooted<ValVec> p(vm, toVec(vm, a[0])), q(vm, toVec(vm, a[1]));
        if (p.size() != q.size()) vm.fail("ValueError", "Inputs are not the same length");
        bool floats = false, plain = true;
        for (auto* v : {&p, &q}) for (auto& x : *v) { floats |= x.isNum() && x.fl(); plain &= x.isNum() || x.isBool(); }
        if (!floats || !plain) { Value r = Value::num(0); for (size_t i = 0; i < p.size(); i++) r = vm.binary(B_ADD, r, vm.binary(B_MUL, p[i], q[i])); return r; }
        double s = 0, c = 0, e = 0;                 // sum in three parts: the products and the additions are exact
        for (size_t i = 0; i < p.size(); i++) {
            const double x = realArg(vm, p[i], "sumprod"), y = realArg(vm, q[i], "sumprod"), h = x * y, l = std::fma(x, y, -h);
            auto add = [&](double v) { double t = s + v, b = t - s, r = (s - (t - b)) + (v - b); s = t; double u = c + r, d = u - c; e += (c - (u - d)) + (r - d); c = u; };
            add(h); add(l);
        }
        if (!std::isfinite(s)) { s = 0; for (size_t i = 0; i < p.size(); i++) s += realArg(vm, p[i], "sumprod") * realArg(vm, q[i], "sumprod"); return Value::fnum(s); }
        return Value::fnum(s + (c + e));
    });
    mn("ldexp", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        const double x = realArg(vm, a[0], "ldexp"), r = std::ldexp(x, (int)std::clamp<int64_t>(vm.intArg(a[1], "ldexp"), -100000, 100000));
        if (std::isinf(r) && std::isfinite(x)) range(vm);
        return Value::fnum(r);
    });
    mn("frexp", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { int e = 0; double m = std::frexp(realArg(vm, a[0], "frexp"), &e); return newList(vm, {Value::fnum(m), Value::num(e)}, true); });
    mn("modf", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { double i = 0, f = std::modf(realArg(vm, a[0], "modf"), &i); return newList(vm, {Value::fnum(f), Value::fnum(i)}, true); });
    mf("cbrt", [](double x) { return std::cbrt(x); }); mf("exp2", [](double x) { return std::exp2(x); }); mf("expm1", [](double x) { return std::expm1(x); }); mf("log1p", [](double x) { return std::log1p(x); }, true);
    mf("asinh", [](double x) { return std::asinh(x); }); mf("acosh", [](double x) { return std::acosh(x); }); mf("atanh", [](double x) { return std::atanh(x); }, true);
    mf("erf", [](double x) { return std::erf(x); }); mf("erfc", [](double x) { return std::erfc(x); }); mf("lgamma", [](double x) { return std::isinf(x) ? INFINITY : std::lgamma(x); }, true);
    mn("gamma", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        const double x = realArg(vm, a[0], "gamma");
        if (x == -INFINITY || (x <= 0 && x == std::floor(x))) domain(vm);
        if (x > 0 && x < 24 && x == std::floor(x)) { double r = 1; for (int i = 2; i < (int)x; i++) r *= i; return Value::fnum(r); }       // exact
        const double r = std::tgamma(x);
        if (std::isinf(r) && std::isfinite(x)) range(vm);
        return Value::fnum(r);
    });
    math->set(strv("nan"), Value::fnum(NAN));
    math->set(strv("pi"), Value::fnum(M_PI));
    math->set(strv("tau"), Value::fnum(2 * M_PI));
    math->set(strv("e"), Value::fnum(M_E));
    math->set(strv("inf"), Value::fnum(INFINITY));
    for (const char* n : {"sin", "cos", "tan", "atan2", "floor", "ceil", "pi", "hypot"}) setGlobal(n, *math->find(strv(n)));
    def("sqrt", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "sqrt", argc, 1, 1); const double x = realArg(vm, a[0], "sqrt"); return Value::fnum(x < 0 ? NAN : std::sqrt(x)); });     // for games: no error

    // ---- module random: the common functions are native and use the generator of the VM; Random, SystemRandom and the rarer
    //      distributions are written in VX (_random.vx). The same seed gives the same numbers as in Python.
    ObjDict* rnd = module("random");
    auto rf = [this, rnd](const char* n, int lo, int hi, NativeFn f) {
        rnd->set(strv(n), Value::obj(alloc<ObjNative>(n, [n, lo, hi, f = std::move(f)](VM& vm, int argc, Value* a, const KwArgs* kw) { needArgs(vm, n, argc, lo, hi); return f(vm, argc, a, kw); })));
    };
    auto slow = [](const char* n) -> NativeFn {         // arguments the native version does not handle: the VX version decides
        return [n](VM& vm, int argc, Value* a, const KwArgs* kw) { return vm.callValue(vm.getAttr(vm.importModule(vm.str("_random")), vm.str(n)), argc, a, kw); };
    };
    auto small = [](const Value& v) { return v.isBool() || (v.isNum() && v.n() == std::floor(v.n()) && std::fabs(v.n()) < 4503599627370496.0 && !v.fl()); };
    auto whole = [](const Value& v) { return v.isBool() ? (double)v.b() : v.n(); };
    rf("random", 0, 0, [](VM& vm, int, Value*, const KwArgs*) { return Value::fnum(vm.rng.real()); });
    rf("uniform", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) { double x = vm.numArg(a[0], "uniform"), y = vm.numArg(a[1], "uniform"); return Value::fnum(x + (y - x) * vm.rng.real()); });
    rf("randint", 0, 2, [small, whole, slow = slow("randint")](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (argc != 2 || !small(a[0]) || !small(a[1]) || whole(a[1]) < whole(a[0])) return slow(vm, argc, a, kw);
        return Value::num(whole(a[0]) + (double)vm.rng.below((uint64_t)(whole(a[1]) - whole(a[0])) + 1));
    });
    rf("randrange", 0, 3, [small, whole, slow = slow("randrange")](VM& vm, int argc, Value* a, const KwArgs* kw) {
        const double lo = argc == 2 && small(a[0]) ? whole(a[0]) : 0;
        if (argc < 1 || argc > 2 || !small(a[0]) || !small(a[argc - 1]) || whole(a[argc - 1]) <= lo) return slow(vm, argc, a, kw);
        return Value::num(lo + (double)vm.rng.below((uint64_t)(whole(a[argc - 1]) - lo)));
    });
    rf("choice", 1, 1, [slow = slow("choice")](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (!is(a[0], OT::List) || a[0].o()->sub || arg<ObjList>(a[0])->v.empty()) return slow(vm, argc, a, kw);
        auto& v = arg<ObjList>(a[0])->v;
        return v[(size_t)vm.rng.below(v.size())];
    });
    rf("shuffle", 1, 1, [slow = slow("shuffle")](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (!is(a[0], OT::List) || a[0].o()->sub || arg<ObjList>(a[0])->tuple) return slow(vm, argc, a, kw);
        auto& v = arg<ObjList>(a[0])->v;
        for (size_t i = v.size(); i-- > 1;) std::swap(v[i], v[(size_t)vm.rng.below(i + 1)]);
        return Value::nil();
    });
    rf("__getattr__", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        const std::string& n = asStr(vm, a[0], "__getattr__")->s;
        if (n.rfind("__", 0) == 0 && n != "__all__") vm.fail("AttributeError", "module 'random' has no attribute '" + n + "'");
        return vm.getAttr(vm.importModule(vm.str("_random")), arg<ObjStr>(a[0]));
    });
    /** __twister(op, state, value): op 0 = seed with a non-negative int, 1 = random(), 2 = getrandbits, 3 = state → list, 4 = list → state,
        5 = that many random bytes.
        `state` is a bytearray that belongs to a Random object, or None for the generator of the VM. */
    def("__twister", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "__twister", argc, 2, 3);
        const int64_t op = vm.intArg(a[0], "__twister");
        const Value x = argc > 2 ? a[2] : Value::nil();
        Twister own, *t = &vm.rng;
        if (!a[1].isNil()) {
            if (!is(a[1], OT::Bytes) || !arg<ObjBytes>(a[1])->mut || arg<ObjBytes>(a[1])->data.size() != sizeof(Twister)) vm.fail("TypeError", "__twister: bad state");
            std::memcpy((void*)&own, arg<ObjBytes>(a[1])->data.data(), sizeof own);
            t = &own;
        }
        Value r;
        if (op == 0) {
            std::vector<uint32_t> key;
            if (is(x, OT::BigInt)) key.assign(((ObjBigInt*)x.o())->mag.begin(), ((ObjBigInt*)x.o())->mag.end());
            else { uint64_t n = (uint64_t)std::llabs(vm.intArg(x, "seed")); key.push_back((uint32_t)n); if (n >> 32) key.push_back((uint32_t)(n >> 32)); }
            t->seed(key.data(), key.size());
        } else if (op == 1) r = Value::fnum(t->real());
        else if (op == 2) {
            int64_t k = vm.intArg(x, "getrandbits");
            if (k < 0) vm.fail("ValueError", "number of bits must be non-negative");
            if (k > 8 * (int64_t)std::min<size_t>(vm.limits.maxString, 1u << 26)) vm.fail("OverflowError", "too many random bits");
            if (k <= 53) r = Value::num((double)t->bits((int)k));
            else {
                Words mag;
                for (; k > 0; k -= 32) mag.push_back(k >= 32 ? t->next() : t->next() >> (32 - k));
                r = makeInt(vm, false, std::move(mag));
            }
        } else if (op == 5) {
            const int64_t n = vm.intArg(x, "randbytes");
            if (n < 0) vm.fail("ValueError", "number of bytes must be non-negative");
            if ((uint64_t)n > vm.limits.maxString) vm.error("bytes object too large");
            std::string b;
            for (int64_t left = n; left > 0; left -= 4) { uint32_t w = left >= 4 ? t->next() : t->next() >> (32 - 8 * left); for (int k = 0; k < 4 && k < left; k++, w >>= 8) b += (char)w; }
            r = vm.bytes(b);
        } else if (op == 3) {
            Rooted<ValVec> v(vm);
            for (uint32_t w : t->s) v.push_back(Value::num(w));
            v.push_back(Value::num(t->i));
            r = newList(vm, std::move(v), true);
        } else if (op == 4) {
            if (!is(x, OT::List) || ((ObjList*)x.o())->v.size() != Twister::N + 1) vm.fail("ValueError", "state vector is the wrong size");
            const Rooted<ValVec> v(vm, ((ObjList*)x.o())->v);
            for (size_t k = 0; k <= Twister::N; k++) (k < Twister::N ? t->s[k] : t->i) = (uint32_t)vm.intArg(v[k], "setstate");
        }
        if (t->i > Twister::N) t->i = Twister::N;
        if (t == &own) { auto& d = arg<ObjBytes>(a[1])->data; if (d.size() == sizeof own) std::memcpy(d.data(), (void*)&own, sizeof own); }
        return r;
    });
    for (const char* n : {"random", "randint", "uniform", "choice"}) setGlobal(n, *rnd->find(strv(n)));

    // ---- module time (the engine sets the game time in the global __time)
    ObjDict* tm = module("time");
    tm->set(strv("time"), Value::obj(alloc<ObjNative>("time", [](VM& vm, int, Value*, const KwArgs*) { Value v = vm.global("__time"); return Value::fnum(v.isNum() ? v.n() : 0.0); })));
    tm->set(strv("perf_counter"), *tm->find(strv("time")));

    // ---- descriptors: staticmethod, classmethod, property (with .setter)
    def("staticmethod", [](VM& vm, int argc, Value* a, const KwArgs*) { if (argc != 1) vm.fail("TypeError", "staticmethod() takes 1 argument"); return Value::obj(vm.alloc<ObjDesc>(ObjDesc::Static, a[0])); });
    def("classmethod", [](VM& vm, int argc, Value* a, const KwArgs*) { if (argc != 1) vm.fail("TypeError", "classmethod() takes 1 argument"); return Value::obj(vm.alloc<ObjDesc>(ObjDesc::ClassMethod, a[0])); });
    def("property", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (argc > 4) vm.fail("TypeError", "property expected at most 4 arguments");
        auto* d = vm.alloc<ObjDesc>(ObjDesc::Property, argc > 0 ? a[0] : kwarg(kw, "fget"));
        d->setter = argc > 1 ? a[1] : kwarg(kw, "fset");
        d->deleter = argc > 2 ? a[2] : kwarg(kw, "fdel");
        return Value::obj(d);
    });
    // ---- bytes(): bytes(), bytes(n), bytes(str, encoding), bytes([ints]), bytes(bytes)
    auto makeBytes = [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (argc == 0) return vm.bytes("");
        if (a[0].isObj() && a[0].o()->type == OT::Bytes) return arg<ObjBytes>(a[0])->mut || a[0].o()->sub ? vm.bytes(arg<ObjBytes>(a[0])->data) : a[0];
        if (vm.opClass(a[0])) { bool done = false; Value r = vm.instanceOp(a[0], "__bytes__", Value::nil(), done); if (done) return r; }
        if (a[0].isObj() && a[0].o()->type == OT::Inst) if (Value r = vm.asBytes(a[0]); r.isObj() && r.o()->type == OT::Bytes) return ((ObjBytes*)r.o())->mut ? vm.bytes(((ObjBytes*)r.o())->data) : r;
        if (a[0].isObj() && a[0].o()->type == OT::Str) {
            if (argc < 2 && (!kw || kw->empty())) vm.fail("TypeError", "string argument without an encoding");
            bool found = false;
            Value r = vm.invokeBuiltinMethod(a[0], vm.str("encode"), argc - 1, a + 1, kw, found);
            return r;
        }
        if (a[0].isBool()) return vm.bytes(std::string(a[0].b() ? 1 : 0, 0));
        if (a[0].isNum()) {
            int64_t n = vm.intArg(a[0], "bytes");
            if (n < 0) vm.fail("ValueError", "negative count");
            if ((uint64_t)n > vm.limits.maxString) vm.error("bytes object too large");
            return vm.bytes(std::string((size_t)n, '\0'));
        }
        std::string out;
        for (auto& x : Rooted<ValVec>(vm, toVec(vm, a[0]))) {
            int64_t b = vm.intArg(x, "bytes");
            if (b < 0 || b > 255) vm.fail("ValueError", "bytes must be in range(0, 256)");
            out += (char)b;
        }
        return vm.bytes(out);
    };
    def("bytes", makeBytes);
    def("bytearray", [makeBytes](VM& vm, int argc, Value* a, const KwArgs* kw) {
        Value b = makeBytes(vm, argc, a, kw);
        if (argc && a[0].isObj() && b.o() == a[0].o()) b = vm.bytes(((ObjBytes*)b.o())->data);
        if (!is(b, OT::Bytes)) vm.fail("TypeError", "__bytes__ returned non-bytes");
        ((ObjBytes*)b.o())->mut = true;
        return b;
    });
    /** Attribute getter of a named tuple: the field's position is fixed. */
    def("__tuple_field", [](VM& vm, int, Value* a, const KwArgs*) {
        const size_t i = (size_t)vm.intArg(a[0], "field");
        return Value::obj(vm.alloc<ObjDesc>(ObjDesc::Property, Value::obj(vm.alloc<ObjNative>("field", [i](VM& vm, int argc, Value* a, const KwArgs*) {
            if (argc != 1 || !is(a[0], OT::List) || i >= arg<ObjList>(a[0])->v.size()) vm.fail("AttributeError", "not a named tuple");
            return arg<ObjList>(a[0])->v[i];
        }))));
    });
    def("__urandom", [](VM& vm, int argc, Value* a, const KwArgs*) {          // unpredictable bytes of the system
        needArgs(vm, "urandom", argc, 1, 1);
        const int64_t n = vm.intArg(a[0], "urandom");
        if (n < 0 || n > 1 << 24) vm.fail("ValueError", "urandom: bad size");
        static thread_local std::random_device rd;
        std::string s;
        while ((int64_t)s.size() < n) { const auto x = rd(); for (int k = 0; k < 4 && (int64_t)s.size() < n; k++) s += (char)(x >> (8 * k)); }
        return vm.bytes(std::move(s));
    });
    def("globals", [](VM& vm, int, Value*, const KwArgs*) { return Value::obj(vm.moduleGlobals()); });
    def("locals", [](VM& vm, int, Value*, const KwArgs*) {
        if (!vm.frames.empty()) {                    // in the body of a class: what it has defined so far
            auto& f = vm.frames.back();
            for (int i = f.cl->fn->nlocals; i-- > 0;) {
                const Value v = vm.stack[f.base + (size_t)i];
                if (!is(v, OT::Class) || !((ObjClass*)v.o())->open) continue;
                auto* c = (ObjClass*)v.o();
                if (!c->ns.isNil()) return c->ns;
                ObjDict* d = vm.dict();
                if (c->module) d->set(vm.strv("__module__"), Value::obj(c->module));
                d->set(vm.strv("__qualname__"), Value::obj(c->qualname()));
                for (auto* k : c->order) if (auto it = c->methods.find(k); it != c->methods.end()) d->set(Value::obj(k), it->second);
                return Value::obj(d);
            }
        }
        if (vm.frames.empty() || vm.frames.back().cl->fn->name == vm.frames.back().cl->fn->file) return Value::obj(vm.moduleGlobals());
        auto& f = vm.frames.back();
        ObjDict* d = vm.dict();
        for (size_t i = 0; i < f.cl->fn->localNames.size(); i++) {
            auto& n = f.cl->fn->localNames[i];
            if (!n.empty() && n.rfind("__with_", 0) != 0 && n.rfind("__match_", 0) != 0 && !vm.stack[f.base + i].isUnset()) d->set(vm.strv(n), vm.stack[f.base + i]);
        }
        return Value::obj(d);
    });
    def("__is_module", [](VM&, int, Value* a, const KwArgs*) { return Value::boolean(moduleDict(a[0]) != nullptr); });
    def("__new_module", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "module", argc, 2, 2);
        ObjDict* d = vm.dict();
        d->set(vm.strv("__name__"), a[0]);
        d->set(vm.strv("__doc__"), a[1]);
        for (const char* n : {"__package__", "__loader__", "__spec__"}) d->set(vm.strv(n), Value::nil());
        return vm.moduleOf(d);
    });
    def("__annotated", [](VM& vm, int, Value*, const KwArgs*) {               // a module with `name: type` in it starts
        ObjDict* g = vm.moduleGlobals();
        const Value k = vm.strv("__annotations__");
        if (!g->find(k)) g->set(k, Value::obj(vm.dict()));
        return Value::nil();
    });
    def("__annotation", [](VM& vm, int argc, Value* a, const KwArgs*) {       // value of a type annotation, or its text
        size_t fr = vm.frames.size(), st = vm.sp, hd = vm.handlers.size();
        try { return vm.callValue(a[0], 0, nullptr); }
        catch (VxError& e) {
            if (e.fatal) throw;
            vm.closeUpvals(st); vm.frames.resize(fr); vm.sp = st; vm.handlers.resize(hd);
            return a[1];
        }
    });
    static const auto mapLines = [](VM& vm, ObjFunc* fn, const ValVec& map) {         // code made from a tree: lines of its text → lines of the tree
        std::vector<ObjFunc*> todo{fn};
        while (!todo.empty()) {
            ObjFunc* f = todo.back();
            todo.pop_back();
            const auto real = [](std::string& s) {         // names that are no names in source text: see _Writer.name in ast.vx
                for (size_t p; (p = s.find("__vxn_")) != std::string::npos;) {
                    size_t e = p + 6;
                    std::string t;
                    while (e + 1 < s.size() && s[e] != '_') { t += (char)std::stoi(s.substr(e, 2), nullptr, 16); e += 2; }
                    s = s.substr(0, p) + t + s.substr(std::min(s.size(), e + 1));
                }
            };
            real(f->name);
            real(f->qual);
            for (auto& n : f->localNames) real(n);
            for (auto*& n : f->paramNames) if (n->s.rfind("__vxn_", 0) == 0) { std::string s = n->s; real(s); n = vm.str(s); }
            for (auto& c : f->consts) if (is(c, OT::Str) && ((ObjStr*)c.o())->s.rfind("__vxn_", 0) == 0) { std::string s = ((ObjStr*)c.o())->s; real(s); c = vm.strv(s); }
            auto place = [&](int& l) { if (l < 0) l = -l; else if (l >= 1 && (size_t)l <= map.size() && map[(size_t)l - 1].isNum()) l = (int)map[(size_t)l - 1].n(); };
            for (auto& l : f->lines) place(l);
            place(f->firstLine);
            for (auto& c : f->consts) if (c.isObj() && c.o()->type == OT::Func) todo.push_back((ObjFunc*)c.o());
        }
    };
    auto codeObject = [](VM& vm, ObjDict* d) {
        Value a[1] = {Value::obj(d)};
        return vm.callValue(vm.getAttr(vm.importModule(vm.str("_types")), vm.str("_code_from")), 1, a);
    };
    // __cell(function, i[, value]): the variable i of a closure; the one after the last is the class of a method
    def("__cell", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 2 || !is(a[0], OT::Closure)) vm.fail("TypeError", "not a function");
        auto* c = arg<ObjClosure>(a[0]);
        const size_t i = (size_t)vm.intArg(a[1], "cell");
        if (i > c->up.size()) vm.fail("IndexError", "no such cell");
        if (argc > 2) {
            if (i < c->up.size()) *c->up[i]->loc = a[2];
            else if (is(a[2], OT::Class)) c->owner = arg<ObjClass>(a[2]);
            return Value::nil();
        }
        const Value v = i < c->up.size() ? *c->up[i]->loc : c->owner ? Value::obj(c->owner) : Value::unset();
        if (v.isUnset()) vm.fail("ValueError", "Cell is empty");
        return v;
    });
    def("__code_of", [codeObject](VM& vm, int, Value* a, const KwArgs*) {
        if (!is(a[0], OT::Closure)) vm.fail("TypeError", "not a function");
        auto* f = arg<ObjClosure>(a[0])->fn;
        ObjDict* d = vm.dict();
        VM::RootScope keep(vm);
        vm.roots.push_back(Value::obj(d));
        auto put = [&](const char* k, Value v) { d->set(vm.strv(k), v); };
        put("co_name", vm.strv(f->name)); put("co_qualname", vm.strv(f->qualname())); put("co_filename", vm.strv(f->file));
        put("co_firstlineno", Value::num(f->firstLine));
        put("co_argcount", Value::num(f->npos)); put("co_posonlyargcount", Value::num(f->posOnly)); put("co_kwonlyargcount", Value::num(f->nparams - f->npos));
        put("co_flags", Value::num(3 + (f->varargs >= 0 ? 4 : 0) + (f->varkw >= 0 ? 8 : 0) + (f->async == ObjFunc::Coroutine ? 128 : f->async == ObjFunc::AsyncGen ? 512 : f->isGenerator ? 32 : 0)));
        put("co_nlocals", Value::num(f->nlocals));
        ObjList* names = vm.list(); names->tuple = true;
        for (auto* n : f->paramNames) names->v.push_back(Value::obj(n));
        for (int s : {f->varargs, f->varkw}) if (s >= 0) names->v.push_back(vm.strv(f->localNames[(size_t)s]));
        put("co_varnames", Value::obj(names));
        ObjList* freeNames = vm.list(); freeNames->tuple = true;
        put("co_freevars", Value::obj(freeNames));
        for (size_t i : f->freeOrder(f->usesClass && arg<ObjClosure>(a[0])->owner)) freeNames->v.push_back(vm.strv(i < f->upNames.size() ? f->upNames[i] : "__class__"));
        ObjList* defs = vm.list();              // parameter → index of its default (VX): used by inspect
        for (int16_t i : f->defIdx) defs->v.push_back(Value::num(i));
        put("co_defaults", Value::obj(defs));
        put("_function", a[0].isObj() && a[0].o()->type == OT::Bound ? arg<ObjBound>(a[0])->method : a[0]);
        put("co_doc", f->doc ? Value::obj(f->doc) : Value::nil());
        return codeObject(vm, d);
    });
    // eval / exec / compile: VX source run inside the same VM with the same limits
    auto runSource = [](VM& vm, const char* what, int argc, Value* a, const KwArgs* kw, const bool result) -> Value {
        bool expr = result;
        needArgs(vm, what, argc, 1, 3);
        Value gv = argc > 1 ? a[1] : kwarg(kw, "globals"), lv = argc > 2 ? a[2] : kwarg(kw, "locals");
        ObjFunc* fn = nullptr;
        ObjDict* g = gv.isObj() && gv.o()->type == OT::Dict ? (ObjDict*)gv.o() : vm.moduleGlobals();
        if (!gv.isNil() && !(gv.isObj() && gv.o()->type == OT::Dict)) vm.fail("TypeError", std::string(what) + "() globals must be a dict");
        if (gv.isNil() && lv.isNil()) lv = vm.callValue(vm.global("locals"), 0, nullptr);
        const bool separate = !lv.isNil() && !(lv.isObj() && lv.o() == g);          // new names go to `locals`, functions see the globals
        if (separate && (lv.isNum() || lv.isBool() || is(lv, OT::Str) || is(lv, OT::List))) vm.fail("TypeError", "locals must be a mapping");
        std::string src, name = "<string>";
        Value lineMap;
        bool single = false;
        if (a[0].isObj() && a[0].o()->type == OT::Inst && arg<ObjInst>(a[0])->fields.count(vm.str("co_source"))) {               // compile(...)
            src = vm.toStr(vm.getAttr(a[0], vm.str("co_source")));
            name = vm.toStr(vm.getAttr(a[0], vm.str("co_filename")));
            if (arg<ObjInst>(a[0])->fields.count(vm.str("co_mode"))) { const std::string mode = vm.toStr(vm.getAttr(a[0], vm.str("co_mode"))); expr = mode == "eval"; single = mode == "single"; }
            if (arg<ObjInst>(a[0])->fields.count(vm.str("co_linemap"))) lineMap = vm.getAttr(a[0], vm.str("co_linemap"));
        } else if (is(a[0], OT::Bytes)) src = arg<ObjBytes>(a[0])->data;
        else if (is(a[0], OT::Str)) src = arg<ObjStr>(a[0])->s;
        else vm.fail("TypeError", std::string(what) + "() arg 1 must be a string, bytes or code object");
        ObjDict* saved = vm.compilingGlobals;
        vm.compilingGlobals = g == vm.globals ? nullptr : g;
        struct Show { VM& vm; bool was; ~Show() { vm.showValues = was; } } show{vm, vm.showValues};
        vm.showValues = single;
        struct From { VM& vm; bool was; ~From() { vm.fromProgram = was; } } from{vm, vm.fromProgram};
        vm.fromProgram = true;
        try { fn = compile(vm, src, name, expr, separate); }
        catch (VxError& e) { vm.compilingGlobals = saved; if (e.kind.empty()) vm.fail("SyntaxError", std::string(e.what()) + " (" + name + ", line " + std::to_string(e.line) + ")"); throw; }
        vm.compilingGlobals = saved;
        if (is(lineMap, OT::List)) { mapLines(vm, fn, ((ObjList*)lineMap.o())->v); vm.sources.erase(name); }        // the text was made from a tree: its lines are not those of the file
        {
            VM::RootScope keep(vm);
            for (Value v : {gv, lv, Value::obj(g), Value::obj(vm.alloc<ObjClosure>(fn))}) vm.roots.push_back(v);
            const Value run = vm.roots.back();
            Value self;
            if (separate) {
                auto* c = vm.alloc<ObjClass>(vm.str("<locals>"));
                c->scope = true;
                c->ns = lv;
                vm.roots.push_back(self = Value::obj(c));
            }
            vm.showValues = vm.fromProgram = false;
            VM::GcOpen open(vm);
            const Value out = vm.callValue(run, separate ? 1 : 0, &self);
            return expr && result ? out : Value::nil();
        }
    };
    def("eval", [runSource](VM& vm, int argc, Value* a, const KwArgs* kw) { return runSource(vm, "eval", argc, a, kw, true); });
    def("exec", [runSource](VM& vm, int argc, Value* a, const KwArgs* kw) { return runSource(vm, "exec", argc, a, kw, false); });
    def("compile", [codeObject](VM& vm, int argc, Value* a, const KwArgs* kw) {
        needArgs(vm, "compile", argc, 1, 6);
        Value lineMap;
        const Value flags = argc > 3 ? a[3] : kwarg(kw, "flags");
        const bool isTree = a[0].isObj() && a[0].o()->type == OT::Inst && vm.modules->find(vm.strv("ast")) && arg<ObjInst>(a[0])->cls->isSubclassOf((ObjClass*)vm.getAttr(vm.importModule(vm.str("ast")), vm.str("AST")).o());
        if (isTree || (flags.isNum() && ((int64_t)flags.n() & 1024))) {
            Value file = argc > 1 ? a[1] : kwarg(kw, "filename"), m = argc > 2 ? a[2] : kwarg(kw, "mode"), args[3] = {a[0], file.isNil() ? vm.strv("<unknown>") : file, m.isNil() ? vm.strv("exec") : m};
            const Value ast = vm.importModule(vm.str("ast"));
            if (!isTree) return vm.callValue(vm.getAttr(ast, vm.str("parse")), 3, args);
            if (flags.isNum() && ((int64_t)flags.n() & 1024)) return a[0];
            const Value t = vm.callValue(vm.getAttr(ast, vm.str("_compile")), 3, args);
            VM::RootScope keep(vm);
            vm.roots.push_back(t);
            Value again[3] = {((ObjList*)t.o())->v[0], args[1], args[2]};
            const Value code = vm.callValue(vm.global("compile"), 3, again);
            vm.setAttr(code, vm.str("co_linemap"), ((ObjList*)t.o())->v[1]);
            return code;
        }
        std::string src = is(a[0], OT::Bytes) ? arg<ObjBytes>(a[0])->data : asStr(vm, a[0], "compile")->s, name = argc > 1 ? vm.toStr(a[1]) : "<string>";
        Value mode = argc > 2 ? a[2] : kwarg(kw, "mode");
        const std::string kind = mode.isNil() ? "exec" : vm.toStr(mode);
        if (kind != "exec" && kind != "eval" && kind != "single") vm.fail("ValueError", "compile() mode must be 'exec', 'eval' or 'single'");
        struct From { VM& vm; bool was; ~From() { vm.fromProgram = was; } } from{vm, vm.fromProgram};
        vm.fromProgram = true;
        try { compile(vm, src, name, kind == "eval"); }
        catch (VxError& e) { if (e.kind.empty()) vm.fail("SyntaxError", std::string(e.what()) + " (" + name + ", line " + std::to_string(e.line) + ")"); throw; }
        ObjDict* d = vm.dict();
        VM::RootScope keep(vm);
        vm.roots.push_back(Value::obj(d));
        auto put = [&](const char* k, Value v) { d->set(vm.strv(k), v); };
        put("co_mode", vm.strv(kind)); put("co_source", vm.text(src)); put("co_filename", vm.text(name)); put("co_name", vm.strv("<module>")); put("co_qualname", vm.strv("<module>")); put("co_firstlineno", Value::num(1));
        for (const char* k : {"co_argcount", "co_posonlyargcount", "co_kwonlyargcount", "co_nlocals", "co_flags"}) put(k, Value::num(0));
        return codeObject(vm, d);
    });
    def("__import__", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        ObjStr* n = vm.intern(asStr(vm, argc ? a[0] : Value::nil(), "__import__"));
        Value m = vm.importModule(n);
        const size_t dot = n->s.find('.');
        const Value from = argc > 3 ? a[3] : kwarg(kw, "fromlist");
        return vm.truthy(from) ? m : dot == std::string::npos ? m : vm.importModule(vm.str(n->s.substr(0, dot)));
    });
    def("anext", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "anext", argc, 1, 2);
        if (argc == 2) { if (!vm.truthy(vm.callValue(vm.global("callable"), 1, a))) vm.fail("TypeError", "iter(v, w): v must be callable"); Value args[2] = {a[0], a[1]}; return vm.callValue(vm.global("__anext_default"), 2, args); }
        return vm.callValue(vm.getAttr(a[0], vm.str("__anext__")), 0, nullptr);
    });
    def("aiter", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "aiter", argc, 1, 1); Value two[2] = {a[0], Value::obj(vm.str("__aiter__"))}; if (!vm.truthy(vm.callValue(vm.global("hasattr"), 2, two))) vm.fail("TypeError", "'" + std::string(vm.typeName(a[0])) + "' object is not an async iterable"); return vm.callValue(vm.getAttr(a[0], vm.str("__aiter__")), 0, nullptr); });
    def("__weak", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "ref", argc, 2, 2);
        const bool ok = a[0].isObj() && (a[0].o()->sub == 1 || a[0].o()->type == OT::Inst || a[0].o()->type == OT::Class || a[0].o()->type == OT::Closure || a[0].o()->type == OT::Gen || a[0].o()->type == OT::Native || a[0].o()->type == OT::Bound
            || a[0].o()->type == OT::Module || (a[0].o()->type == OT::Dict && arg<ObjDict>(a[0])->isSet));
        if (!ok) vm.fail("TypeError", std::string("cannot create weak reference to '") + vm.typeName(a[0]) + "' object");
        auto* w = vm.alloc<ObjWeak>(a[0].o(), a[1].isObj() ? a[1].o() : nullptr);
        vm.weaks.push_back(w);
        return Value::obj(w);
    });
    def("__gen_started", [](VM&, int, Value* a, const KwArgs*) { return Value::boolean(is(a[0], OT::Gen) && (arg<ObjGen>(a[0])->running || arg<ObjGen>(a[0])->ip > 0)); });
    def("__super_fail", [](VM& vm, int, Value*, const KwArgs*) -> Value { vm.fail("RuntimeError", "super(): no arguments"); });
    def("__super_attr", [](VM& vm, int, Value* a, const KwArgs*) {
        if (!is(a[1], OT::Class)) vm.fail("TypeError", "super() argument 1 must be a type, not " + std::string(vm.typeName(a[1])));
        return vm.superAttr(a[0], arg<ObjClass>(a[1]), vm.intern(asStr(vm, a[2], "super")));
    });
    def("__weak_get", [](VM&, int, Value* a, const KwArgs*) { return is(a[0], OT::Weak) && arg<ObjWeak>(a[0])->target ? Value::obj(arg<ObjWeak>(a[0])->target) : Value::nil(); });
    def("__gc_collect", [](VM& vm, int, Value*, const KwArgs*) {
        // Safe only when no other native function is waiting with values the collector cannot see
        size_t before = vm.nobjects;
        if (vm.nativeDepth <= 1 && (vm.contexts.empty() || !vm.gcBlocked())) vm.gc(true); else { vm.gcPending = true; return Value::num(0); }
        size_t freed = before - vm.nobjects;
        vm.runWeakCallbacks();
        return Value::num((double)freed);
    });
    // [(file, line, function, module name, module globals), …] of the running functions, innermost first
    def("__stack", [](VM& vm, int, Value*, const KwArgs*) {
        ObjList* out = vm.list();
        for (size_t i = vm.frames.size(); i-- > 0;) {
            auto& f = vm.frames[i];
            auto* fn = f.cl->fn;
            size_t at = (size_t)(f.ip - fn->code.data());
            if (at) at--;
            ObjDict* g = fn->globals ? fn->globals : vm.globals;
            Value* mn = g->find(vm.strv("__name__"));
            out->v.push_back(newList(vm, {vm.strv(fn->file), Value::num(at < fn->lines.size() ? fn->lines[at] : 0), vm.strv(fn->name == fn->file ? "<module>" : fn->name), mn ? *mn : vm.strv("__main__"), Value::obj(g)}, true));
        }
        return Value::obj(out);
    });
    // [(file, line, function), …] of a handled error, outermost first
    def("__exc_trace", [](VM& vm, int, Value* a, const KwArgs*) {
        ObjList* out = vm.list();
        auto* aux = is(a[0], OT::Inst) ? (Obj*)arg<ObjInst>(a[0])->aux : nullptr;
        auto* l = aux && aux->type == OT::List ? (ObjList*)aux : nullptr;
        if (l) for (size_t i = l->v.size(); i >= 2; i -= 2) {
            if (!is(l->v[i - 2], OT::Func)) continue;
            auto* f = (ObjFunc*)l->v[i - 2].o();
            out->v.push_back(newList(vm, {vm.strv(f->file), l->v[i - 1], vm.strv(f->name == f->file ? "<module>" : f->name), Value::obj(f->globals ? f->globals : vm.globals), Value::obj(vm.alloc<ObjClosure>(f))}, true));
        }
        return Value::obj(out);
    });
    def("__exc_last_tb", [](VM&, int argc, Value* a, const KwArgs*) {
        auto* l = argc == 1 && is(a[0], OT::Inst) ? (ObjList*)arg<ObjInst>(a[0])->aux : nullptr;
        return l && l->type == OT::List && l->v.size() >= 2 && is(l->v[0], OT::Inst) ? l->v[0] : Value::nil();
    });
    def("__exc_set_trace", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 2 || !is(a[0], OT::Inst)) vm.fail("TypeError", "expected an exception and a traceback");
        auto* in = arg<ObjInst>(a[0]);
        in->fields.erase(vm.str("__traceback__"));
        in->fields.touch();
        if (a[1].isNil()) { in->aux = nullptr; return Value::nil(); }
        if (!is(a[1], OT::Inst) || arg<ObjInst>(a[1])->cls->name->s != "traceback") vm.fail("TypeError", "__traceback__ must be a traceback or None");
        VM::RootScope scope(vm);
        ObjList* l = vm.list();
        vm.roots.push_back(Value::obj(l));
        std::vector<std::pair<ObjFunc*, Value>> t;
        Value tb = a[1];
        for (int i = 0; i < 2000 && is(tb, OT::Inst); i++) {
            const Value frame = vm.getAttr(tb, vm.str("tb_frame")), code = vm.getAttr(frame, vm.str("f_code"));
            if (is(code, OT::Inst)) if (auto it = ((ObjInst*)code.o())->fields.find(vm.str("_function")); it != ((ObjInst*)code.o())->fields.end() && is(it->second, OT::Closure)) {        // a frame VX has made
                const Value line = vm.getAttr(tb, vm.str("tb_lineno"));
                t.push_back({((ObjClosure*)it->second.o())->fn, line.isNum() ? line : Value::num(0)});
                vm.roots.push_back(it->second);
                tb = vm.getAttr(tb, vm.str("tb_next"));
                continue;
            }
            auto* f = vm.alloc<ObjFunc>();
            vm.roots.push_back(Value::obj(f));
            f->file = vm.toStr(vm.getAttr(code, vm.str("co_filename")));
            f->name = vm.toStr(vm.getAttr(code, vm.str("co_name")));
            if (f->name == "<module>") f->name = f->file;
            const Value line = vm.getAttr(tb, vm.str("tb_lineno"));
            t.push_back({f, line.isNum() ? line : Value::num(0)});
            tb = vm.getAttr(tb, vm.str("tb_next"));
        }
        l->v = {a[1], Value::num((double)(2 * t.size() + 2))};
        for (size_t i = t.size(); i-- > 0;) { l->v.push_back(Value::obj(t[i].first)); l->v.push_back(t[i].second); }
        in->aux = l;
        return Value::nil();
    });
    // __plain(f, name): f as a built-in function: in a class it does not become a method (hashlib.sha256 …)
    def("__plain", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "__plain", argc, 2, 2);
        const Value f = a[0];
        auto* n = vm.holding(vm.toStr(a[1]), f, [f](VM& vm, int argc, Value* args, const KwArgs* kw) { return vm.callValue(f, argc, args, kw); });
        n->plain = true;
        return Value::obj(n);
    });
    def("__exc_text", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 1 || !is(a[0], OT::Inst)) return vm.text("NoneType: None\n");
        VxError e("");
        e.payload = a[0];
        return vm.text(vm.traceText(e));
    });
    def("__exc_current", [](VM& vm, int, Value*, const KwArgs*) { return vm.curExc; });
    def("__source_line", [](VM& vm, int, Value* a, const KwArgs*) {
        auto s = vm.sources.find(vm.toStr(a[0]));
        int64_t line = vm.intArg(a[1], "line");
        if (s == vm.sources.end() || line < 1) return vm.text("");
        size_t p = 0;
        for (int64_t i = 1; i < line; i++) { p = s->second.find('\n', p); if (p == std::string::npos) return vm.text(""); p++; }
        return vm.text(s->second.substr(p, s->second.find('\n', p) - p));
    });
    def("__match_rest", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (!is(a[0], OT::Dict)) vm.fail("TypeError", "match: not a mapping");
        ObjDict* d = vm.dict();
        auto* s = arg<ObjDict>(a[0]);
        d->copyFrom(s);
        for (int i = 1; i < argc; i++) d->erase(a[i]);
        return Value::obj(d);
    });
    /** Positional sub-pattern of a class pattern: case int(x) captures the value itself. */
    def("__match_get", [](VM& vm, int, Value* a, const KwArgs*) { return a[1].isNil() ? a[0] : vm.getAttr(a[0], vm.intern(asStr(vm, a[1], "match"))); });

    // ---- helpers used by `match` patterns (generated code; names start with __)
    def("__match_seq", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (!a[0].isObj() || a[0].o()->type != OT::List) return Value::boolean(false);     // list/tuple only (not str/bytes)
        int64_t n = (int64_t)arg<ObjList>(a[0])->v.size(), want = vm.intArg(a[1], "match");
        return Value::boolean(vm.truthy(a[2]) ? n >= want : n == want);
    });
    def("__match_map", [](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(a[0].isObj() && a[0].o()->type == OT::Dict && !arg<ObjDict>(a[0])->isSet); });
    def("__match_is", [](VM& vm, int, Value* a, const KwArgs*) { return Value::boolean(a[0].t() == a[1].t() && (a[0].isNil() || (a[0].isBool() && a[0].b() == a[1].b()))); });
    def("__match_arg", [](VM& vm, int, Value* a, const KwArgs*) {
        if (a[0].isObj() && ((a[0].o()->type == OT::Native && arg<ObjNative>(a[0])->isType) || (a[0].o()->type == OT::Class && arg<ObjClass>(a[0])->nat && !arg<ObjClass>(a[0])->lookup(vm.str("__match_args__")))) && vm.intArg(a[1], "match") == 0) return Value::nil();
        if (!a[0].isObj() || a[0].o()->type != OT::Class) vm.fail("TypeError", "match: class pattern needs a class");
        Value* ma = arg<ObjClass>(a[0])->lookup(vm.str("__match_args__"));
        int64_t i = vm.intArg(a[1], "match");
        if (!ma || !ma->isObj() || ma->o()->type != OT::List || i < 0 || i >= (int64_t)((ObjList*)ma->o())->v.size())
            vm.fail("TypeError", arg<ObjClass>(a[0])->name->s + "() accepts " + std::to_string(ma && ma->isObj() && ma->o()->type == OT::List ? ((ObjList*)ma->o())->v.size() : 0) + " positional sub-patterns (set __match_args__)");
        return ((ObjList*)ma->o())->v[(size_t)i];
    });

    // ---- iterators: iter(x), next(it[, default])
    def("iter", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc == 2) { if (!vm.truthy(vm.callValue(vm.global("callable"), 1, a))) vm.fail("TypeError", "iter(v, w): v must be callable"); Value args[2] = {a[0], a[1]}; return vm.callValue(vm.global("__call_iter"), 2, args); }
        if (argc != 1) vm.fail("TypeError", "iter() takes 1 or 2 arguments");
        if (a[0].isObj() && (a[0].o()->type == OT::Gen || a[0].o()->type == OT::Lazy)) return a[0];
        if (a[0].isObj() && a[0].o()->type != OT::Class && vm.opClass(a[0])) {         // the object's own iterator, so that its other methods stay reachable
            bool done = false;
            Value r = vm.instanceOp(a[0], "__iter__", Value::nil(), done);
            if (done && r.isObj() && r.o()->type == OT::Inst) return r;
            if (done) return vm.iterate(r);
        }
        if (a[0].isObj() && a[0].o()->type == OT::Iter) return a[0];
        return vm.iterate(a[0]);
    });
    def("next", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 1 || argc > 2) vm.fail("TypeError", "next() takes 1 or 2 arguments");
        Value x = Value::nil();
        bool has;
        if (a[0].isObj() && a[0].o()->type == OT::Gen) has = vm.resumeGen(arg<ObjGen>(a[0]), x);
        else if (a[0].isObj() && a[0].o()->type == OT::Iter) has = vm.iterNext(arg<ObjIter>(a[0]), x);
        else if (a[0].isObj() && a[0].o()->type == OT::Lazy) { ObjIter tmp(a[0]); has = vm.iterNext(&tmp, x); }
        else if (a[0].isObj() && a[0].o()->type == OT::Inst) {
            if (!arg<ObjInst>(a[0])->cls->lookup(vm.str("__next__"))) vm.fail("TypeError", std::string("'") + vm.typeName(a[0]) + "' object is not an iterator");
            if (argc == 1) { bool done = false; return vm.instanceOp(a[0], "__next__", Value::nil(), done); }
            ObjIter tmp(a[0]);
            has = vm.iterNext(&tmp, x);
        }
        else vm.fail("TypeError", std::string("'") + vm.typeName(a[0]) + "' object is not an iterator");
        if (has) return x;
        if (argc > 1) return a[1];
        vm.stopIteration(a[0].isObj() && a[0].o()->type == OT::Gen ? x : Value::nil());
    });

    // ---- Vec3: native vector (Vec3(), Vec3(x, y, z), Vec3((x, y, z)), Vec3(other))
    def("Vec3", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        double c[3] = {0, 0, 0};
        if (argc == 1 && a[0].isObj() && a[0].o()->type == OT::Vec) { auto* w = arg<ObjVec>(a[0]); return vm.vec(w->x, w->y, w->z); }
        if (argc == 1 && a[0].isObj() && a[0].o()->type == OT::List) {
            auto& l = arg<ObjList>(a[0])->v;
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

    // ---- the part of the language written in VX: error classes and events
    run(LANG_PRELUDE, "vx");
    objectClass = (ObjClass*)global("object").o();
    installObject();
    struct Count { const char* names; uint8_t lo, hi; };
    for (const Count& c : {Count{"sorted reversed abs bin oct hex chr ord callable hash id len ascii repr any all", 1, 1}, Count{"bool list tuple set frozenset float", 0, 1}, Count{"divmod isinstance issubclass hasattr delattr", 2, 2},
                           Count{"iter", 1, 2}, Count{"bytes bytearray str", 0, 3}, Count{"int round format", 0, 2}, Count{"setattr", 3, 3}, Count{"getattr", 2, 3}, Count{"next", 1, 2}, Count{"sum", 1, 2}, Count{"max min", 1, 255}}) {
        std::istringstream in(c.names);
        for (std::string n; in >> n;) if (Value* f = globals->find(strv(n)); f && is(*f, OT::Native)) { auto* nf = (ObjNative*)f->o(); nf->minArgs = c.lo; nf->maxArgs = c.hi; }
    }
    {
        std::istringstream in("bin oct hex chr ord callable hash id len ascii repr any all bool list tuple set frozenset float divmod isinstance issubclass hasattr delattr iter setattr getattr next abs range filter dir vars reversed");
        for (std::string n; in >> n;) if (Value* f = globals->find(strv(n)); f && is(*f, OT::Native)) ((ObjNative*)f->o())->noKeywords = true;
    }
    sliceClass = (ObjClass*)global("slice").o();
    setGlobal("__debug__", Value::boolean(true));
    setGlobal("__type", global("type"));
    setGlobal("__isinstance", global("isinstance"));
    setGlobal("__hasattr", global("hasattr"));
    setGlobal("__list", global("list"));
    setGlobal("__BaseException", global("BaseException"));
    for (const char* n : {"SystemError", "ReferenceError", "FloatingPointError", "BaseException", "Exception", "StopAsyncIteration", "UnboundLocalError", "LookupError", "ArithmeticError", "MemoryError", "KeyboardInterrupt", "BrokenPipeError", "ConnectionResetError", "ConnectionRefusedError", "ConnectionAbortedError", "InterruptedError", "BlockingIOError", "ChildProcessError", "ProcessLookupError", "IsADirectoryError", "NotADirectoryError", "BufferError", "UnicodeError",
                          "Error", "RecursionError", "UnicodeDecodeError", "UnicodeEncodeError", "FileExistsError", "PermissionError", "ModuleNotFoundError", "TimeoutError", "ConnectionError", "EOFError", "SyntaxError", "ValueError", "TypeError", "KeyError", "IndexError", "RuntimeError", "ZeroDivisionError",
                          "StopIteration", "AttributeError", "NotImplementedError", "AssertionError", "ImportError", "NameError", "OSError", "FileNotFoundError", "OverflowError", "GeneratorExit", "SystemExit"}) {
        Value c = global(n);
        if (c.isObj() && c.o()->type == OT::Class) errClasses[n] = (ObjClass*)c.o();
    }
    notImplemented = global("NotImplemented");
    for (const char* n : {"int", "float", "str", "bool", "list", "tuple", "dict", "set", "frozenset", "range", "bytes", "bytearray", "type", "enumerate", "zip", "map", "filter",
                          "reversed", "property", "staticmethod", "classmethod", "Vec3"}) {
        auto* t = (ObjNative*)global(n).o();
        t->isType = true;
        typeObjs[n] = t;
    }
    setGlobal("__name__", strv("__main__"));
}

}  // namespace vx
