// The VX virtual machine: bytecode execution, objects, garbage collection.
#include <unordered_set>
#include <utility>
#include <charconv>
#if defined(__ANDROID__)
#include <sys/mman.h>
#include <unistd.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>

#include "ops.h"
#include "unicode.h"
#include <unordered_set>
#include <utility>

#include "vx.h"
#include "jit.h"

namespace vx {

// ====================================================================== values

[[noreturn]] void ObjDict::changedDuringLookup() { throw VxError("dictionary changed size during iteration of its keys (by __eq__ or __hash__)", 0, "RuntimeError"); }

/** Hash of an instance used as a dict key / set item, like Python: the first class in the MRO that defines __hash__ or
 *  __eq__ decides. __eq__ without __hash__ makes the instance unhashable; neither → identity (or, for a class derived
 *  from a built-in type, the hash of the value: `plain` is set). */
static size_t classHash(Obj* o, ObjClass* cls, size_t& hcache, bool cached, bool* plain) {
    if (cached && hcache) return hcache;
    VM* vm = cls->vm;
    static const char *H = "__hash__", *E = "__eq__";
    ObjStr*& hk = vm->nameCache[H]; if (!hk) hk = vm->str(H);
    ObjStr*& ek = vm->nameCache[E]; if (!ek) ek = vm->str(E);
    Value* m = nullptr;
    bool eq = false;
    auto look = [&](ObjClass* c) {
        auto it = c->methods.find(hk);
        if (it != c->methods.end()) { m = &it->second; return true; }
        return eq = c->methods.count(ek) != 0;
    };
    if (cls->mro.empty()) look(cls);
    else for (ObjClass* c : cls->mro) if (look(c)) break;
    if (eq || (m && m->isNil())) throw VxError("unhashable type: '" + cls->name->s + "'", 0, "TypeError");
    if (!m) { if (plain) { *plain = true; return 0; } return std::hash<void*>()(o); }
    VM::NativeScope ns(*vm);                    // no GC: the caller may hold values that are not on the stack
    Value self = Value::obj(o);
    Value r = unbox(vm->callValue(*m, 1, &self));
    if (!isIntLike(r)) throw VxError("__hash__ method should return an integer", 0, "TypeError");
    size_t h = r.isNum() && r.n() == vm->lastHash ? vm->lastKeyHash : ValueHash()(r);
    hcache = h ? h : 1;
    return hcache;
}

static size_t hashDepth(const Value& v, int depth, bool cached);
size_t ValueHash::operator()(const Value& v) const { return hashDepth(v, 0, false); }
size_t cachedHash(const Value& v) { return hashDepth(v, 0, true); }
static size_t hashDepth(const Value& v, int depth, bool cached) {
    switch (v.t()) {
        case VT::Nil: return 0x9e3779b9;
        case VT::Bool: return numHash(v.b() ? 1.0 : 0.0);      // True == 1: the same key
        case VT::Num: { double d = v.n() == 0 ? 0.0 : v.n(); return numHash(d); }
        case VT::Obj:
            if (v.o()->sub == 1) {
                auto* si = subInfo(v.o());
                bool plain = false;
                size_t h = classHash(v.o(), si->cls, si->hcache, cached, &plain);
                if (!plain) return h;
            }
            if (v.o()->type == OT::NumBox) return hashDepth(((ObjNumBox*)v.o())->v, depth, cached);
            if (v.o()->type == OT::Str) return ((ObjStr*)v.o())->getHash();
            if (v.o()->type == OT::Bytes) {
                if (((ObjBytes*)v.o())->mut) throw VxError("unhashable type: 'bytearray'", 0, "TypeError");
                return std::hash<std::string>()(((ObjBytes*)v.o())->data) ^ 0x5bd1e995;
            }
            if (v.o()->type == OT::BigInt) return bigHash(v);
            if (v.o()->type == OT::List && ((ObjList*)v.o())->tuple) {
                size_t h = 17;
                if (depth > 32) return h;           // deeper levels do not take part in the hash (no endless recursion)
                for (auto& x : ((ObjList*)v.o())->v) h = h * 31 + hashDepth(x, depth + 1, cached);
                return h;
            }
            if (v.o()->type == OT::Inst) { auto* in = (ObjInst*)v.o(); return classHash(in, in->cls, in->hcache, cached, nullptr); }
            if (v.o()->type == OT::List) throw VxError("unhashable type: 'list'", 0, "TypeError");
            if (v.o()->type == OT::Bound) { auto* b = (ObjBound*)v.o(); return std::hash<void*>()(b->method.isObj() ? b->method.o() : nullptr) * 31 + std::hash<void*>()(b->self.isObj() ? b->self.o() : nullptr); }
            if (v.o()->type == OT::Dict) {
                auto* d = (ObjDict*)v.o();
                if (!d->isSet || !d->frozen) throw VxError(d->isSet ? "unhashable type: 'set'" : "unhashable type: 'dict'", 0, "TypeError");
                size_t h = 0x3c6ef372;
                if (depth > 32) return h;
                for (auto& x : d->keys()) h += ObjDict::mix(hashDepth(x, depth + 1, cached));      // independent of order
                return h;
            }
            if (v.o()->type == OT::Class && ((ObjClass*)v.o())->meta) {
                size_t own = 0;
                bool plain = false;
                const size_t h = classHash(v.o(), ((ObjClass*)v.o())->meta, own, false, &plain);
                if (!plain) return h;
            }
            return std::hash<void*>()(v.o());
    }
    return 0;
}

/** The class whose own __eq__/__hash__ take part in comparing keys, or null for plain values. */
static ObjClass* keyClass(const Value& v) {
    if (!v.isObj()) return nullptr;
    if (v.o()->type == OT::Inst) return ((ObjInst*)v.o())->cls;
    ObjClass* c = v.o()->sub == 1 ? subInfo(v.o())->cls : v.o()->type == OT::Class ? ((ObjClass*)v.o())->meta : nullptr;
    if (!c) return nullptr;
    VM* vm = c->vm;
    static const char* E = "__eq__";
    ObjStr*& ek = vm->nameCache[E]; if (!ek) ek = vm->str(E);
    return c->lookup(ek) ? c : nullptr;
}

static bool eqDepth(const Value& a0, const Value& b0, int depth);
bool ValueEq::operator()(const Value& a, const Value& b) const { return eqDepth(a, b, 0); }
static bool eqDepth(const Value& a0, const Value& b0, int depth) {
    if (a0.isObj() && b0.isObj() && a0.o() == b0.o()) return true;
    if (a0.isObj() || b0.isObj()) if (ObjClass* c = keyClass(a0); c || (c = keyClass(b0))) {
        // keys are equal when the hashes are equal and a == b (the hashes are already known here)
        if (hashDepth(a0, 0, true) != hashDepth(b0, 0, true)) return false;
        VM::NativeScope ns(*c->vm);
        return c->vm->equal(a0, b0);
    }
    const Value a = unbox(a0), b = unbox(b0);
    if (a.t() != b.t()) {
        if (a.t() == VT::Num && b.t() == VT::Bool) return a.n() == (b.b() ? 1.0 : 0.0);
        if (a.t() == VT::Bool && b.t() == VT::Num) return b.n() == (a.b() ? 1.0 : 0.0);
        if (a.t() == VT::Num && b.t() == VT::Obj && b.o()->type == OT::BigInt) return bigEquals(b, a.n());
        if (b.t() == VT::Num && a.t() == VT::Obj && a.o()->type == OT::BigInt) return bigEquals(a, b.n());
        return false;
    }
    switch (a.t()) {
        case VT::Nil: return true;
        case VT::Bool: return a.b() == b.b();
        case VT::Num: return a.n() == b.n();
        case VT::Obj:
            if (a.o() == b.o()) return true;
            if (a.o()->type == OT::Str && b.o()->type == OT::Str) return sameText((ObjStr*)a.o(), (ObjStr*)b.o());
            if (a.o()->type == OT::Bytes && b.o()->type == OT::Bytes) return ((ObjBytes*)a.o())->data == ((ObjBytes*)b.o())->data;
            if (a.o()->type == OT::BigInt && b.o()->type == OT::BigInt) { auto *x = (ObjBigInt*)a.o(), *y = (ObjBigInt*)b.o(); return x->neg == y->neg && x->mag == y->mag; }
            if (a.o()->type == OT::List && b.o()->type == OT::List && ((ObjList*)a.o())->tuple && ((ObjList*)b.o())->tuple) {
                auto& x = ((ObjList*)a.o())->v; auto& y = ((ObjList*)b.o())->v;
                if (x.size() != y.size()) return false;
                if (depth > 200) throw VxError("Tuple key nested too deeply");
                for (size_t i = 0; i < x.size(); i++) if (!eqDepth(x[i], y[i], depth + 1)) return false;
                return true;
            }
            if (a.o()->type == OT::Bound && b.o()->type == OT::Bound) {
                auto *x = (ObjBound*)a.o(), *y = (ObjBound*)b.o();
                return x->self.isObj() && y->self.isObj() && x->self.o() == y->self.o() && x->method.isObj() && y->method.isObj() && x->method.o() == y->method.o();
            }
            if (a.o()->type == OT::Dict && b.o()->type == OT::Dict && ((ObjDict*)a.o())->isSet && ((ObjDict*)b.o())->isSet && ((ObjDict*)a.o())->frozen && ((ObjDict*)b.o())->frozen) {
                auto *x = (ObjDict*)a.o(), *y = (ObjDict*)b.o();
                if (x->size() != y->size()) return false;
                for (auto& k : x->keys()) if (!y->find(k)) return false;
                return true;
            }
            return false;
    }
    return false;
}

int64_t ObjRange::size() const {
    if (step > 0) return stop > start ? (int64_t)std::ceil((stop - start) / step) : 0;
    return start > stop ? (int64_t)std::ceil((start - stop) / -step) : 0;
}

/** x // y for floats: the floor of the exact quotient (1.0 // 0.1 is 9, although 1.0 / 0.1 rounds to 10). */
double floorDiv(double x, double y) {
    if (!std::isfinite(x) || !std::isfinite(y)) {
        if (std::isinf(y) && std::isfinite(x)) return x == 0 ? x / y : (x < 0) != (y < 0) ? -1.0 : 0.0;
        return NAN;
    }
    double r = std::fmod(x, y), d = (x - r) / y;
    if (r != 0 && (y < 0) != (r < 0)) d -= 1.0;
    if (d == 0) return std::copysign(0.0, x / y);
    double f = std::floor(d);
    if (d - f > 0.5) f += 1.0;
    return f;
}

std::string fmtNum(double d) {
    if (std::isnan(d)) return "nan";
    if (std::isinf(d)) return d > 0 ? "inf" : "-inf";
    char b[40];
    if (d == std::floor(d) && std::fabs(d) < 1e16) {
        auto r = std::to_chars(b, b + sizeof b, (long long)d);
        return std::string(b, r.ptr);
    }
    // the shortest text that reads back as exactly the same number
    auto r = std::to_chars(b, b + sizeof b - 1, d, std::chars_format::scientific);
    *r.ptr = 0;
    std::string out, dig;
    const char* p = b;
    if (*p == '-') { out = "-"; p++; }
    for (; p < r.ptr && *p != 'e'; p++) if (*p != '.') dig += *p;
    const int e = std::atoi(p + 1), n = (int)dig.size();           // d = D.DDD × 10^e
    if (e < -4 || e >= 16) {
        out += dig[0];
        if (n > 1) out += "." + dig.substr(1);
        snprintf(b, sizeof b, "e%c%02d", e < 0 ? '-' : '+', std::abs(e));
        return out + b;
    }
    if (e < 0) return out + "0." + std::string((size_t)(-e - 1), '0') + dig;
    if (n <= e + 1) return out + dig + std::string((size_t)(e + 1 - n), '0');
    return out + dig.substr(0, (size_t)e + 1) + "." + dig.substr((size_t)e + 1);
}

// ====================================================================== VM

/** Memory for objects. A Value has 48 bits for an address: enough everywhere, except that malloc of Android puts a mark into the top byte. */
static void* takeMemory(size_t n, size_t align) {
#if defined(__ANDROID__) && defined(__aarch64__)
    const size_t page = (size_t)sysconf(_SC_PAGESIZE), size = (n + page - 1) / page * page, extra = align > page ? align : 0;
    void* m = mmap(nullptr, size + extra, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (m == MAP_FAILED) throw std::bad_alloc();
    char* p = (char*)m;
    if (extra) {
        char* q = (char*)(((uintptr_t)p + align - 1) / align * align);
        if (q > p) munmap(p, (size_t)(q - p));
        if (p + extra > q) munmap(q + size, (size_t)(p + extra - q));
        p = q;
    }
    return p;
#else
    return align > 16 ? ::operator new(n, std::align_val_t(align)) : ::operator new(n);
#endif
}
static void giveMemory(void* p, size_t n, size_t align) {
#if defined(__ANDROID__) && defined(__aarch64__)
    const size_t page = (size_t)sysconf(_SC_PAGESIZE);
    munmap(p, (n + page - 1) / page * page);
#else
    (void)n;
    if (align > 16) ::operator delete(p, std::align_val_t(align)); else ::operator delete(p);
#endif
}

VM::VM() : jitHeat(jit::heatLimit()) {
    mem.pending = &gcPending;
    mem.vm = this;
    MemCount::current() = &mem;
    stack.resize(STACK_MAX + 8);
    frames.reserve(1100);      // no reallocation: pointers to frames stay valid
    handlers.reserve(256);
    globals = new ObjDict();
    modules = new ObjDict();
    // globals and modules are not on the object list: they live as long as the VM
    s_init = str("__init__");
    s_str = str("__str__");
    s_len = str("__len__");
    s_empty = str("");
    for (int c = 0; c < 128; c++) charStr[c] = str(std::string(1, (char)c));
    builtins();

}

ObjInst* VM::newInst(ObjClass* c) {
    // room for the fields that instances of this class usually have, in the same memory block
    size_t k = std::min<size_t>(c->fieldHint, 16);
    auto* in = allocX<ObjInst>(k * sizeof(FieldMap::Entry), c);
    if (k) in->fields.useInline(in + 1, (uint32_t)k);
    if (c->flags & ObjClass::F_GETATTR) in->sub = 2;
    return in;
}

void MemCount::grow(size_t n) {
    MemCount* c = current();
    if (!c) return;
    const int64_t now = c->bytes.fetch_add((int64_t)n, std::memory_order_relaxed) + (int64_t)n;
    if (now <= c->soft) return;
    if (c->pending) *c->pending = true;
    if (now > c->hard) {
        c->bytes.fetch_sub((int64_t)n, std::memory_order_relaxed);
        VxError e("Out of memory: too much data in lists, dicts and integers");
        e.fatal = true;
        throw e;
    }
}

VM::~VM() {
    MemCount::current() = &mem;
    for (auto& f : onDestroy) f();
    std::vector<Obj*> large;
    eachObj([&](Obj* o) { if (o->pool) { o->~Obj(); ((FreeNode*)(void*)o)->zero = nullptr; } else large.push_back(o); });
    for (Obj* o : large) freeObj(o);
    delete globals;
    delete modules;
    for (Chunk* c : poolChunks) giveMemory(c, CHUNK, CHUNK);
    MemCount::current() = nullptr;
}


void VM::stackOverflow() { fail("RecursionError", "Stack overflow"); }
void VM::outOfBudget() {
    instructionsLeft = 1000;   // reserve for handling the error
    VxError e("Script ran too long without stopping (infinite loop?) – instruction limit exceeded");
    e.fatal = true;            // except cannot catch it: otherwise a script could catch the limit in an endless loop
    throw e;
}
void VM::outOfMemory() {
    VxError e("Out of memory: too many objects in the script");
    e.fatal = true;
    throw e;
}

void* VM::poolAlloc(size_t n, uint8_t& cls) {
    if (n > POOL_MAX) {
        cls = 0;
        if (poolBytes + n > limits.maxPoolBytes) outOfMemory();
        void* p = takeMemory(n, 16);
        poolBytes += n;
        bigObjs[(uintptr_t)p] = n;
        return p;
    }
    size_t c = (n + POOL_GRAN - 1) / POOL_GRAN;
    FreeNode*& head = freeLists[c];
    if (!head) {
        auto& more = avail[c];
        while (!more.empty() && !head) {
            Chunk* ch = more.back();
            more.pop_back();
            ch->waits = false;
            ch->used = true;
            head = ch->free;
            ch->free = nullptr;
        }
    }
    if (!head) {
        // a new chunk cut into blocks of this class (16-byte steps → 16-byte alignment)
        if (poolBytes + CHUNK > limits.maxPoolBytes) outOfMemory();
        auto* ch = (Chunk*)takeMemory(CHUNK, CHUNK);
        try { poolChunks.push_back(ch); } catch (...) { giveMemory(ch, CHUNK, CHUNK); throw; }
        poolBytes += CHUNK;
        *ch = Chunk{this, nullptr, 0, (uint8_t)c, true, false};
        const size_t sz = ch->step();
        for (size_t k = ch->count(); k-- > 0;) { auto* f = (FreeNode*)(void*)(ch->first() + k * sz); f->zero = nullptr; f->next = head; head = f; }
    }
    FreeNode* r = head;
    head = r->next;
    cls = (uint8_t)c;
    return r;
}

/** Gives a block back that never held an object. */
void VM::poolFree(void* p, uint8_t c, size_t big) {
    if (!c) { bigObjs.erase((uintptr_t)p); giveMemory(p, big, 16); poolBytes -= std::min(poolBytes, big); return; }
    auto* f = (FreeNode*)p;             // it came from freeLists a moment ago
    f->zero = nullptr;
    f->next = freeLists[c];
    freeLists[c] = f;
}

/** Frees a large object. */
void VM::freeObj(Obj* o) {
    if (o->type == OT::Class) classVer++;
    const size_t big = o->bigSize;
    o->~Obj();
    bigObjs.erase((uintptr_t)o);
    giveMemory(o, big, 16);
    poolBytes -= std::min(poolBytes, big);
}

void rememberOwner(const void* part) {
    VM::Chunk* c = VM::chunkOf(part);
    const size_t k = (size_t)((const char*)part - c->first()) / c->step();
    c->vm->remembered.push_back((Obj*)(void*)(c->first() + k * c->step()));
}

/** An object that lives on after a GC: from now on it is old. */
void VM::survivor(Obj* o) {
    bool always = o->sub == 1;
    if (o->pool) switch (o->type) {     // large objects are always looked at, their flags stay
        case OT::Str: case OT::Bytes: case OT::BigInt: case OT::Range: case OT::Vec: case OT::View: case OT::NumBox: case OT::Bound: break;
        case OT::List: ((ObjList*)o)->v.changed = false; break;
        case OT::Dict: ((ObjDict*)o)->settled(); break;
        case OT::Inst: ((ObjInst*)o)->fields.changed = false; break;
        default: always = true;
    }
    if (always && o->marked != 3) { o->marked = 3; others.push_back(o); }
}

void VM::sweepChunk(Chunk* ch, size_t& freed, size_t& bytes, bool full) {
    const size_t sz = ch->step();
    FreeNode* head = nullptr;
    uint32_t n = 0;
    for (size_t k = ch->count(); k-- > 0;) {
        auto* f = (FreeNode*)(void*)(ch->first() + k * sz);
        if (f->zero) {
            auto* o = (Obj*)(void*)f;
            if (o->marked) { survivor(o); continue; }
            if (o->type == OT::Str) { bytes += ((ObjStr*)o)->s.size(); if (!full && ((ObjStr*)o)->interned && !o->sub) internRemove((ObjStr*)o); }
            else if (o->type == OT::Bytes) bytes += ((ObjBytes*)o)->data.size();
            else if (o->type == OT::Class) classVer++;
            o->~Obj();
            f->zero = nullptr;
            freed++;
        }
        f->next = head;
        head = f;
        n++;
    }
    ch->free = head;
    ch->nfree = n;
    ch->used = false;
}

/** Takes a dying text out of the table; the ones after it move up, so no search stops too early. */
void VM::internRemove(ObjStr* s) {
    const size_t mask = itab.size() - 1;
    size_t i = s->hash & mask;
    while (itab[i] && itab[i] != s) i = (i + 1) & mask;
    if (!itab[i]) return;
    icount--;
    for (size_t j = i;;) {
        itab[i] = nullptr;
        for (;;) {
            j = (j + 1) & mask;
            if (!itab[j]) return;
            const size_t h = itab[j]->hash & mask;
            if (i <= j ? (h <= i || h > j) : (h <= i && h > j)) break;          // it may stand at i
        }
        itab[i] = itab[j];
        i = j;
    }
}

void VM::internInsert(ObjStr* s) {
    size_t mask = itab.size() - 1;
    size_t h = s->hash & mask;
    while (itab[h]) h = (h + 1) & mask;
    itab[h] = s;
}

ObjStr* VM::str(std::string_view s) {
    if (s.size() > INTERN_MAX) {
        if (s.size() > limits.maxString) error("String is too long");
        ObjStr* o = alloc<ObjStr>(std::string(s), 0);
        o->interned = false;
        o->hashed = false;
        strBytes += s.size();
        if (strBytes >= nextGcBytes) gcPending = true;
        return o;
    }
    size_t h = std::hash<std::string_view>()(s);
    if (!itab.empty()) {
        size_t mask = itab.size() - 1;
        for (size_t i = h & mask; itab[i]; i = (i + 1) & mask)
            if (itab[i]->hash == h && itab[i]->s == s) return itab[i];
    }
    if (s.size() > limits.maxString) error("String is too long");
    if ((icount + 1) * 2 > itab.size()) {
        std::vector<ObjStr*> old = std::move(itab);
        itab.assign(std::max<size_t>(1024, old.size() * 2), nullptr);
        for (ObjStr* x : old) if (x) internInsert(x);
    }
    ObjStr* o = alloc<ObjStr>(std::string(s), h);
    internInsert(o);
    icount++;
    // text lives outside the object pool: count it too, so string garbage triggers the GC and the memory limit
    strBytes += s.size();
    if (strBytes >= nextGcBytes) gcPending = true;
    return o;
}

ObjStr* VM::newStr(std::string s) {
    if (s.size() <= 1) {
        if (s.empty()) return s_empty;
        unsigned char c = (unsigned char)s[0];
        if (c < 128) return charStr[c];
    }
    if (s.size() > limits.maxString) error("String is too long");
    size_t n = s.size();
    ObjStr* o = alloc<ObjStr>(std::move(s), 0);
    o->interned = o->hashed = false;
    strBytes += n;
    if (strBytes >= nextGcBytes) gcPending = true;
    return o;
}

Value VM::concat(ObjStr* a, ObjStr* b) {
    const size_t n = a->s.size() + b->s.size();
    if (n <= 1) return Value::obj(a->s.empty() ? b : a);
    if (n > limits.maxString) error("String is too long");
    ObjStr* o = alloc<ObjStr>(std::string(), 0);
    o->interned = o->hashed = false;
    o->s.reserve(n);
    o->s.append(a->s).append(b->s);
    if (a->ascii == 1 && b->ascii == 1) o->ascii = 1;
    strBytes += n;
    if (strBytes >= nextGcBytes) gcPending = true;
    return Value::obj(o);
}
size_t ObjStr::chars() {
    if (isAscii()) return s.size();
    if (nchars == UINT32_MAX) {
        size_t n = 0;
        for (char c : s) n += starts(c);
        if (n > 128 && s.size() < UINT32_MAX) {
            marks.reset(new uint32_t[n / 64 + 1]);
            size_t k = 0;
            for (size_t i = 0; i < s.size(); i++) if (starts(s[i])) { if (k % 64 == 0) marks[k / 64] = (uint32_t)i; k++; }
        }
        nchars = (uint32_t)n;
    }
    return nchars;
}
size_t ObjStr::byteAt(size_t ch) {
    if (isAscii()) return std::min(ch, s.size());
    if (ch >= chars()) return s.size();
    size_t i = 0;
    if (marks) { i = marks[ch / 64]; ch %= 64; }
    while (ch > 0) if (starts(s[++i])) ch--;
    return i;
}
size_t ObjStr::charAt(size_t byte) {
    if (isAscii()) return byte;
    chars();
    size_t n = 0, i = 0;
    if (marks) { auto* e = marks.get() + (nchars + 63) / 64; auto* m = std::upper_bound(marks.get(), e, (uint32_t)std::min<size_t>(byte, UINT32_MAX - 1)); if (m != marks.get()) { m--; i = *m; n = (size_t)(m - marks.get()) * 64; } }
    for (; i < byte; i++) n += starts(s[i]);
    return n;
}

ObjList* VM::list() { return alloc<ObjList>(); }
ObjDict* VM::dict() { return alloc<ObjDict>(); }

Value VM::moduleOf(ObjDict* d) {
    if (!d->module) { d->module = alloc<ObjModule>(d); d->touch(); }
    return Value::obj(d->module);
}

ObjDict* VM::module(const std::string& name) {
    Value k = strv(name);
    if (Value* v = modules->find(k)) if (ObjDict* d = moduleDict(*v)) return d;
    ObjDict* d = dict();
    modules->set(k, moduleOf(d));
    d->set(strv("__name__"), k);
    return d;
}

void VM::error(const std::string& m) { throw VxError(m, 0); }
void VM::fail(const char* kind, const std::string& m) { throw VxError(m, 0, kind); }

void VM::failKey(Value key, const std::string& m) {
    if (!errClasses.count("KeyError")) fail("KeyError", m);
    throwValue(keyError(key, m));
}
Value VM::keyError(Value key, const std::string& m) {
    roots.push_back(key);
    Value v = makeError("KeyError", m);
    roots.push_back(v);
    ObjList* args = list(); args->tuple = true; args->v.push_back(key);
    ((ObjInst*)v.o())->fields[str("args")] = Value::obj(args);
    roots.pop_back();
    roots.pop_back();
    return v;
}

Value VM::makeError(const std::string& kind, const std::string& msg) {
    auto it = errClasses.find(kind.empty() ? "Error" : kind);
    if (it == errClasses.end()) it = errClasses.find("Error");
    if (it == errClasses.end()) return strv(msg);       // before the error classes are loaded
    ObjInst* in = alloc<ObjInst>(it->second);
    Value v = Value::obj(in);
    roots.push_back(v);
    Value m = strv(msg);
    in->fields[str("message")] = m;
    ObjList* args = list(); args->tuple = true; if (!msg.empty()) args->v.push_back(m);
    in->fields[str("args")] = Value::obj(args);
    // the fields programs look at, taken from the text of our own messages
    auto quoted = [&](size_t from) { const size_t a = msg.find('\'', from), b = a == std::string::npos ? a : msg.find('\'', a + 1); return b == std::string::npos ? std::string() : msg.substr(a + 1, b - a - 1); };
    if (kind == "ModuleNotFoundError") { in->fields[str("name")] = strv(quoted(0)); in->fields[str("msg")] = m; }
    else if (kind == "ImportError") {
        in->fields[str("msg")] = m;
        if (const size_t at = msg.find("' from '"); at != std::string::npos) { in->fields[str("name")] = strv(quoted(at + 6)); in->fields[str("name_from")] = strv(quoted(0)); }
    } else if (kind == "NameError" || kind == "UnboundLocalError") { if (const std::string n = quoted(0); !n.empty()) in->fields[str("name")] = strv(n); }
    else if (kind == "AttributeError") { if (const size_t at = msg.find("no attribute '"); at != std::string::npos) in->fields[str("name")] = strv(quoted(at)); }
    else if (kind == "SyntaxError" || kind == "IndentationError") {
        const size_t at = msg.rfind(" ("), ln = msg.rfind(", line ");
        const bool where = at != std::string::npos && ln != std::string::npos && ln > at && msg.back() == ')';
        in->fields[str("msg")] = where ? strv(msg.substr(0, at)) : m;
        if (where) { in->fields[str("filename")] = strv(msg.substr(at + 2, ln - at - 2)); in->fields[str("lineno")] = Value::num(std::atoi(msg.c_str() + ln + 7)); }
    }
    roots.pop_back();
    return v;
}

static ObjClass* errorBase(VM& vm, ObjClass* c) {
    auto it = vm.errClasses.find("Error");
    if (it == vm.errClasses.end()) return nullptr;
    if (c && c->isSubclassOf(it->second)) return c;
    return nullptr;
}

Value VM::exceptionOf(Value v) {
    auto it = errClasses.find("BaseException");
    if (it == errClasses.end()) return v;                       // the built-in classes are being made
    auto good = [&](Value x) { return x.isObj() && x.o()->type == OT::Inst && ((ObjInst*)x.o())->cls->isSubclassOf(it->second); };
    if (good(v)) return v;
    if (!v.isObj() || v.o()->type != OT::Class || !((ObjClass*)v.o())->isSubclassOf(it->second)) fail("TypeError", "exceptions must derive from BaseException");
    const RootScope scope(*this);
    roots.push_back(v);
    const Value made = callValue(v, 0, nullptr);
    if (!good(made)) fail("TypeError", "calling " + toStr(v) + " should have returned an instance of BaseException, not " + toStr(callValue(global("type"), 1, const_cast<Value*>(&made))));
    return made;
}
void VM::throwValue(Value v) {
    v = exceptionOf(v);
    VxError e(((ObjInst*)v.o())->cls->name->s, 0, ((ObjInst*)v.o())->cls->name->s);
    e.payload = v;
    e.pending = true;
    throw e;
}
/** An error leaves for the host: its message is the text of the exception object. */
void VM::finishText(VxError& e) {
    if (!e.pending) return;
    e.pending = false;
    const RootScope scope(*this);
    roots.push_back(e.payload);
    auto* in = (ObjInst*)e.payload.o();
    const std::string& cls = in->cls->name->s;
    std::string msg;
    try { msg = toStr(e.payload); } catch (VxError&) { msg = "<exception str() failed>"; }
    e.text = cls == "Error" || !errorBase(*this, in->cls) ? msg : msg.empty() ? cls : cls + ": " + msg;
}

int VM::currentLine() {
    if (frames.empty()) return 0;
    auto& f = frames.back();
    size_t at = f.ip - f.cl->fn->code.data();
    if (at > 0) at--;
    return at < f.cl->fn->lines.size() ? f.cl->fn->lines[at] : 0;
}

// ---------------------------------------------------------------------- GC

void VM::mark(Value v) { if (v.isObj()) markObj(v.o()); }

void VM::markObj(Obj* root) {
    if (!root || root->marked) return;
    const size_t bottom = markStack.size();
    root->marked = true;
    markStack.push_back(root);
    while (markStack.size() > bottom) {
        Obj* o = markStack.back();
        markStack.pop_back();
        children(o);
    }
}
void VM::spread() {
    while (!markStack.empty()) {
        Obj* o = markStack.back();
        markStack.pop_back();
        children(o);
    }
}

void VM::children(Obj* o) {
    auto& work = markStack;
    auto push = [&](Obj* o) { if (o && !o->marked) { o->marked = true; if (o->type != OT::Str || o->sub) work.push_back(o); } };
    auto pv = [&](const Value& v) { if (v.isObj()) push(v.o()); };
    if (o->sub == 1) { auto* si = subInfo(o); push(si->cls); push(si->attrs); }
    switch (o->type) {
        case OT::Str: case OT::Bytes: case OT::BigInt: break;
        case OT::View: push(((ObjView*)o)->d); break;
        case OT::NumBox: pv(((ObjNumBox*)o)->v); break;
        case OT::Weak: break;
        case OT::List: for (const Value& x : std::as_const(((ObjList*)o)->v)) pv(x); break;
        case OT::Module: push(((ObjModule*)o)->d); break;
        case OT::Dict: { const auto* d = (const ObjDict*)o; push(d->owner); push(d->module); for (size_t i = 0; i < d->rawSize(); i++) { pv(d->rawKey(i)); pv(d->rawVal(i)); } break; }
        case OT::Func: { auto* f = (ObjFunc*)o; for (auto& x : f->consts) pv(x); for (auto* n : f->paramNames) push(n); if (f->globals) push(f->globals); push(f->doc); if (f->jit.p) for (Obj* x : f->jit.p->refs) push(x); break; }
        case OT::Closure: {
            auto* c = (ObjClosure*)o;
            push(c->fn); push(c->owner); push(c->attrs); push(c->own); push(c->annot); push(c->kwDict); push(c->defTuple);
            for (auto* u : c->up) push(u);
            for (auto& x : c->defaults) pv(x);
            break;
        }
        case OT::Upval: pv(((ObjUpval*)o)->closed); pv(*((ObjUpval*)o)->loc); break;
        case OT::Native: pv(((ObjNative*)o)->self); pv(((ObjNative*)o)->keep); break;
        case OT::Desc: { auto* d = (ObjDesc*)o; pv(d->fn); pv(d->setter); pv(d->deleter); push(d->attrs); break; }
        case OT::Lazy: { auto* z = (ObjLazy*)o; pv(z->fn); for (auto& x : z->its) pv(x); break; }
        case OT::Class: { auto* c = (ObjClass*)o; push(c->name); push(c->qual); push(c->base); push(c->meta); push(c->module); push(c->nat); push(c->view); pv(c->ns); for (auto* s : c->slots) push(s); for (auto* b : c->mro) push(b); for (auto* b : c->bases) push(b); for (auto& kv : c->methods) { push(kv.first); pv(kv.second); } break; }
        case OT::Inst: { auto* i = (ObjInst*)o; push(i->cls); push(i->aux); if (i->fields.dict) push(i->fields.dict); else for (uint32_t k = 0; k < i->fields.n; k++) { push(i->fields.entries()[k].first); pv(i->fields.entries()[k].second); } break; }
        case OT::Bound: pv(((ObjBound*)o)->self); pv(((ObjBound*)o)->method); break;
        case OT::Range: break;
        case OT::Iter: pv(((ObjIter*)o)->src); break;
        case OT::Gen: { auto* g = (ObjGen*)o; push(g->cl); for (auto& x : g->saved) pv(x); for (auto& u : g->ups) push(u.second); pv(g->retval); pv(g->exc); for (auto& h : g->handlers) pv(h.exc); break; }
        case OT::Vec: break;
    }
}

void VM::runWeakCallbacks() {
    while (!weakDead.empty()) {
        Rooted<std::vector<Value>> now(*this);
        now.swap(weakDead);
        const size_t keep = roots.size();
        for (Value v : now) roots.push_back(v);
        for (Value v : now) { Value cb = getAttr(v, str("__callback__")); if (!cb.isNil()) callValue(cb, 1, &v); }
        roots.resize(keep);
    }
}

#if defined(__GNUC__) || defined(__clang__)
#define VX_NO_SANITIZE __attribute__((no_sanitize("address", "undefined", "thread"), noinline))
#else
#define VX_NO_SANITIZE __declspec(noinline)
#endif

/** w may be the address of an object or of something inside one. */
void VM::markWord(uintptr_t w) {
    if ((uint64_t)w >> 50 == Value::OBJ_W >> 50) w &= 0x0000FFFFFFFFFFFFull;        // a Value
    auto* ch = chunkOf((const void*)w);
    if (std::binary_search(chunkMap.begin(), chunkMap.end(), (uintptr_t)ch)) {
        if (w < (uintptr_t)ch->first()) return;
        const size_t k = (w - (uintptr_t)ch->first()) / ch->step();
        if (k >= ch->count()) return;
        auto* o = (Obj*)(void*)(ch->first() + k * ch->step());
        if (((FreeNode*)(void*)o)->zero) markObj(o);
        return;
    }
    if (bigObjs.empty()) return;
    auto b = bigObjs.upper_bound(w);
    if (b != bigObjs.begin() && w - std::prev(b)->first < std::prev(b)->second) markObj((Obj*)std::prev(b)->first);
}
VX_NO_SANITIZE void VM::scanStack(const uintptr_t* from, const char* to) {
    for (auto* p = from; (const char*)(p + 1) <= to; p++) {
        const uintptr_t w = *p;
        if (w > 4096) markWord(w);
    }
}
VX_NO_SANITIZE void VM::gcNested() {
    uintptr_t regs[24];
    if (!stackBase || !saveRegs(regs)) return;
    for (auto* c : contexts) if (!c->safe && !c->scannable) return;
    if (chunkMap.size() != poolChunks.size()) {
        chunkMap.clear();
        for (Chunk* c : poolChunks) chunkMap.push_back((uintptr_t)c);
        std::sort(chunkMap.begin(), chunkMap.end());
    }
    nestedRegs = regs;
    gc(false, true);
    nestedRegs = nullptr;
}
VX_NO_SANITIZE void VM::markNested() {
    for (size_t i = 0; i < 24; i++) markWord(nestedRegs[i]);
    scanStack(nestedRegs, stackBase);
    for (auto* r = localRoots; r; r = r->prev) r->mark(*this);
    for (auto* c : contexts) if (!c->safe) {
        for (uintptr_t w : c->regs) markWord(w);
        scanStack((const uintptr_t*)c->stackTop, c->stackBase);
        for (auto* r = c->localRoots; r; r = r->prev) r->mark(*this);
    }
}

void VM::markRoots() {
    for (size_t i = 0; i < sp; i++) mark(stack[i]);
    for (auto& f : frames) { markObj(f.cl); markObj(f.gen); }
    for (auto& k : globals->keys()) mark(k);
    for (auto& v : globals->vals()) mark(v);
    for (auto& k : modules->keys()) mark(k);
    for (auto& v : modules->vals()) mark(v);
    for (auto& v : roots) mark(v);
    for (auto& v : profRoots) mark(v);
    for (auto& v : bootModules) mark(v);
    for (auto* p : pinned) for (auto& v : *p) mark(v);
    mark(curExc);
    mark(genThrow);
    mark(notImplemented);
    for (auto& [n, c] : errClasses) markObj(c);
    for (auto& [n, t] : typeObjs) markObj(t);
    for (auto& [n, t] : dunderCache) markObj(t);
    markObj(objectClass);
    markObj(sliceClass);
    for (ObjUpval* u = openUpvals; u; u = u->nextOpen) markObj(u);
    markObj(s_init); markObj(s_str); markObj(s_len); markObj(s_empty);
    for (ObjStr* s : charStr) markObj(s);
    for (auto& h : handlers) mark(h.exc);
    mark(prevExc);
    mark(stdoutObj);
    markObj(pendingClass);
    for (Context* c : contexts) {           // threads that wait
        for (size_t i = 0; i < c->sp; i++) mark(c->stack[i]);
        for (auto& f : c->frames) { markObj(f.cl); markObj(f.gen); }
        for (auto& v : c->roots) mark(v);
        for (auto& h : c->handlers) mark(h.exc);
        for (ObjUpval* u = c->openUpvals; u; u = u->nextOpen) markObj(u);
        mark(c->curExc); mark(c->prevExc); mark(c->genThrow);
        markObj(c->pendingClass); markObj(c->compilingGlobals);
    }
    for (ObjStr* s : binopNames) if (s) markObj(s);
    for (auto& [k, v] : nameCache) markObj(v);
    if (markHost) markHost(*this);
    for (Value v : weakDead) mark(v);
}

/** Mark and sweep with two generations. A mark stays on an object that has survived: it is old. A small collection starts from the roots and
 *  from old objects that were changed, stops at old objects, and so sees only what is new; old garbage stays until a full collection, which
 *  comes when the number of old objects has doubled. Nothing moves. */
void VM::gc(bool full, bool nested) {
    gcRuns++;
    MemCount::current() = &mem;
    const size_t limit = std::min(limits.maxObjects, (size_t)1 << 40);
    full = full || nobjects > limit / 2 || poolBytes > limits.maxPoolBytes / 2 || oldNow > oldAfterFull * 2 + 100000 || oldAfterFull == 0;
    if (full) {
        for (Obj* o : remembered) survivor(o);              // only to settle the flags
        others.clear();
        eachObj([](Obj* o) { o->marked = 0; });
    } else {
        markStack.insert(markStack.end(), remembered.begin(), remembered.end());
        markStack.insert(markStack.end(), others.begin(), others.end());
        for (auto& [a, n] : bigObjs) if (((Obj*)a)->marked) markStack.push_back((Obj*)a);
    }
    spread();
    if (nested) markNested();
    markRoots();
    spread();
#ifdef VX_GC_VERIFY
    if (!full) {            // a full marking must not find anything this one has missed
        std::vector<Obj*> found, all;
        std::vector<uint8_t> how;
        eachObj([&](Obj* o) { all.push_back(o); if (o->marked) { found.push_back(o); how.push_back(o->marked); } o->marked = 0; });
        if (nested) markNested();
        markRoots();
        spread();
        std::unordered_set<Obj*> had(found.begin(), found.end());
        for (Obj* o : all) if (o->marked && !had.count(o)) {
            fprintf(stderr, "GC: a living object was missed: type %d sub %d %s\n", (int)o->type, o->sub, rawTypeName(Value::obj(o)));
            for (Obj* p : all) if (p->marked && had.count(p)) { std::vector<Obj*> keep; keep.swap(markStack); o->marked = false; children(p); const bool hit = o->marked; o->marked = true; markStack.swap(keep); if (hit) fprintf(stderr, "  referred to by type %d sub %d %s, changed %d\n", (int)p->type, p->sub, rawTypeName(Value::obj(p)), p->type == OT::List ? (int)std::as_const(((ObjList*)p)->v).changed : p->type == OT::Dict ? (int)((ObjDict*)p)->changed() : p->type == OT::Inst ? (int)((ObjInst*)p)->fields.changed : 2); }
            std::abort();
        }
        for (size_t i = 0; i < found.size(); i++) found[i]->marked = how[i];
    }
#endif
    // Weak references: forget the dead handles, clear those whose target is about to go
    {
        std::vector<ObjWeak*> live;
        for (ObjWeak* w : weaks) {
            if (!w->marked) continue;
            if (w->target && w->target->marked) { live.push_back(w); continue; }
            w->target = nullptr;
            if (w->owner && w->owner->marked) weakDead.push_back(Value::obj(w->owner));
            w->owner = nullptr;
        }
        weaks.swap(live);
    }
    allClasses.erase(std::remove_if(allClasses.begin(), allClasses.end(), [](ObjClass* c) { return !c->marked; }), allClasses.end());
    // Weak string table (a small collection takes the dying texts out one by one)
    if (full) {
        // only live strings stay (no new allocation unless the table is far too large)
        static thread_local std::vector<ObjStr*> live;
        live.clear();
        for (ObjStr* x : itab) if (x && x->marked) live.push_back(x);
        size_t n = itab.size();
        if (n > 4096 && live.size() * 8 < n) { n = 1024; while (n < live.size() * 3) n *= 2; itab.assign(n, nullptr); }
        else std::fill(itab.begin(), itab.end(), nullptr);
        for (ObjStr* x : live) internInsert(x);
        icount = live.size();
    }
    // Sweep: only the chunks where something was allocated since the last time can hold garbage of a small collection
    size_t freed = 0, bytes = 0;
    if (!full) for (Obj* o : remembered) survivor(o);
    remembered.clear();
    std::fill(std::begin(freeLists), std::end(freeLists), nullptr);
    if (full) for (auto& v : avail) v.clear();
    size_t kept = 0, spare = 0;
    for (Chunk* ch : poolChunks) {
        if (full || ch->used) {
            sweepChunk(ch, freed, bytes, full);
            if (full && ch->nfree == ch->count() && spare++ > poolChunks.size() / 8) {       // nothing in it: back to the system, except for a reserve
                giveMemory(ch, CHUNK, CHUNK);
                poolBytes -= CHUNK;
                continue;
            }
            if (ch->free && (full || !ch->waits)) { avail[ch->cls].push_back(ch); ch->waits = true; }
        }
        poolChunks[kept++] = ch;
    }
    if (kept != poolChunks.size()) { poolChunks.resize(kept); chunkMap.clear(); }
    if (full) for (auto& v : avail) std::sort(v.begin(), v.end(), [](Chunk* a, Chunk* b) { return a->nfree != b->nfree ? a->nfree < b->nfree : a > b; });       // the emptiest are used first
    std::vector<Obj*> dead;
    for (auto& [a, n] : bigObjs) if (((Obj*)a)->marked) survivor((Obj*)a); else dead.push_back((Obj*)a);
    for (Obj* o : dead) {
        if (o->type == OT::Str) { bytes += ((ObjStr*)o)->s.size(); if (!full && ((ObjStr*)o)->interned && !o->sub) internRemove((ObjStr*)o); }
        else if (o->type == OT::Bytes) bytes += ((ObjBytes*)o)->data.size();
        freeObj(o);
    }
    freed += dead.size();
    const size_t live = nobjects - std::min(nobjects, freed);
    size_t liveBytes = strBytes - std::min(strBytes, bytes);
    if (full) { liveBytes = 0; eachObj([&](Obj* o) { if (o->type == OT::Str) liveBytes += ((ObjStr*)o)->s.size(); else if (o->type == OT::Bytes) liveBytes += ((ObjBytes*)o)->data.size(); }); }
    nobjects = live;
    oldNow = live;
    if (full) oldAfterFull = std::max<size_t>(1, live);
    nextGc = live + 50000;           // few enough that a small collection takes a few milliseconds at most
    const int64_t held = std::max<int64_t>(0, mem.bytes.load());
    // much memory behind few objects: old garbage may hold it
    if (!full && (liveBytes > nextGcBytes / 2 + (16u << 20) || held > mem.soft / 4 * 3 || liveBytes + (size_t)held > limits.maxStringBytes)) return gc(true, nested);
    strBytes = liveBytes;
    nextGcBytes = std::max<size_t>(32u << 20, liveBytes * 2);
    gcPending = false;
    mem.soft = std::max<int64_t>(32 << 20, std::min(held * 2, mem.hard - mem.hard / 4));
    if (liveBytes + (size_t)held > limits.maxStringBytes) outOfMemory();
}

// ---------------------------------------------------------------------- helpers

const char* VM::typeName(Value v) {
    if (v.isObj() && v.o()->sub == 1) return subInfo(v.o())->cls->name->s.c_str();
    return rawTypeName(v);
}

void wrongCount(const ObjNative* f, int argc) {
    const std::string got = std::to_string(argc);
    if (f->minArgs == 1 && f->maxArgs == 1) throw VxError(f->name + "() takes exactly one argument (" + got + " given)", 0, "TypeError");
    const int need = argc < f->minArgs ? f->minArgs : f->maxArgs;
    throw VxError(f->name + " expected " + (f->minArgs == f->maxArgs ? "" : argc < f->minArgs ? "at least " : "at most ") + std::to_string(need) + (need == 1 ? " argument" : " arguments") + ", got " + got, 0, "TypeError");
}

const char* VM::rawTypeName(Value v) {
    v = unbox(v);
    switch (v.t()) {
        case VT::Nil: return "NoneType";
        case VT::Bool: return "bool";
        case VT::Num: return !v.fl() && v.n() == std::floor(v.n()) && std::fabs(v.n()) < INT_LIMIT ? "int" : "float";
        case VT::Obj:
            switch (v.o()->type) {
                case OT::Str: return "str";
                case OT::List: return ((ObjList*)v.o())->tuple ? "tuple" : "list";
                case OT::Dict: { auto* d = (ObjDict*)v.o(); return d->isSet ? (d->frozen ? "frozenset" : "set") : d->frozen ? "mappingproxy" : "dict"; }
                case OT::Native: return ((ObjNative*)v.o())->isType ? "type" : "builtin_function_or_method";
                case OT::Bound: return "method";
                case OT::Closure: case OT::Func: return "function";
                case OT::View: { static const char* n[] = {"dict_keys", "dict_values", "dict_items"}; return n[((ObjView*)v.o())->kind]; }
                case OT::Class: return "type";
                case OT::Inst: return ((ObjInst*)v.o())->cls->name->s.c_str();
                case OT::Range: return "range";
                case OT::Gen: { static const char* n[] = {"generator", "coroutine", "async_generator"}; return n[((ObjGen*)v.o())->cl->fn->async]; }
                case OT::Bytes: return ((ObjBytes*)v.o())->mut ? "bytearray" : "bytes";
                case OT::BigInt: return "int";
                case OT::Iter: {
                    auto* it = (ObjIter*)v.o();
                    if (it->reversed) return "list_reverseiterator";
                    if (!it->src.isObj()) return "iterator";
                    switch (it->src.o()->type) {
                        case OT::List: return ((ObjList*)it->src.o())->tuple ? "tuple_iterator" : "list_iterator";
                        case OT::Dict: return ((ObjDict*)it->src.o())->isSet ? "set_iterator" : "dict_keyiterator";
                        case OT::View: { static const char* n[] = {"dict_keyiterator", "dict_valueiterator", "dict_itemiterator"}; return n[((ObjView*)it->src.o())->kind]; }
                        case OT::Str: { for (char c : ((ObjStr*)it->src.o())->s) if ((unsigned char)c > 127) return "str_iterator"; return "str_ascii_iterator"; }
                        case OT::Range: return "range_iterator";
                        case OT::Bytes: return ((ObjBytes*)it->src.o())->mut ? "bytearray_iterator" : "bytes_iterator";
                        case OT::Iter: case OT::Gen: case OT::Lazy: return rawTypeName(it->src);
                        default: return "iterator";
                    }
                }
                case OT::Lazy: { static const char* n[] = {"map", "filter", "zip", "enumerate", "async_generator_asend"}; return n[((ObjLazy*)v.o())->kind]; }
                case OT::Module: return "module";
                case OT::Desc: return ((ObjDesc*)v.o())->kind == ObjDesc::Property ? "property" : ((ObjDesc*)v.o())->kind == ObjDesc::Static ? "staticmethod" : "classmethod";
                case OT::Vec: return "Vec3";
                default: return "object";
            }
    }
    return "?";
}

bool VM::truthy(Value v) const {
    if (v.isObj() && v.o()->sub == 1) {           // class X(dict) with its own __bool__ / __len__
        VM* self = const_cast<VM*>(this);
        bool done = false;
        Value r = self->instanceOp(v, "__bool__", Value::nil(), done);
        if (done && !r.isBool()) self->fail("TypeError", std::string("__bool__ should return bool, returned ") + (r.isNil() ? "NoneType" : self->typeName(r)));
        if (done) return r.b();
        r = self->instanceOp(v, "__len__", Value::nil(), done);
        if (done) return self->intArg(r, "__len__") != 0;
    }
    v = unbox(v);
    switch (v.t()) {
        case VT::Nil: return false;
        case VT::Bool: return v.b();
        case VT::Num: return v.n() != 0;
        case VT::Obj:
            switch (v.o()->type) {
                case OT::Str: return !((ObjStr*)v.o())->s.empty();
                case OT::Bytes: return !((ObjBytes*)v.o())->data.empty();
                case OT::BigInt: return true;
                case OT::List: return !((ObjList*)v.o())->v.empty();
                case OT::Dict: return !((ObjDict*)v.o())->empty();
                case OT::Range: return ((ObjRange*)v.o())->size() > 0;
                case OT::View: return !((ObjView*)v.o())->d->empty();
                case OT::Inst: {        // __bool__, else __len__, else True (like Python)
                    auto* in = (ObjInst*)v.o();
                    if (in->cls->methods.empty() && in->cls->mro.empty()) return true;
                    VM* self = const_cast<VM*>(this);
                    bool done = false;
                    Value r = self->instanceOp(v, "__bool__", Value::nil(), done);
                    if (done) {
                        if (r.isBool()) return r.b();
                        self->fail("TypeError", std::string("__bool__ should return bool, returned ") + (r.isNil() ? "NoneType" : self->typeName(r)));
                    }
                    r = self->instanceOp(v, "__len__", Value::nil(), done);
                    if (done) {
                        const int64_t n = self->intArg(r, "__len__");
                        if (n < 0) self->fail("ValueError", "__len__() should return >= 0");
                        return n != 0;
                    }
                    return true;
                }
                default: return true;
            }
    }
    return true;
}

double VM::numArg(Value v, const char* what) {
    v = unbox(v);
    if (v.isNum()) return v.n();
    if (v.isBool()) return v.b() ? 1 : 0;
    if (v.isObj() && v.o()->type == OT::BigInt) return bigToDouble(v);
    if (opClass(v)) for (const char* n : {"__index__", "__float__"}) { bool done = false; Value r = instanceOp(v, n, Value::nil(), done); if (done && (r.isNum() || r.isBool())) return r.isNum() ? r.n() : r.b(); }
    fail("TypeError", std::string(what) + ": expected a number, got " + typeName(v));
}

int64_t VM::intArg(Value v, const char* what) {
    double d = numArg(v, what);
    if (!std::isfinite(d)) error(std::string(what) + ": number must be finite");
    if (std::fabs(d) >= 9.2e18) fail("OverflowError", std::string(what) + ": integer too large");     // no UB in the conversion
    return (int64_t)std::floor(d);
}

int64_t VM::sizeArg(Value v, const char* what) {
    const double d = numArg(v, what);
    return std::isnan(d) ? intArg(v, what) : d >= 9.2e18 ? INT64_MAX : d <= -9.2e18 ? INT64_MIN : (int64_t)std::floor(d);
}

// Guards against C++ recursion driven by script data (a list that contains itself, very deep nesting)

void VM::tooDeep(const char* what) {
    if (dataDepth >= limits.maxDepth) fail("RecursionError", std::string("maximum recursion depth exceeded ") + what);
    checkStack();
}

std::string VM::toStr(Value v, bool repr) {
    const bool container = v.isObj() && (v.o()->type == OT::List || v.o()->type == OT::Dict || v.o()->type == OT::View);
    if (container) {
        for (Obj* p : reprPath) if (p == v.o()) {             // it contains itself
            if (v.o()->type == OT::View) return "...";
            if (v.o()->type == OT::List) return ((ObjList*)v.o())->tuple ? "(...)" : "[...]";
            return ((ObjDict*)v.o())->isSet ? "set(...)" : "{...}";
        }
    }
    if (dataDepth >= 100) tooDeep("while getting the repr of an object");
    DepthGuard g(dataDepth);
    struct Path { std::vector<Obj*>& p; size_t n; ~Path() { p.resize(n); } } path{reprPath, reprPath.size()};
    if (container && !v.o()->sub) reprPath.push_back(v.o());
    if (v.isObj() && v.o()->sub == 1) {            // class X(list) with its own __str__ / __repr__
        for (const char* n : {repr ? "__repr__" : "__str__", "__repr__"}) {
            if (!repr && n[2] == 'r' && v.o()->type == OT::Str) break;            // str(text): the text itself
            bool done = false;
            Value r = instanceOp(v, n, Value::nil(), done);
            if (!done) continue;
            if (!r.isObj() || r.o()->type != OT::Str) fail("TypeError", std::string(n) + " returned non-string (type " + typeName(r) + ")");
            return ((ObjStr*)r.o())->s;
        }
    }
    v = unbox(v);
    switch (v.t()) {
        case VT::Nil: return "None";
        case VT::Bool: return v.b() ? "True" : "False";
        case VT::Num:
            if (v.fl() && std::isfinite(v.n()) && v.n() == std::floor(v.n()) && std::fabs(v.n()) < 1e16) return (v.n() == 0 && std::signbit(v.n()) ? "-0" : fmtNum(v.n())) + ".0";   // 26.0 like Python
            return fmtNum(v.n());
        case VT::Obj: break;
    }
    switch (v.o()->type) {
        case OT::BigInt: { const int64_t n = (int64_t)((ObjBigInt*)v.o())->mag.size(); budget(n * n / 16); return bigToString(v); }
        case OT::Bytes: {        // b'...' like Python (str() and repr() are the same)
            auto& bd = ((ObjBytes*)v.o())->data;
            char q = bd.find('\'') != std::string::npos && bd.find('"') == std::string::npos ? '"' : '\'';
            const bool ba = ((ObjBytes*)v.o())->mut;
            std::string r = ba ? "bytearray(b" : "b";
            r += q;
            char buf[8];
            for (unsigned char c : bd) {
                if (c == '\\' || c == (unsigned char)q) { r += '\\'; r += (char)c; }
                else if (c == '\n') r += "\\n";
                else if (c == '\r') r += "\\r";
                else if (c == '\t') r += "\\t";
                else if (c < 32 || c >= 127) { snprintf(buf, sizeof buf, "\\x%02x", c); r += buf; }
                else r += (char)c;
                if (r.size() > limits.maxString) { r += "…"; break; }
            }
            return r + q + (ba ? ")" : "");
        }
        case OT::View: {
            auto* w = (ObjView*)v.o();
            static const char* names[] = {"dict_keys([", "dict_values([", "dict_items(["};
            std::string r = names[w->kind];
            for (size_t i = 0; i < w->d->size(); i++) {
                if (i) r += ", ";
                if (w->kind == ObjView::Items) { const Value k = w->d->keys()[i], x = w->d->vals()[i]; r += "(" + toStr(k, true) + ", "; r += toStr(x, true) + ")"; }
                else r += toStr(w->kind == ObjView::Keys ? w->d->keys()[i] : w->d->vals()[i], true);
                if (r.size() > limits.maxString) error("String would be too long");
            }
            return r + "])";
        }
        case OT::Str: {
            auto& s = ((ObjStr*)v.o())->s;
            if (!repr) return s;
            char q = s.find('\'') != std::string::npos && s.find('"') == std::string::npos ? '"' : '\'';    // like Python
            std::string r(1, q);
            char buf[16];
            for (size_t i = 0; i < s.size(); i++) {
                const char ch = s[i];
                unsigned char c = (unsigned char)ch;
                if (c >= 0xC2) {                    // characters that cannot be seen are shown by their number
                    const size_t n = c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
                    const auto cp = uni::decode(s.substr(i, n));
                    if (cp.size() == 1) {
                        if (uni::isPrintable(cp[0])) r.append(s, i, n);
                        else { snprintf(buf, sizeof buf, cp[0] < 0x100 ? "\\x%02x" : cp[0] < 0x10000 ? "\\u%04x" : "\\U%08x", cp[0]); r += buf; }
                        i += n - 1;
                        continue;
                    }
                }
                if (c == '\\' || c == (unsigned char)q) { r += '\\'; r += ch; }
                else if (c == '\n') r += "\\n";
                else if (c == '\r') r += "\\r";
                else if (c == '\t') r += "\\t";
                else if (c < 32 || c == 127) { snprintf(buf, sizeof buf, "\\x%02x", c); r += buf; }
                else r += ch;
            }
            return r + q;
        }
        case OT::List: {
            auto* l = (ObjList*)v.o();
            std::string r = l->tuple ? "(" : "[";
            for (size_t i = 0; i < l->v.size(); i++) { if (i) r += ", "; r += toStr(l->v[i], true); if (r.size() > limits.maxString) error("String would be too long"); }
            if (l->tuple && l->v.size() == 1) r += ",";
            return r + (l->tuple ? ")" : "]");
        }
        case OT::Dict: {
            auto* d = (ObjDict*)v.o();
            if (d->isSet) {
                if (d->empty()) return d->frozen ? "frozenset()" : "set()";
                std::string r = d->frozen ? "frozenset({" : "{";
                for (size_t i = 0; i < d->size(); i++) { if (i) r += ", "; r += toStr(d->keys()[i], true); if (r.size() > limits.maxString) error("String would be too long"); }
                return r + (d->frozen ? "})" : "}");
            }
            std::string r = "{";
            for (size_t i = 0; i < d->size(); i++) { if (i) r += ", "; const Value k = d->keys()[i], x = d->vals()[i]; r += toStr(k, true) + ": "; r += toStr(x, true); if (r.size() > limits.maxString) error("String would be too long"); }
            return r + "}";
        }
        case OT::Closure: return "<function " + ((ObjClosure*)v.o())->fn->qualname() + ">";
        case OT::Native: return (((ObjNative*)v.o())->isType ? "<class '" + ((ObjNative*)v.o())->name + "'>" : "<built-in function " + ((ObjNative*)v.o())->name + ">");
        case OT::Module: {
            auto* d = ((ObjModule*)v.o())->d;
            auto text = [&](const char* k) { Value* x = d->find(strv(k)); return x && x->isObj() && x->o()->type == OT::Str ? ((ObjStr*)x->o())->s : std::string(); };
            const std::string n = text("__name__"), f = text("__file__");
            return "<module '" + (n.empty() ? "?" : n) + "'" + (f.empty() ? n == "__main__" || d->find(strv("__loader__")) ? ">" : " (built-in)>" : " from '" + f + "'>");
        }
        case OT::Bound: {
            auto* b = (ObjBound*)v.o();
            if (b->method.isObj() && b->method.o()->type == OT::Closure) return "<bound method " + ((ObjClosure*)b->method.o())->fn->qualname() + " of " + toStr(b->self, true) + ">";
            if (b->method.isObj() && b->method.o()->type == OT::Native) return std::string("<built-in method ") + ((ObjNative*)b->method.o())->name + " of " + typeName(b->self) + " object>";
            return "<method>";
        }
        case OT::Class: {
            auto* c = (ObjClass*)v.o();
            if (c->meta) {
                bool done = false;
                Value r = instanceOp(v, "__repr__", Value::nil(), done);
                if (done) return toStr(r);
            }
            return "<class '" + (c->module && c->module->s != "builtins" ? c->module->s + "." : "") + c->qualname()->s + "'>";
        }
        case OT::Inst: {
            auto* in = (ObjInst*)v.o();
            Value* m = repr ? in->cls->lookup(str("__repr__")) : nullptr;     // repr(): __repr__ first, like Python
            if (!m) m = in->cls->lookup(s_str);
            if (!m) m = in->cls->lookup(str("__repr__"));
            if (m) {
                Value r = callValue(*m, 1, &v);
                if (!r.isObj() || r.o()->type != OT::Str) fail("TypeError", std::string(repr ? "__repr__" : "__str__") + " returned non-string (type " + typeName(r) + ")");
                return ((ObjStr*)r.o())->s;
            }
            return "<" + (in->cls->module ? in->cls->module->s + "." : "") + in->cls->qualname()->s + " object>";
        }
        case OT::Range: { auto* r = (ObjRange*)v.o(); return "range(" + fmtNum(r->start) + ", " + fmtNum(r->stop) + (r->step != 1 ? ", " + fmtNum(r->step) : "") + ")"; }
        case OT::Gen: return std::string("<") + rawTypeName(v) + " object " + ((ObjGen*)v.o())->cl->fn->name + ">";
        case OT::Lazy: return std::string("<") + typeName(v) + " object>";
        case OT::Vec: {
            auto* w = (ObjVec*)v.o();
            char b[128];
            snprintf(b, sizeof b, "Vec3(%.2f, %.2f, %.2f)", w->x, w->y, w->z);
            return b;
        }
        case OT::Iter: return std::string("<") + rawTypeName(v) + " object>";
        default: return "<object>";
    }
}

// `is`: the same object (objects) or the same value and kind (None, bool, int, float are values in the VM)
static bool identical(Value a, Value b) {
    if (a.t() != b.t()) return false;
    switch (a.t()) {
        case VT::Nil: return true;
        case VT::Bool: return a.b() == b.b();
        case VT::Num: return a.n() == b.n() && a.fl() == b.fl();
        default: return a.o() == b.o();
    }
}

bool VM::equal(Value a, Value b) {
    if (dataDepth >= 100) tooDeep("in comparison");
    DepthGuard g(dataDepth);
    if ((a.isObj() && a.o()->sub == 1) || (b.isObj() && b.o()->sub == 1)) {
        bool done = false;
        Value r = instanceOp(a, "__eq__", b, done);
        if (done && !isNotImpl(r)) return truthy(r);
        r = instanceOp(b, "__eq__", a, done);
        if (done && !isNotImpl(r)) return truthy(r);
        a = unbox(a); b = unbox(b);
    }
    if ((a.isObj() && a.o()->type == OT::Class && ((ObjClass*)a.o())->meta) || (b.isObj() && b.o()->type == OT::Class && ((ObjClass*)b.o())->meta)) {
        if (identical(a, b)) return true;
        static const char* E = "__eq__";
        ObjStr*& ek = nameCache[E]; if (!ek) ek = str(E);
        for (const auto& [x, y] : {std::pair{a, b}, std::pair{b, a}}) if (ObjClass* m = x.isObj() && x.o()->type == OT::Class ? ((ObjClass*)x.o())->meta : nullptr; m && m->lookup(ek)) {
            bool done = false;
            Value r = instanceOp(x, "__eq__", y, done);
            if (done && !isNotImpl(r)) return truthy(r);
        }
    }
    if ((a.isObj() && a.o()->type == OT::BigInt) || (b.isObj() && b.o()->type == OT::BigInt)) {
        bool an = a.isNum() || a.isBool() || (a.isObj() && a.o()->type == OT::BigInt), bn = b.isNum() || b.isBool() || (b.isObj() && b.o()->type == OT::BigInt);
        return an && bn && bigCompare(*this, a, b) == 0;
    }
    if (a.t() != b.t()) {
        if (a.isNum() && b.isBool()) return a.n() == (b.b() ? 1 : 0);
        if (a.isBool() && b.isNum()) return b.n() == (a.b() ? 1 : 0);
        if (a.isObj() && a.o()->type == OT::Inst) { bool done = false; Value r = instanceOp(a, "__eq__", b, done); if (done && !isNotImpl(r)) return truthy(r); }
        if (b.isObj() && b.o()->type == OT::Inst) { bool done = false; Value r = instanceOp(b, "__eq__", a, done); if (done && !isNotImpl(r)) return truthy(r); }
        return false;
    }
    // type(x) == "int": older VX programs compare the type with its name
    if (a.isObj() && b.isObj() && a.o()->type != b.o()->type) {
        if (a.o()->type == OT::Native && ((ObjNative*)a.o())->isType && b.o()->type == OT::Str) return ((ObjNative*)a.o())->name == ((ObjStr*)b.o())->s;
        if (b.o()->type == OT::Native && ((ObjNative*)b.o())->isType && a.o()->type == OT::Str) return ((ObjNative*)b.o())->name == ((ObjStr*)a.o())->s;
    }
    if (a.isObj() && a.o() != b.o() && a.o()->type == OT::Bound && b.o()->type == OT::Bound) {
        auto *x = (ObjBound*)a.o(), *y = (ObjBound*)b.o();
        return identical(x->self, y->self) && identical(x->method, y->method);
    }
    if (!a.isObj()) return ValueEq()(a, b);
    if (a.o() == b.o()) return true;
    if (a.o()->type == OT::Str && b.o()->type == OT::Str) return sameText((ObjStr*)a.o(), (ObjStr*)b.o());
    if (isView(a) || isView(b)) {            // d.keys() == {…}
        Value x = isView(a) ? viewSet((ObjView*)a.o()) : a, y = isView(b) ? viewSet((ObjView*)b.o()) : b;
        if (isView(x) || isView(y)) return false;
        NativeScope ns(*this);
        return equal(x, y);
    }
    if (a.o()->type == OT::Bytes && b.o()->type == OT::Bytes) return ((ObjBytes*)a.o())->data == ((ObjBytes*)b.o())->data;
    if (a.o()->type == OT::List && b.o()->type == OT::List) {
        auto& x = ((ObjList*)a.o())->v; auto& y = ((ObjList*)b.o())->v;
        if (x.size() != y.size()) return false;
        if (((ObjList*)a.o())->tuple != ((ObjList*)b.o())->tuple) return false;
        for (size_t i = 0; i < x.size() && i < y.size(); i++) if (!equal(x[i], y[i])) return false;
        return x.size() == y.size();
    }
    if (a.o()->type == OT::Dict && b.o()->type == OT::Dict) {
        auto* x = (ObjDict*)a.o(); auto* y = (ObjDict*)b.o();
        if (x->size() != y->size() || x->isSet != y->isSet) return false;
        for (size_t i = 0; i < x->size(); i++) {
            Value xv = x->vals()[i];
            Value* o = y->find(x->keys()[i]);
            if (!o) return false;
            Value yv = *o;
            if (!equal(yv, xv)) return false;
        }
        return true;
    }
    if (a.o()->type == OT::Range && b.o()->type == OT::Range) {
        auto *x = (ObjRange*)a.o(), *y = (ObjRange*)b.o();
        return x->size() == y->size() && (x->size() == 0 || (x->start == y->start && (x->size() == 1 || x->step == y->step)));
    }
    if (a.o()->type == OT::Vec && b.o()->type == OT::Vec) { auto* x = (ObjVec*)a.o(); auto* y = (ObjVec*)b.o(); return x->x == y->x && x->y == y->y && x->z == y->z; }
    if (a.o()->type == OT::Inst) { bool done = false; Value r = instanceOp(a, "__eq__", b, done); if (done && !isNotImpl(r)) return truthy(r); }
    if (b.o()->type == OT::Inst) { bool done = false; Value r = instanceOp(b, "__eq__", a, done); if (done && !isNotImpl(r)) return truthy(r); }
    return false;
}

int VM::compare(Value a, Value b) {
    if (dataDepth >= 100) tooDeep("in comparison");
    DepthGuard g(dataDepth);
    if (a.isNum() && b.isNum()) return a.n() < b.n() ? -1 : a.n() > b.n() ? 1 : 0;
    if ((a.isObj() && a.o()->sub == 1) || (b.isObj() && b.o()->sub == 1)) {
        bool done = false;
        Value r = instanceOp(a, "__lt__", b, done);
        if (done && !isNotImpl(r)) return truthy(r) ? -1 : (equal(a, b) ? 0 : 1);
        r = instanceOp(b, "__gt__", a, done);
        if (done && !isNotImpl(r)) return truthy(r) ? -1 : (equal(a, b) ? 0 : 1);
        const Value x = unbox(a), y = unbox(b);
        if (x.isNum() && y.isNum()) return x.n() < y.n() ? -1 : x.n() > y.n() ? 1 : 0;
        if (a.o() != x.o() || b.o() != y.o()) return compare(x, y);
    }
    if ((a.isObj() && a.o()->type == OT::BigInt) || (b.isObj() && b.o()->type == OT::BigInt)) return bigCompare(*this, a, b);
    if ((a.isNum() || a.isBool()) && (b.isNum() || b.isBool())) { double x = numArg(a, ""), y = numArg(b, ""); return x < y ? -1 : x > y ? 1 : 0; }
    if (a.isObj() && b.isObj()) {
        if (a.o()->type == OT::Str && b.o()->type == OT::Str) { int c = ((ObjStr*)a.o())->s.compare(((ObjStr*)b.o())->s); return c < 0 ? -1 : c > 0 ? 1 : 0; }
        if (a.o()->type == OT::Bytes && b.o()->type == OT::Bytes) { int c = ((ObjBytes*)a.o())->data.compare(((ObjBytes*)b.o())->data); return c < 0 ? -1 : c > 0 ? 1 : 0; }
        if (a.o()->type == OT::List && b.o()->type == OT::List) {
            auto& x = ((ObjList*)a.o())->v; auto& y = ((ObjList*)b.o())->v;
            for (size_t i = 0; i < x.size() && i < y.size(); i++) { if (equal(x[i], y[i])) continue; if (i >= x.size() || i >= y.size()) break; return compare(x[i], y[i]); }
            return x.size() < y.size() ? -1 : x.size() > y.size() ? 1 : 0;
        }
    }
    if (opClass(a) || opClass(b)) {          // sorting and min/max need only "a < b"
        bool done = false;
        Value r = instanceOp(a, "__lt__", b, done);
        if (done && !isNotImpl(r)) return truthy(r) ? -1 : (equal(a, b) ? 0 : 1);
        r = instanceOp(b, "__gt__", a, done);
        if (done && !isNotImpl(r)) return truthy(r) ? -1 : (equal(a, b) ? 0 : 1);
        fail("TypeError", std::string("'<' not supported between instances of '") + typeName(a) + "' and '" + typeName(b) + "'");
    }
    fail("TypeError", std::string("Cannot compare: ") + typeName(a) + " and " + typeName(b));
}

ObjClass* VM::opClass(Value v) const {
    if (!v.isObj()) return nullptr;
    if (v.o()->type == OT::Inst) return ((ObjInst*)v.o())->cls;
    if (v.o()->sub == 1) return subInfo(v.o())->cls;
    return v.o()->type == OT::Class ? ((ObjClass*)v.o())->meta : nullptr;
}

bool VM::richCompare(int op, Value a, Value b) {
    static const char* names[] = {"__lt__", "__gt__", "__le__", "__ge__"};
    static const char* refl[] = {"__gt__", "__lt__", "__ge__", "__le__"};
    static const char* sym[] = {"<", ">", "<=", ">="};
    if (opClass(a) || opClass(b)) {
        bool done = false;
        Value r = instanceOp(a, names[op], b, done);
        if (done && !isNotImpl(r)) return truthy(r);
        r = instanceOp(b, refl[op], a, done);
        if (done && !isNotImpl(r)) return truthy(r);
        // a class with only __lt__ also gets >, <= and >= (VX; Python needs functools.total_ordering)
        r = instanceOp(a, "__lt__", b, done);
        if (done && !isNotImpl(r)) {
            bool lt = truthy(r);
            if (op == C_LE) return lt || equal(a, b);
            if (op == C_GE) return !lt;
            return !lt && !equal(a, b);
        }
        const bool as = a.isObj() && a.o()->sub == 1, bs = b.isObj() && b.o()->sub == 1;
        if (as || bs) { a = unbox(a); b = unbox(b); }
        if (!(as || bs) || (a.isObj() && a.o()->type == OT::Inst) || (b.isObj() && b.o()->type == OT::Inst)) fail("TypeError", std::string("'") + sym[op] + "' not supported between instances of '" + typeName(a) + "' and '" + typeName(b) + "'");
    }
    if (a.isObj() && b.isObj() && a.o()->type == OT::Dict && b.o()->type == OT::Dict && ((ObjDict*)a.o())->isSet && ((ObjDict*)b.o())->isSet) {
        auto *x = (ObjDict*)a.o(), *y = (ObjDict*)b.o();        // sets: subset / superset
        if (op == C_GT || op == C_GE) std::swap(x, y);
        if (x->size() > y->size() || ((op == C_LT || op == C_GT) && x->size() == y->size())) return false;
        for (size_t i = 0; i < x->size(); i++) if (!y->find(x->keys()[i])) return false;
        return true;
    }
    if (isView(a) || isView(b)) {
        NativeScope ns(*this);
        return richCompare(op, isView(a) ? viewSet((ObjView*)a.o()) : a, isView(b) ? viewSet((ObjView*)b.o()) : b);
    }
    if ((a.isNum() && std::isnan(a.n())) || (b.isNum() && std::isnan(b.n()))) return false;
    if (a.isObj() && b.isObj() && a.o()->type == OT::List && b.o()->type == OT::List && ((ObjList*)a.o())->tuple == ((ObjList*)b.o())->tuple) {
        if (dataDepth >= 100) tooDeep("in comparison");
        DepthGuard g(dataDepth);
        auto &x = ((ObjList*)a.o())->v, &y = ((ObjList*)b.o())->v;
        for (size_t i = 0; i < x.size() && i < y.size(); i++) {
            const Value p = x[i], q = y[i];             // the comparison may run code that changes the lists
            if (!equal(p, q)) return richCompare(op, p, q);
        }
        return op == C_LT ? x.size() < y.size() : op == C_GT ? x.size() > y.size() : op == C_LE ? x.size() <= y.size() : x.size() >= y.size();
    }
    auto real = [](const Value& v) { return v.isNum() || v.isBool() || (v.isObj() && v.o()->type == OT::BigInt); };
    if (!(real(a) && real(b)) && !(a.isObj() && b.isObj() && a.o()->type == b.o()->type && (a.o()->type == OT::Str || a.o()->type == OT::Bytes)))
        fail("TypeError", std::string("'") + sym[op] + "' not supported between instances of '" + typeName(a) + "' and '" + typeName(b) + "'");
    int c = compare(a, b);
    return op == C_LT ? c < 0 : op == C_GT ? c > 0 : op == C_LE ? c <= 0 : c >= 0;
}

/** Any comparison operator for operands that are not both numbers. Called right after popping a and b. */
Value VM::compareOp(int op, Value a, Value b) {
    struct Keep { VM& vm; Keep(VM& v, Value a, Value b) : vm(v) { v.push(a); v.push(b); } ~Keep() { vm.sp -= 2; } } keep(*this, a, b);
    switch (op) {
        case C_EQ: case C_NE:
            if (opClass(a) || opClass(b)) {         // the method's own result (arrays, query builders), not just a bool
                bool done = false;
                Value r = instanceOp(a, op == C_EQ ? "__eq__" : "__ne__", b, done);
                if (done && !isNotImpl(r)) return r;
            }
            return Value::boolean(equal(a, b) == (op == C_EQ));
        case C_IN: return Value::boolean(contains(b, a));
        case C_NOT_IN: return Value::boolean(!contains(b, a));
        case C_IS: return Value::boolean(identical(a, b));
        case C_IS_NOT: return Value::boolean(!identical(a, b));
        default: {
            if (opClass(a) || opClass(b)) {
                static const char* names[] = {"__lt__", "__gt__", "__le__", "__ge__"};
                static const char* refl[] = {"__gt__", "__lt__", "__ge__", "__le__"};
                bool done = false;
                Value r = instanceOp(a, names[op], b, done);
                if (done && !isNotImpl(r)) return r;
                r = instanceOp(b, refl[op], a, done);
                if (done && !isNotImpl(r)) return r;
            }
            return Value::boolean(richCompare(op, a, b));
        }
    }
}

int64_t VM::length(Value v) {
    if (v.isObj() && v.o()->sub == 1) { bool done = false; Value r = instanceOp(v, "__len__", Value::nil(), done); if (done) return intArg(r, "__len__"); }
    if (v.isObj()) switch (v.o()->type) {
        case OT::Str: {
            // length in characters (UTF-8)
            if (((ObjStr*)v.o())->isAscii()) return (int64_t)((ObjStr*)v.o())->s.size();
            return (int64_t)((ObjStr*)v.o())->chars();
        }
        case OT::List: return (int64_t)((ObjList*)v.o())->v.size();
        case OT::Bytes: return (int64_t)((ObjBytes*)v.o())->data.size();
        case OT::Dict: return (int64_t)((ObjDict*)v.o())->size();
        case OT::Range: return ((ObjRange*)v.o())->size();
        case OT::View: return (int64_t)((ObjView*)v.o())->d->size();
        case OT::Class: case OT::Inst: { bool done = false; Value r = instanceOp(v, "__len__", Value::nil(), done); if (done) return intArg(r, "__len__"); break; }
        default: break;
    }
    fail("TypeError", std::string("len(): ") + typeName(v) + " has no length");
}

bool VM::inlineBinop(uint32_t op, Value a, Value b) {
    // a.__op__(b) as a normal frame of the interpreter loop (no C++ recursion, no argument copies). Only when the
    // reflected method of b cannot be involved: b is not an instance, or both have the same class (as in Python).
    if (op >= 13) return false;
    if (b.isObj() && (b.o()->sub == 1 || (b.o()->type == OT::Inst && ((ObjInst*)b.o())->cls != ((ObjInst*)a.o())->cls))) return false;
    static const char* names[] = {"__add__", "__sub__", "__mul__", "__truediv__", "__floordiv__", "__mod__", "__pow__", "__matmul__", "__and__", "__or__", "__xor__", "__lshift__", "__rshift__"};
    ObjStr*& key = binopNames[op];
    if (!key) key = str(names[op]);
    Value* m = ((ObjInst*)a.o())->cls->lookup(key);
    if (!m || !m->isObj() || m->o()->type != OT::Closure) return false;
    ObjFunc* fn = ((ObjClosure*)m->o())->fn;
    if (fn->nparams != 2 || fn->varargs >= 0 || fn->varkw >= 0 || fn->isGenerator) return false;
    size_t base = sp;
    push(a);
    push(b);
    enterClosure((ObjClosure*)m->o(), base, base, 2, nullptr, false);
    frames.back().binop = (uint8_t)(op + 1);
    return true;
}

Value VM::instanceOp(Value a, const char* name, Value b, bool& done) {
    done = false;
    ObjClass* oc = opClass(a);
    if (!oc) return Value::nil();
    // names of special methods are interned once (key: address of the C++ literal)
    ObjStr*& key = nameCache[name];
    if (!key) key = str(name);
    Value* m = oc->lookup(key);
    if (!m || m->isNil()) return Value::nil();
    done = true;
    static const std::set<std::string> UNARY = {"__len__", "__neg__", "__bool__", "__pos__", "__abs__", "__hash__", "__repr__", "__str__", "__next__", "__iter__", "__invert__", "__reversed__", "__index__",
        "__int__", "__float__", "__complex__", "__trunc__", "__floor__", "__ceil__", "__await__", "__aiter__", "__anext__", "__bytes__", "__dir__", "__fspath__"};
    const bool unary = b.isNil() && UNARY.count(key->s);
    if (m->isObj() && (m->o()->type == OT::Closure || m->o()->type == OT::Native)) {
        Value args[2] = {a, b};               // a method: self is the first argument, no bound-method object
        return callValue(*m, unary ? 1 : 2, args);
    }
    Value fn = bindMember(a, *m, oc);
    return unary ? callValue(fn, 0, nullptr) : callValue(fn, 1, &b);
}

static int64_t normIndex(VM& vm, int64_t i, int64_t n) {
    if (i < 0) i += n;
    if (i < 0 || i >= n) vm.fail("IndexError", "Index out of range (" + std::to_string(i) + ", length " + std::to_string(n) + ")");
    return i;
}
/** The index first: __index__ of the program may change the size. */
template <class F> static int64_t normIndex(VM& vm, Value idx, F size, const char* what = "list indices") {
    if (idx.isObj() && idx.o()->type == OT::BigInt) vm.fail("IndexError", "cannot fit 'int' into an index-sized integer");
    if (!idx.isNum() && !idx.isBool() && !vm.opClass(idx)) vm.fail("TypeError", std::string(what) + " must be integers or slices, not " + (idx.isNil() ? "NoneType" : vm.typeName(idx)));
    const int64_t i = vm.intArg(idx, "index");
    return normIndex(vm, i, (int64_t)size());
}

Value VM::getIndex(Value obj, Value idx) {
    if (obj.isObj() && obj.o()->sub == 1) {
        bool done = false;
        Value r = instanceOp(obj, "__getitem__", idx, done);
        if (done) return r;
        if (obj.o()->type == OT::Dict && !((ObjDict*)obj.o())->isSet && !((ObjDict*)obj.o())->find(idx)) {
            r = instanceOp(obj, "__missing__", idx, done);
            if (done) return r;
        }
    }
    if (idx.isObj() && idx.o()->type == OT::Inst && sliceClass && ((ObjInst*)idx.o())->cls == sliceClass && obj.isObj() && obj.o()->type != OT::Inst && obj.o()->type != OT::Dict && obj.o()->type != OT::Class) {
        auto part = [&](const char* n) { return getAttr(idx, str(n)); };
        return sliceGet(obj, part("start"), part("stop"), part("step"));
    }
    if (obj.isObj()) switch (obj.o()->type) {
        case OT::List: { const auto& v = ((ObjList*)obj.o())->v; return v[normIndex(*this, idx, [&] { return (int64_t)v.size(); }, ((ObjList*)obj.o())->tuple ? "tuple indices" : "list indices")]; }
        case OT::Bytes: { auto& d = ((ObjBytes*)obj.o())->data; return Value::num((unsigned char)d[normIndex(*this, idx, [&] { return (int64_t)d.size(); }, "byte indices")]); }
        case OT::Str: {
            auto& s = ((ObjStr*)obj.o())->s;
            if (((ObjStr*)obj.o())->isAscii()) return Value::obj(charStr[(unsigned char)s[normIndex(*this, idx, [&] { return (int64_t)s.size(); })]]);
            // index by UTF-8 characters
            auto* x = (ObjStr*)obj.o();
            const size_t at = x->byteAt((size_t)normIndex(*this, idx, [&] { return (int64_t)x->chars(); }));
            size_t end = at + 1;
            while (end < s.size() && !ObjStr::starts(s[end])) end++;
            return strv(s.substr(at, end - at));
        }
        case OT::Dict: {
            if (((ObjDict*)obj.o())->isSet) break;
            const Value* v = ((ObjDict*)obj.o())->look(idx);
            if (!v) failKey(idx, "Key not found: " + toStr(idx, true) + " in dict");
            return *v;
        }
        case OT::Range: {
            auto* r = (ObjRange*)obj.o();
            int64_t k = normIndex(*this, idx, [&] { return r->size(); });
            return Value::num(r->start + k * r->step);
        }
        case OT::Class: {                // Color["RED"] (metaclass), Generic[T]
            bool done = false;
            Value r = instanceOp(obj, "__getitem__", idx, done);
            if (done) return r;
            if (Value* m = ((ObjClass*)obj.o())->lookup(str("__class_getitem__"))) {
                Value fn = m->isObj() && m->o()->type == OT::Desc ? ((ObjDesc*)m->o())->fn : *m, args[2] = {obj, idx};
                return callValue(fn, 2, args);
            }
            if (((ObjClass*)obj.o())->name->s == "type" && global("type").o() == obj.o()) { Value args[2] = {obj, idx}; return callValue(*lazyGlobal(str("_generic_alias")), 2, args); }
            if (((ObjClass*)obj.o())->nat) { const std::string& nn = ((ObjClass*)obj.o())->nat->name; if (nn == "dict" || nn == "list" || nn == "tuple" || nn == "set" || nn == "frozenset") { Value args[2] = {obj, idx}; return callValue(*lazyGlobal(str("_generic_alias")), 2, args); } }
            fail("TypeError", "type '" + ((ObjClass*)obj.o())->name->s + "' is not subscriptable");
        }
        case OT::Native: if (((ObjNative*)obj.o())->isType) { Value args[2] = {obj, idx}; return callValue(*lazyGlobal(str("_generic_alias")), 2, args); } break;         // list[int], dict[str, int]
        case OT::Inst: { bool done = false; Value r = instanceOp(obj, "__getitem__", idx, done); if (done) return r; break; }
        case OT::View: {         // VX: d.keys()[0] works (Python needs list(d.keys())[0])
            auto* w = (ObjView*)obj.o();
            int64_t k = normIndex(*this, idx, [&] { return (int64_t)w->d->size(); });
            if (w->kind == ObjView::Keys) return w->d->keys()[k];
            if (w->kind == ObjView::Values) return w->d->vals()[k];
            ObjList* t = list(); t->tuple = true; t->v = {w->d->keys()[k], w->d->vals()[k]};
            return Value::obj(t);
        }
        case OT::Vec: { auto* w = (ObjVec*)obj.o(); int64_t k = normIndex(*this, idx, [&] { return 3; }); return Value::num(k == 0 ? w->x : k == 1 ? w->y : w->z); }
        default: break;
    }
    fail("TypeError", std::string("'") + typeName(obj) + "' object is not subscriptable");
}

void VM::setIndex(Value obj, Value idx, Value v) {
    if (obj.isObj()) {
        if (obj.o()->sub == 1) if (Value* m = subInfo(obj.o())->cls->lookup(str("__setitem__"))) { Value args[3] = {obj, idx, v}; callValue(*m, 3, args); return; }
        if (idx.isObj() && idx.o()->type == OT::Inst && sliceClass && ((ObjInst*)idx.o())->cls == sliceClass && obj.o()->type != OT::Inst && obj.o()->type != OT::Dict) {
            auto part = [&](const char* n) { return getAttr(idx, str(n)); };
            setSlice(obj, part("start"), part("stop"), part("step"), v);
            return;
        }
        if (obj.o()->type == OT::Bytes && ((ObjBytes*)obj.o())->mut) {
            auto& d = ((ObjBytes*)obj.o())->data;
            int64_t b = intArg(v, "bytearray");
            if (b < 0 || b > 255) fail("ValueError", "byte must be in range(0, 256)");
            d[normIndex(*this, idx, [&] { return (int64_t)d.size(); })] = (char)b;
            return;
        }
        if (obj.o()->type == OT::List && !((ObjList*)obj.o())->tuple) {
            auto& l = ((ObjList*)obj.o())->v;
            l[normIndex(*this, idx, [&] { return (int64_t)l.size(); })] = v;
            return;
        }
        if (obj.o()->type == OT::Dict && ((ObjDict*)obj.o())->frozen) fail("TypeError", std::string("'") + typeName(obj) + "' object does not support item assignment");
        if (obj.o()->type == OT::Dict && !((ObjDict*)obj.o())->isSet) {
            auto* d = (ObjDict*)obj.o();
            if (d->size() >= limits.maxCollection) error("Dict is too large");
            if (idx.isObj() && idx.o()->type == OT::List && !((ObjList*)idx.o())->tuple) fail("TypeError", "unhashable type: 'list' (a dict key can be a tuple)");
            if (d->owner) [[unlikely]] {             // obj.__dict__[name] = value
                if (!idx.isObj() || idx.o()->type != OT::Str) fail("TypeError", "attribute names must be strings");
                idx = Value::obj(intern((ObjStr*)idx.o()));
            }
            d->set(idx, v);
            return;
        }
        if (obj.o()->type == OT::Inst) {
            Value* m = ((ObjInst*)obj.o())->cls->lookup(str("__setitem__"));
            if (m) { Value args[2] = {idx, v}; callValue(Value::obj(alloc<ObjBound>(obj, *m)), 2, args); return; }
        }
    }
    fail("TypeError", std::string("'") + typeName(obj) + "' object does not support item assignment");
}

/** Turns a class member into what `obj.name` gives: bound method, static function, class-bound method or property value. */
/** Stores a class attribute and notes what makes attribute access or instance creation take the slower path. */
static void storeMember(VM& vm, ObjClass* c, ObjStr* name, Value v) {
    c->define(name, v);
    if (v.isObj() && v.o()->type == OT::Desc) c->hasProp = true;
    if (v.isObj() && v.o()->type == OT::Inst && ((ObjInst*)v.o())->cls->lookup(vm.str("__set__"))) c->hasProp = true;
    const std::string& n = name->s;
    if (n.size() > 6 && n[0] == '_' && n[1] == '_') {
        if (n == "__setattr__") c->hasProp = true;
        if (n == "__new__") c->flags |= ObjClass::F_NEW;
        if (n == "__getattribute__") c->flags |= ObjClass::F_GETATTR;
    }
}

Value VM::bindMember(Value self, Value m, ObjClass* cls) {
    if (m.isObj()) {
        if (m.o()->type == OT::Closure || (m.o()->type == OT::Native && ((ObjNative*)m.o())->binds())) return Value::obj(alloc<ObjBound>(self, m));
        if (m.o()->type == OT::Desc) {
            auto* d = (ObjDesc*)m.o();
            if (d->kind == ObjDesc::Static) return d->fn;
            if (d->kind == ObjDesc::ClassMethod) return Value::obj(alloc<ObjBound>(Value::obj(cls), d->fn));
            return callValue(d->fn, 1, &self);       // property getter
        }
        if (m.o()->type == OT::Inst) {                 // descriptor object: __get__(instance, owner)
            static const char* GET = "__get__";
            ObjStr*& key = nameCache[GET];
            if (!key) key = str(GET);
            if (Value* g = ((ObjInst*)m.o())->cls->lookup(key)) {
                Value args[3] = {m, self.isObj() && self.o()->type == OT::Class ? Value::nil() : self, Value::obj(cls)};
                return callValue(*g, 3, args);
            }
        }
    }
    return m;
}

/** super().name in a method of `owner`: the next class after it in the MRO of type(self). */
Value VM::superAttr(Value self, ObjClass* owner, ObjStr* name) {
    const bool onClass = self.isObj() && self.o()->type == OT::Class;
    ObjClass* start = self.isObj() && !onClass && opClass(self) ? opClass(self) : owner;
    if (onClass && owner) {                             // classmethod, __new__ or a method of a metaclass
        auto* sc = (ObjClass*)self.o();
        start = sc->isSubclassOf(owner) ? sc : sc->meta && sc->meta->isSubclassOf(owner) ? sc->meta : owner;
    }
    if (Value* m = owner && start ? start->lookupAfter(owner, name) : nullptr) {
        if (name->s == "__new__") return m->isObj() && m->o()->type == OT::Desc ? ((ObjDesc*)m->o())->fn : *m;     // a static method
        return bindMember(self, *m, start);
    }
    auto bound = [&](const char* n, NativeFn fn) { return Value::obj(alloc<ObjBound>(self, Value::obj(alloc<ObjNative>(n, std::move(fn))))); };
    if (onClass && name->s == "__call__")               // super().__call__() in a metaclass
        return bound("__call__", [](VM& vm, int argc, Value* a, const KwArgs* kw) { return vm.instantiate(arg<ObjClass>(a[0]), argc - 1, a + 1, kw); });
    if (start && start->nat) {                          // class X(dict): the built-in type comes after all classes
        Value d = typeDunder(start->nat->name, name);
        if (!d.isNil()) return name->s == "__new__" ? d : Value::obj(alloc<ObjBound>(self, d));
        if (builtinHas(start->nat->name, name->s)) { Value u = getAttr(Value::obj(start->nat), name); return onClass ? u : Value::obj(alloc<ObjBound>(self, u)); }
    }
    if (owner && (owner->flags & ObjClass::F_ISMETA)) {
        if (name->s == "__new__") return Value::obj(alloc<ObjNative>("__new__", [](VM& vm, int argc, Value* a, const KwArgs* kw) {       // super().__new__(mcs, name, bases, ns)
            if (argc < 1 || !a[0].isObj() || a[0].o()->type != OT::Class) vm.fail("TypeError", "type.__new__(X): X is not a type object");
            return vm.makeClass(arg<ObjClass>(a[0]), argc - 1, a + 1, kw);
        }));
        if (Value d = typeDunder("type", name); !d.isNil() && name != s_init) return Value::obj(alloc<ObjBound>(self, d));
    }
    if (name != s_init) if (Value* om = objectClass->lookup(name)) return om->isObj() && om->o()->type == OT::Desc ? ((ObjDesc*)om->o())->fn : Value::obj(alloc<ObjBound>(self, *om));
    // super().__init__() with no base class – does nothing
    if (name == s_init) return Value::obj(alloc<ObjNative>("init", [](VM&, int, Value*, const KwArgs*) { return Value::nil(); }));
    fail("AttributeError", "'super' object has no attribute '" + name->s + "'");
}

/** C3 linearisation (the same method resolution order as Python). */
void VM::computeMro(ObjClass* c) {
    std::vector<std::vector<ObjClass*>> seqs;
    for (auto* b : c->bases) seqs.push_back(b->mro.empty() ? std::vector<ObjClass*>{b} : b->mro);
    seqs.push_back(c->bases);
    std::vector<ObjClass*> out{c};
    while (true) {
        bool any = false;
        for (auto& s : seqs) if (!s.empty()) { any = true; break; }
        if (!any) break;
        ObjClass* pick = nullptr;
        for (auto& s : seqs) {
            if (s.empty()) continue;
            ObjClass* cand = s.front();
            bool inTail = false;
            for (auto& t : seqs) for (size_t i = 1; i < t.size(); i++) if (t[i] == cand) inTail = true;
            if (!inTail) { pick = cand; break; }
        }
        if (!pick) fail("TypeError", "Cannot create a consistent method resolution order (MRO) for class " + c->name->s);
        out.push_back(pick);
        for (auto& s : seqs) if (!s.empty() && s.front() == pick) s.erase(s.begin());
        if (out.size() > 1000) fail("TypeError", "Class hierarchy too deep");
    }
    c->mro = std::move(out);
}

/** getattr() for callers that expect the attribute to be missing: no exception for the usual case. false: there is none. */
bool VM::findAttr(Value obj, ObjStr* name, Value& out) {
    missed = false;
    quietMiss = true;
    const size_t fr = frames.size(), st = sp, hd = handlers.size();
    try { out = getAttr(obj, name); }
    catch (VxError& e) {
        if (!errorIs(e, "AttributeError")) throw;
        closeUpvals(st);
        frames.resize(fr);
        sp = st;
        handlers.resize(hd);
        return false;
    }
    return !std::exchange(missed, false);
}

Value VM::getAttr(Value obj, ObjStr* name) {
    const bool quiet = std::exchange(quietMiss, false);
    if (obj.isObj() && obj.o()->sub == 2) {
        auto* c = ((ObjInst*)obj.o())->cls;
        if (Value* m = c->lookup(str("__getattribute__"))) {
            size_t fr = frames.size(), st = sp, hd = handlers.size();
            Value args[2] = {obj, Value::obj(name)};
            try { return callValue(*m, 2, args); }
            catch (VxError& e) {
                Value* ga = c->lookup(str("__getattr__"));
                if (!ga || !errorIs(e, "AttributeError")) throw;
                closeUpvals(st); frames.resize(fr); sp = st; handlers.resize(hd);
                return callValue(*ga, 2, args);
            }
        }
    }
    quietMiss = quiet;
    return getAttrRaw(obj, name);
}

/** obj.__dict__: from now on the attributes live in this dict. */
Value VM::instDict(ObjInst* in) {
    if (!in->fields.dict) {
        ObjDict* d = dict();
        d->owner = in;
        d->touch();
        in->fields.moveTo(d);
        if (!in->sub && in->cls->anyProp()) in->sub = 2;         // the dict may get a name that is a property too: the property wins
    }
    return Value::obj(in->fields.dict);
}

/** obj.__dict__ = {…}: the instance uses that very dict (several instances may share one). */
void VM::setInstDict(ObjInst* in, Value v) {
    if (!v.isObj() || v.o()->type != OT::Dict || ((ObjDict*)v.o())->isSet) fail("TypeError", std::string("__dict__ must be set to a dictionary, not a '") + typeName(v) + "'");
    if (in->cls->slotted) fail("AttributeError", "'" + in->cls->name->s + "' object has no attribute '__dict__'");
    auto* d = (ObjDict*)v.o();
    if (d == in->fields.dict) return;
    if (d->module || d->frozen || d->sub) { auto* c = dict(); c->copyFrom(d); c->frozen = false; d = c; }
    bool plain = true;
    for (size_t i = 0; i < d->size(); i++) {
        const Value k = d->keys()[i];
        if (!k.isObj() || k.o()->type != OT::Str) fail("TypeError", "attribute names must be strings");
        plain &= ((ObjStr*)k.o())->interned;
    }
    if (!plain) {
        Rooted<std::vector<std::pair<Value, Value>>> all(*this);
        for (size_t i = 0; i < d->size(); i++) all.push_back({Value::obj(intern(arg<ObjStr>(d->keys()[i]))), d->vals()[i]});
        d->clear();
        for (auto& [k, x] : all) d->set(k, x);
    }
    if (in->fields.dict && in->fields.dict->owner == in) in->fields.dict->owner = nullptr;
    if (!d->owner) { d->owner = in; d->touch(); }
    in->fields.adopt(d);
}

/** What the class member m gives for obj. A property that raises AttributeError leaves the answer to __getattr__. */
Value VM::memberOf(Value obj, Value m, ObjClass* cls, ObjStr* name, bool hook) {
    const bool runs = m.isObj() && ((m.o()->type == OT::Desc && ((ObjDesc*)m.o())->kind == ObjDesc::Property) || m.o()->type == OT::Inst);
    if (!runs) return bindMember(obj, m, cls);
    static const char* GA = "__getattr__";
    ObjStr*& ga = nameCache[GA];
    if (!ga) ga = str(GA);
    if (!hook || name == ga || !cls->lookup(ga)) return bindMember(obj, m, cls);
    Attempt attempt(*this);
    try { return bindMember(obj, m, cls); } catch (VxError& e) { if (e.fatal || !errorIs(e, "AttributeError")) throw; attempt.undo(); }
    Value args[2] = {obj, Value::obj(name)};
    return callValue(*cls->lookup(ga), 2, args);
}

template <class F> static void eachClass(VM& vm, F f) { for (ObjClass* c : vm.allClasses) f((Obj*)c); }

Value VM::getAttrRaw(Value obj, ObjStr* name) {
    const bool quiet = std::exchange(quietMiss, false);
    const bool hook = !std::exchange(skipGetattr, false);        // object.__getattribute__ never asks __getattr__
    if (obj.isObj() && obj.o()->sub == 1) {            // instance of class X(dict)
        auto* si = subInfo(obj.o());
        if (si->attrs) { auto it = si->attrs->fields.find(name); if (it != si->attrs->fields.end()) return it->second; }
        if (Value* m = si->cls->lookup(name)) return memberOf(obj, *m, si->cls, name, hook);
        if (name->s == "__class__") return Value::obj(si->cls);
        if (name->s == "__dict__") { if (!si->attrs) si->attrs = newInst(si->cls); return instDict(si->attrs); }
        if (name->s == "__doc__" || name->s == "__module__") return getAttr(Value::obj(si->cls), name);
        Value d = typeDunder(si->cls->nat->name, name);
        if (!d.isNil()) return Value::obj(alloc<ObjBound>(obj, d));
        if (!builtinHas(si->cls->nat->name, name->s)) {
            if (Value* ga = hook ? si->cls->lookup(str("__getattr__")) : nullptr) { Value args[2] = {obj, Value::obj(name)}; return callValue(*ga, 2, args); }
            fail("AttributeError", "'" + si->cls->name->s + "' object has no attribute '" + name->s + "'");
        }
    }
    if (obj.isObj()) {
        switch (obj.o()->type) {
            case OT::Inst: {
                auto* in = (ObjInst*)obj.o();
                if (in->sub == 2) if (Value* m = in->cls->lookup(name); m && m->isObj() && ((m->o()->type == OT::Desc && ((ObjDesc*)m->o())->kind == ObjDesc::Property) || (m->o()->type == OT::Inst && ((ObjInst*)m->o())->cls->lookup(str("__set__")) && ((ObjInst*)m->o())->cls->lookup(str("__get__"))))) return memberOf(obj, *m, in->cls, name, hook);
                auto it = in->fields.find(name);
                if (it != in->fields.end()) return it->second;
                if (in->aux && name->s == "__traceback__") { Value a[1] = {obj}; 
                    auto* l = (ObjList*)in->aux;
                    if (l->v.size() >= 2 && l->v[0].isObj() && l->v[0].o()->type == OT::Inst && l->v[1].n() == (double)l->v.size()) return l->v[0];
                    if (Value* mk = lazyGlobal(str("_Traceback"))) {
                        Value tb = callValue(getAttr(*mk, str("of")), 1, a);
                        if (l->v.size() >= 2 && tb.isObj()) { l->v[0] = tb; l->v[1] = Value::num((double)l->v.size()); }
                        return tb;
                    }
                }
                Value* m = in->cls->lookup(name);
                if (m) return memberOf(obj, *m, in->cls, name, hook);
                const std::string& ns = name->s;
                if (ns.size() > 4 && ns[0] == '_' && ns[1] == '_') {
                    if (ns == "__class__") return Value::obj(in->cls);
                    if (ns == "__dict__") {
                        if (in->cls->slotted) fail("AttributeError", "'" + in->cls->name->s + "' object has no attribute '__dict__'");
                        return instDict(in);
                    }
                    if (ns == "__doc__" || ns == "__module__") return getAttr(Value::obj(in->cls), name);
                    if (objectClass) if (Value* om = objectClass->lookup(name)) return Value::obj(alloc<ObjBound>(obj, *om));
                }
                static const char* GA = "__getattr__";
                ObjStr*& gaKey = nameCache[GA];
                if (!gaKey) gaKey = str(GA);
                if (Value* ga = hook ? in->cls->lookup(gaKey) : nullptr) { Value args[2] = {obj, Value::obj(name)}; return callValue(*ga, 2, args); }
                if (quiet) { missed = true; return Value(); }
                fail("AttributeError", "'" + in->cls->name->s + "' object has no attribute '" + name->s + "'");
            }
            case OT::Class: {
                Value* m = ((ObjClass*)obj.o())->lookup(name);
                if (m) {
                    if (m->isObj() && m->o()->type == OT::Desc) {
                        auto* d = (ObjDesc*)m->o();
                        if (d->kind == ObjDesc::Static) return d->fn;
                        if (d->kind == ObjDesc::ClassMethod) return Value::obj(alloc<ObjBound>(obj, d->fn));
                    } else if (m->isObj() && m->o()->type == OT::Inst) return bindMember(obj, *m, (ObjClass*)obj.o());
                    return *m;
                }
                auto* c = (ObjClass*)obj.o();
                if (c->meta) if (Value* mm = c->meta->lookup(name)) return memberOf(obj, *mm, c->meta, name);
                const std::string& ns = name->s;
                if (ns == "__name__") return Value::obj(c->name);
                if (ns == "__qualname__") return Value::obj(c->qualname());
                if (ns == "__module__") return c->module ? Value::obj(c->module) : strv("builtins");
                if (ns == "__doc__") return Value::nil();
                if (ns == "__class__") return typeOf(obj);
                if (ns == "__base__") return c->base ? Value::obj(c->base) : c->nat ? Value::obj(c->nat) : c == objectClass ? Value::nil() : Value::obj(objectClass);
                if (ns == "__subclasses__" || ns == "mro") {
                    const bool subs = ns != "mro";
                    return Value::obj(alloc<ObjBound>(obj, Value::obj(alloc<ObjNative>(ns, [subs](VM& vm, int, Value* a, const KwArgs*) -> Value {
                        if (!subs) { Value m = vm.getAttr(a[0], vm.str("__mro__")); ObjList* l = vm.list(); l->v = ((ObjList*)m.o())->v; return Value::obj(l); }
                        ObjList* l = vm.list();
                        eachClass(vm, [&](Obj* o) { if (o->type == OT::Class) for (auto* b : ((ObjClass*)o)->bases) if (b == a[0].o()) l->v.push_back(Value::obj(o)); });
                        std::sort(l->v.begin(), l->v.end(), [](const Value& x, const Value& y) { return ((ObjClass*)x.o())->serial < ((ObjClass*)y.o())->serial; });
                        return Value::obj(l);
                    }))));
                }
                if (c->nat) {
                    Value d = typeDunder(c->nat->name, name);
                    if (!d.isNil()) return d;
                    if (builtinHas(c->nat->name, ns) && ns[0] != '_') return getAttr(Value::obj(c->nat), name);
                }
                if (ns == "__bases__" || ns == "__mro__") {
                    ObjList* l = list(); l->tuple = true;
                    if (ns == "__bases__") basesOf(c, l->v);
                    else if (c->mro.empty()) l->v.push_back(obj);
                    else for (auto* b : c->mro) l->v.push_back(Value::obj(b));
                    if (c->nat && ns == "__mro__") l->v.push_back(Value::obj(c->nat));
                    if ((c->flags & ObjClass::F_ISMETA) && !c->nat && (ns == "__mro__" || l->v.empty())) l->v.push_back(global("type"));
                    if (c != objectClass && (ns == "__mro__" || l->v.empty())) l->v.push_back(Value::obj(objectClass));
                    return Value::obj(l);
                }
                if (ns == "__dict__") {
                    if (c->view && c->viewVer == classVer) return Value::obj(c->view);
                    ObjDict* d = dict();
                    if (c->module) d->set(strv("__module__"), Value::obj(c->module));
                    for (auto* k : c->order) if (auto it = c->methods.find(k); it != c->methods.end()) d->set(Value::obj(k), it->second);
                    if (Value doc = strv("__doc__"); !d->find(doc)) d->set(doc, Value::nil());
                    for (auto* k : std::vector<ObjStr*>(c->slots)) {
                        bool base = d->find(Value::obj(k)) != nullptr;
                        for (auto* b : c->bases) base = base || b->slotAllowed(k);
                        if (base) continue;
                        roots.push_back(Value::obj(d));
                        Value a[2] = {obj, Value::obj(k)};
                        const Value m = callValue(getAttr(importModule(str("_types")), str("_member")), 2, a);
                        roots.pop_back();
                        d->set(Value::obj(k), m);
                    }
                    c->view = d;
                    c->viewVer = classVer;
                    d->frozen = true;
                    return Value::obj(d);
                }
                if ((((ObjClass*)obj.o())->flags & ObjClass::F_ISMETA) && ns.size() > 4 && ns[0] == '_' && ns[1] == '_') { Value d = typeDunder("type", name); if (!d.isNil()) return d; }       // ABCMeta.__new__ is the one of type
                if (objectClass) if (Value* om = objectClass->lookup(name)) return om->isObj() && om->o()->type == OT::Desc ? ((ObjDesc*)om->o())->fn : *om;
                for (auto* k : ((ObjClass*)obj.o())->mro.empty() ? std::vector<ObjClass*>{(ObjClass*)obj.o()} : ((ObjClass*)obj.o())->mro) if (!k->slots.empty() && k->slotAllowed(name)) { Value a[2] = {Value::obj(k), Value::obj(name)}; return callValue(getAttr(importModule(str("_types")), str("_member")), 2, a); }       // P.x of a class with __slots__
                if (c->meta) if (Value* ga = c->meta->lookup(str("__getattr__"))) { Value args[2] = {obj, Value::obj(name)}; return callValue(*ga, 2, args); }
                if (quiet) { missed = true; return Value(); }
                fail("AttributeError", "type object '" + ((ObjClass*)obj.o())->name->s + "' has no attribute '" + name->s + "'");
            }
            case OT::Closure: {
                auto* c = (ObjClosure*)obj.o();
                static const std::unordered_set<std::string> fixed = {"__defaults__", "__kwdefaults__", "__code__", "__globals__", "__closure__", "__dict__"};
                if (c->own && name->s[0] == '_') if (Value* v = c->own->find(Value::obj(name))) return *v;
                if (c->attrs && !(name->s[0] == '_' && fixed.count(name->s))) if (Value* v = c->attrs->find(Value::obj(name))) return *v;
                if (name->s == "__name__") return strv(c->fn->name);
                if (name->s == "__qualname__") return strv(c->fn->qualname());
                if (name->s == "__doc__") return c->fn->doc ? Value::obj(c->fn->doc) : Value::nil();
                if (name->s == "__module__") { Value* n = (c->fn->globals ? c->fn->globals : globals)->find(strv("__name__")); return n ? *n : Value::nil(); }
                if (name->s == "__call__") return obj;
                if (name->s == "__dict__") { if (!c->attrs) c->attrs = dict(); return Value::obj(c->attrs); }
                if (name->s == "__globals__") return Value::obj(c->fn->globals ? c->fn->globals : globals);
                if (name->s == "__defaults__") {
                    if (c->defTuple) return Value::obj(c->defTuple);
                    if (c->defaults.empty()) return Value::nil();
                    ObjList* l = list(); l->tuple = true;
                    for (int i = 0; i < c->fn->npos; i++) if (c->fn->defIdx[(size_t)i] >= 0) l->v.push_back(c->defaults[(size_t)c->fn->defIdx[(size_t)i]]);
                    return l->v.empty() ? Value::nil() : Value::obj(l);
                }
                if (name->s == "__kwdefaults__") {
                    ObjDict* d = dict();
                    for (int i = c->fn->npos; i < c->fn->nparams; i++) if (c->fn->defIdx[(size_t)i] >= 0) d->set(Value::obj(c->fn->paramNames[(size_t)i]), c->defaults[(size_t)c->fn->defIdx[(size_t)i]]);
                    if (c->kwDict) return Value::obj(c->kwDict);
                    if (!d->size()) return Value::nil();
                    c->kwDict = d;
                    return Value::obj(d);
                }
                if (name->s == "__closure__") {
                    const bool cls = c->owner && c->fn->usesClass;
                    if (c->up.empty() && !cls) return Value::nil();
                    ObjList* l = list(); l->tuple = true;
                    NativeScope ns(*this);
                    const RootScope scope(*this);
                    roots.push_back(Value::obj(l));
                    const Value make = getAttr(importModule(str("types")), str("_closure_cell"));
                    for (size_t i : c->fn->freeOrder(cls)) { Value a[2] = {obj, Value::num((double)i)}; l->v.push_back(callValue(make, 2, a)); }
                    return Value::obj(l);
                }
                if (name->s == "__type_params__") { ObjList* l = list(); l->tuple = true; return Value::obj(l); }
                if (name->s == "__annotations__") {
                    if (!c->annot) c->annot = dict();
                    else if (c->annot->type == OT::Closure) { Value d = callValue(Value::obj(c->annot), 0, nullptr); c->annot = d.o(); }
                    return Value::obj(c->annot);
                }
                if (name->s == "__code__") { Value a[1] = {obj}; return callValue(global("__code_of"), 1, a); }
                if (name->s == "__get__") return Value::obj(alloc<ObjBound>(obj, Value::obj(alloc<ObjNative>("__get__", [](VM& vm, int argc, Value* a, const KwArgs*) {
                    if (argc < 2 || a[1].isNil()) return a[0];
                    return Value::obj(vm.alloc<ObjBound>(a[1], a[0]));
                }))));
                break;
            }
            case OT::Native: {
                auto* n = (ObjNative*)obj.o();
                if (name->s == "__name__" || name->s == "__qualname__") return strv(n->name);
                if (name->s == "__doc__") return Value::nil();
                if (name->s == "__module__") return strv("builtins");
                if (name->s == "__call__" && !(n->isType && n->name == "type")) return obj;
                if (n->isType && name->s == "fromkeys" && n->name == "dict") return global("__dict_fromkeys");
                if (n->isType && name->s == "maketrans" && n->name == "str") return global("__str_maketrans");
                if (n->isType && name->s == "maketrans" && n->name == "bytes") return global("__bytes_maketrans");
                if (n->isType && name->s == "fromhex") return global(n->name == "bytes" ? "__bytes_fromhex" : n->name == "bytearray" ? "__bytearray_fromhex" : "__float_fromhex");
                if (n->isType && n->name == "float" && name->s == "__getformat__") return global("__float_getformat");
                if (n->isType && name->s == "from_bytes" && n->name == "int") return global("__int_from_bytes");
                if (n->isType && name->s[0] == '_') {
                    if (name->s == "__mro__" || name->s == "__bases__") {
                        ObjList* l = list(); l->tuple = true;
                        if (name->s == "__mro__") l->v.push_back(obj);
                        if (n->name == "bool") l->v.push_back(Value::obj(typeObjs["int"]));
                        l->v.push_back(Value::obj(objectClass));
                        return Value::obj(l);
                    }
                    if (name->s == "__dict__") { ObjDict* d = dict(); d->frozen = true; return Value::obj(d); }
                    if (name->s == "__class__") return typeOf(obj);
                    if (name->s == "__subclasses__") return Value::obj(holding("__subclasses__", obj, [n = (ObjNative*)obj.o()](VM& vm, int, Value*, const KwArgs*) -> Value {
                        ObjList* l = vm.list();
                        eachClass(vm, [&](Obj* o) { if (o->type == OT::Class && ((ObjClass*)o)->nat == n && ((ObjClass*)o)->natAt >= 0) l->v.push_back(Value::obj(o)); });
                        std::sort(l->v.begin(), l->v.end(), [](const Value& x, const Value& y) { return ((ObjClass*)x.o())->serial < ((ObjClass*)y.o())->serial; });
                        if (n->name == "int") l->v.insert(l->v.begin(), vm.global("bool"));
                        return Value::obj(l);
                    }));
                    if (name->s == "__class_getitem__") return Value::obj(holding("__class_getitem__", obj, [obj](VM&, int, Value*, const KwArgs*) { return obj; }));
                    Value d = typeDunder(n->name, name);
                    if (!d.isNil()) return d;
                    if (Value* om = objectClass->lookup(name)) return om->isObj() && om->o()->type == OT::Desc ? ((ObjDesc*)om->o())->fn : *om;
                }
                if (n->isType && name->s[0] != '_' && builtinHas(n->name, name->s)) {      // str.upper, list.append…: an unbound method, obj is the first argument
                    ObjNative*& known = dunderCache["." + n->name + "." + name->s];            // str.lower is str.lower
                    if (known) return Value::obj(known);
                    return Value::obj(known = holding(name->s, Value::obj(name), [name, tn = n->name](VM& vm, int argc, Value* args, const KwArgs* kw) -> Value {
                        if (argc < 1) vm.fail("TypeError", "unbound method " + tn + "." + name->s + "() needs an argument");
                        bool found = false;
                        Value r = vm.invokeBuiltinMethod(args[0], name, argc - 1, args + 1, kw, found);
                        if (!found) vm.fail("AttributeError", std::string("'") + vm.typeName(args[0]) + "' object has no attribute '" + name->s + "'");
                        return r;
                    }));
                }
                if (name->s == "__get__" && n->name.rfind("__", 0) == 0) return Value::obj(alloc<ObjBound>(obj, Value::obj(alloc<ObjNative>("__get__", [](VM& vm, int argc, Value* a, const KwArgs*) {      // object.__setattr__.__get__(x)
                    if (argc < 2 || a[1].isNil()) return a[0];
                    return Value::obj(vm.alloc<ObjBound>(a[1], a[0]));
                }))));
                if (n->isType) { if (quiet) { missed = true; return Value(); } fail("AttributeError", "type object '" + n->name + "' has no attribute '" + name->s + "'"); }
                break;
            }
            case OT::Bound: {
                auto* b = (ObjBound*)obj.o();
                if (name->s == "__self__") return b->self;
                if (name->s == "__func__") return b->method;
                if (name->s == "__class__") return typeOf(obj);
                static const std::unordered_set<std::string> own = {"__class__", "__reduce__", "__reduce_ex__", "__eq__", "__ne__", "__hash__", "__repr__", "__str__", "__format__", "__dir__", "__sizeof__"};
                if (name->s[0] == '_' && own.count(name->s)) break;      // of the method object, not of its function
                return getAttr(b->method, name);
            }
            case OT::Dict: {
                auto* dd = (ObjDict*)obj.o();
                if (!dd->isSet && name->s == "fromkeys") return global("__dict_fromkeys");
                if (dd->isSet || obj.o()->sub) break;
                if (builtinHas("dict", name->s)) break;      // d.items is the method even when there is a key "items"
                if (Value* v = dd->find(Value::obj(name))) return *v;
                break;
            }
            case OT::Module: {
                auto* dd = ((ObjModule*)obj.o())->d;
                if (Value* v = dd->find(Value::obj(name))) return *v;
                if (name->s == "__dict__") return Value::obj(dd);
                if (name->s == "__class__") return getAttr(importModule(str("types")), str("ModuleType"));
                if (Value* ga = dd->find(Value::obj(str("__getattr__")))) { Value a[1] = {Value::obj(name)}; return callValue(*ga, 1, a); }
                if ((name->s == "__spec__" || name->s == "__loader__") && policy.profile != Policy::Sandbox) {
                    Value self = obj, spec = callValue(getAttr(importModule(str("importlib.util")), str("_spec_of")), 1, &self);
                    dd->set(strv("__spec__"), spec);
                    dd->set(strv("__loader__"), spec.isNil() ? spec : getAttr(spec, str("loader")));
                    return *dd->find(Value::obj(name));
                }
                // a submodule imported by someone else: `import os.path` / `import pkg.sub`
                Value* mn = dd->find(strv("__name__"));
                if (mn && mn->isObj() && mn->o()->type == OT::Str) if (Value* sm = modules->find(text(((ObjStr*)mn->o())->s + "." + name->s))) return *sm;
                if (dd == globals) if (Value* late = lazyGlobal(name)) return *late;
                if (quiet) { missed = true; return Value(); }
                fail("AttributeError", "module '" + (mn ? toStr(*mn) : "?") + "' has no attribute '" + name->s + "'");
            }
            case OT::Desc: {
                auto* d = (ObjDesc*)obj.o();
                if (d->attrs) if (Value* x = d->attrs->find(Value::obj(name))) return *x;
                if (d->kind == ObjDesc::Property && (name->s == "setter" || name->s == "getter" || name->s == "deleter")) {
                    int part = name->s[0] == 's' ? 1 : name->s[0] == 'd' ? 2 : 0;
                    Value self = obj;
                    return Value::obj(holding(name->s, self, [self, part](VM& vm, int argc, Value* a, const KwArgs*) {
                        if (argc != 1) vm.fail("TypeError", "property.setter takes 1 argument");
                        auto* old = (ObjDesc*)self.o();
                        auto* nd = vm.alloc<ObjDesc>(ObjDesc::Property, part ? old->fn : a[0]);
                        nd->setter = part == 1 ? a[0] : old->setter;
                        nd->deleter = part == 2 ? a[0] : old->deleter;
                        return Value::obj(nd);
                    }));
                }
                if (name->s == "__func__" || name->s == "fget" || name->s == "__wrapped__") return d->fn;
                if (name->s == "__get__") return Value::obj(alloc<ObjBound>(obj, Value::obj(alloc<ObjNative>("__get__", [](VM& vm, int argc, Value* a, const KwArgs*) -> Value {
                    if (argc < 2 || argc > 3 || !(a[0].isObj() && a[0].o()->type == OT::Desc)) vm.fail("TypeError", "__get__() takes an instance and its class");
                    auto* d = arg<ObjDesc>(a[0]);
                    if (d->kind == ObjDesc::Static) return d->fn;
                    if (d->kind == ObjDesc::ClassMethod) return Value::obj(vm.alloc<ObjBound>(argc > 2 && !a[2].isNil() ? a[2] : vm.typeOf(a[1]), d->fn));
                    if (a[1].isNil()) return a[0];
                    if (d->fn.isNil()) vm.fail("AttributeError", "property has no getter");
                    Value self = a[1];
                    return vm.callValue(d->fn, 1, &self);
                }))));
                if (d->kind == ObjDesc::Property && (name->s == "__set__" || name->s == "__delete__")) return Value::obj(alloc<ObjBound>(obj, Value::obj(alloc<ObjNative>(name->s, [set = name->s == "__set__"](VM& vm, int argc, Value* a, const KwArgs*) -> Value {
                    if (argc != (set ? 3 : 2) || !(a[0].isObj() && a[0].o()->type == OT::Desc)) vm.fail("TypeError", "wrong number of arguments");
                    auto* d = arg<ObjDesc>(a[0]);
                    const Value f = set ? d->setter : d->deleter;
                    if (f.isNil()) vm.fail("AttributeError", set ? "property has no setter" : "property has no deleter");
                    Value args[2] = {a[1], set ? a[2] : Value::nil()};
                    vm.callValue(f, set ? 2 : 1, args);
                    return Value::nil();
                }))));
                if (name->s == "__isabstractmethod__") {
                    for (Value f : {d->fn, d->setter, d->deleter}) if (f.isObj() && f.o()->type != OT::Native) {
                        { Attempt attempt(*this); try { if (truthy(getAttr(f, name))) return Value::boolean(true); } catch (VxError& e) { if (!errorIs(e, "AttributeError")) throw; attempt.undo(); } }
                    }
                    return Value::boolean(false);
                }
                if (d->kind != ObjDesc::Property && d->fn.isObj() && (name->s == "__name__" || name->s == "__qualname__" || name->s == "__module__" || name->s == "__annotations__")) return getAttr(d->fn, name);
                if (name->s == "fset") return d->setter;
                if (name->s == "fdel") return d->deleter;
                if (name->s == "__doc__" && d->fn.isObj()) return getAttr(d->fn, name);
                if (d->kind != ObjDesc::Property && d->fn.isObj() && d->fn.o()->type == OT::Closure) {
                    if (name->s == "__dict__") {
                        ObjDict* all = dict();
                        roots.push_back(Value::obj(all));
                        if (ObjDict* from = d->attrs) for (size_t i = 0; i < from->rawSize(); i++) if (from->rawLive(i)) all->set(from->rawKey(i), from->rawVal(i));
                        roots.pop_back();
                        return Value::obj(all);
                    }
                }
                break;
            }
            case OT::Vec: {
                auto* w = (ObjVec*)obj.o();
                if (name->s.size() == 1) {
                    if (name->s[0] == 'x') return Value::num(w->x);
                    if (name->s[0] == 'y') return Value::num(w->y);
                    if (name->s[0] == 'z') return Value::num(w->z);
                }
                break;
            }
            default: break;
        }
    }
    if (name->s.size() > 4 && name->s.compare(0, 2, "__") == 0 && !(obj.isObj() && (obj.o()->type == OT::Inst || obj.o()->type == OT::Class))) {
        if (name->s == "__class__") return typeOf(obj);
        Value d = typeDunder(rawTypeName(obj), name);
        if (!d.isNil()) return Value::obj(alloc<ObjBound>(obj, d));
    }
    {
        const std::string& ns = name->s;
        const Value v = unbox(obj);
        if (v.isNum() || v.isBool() || (v.isObj() && v.o()->type == OT::BigInt)) {
            if (ns == "real" || (ns == "numerator" && !v.fl())) return v.isBool() ? Value::num(v.b()) : v;
            if (ns == "imag") return Value::numf(0, v.isNum() && v.fl());
            if (ns == "denominator" && !v.fl()) return Value::num(1);
        } else if (v.isObj() && v.o()->type == OT::Range && (ns == "start" || ns == "stop" || ns == "step")) {
            auto* r = (ObjRange*)v.o();
            return Value::num(ns == "start" ? r->start : ns == "stop" ? r->stop : r->step);
        } else if (v.isObj() && v.o()->type == OT::Gen) {
            auto* g = (ObjGen*)v.o();
            if (ns == "gi_running" || ns == "cr_running" || ns == "ag_running") return Value::boolean(g->running);
            if (ns == "gi_frame" || ns == "cr_frame" || ns == "ag_frame") return g->done ? Value::nil() : Value::boolean(true);
            if (ns == "gi_code" || ns == "cr_code" || ns == "ag_code") { Value a[1] = {Value::obj(g->cl)}; return callValue(global("__code_of"), 1, a); }
            if (ns == "gi_yieldfrom" || ns == "cr_await" || ns == "ag_await") return Value::nil();
            if (ns == "__name__" || ns == "__qualname__") return strv(g->cl->fn->name);
        } else if (v.isObj() && v.o()->type == OT::Iter && ns == "__setstate__") {
            return Value::obj(alloc<ObjBound>(obj, Value::obj(alloc<ObjNative>("__setstate__", [](VM& vm, int argc, Value* a, const KwArgs*) -> Value {
                if (argc != 2) vm.fail("TypeError", "__setstate__() takes exactly one argument (" + std::to_string(argc - 1) + " given)");
                auto* it = arg<ObjIter>(a[0]);
                const double to = vm.numArg(a[1], "__setstate__");
                if (!it->src.isObj() || it->i == INT64_MAX) return Value::nil();
                int64_t size;
                switch (it->src.o()->type) {
                    case OT::List: size = (int64_t)((ObjList*)it->src.o())->v.size(); break;
                    case OT::Range: size = ((ObjRange*)it->src.o())->size(); break;
                    case OT::Bytes: size = (int64_t)((ObjBytes*)it->src.o())->data.size(); break;
                    case OT::Str: {         // the position is kept in bytes
                        const std::string& s = ((ObjStr*)it->src.o())->s;
                        int64_t left = to > 0 ? (int64_t)std::min(to, (double)s.size()) : 0, at = 0;
                        while (left > 0 && at < (int64_t)s.size()) { at++; while (at < (int64_t)s.size() && ((unsigned char)s[at] & 0xC0) == 0x80) at++; left--; }
                        it->i = at;
                        return Value::nil();
                    }
                    default: vm.fail("TypeError", std::string("the position of a ") + vm.typeName(a[0]) + " cannot be set");
                }
                it->i = to > 0 ? (int64_t)std::min(to, (double)size) : 0;
                return Value::nil();
            }))));
        } else if (v.isObj() && v.o()->type == OT::Iter && ns == "__length_hint__") {
            return Value::obj(alloc<ObjBound>(obj, Value::obj(alloc<ObjNative>("__length_hint__", [](VM& vm, int, Value* a, const KwArgs*) -> Value {
                if (!a[0].isObj() || a[0].o()->type != OT::Iter) vm.fail("TypeError", "not an iterator");
                auto* it = arg<ObjIter>(a[0]);
                if (!it->src.isObj()) return Value::num(0);
                int64_t n = 0, at = it->i;
                switch (it->src.o()->type) {
                    case OT::List: n = (int64_t)((ObjList*)it->src.o())->v.size(); break;
                    case OT::Range: n = ((ObjRange*)it->src.o())->size(); break;
                    case OT::Bytes: n = (int64_t)((ObjBytes*)it->src.o())->data.size(); break;
                    case OT::Dict: case OT::View: n = (int64_t)it->n; at = it->i == INT64_MAX ? n : it->seen; break;
                    default: return vm.notImplemented;
                }
                return Value::num((double)std::max<int64_t>(0, n - at));
            }))));
        } else if (isView(v) && ns == "mapping") return Value::obj(((ObjView*)v.o())->d);
    }
    if ((name->s == "fromhex" || name->s == "from_bytes" || name->s == "maketrans" || name->s == "fromkeys") && builtinHas(rawTypeName(obj), name->s))      // (5).from_bytes(…): of the type
        if (Value* t = globals->find(strv(rawTypeName(obj))); t && t->isObj() && t->o()->type == OT::Native) return getAttr(*t, name);
    // A method of a built-in type used as a value (f = items.append)
    auto* n = holding(name->s, Value::obj(name), [name](VM& vm, int argc, Value* args, const KwArgs* kw) -> Value {
        bool found = false;
        Value r = vm.invokeBuiltinMethod(args[0], name, argc - 1, args + 1, kw, found);
        if (!found) vm.fail("AttributeError", std::string(vm.typeName(args[0])) + " has no method '" + name->s + "'");
        return r;
    });
    bool exists = !obj.isNil() && (builtinHas(rawTypeName(obj), name->s) || (obj.isObj() && obj.o()->type == OT::Vec));
    if (!exists) { if (quiet) { missed = true; return Value(); } fail("AttributeError", std::string("'") + (obj.isNil() ? "NoneType" : typeName(obj)) + "' object has no attribute '" + name->s + "'"); }
    return Value::obj(alloc<ObjBound>(obj, Value::obj(n)));
}

void VM::setAttr(Value obj, ObjStr* name, Value v) {
    if (obj.isObj() && obj.o()->sub == 1) if (Value* m = subInfo(obj.o())->cls->lookup(str("__setattr__"))) { Value args[3] = {obj, Value::obj(name), v}; callValue(*m, 3, args); return; }
    if (obj.isObj() && obj.o()->type == OT::Inst && ((ObjInst*)obj.o())->cls->anyProp()) {
        static const char* SA = "__setattr__";
        ObjStr*& key = nameCache[SA];
        if (!key) key = str(SA);
        if (Value* m = ((ObjInst*)obj.o())->cls->lookup(key)) { Value args[3] = {obj, Value::obj(name), v}; callValue(*m, 3, args); return; }
    }
    if (obj.isObj() && obj.o()->type == OT::Class && ((ObjClass*)obj.o())->meta && !((ObjClass*)obj.o())->open)
        if (Value* m = ((ObjClass*)obj.o())->meta->lookup(str("__setattr__"))) { Value args[3] = {obj, Value::obj(name), v}; callValue(*m, 3, args); return; }
    setAttrRaw(obj, name, v);
}

void VM::delAttrRaw(Value obj, ObjStr* name) {
    if (obj.o()->type == OT::Class) {
        auto* c = (ObjClass*)obj.o();
        classVer++;
        if (!c->methods.erase(name)) fail("AttributeError", "type object '" + c->name->s + "'" + " has no attribute '" + name->s + "'");
        c->order.erase(std::find(c->order.begin(), c->order.end(), name));
        return;
    }
    if (obj.o()->type != OT::Inst) return delAttr(obj, name);
    auto* in = (ObjInst*)obj.o();
    if (in->cls->anyProp()) if (Value* m = in->cls->lookup(name); m && m->isObj()) {
        if (m->o()->type == OT::Desc && ((ObjDesc*)m->o())->kind == ObjDesc::Property) {
            Value fd = ((ObjDesc*)m->o())->deleter;
            if (fd.isNil()) fail("AttributeError", "property '" + name->s + "' of '" + in->cls->name->s + "' object has no deleter");
            callValue(fd, 1, &obj);
            return;
        }
        if (m->o()->type == OT::Inst) if (Value* dl = ((ObjInst*)m->o())->cls->lookup(str("__delete__"))) { Value args[2] = {*m, obj}; callValue(*dl, 2, args); return; }
    }
    if (!in->fields.erase(name)) fail("AttributeError", "'" + in->cls->name->s + "' object has no attribute '" + name->s + "'");
}

/** del obj.name */
void VM::delAttr(Value obj, ObjStr* name) {
    if (obj.isObj() && obj.o()->type == OT::Inst) {
        auto* in = (ObjInst*)obj.o();
        if (Value* m = in->cls->lookup(str("__delattr__"))) { Value args[2] = {obj, Value::obj(name)}; callValue(*m, 2, args); return; }
        delAttrRaw(obj, name);
        return;
    }
    if (obj.isObj() && obj.o()->sub == 1) {
        auto* si = subInfo(obj.o());
        if (!si->attrs || !si->attrs->fields.erase(name)) fail("AttributeError", "'" + si->cls->name->s + "' object has no attribute '" + name->s + "'");
        return;
    }
    if (ObjDict* names = moduleDict(obj)) {
        if (!names->erase(Value::obj(name))) fail("AttributeError", toStr(obj) + " has no attribute '" + name->s + "'");
        return;
    }
    if (obj.isObj() && obj.o()->type == OT::Class) {
        auto* c = (ObjClass*)obj.o();
        if (c->meta && !c->open) if (Value* m = c->meta->lookup(str("__delattr__"))) { Value args[2] = {obj, Value::obj(name)}; callValue(*m, 2, args); return; }
        return delAttrRaw(obj, name);
    }
    if (obj.isObj() && obj.o()->type == OT::Closure && ((ObjClosure*)obj.o())->own && ((ObjClosure*)obj.o())->own->erase(Value::obj(name))) return;
    if (obj.isObj() && obj.o()->type == OT::Closure && ((ObjClosure*)obj.o())->attrs && ((ObjClosure*)obj.o())->attrs->erase(Value::obj(name))) return;
    fail("AttributeError", std::string("Cannot delete attribute '") + name->s + "' of type " + typeName(obj));
}

Value VM::typeOf(Value v) {
    if (moduleDict(v)) return getAttr(importModule(str("types")), str("ModuleType"));
    if (v.isObj() && v.o()->type == OT::Inst) return Value::obj(((ObjInst*)v.o())->cls);
    if (v.isObj() && v.o()->sub == 1) return Value::obj(subInfo(v.o())->cls);
    if (v.isObj() && v.o()->type == OT::Class && ((ObjClass*)v.o())->meta) return Value::obj(((ObjClass*)v.o())->meta);
    std::string n = v.isNil() ? "NoneType" : typeName(v);
    if (n == "method" && ((ObjBound*)v.o())->method.isObj() && ((ObjBound*)v.o())->method.o()->type == OT::Native) n = "builtin_function_or_method";
    if (n == "function" && v.o()->type == OT::Native) n = "builtin_function_or_method";
    ObjNative*& t = typeObjs[n];
    if (!t) {
        t = alloc<ObjNative>(n, [n](VM& vm, int argc, Value* args, const KwArgs* kw) -> Value {
            if (n == "function") return vm.makeFunction(argc, args, kw);
            if (n == "method") {
                if (argc != 2) vm.fail("TypeError", "method expected 2 arguments, got " + std::to_string(argc));
                if (!vm.truthy(vm.callValue(vm.global("callable"), 1, args))) vm.fail("TypeError", "first argument must be callable");
                if (args[1].isNil()) vm.fail("TypeError", "instance must not be None");
                return Value::obj(vm.alloc<ObjBound>(args[1], args[0]));
            }
            if (!argc && n == "NoneType") return Value::nil();
            if (!argc && n == "NotImplementedType") return vm.notImplemented;
            if (!argc && n == "ellipsis") return vm.global("Ellipsis");
            vm.fail("TypeError", "cannot create '" + n + "' instances"); });
        t->isType = true;
    }
    return Value::obj(t);
}

/** types.FunctionType(code, globals, name, argdefs, closure): the function behind the code object with other globals. */
Value VM::makeFunction(int argc, Value* args, const KwArgs* kw) {
    Value a[5];
    static const char* names[5] = {"code", "globals", "name", "argdefs", "closure"};
    for (int i = 0; i < argc && i < 5; i++) a[i] = args[i];
    if (kw) for (auto& [k, v] : *kw) for (int i = 0; i < 5; i++) if (k->s == names[i]) a[i] = v;
    const Value hidden = a[0].isObj() && a[0].o()->type == OT::Inst && arg<ObjInst>(a[0])->fields.count(str("_function")) ? getAttr(a[0], str("_function")) : Value::nil();
    if (!hidden.isObj() || hidden.o()->type != OT::Closure) fail("TypeError", "function() argument 'code' must be the code of a function");
    if (!a[1].isObj() || a[1].o()->type != OT::Dict) fail("TypeError", "function() argument 'globals' must be dict");
    auto* src = (ObjClosure*)hidden.o();
    auto* g = arg<ObjDict>(a[1]);
    NativeScope scope(*this);
    std::vector<std::pair<ObjFunc*, ObjFunc*>> made;
    std::function<ObjFunc*(ObjFunc*)> clone = [&](ObjFunc* f) {
        for (auto& [x, y] : made) if (x == f) return y;
        ObjFunc* c = alloc<ObjFunc>();
        c->copyFrom(*f);
        c->globals = g == globals ? nullptr : g;
        made.push_back({f, c});
        for (auto& k : c->consts) if (k.isObj() && k.o()->type == OT::Func) k = Value::obj(clone((ObjFunc*)k.o()));
        return c;
    };
    ObjFunc* f = clone(src->fn);
    const Value name = a[2].isNil() ? getAttr(a[0], str("co_name")) : a[2];
    if (name.isObj() && name.o()->type == OT::Str) { f->name = ((ObjStr*)name.o())->s; f->qual.clear(); }
    f->file = toStr(getAttr(a[0], str("co_filename")));
    auto* cl = alloc<ObjClosure>(f);
    cl->up = src->up;
    if (a[4].isObj() && a[4].o()->type == OT::List) {
        auto& cells = arg<ObjList>(a[4])->v;
        if (cells.size() != cl->up.size()) fail("ValueError", src->fn->name + " requires closure of length " + std::to_string(cl->up.size()) + ", not " + std::to_string(cells.size()));
        for (size_t i = 0; i < cells.size(); i++) {
            const Value now = getAttr(cells[i], str("cell_contents"));
            if (now.t() == cl->up[i]->loc->t() && (now.isObj() ? now.o() == cl->up[i]->loc->o() : equal(now, *cl->up[i]->loc))) continue;       // the same variable
            auto* u = alloc<ObjUpval>(nullptr);
            u->closed = now;
            u->loc = &u->closed;
            cl->up[i] = u;
        }
    } else if (!cl->up.empty()) fail("TypeError", "arg 5 (closure) must be tuple");
    cl->defaults = src->defaults;
    setAttr(Value::obj(cl), str("__defaults__"), a[3]);
    return Value::obj(cl);
}

[[noreturn]] void VM::stopIteration(Value result) {
    roots.push_back(result);
    Value e = makeError("StopIteration", "");
    roots.push_back(e);
    if (e.isObj() && e.o()->type == OT::Inst) {
        ObjList* args = list(); args->tuple = true;
        if (!result.isNil()) args->v.push_back(result);
        ((ObjInst*)e.o())->fields[str("args")] = Value::obj(args);
        ((ObjInst*)e.o())->fields[str("value")] = result;
        if (!result.isNil()) ((ObjInst*)e.o())->fields[str("message")] = strv(toStr(result));
    }
    roots.pop_back(); roots.pop_back();
    throwValue(e);
}

static bool vmIsStop(VM& vm, Value exc) { VxError e(""); e.payload = exc; return vm.isStopIteration(e); }
/** PEP 479: a StopIteration that leaves a generator must not end the caller's loop silently. */
[[noreturn]] void VM::stopInside(Value cause, const std::string& text) {
    RootScope scope(*this);
    roots.push_back(cause);
    Value r = makeError("RuntimeError", text);
    if (r.isObj() && r.o()->type == OT::Inst) {
        for (const char* n : {"__cause__", "__context__"}) ((ObjInst*)r.o())->fields[str(n)] = cause;
        ((ObjInst*)r.o())->fields[str("__suppress_context__")] = Value::boolean(true);
    }
    throwValue(r);
}

bool VM::isStopIteration(const VxError& e) {
    if (e.fatal) return false;
    if (e.kind == "StopIteration") return true;
    if (!e.payload.isObj() || e.payload.o()->type != OT::Inst) return false;
    auto c = errClasses.find("StopIteration");
    return c != errClasses.end() && ((ObjInst*)e.payload.o())->cls->isSubclassOf(c->second);
}

void VM::setAttrRaw(Value obj, ObjStr* name, Value v) {
    if (obj.isObj()) {
        if (obj.o()->type == OT::Inst) {
            auto* in = (ObjInst*)obj.o();
            if (in->cls->anyProp()) {        // only classes with a property need the descriptor lookup
                Value* m = in->cls->lookup(name);
                if (m && m->isObj() && m->o()->type == OT::Desc && ((ObjDesc*)m->o())->kind == ObjDesc::Property) {
                    auto* d = (ObjDesc*)m->o();
                    if (d->setter.isNil()) fail("AttributeError", "property '" + name->s + "' of '" + in->cls->name->s + "' object has no setter");
                    Value args[2] = {obj, v};
                    callValue(d->setter, 2, args);
                    return;
                }
                if (m && m->isObj() && m->o()->type == OT::Inst) {        // data descriptor: __set__(instance, value)
                    if (Value* st = ((ObjInst*)m->o())->cls->lookup(str("__set__"))) { Value args[3] = {*m, obj, v}; callValue(*st, 3, args); return; }
                }
            }
            if (name->s[0] == '_' && name->s == "__dict__") return setInstDict(in, v);
            if (name->s[0] == '_' && name->s == "__class__") {
                auto* c = v.isObj() && v.o()->type == OT::Class ? (ObjClass*)v.o() : nullptr;
                if (!c || c->nat || c->slotted || in->cls->slotted || (c->flags & ObjClass::F_EXC) != (in->cls->flags & ObjClass::F_EXC)) fail("TypeError", "__class__ assignment only supported for mutable types or ModuleType subclasses");
                in->cls = c;
                in->fields.touch();
                in->sub = c->flags & ObjClass::F_GETATTR ? 2 : 0;
                return;
            }
            if (in->cls->slotted && !in->cls->slotAllowed(name)) fail("AttributeError", "'" + in->cls->name->s + "' object has no attribute '" + name->s + "'");
            in->fields[name] = v;
            if (in->fields.n > in->cls->fieldHint && in->fields.n <= 64) in->cls->fieldHint = in->fields.n;
            return;
        }
        if (obj.o()->sub == 1) {
            auto* si = subInfo(obj.o());
            if (Value* m = si->cls->lookup(name); m && m->isObj() && m->o()->type == OT::Desc && ((ObjDesc*)m->o())->kind == ObjDesc::Property) {
                if (((ObjDesc*)m->o())->setter.isNil()) fail("AttributeError", "property '" + name->s + "' of '" + si->cls->name->s + "' object has no setter");
                Value args[2] = {obj, v};
                callValue(((ObjDesc*)m->o())->setter, 2, args);
                return;
            }
            if (!si->attrs) si->attrs = newInst(si->cls);
            si->attrs->fields[name] = v;
            return;
        }
        if (obj.o()->type == OT::Dict) {
            if (((ObjDict*)obj.o())->frozen || ((ObjDict*)obj.o())->isSet) fail("AttributeError", std::string("'") + typeName(obj) + "' object has no attribute '" + name->s + "'");
            ((ObjDict*)obj.o())->set(Value::obj(name), v);
            return;
        }
        if (obj.o()->type == OT::Module) {
            auto* names = ((ObjModule*)obj.o())->d;
            if (name->s == "stdout") if (Value* sys = modules->find(strv("sys")); sys && moduleDict(*sys) == names) {      // print() follows sys.stdout
                Value* orig = names->find(strv("__stdout__"));
                stdoutObj = orig && orig->isObj() && v.isObj() && orig->o() == v.o() ? Value::nil() : v;
            }
            if (names != globals && !names->find(Value::obj(name)) && globals->find(Value::obj(name))) shadowed(names);
            names->set(Value::obj(name), v);
            return;
        }
        if (obj.o()->type == OT::Closure && name->s == "__code__") {
            auto* c = (ObjClosure*)obj.o();
            NativeScope scope(*this);
            Value args[5] = {v, Value::obj(c->fn->globals ? c->fn->globals : globals), Value::nil(), Value::nil(), getAttr(v, str("_function"))};
            const size_t want = args[4].isObj() && args[4].o()->type == OT::Closure ? arg<ObjClosure>(args[4])->up.size() : 0;
            if (want != c->up.size()) fail("ValueError", c->fn->name + "() requires a code object with " + std::to_string(c->up.size()) + " free vars, not " + std::to_string(want));
            args[4] = getAttr(obj, str("__closure__"));
            const Value defs = getAttr(obj, str("__defaults__")), kwd = getAttr(obj, str("__kwdefaults__"));
            const std::string nm = c->fn->name, qn = c->fn->qual;
            c->fn = ((ObjClosure*)makeFunction(5, args, nullptr).o())->fn;
            c->fn->name = nm; c->fn->qual = qn;
            c->defaults.clear();
            for (auto& d : c->fn->defIdx) d = -1;
            setAttr(obj, str("__defaults__"), defs);
            if (!kwd.isNil()) setAttr(obj, str("__kwdefaults__"), kwd);
            return;
        }
        if (obj.o()->type == OT::Closure && (name->s == "__defaults__" || name->s == "__kwdefaults__")) {        // the function gets code of its own: others may share it
            auto* c = (ObjClosure*)obj.o();
            const bool kw = name->s[2] == 'k';
            if (!v.isNil() && !(v.isObj() && v.o()->type == (kw ? OT::Dict : OT::List))) fail("TypeError", name->s + (kw ? " must be set to a dict object" : " must be set to a tuple object"));
            NativeScope scope(*this);
            ObjFunc* f = alloc<ObjFunc>();
            f->copyFrom(*c->fn);
            Rooted<std::vector<Value>> d(*this);
            const int n = f->npos, given = kw || v.isNil() ? 0 : (int)std::min<size_t>(((ObjList*)v.o())->v.size(), (size_t)n);
            for (int i = 0; i < f->nparams; i++) {
                int16_t& at = f->defIdx[(size_t)i];
                Value x = Value::unset();
                if (kw == (i >= n)) {
                    if (!kw && i >= n - given) x = ((ObjList*)v.o())->v[((ObjList*)v.o())->v.size() - (size_t)(n - i)];
                    if (kw && !v.isNil()) if (Value* k = ((ObjDict*)v.o())->find(Value::obj(f->paramNames[(size_t)i]))) x = *k;
                } else if (at >= 0) x = c->defaults[(size_t)at];
                at = x.isUnset() ? -1 : (int16_t)d.size();
                if (at >= 0) d.push_back(x);
            }
            c->fn = f;
            c->defaults = d;
            if (!kw) c->defTuple = v.isNil() ? nullptr : (ObjList*)v.o();
            if (kw) c->kwDict = v.isNil() ? nullptr : (ObjDict*)v.o();
            return;
        }
        if (obj.o()->type == OT::Closure) {
            auto* c = (ObjClosure*)obj.o();
            static const std::unordered_set<std::string> fields = {"__name__", "__qualname__", "__module__", "__doc__", "__annotations__", "__type_params__", "__annotate__"};
            ObjDict*& to = name->s[0] == '_' && fields.count(name->s) ? c->own : c->attrs;       // `own`: not part of f.__dict__
            if (!to) to = dict();
            to->set(Value::obj(name), v);
            return;
        }
        if (obj.o()->type == OT::Desc && ((ObjDesc*)obj.o())->kind != ObjDesc::Property) {
            auto* d = (ObjDesc*)obj.o();
            if (!d->attrs) d->attrs = dict();
            d->attrs->set(Value::obj(name), v);
            return;
        }
        if (obj.o()->type == OT::Class) {
            auto* c = (ObjClass*)obj.o();
            if (name->s == "__qualname__") { if (!v.isObj() || v.o()->type != OT::Str) fail("TypeError", "can only assign string to " + c->name->s + ".__qualname__, not '" + typeName(v) + "'"); c->qual = (ObjStr*)v.o(); return; }
            if (name->s == "__name__" || name->s == "__module__") { if (v.isObj() && v.o()->type == OT::Str) (name->s == "__name__" ? c->name : c->module) = (ObjStr*)v.o(); return; }
            storeMember(*this, c, name, v);
            return;
        }
        if (obj.o()->type == OT::Vec) {
            auto* w = (ObjVec*)obj.o();
            double d = numArg(v, "Vec3");
            if (name->s == "x") { w->x = d; return; }
            if (name->s == "y") { w->y = d; return; }
            if (name->s == "z") { w->z = d; return; }
            fail("AttributeError", "Vec3 has only the fields x, y, z");
        }
    }
    fail("AttributeError", std::string("'") + (obj.isNil() ? "NoneType" : typeName(obj)) + "' object has no attribute '" + name->s + "' (cannot be set)");
}

Value VM::iterate(Value src) {
    if (src.isObj()) {
        if (src.o()->sub == 1) {
            bool done = false;
            Value it = instanceOp(src, "__iter__", Value::nil(), done);
            if (done) {
                if (it.isObj() && it.o() == src.o()) fail("TypeError", "__iter__ of a class derived from a built-in type must return an iterator");
                return iterate(it);
            }
        }
        switch (src.o()->type) {
            case OT::Iter: return src;
            case OT::Gen: if (((ObjGen*)src.o())->cl->fn->async) break; return Value::obj(alloc<ObjIter>(src));
            case OT::View: case OT::List: case OT::Str: case OT::Dict: case OT::Range: case OT::Lazy: case OT::Bytes: return Value::obj(alloc<ObjIter>(src));
            case OT::Vec: {     // x, y, z = vector
                auto* w = (ObjVec*)src.o();
                ObjList* l = list(); l->tuple = true;
                l->v = {Value::num(w->x), Value::num(w->y), Value::num(w->z)};
                roots.push_back(Value::obj(l));
                Value it = Value::obj(alloc<ObjIter>(Value::obj(l)));
                roots.pop_back();
                return it;
            }
            case OT::Class: {
                bool done = false;
                Value it = instanceOp(src, "__iter__", Value::nil(), done);
                if (done) return iterate(it);
                break;
            }
            case OT::Inst: {
                // iterator protocol: __iter__() returns a collection or an object with __next__ (StopIteration ends it)
                Value cur = src;
                for (int depth = 0; depth < 2; depth++) {
                    if (!cur.isObj() || cur.o()->type != OT::Inst) {
                        if (depth && (!cur.isObj() || (cur.o()->type != OT::Iter && cur.o()->type != OT::Gen && cur.o()->type != OT::Lazy && cur.o()->type != OT::List))) fail("TypeError", std::string("iter() returned non-iterator of type '") + (cur.isNil() ? "NoneType" : typeName(cur)) + "'");
                        return iterate(cur);
                    }
                    auto* in = (ObjInst*)cur.o();
                    if (depth > 0 && in->cls->lookup(str("__next__"))) return Value::obj(alloc<ObjIter>(cur));
                    Value* m = in->cls->lookup(str("__iter__"));
                    if (!m) {
                        if (in->cls->lookup(str("__next__"))) return Value::obj(alloc<ObjIter>(cur));
                        if (depth == 0 && in->cls->lookup(str("__getitem__"))) {      // old sequence protocol: obj[0], obj[1], … until IndexError
                            Value f = global("__seq_iter");
                            return iterate(callValue(f, 1, &cur));
                        }
                        break;
                    }
                    Value next = callValue(*m, 1, &cur);
                    if (next.isObj() && next.o() == cur.o()) {      // __iter__ returned self
                        if (!in->cls->lookup(str("__next__"))) fail("TypeError", "iter() returned non-iterator of type '" + in->cls->name->s + "'");
                        return Value::obj(alloc<ObjIter>(cur));
                    }
                    cur = next;
                }
                if (cur.o() != src.o()) fail("TypeError", std::string("iter() returned non-iterator of type '") + typeName(cur) + "'");
                break;
            }
            default: break;
        }
    }
    fail("TypeError", std::string("'") + (src.isNil() ? "NoneType" : typeName(src)) + "' object is not iterable");
}

bool VM::iterNext(ObjIter* it, Value& out) {
    Value s = it->src;
    switch (s.o()->type) {
        case OT::List: { const auto& v = ((ObjList*)s.o())->v; if (it->i >= (int64_t)v.size()) { it->i = INT64_MAX; return false; } out = v[it->i++]; return true; }
        case OT::Dict: {
            auto* d = (ObjDict*)s.o();
            if (it->i == INT64_MAX) return false;
            if (d->size() != it->n) fail("RuntimeError", d->isSet ? "Set changed size during iteration" : "dictionary changed size during iteration");
            const int64_t p = it->nextKey(d);
            if (p >= 0) out = d->rawKey((size_t)p);
            return p >= 0;
        }
        case OT::View: {
            auto* w = (ObjView*)s.o();
            auto* d = w->d;
            if (it->i == INT64_MAX) return false;
            if (d->size() != it->n) fail("RuntimeError", "dictionary changed size during iteration");
            const int64_t p = it->nextKey(d);
            if (p < 0) return false;
            const size_t i = (size_t)p;
            if (w->kind == ObjView::Items) { ObjList* t = list(); t->tuple = true; t->v = {d->rawKey(i), d->rawVal(i)}; out = Value::obj(t); }
            else out = w->kind == ObjView::Keys ? d->rawKey(i) : d->rawVal(i);
            return true;
        }
        case OT::Range: { auto* r = (ObjRange*)s.o(); if (it->i >= r->size()) return false; out = Value::num(r->start + (it->i++) * r->step); return true; }
        case OT::Gen: return resumeGen((ObjGen*)s.o(), out);
        case OT::Iter: return iterNext((ObjIter*)s.o(), out);
        case OT::Bytes: { auto& d = ((ObjBytes*)s.o())->data; if (it->i >= (int64_t)d.size()) { it->i = INT64_MAX; return false; } out = Value::num((unsigned char)d[it->i++]); return true; }
        case OT::Lazy: {
            auto* z = (ObjLazy*)s.o();
            if (z->done) return false;
            if (z->kind == ObjLazy::AGen) return agenStep(z, out, Value::nil(), nullptr);
            auto nextOf = [&](size_t i, Value& x) { return iterNext((ObjIter*)z->its[i].o(), x); };
            switch (z->kind) {
                case ObjLazy::Map: {
                    if (z->its.size() > 16) {
                        Rooted<ValVec> many(*this, ValVec(z->its.size()));
                        for (size_t i = 0; i < z->its.size(); i++) if (!nextOf(i, many[i])) { z->done = true; return false; }
                        out = callValue(z->fn, (int)many.size(), many.data());
                        return true;
                    }
                    Value args[16];
                    for (size_t i = 0; i < z->its.size(); i++) if (!nextOf(i, args[i])) { z->done = true; return false; }
                    out = callValue(z->fn, (int)z->its.size(), args);
                    return true;
                }
                case ObjLazy::Filter: {
                    Value x;
                    while (nextOf(0, x)) {
                        if (z->fn.isNil() ? truthy(x) : truthy(callValue(z->fn, 1, &x))) { out = x; return true; }
                        budget(1);
                    }
                    z->done = true;
                    return false;
                }
                case ObjLazy::Zip: {
                    ObjList* t = list(); t->tuple = true;
                    roots.push_back(Value::obj(t));
                    for (size_t i = 0; i < z->its.size(); i++) {
                        Value x;
                        if (!nextOf(i, x)) {
                            z->done = true;
                            if (z->strict) {
                                auto say = [&](size_t k, const char* how) { fail("ValueError", "zip() argument " + std::to_string(k + 1) + " is " + how + " than argument" + (k == 1 ? " 1" : "s 1-" + std::to_string(k))); };
                                if (i) say(i, "shorter");
                                for (size_t k = 1; k < z->its.size(); k++) if (nextOf(k, x)) say(k, "longer");
                            }
                            roots.pop_back();
                            return false;
                        }
                        t->v.push_back(x);
                    }
                    roots.pop_back();
                    if (z->its.empty()) { z->done = true; return false; }
                    out = Value::obj(t);
                    return true;
                }
                case ObjLazy::Enumerate: {
                    Value x;
                    if (!nextOf(0, x)) { z->done = true; return false; }
                    roots.push_back(x);
                    ObjList* t = list(); t->tuple = true;
                    t->v = {Value::num(z->counter++), x};
                    roots.pop_back();
                    out = Value::obj(t);
                    return true;
                }
                case ObjLazy::AGen: break;
            }
            return false;
        }
        case OT::Str: {
            auto& str_ = ((ObjStr*)s.o())->s;
            if (it->i >= (int64_t)str_.size()) return false;
            size_t st = it->i, e = st + 1;
            while (e < str_.size() && ((unsigned char)str_[e] & 0xC0) == 0x80) e++;
            it->i = (int64_t)e;
            out = e - st == 1 ? Value::obj(charStr[(unsigned char)str_[st] & 127]) : strv(str_.substr(st, e - st));
            return true;
        }
        case OT::Inst: {
            Value* m = ((ObjInst*)s.o())->cls->lookup(str("__next__"));
            if (!m) return false;
            // StopIteration ends the loop; the VM state (frames, stack, try-blocks) goes back to before the call
            size_t fr = frames.size(), st = sp, hd = handlers.size();
            try {
                out = callValue(*m, 1, &s);
                return true;
            } catch (VxError& e) {
                if (!isStopIteration(e)) throw;
                out = Value::nil();
                if (e.payload.isObj()) { auto& fl = ((ObjInst*)e.payload.o())->fields; auto v = fl.find(str("value")); if (v != fl.end()) out = v->second; }
                closeUpvals(st);
                frames.resize(fr); sp = st; handlers.resize(hd);
                return false;
            }
        }
        default: return false;
    }
}

bool VM::contains(Value c, Value item) {
    if (c.isObj() && c.o()->sub == 1) {
        bool done = false;
        Value r = instanceOp(c, "__contains__", item, done);
        if (done) return truthy(r);
    }
    item = c.isObj() && (c.o()->type == OT::Bytes || c.o()->type == OT::Range) ? unbox(item) : item;
    if (c.isObj()) switch (c.o()->type) {
        case OT::List: { auto& v = ((ObjList*)c.o())->v; for (size_t i = 0; i < v.size(); i++) if (equal(v[i], item)) return true; return false; }      // __eq__ may change the list
        case OT::Bytes: {
            auto& d = ((ObjBytes*)c.o())->data;
            if (item.isNum() || item.isBool()) { int64_t b = intArg(item, "in"); if (b < 0 || b > 255) fail("ValueError", "byte must be in range(0, 256)"); return d.find((char)b) != std::string::npos; }
            if (item.isObj() && item.o()->type == OT::Inst) item = asBytes(item);
            if (item.isObj() && item.o()->type == OT::Bytes) return findIn(d, ((ObjBytes*)item.o())->data) != std::string::npos;
            fail("TypeError", "a bytes-like object or int is required");
        }
        case OT::Dict: {
            auto* d = (ObjDict*)c.o();
            if (d->isSet && item.isObj() && item.o()->type == OT::Dict && ((ObjDict*)item.o())->isSet && !((ObjDict*)item.o())->frozen && !(item.o()->sub == 1 && subInfo(item.o())->cls->lookup(str("__hash__")))) {       // a set stands for the frozenset with the same items
                const RootScope scope(*this);
                ObjDict* f = dict();
                roots.push_back(Value::obj(f));
                f->copyFrom((ObjDict*)item.o());
                f->isSet = f->frozen = true;
                return d->find(Value::obj(f)) != nullptr;
            }
            return d->find(item) != nullptr;
        }
        case OT::View: {
            auto* w = (ObjView*)c.o();
            if (w->kind == ObjView::Keys) return w->d->find(item) != nullptr;
            if (w->kind == ObjView::Items) {
                if (!item.isObj() || item.o()->type != OT::List || !((ObjList*)item.o())->tuple || ((ObjList*)item.o())->v.size() != 2) return false;
                Value* x = w->d->find(((ObjList*)item.o())->v[0]);
                return x && equal(*x, ((ObjList*)item.o())->v[1]);
            }
            for (size_t i = 0; i < w->d->vals().size(); i++) if (equal(w->d->vals()[i], item)) return true;
            return false;
        }
        case OT::Str:
            if (!item.isObj() || item.o()->type != OT::Str) fail("TypeError", std::string("'in <string>' requires string as left operand, not ") + (item.isNil() ? "NoneType" : typeName(item)));
            return findIn(((ObjStr*)c.o())->s, ((ObjStr*)item.o())->s) != std::string::npos;
        case OT::Range: {
            if (!item.isNum()) return false;
            auto* r = (ObjRange*)c.o();
            double k = (item.n() - r->start) / r->step;
            return k >= 0 && k < r->size() && k == std::floor(k);
        }
        case OT::Class: case OT::Inst: {
            bool done = false;
            Value r = instanceOp(c, "__contains__", item, done);
            if (done) return truthy(r);
            if (!opClass(c)) break;
            Value it = iterate(c);
            roots.push_back(it);
            Value x;
            bool hit = false;
            while (!hit && iterNext((ObjIter*)it.o(), x)) hit = equal(x, item);
            roots.pop_back();
            return hit;
        }
        case OT::Gen: case OT::Lazy: case OT::Iter: {
            Value it = iterate(c);
            roots.push_back(it);
            Value x;
            bool hit = false;
            while (!hit && iterNext((ObjIter*)it.o(), x)) hit = equal(x, item);
            roots.pop_back();
            return hit;
        }
        default: break;
    }
    fail("TypeError", std::string("argument of type '") + (c.isNil() ? "NoneType" : typeName(c)) + "' is not iterable ('in' is not supported)");
}

std::string percentFormat(VM& vm, const std::string& fmt, Value args, bool raw = false);

Value VM::binary(int op, Value a, Value b) {
    static const char* names[] = {"__add__", "__sub__", "__mul__", "__truediv__", "__floordiv__", "__mod__", "__pow__", "__matmul__", "__and__", "__or__", "__xor__", "__lshift__", "__rshift__"};
    static const char* rnames[] = {"__radd__", "__rsub__", "__rmul__", "__rtruediv__", "__rfloordiv__", "__rmod__", "__rpow__", "__rmatmul__", "__rand__", "__ror__", "__rxor__", "__rlshift__", "__rrshift__"};
    static const char* syms[] = {"+", "-", "*", "/", "//", "%", "**", "@", "&", "|", "^", "<<", ">>"};
    bool tried = false;
    if (op == B_ADD && a.isObj() && b.isObj() && a.o()->type == OT::Str && b.o()->type == OT::Str && !(a.o()->sub | b.o()->sub)) return concat((ObjStr*)a.o(), (ObjStr*)b.o());
    const bool subA = a.isObj() && a.o()->sub == 1, subB = b.isObj() && b.o()->sub == 1;
    if (subA || subB) [[unlikely]] {
        // classes derived from built-in types: their own operators first, then the built-in behaviour on the value
        ObjClass *ca = opClass(a), *cb = opClass(b);
        bool done = false, declined = false;
        const bool bFirst = subB && cb != ca && (!ca || cb->isSubclassOf(ca));
        Value r;
        if (bFirst) { r = instanceOp(b, rnames[op], a, done); if (done && !isNotImpl(r)) return r; declined = done; }
        r = instanceOp(a, names[op], b, done);
        if (done && !isNotImpl(r)) return r;
        if (done && subA) declined = true;
        if (!bFirst && ca != cb) { r = instanceOp(b, rnames[op], a, done); if (done && !isNotImpl(r)) return r; declined = declined || done; }
        if (declined && subA) fail("TypeError", std::string("unsupported operand type(s) for ") + syms[op] + ": '" + typeName(a) + "' and '" + typeName(b) + "'");
        a = unbox(a); b = unbox(b);
        tried = true;
    }
    if ((isView(a) || isView(b)) && (op == B_AND || op == B_OR || op == B_SUB || op == B_XOR)) {
        NativeScope ns(*this);
        auto asSet = [&](Value v) {
            if (isView(v)) v = viewSet((ObjView*)v.o());
            return v.isObj() && v.o()->type == OT::Dict && ((ObjDict*)v.o())->isSet ? v : callValue(global("set"), 1, &v);
        };
        Value x = asSet(a), y = asSet(b);
        return binary(op, x, y);
    }
    if (op >= B_AND && op <= B_SHR && ((a.isObj() && a.o()->type == OT::BigInt) || (b.isObj() && b.o()->type == OT::BigInt)) && isIntLike(a) && isIntLike(b)) return bigBits(*this, op, a, b);
    if (op == B_MUL && b.isBool() && a.isObj()) b = Value::num(b.b());
    if (op == B_MUL && a.isBool() && b.isObj()) a = Value::num(a.b());
    // sequence * huge int: the result could never fit (Python: OverflowError)
    if (op == B_MUL && b.isObj() && b.o()->type == OT::BigInt && a.isObj() && (a.o()->type == OT::Str || a.o()->type == OT::List || a.o()->type == OT::Bytes))
        fail("OverflowError", std::string(typeName(a)) + " repetition count too large: result would be too long");
    if (op == B_MUL && a.isObj() && a.o()->type == OT::BigInt && b.isObj() && (b.o()->type == OT::Str || b.o()->type == OT::List || b.o()->type == OT::Bytes))
        fail("OverflowError", std::string(typeName(b)) + " repetition count too large: result would be too long");
    // exact integers outside ±2^53
    if ((a.isObj() && a.o()->type == OT::BigInt) || (b.isObj() && b.o()->type == OT::BigInt)) {
        Value r;
        if (bigArith(*this, op, a, b, r)) return r;
        bool aNum = a.isNum() || a.isBool() || (a.isObj() && a.o()->type == OT::BigInt), bNum = b.isNum() || b.isBool() || (b.isObj() && b.o()->type == OT::BigInt);
        if (aNum && bNum) {          // mixed with a float, true division, negative power → float result
            if (op >= B_AND && op <= B_SHR) fail("OverflowError", "bit operations on integers beyond 2^53 are not supported yet");
            const double x = numArg(a, ""), y = numArg(b, "");
            if (!std::isfinite(x) || !std::isfinite(y)) for (Value v : {a, b}) if (v.isObj() && !std::isfinite(bigToDouble(v))) fail("OverflowError", "int too large to convert to float");
            return binary(op, Value::fnum(x), Value::fnum(y));
        }
    }
    if (a.isNum() && b.isNum()) {
        double x = a.n(), y = b.n();
        const bool fl = a.fl() || b.fl();     // int op int → int; anything with a float → float (like Python)
        if (!fl && (op == B_ADD || op == B_SUB || op == B_MUL || op == B_POW)) {
            double r = op == B_ADD ? x + y : op == B_SUB ? x - y : op == B_MUL ? mulNum(x, y, fl) : std::pow(x, y);
            if (std::fabs(r) >= INT_LIMIT && x == std::floor(x) && y == std::floor(y) && (op != B_POW || y >= 0)) {
                Value out;
                if (bigArith(*this, op, a, b, out)) return out;     // exact result
            }
        }
        switch (op) {
            case B_ADD: return Value::numf(x + y, fl);
            case B_SUB: return Value::numf(x - y, fl);
            case B_MUL: return Value::numf(mulNum(x, y, fl), fl);
            case B_DIV: if (y == 0) fail("ZeroDivisionError", "division by zero"); return Value::fnum(x / y);
            case B_IDIV: if (y == 0) fail("ZeroDivisionError", "integer division or modulo by zero"); return Value::numf(fl ? floorDiv(x, y) : std::floor(x / y) + 0.0, fl);
            case B_MOD: { if (y == 0) fail("ZeroDivisionError", "integer division or modulo by zero"); return Value::numf(modNum(x, y, fl), fl); }
            case B_POW:
                if (!fl && y >= 0) return Value::num(std::nearbyint(std::pow(x, y)));           // an exact integer below 2^53
                if (x == 0 && y < 0) fail("ZeroDivisionError", "zero to a negative power");
                { const double r = std::pow(x, y); if (std::isinf(r) && std::isfinite(x) && std::isfinite(y)) fail("OverflowError", "(34, 'Numerical result out of range')"); return Value::fnum(r); }
            case B_AND: case B_OR: case B_XOR: case B_SHL: case B_SHR: {
                if (fl) fail("TypeError", std::string("unsupported operand type(s) for ") + (op == B_AND ? "&" : op == B_OR ? "|" : op == B_XOR ? "^" : op == B_SHL ? "<<" : ">>") + ": '" + typeName(a) + "' and '" + typeName(b) + "'");
                int64_t p = intArg(a, "bit operator"), q = intArg(b, "bit operator");
                if ((op == B_SHL || op == B_SHR) && q < 0) fail("ValueError", "negative shift count");
                if (op == B_SHL && (q > 52 || std::fabs((double)p * (double)(1LL << q)) >= INT_LIMIT)) return bigBits(*this, op, a, b);
                if (op == B_SHR && q > 62) return Value::num(p < 0 ? -1 : 0);
                int64_t r = op == B_AND ? (p & q) : op == B_OR ? (p | q) : op == B_XOR ? (p ^ q)
                          : op == B_SHL ? (int64_t)((uint64_t)p << q) : (p >> q);
                return Value::num((double)r);
            }
            case B_MATMUL: break;
        }
    }
    // Vec3: + - with a vector, * / with a number, * with a vector (per component)
    if ((a.isObj() && a.o()->type == OT::Vec) || (b.isObj() && b.o()->type == OT::Vec)) {
        auto V = [](Value v) { return (ObjVec*)v.o(); };
        bool av = a.isObj() && a.o()->type == OT::Vec, bv = b.isObj() && b.o()->type == OT::Vec;
        if (av && bv) {
            auto *p = V(a), *q = V(b);
            if (op == B_ADD) return vec(p->x + q->x, p->y + q->y, p->z + q->z);
            if (op == B_SUB) return vec(p->x - q->x, p->y - q->y, p->z - q->z);
            if (op == B_MUL) return vec(p->x * q->x, p->y * q->y, p->z * q->z);
        } else if (av && b.isNum()) {
            auto* p = V(a); double k = b.n();
            if (op == B_MUL) return vec(p->x * k, p->y * k, p->z * k);
            if (op == B_DIV) { if (k == 0) fail("ZeroDivisionError", "Vec3 division by zero"); return vec(p->x / k, p->y / k, p->z / k); }
        } else if (bv && a.isNum() && op == B_MUL) {
            auto* q = V(b); double k = a.n();
            return vec(q->x * k, q->y * k, q->z * k);
        }
    }
    // sets: | & - ^
    if (a.isObj() && b.isObj() && a.o()->type == OT::Dict && b.o()->type == OT::Dict && ((ObjDict*)a.o())->isSet && ((ObjDict*)b.o())->isSet
        && (op == B_OR || op == B_AND || op == B_SUB || op == B_XOR)) {
        auto* x = (ObjDict*)a.o(); auto* y = (ObjDict*)b.o();
        NativeScope ns(*this);
        ObjDict* r = dict(); r->isSet = true;
        const Rooted<ValVec> xk(*this, x->keys()), yk(*this, y->keys());        // copies: __hash__/__eq__ of the items may change the sets
        if (op == B_OR) { for (auto& k : xk) r->set(k, Value::nil()); for (auto& k : yk) r->set(k, Value::nil()); }
        else if (op == B_AND) { for (auto& k : xk) if (y->find(k)) r->set(k, Value::nil()); }
        else if (op == B_SUB) { for (auto& k : xk) if (!y->find(k)) r->set(k, Value::nil()); }
        else { for (auto& k : xk) if (!y->find(k)) r->set(k, Value::nil()); for (auto& k : yk) if (!x->find(k)) r->set(k, Value::nil()); }
        r->frozen = x->frozen;
        return Value::obj(r);
    }
    if (op == B_OR && a.isObj() && b.isObj() && a.o()->type == OT::Dict && b.o()->type == OT::Dict && !((ObjDict*)a.o())->isSet && !((ObjDict*)b.o())->isSet) {
        NativeScope ns(*this);
        ObjDict* r = dict();                        // dict | dict: merged copy, the right side wins
        for (ObjDict* s : {(ObjDict*)a.o(), (ObjDict*)b.o()}) { const ValVec k = s->keys(), v = s->vals(); for (size_t i = 0; i < k.size(); i++) r->set(k[i], v[i]); }
        return Value::obj(r);
    }
    if (a.isBool() && b.isBool() && (op == B_AND || op == B_OR || op == B_XOR)) return Value::boolean(op == B_AND ? a.b() && b.b() : op == B_OR ? a.b() || b.b() : a.b() != b.b());
    if (op != B_MATMUL && (a.isBool() || b.isBool()) && (a.isNum() || a.isBool()) && (b.isNum() || b.isBool())) return binary(op, a.isNum() ? a : Value::num(numArg(a, "")), b.isNum() ? b : Value::num(numArg(b, "")));
    if (!tried) {
    bool done = false;
    Value r = instanceOp(a, names[op], b, done);
    if (done && !isNotImpl(r)) return r;
    bool declined = done;
    if (!(a.isObj() && b.isObj() && a.o()->type == OT::Inst && b.o()->type == OT::Inst && ((ObjInst*)a.o())->cls == ((ObjInst*)b.o())->cls)) {
        r = instanceOp(b, rnames[op], a, done);      // reflected operand (not for two instances of the same class, like Python)
        if (done && !isNotImpl(r)) return r;
        declined = declined || done;
    }
    if (declined) {                                  // a dunder returned NotImplemented
        fail("TypeError", std::string("unsupported operand type(s) for ") + syms[op] + ": '" + typeName(a) + "' and '" + typeName(b) + "'");
    }
    }
    if (a.isObj() && a.o()->type == OT::Bytes) {
        if (op == B_ADD && b.isObj() && b.o()->type == OT::Inst) b = asBytes(b);
        auto& d = ((ObjBytes*)a.o())->data;
        const bool mut = ((ObjBytes*)a.o())->mut;
        auto bytes = [&](std::string t) { Value r = this->bytes(std::move(t)); ((ObjBytes*)r.o())->mut = mut; return r; };
        if (op == B_MOD) return bytes(percentFormat(*this, d, b, true));
        if (op == B_ADD && b.isObj() && b.o()->type == OT::Bytes) {
            auto& e = ((ObjBytes*)b.o())->data;
            if (d.size() + e.size() > limits.maxString) error("bytes object too large");
            return bytes(d + e);
        }
        if (op == B_MUL && b.isNum()) {
            int64_t n = intArg(b, "*");
            if (n <= 0 || d.empty()) return bytes("");
            if (!d.empty() && (uint64_t)n > limits.maxString / d.size()) error("bytes object too large");
            budget((int64_t)(n * d.size() / 256) + 1);
            std::string t; t.reserve(d.size() * n); for (int64_t i = 0; i < n; i++) t += d;
            return bytes(t);
        }
    }
    if (a.isObj() && a.o()->type == OT::Str) {
        auto& s = ((ObjStr*)a.o())->s;
        if (op == B_ADD) {
            std::string t;
            if (b.isObj() && b.o()->type == OT::Str) {
                auto& u = ((ObjStr*)b.o())->s;
                t.reserve(s.size() + u.size());
                t.append(s).append(u);
            } else t = s + toStr(b);
            return text(std::move(t));
        }
        if (op == B_MUL && b.isNum()) {
            int64_t n = intArg(b, "*");
            if (n <= 0 || s.empty()) return strv("");
            if (!s.empty() && (uint64_t)n > limits.maxString / s.size()) error("String would be too long");     // no overflow in the multiplication
            budget((int64_t)(n * s.size() / 256) + 1);
            std::string t; t.reserve(s.size() * n); for (int64_t i = 0; i < n; i++) t += s;
            return text(std::move(t));
        }
        if (op == B_MOD) return text(percentFormat(*this, s, b));
    }
    if (op == B_ADD && b.isObj() && b.o()->type == OT::Str && (a.isNum() || a.isBool() || a.isNil())) return text(toStr(a) + ((ObjStr*)b.o())->s);
    if (a.isObj() && a.o()->type == OT::List) {
        auto* l = (ObjList*)a.o();
        if (op == B_ADD && b.isObj() && b.o()->type == OT::List) {
            ObjList* r2 = list(); r2->tuple = l->tuple;
            if (l->v.size() + ((ObjList*)b.o())->v.size() > limits.maxCollection) error("List would be too long");
            budget((int64_t)(l->v.size() + ((ObjList*)b.o())->v.size()) / 32 + 1);
            r2->v = l->v; r2->v.insert(r2->v.end(), ((ObjList*)b.o())->v.begin(), ((ObjList*)b.o())->v.end());
            return Value::obj(r2);
        }
        if (op == B_MUL && b.isNum()) {
            int64_t n = intArg(b, "*");
            ObjList* r2 = list(); r2->tuple = l->tuple;
            if (n > 0 && !l->v.empty()) {
                if ((uint64_t)n > limits.maxCollection / l->v.size()) error("List would be too long");
                budget((int64_t)(n * l->v.size()) / 32 + 1);
                for (int64_t i = 0; i < n; i++) r2->v.insert(r2->v.end(), l->v.begin(), l->v.end());
            }
            return Value::obj(r2);
        }
    }
    if (op == B_MUL && a.isNum() && b.isObj() && (b.o()->type == OT::List || b.o()->type == OT::Str || b.o()->type == OT::Bytes)) return binary(op, b, a);
    // int | None, list | dict in annotations
    if (op == B_OR) {
        auto isT = [](Value v) { return v.isNil() || (v.isObj() && (v.o()->type == OT::Class || (v.o()->type == OT::Native && ((ObjNative*)v.o())->isType))); };
        if (isT(a) && isT(b) && (a.isObj() || b.isObj())) if (Value* mk = lazyGlobal(str("_union_type"))) { Value args[2] = {a, b}; return callValue(*mk, 2, args); }
    }
    if (op == B_MUL) for (const auto& [s, x] : {std::pair{a, b}, std::pair{b, a}}) if (s.isObj() && (s.o()->type == OT::Str || s.o()->type == OT::List || s.o()->type == OT::Bytes)) fail("TypeError", std::string("can't multiply sequence by non-int of type '") + (x.isNil() ? "NoneType" : typeName(x)) + "'");
    fail("TypeError", std::string("unsupported operand type(s) for ") + syms[op] + ": '" + (a.isNil() ? "NoneType" : typeName(a)) + "' and '" + (b.isNil() ? "NoneType" : typeName(b)) + "'");
}

// ---------------------------------------------------------------------- formatting

std::string formatSpec(VM& vm, Value v, const std::string& spec);

// ---------------------------------------------------------------------- calls

ObjUpval* VM::capture(size_t slot) {
    Value* loc = &stack[slot];
    ObjUpval* prev = nullptr;
    ObjUpval* u = openUpvals;
    while (u && u->loc > loc) { prev = u; u = u->nextOpen; }
    if (u && u->loc == loc) return u;
    ObjUpval* n = alloc<ObjUpval>(loc);
    n->nextOpen = u;
    if (prev) prev->nextOpen = n; else openUpvals = n;
    return n;
}

void VM::closeUpvals(size_t from) {
    Value* lim = &stack[from];
    while (openUpvals && openUpvals->loc >= lim) {
        ObjUpval* u = openUpvals;
        u->closed = *u->loc;
        u->loc = &u->closed;
        openUpvals = u->nextOpen;
    }
}

/** The error for arguments that do not fit, in the words of Python. */
void VM::badCall(ObjClosure* cl, int argc, const KwArgs* kw) {
    const ObjFunc* f = cl->fn;
    const std::string name = toStr(getAttr(Value::obj(cl), str("__qualname__"))) + "()";
    const size_t n = (size_t)f->nparams, npos = (size_t)f->npos;
    std::vector<bool> set(n, false);
    for (size_t i = 0; i < std::min<size_t>((size_t)argc, npos); i++) set[i] = true;
    size_t kwOnly = 0;
    std::string posOnly;
    if (kw) for (auto& [k, v] : *kw) {
        size_t i = 0;
        while (i < n && f->paramNames[i] != k) i++;
        if (i < (size_t)f->posOnly && f->varkw < 0) { posOnly += (posOnly.empty() ? "" : ", ") + k->s; continue; }
        if (i < (size_t)f->posOnly || i == n) { if (f->varkw < 0) fail("TypeError", name + " got an unexpected keyword argument '" + k->s + "'"); continue; }
        if (set[i]) fail("TypeError", name + " got multiple values for argument '" + k->s + "'");
        set[i] = true;
        if (i >= npos) kwOnly++;
    }
    if (!posOnly.empty()) fail("TypeError", name + " got some positional-only arguments passed as keyword arguments: '" + posOnly + "'");
    if ((size_t)argc > npos && f->varargs < 0) {
        size_t least = npos;
        while (least > 0 && f->defIdx[least - 1] >= 0) least--;
        const bool one = least == npos && npos == 1;
        std::string given = std::to_string(argc);
        if (kwOnly) given += std::string(" positional argument") + (argc == 1 ? "" : "s") + " (and " + std::to_string(kwOnly) + " keyword-only argument" + (kwOnly == 1 ? "" : "s") + ")";
        fail("TypeError", name + " takes " + (least == npos ? std::to_string(npos) : "from " + std::to_string(least) + " to " + std::to_string(npos)) + " positional argument" + (one ? "" : "s") + " but " + given + (argc == 1 && !kwOnly ? " was given" : " were given"));
    }
    for (const bool keyword : {false, true}) {
        std::vector<std::string> missing;
        for (size_t i = keyword ? npos : 0; i < (keyword ? n : npos); i++) if (!set[i] && f->defIdx[i] < 0) missing.push_back("'" + f->paramNames[i]->s + "'");
        if (missing.empty()) continue;
        std::string l;
        for (size_t i = 0; i < missing.size(); i++) l += (i == 0 ? "" : missing.size() == 2 ? " and " : i + 1 == missing.size() ? ", and " : ", ") + missing[i];
        fail("TypeError", name + " missing " + std::to_string(missing.size()) + " required " + (keyword ? "keyword-only" : "positional") + " argument" + (missing.size() == 1 ? "" : "s") + ": " + l);
    }
    fail("TypeError", name + " got wrong arguments");
}

void VM::enterClosure(ObjClosure* cl, size_t base, size_t ret, int argc, const KwArgs* kw, bool init) {
    budget(8);
    if ((int)frames.size() >= std::min(limits.maxDepth, 1000)) fail("RecursionError", "Maximum recursion depth exceeded (limit " + std::to_string(limits.maxDepth) + ")");
    ObjFunc* f = cl->fn;
    if (base + f->nlocals + 64 >= STACK_MAX) fail("RecursionError", "Stack overflow");
    if (argc == f->fastArgc && !kw) [[likely]] {
        // common case: exact positional arguments – only clear the other locals and push the frame
        for (size_t i = (size_t)argc; i < (size_t)f->nlocals; i++) stack[base + i] = Value::unset();
        sp = base + f->nlocals;
        frames.push_back({cl, f->code.data(), (uint32_t)base, (uint32_t)ret, init});
        if (prof) [[unlikely]] profEnter();
        return;
    }
    if (cl->kwDict) [[unlikely]] {          // f.__kwdefaults__["x"] = 1
        for (int i = f->npos; i < f->nparams; i++) {
            Value* v = cl->kwDict->find(Value::obj(f->paramNames[(size_t)i]));
            const int at = f->defIdx[(size_t)i];
            if (!v != (at < 0) || (v && (v->t() != cl->defaults[(size_t)at].t() || (v->isObj() ? v->o() != cl->defaults[(size_t)at].o() : !equal(*v, cl->defaults[(size_t)at]))))) { setAttr(Value::obj(cl), str("__kwdefaults__"), Value::obj(cl->kwDict)); f = cl->fn; break; }
        }
    }
    size_t n = (size_t)f->nparams;
    size_t npos = (size_t)f->npos;          // positional parameters (the ones after * are keyword-only)
    Value extra = Value::nil(), extraKw = Value::nil();
    if ((size_t)argc > npos) {
        if (f->varargs < 0) badCall(cl, argc, kw);
        ObjList* t = list(); t->tuple = true;
        t->v.assign(stack.begin() + base + npos, stack.begin() + base + argc);
        extra = Value::obj(t);
        argc = (int)npos;
    }
    std::vector<bool> set;
    if (kw && !kw->empty()) {
        set.assign(n, false);
        for (int i = 0; i < argc; i++) set[i] = true;
        for (size_t i = argc; i < n; i++) stack[base + i] = Value::nil();
        for (auto& [name, v] : *kw) {
            size_t k = 0;
            while (k < n && (f->paramNames[k] != name || k < (size_t)f->posOnly)) k++;
            if (k == n) {
                if (f->varkw < 0) badCall(cl, argc, kw);
                if (extraKw.isNil()) { ObjDict* d = dict(); extraKw = Value::obj(d); if (!extra.isNil()) roots.push_back(extra); roots.push_back(extraKw); }
                ((ObjDict*)extraKw.o())->set(Value::obj(name), v);
                continue;
            }
            if (set[k]) badCall(cl, argc, kw);
            stack[base + k] = v; set[k] = true;
        }
        if (!extraKw.isNil()) { roots.pop_back(); if (!extra.isNil()) roots.pop_back(); }
    }
    for (size_t i = argc; i < n; i++) {
        if (!set.empty() && set[i]) continue;
        if (f->defIdx[i] >= 0) stack[base + i] = cl->defaults[f->defIdx[i]];
        else badCall(cl, argc, kw);
    }
    for (size_t i = n; i < (size_t)f->nlocals; i++) stack[base + i] = Value::unset();
    if (f->varargs >= 0) {
        if (extra.isNil()) { ObjList* t = list(); t->tuple = true; extra = Value::obj(t); }
        stack[base + f->varargs] = extra;
    }
    if (f->varkw >= 0) stack[base + f->varkw] = extraKw.isNil() ? Value::obj(dict()) : extraKw;
    sp = base + f->nlocals;
    frames.push_back({cl, f->code.data(), (uint32_t)base, (uint32_t)ret, init});
    if (f->isGenerator) {
        // calling a generator function does not run it: the prepared frame is saved in a generator object
        ObjGen* g = alloc<ObjGen>(cl);
        g->saved.assign(stack.begin() + base, stack.begin() + sp);
        frames.pop_back();
        sp = ret;
        push(Value::obj(g));
        return;
    }
    if (prof) [[unlikely]] profEnter();
}

bool VM::isDictMethod(ObjStr* name) {
    if (name->ofDict < 0) name->ofDict = builtinHas("dict", name->s);
    return name->ofDict;
}
bool VM::callBuiltin(size_t callee, int argc) {
    const Value fn = stack[callee];
    if (!fn.isObj() || fn.o()->type != OT::Native || fn.o()->sub == 1) return false;
    auto* nf = (ObjNative*)fn.o();
    if (gcPending) safePoint();
    Value r;
    { NativeScope ns(*this); ArgScope as(*this); noMore(nf, &stack[callee + 1], argc); r = nf->fn(*this, argc, &stack[callee + 1], nullptr); }
    sp = callee;
    push(r);
    return true;
}
bool VM::invokeBuiltin(size_t recvIdx, ObjStr* name, int argc) {
    const Value recv = stack[recvIdx];
    if (!recv.isObj() || recv.o()->sub) return false;
    switch (recv.o()->type) {
        case OT::Str: case OT::List: case OT::Bytes: break;
        case OT::Dict: if (!((ObjDict*)recv.o())->isSet && !isDictMethod(name)) return false; break;
        case OT::Module: {
            Value* v = ((ObjModule*)recv.o())->d->find(Value::obj(name));
            if (!v || !v->isObj() || v->o()->type != OT::Native) return false;
            stack[recvIdx] = *v;
            return callBuiltin(recvIdx, argc);
        }
        default: return false;
    }
    bool found = false;
    Value r;
    { NativeScope ns(*this); ArgScope as(*this); r = invokeBuiltinMethod(recv, name, argc, &stack[recvIdx + 1], nullptr, found); }
    if (!found) return false;
    sp = recvIdx;
    push(r);
    return true;
}
void VM::callAt(size_t callee, int argc, const KwArgs* kw, bool) {
    Value fn = stack[callee];
    if (!fn.isObj()) fail("TypeError", std::string("'") + (fn.isNil() ? "NoneType" : typeName(fn)) + "' object is not callable");
    // an object whose __call__ is an object with __call__ …
    auto next = [&] {
        DepthGuard g(dataDepth);
        if (dataDepth > limits.maxDepth) fail("RecursionError", "maximum recursion depth exceeded in __call__");
        checkStack();
        callAt(callee, argc, kw, false);
    };
    if (fn.o()->sub == 1) {
        Value* m = subInfo(fn.o())->cls->lookup(str("__call__"));
        if (!m) fail("TypeError", std::string("'") + typeName(fn) + "' object is not callable");
        stack[callee] = bindMember(fn, *m, subInfo(fn.o())->cls);
        next();
        return;
    }
    switch (fn.o()->type) {
        case OT::Closure: enterClosure((ObjClosure*)fn.o(), callee + 1, callee, argc, kw, false); return;
        case OT::Inst: {        // callable object: obj(...) → obj.__call__(...)
            static const char* CALL = "__call__";
            ObjStr*& key = nameCache[CALL];
            if (!key) key = str(CALL);
            Value* m = ((ObjInst*)fn.o())->cls->lookup(key);
            if (!m && ((ObjInst*)fn.o())->cls->slotAllowed(key)) {        // __slots__ = ("__call__", …): the value in the slot
                auto it = ((ObjInst*)fn.o())->fields.find(key);
                if (it != ((ObjInst*)fn.o())->fields.end()) { stack[callee] = it->second; next(); return; }
            }
            if (!m) fail("TypeError", "'" + ((ObjInst*)fn.o())->cls->name->s + "' object is not callable");
            if (m->isObj() && m->o()->type == OT::Closure) { enterClosure((ObjClosure*)m->o(), callee, callee, argc + 1, kw, false); return; }
            stack[callee] = bindMember(fn, *m, ((ObjInst*)fn.o())->cls);
            next();
            return;
        }
        case OT::Native: {
            auto* nf = (ObjNative*)fn.o();
            Value r;
            { if (kw && nf->noKeywords && !kw->empty()) fail("TypeError", nf->name + "() takes no keyword arguments"); NativeScope ns(*this); ArgScope as(*this); noMore(nf, &stack[callee + 1], argc); r = nf->fn(*this, argc, &stack[callee + 1], kw); }
            sp = callee;
            push(r);
            return;
        }
        case OT::Bound: {
            auto* b = (ObjBound*)fn.o();
            Value m = b->method;
            stack[callee] = b->self;
            if (m.isObj() && m.o()->type == OT::Closure) { enterClosure((ObjClosure*)m.o(), callee, callee, argc + 1, kw, false); return; }
            if (m.isObj() && m.o()->type == OT::Native) {
                Value r;
                { NativeScope ns(*this); ArgScope as(*this); noMore((ObjNative*)m.o(), &stack[callee], argc + 1); r = ((ObjNative*)m.o())->fn(*this, argc + 1, &stack[callee], kw); }
                sp = callee; push(r); return;
            }
            // staticmethod(classmethod), partial … as a method: call it with self in front
            if (callee + argc + 66 >= STACK_MAX) stackOverflow();
            for (size_t i = sp; i > callee; i--) stack[i] = stack[i - 1];
            sp++;
            stack[callee] = m;
            callAt(callee, argc + 1, kw, false);
            return;
        }
        case OT::Class: {
            auto* c = (ObjClass*)fn.o();
            if (c->flags) [[unlikely]] {            // __new__, an exception, a metaclass
                Value r = Value::nil();
                bool done = false;
                if (c->meta) {
                    if (Value* m = c->meta->lookup(str("__call__"))) {
                        Rooted<std::vector<Value>> a(*this, std::vector<Value>{fn});
                        a.insert(a.end(), stack.begin() + callee + 1, stack.begin() + callee + 1 + argc);
                        r = callValue(*m, argc + 1, a.data(), kw);
                        done = true;
                    }
                }
                if (!done) r = instantiate(c, argc, &stack[callee + 1], kw);
                sp = callee; push(r);
                return;
            }
            ObjInst* in = newInst(c);
            stack[callee] = Value::obj(in);
            if (c->initVer != classVer) { c->initM = c->lookup(s_init); c->initVer = classVer; }
            Value* init = c->initM;
            if (init && init->isObj() && init->o()->type == OT::Closure) { enterClosure((ObjClosure*)init->o(), callee, callee, argc + 1, kw, true); return; }
            if (init && init->isObj() && init->o()->type == OT::Native) {
                { NativeScope ns(*this); ArgScope as(*this); noMore((ObjNative*)init->o(), &stack[callee], argc + 1); ((ObjNative*)init->o())->fn(*this, argc + 1, &stack[callee], kw); }
                sp = callee; push(Value::obj(in)); return;
            }
            if (init && init->isObj() && (init->o()->type == OT::Inst || init->o()->type == OT::Desc || init->o()->type == OT::Bound)) {      // __init__ = partialmethod(…)
                NativeScope ns(*this);
                Rooted<std::vector<Value>> args(*this, stack.begin() + (ptrdiff_t)callee + 1, stack.begin() + (ptrdiff_t)callee + 1 + argc);
                callValue(bindMember(Value::obj(in), *init, c), argc, args.data(), kw);
                sp = callee; push(Value::obj(in));
                return;
            }
            if (argc > 0 || (kw && !kw->empty())) fail("TypeError", c->name->s + "() takes no arguments (no __init__)");
            sp = callee; push(Value::obj(in));
            return;
        }
        case OT::Desc:
            if (((ObjDesc*)fn.o())->kind == ObjDesc::Static) { stack[callee] = ((ObjDesc*)fn.o())->fn; return callAt(callee, argc, kw, false); }         // a staticmethod object is callable
            [[fallthrough]];
        default: fail("TypeError", std::string("'") + typeName(fn) + "' object is not callable");
    }
}

/** cls(...) the general way: __new__, then __init__ when the result is an instance of the class. */
Value VM::instantiate(ObjClass* c, int argc, Value* args, const KwArgs* kw) {
    Rooted<std::vector<Value>> a(*this, std::vector<Value>{Value::obj(c)});
    a.insert(a.end(), args, args + argc);
    Value* nw = c->flags & ObjClass::F_NEW ? c->lookup(str("__new__")) : nullptr;
    Value o;
    if (c->flags & ObjClass::F_ISMETA) {            // Meta(name, bases, namespace)
        Value r = nw ? callValue(nw->isObj() && nw->o()->type == OT::Desc ? ((ObjDesc*)nw->o())->fn : *nw, (int)a.size(), a.data(), kw) : makeClass(c, argc, args, kw);
        if (r.isObj() && r.o()->type == OT::Class && ((ObjClass*)r.o())->meta && ((ObjClass*)r.o())->meta->isSubclassOf(c)) if (Value* init = c->lookup(s_init)) { a[0] = r; callValue(*init, (int)a.size(), a.data(), kw); }
        return r;
    }
    if (nw) {
        Value fn = nw->isObj() && nw->o()->type == OT::Desc ? ((ObjDesc*)nw->o())->fn : *nw;
        o = callValue(fn, (int)a.size(), a.data(), kw);
        ObjClass* oc = o.isObj() && o.o()->type != OT::Class ? opClass(o) : nullptr;
        if (!oc || !oc->isSubclassOf(c)) return o;
        c = oc;
    } else if (c->nat) o = newNative(c, argc, args, kw);
    else o = Value::obj(newInst(c));
    struct Root { VM& vm; Root(VM& v, Value x) : vm(v) { vm.roots.push_back(x); } ~Root() { vm.roots.pop_back(); } } root(*this, o);
    if (c->flags & ObjClass::F_EXC && o.o()->type == OT::Inst) {            // args are there even when a subclass does not call super().__init__()
        ObjList* t = list(); t->tuple = true;
        t->v.assign(args, args + argc);
        ((ObjInst*)o.o())->fields[str("args")] = Value::obj(t);
    }
    Value* init = c->lookup(s_init);
    if (init && init->isObj() && (init->o()->type == OT::Inst || init->o()->type == OT::Desc || init->o()->type == OT::Bound)) callValue(bindMember(o, *init, c), argc, args, kw);
    else if (init) { a[0] = o; callValue(*init, (int)a.size(), a.data(), kw); }
    else if (c->nat) { a[0] = o; if (c->nat->name == "dict" || c->nat->name == "list" || c->nat->name == "set") rawOp("__init__", (int)a.size(), a.data(), kw); }
    else if ((argc > 0 || (kw && !kw->empty())) && !nw) fail("TypeError", c->name->s + "() takes no arguments");
    return o;
}

Value VM::callValue(Value fn, int argc, Value* args, const KwArgs* kw) {
    checkStack();
    // args may point into the stack: copy them before writing
    Value few[8];
    Rooted<std::vector<Value>> many(*this);
    const Value* src = few;
    if (argc <= 8) for (int i = 0; i < argc; i++) few[i] = args[i];
    else { many.assign(args, args + argc); src = many.data(); }
    size_t base = sp;
    push(fn);
    for (int i = 0; i < argc; i++) push(src[i]);
    size_t depth = frames.size();
    callAt(base, argc, kw, false);
    if (frames.size() > depth) execute(depth);
    Value r = stack[base];
    sp = base;
    return r;
}

Value VM::call(Value fn, const std::vector<Value>& args) {
    bool top = frames.empty();
    if (top) stackBase = stackNow();
    const size_t nroots = roots.size();
    if (top) { instructionsLeft = limits.instructionsPerRun; handlers.clear(); }
    try {
        return callValue(fn, (int)args.size(), const_cast<Value*>(args.data()));
    } catch (VxError& e) {
        if (top) { finishText(e); lastTrace = traceText(e); e.trace.clear(); closeUpvals(0); frames.clear(); handlers.clear(); sp = 0; curExc = Value::nil(); roots.resize(nroots); }
        throw;
    } catch (...) {
        if (top) { closeUpvals(0); frames.clear(); handlers.clear(); sp = 0; }
        throw;
    }
}

/** Runs a program in a module of its own, `__main__`: its names do not show up in the modules it imports (the CLI; engine scripts share the root globals). */
void VM::runMain(const std::string& source, const std::string& name) {
    ObjDict* mod = module("__main__");
    if (!mod->find(strv("__name__"))) {
        mod->set(strv("__name__"), strv("__main__"));
        for (const char* n : {"__doc__", "__package__", "__spec__"}) mod->set(strv(n), Value::nil());
        globals->set(strv("__name__"), strv("builtins"));
    }
    if (!mod->find(strv("__file__"))) if (Value* f = globals->find(strv("__file__"))) mod->set(strv("__file__"), *f);
    ObjDict* saved = compilingGlobals;
    compilingGlobals = mod;
    try { run(source, name); } catch (...) { compilingGlobals = saved; throw; }
    compilingGlobals = saved;
}

/** `mod` got a name that the root globals have too: cached lookups that found the old one are forgotten. */
void VM::shadowed(ObjDict* mod) {
    mod->shadows++;
}

void VM::run(const std::string& source, const std::string& name) {
    ObjFunc* fn = compile(*this, source, name);
    roots.push_back(Value::obj(fn));
    ObjClosure* cl = alloc<ObjClosure>(fn);
    roots.back() = Value::obj(cl);
    try { call(Value::obj(cl), {}); } catch (...) { roots.pop_back(); throw; }
    roots.pop_back();
}

bool VM::resumeGen(ObjGen* g, Value& out, Value send, const Value* thr) {
    if (g->running) fail("ValueError", g->cl->fn->async ? "coroutine already executing" : "generator already executing");
    if (g->done && g->cl->fn->async == ObjFunc::Coroutine) fail("RuntimeError", "cannot reuse already awaited coroutine");
    if (g->done) {
        if (thr) throwValue(*thr);
        out = g->retval;
        g->retval = Value::nil();
        return false;
    }
    if (g->ip == 0 && !send.isNil() && !thr) fail("TypeError", "can't send non-None value to a just-started generator");
    Value thrown = thr ? *thr : Value::nil();
    bool resumed = false;                       // the value of `yield from` is already on the saved stack
    if (g->inYieldFrom && (thr || !send.isNil()) && !g->saved.empty()) {
        // suspended in `yield from`: send()/throw() go to the inner generator first (PEP 380)
        Value itv = g->saved.back();
        Value inner = itv.isObj() && itv.o()->type == OT::Iter ? ((ObjIter*)itv.o())->src : Value::nil();
        if (inner.isObj() && (inner.o()->type == OT::Gen || (inner.o()->type == OT::Lazy && ((ObjLazy*)inner.o())->kind == ObjLazy::AGen))) {
            Value x;
            bool has;
            roots.push_back(Value::obj(g));
            size_t fr = frames.size(), st = sp, hd = handlers.size();
            try {
                has = resumeIter((ObjIter*)itv.o(), x, send, thr);
                roots.pop_back();
            } catch (VxError& e) {
                roots.pop_back();
                if (e.fatal) throw;
                closeUpvals(st);
                frames.resize(fr); sp = st; handlers.resize(hd);
                thrown = e.payload.isNil() ? makeError(e.kind, e.what()) : e.payload;   // inner raised: re-raise inside the outer generator
                thr = &thrown;
                has = false;
            }
            if (has) { out = x; return true; }
            if (!thr || thr != &thrown) {      // the inner one returned: its value becomes the value of `yield from`
                g->saved.back() = x;
                g->ip++;
                g->inYieldFrom = false;
                g->ups.erase(std::remove_if(g->ups.begin(), g->ups.end(), [&](auto& u) { return u.first >= g->saved.size(); }), g->ups.end());
                thr = nullptr;
                resumed = true;
            }
            if (!thr) send = Value::nil();
        } else if (!thr) send = Value::nil();
    }
    if (frames.size() >= (size_t)std::min(limits.maxDepth, 1000)) fail("RecursionError", "Maximum recursion depth exceeded (limit " + std::to_string(limits.maxDepth) + ")");
    budget(8);
    size_t ret = sp;
    if (ret + 1 + g->saved.size() + 64 >= STACK_MAX) stackOverflow();
    push(Value::nil());                          // slot for the yielded value
    size_t base = sp;
    for (auto& v : g->saved) stack[sp++] = v;
    for (size_t k = g->ups.size(); k-- > 0;) {       // variables shared with closures: back to the stack, open again
        auto [off, u] = g->ups[k];
        stack[base + off] = u->closed;
        u->loc = &stack[base + off];
        u->nextOpen = openUpvals;
        openUpvals = u;
    }
    g->ups.clear();
    const uint32_t* ip = g->cl->fn->code.data() + g->ip;
    bool first = g->ip == 0;
    frames.push_back({g->cl, ip, (uint32_t)base, (uint32_t)ret, false, 0, g});
    size_t me = frames.size() - 1;
    if (prof) [[unlikely]] profEnter();
    // the error handled around the caller does not leak into the generator, nor the other way round
    struct ExcScope {
        VM& vm; ObjGen* g; Value outer;
        size_t nroots;
        ExcScope(VM& v, ObjGen* x) : vm(v), g(x), outer(v.curExc), nroots(v.roots.size()) { vm.roots.push_back(outer); if (!g->exc.isNil()) vm.curExc = g->exc; }
        ~ExcScope() {
            g->exc = !g->done && vm.curExc.isObj() && !(outer.isObj() && outer.o() == vm.curExc.o()) ? vm.curExc : Value::nil();
            vm.curExc = outer;
            vm.roots.resize(nroots);
        }
    } excScope(*this, g);
    for (auto& h : g->handlers) handlers.push_back({me, h.stack + base, h.target, h.exc.isNil() ? curExc : h.exc});
    g->handlers.clear();
    if (thr) {
        // throw(): raise at the suspended yield. Same steps as the handler search in execute(), done here so the
        // interpreter loop carries no extra check.
        thrown = exceptionOf(thrown);
        genThrow = thrown;                       // rooted while the frame runs
        if (handlers.empty() || handlers.back().frame != me) {
            // no try-block in the generator: it ends and the exception goes to the caller
            closeUpvals(base);
            frames.pop_back();
            sp = ret;
            g->done = true;
            g->saved.clear();
            genThrow = Value::nil();
            if (g->cl->fn->async == ObjFunc::Plain && thrown.o()->type == OT::Inst && vmIsStop(*this, thrown)) stopInside(thrown, "generator raised StopIteration");
            throwValue(thrown);
        }
        if (!(curExc.isObj() && excScope.outer.isObj() && curExc.o() == excScope.outer.o())) { VxError e(""); settleError(e, thrown); }        // __context__: what the generator was handling
        prevExc = handlers.back().exc;
        Handler h = handlers.back();
        handlers.pop_back();
        closeUpvals(h.stack);
        sp = h.stack;
        curExc = thrown;
        push(thrown);
        genThrow = Value::nil();
        frames.back().ip = g->cl->fn->code.data() + h.target;
    } else if (!first && !g->inYieldFrom && !resumed) push(send);             // value of the yield expression
    g->running = true;
    try {
        execute(me);
    } catch (VxError& e) {
        g->running = false;
        g->done = true;                          // an exception ends the generator (like Python)
        g->saved.clear();
        const auto kind = g->cl->fn->async;
        const bool stopAsync = kind == ObjFunc::AsyncGen && errorIs(e, "StopAsyncIteration");
        const bool stops = isStopIteration(e) || stopAsync;
        if (stops || (!e.fatal && curExc.isObj() && !(excScope.outer.isObj() && excScope.outer.o() == curExc.o()))) {
            // raised while the generator was handling another error: that one is its __context__, and is known only here
            RootScope scope(*this);
            const Value exc = e.payload.isNil() ? makeError(e.kind, e.what()) : e.payload;
            roots.push_back(exc);
            settleError(e, exc);
            e.payload = exc;
            if (stops) stopInside(exc, std::string(kind == ObjFunc::Coroutine ? "coroutine" : kind == ObjFunc::AsyncGen ? "async generator" : "generator") + (stopAsync ? " raised StopAsyncIteration" : " raised StopIteration"));
        }
        throw;
    } catch (...) {
        g->running = false;
        g->done = true;
        g->saved.clear();
        throw;
    }
    g->running = false;
    out = stack[ret];
    sp = ret;
    return !g->done;
}

std::string VM::check(const std::string& source) {
    try { VM vm; compile(vm, source, "check"); return ""; } catch (VxError& e) { return e.full(); }
}

Value VM::global(const std::string& name) { Value* v = globals->find(strv(name)); return v ? *v : Value::nil(); }
bool VM::hasGlobal(const std::string& name) { return globals->find(strv(name)) != nullptr; }
void VM::setGlobal(const std::string& name, Value v) { globals->set(strv(name), v); }
void VM::defineNative(const std::string& name, NativeFn fn) {
    auto* n = alloc<ObjNative>(name, std::move(fn));
    n->plain = name.rfind("__", 0) != 0;
    setGlobal(name, Value::obj(n));
}

// ---------------------------------------------------------------------- interpreter loop

/** repr with every non-ASCII character escaped (ascii(), f"{x!a}") */
std::string asciiRepr(const std::string& s) {
    std::string out;
    char b[16];
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) { out += (char)c; i++; continue; }
        size_t n = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
        uint32_t cp = c & (0x7F >> n);
        for (size_t k = 1; k < n && i + k < s.size(); k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        snprintf(b, sizeof b, cp < 0x100 ? "\\x%02x" : cp < 0x10000 ? "\\u%04x" : "\\U%08x", cp);
        out += b;
        i += n;
    }
    return out;
}

void VM::unbound(ObjFunc* fn, size_t slot) {
    std::string n = slot < fn->localNames.size() ? fn->localNames[slot] : "";
    fail("UnboundLocalError", "cannot access local variable '" + n + "' where it is not associated with a value");
}

/** Next value of an iterator that `yield from` / `await` drives: send() and throw() go to the inner generator. */
bool VM::resumeIter(ObjIter* it, Value& out, Value send, const Value* thr) {
    if (it->src.isObj() && it->src.o()->type == OT::Gen) return resumeGen((ObjGen*)it->src.o(), out, send, thr);
    if (it->src.isObj() && it->src.o()->type == OT::Lazy && ((ObjLazy*)it->src.o())->kind == ObjLazy::AGen) return agenStep((ObjLazy*)it->src.o(), out, send, thr);
    if (thr) throwValue(*thr);
    return iterNext(it, out);
}

/** One step of `await agen.__anext__()` / asend / athrow / aclose. true = the generator itself awaits something (goes on up),
 *  false = finished: `out` is the yielded value. */
bool VM::agenStep(ObjLazy* z, Value& out, Value send, const Value* thr) {
    if (z->done) fail("RuntimeError", "cannot reuse already awaited asynchronous generator step");
    auto* g = (ObjGen*)z->its[0].o();
    const int op = (int)z->counter;             // 0 = next/send, 1 = throw, 2 = close
    out = Value::nil();
    if (g->done || (op == 2 && g->ip == 0)) {
        z->done = true;
        g->done = true;
        if (op == 2) return false;
        if (op == 1) throwValue(z->fn);
        throwValue(makeError("StopAsyncIteration", ""));
    }
    if (!z->started) { z->started = true; if (op == 0) send = z->fn; else if (!thr) thr = &z->fn; }
    size_t fr = frames.size(), st = sp, hd = handlers.size();
    bool has;
    try { has = resumeGen(g, out, send, thr); }
    catch (VxError& e) {
        z->done = true;
        std::string k = e.kind;
        if (e.payload.isObj() && e.payload.o()->type == OT::Inst) k = ((ObjInst*)e.payload.o())->cls->name->s;
        if (op == 2 && !e.fatal && (k == "GeneratorExit" || k == "StopAsyncIteration")) {
            closeUpvals(st); frames.resize(fr); sp = st; handlers.resize(hd);
            out = Value::nil();
            return false;
        }
        throw;
    }
    if (has && !g->wrapped) return true;
    z->done = true;
    if (has) { if (op == 2) fail("RuntimeError", "async generator ignored GeneratorExit"); return false; }
    out = Value::nil();
    if (op == 2) return false;
    throwValue(makeError("StopAsyncIteration", ""));
}

/** a op b for two numbers. false: not here (too large, division by zero, another operator), the ordinary way decides. */
[[gnu::always_inline]] static inline bool arith(uint32_t op, Value a, Value b, Value& out) {
    if (a.isInt() && b.isInt()) [[likely]] {
        const int64_t x = a.i(), y = b.i();
        int64_t r;
        switch (op) {
            case B_ADD: r = x + y; break;
            case B_SUB: r = x - y; break;
            case B_MUL:
                if ((uint64_t)(x + INT32_MAX) > 2ull * INT32_MAX || (uint64_t)(y + INT32_MAX) > 2ull * INT32_MAX) {
                    const double d = (double)x * (double)y;
                    if (!(d > -INT_LIMIT && d < INT_LIMIT)) return false;
                }
                r = x * y;
                break;
            case B_DIV: if (!y) return false; out = Value::fnum((double)x / (double)y); return true;
            case B_IDIV: if (!y) return false; r = x / y; r -= r * y != x && (x < 0) != (y < 0); break;
            case B_MOD: if (!y) return false; r = x % y; if (r && (r < 0) != (y < 0)) r += y; break;
            default: return false;
        }
        if (r <= -(int64_t)INT_LIMIT || r >= (int64_t)INT_LIMIT) [[unlikely]] return false;
        out = Value::whole(r);
        return true;
    }
    if (!a.isNum() || !b.isNum()) return false;
    const double x = a.n(), y = b.n();
    switch (op) {
        case B_ADD: out = Value::fnum(x + y); return true;
        case B_SUB: out = Value::fnum(x - y); return true;
        case B_MUL: out = Value::fnum(x * y); return true;
        case B_DIV: if (y == 0) return false; out = Value::fnum(x / y); return true;
        case B_IDIV: if (y == 0) return false; out = Value::fnum(floorDiv(x, y)); return true;
        case B_MOD: if (y == 0) return false; out = Value::fnum(modNum(x, y, true)); return true;
        default: return false;
    }
}
/** Two numbers, op <= C_NE. */
[[gnu::always_inline]] static inline bool order(uint32_t op, Value a, Value b) {
    if (a.isInt() && b.isInt()) [[likely]] switch (op) {        // the bits of ints have the order of the ints
        case C_LT: return a.w < b.w; case C_GT: return a.w > b.w; case C_LE: return a.w <= b.w; case C_GE: return a.w >= b.w; case C_EQ: return a.w == b.w; default: return a.w != b.w;
    }
    const double x = a.n(), y = b.n();
    switch (op) { case C_LT: return x < y; case C_GT: return x > y; case C_LE: return x <= y; case C_GE: return x >= y; case C_EQ: return x == y; default: return x != y; }
}

void VM::execute(size_t stopDepth, bool single) {
    checkStack();
    MemCount::current() = &mem;
    if (mem.hard == INT64_MAX) mem.hard = (int64_t)std::min<size_t>(limits.maxStringBytes, SIZE_MAX / 8) * 3 / 2;        // garbage may take half as much again before the GC runs
    CallFrame* f = &frames.back();
    const uint32_t* ip = f->ip;
    Value* slots = &stack[f->base];
    std::vector<Value>* consts = &f->cl->fn->consts;

#define RELOAD() do { f = &frames.back(); ip = f->ip; slots = &stack[f->base]; consts = &f->cl->fn->consts; G = f->cl->fn->globals ? f->cl->fn->globals : globals; } while (0)
#define SAVE() (f->ip = ip)
#define KSTR(i) ((ObjStr*)(*consts)[i].o())

    ObjDict* G = frames.back().cl->fn->globals ? frames.back().cl->fn->globals : globals;   // globals of the running function's module
    uint32_t target = 0;
    /** Is there a try block for this error in the frames of this call? Then the frames above it go away, and the program goes on at `target`. */
    auto handle = [&](VxError& e) {
        if (bareRaise) { bareRaise = false; e.traceLo = std::min(e.traceLo, frames.empty() ? 0 : frames.size() - 1); }
        // The nearest try-block in the frames of this execute() call
        if (!e.fatal && !handlers.empty() && handlers.back().frame >= stopDepth && handlers.back().frame < frames.size()) {
            Handler h = handlers.back();
            noteTrace(e, h.frame);
            handlers.pop_back();
            closeUpvals(h.stack);
            frames.resize(h.frame + 1);
            sp = h.stack;
            Value exc = e.payload;
            if (exc.isNil()) {
                std::string msg = e.what();
                exc = makeError(e.kind, msg);
            }
            settleError(e, exc);
            prevExc = h.exc;
            curExc = exc;
            push(exc);
            target = h.target;
            return true;
        }
        return false;
    };
    int tick = single ? 2 : 64;      // the budget is charged every 64 instructions (a local counter in a register: cheap)
    while (true) {
        try {
            while (true) {
                if (--tick == 0) [[unlikely]] { SAVE(); if (single) return; tick = 64; budget(64); if (onTick) onTick(*this); if (interrupted.exchange(false, std::memory_order_relaxed)) fail("KeyboardInterrupt", ""); }
#ifdef VX_CHECK_STACK
                if (sp < f->base + (size_t)f->cl->fn->nlocals) { fprintf(stderr, "stack: %s:%d op %d before it %d (sp %zu, base %zu, locals %d)\n", f->cl->fn->file.c_str(), f->cl->fn->lines[(size_t)(ip - f->cl->fn->code.data())], (int)opOf(*ip), ip > f->cl->fn->code.data() ? (int)opOf(ip[-1]) : -1, sp, f->base, f->cl->fn->nlocals); abort(); }
#endif
                uint32_t w = *ip++;
                uint32_t arg = argOf(w);
                switch (opOf(w)) {
                    case OP_CONST: push((*consts)[arg]); break;
                    case OP_NIL: push(Value::nil()); break;
                    case OP_TRUE: push(Value::boolean(true)); break;
                    case OP_FALSE: push(Value::boolean(false)); break;
                    case OP_POP: sp--; break;
                    case OP_DUP: push(peek()); break;
                    case OP_DUP2: { Value a = peek(1), b = peek(); push(a); push(b); break; }
                    case OP_SWAP: std::swap(stack[sp - 1], stack[sp - 2]); break;
                    case OP_GET_LOCAL: {
                        const Value& v = slots[arg];
                        if (v.t() == VT::Num) [[likely]] { push(v); break; }
                        if (v.t() == VT::Obj) { if (v.o()->type == OT::Str) [[unlikely]] ((ObjStr*)v.o())->owned = false; }   // copied: no longer only in this slot
                        else if (v.isUnset()) [[unlikely]] { SAVE(); unbound(f->cl->fn, arg); }
                        push(v);
                        break;
                    }
                    case OP_SET_LOCAL: slots[arg] = pop(); break;
                    case OP_GET_GLOBAL: {
                        // inline cache: index in the module globals (bit 31 set = index in the root/builtins dict)
                        auto& gc_ = f->cl->fn->gcache;
                        if (gc_.size() <= arg) gc_.resize(f->cl->fn->consts.size(), 0);
                        uint32_t c = gc_[arg];
                        const Value& key = (*consts)[arg];
                        if ((c & 0x80000000u) && G->shadows != f->cl->fn->gshadows) [[unlikely]] {      // a built-in name may be hidden by now
                            for (uint32_t& x : gc_) if (x & 0x80000000u) x = 0;
                            f->cl->fn->gshadows = G->shadows;
                            c = 0;
                        }
                        if (c) [[likely]] {
                            ObjDict* d = (c & 0x80000000u) ? globals : G;
                            uint32_t i = (c & 0x7FFFFFFFu) - 1;
                            if (i < d->rawSize() && d->rawKey(i).o() == key.o()) { push(std::as_const(*d).rawVal(i)); break; }
                        }
                        size_t i = G->slot(key);
                        uint32_t tag = 0;
                        ObjDict* d = G;
                        if (i == SIZE_MAX && G != globals) { i = globals->slot(key); d = globals; tag = 0x80000000u; }
                        if (i == SIZE_MAX) { SAVE(); if (Value* lz = lazyGlobal(KSTR(arg))) { Value lv = *lz; RELOAD(); push(lv); break; } }
                        if (i == SIZE_MAX) {
                            SAVE();
                            const std::string& ns = KSTR(arg)->s;
                            if (ns == "__spec__" || ns == "__loader__") { push(G == globals ? Value::nil() : getAttr(moduleOf(G), KSTR(arg))); break; }
                            if (ns == "__builtins__") { NativeScope scope(*this); push(importModule(str("builtins"))); break; }
                            fail("NameError", "name '" + ns + "' is not defined");
                        }
                        gc_[arg] = (uint32_t)(i + 1) | tag;
                        push(std::as_const(*d).rawVal(i));
                        break;
                    }
                    case OP_SET_GLOBAL: {
                        auto& gc_ = f->cl->fn->gcache;
                        if (gc_.size() <= arg) gc_.resize(f->cl->fn->consts.size(), 0);
                        uint32_t c = gc_[arg];
                        const Value& key = (*consts)[arg];
                        if (c && !(c & 0x80000000u) && c <= G->rawSize() && G->rawKey(c - 1).o() == key.o()) [[likely]] { G->rawVal(c - 1) = pop(); break; }
                        if (G != globals && G->slot(key) == SIZE_MAX && globals->slot(key) != SIZE_MAX) shadowed(G);
                        G->set(key, pop());
                        size_t i = G->slot(key);
                        if (i != SIZE_MAX) gc_[arg] = (uint32_t)(i + 1);
                        break;
                    }
                    case OP_GET_UPVAL: {
                        const Value& v = *f->cl->up[arg]->loc;
                        if (v.t() == VT::Obj) { if (v.o()->type == OT::Str) [[unlikely]] ((ObjStr*)v.o())->owned = false; }
                        else if (v.isUnset()) [[unlikely]] { SAVE(); fail("NameError", "cannot access free variable where it is not associated with a value in enclosing scope"); }
                        push(v);
                        break;
                    }
                    case OP_SET_UPVAL: *f->cl->up[arg]->loc = pop(); break;
                    case OP_GET_ATTR: {
                        Value o = pop();
                        ObjStr* name = KSTR(arg);
                        if (o.isObj() && o.o()->type == OT::Inst && !o.o()->sub) [[likely]] {
                            auto* in = (ObjInst*)o.o();
                            AttrIC& ic = f->cl->fn->cacheAt((size_t)(ip - 1 - f->cl->fn->code.data()));
                            if (ic.slot < in->fields.n && in->fields.entries()[ic.slot].first == name) [[likely]] { push(in->fields.entries()[ic.slot].second); break; }
                            size_t i = in->fields.index(name);
                            if (i != in->fields.size()) { if (!in->fields.dict) ic.slot = (uint32_t)i; push(in->fields.read(i)); break; }
                        }
                        SAVE();
                        push(getAttr(o, name));
                        break;
                    }
                    case OP_SET_ATTR: {
                        Value v = pop(), o = pop();
                        if (o.isObj() && o.o()->type == OT::Inst && !((ObjInst*)o.o())->cls->anyProp() && !((ObjInst*)o.o())->cls->slotted) [[likely]] {
                            auto* in = (ObjInst*)o.o();            // plain instance field (no property in the class)
                            ObjStr* name = KSTR(arg);
                            AttrIC& ic = f->cl->fn->cacheAt((size_t)(ip - 1 - f->cl->fn->code.data()));
                            if (ic.slot < in->fields.n && in->fields.entries()[ic.slot].first == name) [[likely]] { in->fields.change()[ic.slot].second = v; break; }
                            if (ic.slot == in->fields.n && !in->fields.dict && ic.slot < in->fields.cap && ic.slot < 8 && ic.cls == in->cls) {
                                // a new object gets its fields in the same order as the one before it: append without a search
                                bool dup = false;
                                for (uint32_t i = 0; i < ic.slot; i++) dup |= in->fields.entries()[i].first == name;
                                if (!dup) { name->field = true; new (&in->fields.change()[in->fields.n++]) FieldMap::Entry(name, v); break; }
                            }
                            if (name->s[0] == '_' && (name->s == "__dict__" || name->s == "__class__")) { SAVE(); setAttr(o, name, v); break; }
                            in->fields[name] = v;
                            if (!in->fields.dict) {
                                ic.slot = (uint32_t)in->fields.index(name);
                                ic.cls = in->cls;
                                if (in->fields.n > in->cls->fieldHint && in->fields.n <= 64) in->cls->fieldHint = in->fields.n;
                            }
                            break;
                        }
                        SAVE();
                        setAttr(o, KSTR(arg), v);
                        break;
                    }
                    case OP_GET_INDEX: {
                        SAVE();
                        Value i = pop(), o = pop();
                        if (o.isObj() && o.o()->type == OT::Dict && !o.o()->sub && !((ObjDict*)o.o())->isSet) {
                            if (const Value* v = ((ObjDict*)o.o())->look(i)) { push(*v); break; }
                            if (errClasses.count("KeyError")) {         // often expected: no detour through C++ when the handler is near
                                VxError e("KeyError", 0, "KeyError");
                                e.payload = keyError(i, "Key not found: " + toStr(i, true) + " in dict");
                                e.pending = true;
                                if (!handle(e)) throw e;
                                RELOAD();
                                ip = f->cl->fn->code.data() + target;
                                break;
                            }
                        }
                        push(getIndex(o, i));
                        break;
                    }
                    case OP_SET_INDEX: {
                        SAVE();
                        Value o, i, v;
                        if (arg == 0) { v = pop(); i = pop(); o = pop(); } else { i = pop(); o = pop(); v = pop(); }
                        setIndex(o, i, v);
                        break;
                    }
                    case OP_DEL_INDEX: {
                        SAVE();
                        Value i = pop(), o = pop();
                        delIndex(o, i);
                        RELOAD();
                        break;
                    }
                    case OP_SLICE: {
                        SAVE();
                        Value st = pop(), hi = pop(), lo = pop(), o = pop();
                        bool done = false;
                        if (o.isObj() && opClass(o)) {           // obj[a:b:c] → __getitem__(slice(a, b, c))
                            NativeScope ns(*this);
                            Value args[3] = {lo, hi, st};
                            Value sl = callValue(Value::obj(sliceClass), 3, args);
                            Value r = instanceOp(o, "__getitem__", sl, done);
                            if (done) { RELOAD(); push(r); break; }
                        }
                        push(sliceGet(o, lo, hi, st));
                        break;
                    }
                    case OP_BUILD_SLICE: {
                        SAVE();
                        Value st = pop(), hi = pop(), lo = pop();
                        Value args[3] = {lo, hi, st};
                        Value r = callValue(Value::obj(sliceClass), 3, args);
                        RELOAD();
                        push(r);
                        break;
                    }
                    case OP_LL_BIN: case OP_LK_BIN: {
                        const Value &a = slots[arg & 255], &b = opOf(w) == OP_LL_BIN ? slots[(arg >> 8) & 255] : (*consts)[(arg >> 8) & 0xFFF];
                        { Value r; if (arith(arg >> 20, a, b, r)) [[likely]] { push(r); continue; } }
                        // not two numbers: the ordinary way
                        if (a.isUnset()) { SAVE(); unbound(f->cl->fn, arg & 255); }
                        if (b.isUnset()) { SAVE(); unbound(f->cl->fn, (arg >> 8) & 255); }
                        if (a.isObj() && a.o()->type == OT::Str) ((ObjStr*)a.o())->owned = false;
                        if (b.isObj() && b.o()->type == OT::Str) ((ObjStr*)b.o())->owned = false;
                        push(a);
                        { const Value y = b; push(y); }
                        arg >>= 20;
                        goto op_bin;
                    }
                    case OP_LL_CMP: case OP_LK_CMP: {
                        const Value &a = slots[arg & 255], &b = opOf(w) == OP_LL_CMP ? slots[(arg >> 8) & 255] : (*consts)[(arg >> 8) & 0xFFF];
                        if (a.isNum() && b.isNum()) [[likely]] {
                            const bool r = order(arg >> 20, a, b);
                            if (opOf(*ip) == OP_JUMP_IF_FALSE) [[likely]] {
                                const uint32_t nx = *ip++;
                                if (!r) ip = f->cl->fn->code.data() + argOf(nx);
                                break;
                            }
                            push(Value::boolean(r));
                            break;
                        }
                        if (a.isUnset()) { SAVE(); unbound(f->cl->fn, arg & 255); }
                        if (b.isUnset()) { SAVE(); unbound(f->cl->fn, (arg >> 8) & 255); }
                        if (a.isObj() && a.o()->type == OT::Str) ((ObjStr*)a.o())->owned = false;
                        if (b.isObj() && b.o()->type == OT::Str) ((ObjStr*)b.o())->owned = false;
                        push(a);
                        { const Value y = b; push(y); }
                        arg >>= 20;
                        goto op_cmp;
                    }
                    case OP_BIN_K: {
                        Value b = (*consts)[arg >> 4], a = pop();
                        { Value r; if (arith(arg & 15, a, b, r)) [[likely]] { push(r); continue; } }
                        SAVE();
                        push(binary(arg & 15, a, b));
                        break;
                    }
                    case OP_AUG_LOCAL: {
                        Value b = pop();
                        Value& a = slots[arg & 0xFFFF];
                        uint32_t op = arg >> 16;
                        { Value r; if (op <= B_MUL && arith(op, a, b, r)) [[likely]] { a = r; break; } }
                        if (op == B_ADD && a.t() == VT::Obj && a.o()->type == OT::Str && b.isObj() && b.o()->type == OT::Str) {
                            auto* x = (ObjStr*)a.o();
                            const std::string& y = ((ObjStr*)b.o())->s;
                            if (x->owned && !x->interned) {                   // only this slot holds it: append in place
                                if (x->s.size() + y.size() > limits.maxString) { SAVE(); error("String is too long"); }
                                const bool still = x->ascii == 1 && ((ObjStr*)b.o())->isAscii();
                                x->s += y;
                                x->changed();
                                if (still) x->ascii = 1;
                                strBytes += y.size();
                                if (strBytes >= nextGcBytes) gcPending = true;
                                break;
                            }
                            SAVE();
                            Value r = a.o()->sub || b.o()->sub ? inplace((int)op, a, b) : concat(x, (ObjStr*)b.o());
                            if (r.isObj() && r.o()->type == OT::Str && !((ObjStr*)r.o())->interned && !r.o()->sub) ((ObjStr*)r.o())->owned = true;   // new object, only in this slot
                            slots[arg & 0xFFFF] = r;
                            break;
                        }
                        SAVE();
                        if (a.isUnset()) unbound(f->cl->fn, arg & 0xFFFF);
                        Value r = inplace((int)op, a, b);
                        slots[arg & 0xFFFF] = r;
                        break;
                    }
                    case OP_CMP_K: {
                        Value b = (*consts)[arg >> 4], a = pop();
                        if (a.isNum()) [[likely]] {
                            const bool r = order(arg & 15, a, b);
                            if (opOf(*ip) == OP_JUMP_IF_FALSE) {     // compare-and-branch: `if n < 2:` without a bool on the stack
                                uint32_t nx = *ip++;
                                if (!r) ip = f->cl->fn->code.data() + argOf(nx);
                                break;
                            }
                            push(Value::boolean(r));
                            break;
                        }
                        SAVE();
                        push(compareOp(arg & 15, a, b));
                        break;
                    }
                    case OP_LOCAL_ATTR: {
                        Value o = slots[arg & 0xFF];
                        ObjStr* name = KSTR(arg >> 8);
                        if (o.isObj() && o.o()->type == OT::Inst && !o.o()->sub) [[likely]] {
                            auto& fl = ((ObjInst*)o.o())->fields;
                            AttrIC& ic = f->cl->fn->cacheAt((size_t)(ip - 1 - f->cl->fn->code.data()));
                            if (ic.slot < fl.n && fl.entries()[ic.slot].first == name) [[likely]] { push(fl.entries()[ic.slot].second); break; }
                            size_t i = fl.index(name);
                            if (i != fl.size()) { if (!fl.dict) ic.slot = (uint32_t)i; push(fl.read(i)); break; }
                        } else if (o.isObj() && o.o()->type == OT::Vec && name->s.size() == 1) {
                            auto* w = (ObjVec*)o.o();
                            char c = name->s[0];
                            if (c == 'x') { push(Value::num(w->x)); break; }
                            if (c == 'y') { push(Value::num(w->y)); break; }
                            if (c == 'z') { push(Value::num(w->z)); break; }
                        }
                        SAVE();
                        if (o.isUnset()) unbound(f->cl->fn, arg & 0xFF);
                        if (o.isObj() && o.o()->type == OT::Str) ((ObjStr*)o.o())->owned = false;   // a bound method may keep it
                        push(getAttr(o, name));
                        break;
                    }
                    case OP_FOR_LOCAL: {
                        uint32_t target = *ip++;
                        auto* it = (ObjIter*)slots[arg & 0xFFF].o();
                        Value& var = slots[arg >> 12];
                        if (it->src.isObj() && it->src.o()->type == OT::Range) [[likely]] {
                            auto* r = (ObjRange*)it->src.o();
                            if (r->ints) [[likely]] {
                                const int64_t v = r->istart + it->i * r->istep;
                                if (r->istep > 0 ? v < r->istop : v > r->istop) { it->i++; var = Value::whole(v); } else ip = f->cl->fn->code.data() + target;
                                break;
                            }
                            double v = r->start + (double)it->i * r->step;
                            if (r->step > 0 ? v < r->stop : v > r->stop) { it->i++; var = Value::num(v); }
                            else ip = f->cl->fn->code.data() + target;
                            break;
                        }
                        if (it->src.isObj() && it->src.o()->type == OT::List) {
                            const auto& lv = ((ObjList*)it->src.o())->v;
                            if (it->i < (int64_t)lv.size()) var = lv[it->i++];
                            else { it->i = INT64_MAX; ip = f->cl->fn->code.data() + target; }
                            break;
                        }
                        SAVE();
                        Value x;
                        if (iterNext(it, x)) slots[arg >> 12] = x;
                        else ip = f->cl->fn->code.data() + target;
                        break;
                    }
                    case OP_BIN: op_bin: {
                        Value b = pop(), a = pop();
                        { Value r; if (arith(arg & 31, a, b, r)) [[likely]] { push(r); continue; } }
                        SAVE();
                        if (a.isObj() && a.o()->type == OT::Inst && !(arg & 32) && inlineBinop(arg, a, b)) { RELOAD(); if (jitOn && f->cl->fn->calls < jitHeat) f->cl->fn->calls++; break; }
                        sp += 2;                        // operands stay visible to the GC while a method runs
                        a = arg & 32 ? inplace(arg & 31, a, b) : binary(arg, a, b);
                        sp -= 2;
                        push(a);
                        break;
                    }
                    case OP_NEG: {
                        Value a = pop();
                        if (a.isNum()) { push(Value::numf(a.fl() ? -a.n() : 0.0 - a.n(), a.fl())); break; }
                        SAVE();
                        if (a.isObj() && a.o()->type == OT::Vec) { auto* w = (ObjVec*)a.o(); push(vec(-w->x, -w->y, -w->z)); break; }
                        if (a.isObj() && a.o()->type == OT::BigInt) { push(binary(B_SUB, Value::num(0), a)); break; }
                        bool done = false;
                        if (a.isBool()) { push(Value::num(a.b() ? -1 : 0)); break; }
                        Value r = instanceOp(a, "__neg__", Value::nil(), done);
                        if (!done && a.isObj() && a.o()->type == OT::NumBox) { push(binary(B_SUB, Value::num(0), unbox(a))); break; }
                        if (!done) fail("TypeError", std::string("bad operand type for unary -: '") + (a.isNil() ? "NoneType" : typeName(a)) + "'");
                        push(r);
                        break;
                    }
                    case OP_POS: {
                        if (peek().isBool()) peek() = Value::num(peek().b());
                        else if (!peek().isNum() && !(peek().isObj() && (peek().o()->type == OT::BigInt || peek().o()->type == OT::Vec))) {
                            SAVE();
                            bool done = false;
                            Value r = instanceOp(peek(), "__pos__", Value::nil(), done);
                            if (!done && peek().isObj() && peek().o()->type == OT::NumBox) r = unbox(peek());
                            else if (!done) fail("TypeError", std::string("bad operand type for unary +: '") + (peek().isNil() ? "NoneType" : typeName(peek())) + "'");
                            stack[sp - 1] = r;
                            RELOAD();
                        }
                        break;
                    }
                    case OP_NOT: { Value a = pop(); push(Value::boolean(!truthy(a))); break; }
                    case OP_CMP: op_cmp: {
                        Value b = pop(), a = pop();
                        if (a.isNum() && b.isNum()) {
                            if (arg <= C_NE) {
                                const bool r = order(arg, a, b);
                                if (opOf(*ip) == OP_JUMP_IF_FALSE) {
                                    uint32_t nx = *ip++;
                                    if (!r) ip = f->cl->fn->code.data() + argOf(nx);
                                    break;
                                }
                                push(Value::boolean(r));
                                break;
                            }
                        }
                        SAVE();
                        push(compareOp(arg, a, b));
                        break;
                    }
                    case OP_JUMP: {
                        const uint32_t* to = f->cl->fn->code.data() + arg;
                        if (to < ip) {
                            if (gcPending) { SAVE(); safePoint(); }
                            if (jitOn) {
                                ObjFunc* fn = f->cl->fn;
                                if (fn->heat < jitHeat) fn->heat++;
                                else if (fn->loopOff.empty() || !fn->loopOff[arg]) {
                                    if (const uint32_t* at = jit::loop(*this, *f, ip - 1, to, G)) { ip = at; tick = 1; break; }
                                }
                            }
                        }
                        ip = to;
                        break;
                    }
                    case OP_JUMP_IF_FALSE: { Value c = pop(); if (!(c.t() == VT::Bool ? c.b() : truthy(c))) ip = f->cl->fn->code.data() + arg; break; }
                    case OP_JUMP_IF_FALSE_KEEP: if (!truthy(peek())) ip = f->cl->fn->code.data() + arg; break;
                    case OP_JUMP_IF_TRUE_KEEP: if (truthy(peek())) ip = f->cl->fn->code.data() + arg; break;
                    case OP_CALL: {
                        SAVE();
                        if (gcPending) safePoint();
                        size_t callee = sp - arg - 1;
                        size_t depth = frames.size();
                        const Value& fv = stack[callee];
                        if (fv.isObj() && fv.o()->type == OT::Closure) enterClosure((ObjClosure*)fv.o(), callee + 1, callee, (int)arg, nullptr, false);
                        else callAt(callee, (int)arg, nullptr, false);
                        if (frames.size() > depth) { RELOAD(); if (jitOn && !f->cl->fn->callOff) goto native; } else slots = &stack[f->base];
                        break;
                    }
                    native: {           // a function has just been entered: is there machine code for it?
                        ObjFunc* fn = f->cl->fn;
                        if (!fn->entry) { if (fn->calls < jitHeat) fn->calls++; break; }
                        if (f->gen || f->binop) break;
                        if (jit::enter(*this, *f)) { if (frames.size() <= stopDepth) return; }
                        RELOAD();
                        if (!single) tick = 1;
                        break;
                    }
                    case OP_CALL_KW: {
                        uint32_t k = *ip++;
                        SAVE();
                        int argc = arg & 0xFFF, nkw = arg >> 12;
                        auto* names = (ObjList*)(*consts)[k].o();
                        Rooted<KwArgs> kw(*this);
                        for (int i = 0; i < nkw; i++) kw.push_back({(ObjStr*)names->v[i].o(), stack[sp - nkw + i]});
                        sp -= nkw;
                        size_t callee = sp - argc - 1;
                        size_t depth = frames.size();
                        callAt(callee, argc, &kw, false);
                        if (frames.size() > depth) RELOAD(); else slots = &stack[f->base];
                        break;
                    }
                    case OP_INVOKE: {
                        ObjStr* name = KSTR(*ip++);
                        SAVE();
                        int argc = (int)arg;
                        size_t recvIdx = sp - argc - 1;
                        Value recv = stack[recvIdx];
                        size_t depth = frames.size();
                        bool handled = false;
                        if (recv.isObj()) {
                            if (recv.o()->sub) [[unlikely]] {
                                const bool gen = recv.o()->sub == 2 || (subInfo(recv.o())->attrs && subInfo(recv.o())->attrs->fields.count(name));
                                Value* m = gen ? nullptr : subInfo(recv.o())->cls->lookup(name);
                                if (m && m->isObj() && m->o()->type == OT::Closure) { enterClosure((ObjClosure*)m->o(), recvIdx, recvIdx, argc + 1, nullptr, false); handled = true; }
                                else if (gen || m || (name->s.size() > 4 && name->s[0] == '_') || !builtinHas(rawTypeName(recv), name->s)) { stack[recvIdx] = getAttr(recv, name); callAt(recvIdx, argc, nullptr, false); handled = true; }
                            } else if (recv.o()->type == OT::Inst) {
                                auto* in = (ObjInst*)recv.o();
                                size_t fi = in->fields.index(name);
                                if (fi != in->fields.size()) { stack[recvIdx] = in->fields.at(fi).second; callAt(recvIdx, argc, nullptr, false); handled = true; }
                                else {
                                    AttrIC& ic = f->cl->fn->cacheAt((size_t)(ip - 1 - f->cl->fn->code.data()));
                                    if (ic.cls == in->cls && ic.ver == classVer) [[likely]] {
                                        enterClosure((ObjClosure*)ic.m.o(), recvIdx, recvIdx, argc + 1, nullptr, false);
                                        RELOAD();
                                        if (jitOn && !f->cl->fn->callOff) goto native;
                                        break;
                                    }
                                    Value* m = in->cls->lookup(name);
                                    if (m && m->isObj() && m->o()->type == OT::Closure && !((ObjClosure*)m->o())->fn->isGenerator) { ic.cls = in->cls; ic.ver = classVer; ic.m = *m; }
                                    if (!m) { stack[recvIdx] = getAttr(recv, name); callAt(recvIdx, argc, nullptr, false); handled = true; }      // __getattr__ or AttributeError
                                    else if (m->isObj() && (m->o()->type == OT::Desc || m->o()->type == OT::Inst)) { stack[recvIdx] = bindMember(recv, *m, in->cls); callAt(recvIdx, argc, nullptr, false); }
                                    else if (m->isObj() && m->o()->type == OT::Closure) { enterClosure((ObjClosure*)m->o(), recvIdx, recvIdx, argc + 1, nullptr, false); }
                                    else if (m->isObj() && m->o()->type == OT::Native && ((ObjNative*)m->o())->binds()) {
                                        Value r;
                                        { NativeScope ns(*this); ArgScope as(*this); noMore((ObjNative*)m->o(), &stack[recvIdx], argc + 1); r = ((ObjNative*)m->o())->fn(*this, argc + 1, &stack[recvIdx], nullptr); }
                                        sp = recvIdx; push(r);
                                    } else { stack[recvIdx] = *m; callAt(recvIdx, argc, nullptr, false); }
                                    handled = true;
                                }
                            } else if (recv.o()->type == OT::Class) {
                                stack[recvIdx] = getAttr(recv, name);
                                callAt(recvIdx, argc, nullptr, false);
                                handled = true;
                            } else if (recv.o()->type == OT::Native || recv.o()->type == OT::Closure || recv.o()->type == OT::Bound || recv.o()->type == OT::Desc) {
                                stack[recvIdx] = getAttr(recv, name);       // str.maketrans(…), fn.cache_info()
                                callAt(recvIdx, argc, nullptr, false);
                                handled = true;
                            } else if (recv.o()->type == OT::Module) {
                                Value* v = ((ObjModule*)recv.o())->d->find(Value::obj(name));
                                stack[recvIdx] = v ? *v : getAttr(recv, name);
                                callAt(recvIdx, argc, nullptr, false);
                                handled = true;
                            } else if (recv.o()->type == OT::Dict && !((ObjDict*)recv.o())->isSet) {
                                Value* v = !isDictMethod(name) ? ((ObjDict*)recv.o())->find(Value::obj(name)) : nullptr;
                                if (v) { stack[recvIdx] = *v; callAt(recvIdx, argc, nullptr, false); handled = true; }
                            }
                        }
                        if (!handled) {
                            bool found = false;
                            Value r;
                            { NativeScope ns(*this); ArgScope as(*this); r = invokeBuiltinMethod(recv, name, argc, &stack[recvIdx + 1], nullptr, found); }
                            if (!found) { stack[recvIdx] = getAttr(recv, name); callAt(recvIdx, argc, nullptr, false); }      // special methods, or AttributeError
                            else { sp = recvIdx; push(r); }
                        }
                        if (frames.size() > depth) RELOAD(); else slots = &stack[f->base];
                        break;
                    }
                    case OP_RETURN: {
                        Value r = pop();
                        if (f->binop && isNotImpl(r)) [[unlikely]] {      // inlined a.__op__(b) declined
                            static const char* sym[] = {"+", "-", "*", "/", "//", "%", "**", "@", "&", "|", "^", "<<", ">>"};
                            std::string m = std::string("unsupported operand type(s) for ") + sym[f->binop - 1] + ": '" +
                                            typeName(stack[f->base]) + "' and '" + typeName(stack[f->base + 1]) + "'";
                            SAVE();
                            fail("TypeError", m);
                        }
                        if (f->gen) { f->gen->done = true; f->gen->saved.clear(); f->gen->handlers.clear(); }       // r: StopIteration.value
                        closeUpvals(f->base);
                        if (f->init) r = stack[f->base];
                        size_t ret = f->ret;
                        if (jitOn && f->cl->fn->calls >= jitHeat && !f->cl->fn->entry && !f->cl->fn->callOff) jit::function(*this, *f, r);
                        size_t me = frames.size() - 1;
                        while (!handlers.empty() && handlers.back().frame >= me) handlers.pop_back();
                        if (prof) [[unlikely]] profLeave();
                        frames.pop_back();
                        sp = ret;
                        push(r);
                        if (frames.size() <= stopDepth) return;
                        RELOAD();
                        break;
                    }
                    case OP_CLOSURE: {
                        auto* fn = (ObjFunc*)(*consts)[arg & 0xFFFF].o();
                        int nd = (int)(arg >> 16);
                        ObjClosure* cl = alloc<ObjClosure>(fn);
                        cl->defaults.assign(&stack[sp - nd], &stack[sp]);
                        sp -= nd;
                        cl->owner = f->cl->owner;           // super() in a nested function
                        for (auto& u : fn->upvals) cl->up.push_back(u.local ? capture(f->base + u.index) : f->cl->up[u.index]);
                        push(Value::obj(cl));
                        break;
                    }
                    case OP_BUILD_LIST: case OP_BUILD_TUPLE: {
                        ObjList* l = list();
                        l->tuple = opOf(w) == OP_BUILD_TUPLE;
                        l->v.assign(&stack[sp - arg], &stack[sp]);
                        sp -= arg;
                        push(Value::obj(l));
                        break;
                    }
                    case OP_BUILD_DICT: {
                        SAVE();
                        ObjDict* d = dict();
                        NativeScope ns(*this);
                        if (arg) d->reserve(arg);
                        for (uint32_t i = 0; i < arg; i++) d->set(stack[sp - 2 * arg + 2 * i], stack[sp - 2 * arg + 2 * i + 1]);
                        sp -= 2 * arg;
                        push(Value::obj(d));
                        break;
                    }
                    case OP_REVERSE: std::reverse(&stack[sp - arg], &stack[sp - 1] + 1); break;
                    case OP_UNPACK: {
                        SAVE();
                        Value v = pop();
                        Rooted<ValVec> items(*this);
                        if (v.isObj() && v.o()->type == OT::List) items = ((ObjList*)v.o())->v;
                        else {
                            Value it = iterate(v);
                            Value x;
                            push(it);
                            while (items.size() <= arg && iterNext((ObjIter*)it.o(), x)) items.push_back(x);
                            sp--;
                        }
                        if (items.size() != arg) fail("ValueError", (items.size() > arg ? "too many values to unpack (expected " + std::to_string(arg) : "not enough values to unpack (expected " + std::to_string(arg) + ", got " + std::to_string(items.size())) + ")");
                        for (size_t i = items.size(); i-- > 0;) push(items[i]);
                        break;
                    }
                    case OP_YIELD: case OP_YIELD_FROM: {
                        ObjGen* g = f->gen;
                        if (!g) { SAVE(); error("'yield' outside a running generator"); }
                        Value v;
                        if (opOf(w) == OP_YIELD_FROM) {
                            Value x;
                            SAVE();
                            if (!iterNext((ObjIter*)peek().o(), x)) {     // inner iterator finished: continue after yield from
                                RELOAD();
                                sp--;
                                push(x);                    // the inner generator's return value
                                break;
                            }
                            RELOAD();
                            v = x;
                            ip--;                                       // resume at this same instruction
                            g->inYieldFrom = true;
                            g->wrapped = false;
                        } else { v = pop(); g->inYieldFrom = false; g->wrapped = true; }
                        // suspend: save the frame's stack slice and its try-blocks, then return v to the caller
                        size_t me = frames.size() - 1;
                        g->saved.assign(stack.begin() + f->base, stack.begin() + sp);
                        g->ip = (uint32_t)(ip - f->cl->fn->code.data());
                        g->handlers.clear();
                        size_t firstH = handlers.size();
                        while (firstH > 0 && handlers[firstH - 1].frame >= me) firstH--;
                        for (size_t k = firstH; k < handlers.size(); k++) g->handlers.push_back({0, handlers[k].stack - f->base, handlers[k].target, handlers[k].exc});
                        handlers.resize(firstH);
                        for (ObjUpval* u = openUpvals; u && u->loc >= &stack[f->base]; u = u->nextOpen) g->ups.push_back({(uint32_t)(u->loc - &stack[f->base]), u});
                        closeUpvals(f->base);
                        size_t ret = f->ret;
                        if (prof) [[unlikely]] profLeave();
                        frames.pop_back();
                        sp = ret;
                        push(v);
                        if (frames.size() <= stopDepth) return;
                        RELOAD();
                        break;
                    }
                    case OP_PICK: push(stack[sp - 1 - arg]); break;
                    case OP_GET_ITER: { SAVE(); Value v = pop(); push(iterate(v)); break; }
                    case OP_FOR_ITER: {
                        uint32_t target = *ip++;
                        auto* it = (ObjIter*)slots[arg].o();
                        if (it->src.isObj() && it->src.o()->type == OT::Range) [[likely]] {
                            auto* r = (ObjRange*)it->src.o();
                            if (r->ints) [[likely]] {
                                const int64_t v = r->istart + it->i * r->istep;
                                if (r->istep > 0 ? v < r->istop : v > r->istop) { it->i++; push(Value::whole(v)); } else ip = f->cl->fn->code.data() + target;
                                break;
                            }
                            double v = r->start + (double)it->i * r->step;
                            if (r->step > 0 ? v < r->stop : v > r->stop) { it->i++; push(Value::num(v)); }
                            else ip = f->cl->fn->code.data() + target;
                            break;
                        }
                        if (it->src.isObj() && it->src.o()->type == OT::List) {
                            const auto& lv = ((ObjList*)it->src.o())->v;
                            if (it->i < (int64_t)lv.size()) push(lv[it->i++]);
                            else { it->i = INT64_MAX; ip = f->cl->fn->code.data() + target; }
                            break;
                        }
                        SAVE();
                        Value x;
                        if (iterNext(it, x)) push(x);
                        else ip = f->cl->fn->code.data() + target;
                        break;
                    }
                    case OP_BUILD_STRING: {
                        std::string s;
                        for (size_t i = sp - arg; i < sp; i++) {
                            const Value& part = stack[i];
                            if (part.isObj()) s += ((ObjStr*)part.o())->s;
                            else s += toStr(part);
                            if (s.size() > limits.maxString) { SAVE(); error("String is too long"); }
                        }
                        sp -= arg;
                        SAVE();
                        push(text(std::move(s)));
                        break;
                    }
                    case OP_FORMAT: {
                        SAVE();
                        Value v = pop();
                        // numbers, strings etc. without a format become text only in BUILD_STRING (no temporary strings)
                        if (arg == 0xFFFFFE) { Value val = pop(); push(text(formatSpec(*this, val, toStr(v)))); break; }       // format computed at run time
                        if (arg == 0xFFFFFF) push(!v.isObj() || (v.o()->type == OT::Str && !v.o()->sub) ? v : text(opClass(v) && opClass(v)->lookup(str("__format__")) ? formatSpec(*this, v, "") : toStr(v)));
                        else push(text(formatSpec(*this, v, KSTR(arg)->s)));
                        break;
                    }
                    case OP_CLASS: {
                        ObjStr* cn = KSTR(arg);
                        const size_t dot = cn->s.rfind('.');
                        auto* c = alloc<ObjClass>(dot == std::string::npos ? cn : str(cn->s.substr(dot + 1)));
                        if (dot != std::string::npos) c->qual = cn;
                        c->open = true;
                        if (!objectClass && KSTR(arg)->s == "BaseException") c->flags = ObjClass::F_EXC;
                        push(Value::obj(c));
                        Value* mn = G->find(strv("__name__"));
                        if (mn && mn->isObj() && mn->o()->type == OT::Str) c->module = (ObjStr*)mn->o();
                        break;
                    }
                    case OP_CLASS_END: {
                        SAVE();
                        if (gcPending) safePoint();
                        Value kwargs = pop();
                        auto* c = (ObjClass*)peek().o();
                        c->open = false;
                        if (kwargs.isObj()) {
                            roots.push_back(kwargs);
                            auto* d = (ObjDict*)kwargs.o();
                            pickMeta(c, d);
                            roots.pop_back();
                        }
                        {
                            NativeScope ns(*this);
                            Value r = finishClass(c, kwargs);
                            peek() = r;
                        }
                        RELOAD();
                        break;
                    }
                    case OP_SET_ANNOT: { Value fnv = stack[sp - 2]; if (fnv.isObj() && fnv.o()->type == OT::Closure) ((ObjClosure*)fnv.o())->annot = stack[sp - 1].o(); sp--; break; }
                    case OP_SET_OWNER: if (peek().isObj() && peek().o()->type == OT::Closure) ((ObjClosure*)peek().o())->owner = (ObjClass*)slots[arg].o(); break;
                    case OP_DEL_ATTR: {
                        SAVE();
                        Value o = pop();
                        if (o.isObj() && o.o()->type == OT::Class && ((ObjClass*)o.o())->scope) {
                            NativeScope scope(*this);
                            if (!contains(((ObjClass*)o.o())->ns, (*consts)[arg])) fail("NameError", "name '" + KSTR(arg)->s + "' is not defined");
                            delIndex(((ObjClass*)o.o())->ns, (*consts)[arg]);
                            RELOAD();
                            break;
                        }
                        delAttr(o, KSTR(arg));
                        if (o.isObj() && o.o()->type == OT::Class && !((ObjClass*)o.o())->ns.isNil()) delIndex(((ObjClass*)o.o())->ns, (*consts)[arg]);
                        break;
                    }
                    case OP_CLASS_PREP: {
                        SAVE();
                        {
                            NativeScope scope(*this);
                            prepareClass((ObjClass*)peek(1).o(), peek());
                        }
                        sp -= 2;
                        RELOAD();
                        break;
                    }
                    case OP_CLASS_NAME: {
                        SAVE();
                        auto* c = (ObjClass*)peek().o();
                        const Value key = (*consts)[arg];
                        if (!c->ns.isNil()) {
                            NativeScope scope(*this);
                            if (c->ns.isObj() && c->ns.o()->type == OT::Dict && !c->ns.o()->sub) { if (Value* v = ((ObjDict*)c->ns.o())->find(key)) { peek() = *v; break; } }
                            else {                      // a mapping: __missing__ may answer
                                Attempt attempt(*this);
                                try { Value v = getIndex(c->ns, key); RELOAD(); peek() = v; break; }
                                catch (VxError& e) { if (!errorIs(e, "KeyError")) throw; attempt.undo(); RELOAD(); }
                            }
                        } else if (auto it = c->methods.find(KSTR(arg)); it != c->methods.end()) { peek() = it->second; break; }
                        Value* v = G->find(key);
                        if (!v && G != globals) v = globals->find(key);
                        if (!v) v = lazyGlobal(KSTR(arg));
                        if (!v && KSTR(arg)->s == "__module__" && c->module) { peek() = Value::obj(c->module); break; }
                        if (!v && KSTR(arg)->s == "__qualname__") { peek() = Value::obj(c->qualname()); break; }
                        if (v && KSTR(arg)->s == "locals") {         // the names of the class body so far
                            if (!c->ns.isNil()) { peek() = Value::obj(holding("locals", c->ns, [m = c->ns](VM&, int, Value*, const KwArgs*) { return m; })); break; }
                            peek() = Value::obj(holding("locals", Value::obj(c), [c](VM& vm, int, Value*, const KwArgs*) {
                                ObjDict* d = vm.dict();
                                for (auto* n : c->order) if (auto it = c->methods.find(n); it != c->methods.end()) d->set(Value::obj(n), it->second);
                                return Value::obj(d);
                            }));
                            break;
                        }
                        if (!v) fail("NameError", "name '" + KSTR(arg)->s + "' is not defined");
                        peek() = *v;
                        RELOAD();
                        break;
                    }
                    case OP_UNPACK_EX: {
                        SAVE();
                        const size_t before = arg & 0xFFF, after = arg >> 12;
                        Value v = pop();
                        roots.push_back(v);
                        ObjList* rest = list();
                        roots.push_back(Value::obj(rest));
                        Rooted<ValVec> items(*this);
                        if (v.isObj() && v.o()->type == OT::List) items = ((ObjList*)v.o())->v;
                        else {
                            NativeScope ns(*this);
                            Value it = iterate(v);
                            Value x;
                            while (iterNext((ObjIter*)it.o(), x)) { items.push_back(x); if (items.size() > limits.maxCollection) error("Too many items"); }
                        }
                        roots.pop_back(); roots.pop_back();
                        if (items.size() < before + after) fail("ValueError", "not enough values to unpack (expected at least " + std::to_string(before + after) + ", got " + std::to_string(items.size()) + ")");
                        for (size_t i = items.size(); i-- > items.size() - after;) push(items[i]);
                        rest->v.assign(items.begin() + before, items.end() - after);
                        push(Value::obj(rest));
                        for (size_t i = before; i-- > 0;) push(items[i]);
                        break;
                    }
                    case OP_LIST_PUSH: {
                        Value v = pop();
                        auto* l = (ObjList*)peek().o();
                        if (l->v.size() >= limits.maxCollection) { SAVE(); error("List is too large"); }
                        l->v.push_back(v);
                        break;
                    }
                    case OP_LIST_EXTEND: {
                        SAVE();
                        Value src = peek();
                        auto* l = (ObjList*)peek(1).o();
                        if (src.isObj() && src.o()->type == OT::List) { auto& sv = ((ObjList*)src.o())->v; if (l->v.size() + sv.size() > limits.maxCollection) error("List is too large"); l->v.insert(l->v.end(), sv.begin(), sv.end()); }
                        else {
                            Value it = iterate(src);
                            push(it);
                            Value x;
                            while (iterNext((ObjIter*)it.o(), x)) { l->v.push_back(x); if (l->v.size() > limits.maxCollection) error("List is too large"); }
                            sp--;
                        }
                        sp--;
                        break;
                    }
                    case OP_TO_TUPLE: ((ObjList*)peek().o())->tuple = true; break;
                    case OP_TO_SET: {
                        SAVE();
                        ObjDict* d = dict(); d->isSet = true;
                        NativeScope ns(*this);
                        for (auto& x : ((ObjList*)peek().o())->v) d->set(x, Value::nil());
                        peek() = Value::obj(d);
                        break;
                    }
                    case OP_DICT_PUT: { SAVE(); Value v = peek(), k = peek(1); ((ObjDict*)peek(2).o())->set(k, v); sp -= 2; break; }
                    case OP_DICT_MERGE: {
                        SAVE();
                        Value src = peek();
                        auto* d = (ObjDict*)peek(1).o();
                        if (src.isObj() && src.o()->type == OT::Inst) {        // any mapping: keys() and [key]
                            src = callValue(global("dict"), 1, &src);
                            peek() = src;
                        }
                        if (!src.isObj() || src.o()->type != OT::Dict || ((ObjDict*)src.o())->isSet) fail("TypeError", std::string("'") + typeName(src) + "' object is not a mapping");
                        auto* s = (ObjDict*)src.o();
                        for (size_t i = 0; i < s->size(); i++) {
                            Value k = s->keys()[i], v = s->vals()[i];
                            if (arg == 1 && d->find(k)) fail("TypeError", "got multiple values for keyword argument '" + toStr(k) + "'");
                            d->set(k, v);
                        }
                        sp--;
                        break;
                    }
                    case OP_CONVERT: {
                        SAVE();
                        Value v = peek();
                        std::string s = toStr(v, arg != 2);
                        peek() = text(arg == 3 ? asciiRepr(s) : s);
                        break;
                    }
                    case OP_INHERIT: {
                        SAVE();
                        Value base = pop();
                        auto* c = (ObjClass*)peek().o();
                        NativeScope ns(*this);
                        if (c->ns.isNil()) { ObjList* l = list(); l->tuple = true; c->ns = Value::obj(l); }       // the bases as they were written
                        auto* written = (ObjList*)c->ns.o();
                        if (arg & 1) {               // class X(*bases)
                            Value it = iterate(base), x;
                            roots.push_back(it);
                            while (iterNext((ObjIter*)it.o(), x)) written->v.push_back(x);
                        } else written->v.push_back(base);
                        if (arg & 2) { c->ns = Value::nil(); roots.push_back(Value::obj(written)); inheritAll(c, written); }
                        RELOAD();
                        break;
                    }
                    case OP_METHOD: {
                        Value v = pop();
                        auto* c = (ObjClass*)peek().o();
                        if (c->scope) { SAVE(); { NativeScope scope(*this); setIndex(c->ns, (*consts)[arg], v); } RELOAD(); break; }
                        if (v.isObj() && v.o()->type == OT::Closure && !((ObjClosure*)v.o())->owner) ((ObjClosure*)v.o())->owner = c;
                        if (gcPending) { push(v); safePoint(); sp--; }
                        SAVE();
                        storeMember(*this, c, KSTR(arg), v);
                        if (!c->ns.isNil()) { NativeScope scope(*this); setIndex(c->ns, (*consts)[arg], v); }
                        break;
                    }
                    case OP_GET_SUPER: {
                        SAVE();
                        Value self = pop();
                        if (KSTR(arg)->s.empty()) { push(f->cl->owner ? Value::obj(f->cl->owner) : Value::nil()); break; }       // __class__
                        push(superAttr(self, f->cl->owner, KSTR(arg)));
                        break;
                    }
                    case OP_TRY_BEGIN: handlers.push_back({frames.size() - 1, sp, arg, curExc}); break;
                    case OP_TRY_END: if (!handlers.empty()) handlers.pop_back(); break;
                    case OP_RAISE: {
                        SAVE();
                        budget(16);
                        if (arg == 2) {                         // raise X from Y
                            Value v = peek(1);
                            v = exceptionOf(v);
                            peek(1) = v;
                            Value c = peek();
                            if (c.isObj() && c.o()->type == OT::Class) { c = callValue(c, 0, nullptr); peek() = c; }
                            if (!c.isNil() && !(c.isObj() && c.o()->type == OT::Inst && ((ObjInst*)c.o())->cls->isSubclassOf(errClasses["BaseException"]))) fail("TypeError", "exception causes must derive from BaseException");
                            if (v.isObj() && v.o()->type == OT::Inst) {
                                ((ObjInst*)v.o())->fields[str("__cause__")] = c;
                                ((ObjInst*)v.o())->fields[str("__suppress_context__")] = Value::boolean(true);
                            }
                            sp--;
                        }
                        Value v = arg == 1 ? curExc : pop();
                        if (arg == 1 && v.isNil()) fail("RuntimeError", "No active exception to reraise");
                        bareRaise = arg == 1 || arg == 3;           // the traceback already has this frame
                        v = exceptionOf(v);
                        // as throwValue(), without the detour through C++ when the handler is near
                        VxError e(((ObjInst*)v.o())->cls->name->s, 0, ((ObjInst*)v.o())->cls->name->s);
                        e.payload = v;
                        e.pending = true;
                        if (!handle(e)) throw e;
                        RELOAD();
                        ip = f->cl->fn->code.data() + target;
                        break;
                    }
                    case OP_EXC_SAVE: slots[arg] = prevExc; prevExc = Value::nil(); break;
                    case OP_EXC_RESTORE: curExc = slots[arg]; if (curExc.isNil()) curExc = Value::nil(); break;
                    case OP_UNSET:
                        if (slots[arg].isUnset()) { SAVE(); unbound(f->cl->fn, arg); }
                        slots[arg] = Value::unset();
                        break;
                    case OP_UNSET_UP: *f->cl->up[arg]->loc = Value::unset(); break;
                    case OP_DEL_GLOBAL: {
                        const Value& key = (*consts)[arg & 0x7FFFFF];
                        if (!G->erase(key) && !(arg & 0x800000)) { SAVE(); fail("NameError", "name '" + ((ObjStr*)key.o())->s + "' is not defined"); }
                        break;
                    }
                    case OP_AWAIT: {
                        SAVE();
                        Value v = peek(), it;
                        if (v.isObj() && v.o()->type == OT::Gen && ((ObjGen*)v.o())->cl->fn->async == ObjFunc::Coroutine) {
                            if (((ObjGen*)v.o())->done) fail("RuntimeError", "cannot reuse already awaited coroutine");
                            it = Value::obj(alloc<ObjIter>(v));
                        } else if (v.isObj() && v.o()->type == OT::Lazy && ((ObjLazy*)v.o())->kind == ObjLazy::AGen) it = Value::obj(alloc<ObjIter>(v));
                        else {
                            bool done = false;
                            NativeScope ns(*this);
                            Value r = instanceOp(v, "__await__", Value::nil(), done);
                            if (!done) fail("TypeError", std::string("'") + (v.isNil() ? "NoneType" : typeName(v)) + "' object can't be awaited");
                            it = r.isObj() && r.o()->type == OT::Gen && ((ObjGen*)r.o())->cl->fn->async == ObjFunc::Coroutine ? Value::obj(alloc<ObjIter>(r)) : iterate(r);
                            RELOAD();
                        }
                        peek() = it;
                        break;
                    }
                    case OP_IMPORT_FROM: {
                        SAVE();
                        Value r;
                        { NativeScope ns(*this); r = importFrom(peek(), KSTR(arg)); }
                        RELOAD();
                        push(r);
                        break;
                    }
                    case OP_EXC_MATCH: {
                        Value type = pop(), exc = pop();
                        auto isA = [&](Value t) {
                            if (!t.isObj() || t.o()->type != OT::Class) { SAVE(); fail("TypeError", "except: expected an exception class"); }
                            if (!exc.isObj() || exc.o()->type != OT::Inst) return false;
                            return ((ObjInst*)exc.o())->cls->isSubclassOf((ObjClass*)t.o());
                        };
                        bool m = false;
                        if (type.isObj() && type.o()->type == OT::List) { for (auto& t : ((ObjList*)type.o())->v) if (isA(t)) { m = true; break; } }
                        else m = isA(type);
                        push(Value::boolean(m));
                        break;
                    }
                    case OP_BNOT: {
                        SAVE();
                        Value a = pop();
                        if (opClass(a)) {
                            bool done = false;
                            Value r = instanceOp(a, "__invert__", Value::nil(), done);
                            if (!done && a.isObj() && a.o()->type == OT::NumBox) r = binary(B_SUB, binary(B_MUL, unbox(a), Value::num(-1)), Value::num(1));
                            else if (!done) fail("TypeError", std::string("bad operand type for unary ~: '") + typeName(a) + "'");
                            push(r);
                            break;
                        }
                        if (isIntLike(a) && a.isObj()) { push(binary(B_SUB, binary(B_MUL, a, Value::num(-1)), Value::num(1))); break; }
                        push(Value::num((double)~intArg(a, "~")));
                        break;
                    }
                    case OP_BUILD_SET: {
                        SAVE();
                        ObjDict* d = dict(); d->isSet = true;
                        NativeScope ns(*this);
                        for (uint32_t i = 0; i < arg; i++) {
                            Value k = stack[sp - arg + i];
                            if (k.isObj() && (k.o()->type == OT::List && !((ObjList*)k.o())->tuple)) fail("TypeError", "A list cannot be a set element (use a tuple)");
                            d->set(k, Value::nil());
                        }
                        sp -= arg;
                        push(Value::obj(d));
                        break;
                    }
                    case OP_CALL_EX: {
                        SAVE();
                        if (gcPending) safePoint();
                        Value starKw = pop(), named = pop(), star = pop(), pos = pop();
                        size_t callee = sp - 1;
                        Rooted<ValVec> args(*this, ((ObjList*)pos.o())->v);
                        if (!star.isNil()) {
                            if (star.isObj() && star.o()->type == OT::List) { auto& v = ((ObjList*)star.o())->v; args.insert(args.end(), v.begin(), v.end()); }
                            else { Value it = iterate(star); push(it); Value x; while (iterNext((ObjIter*)it.o(), x)) { args.push_back(x); if (args.size() > 10000) error("*args: too many arguments"); } sp--; }
                        }
                        if (args.size() > 10000) error("*args: too many arguments");
                        Rooted<KwArgs> kw(*this);
                        auto addKw = [&](Value d) {
                            if (!d.isObj() || d.o()->type != OT::Dict || ((ObjDict*)d.o())->isSet) fail("TypeError", "**: expected a dict");
                            auto* dd = (ObjDict*)d.o();
                            for (size_t i = 0; i < dd->size(); i++) {
                                if (!dd->keys()[i].isObj() || dd->keys()[i].o()->type != OT::Str) fail("TypeError", "**: keywords must be strings");
                                for (auto& [k, v] : kw) if (k->s == (vx::arg<ObjStr>(dd->keys()[i]))->s) fail("TypeError", "Duplicate argument '" + k->s + "'");
                                kw.push_back({intern(vx::arg<ObjStr>(dd->keys()[i])), dd->vals()[i]});
                            }
                        };
                        // the GC never runs between popping and the call (alloc only requests it)
                        addKw(named);
                        if (!starKw.isNil()) addKw(starKw);
                        sp = callee + 1;
                        if (callee + 1 + args.size() + 64 >= STACK_MAX) fail("RecursionError", "Stack overflow");
                        for (auto& v : args) stack[sp++] = v;
                        size_t depth = frames.size();
                        callAt(callee, (int)args.size(), kw.empty() ? nullptr : &kw, false);
                        if (frames.size() > depth) RELOAD(); else slots = &stack[f->base];
                        break;
                    }
                    case OP_IMPORT: {
                        if (KSTR(arg)->s[0] != '.') if (Value* m = modules->find((*consts)[arg])) { push(*m); break; }
                        SAVE();
                        Value mod;
                        { NativeScope ns(*this); mod = KSTR(arg)->s[0] == '.' ? importRelative(KSTR(arg)->s, G) : importModule(KSTR(arg)); }
                        RELOAD();
                        push(mod);
                        break;
                    }
                    case OP_IMPORT_STAR: {
                        Value m = pop();
                        auto* d = moduleDict(m);
                        if (!d) {
                            SAVE();
                            NativeScope ns(*this);
                            if (!policy.ffi) fail("TypeError", "import * works only for modules");
                            const Value names = callValue(getAttr(importModule(str("cpython")), str("_star")), 1, &m);        // a module of CPython
                            for (Value n : Rooted<ValVec>(*this, ((ObjList*)names.o())->v)) { Value v = importFrom(m, (ObjStr*)n.o()); G->set(n, v); }
                            RELOAD();
                            break;
                        }
                        if (Value* all = d->find(strv("__all__")); all && all->isObj() && all->o()->type == OT::List) {
                            SAVE();
                            NativeScope ns(*this);
                            for (Value n : Rooted<ValVec>(*this, ((ObjList*)all->o())->v)) { if (!n.isObj() || n.o()->type != OT::Str) fail("TypeError", "__all__ must hold strings"); Value v = importFrom(m, intern((ObjStr*)n.o())); G->set(Value::obj(intern((ObjStr*)n.o())), v); }
                            RELOAD();
                            break;
                        }
                        for (size_t i = 0; i < d->size(); i++) {
                            if (d->keys()[i].isObj() && (vx::arg<ObjStr>(d->keys()[i]))->s.rfind("_", 0) == 0) continue;   // private names stay private
                            G->set(d->keys()[i], d->vals()[i]);
                        }
                        break;
                    }
                    case OP_LIST_APPEND: {
                        Value v = pop();
                        auto* l = (ObjList*)slots[arg].o();
                        if (l->v.size() >= limits.maxCollection) { SAVE(); error("List is too large"); }
                        l->v.push_back(v);
                        break;
                    }
                    case OP_SET_SLICE: {
                        SAVE();
                        Value st = arg ? pop() : Value::nil();
                        Value hi = pop(), lo = pop(), o = pop(), v = pop();
                        if (o.isObj() && opClass(o)) {
                            NativeScope ns(*this);
                            Value args[3] = {lo, hi, st};
                            setIndex(o, callValue(Value::obj(sliceClass), 3, args), v);
                            RELOAD();
                            break;
                        }
                        setSlice(o, lo, hi, st, v);
                        break;
                    }
                    case OP_DICT_SET: { SAVE(); Value v = peek(), k = peek(1); auto* d = (ObjDict*)slots[arg].o(); if (d->size() >= limits.maxCollection) error("Dict is too large"); d->set(k, v); sp -= 2; break; }
                    default: SAVE(); error("Unknown instruction");
                }
            }
#define FAILED(e) { \
            int line = e.line ? e.line : currentLine(); \
            if (handle(e)) { RELOAD(); ip = f->cl->fn->code.data() + target; continue; } \
            VxError up(e.what(), line, e.kind); \
            up.pending = e.pending; \
            up.payload = e.payload; \
            up.fatal = e.fatal; \
            noteTrace(e, stopDepth); \
            up.trace = std::move(e.trace); \
            up.traceLo = e.traceLo; \
            throw up; \
        }
        } catch (VxError& e) FAILED(e)
        catch (std::bad_alloc&) { VxError e("Out of memory"); e.fatal = true; FAILED(e) }
        // a mistake in a built-in function must not end the program that VX is a part of
        catch (std::exception& x) { VxError e(std::string("internal error in a built-in function: ") + x.what(), 0, "SystemError"); FAILED(e) }
#undef FAILED
    }
#undef RELOAD
#undef SAVE
#undef KSTR
}

}  // namespace vx
