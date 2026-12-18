// The VX virtual machine: bytecode execution, objects, garbage collection.
#include <charconv>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "ops.h"
#include "vx.h"

namespace vx {

// ====================================================================== values

[[noreturn]] void ObjDict::changedDuringLookup() { throw VxError("dictionary changed during key comparison", 0, "RuntimeError"); }

/** Hash of an instance used as a dict key / set item, like Python: the first class in the MRO that defines __hash__ or
 *  __eq__ decides. __eq__ without __hash__ makes the instance unhashable; neither → identity. */
static size_t instHash(ObjInst* in, bool cached) {
    if (cached && in->hcache) return in->hcache;
    VM* vm = in->cls->vm;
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
    if (in->cls->mro.empty()) look(in->cls);
    else for (ObjClass* c : in->cls->mro) if (look(c)) break;
    if (eq || (m && m->isNil())) throw VxError("unhashable type: '" + in->cls->name->s + "'", 0, "TypeError");
    if (!m) return std::hash<void*>()(in);
    VM::NativeScope ns(*vm);                    // no GC: the caller may hold values that are not on the stack
    Value self = Value::obj(in);
    Value r = vm->callValue(*m, 1, &self);
    if (!isIntLike(r)) throw VxError("__hash__ method should return an integer", 0, "TypeError");
    size_t h = r.isNum() && r.n == vm->lastHash ? vm->lastKeyHash : ValueHash()(r);
    in->hcache = h ? h : 1;
    return in->hcache;
}

static size_t hashDepth(const Value& v, int depth, bool cached);
size_t ValueHash::operator()(const Value& v) const { return hashDepth(v, 0, false); }
size_t cachedHash(const Value& v) { return hashDepth(v, 0, true); }
static size_t hashDepth(const Value& v, int depth, bool cached) {
    switch (v.t) {
        case VT::Nil: return 0x9e3779b9;
        case VT::Bool: return std::hash<double>()(v.b ? 1.0 : 0.0);      // True == 1: the same key
        case VT::Num: { double d = v.n == 0 ? 0.0 : v.n; return std::hash<double>()(d); }
        case VT::Obj:
            if (v.o->type == OT::Str) return ((ObjStr*)v.o)->getHash();
            if (v.o->type == OT::Bytes) return std::hash<std::string>()(((ObjBytes*)v.o)->data) ^ 0x5bd1e995;
            if (v.o->type == OT::BigInt) return bigHash(v);
            if (v.o->type == OT::List && ((ObjList*)v.o)->tuple) {
                size_t h = 17;
                if (depth > 32) return h;           // deeper levels do not take part in the hash (no endless recursion)
                for (auto& x : ((ObjList*)v.o)->v) h = h * 31 + hashDepth(x, depth + 1, cached);
                return h;
            }
            if (v.o->type == OT::Inst) return instHash((ObjInst*)v.o, cached);
            if (v.o->type == OT::List) throw VxError("unhashable type: 'list'", 0, "TypeError");
            if (v.o->type == OT::Dict) {
                auto* d = (ObjDict*)v.o;
                if (!d->isSet || !d->frozen) throw VxError(d->isSet ? "unhashable type: 'set'" : "unhashable type: 'dict'", 0, "TypeError");
                size_t h = 0x3c6ef372;
                if (depth > 32) return h;
                for (auto& x : d->keys) h += ObjDict::mix(hashDepth(x, depth + 1, cached));      // independent of order
                return h;
            }
            return std::hash<void*>()(v.o);
    }
    return 0;
}

static bool eqDepth(const Value& a, const Value& b, int depth);
bool ValueEq::operator()(const Value& a, const Value& b) const { return eqDepth(a, b, 0); }
static bool eqDepth(const Value& a, const Value& b, int depth) {
    if (a.t != b.t) {
        if (a.t == VT::Num && b.t == VT::Bool) return a.n == (b.b ? 1.0 : 0.0);
        if (a.t == VT::Bool && b.t == VT::Num) return b.n == (a.b ? 1.0 : 0.0);
        if (a.t != VT::Obj && b.t != VT::Obj) return false;
        const Value& o = a.t == VT::Obj ? a : b;
        if (o.o->type != OT::Inst) return false;
    }
    if ((a.isObj() && a.o->type == OT::Inst) || (b.isObj() && b.o->type == OT::Inst)) {
        if (a.isObj() && b.isObj() && a.o == b.o) return true;
        // keys are equal when the hashes are equal and a == b (the hashes are already known here)
        if (hashDepth(a, 0, true) != hashDepth(b, 0, true)) return false;
        VM* vm = ((ObjInst*)(a.isObj() && a.o->type == OT::Inst ? a.o : b.o))->cls->vm;
        VM::NativeScope ns(*vm);
        return vm->equal(a, b);
    }
    switch (a.t) {
        case VT::Nil: return true;
        case VT::Bool: return a.b == b.b;
        case VT::Num: return a.n == b.n;
        case VT::Obj:
            if (a.o == b.o) return true;
            if (a.o->type == OT::Str && b.o->type == OT::Str) return !((ObjStr*)a.o)->interned && ((ObjStr*)a.o)->s == ((ObjStr*)b.o)->s;
            if (a.o->type == OT::Bytes && b.o->type == OT::Bytes) return ((ObjBytes*)a.o)->data == ((ObjBytes*)b.o)->data;
            if (a.o->type == OT::BigInt && b.o->type == OT::BigInt) { auto *x = (ObjBigInt*)a.o, *y = (ObjBigInt*)b.o; return x->neg == y->neg && x->mag == y->mag; }
            if (a.o->type == OT::List && b.o->type == OT::List && ((ObjList*)a.o)->tuple && ((ObjList*)b.o)->tuple) {
                auto& x = ((ObjList*)a.o)->v; auto& y = ((ObjList*)b.o)->v;
                if (x.size() != y.size()) return false;
                if (depth > 200) throw VxError("Tuple key nested too deeply");
                for (size_t i = 0; i < x.size(); i++) if (!eqDepth(x[i], y[i], depth + 1)) return false;
                return true;
            }
            if (a.o->type == OT::Dict && b.o->type == OT::Dict && ((ObjDict*)a.o)->isSet && ((ObjDict*)b.o)->isSet && ((ObjDict*)a.o)->frozen && ((ObjDict*)b.o)->frozen) {
                auto *x = (ObjDict*)a.o, *y = (ObjDict*)b.o;
                if (x->keys.size() != y->keys.size()) return false;
                for (auto& k : x->keys) if (!y->find(k)) return false;
                return true;
            }
            return false;   // strings are interned: equal strings are the same object
    }
    return false;
}

int64_t ObjRange::size() const {
    if (step > 0) return stop > start ? (int64_t)std::ceil((stop - start) / step) : 0;
    return start > stop ? (int64_t)std::ceil((start - stop) / -step) : 0;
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
    for (int prec = 12; prec <= 17; prec++) {
        snprintf(b, sizeof b, "%.*g", prec, d);
        if (std::strtod(b, nullptr) == d) break;
    }
    return b;
}

// ====================================================================== VM

VM::VM() {
    stack.resize(STACK_MAX);
    frames.reserve(1100);      // no reallocation: pointers to frames stay valid
    handlers.reserve(256);
    globals = new ObjDict();
    modules = new ObjDict();
    // globals and modules are not on the object list: they live as long as the VM
    s_init = str("__init__");
    s_str = str("__str__");
    s_len = str("__len__");
    builtins();

}

VM::~VM() {
    for (auto& f : onDestroy) f();
    Obj* o = objects;
    while (o) { Obj* n = o->next; freeObj(o); o = n; }
    delete globals;
    delete modules;
    for (void* c : poolChunks) ::operator delete(c);
}


void VM::stackOverflow() { error("Stack overflow"); }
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
        void* p = ::operator new(n);
        poolBytes += n;
        return p;
    }
    size_t c = (n + POOL_GRAN - 1) / POOL_GRAN;
    FreeNode*& head = freeLists[c];
    if (!head) {
        // a new 256 KB chunk cut into blocks of this class (16-byte steps → 16-byte alignment)
        constexpr size_t CHUNK = 256 * 1024;
        if (poolBytes + CHUNK > limits.maxPoolBytes) outOfMemory();
        char* mem = (char*)::operator new(CHUNK);
        try { poolChunks.push_back(mem); } catch (...) { ::operator delete(mem); throw; }
        poolBytes += CHUNK;
        size_t sz = c * POOL_GRAN;
        for (size_t off = 0; off + sz <= CHUNK; off += sz) { auto* f = (FreeNode*)(mem + off); f->next = head; head = f; }
    }
    FreeNode* r = head;
    head = r->next;
    cls = (uint8_t)c;
    return r;
}

void VM::poolFree(void* p, uint8_t c, size_t big) {
    if (!c) { ::operator delete(p); poolBytes -= std::min(poolBytes, big); return; }
    auto* f = (FreeNode*)p;
    f->next = freeLists[c];
    freeLists[c] = f;
}

void VM::freeObj(Obj* o) {
    uint8_t c = o->pool;
    size_t big = o->bigSize;
    o->~Obj();
    if (!c) { ::operator delete((void*)o); poolBytes -= std::min(poolBytes, big); return; }
    auto* f = (FreeNode*)(void*)o;
    f->next = freeLists[c];
    freeLists[c] = f;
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

ObjList* VM::list() { return alloc<ObjList>(); }
ObjDict* VM::dict() { return alloc<ObjDict>(); }

ObjDict* VM::module(const std::string& name) {
    Value k = strv(name);
    if (Value* v = modules->find(k)) return (ObjDict*)v->o;
    ObjDict* d = dict();
    modules->set(k, Value::obj(d));
    return d;
}

void VM::error(const std::string& m) { throw VxError(m, 0); }
void VM::fail(const char* kind, const std::string& m) { throw VxError(m, 0, kind); }

void VM::failKey(Value key, const std::string& m) {
    if (!errClasses.count("KeyError")) fail("KeyError", m);
    roots.push_back(key);
    Value v = makeError("KeyError", m);
    roots.push_back(v);
    ObjList* args = list(); args->tuple = true; args->v.push_back(key);
    ((ObjInst*)v.o)->fields[str("args")] = Value::obj(args);
    roots.pop_back();
    roots.pop_back();
    throwValue(v);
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
    ObjList* args = list(); args->tuple = true; args->v.push_back(m);
    in->fields[str("args")] = Value::obj(args);
    roots.pop_back();
    return v;
}

static ObjClass* errorBase(VM& vm, ObjClass* c) {
    auto it = vm.errClasses.find("Error");
    if (it == vm.errClasses.end()) return nullptr;
    if (c && c->isSubclassOf(it->second)) return c;
    return nullptr;
}

void VM::throwValue(Value v) {
    if (v.isObj() && v.o->type == OT::Class) v = callValue(v, 0, nullptr);      // raise ValueError
    if (!(v.isObj() && v.o->type == OT::Inst)) v = makeError("Error", toStr(v)); // raise "text"
    roots.push_back(v);
    auto* in = (ObjInst*)v.o;
    std::string msg = toStr(v);
    std::string cls = in->cls->name->s;
    roots.pop_back();
    VxError e(cls == "Error" || !errorBase(*this, in->cls) ? msg : (msg.empty() ? cls : cls + ": " + msg), 0, cls);
    e.payload = v;
    throw e;
}

int VM::currentLine() {
    if (frames.empty()) return 0;
    auto& f = frames.back();
    size_t at = f.ip - f.cl->fn->code.data();
    if (at > 0) at--;
    return at < f.cl->fn->lines.size() ? f.cl->fn->lines[at] : 0;
}

// ---------------------------------------------------------------------- GC

void VM::mark(Value v) { if (v.isObj()) markObj(v.o); }

void VM::markObj(Obj* root) {
    if (!root || root->marked) return;
    std::vector<Obj*> work{root};
    root->marked = true;
    auto push = [&](Obj* o) { if (o && !o->marked) { o->marked = true; work.push_back(o); } };
    auto pv = [&](const Value& v) { if (v.isObj()) push(v.o); };
    while (!work.empty()) {
        Obj* o = work.back();
        work.pop_back();
        switch (o->type) {
            case OT::Str: case OT::Bytes: case OT::BigInt: break;
            case OT::List: for (auto& x : ((ObjList*)o)->v) pv(x); break;
            case OT::Dict: { auto* d = (ObjDict*)o; for (auto& x : d->keys) pv(x); for (auto& x : d->vals) pv(x); break; }
            case OT::Func: { auto* f = (ObjFunc*)o; for (auto& x : f->consts) pv(x); for (auto* n : f->paramNames) push(n); if (f->globals) push(f->globals); push(f->doc); break; }
            case OT::Closure: {
                auto* c = (ObjClosure*)o;
                push(c->fn); push(c->owner); push(c->attrs);
                for (auto* u : c->up) push(u);
                for (auto& x : c->defaults) pv(x);
                break;
            }
            case OT::Upval: pv(((ObjUpval*)o)->closed); pv(*((ObjUpval*)o)->loc); break;
            case OT::Native: pv(((ObjNative*)o)->self); break;
            case OT::Desc: { auto* d = (ObjDesc*)o; pv(d->fn); pv(d->setter); break; }
            case OT::Lazy: { auto* z = (ObjLazy*)o; pv(z->fn); for (auto& x : z->its) pv(x); break; }
            case OT::Class: { auto* c = (ObjClass*)o; push(c->name); push(c->base); push(c->meta); push(c->module); for (auto* b : c->bases) push(b); for (auto& kv : c->methods) { push(kv.first); pv(kv.second); } break; }
            case OT::Inst: { auto* i = (ObjInst*)o; push(i->cls); for (auto& kv : i->fields) { push(kv.first); pv(kv.second); } break; }
            case OT::Bound: pv(((ObjBound*)o)->self); pv(((ObjBound*)o)->method); break;
            case OT::Range: break;
            case OT::Iter: pv(((ObjIter*)o)->src); break;
            case OT::Gen: { auto* g = (ObjGen*)o; push(g->cl); for (auto& x : g->saved) pv(x); for (auto& u : g->ups) push(u.second); pv(g->retval); break; }
            case OT::Vec: break;
        }
    }
}

void VM::gc() {
    for (size_t i = 0; i < sp; i++) mark(stack[i]);
    for (auto& f : frames) markObj(f.cl);
    for (auto& k : globals->keys) mark(k);
    for (auto& v : globals->vals) mark(v);
    for (auto& k : modules->keys) mark(k);
    for (auto& v : modules->vals) mark(v);
    for (auto& v : roots) mark(v);
    mark(curExc);
    mark(genThrow);
    mark(notImplemented);
    for (auto& [n, c] : errClasses) markObj(c);
    for (auto& [n, t] : typeObjs) markObj(t);
    markObj(objectClass);
    for (ObjUpval* u = openUpvals; u; u = u->nextOpen) markObj(u);
    markObj(s_init); markObj(s_str); markObj(s_len);
    for (ObjStr* s : binopNames) if (s) markObj(s);
    for (auto& [k, v] : nameCache) markObj(v);
    if (markHost) markHost(*this);
    // Weak string table
    {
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
    Obj** link = &objects;
    size_t live = 0, liveBytes = 0;
    while (*link) {
        Obj* o = *link;
        if (o->marked) {
            o->marked = false;
            link = &o->next;
            live++;
            if (o->type == OT::Str) liveBytes += ((ObjStr*)o)->s.size();
        } else { *link = o->next; freeObj(o); }
    }
    nobjects = live;
    nextGc = std::max<size_t>(50000, live * 2);
    strBytes = liveBytes;
    nextGcBytes = std::max<size_t>(32u << 20, liveBytes * 2);
    gcPending = false;
    if (liveBytes > limits.maxStringBytes) outOfMemory();
}

// ---------------------------------------------------------------------- helpers

const char* VM::typeName(Value v) {
    switch (v.t) {
        case VT::Nil: return "None";
        case VT::Bool: return "bool";
        case VT::Num: return !v.fl && v.n == std::floor(v.n) && std::fabs(v.n) < 9007199254740992.0 ? "int" : "float";
        case VT::Obj:
            switch (v.o->type) {
                case OT::Str: return "str";
                case OT::List: return ((ObjList*)v.o)->tuple ? "tuple" : "list";
                case OT::Dict: { auto* d = (ObjDict*)v.o; return d->isSet ? (d->frozen ? "frozenset" : "set") : d->frozen ? "mappingproxy" : "dict"; }
                case OT::Native: return ((ObjNative*)v.o)->isType ? "type" : "function";
                case OT::Closure: case OT::Bound: case OT::Func: return "function";
                case OT::Class: return "type";
                case OT::Inst: return ((ObjInst*)v.o)->cls->name->s.c_str();
                case OT::Range: return "range";
                case OT::Gen: return "generator";
                case OT::Bytes: return "bytes";
                case OT::BigInt: return "int";
                case OT::Lazy: { static const char* n[] = {"map", "filter", "zip", "enumerate"}; return n[((ObjLazy*)v.o)->kind]; }
                case OT::Desc: return ((ObjDesc*)v.o)->kind == ObjDesc::Property ? "property" : ((ObjDesc*)v.o)->kind == ObjDesc::Static ? "staticmethod" : "classmethod";
                case OT::Vec: return "Vec3";
                default: return "object";
            }
    }
    return "?";
}

bool VM::truthy(Value v) const {
    switch (v.t) {
        case VT::Nil: return false;
        case VT::Bool: return v.b;
        case VT::Num: return v.n != 0;
        case VT::Obj:
            switch (v.o->type) {
                case OT::Str: return !((ObjStr*)v.o)->s.empty();
                case OT::Bytes: return !((ObjBytes*)v.o)->data.empty();
                case OT::BigInt: return true;
                case OT::List: return !((ObjList*)v.o)->v.empty();
                case OT::Dict: return !((ObjDict*)v.o)->keys.empty();
                case OT::Range: return ((ObjRange*)v.o)->size() > 0;
                case OT::Inst: {        // __bool__, else __len__, else True (like Python)
                    auto* in = (ObjInst*)v.o;
                    if (in->cls->methods.empty() && in->cls->mro.empty()) return true;
                    VM* self = const_cast<VM*>(this);
                    bool done = false;
                    Value r = self->instanceOp(v, "__bool__", Value::nil(), done);
                    if (done) return self->truthy(r);
                    r = self->instanceOp(v, "__len__", Value::nil(), done);
                    if (done) return self->intArg(r, "__len__") != 0;
                    return true;
                }
                default: return true;
            }
    }
    return true;
}

double VM::numArg(Value v, const char* what) {
    if (v.isNum()) return v.n;
    if (v.isBool()) return v.b ? 1 : 0;
    if (v.isObj() && v.o->type == OT::BigInt) return bigToDouble(v);
    if (opClass(v)) for (const char* n : {"__index__", "__float__"}) { bool done = false; Value r = instanceOp(v, n, Value::nil(), done); if (done && (r.isNum() || r.isBool())) return r.isNum() ? r.n : r.b; }
    fail("TypeError", std::string(what) + ": expected a number, got " + typeName(v));
}

int64_t VM::intArg(Value v, const char* what) {
    double d = numArg(v, what);
    if (!std::isfinite(d)) error(std::string(what) + ": number must be finite");
    if (std::fabs(d) >= 9.2e18) fail("OverflowError", std::string(what) + ": integer too large");     // no UB in the conversion
    return (int64_t)std::floor(d);
}

// Guards against C++ recursion driven by script data (a list that contains itself, very deep nesting)
struct DepthGuard {
    int& d;
    explicit DepthGuard(int& x) : d(x) { d++; }
    ~DepthGuard() { d--; }
};

std::string VM::toStr(Value v, bool repr) {
    if (v.isObj() && (v.o->type == OT::List || v.o->type == OT::Dict) && dataDepth >= 100) return "[…]";
    DepthGuard g(dataDepth);
    switch (v.t) {
        case VT::Nil: return "None";
        case VT::Bool: return v.b ? "True" : "False";
        case VT::Num:
            if (v.fl && std::isfinite(v.n) && v.n == std::floor(v.n) && std::fabs(v.n) < 1e16) return fmtNum(v.n) + ".0";   // 26.0 like Python
            return fmtNum(v.n);
        case VT::Obj: break;
    }
    switch (v.o->type) {
        case OT::BigInt: return bigToString(v);
        case OT::Bytes: {        // b'...' like Python (str() and repr() are the same)
            auto& bd = ((ObjBytes*)v.o)->data;
            char q = bd.find('\'') != std::string::npos && bd.find('"') == std::string::npos ? '"' : '\'';
            std::string r = "b";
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
            return r + q;
        }
        case OT::Str: {
            auto& s = ((ObjStr*)v.o)->s;
            if (!repr) return s;
            char q = s.find('\'') != std::string::npos && s.find('"') == std::string::npos ? '"' : '\'';    // like Python
            std::string r(1, q);
            char buf[8];
            for (char ch : s) {
                unsigned char c = (unsigned char)ch;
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
            auto* l = (ObjList*)v.o;
            std::string r = l->tuple ? "(" : "[";
            for (size_t i = 0; i < l->v.size(); i++) { if (i) r += ", "; r += toStr(l->v[i], true); if (r.size() > 100000) { r += "…"; break; } }
            if (l->tuple && l->v.size() == 1) r += ",";
            return r + (l->tuple ? ")" : "]");
        }
        case OT::Dict: {
            auto* d = (ObjDict*)v.o;
            if (d->isSet) {
                if (d->keys.empty()) return d->frozen ? "frozenset()" : "set()";
                std::string r = d->frozen ? "frozenset({" : "{";
                for (size_t i = 0; i < d->keys.size(); i++) { if (i) r += ", "; r += toStr(d->keys[i], true); if (r.size() > 100000) { r += "…"; break; } }
                return r + (d->frozen ? "})" : "}");
            }
            std::string r = "{";
            for (size_t i = 0; i < d->keys.size(); i++) { if (i) r += ", "; r += toStr(d->keys[i], true) + ": " + toStr(d->vals[i], true); if (r.size() > 100000) { r += "…"; break; } }
            return r + "}";
        }
        case OT::Closure: return "<function " + ((ObjClosure*)v.o)->fn->name + ">";
        case OT::Native: return (((ObjNative*)v.o)->isType ? "<class '" + ((ObjNative*)v.o)->name + "'>" : "<function " + ((ObjNative*)v.o)->name + ">");
        case OT::Bound: return "<method>";
        case OT::Class: {
            auto* c = (ObjClass*)v.o;
            if (c->meta) {
                bool done = false;
                Value r = instanceOp(v, "__repr__", Value::nil(), done);
                if (done) return toStr(r);
            }
            return "<class '" + (c->module ? c->module->s + "." : "") + c->name->s + "'>";
        }
        case OT::Inst: {
            auto* in = (ObjInst*)v.o;
            Value* m = repr ? in->cls->lookup(str("__repr__")) : nullptr;     // repr(): __repr__ first, like Python
            if (!m) m = in->cls->lookup(s_str);
            if (!m) m = in->cls->lookup(str("__repr__"));
            if (m) {
                Value r = callValue(*m, 1, &v);
                if (!r.isObj() || r.o->type != OT::Str) fail("TypeError", std::string(repr ? "__repr__" : "__str__") + " returned non-string (type " + typeName(r) + ")");
                return ((ObjStr*)r.o)->s;
            }
            return "<" + (in->cls->module ? in->cls->module->s + "." : "") + in->cls->name->s + " object>";
        }
        case OT::Range: { auto* r = (ObjRange*)v.o; return "range(" + fmtNum(r->start) + ", " + fmtNum(r->stop) + (r->step != 1 ? ", " + fmtNum(r->step) : "") + ")"; }
        case OT::Gen: return "<generator " + ((ObjGen*)v.o)->cl->fn->name + ">";
        case OT::Lazy: return std::string("<") + typeName(v) + " object>";
        case OT::Vec: {
            auto* w = (ObjVec*)v.o;
            char b[128];
            snprintf(b, sizeof b, "Vec3(%.2f, %.2f, %.2f)", w->x, w->y, w->z);
            return b;
        }
        default: return "<object>";
    }
}

// `is`: the same object (objects) or the same value and kind (None, bool, int, float are values in the VM)
static bool identical(Value a, Value b) {
    if (a.t != b.t) return false;
    switch (a.t) {
        case VT::Nil: return true;
        case VT::Bool: return a.b == b.b;
        case VT::Num: return a.n == b.n && a.fl == b.fl;
        default: return a.o == b.o;
    }
}

bool VM::equal(Value a, Value b) {
    if (dataDepth >= 200) error("Data nested too deeply to compare");
    DepthGuard g(dataDepth);
    if ((a.isObj() && a.o->type == OT::BigInt) || (b.isObj() && b.o->type == OT::BigInt)) {
        bool an = a.isNum() || a.isBool() || (a.isObj() && a.o->type == OT::BigInt), bn = b.isNum() || b.isBool() || (b.isObj() && b.o->type == OT::BigInt);
        return an && bn && bigCompare(*this, a, b) == 0;
    }
    if (a.t != b.t) {
        if (a.isNum() && b.isBool()) return a.n == (b.b ? 1 : 0);
        if (a.isBool() && b.isNum()) return b.n == (a.b ? 1 : 0);
        if (a.isObj() && a.o->type == OT::Inst) { bool done = false; Value r = instanceOp(a, "__eq__", b, done); if (done && !isNotImpl(r)) return truthy(r); }
        if (b.isObj() && b.o->type == OT::Inst) { bool done = false; Value r = instanceOp(b, "__eq__", a, done); if (done && !isNotImpl(r)) return truthy(r); }
        return false;
    }
    // type(x) == "int": older VX programs compare the type with its name
    if (a.isObj() && b.isObj() && a.o->type != b.o->type) {
        if (a.o->type == OT::Native && ((ObjNative*)a.o)->isType && b.o->type == OT::Str) return ((ObjNative*)a.o)->name == ((ObjStr*)b.o)->s;
        if (b.o->type == OT::Native && ((ObjNative*)b.o)->isType && a.o->type == OT::Str) return ((ObjNative*)b.o)->name == ((ObjStr*)a.o)->s;
    }
    if (a.isObj() && a.o != b.o && a.o->type == OT::Bound && b.o->type == OT::Bound) {
        auto *x = (ObjBound*)a.o, *y = (ObjBound*)b.o;
        return identical(x->self, y->self) && identical(x->method, y->method);
    }
    if (!a.isObj()) return ValueEq()(a, b);
    if (a.o == b.o) return true;
    if (a.o->type == OT::Str && b.o->type == OT::Str) return !((ObjStr*)a.o)->interned && ((ObjStr*)a.o)->s == ((ObjStr*)b.o)->s;
    if (a.o->type == OT::Bytes && b.o->type == OT::Bytes) return ((ObjBytes*)a.o)->data == ((ObjBytes*)b.o)->data;
    if (a.o->type == OT::List && b.o->type == OT::List) {
        auto& x = ((ObjList*)a.o)->v; auto& y = ((ObjList*)b.o)->v;
        if (x.size() != y.size()) return false;
        if (((ObjList*)a.o)->tuple != ((ObjList*)b.o)->tuple) return false;
        for (size_t i = 0; i < x.size() && i < y.size(); i++) if (!equal(x[i], y[i])) return false;
        return x.size() == y.size();
    }
    if (a.o->type == OT::Dict && b.o->type == OT::Dict) {
        auto* x = (ObjDict*)a.o; auto* y = (ObjDict*)b.o;
        if (x->keys.size() != y->keys.size() || x->isSet != y->isSet) return false;
        for (size_t i = 0; i < x->keys.size(); i++) {
            Value xv = x->vals[i];
            Value* o = y->find(x->keys[i]);
            if (!o) return false;
            Value yv = *o;
            if (!equal(yv, xv)) return false;
        }
        return true;
    }
    if (a.o->type == OT::Range && b.o->type == OT::Range) {
        auto *x = (ObjRange*)a.o, *y = (ObjRange*)b.o;
        return x->size() == y->size() && (x->size() == 0 || (x->start == y->start && (x->size() == 1 || x->step == y->step)));
    }
    if (a.o->type == OT::Vec && b.o->type == OT::Vec) { auto* x = (ObjVec*)a.o; auto* y = (ObjVec*)b.o; return x->x == y->x && x->y == y->y && x->z == y->z; }
    if (a.o->type == OT::Inst) { bool done = false; Value r = instanceOp(a, "__eq__", b, done); if (done && !isNotImpl(r)) return truthy(r); }
    if (b.o->type == OT::Inst) { bool done = false; Value r = instanceOp(b, "__eq__", a, done); if (done && !isNotImpl(r)) return truthy(r); }
    return false;
}

int VM::compare(Value a, Value b) {
    if (dataDepth >= 200) error("Data nested too deeply to compare");
    DepthGuard g(dataDepth);
    if (a.isNum() && b.isNum()) return a.n < b.n ? -1 : a.n > b.n ? 1 : 0;
    if ((a.isObj() && a.o->type == OT::BigInt) || (b.isObj() && b.o->type == OT::BigInt)) return bigCompare(*this, a, b);
    if ((a.isNum() || a.isBool()) && (b.isNum() || b.isBool())) { double x = numArg(a, ""), y = numArg(b, ""); return x < y ? -1 : x > y ? 1 : 0; }
    if (a.isObj() && b.isObj()) {
        if (a.o->type == OT::Str && b.o->type == OT::Str) { int c = ((ObjStr*)a.o)->s.compare(((ObjStr*)b.o)->s); return c < 0 ? -1 : c > 0 ? 1 : 0; }
        if (a.o->type == OT::Bytes && b.o->type == OT::Bytes) { int c = ((ObjBytes*)a.o)->data.compare(((ObjBytes*)b.o)->data); return c < 0 ? -1 : c > 0 ? 1 : 0; }
        if (a.o->type == OT::List && b.o->type == OT::List) {
            auto& x = ((ObjList*)a.o)->v; auto& y = ((ObjList*)b.o)->v;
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
    if (v.o->type == OT::Inst) return ((ObjInst*)v.o)->cls;
    return v.o->type == OT::Class ? ((ObjClass*)v.o)->meta : nullptr;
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
        fail("TypeError", std::string("'") + sym[op] + "' not supported between instances of '" + typeName(a) + "' and '" + typeName(b) + "'");
    }
    if (a.isObj() && b.isObj() && a.o->type == OT::Dict && b.o->type == OT::Dict && ((ObjDict*)a.o)->isSet && ((ObjDict*)b.o)->isSet) {
        auto *x = (ObjDict*)a.o, *y = (ObjDict*)b.o;        // sets: subset / superset
        if (op == C_GT || op == C_GE) std::swap(x, y);
        if (x->keys.size() > y->keys.size() || ((op == C_LT || op == C_GT) && x->keys.size() == y->keys.size())) return false;
        for (size_t i = 0; i < x->keys.size(); i++) if (!y->find(x->keys[i])) return false;
        return true;
    }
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
        default: return Value::boolean(richCompare(op, a, b));
    }
}

int64_t VM::length(Value v) {
    if (v.isObj()) switch (v.o->type) {
        case OT::Str: {
            // length in characters (UTF-8)
            int64_t n = 0; for (unsigned char c : ((ObjStr*)v.o)->s) if ((c & 0xC0) != 0x80) n++;
            return n;
        }
        case OT::List: return (int64_t)((ObjList*)v.o)->v.size();
        case OT::Bytes: return (int64_t)((ObjBytes*)v.o)->data.size();
        case OT::Dict: return (int64_t)((ObjDict*)v.o)->keys.size();
        case OT::Range: return ((ObjRange*)v.o)->size();
        case OT::Class: case OT::Inst: { bool done = false; Value r = instanceOp(v, "__len__", Value::nil(), done); if (done) return intArg(r, "__len__"); break; }
        default: break;
    }
    fail("TypeError", std::string("len(): ") + typeName(v) + " has no length");
}

bool VM::inlineBinop(uint32_t op, Value a, Value b) {
    // a.__op__(b) as a normal frame of the interpreter loop (no C++ recursion, no argument copies). Only when the
    // reflected method of b cannot be involved: b is not an instance, or both have the same class (as in Python).
    if (op >= 13) return false;
    if (b.isObj() && b.o->type == OT::Inst && ((ObjInst*)b.o)->cls != ((ObjInst*)a.o)->cls) return false;
    static const char* names[] = {"__add__", "__sub__", "__mul__", "__truediv__", "__floordiv__", "__mod__", "__pow__", "__matmul__", "__and__", "__or__", "__xor__", "__lshift__", "__rshift__"};
    ObjStr*& key = binopNames[op];
    if (!key) key = str(names[op]);
    Value* m = ((ObjInst*)a.o)->cls->lookup(key);
    if (!m || !m->isObj() || m->o->type != OT::Closure) return false;
    ObjFunc* fn = ((ObjClosure*)m->o)->fn;
    if (fn->nparams != 2 || fn->varargs >= 0 || fn->varkw >= 0 || fn->isGenerator) return false;
    size_t base = sp;
    push(a);
    push(b);
    enterClosure((ObjClosure*)m->o, base, base, 2, nullptr, false);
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
    bool unary = b.isNil() && (std::strcmp(name, "__len__") == 0 || std::strcmp(name, "__neg__") == 0 || std::strcmp(name, "__bool__") == 0 ||
                               std::strcmp(name, "__pos__") == 0 || std::strcmp(name, "__abs__") == 0 || std::strcmp(name, "__hash__") == 0 || std::strcmp(name, "__repr__") == 0 ||
                               std::strcmp(name, "__next__") == 0 || std::strcmp(name, "__iter__") == 0 || std::strcmp(name, "__invert__") == 0 ||
                               std::strcmp(name, "__reversed__") == 0 || std::strcmp(name, "__index__") == 0 || std::strcmp(name, "__int__") == 0 || std::strcmp(name, "__float__") == 0);
    if (m->isObj() && (m->o->type == OT::Closure || m->o->type == OT::Native)) {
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

Value VM::getIndex(Value obj, Value idx) {
    if (obj.isObj()) switch (obj.o->type) {
        case OT::List: { auto& v = ((ObjList*)obj.o)->v; return v[normIndex(*this, intArg(idx, "index"), (int64_t)v.size())]; }
        case OT::Bytes: { auto& d = ((ObjBytes*)obj.o)->data; return Value::num((unsigned char)d[normIndex(*this, intArg(idx, "index"), (int64_t)d.size())]); }
        case OT::Str: {
            auto& s = ((ObjStr*)obj.o)->s;
            // index by UTF-8 characters
            std::vector<size_t> starts;
            for (size_t i = 0; i < s.size(); i++) if (((unsigned char)s[i] & 0xC0) != 0x80) starts.push_back(i);
            int64_t k = normIndex(*this, intArg(idx, "index"), (int64_t)starts.size());
            size_t end = k + 1 < (int64_t)starts.size() ? starts[k + 1] : s.size();
            return strv(s.substr(starts[k], end - starts[k]));
        }
        case OT::Dict: {
            if (((ObjDict*)obj.o)->isSet) break;
            Value* v = ((ObjDict*)obj.o)->find(idx);
            if (!v) failKey(idx, "Key not found: " + toStr(idx, true) + " in dict");
            return *v;
        }
        case OT::Range: {
            auto* r = (ObjRange*)obj.o;
            int64_t k = normIndex(*this, intArg(idx, "index"), r->size());
            return Value::num(r->start + k * r->step);
        }
        case OT::Class: {                // Color["RED"] (metaclass), Generic[T]
            bool done = false;
            Value r = instanceOp(obj, "__getitem__", idx, done);
            if (done) return r;
            if (Value* m = ((ObjClass*)obj.o)->lookup(str("__class_getitem__"))) {
                Value fn = m->isObj() && m->o->type == OT::Desc ? ((ObjDesc*)m->o)->fn : *m, args[2] = {obj, idx};
                return callValue(fn, 2, args);
            }
            break;
        }
        case OT::Native: if (((ObjNative*)obj.o)->isType) return obj; break;         // list[int], dict[str, int]: only a description
        case OT::Inst: { bool done = false; Value r = instanceOp(obj, "__getitem__", idx, done); if (done) return r; break; }
        case OT::Vec: { auto* w = (ObjVec*)obj.o; int64_t k = normIndex(*this, intArg(idx, "index"), 3); return Value::num(k == 0 ? w->x : k == 1 ? w->y : w->z); }
        default: break;
    }
    fail("TypeError", std::string("Cannot index type ") + typeName(obj));
}

void VM::setIndex(Value obj, Value idx, Value v) {
    if (obj.isObj()) {
        if (obj.o->type == OT::List && !((ObjList*)obj.o)->tuple) {
            auto& l = ((ObjList*)obj.o)->v;
            l[normIndex(*this, intArg(idx, "index"), (int64_t)l.size())] = v;
            return;
        }
        if (obj.o->type == OT::Dict && ((ObjDict*)obj.o)->frozen) fail("TypeError", std::string("'") + typeName(obj) + "' object does not support item assignment");
        if (obj.o->type == OT::Dict && !((ObjDict*)obj.o)->isSet) {
            auto* d = (ObjDict*)obj.o;
            if (d->keys.size() >= limits.maxCollection) error("Dict is too large");
            if (idx.isObj() && idx.o->type == OT::List && !((ObjList*)idx.o)->tuple) error("A list cannot be a dict key (use a tuple)");
            d->set(idx, v);
            return;
        }
        if (obj.o->type == OT::Inst) {
            Value* m = ((ObjInst*)obj.o)->cls->lookup(str("__setitem__"));
            if (m) { Value args[2] = {idx, v}; callValue(Value::obj(alloc<ObjBound>(obj, *m)), 2, args); return; }
        }
    }
    error(std::string("Cannot modify items of type ") + typeName(obj));
}

/** Turns a class member into what `obj.name` gives: bound method, static function, class-bound method or property value. */
/** Stores a class attribute and notes what makes attribute access or instance creation take the slower path. */
static void storeMember(VM& vm, ObjClass* c, ObjStr* name, Value v) {
    c->define(name, v);
    if (v.isObj() && v.o->type == OT::Desc) c->hasProp = true;
    if (v.isObj() && v.o->type == OT::Inst && ((ObjInst*)v.o)->cls->lookup(vm.str("__set__"))) c->hasProp = true;
    const std::string& n = name->s;
    if (n.size() > 6 && n[0] == '_' && n[1] == '_') {
        if (n == "__setattr__") c->hasProp = true;
        if (n == "__new__") c->flags |= ObjClass::F_NEW;
        if (n == "__getattribute__") vm.fail("NotImplementedError", "__getattribute__ is not supported (use __getattr__)");
    }
}

Value VM::bindMember(Value self, Value m, ObjClass* cls) {
    if (m.isObj()) {
        if (m.o->type == OT::Closure || m.o->type == OT::Native) return Value::obj(alloc<ObjBound>(self, m));
        if (m.o->type == OT::Desc) {
            auto* d = (ObjDesc*)m.o;
            if (d->kind == ObjDesc::Static) return d->fn;
            if (d->kind == ObjDesc::ClassMethod) return Value::obj(alloc<ObjBound>(Value::obj(cls), d->fn));
            return callValue(d->fn, 1, &self);       // property getter
        }
        if (m.o->type == OT::Inst) {                 // descriptor object: __get__(instance, owner)
            static const char* GET = "__get__";
            ObjStr*& key = nameCache[GET];
            if (!key) key = str(GET);
            if (Value* g = ((ObjInst*)m.o)->cls->lookup(key)) {
                Value args[3] = {m, self.isObj() && self.o->type == OT::Class ? Value::nil() : self, Value::obj(cls)};
                return callValue(*g, 3, args);
            }
        }
    }
    return m;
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

Value VM::getAttr(Value obj, ObjStr* name) {
    if (obj.isObj()) {
        switch (obj.o->type) {
            case OT::Inst: {
                auto* in = (ObjInst*)obj.o;
                auto it = in->fields.find(name);
                if (it != in->fields.end()) return it->second;
                Value* m = in->cls->lookup(name);
                if (m) return bindMember(obj, *m, in->cls);
                const std::string& ns = name->s;
                if (ns.size() > 4 && ns[0] == '_' && ns[1] == '_') {
                    if (ns == "__class__") return Value::obj(in->cls);
                    if (ns == "__dict__") {             // read-only snapshot: writing to it raises TypeError
                        ObjDict* d = dict();
                        for (auto& [k, v] : in->fields) d->set(Value::obj(k), v);
                        d->frozen = true;
                        return Value::obj(d);
                    }
                    if (ns == "__doc__" || ns == "__module__") return getAttr(Value::obj(in->cls), name);
                    if (objectClass) if (Value* om = objectClass->lookup(name)) return Value::obj(alloc<ObjBound>(obj, *om));
                }
                static const char* GA = "__getattr__";
                ObjStr*& gaKey = nameCache[GA];
                if (!gaKey) gaKey = str(GA);
                if (Value* ga = in->cls->lookup(gaKey)) { Value args[2] = {obj, Value::obj(name)}; return callValue(*ga, 2, args); }
                fail("AttributeError", "Object " + in->cls->name->s + " has no attribute '" + name->s + "'");
            }
            case OT::Class: {
                Value* m = ((ObjClass*)obj.o)->lookup(name);
                if (m) {
                    if (m->isObj() && m->o->type == OT::Desc) {
                        auto* d = (ObjDesc*)m->o;
                        if (d->kind == ObjDesc::Static) return d->fn;
                        if (d->kind == ObjDesc::ClassMethod) return Value::obj(alloc<ObjBound>(obj, d->fn));
                    } else if (m->isObj() && m->o->type == OT::Inst) return bindMember(obj, *m, (ObjClass*)obj.o);
                    return *m;
                }
                auto* c = (ObjClass*)obj.o;
                if (c->meta) if (Value* mm = c->meta->lookup(name)) return bindMember(obj, *mm, c->meta);
                const std::string& ns = name->s;
                if (ns == "__name__" || ns == "__qualname__") return Value::obj(c->name);
                if (ns == "__module__") return c->module ? Value::obj(c->module) : strv("builtins");
                if (ns == "__doc__") return Value::nil();
                if (ns == "__class__") return typeOf(obj);
                if (ns == "__bases__" || ns == "__mro__") {
                    ObjList* l = list(); l->tuple = true;
                    if (ns == "__bases__") for (auto* b : c->bases) l->v.push_back(Value::obj(b));
                    else if (c->mro.empty()) l->v.push_back(obj);
                    else for (auto* b : c->mro) l->v.push_back(Value::obj(b));
                    if (c != objectClass && (ns == "__mro__" || c->bases.empty())) l->v.push_back(Value::obj(objectClass));
                    return Value::obj(l);
                }
                if (ns == "__dict__") {
                    ObjDict* d = dict();
                    for (auto* k : c->order) if (auto it = c->methods.find(k); it != c->methods.end()) d->set(Value::obj(k), it->second);
                    d->frozen = true;
                    return Value::obj(d);
                }
                if (objectClass) if (Value* om = objectClass->lookup(name)) return *om;
                fail("AttributeError", "Class " + ((ObjClass*)obj.o)->name->s + " has no attribute '" + name->s + "'");
            }
            case OT::Closure: {
                auto* c = (ObjClosure*)obj.o;
                if (c->attrs) if (Value* v = c->attrs->find(Value::obj(name))) return *v;
                if (name->s == "__name__" || name->s == "__qualname__") return strv(c->fn->name);
                if (name->s == "__doc__") return c->fn->doc ? Value::obj(c->fn->doc) : Value::nil();
                if (name->s == "__module__") { Value* n = (c->fn->globals ? c->fn->globals : globals)->find(strv("__name__")); return n ? *n : Value::nil(); }
                if (name->s == "__call__") return obj;
                if (name->s == "__get__") break;
                fail("AttributeError", "'function' object has no attribute '" + name->s + "'");
            }
            case OT::Native: {
                auto* n = (ObjNative*)obj.o;
                if (name->s == "__name__" || name->s == "__qualname__") return strv(n->name);
                if (name->s == "__doc__") return Value::nil();
                if (name->s == "__module__") return strv("builtins");
                if (name->s == "__call__") return obj;
                if (n->isType && name->s == "fromkeys" && n->name == "dict") return global("__dict_fromkeys");
                if (n->isType && name->s == "maketrans" && n->name == "str") return global("__str_maketrans");
                if (n->isType && name->s == "fromhex") return global(n->name == "bytes" ? "__bytes_fromhex" : "__float_fromhex");
                if (n->isType && name->s == "from_bytes" && n->name == "int") return global("__int_from_bytes");
                if (n->isType && !(name->s[0] == '_')) {      // str.upper, list.append…: an unbound method, obj is the first argument
                    return Value::obj(alloc<ObjNative>(name->s, [name, tn = n->name](VM& vm, int argc, Value* args, const KwArgs* kw) -> Value {
                        if (argc < 1) vm.fail("TypeError", "unbound method " + tn + "." + name->s + "() needs an argument");
                        bool found = false;
                        Value r = vm.invokeBuiltinMethod(args[0], name, argc - 1, args + 1, kw, found);
                        if (!found) vm.fail("AttributeError", std::string("'") + vm.typeName(args[0]) + "' object has no attribute '" + name->s + "'");
                        return r;
                    }));
                }
                fail("AttributeError", (n->isType ? "type object '" + n->name + "'" : std::string("function")) + " has no attribute '" + name->s + "'");
            }
            case OT::Bound: {
                auto* b = (ObjBound*)obj.o;
                if (name->s == "__self__") return b->self;
                if (name->s == "__func__") return b->method;
                return getAttr(b->method, name);
            }
            case OT::Dict: {
                if (((ObjDict*)obj.o)->isSet) break;
                Value* v = ((ObjDict*)obj.o)->find(Value::obj(name));
                if (v) return *v;
                break;
            }
            case OT::Desc: {
                auto* d = (ObjDesc*)obj.o;
                if (d->kind == ObjDesc::Property && (name->s == "setter" || name->s == "getter" || name->s == "deleter")) {
                    if (name->s == "deleter") fail("NotImplementedError", "property deleters are not supported");
                    bool isSetter = name->s == "setter";
                    Value self = obj;
                    return Value::obj(alloc<ObjNative>(name->s, [self, isSetter](VM& vm, int argc, Value* a, const KwArgs*) {
                        if (argc != 1) vm.fail("TypeError", "property.setter takes 1 argument");
                        auto* old = (ObjDesc*)self.o;
                        auto* nd = vm.alloc<ObjDesc>(ObjDesc::Property, isSetter ? old->fn : a[0]);
                        nd->setter = isSetter ? a[0] : old->setter;
                        return Value::obj(nd);
                    }));
                }
                if (name->s == "__func__" || name->s == "fget" || name->s == "__wrapped__") return d->fn;
                if (name->s == "fset") return d->setter;
                break;
            }
            case OT::Vec: {
                auto* w = (ObjVec*)obj.o;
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
    // A method of a built-in type used as a value (f = items.append)
    auto* n = alloc<ObjNative>(name->s, [name](VM& vm, int argc, Value* args, const KwArgs* kw) -> Value {
        bool found = false;
        Value r = vm.invokeBuiltinMethod(args[0], name, argc - 1, args + 1, kw, found);
        if (!found) vm.fail("AttributeError", std::string(vm.typeName(args[0])) + " has no method '" + name->s + "'");
        return r;
    });
    bool exists = !obj.isNil() && (!obj.isObj() || obj.o->type == OT::BigInt) && builtinHas(typeName(obj), name->s);
    if (obj.isObj() && (obj.o->type == OT::Str || obj.o->type == OT::List || obj.o->type == OT::Dict || obj.o->type == OT::Gen || obj.o->type == OT::Bytes || obj.o->type == OT::Vec)) exists = true;
    if (name->s.size() > 4 && name->s.compare(0, 2, "__") == 0) {
        if (name->s == "__class__") return typeOf(obj);
        if (!(obj.isObj() && obj.o->type == OT::Gen)) exists = false;
    }
    if (!exists) fail("AttributeError", std::string(typeName(obj)) + " has no attribute '" + name->s + "'");
    return Value::obj(alloc<ObjBound>(obj, Value::obj(n)));
}

void VM::setAttr(Value obj, ObjStr* name, Value v) {
    if (obj.isObj() && obj.o->type == OT::Inst && ((ObjInst*)obj.o)->cls->anyProp()) {
        static const char* SA = "__setattr__";
        ObjStr*& key = nameCache[SA];
        if (!key) key = str(SA);
        if (Value* m = ((ObjInst*)obj.o)->cls->lookup(key)) { Value args[3] = {obj, Value::obj(name), v}; callValue(*m, 3, args); return; }
    }
    setAttrRaw(obj, name, v);
}

/** del obj.name */
void VM::delAttr(Value obj, ObjStr* name) {
    if (obj.isObj() && obj.o->type == OT::Inst) {
        auto* in = (ObjInst*)obj.o;
        if (Value* m = in->cls->lookup(str("__delattr__"))) { Value args[2] = {obj, Value::obj(name)}; callValue(*m, 2, args); return; }
        if (!in->fields.erase(name)) fail("AttributeError", "Object " + in->cls->name->s + " has no attribute '" + name->s + "'");
        return;
    }
    if (obj.isObj() && obj.o->type == OT::Class) {
        auto* c = (ObjClass*)obj.o;
        if (!c->methods.erase(name)) fail("AttributeError", "Class " + c->name->s + " has no attribute '" + name->s + "'");
        c->order.erase(std::find(c->order.begin(), c->order.end(), name));
        return;
    }
    if (obj.isObj() && obj.o->type == OT::Closure && ((ObjClosure*)obj.o)->attrs && ((ObjClosure*)obj.o)->attrs->erase(Value::obj(name))) return;
    fail("AttributeError", std::string("Cannot delete attribute '") + name->s + "' of type " + typeName(obj));
}

/** Class body finished: __set_name__ of descriptors, __init_subclass__ of the bases, __init__ of the metaclass. */
void VM::finishClass(ObjClass* c, Value kwargs) {
    KwArgs kw;
    if (kwargs.isObj()) { auto* d = (ObjDict*)kwargs.o; for (size_t i = 0; i < d->keys.size(); i++) kw.push_back({(ObjStr*)d->keys[i].o, d->vals[i]}); }
    const std::vector<ObjStr*> names = c->order;
    for (ObjStr* n : names) {
        auto it = c->methods.find(n);
        if (it == c->methods.end() || !it->second.isObj() || it->second.o->type != OT::Inst) continue;
        Value v = it->second;
        if (Value* sn = ((ObjInst*)v.o)->cls->lookup(str("__set_name__"))) { Value args[3] = {v, Value::obj(c), Value::obj(n)}; callValue(*sn, 3, args); }
    }
    Value self = Value::obj(c);
    if (Value* m = c->lookupAfter(c, str("__init_subclass__"))) {
        Value fn = m->isObj() && m->o->type == OT::Desc ? ((ObjDesc*)m->o)->fn : *m;     // implicitly a classmethod
        callValue(fn, 1, &self, kw.empty() ? nullptr : &kw);
    } else if (!kw.empty() && !c->meta) fail("TypeError", c->name->s + ".__init_subclass__() takes no keyword arguments");
    if (c->meta) {
        if (c->meta->lookup(str("__new__"))) fail("NotImplementedError", "__new__ in a metaclass is not supported (use __init__ or __init_subclass__)");
        if (Value* m = c->meta->lookup(s_init)) {
            ObjList* b = list(); b->tuple = true;
            roots.push_back(Value::obj(b));
            for (auto* x : c->bases) b->v.push_back(Value::obj(x));
            Value args[4] = {self, Value::obj(c->name), Value::obj(b), getAttr(self, str("__dict__"))};
            callValue(*m, 4, args, kw.empty() ? nullptr : &kw);
            roots.pop_back();
        }
    }
}

Value VM::typeOf(Value v) {
    if (v.isObj() && v.o->type == OT::Inst) return Value::obj(((ObjInst*)v.o)->cls);
    if (v.isObj() && v.o->type == OT::Class && ((ObjClass*)v.o)->meta) return Value::obj(((ObjClass*)v.o)->meta);
    std::string n = v.isNil() ? "NoneType" : typeName(v);
    ObjNative*& t = typeObjs[n];
    if (!t) {
        t = alloc<ObjNative>(n, [n](VM& vm, int, Value*, const KwArgs*) -> Value { vm.fail("TypeError", "cannot create '" + n + "' instances"); });
        t->isType = true;
    }
    return Value::obj(t);
}

[[noreturn]] void VM::stopIteration(Value result) {
    roots.push_back(result);
    Value e = makeError("StopIteration", "");
    roots.push_back(e);
    if (e.isObj() && e.o->type == OT::Inst) {
        ObjList* args = list(); args->tuple = true;
        if (!result.isNil()) args->v.push_back(result);
        ((ObjInst*)e.o)->fields[str("args")] = Value::obj(args);
        ((ObjInst*)e.o)->fields[str("value")] = result;
        if (!result.isNil()) ((ObjInst*)e.o)->fields[str("message")] = strv(toStr(result));
    }
    roots.pop_back(); roots.pop_back();
    throwValue(e);
}

bool VM::isStopIteration(const VxError& e) {
    if (e.fatal) return false;
    if (e.kind == "StopIteration") return true;
    if (!e.payload.isObj() || e.payload.o->type != OT::Inst) return false;
    auto c = errClasses.find("StopIteration");
    return c != errClasses.end() && ((ObjInst*)e.payload.o)->cls->isSubclassOf(c->second);
}

void VM::setAttrRaw(Value obj, ObjStr* name, Value v) {
    if (obj.isObj()) {
        if (obj.o->type == OT::Inst) {
            auto* in = (ObjInst*)obj.o;
            if (in->cls->anyProp()) {        // only classes with a property need the descriptor lookup
                Value* m = in->cls->lookup(name);
                if (m && m->isObj() && m->o->type == OT::Desc && ((ObjDesc*)m->o)->kind == ObjDesc::Property) {
                    auto* d = (ObjDesc*)m->o;
                    if (d->setter.isNil()) fail("AttributeError", "property '" + name->s + "' of '" + in->cls->name->s + "' object has no setter");
                    Value args[2] = {obj, v};
                    callValue(d->setter, 2, args);
                    return;
                }
                if (m && m->isObj() && m->o->type == OT::Inst) {        // data descriptor: __set__(instance, value)
                    if (Value* st = ((ObjInst*)m->o)->cls->lookup(str("__set__"))) { Value args[3] = {*m, obj, v}; callValue(*st, 3, args); return; }
                }
            }
            in->fields[name] = v;
            if (in->fields.size() > in->cls->fieldHint && in->fields.size() <= 64) in->cls->fieldHint = (uint32_t)in->fields.size();
            return;
        }
        if (obj.o->type == OT::Dict) {
            if (((ObjDict*)obj.o)->frozen || ((ObjDict*)obj.o)->isSet) fail("AttributeError", std::string("'") + typeName(obj) + "' object has no attribute '" + name->s + "'");
            ((ObjDict*)obj.o)->set(Value::obj(name), v);
            return;
        }
        if (obj.o->type == OT::Closure) {
            auto* c = (ObjClosure*)obj.o;
            if (!c->attrs) c->attrs = dict();
            c->attrs->set(Value::obj(name), v);
            return;
        }
        if (obj.o->type == OT::Class) {
            auto* c = (ObjClass*)obj.o;
            if (name->s == "__name__") { if (v.isObj() && v.o->type == OT::Str) c->name = (ObjStr*)v.o; return; }
            storeMember(*this, c, name, v);
            return;
        }
        if (obj.o->type == OT::Vec) {
            auto* w = (ObjVec*)obj.o;
            double d = numArg(v, "Vec3");
            if (name->s == "x") { w->x = d; return; }
            if (name->s == "y") { w->y = d; return; }
            if (name->s == "z") { w->z = d; return; }
            fail("AttributeError", "Vec3 has only the fields x, y, z");
        }
    }
    error(std::string("Cannot set attribute on type ") + typeName(obj));
}

Value VM::iterate(Value src) {
    if (src.isObj()) {
        switch (src.o->type) {
            case OT::Iter: return src;
            case OT::List: case OT::Str: case OT::Dict: case OT::Range: case OT::Gen: case OT::Lazy: case OT::Bytes: return Value::obj(alloc<ObjIter>(src));
            case OT::Vec: {     // x, y, z = vector
                auto* w = (ObjVec*)src.o;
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
                for (int depth = 0; depth < 8; depth++) {
                    if (!cur.isObj() || cur.o->type != OT::Inst) return iterate(cur);
                    auto* in = (ObjInst*)cur.o;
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
                    if (next.isObj() && next.o == cur.o) {      // __iter__ returned self
                        if (!in->cls->lookup(str("__next__"))) error("__iter__ returned an object without __next__");
                        return Value::obj(alloc<ObjIter>(cur));
                    }
                    cur = next;
                }
                error("__iter__ nested too deeply");
            }
            default: break;
        }
    }
    fail("TypeError", std::string("Cannot iterate over type ") + typeName(src));
}

bool VM::iterNext(ObjIter* it, Value& out) {
    Value s = it->src;
    switch (s.o->type) {
        case OT::List: { auto& v = ((ObjList*)s.o)->v; if (it->i >= (int64_t)v.size()) return false; out = v[it->i++]; return true; }
        case OT::Dict: { auto& k = ((ObjDict*)s.o)->keys; if (it->i >= (int64_t)k.size()) return false; out = k[it->i++]; return true; }
        case OT::Range: { auto* r = (ObjRange*)s.o; if (it->i >= r->size()) return false; out = Value::num(r->start + (it->i++) * r->step); return true; }
        case OT::Gen: return resumeGen((ObjGen*)s.o, out);
        case OT::Bytes: { auto& d = ((ObjBytes*)s.o)->data; if (it->i >= (int64_t)d.size()) return false; out = Value::num((unsigned char)d[it->i++]); return true; }
        case OT::Lazy: {
            auto* z = (ObjLazy*)s.o;
            if (z->done) return false;
            auto nextOf = [&](size_t i, Value& x) { return iterNext((ObjIter*)z->its[i].o, x); };
            switch (z->kind) {
                case ObjLazy::Map: {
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
                        if (!nextOf(i, x)) { roots.pop_back(); z->done = true; return false; }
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
            }
            return false;
        }
        case OT::Str: {
            auto& str_ = ((ObjStr*)s.o)->s;
            if (it->i >= (int64_t)str_.size()) return false;
            size_t st = it->i, e = st + 1;
            while (e < str_.size() && ((unsigned char)str_[e] & 0xC0) == 0x80) e++;
            it->i = e;
            out = strv(str_.substr(st, e - st));
            return true;
        }
        case OT::Inst: {
            Value* m = ((ObjInst*)s.o)->cls->lookup(str("__next__"));
            if (!m) return false;
            // StopIteration ends the loop; the VM state (frames, stack, try-blocks) goes back to before the call
            size_t fr = frames.size(), st = sp, hd = handlers.size();
            try {
                out = callValue(*m, 1, &s);
                return true;
            } catch (VxError& e) {
                if (!isStopIteration(e)) throw;
                out = Value::nil();
                if (e.payload.isObj()) { auto& fl = ((ObjInst*)e.payload.o)->fields; auto v = fl.find(str("value")); if (v != fl.end()) out = v->second; }
                closeUpvals(st);
                frames.resize(fr); sp = st; handlers.resize(hd);
                return false;
            }
        }
        default: return false;
    }
}

bool VM::contains(Value c, Value item) {
    if (c.isObj()) switch (c.o->type) {
        case OT::List: { auto& v = ((ObjList*)c.o)->v; for (size_t i = 0; i < v.size(); i++) if (equal(v[i], item)) return true; return false; }      // __eq__ may change the list
        case OT::Bytes: {
            auto& d = ((ObjBytes*)c.o)->data;
            if (item.isNum()) { int64_t b = intArg(item, "in"); return b >= 0 && b < 256 && d.find((char)b) != std::string::npos; }
            if (item.isObj() && item.o->type == OT::Bytes) return d.find(((ObjBytes*)item.o)->data) != std::string::npos;
            fail("TypeError", "a bytes-like object or int is required");
        }
        case OT::Dict: return ((ObjDict*)c.o)->find(item) != nullptr;
        case OT::Str:
            if (!item.isObj() || item.o->type != OT::Str) error("'in <str>' requires a str on the left");
            return ((ObjStr*)c.o)->s.find(((ObjStr*)item.o)->s) != std::string::npos;
        case OT::Range: {
            if (!item.isNum()) return false;
            auto* r = (ObjRange*)c.o;
            double k = (item.n - r->start) / r->step;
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
            while (!hit && iterNext((ObjIter*)it.o, x)) hit = equal(x, item);
            roots.pop_back();
            return hit;
        }
        case OT::Gen: case OT::Lazy: case OT::Iter: {
            Value it = iterate(c);
            roots.push_back(it);
            Value x;
            bool hit = false;
            while (!hit && iterNext((ObjIter*)it.o, x)) hit = equal(x, item);
            roots.pop_back();
            return hit;
        }
        default: break;
    }
    fail("TypeError", std::string("'in' is not supported for type ") + typeName(c));
}

std::string percentFormat(VM& vm, const std::string& fmt, Value args);

Value VM::binary(int op, Value a, Value b) {
    if (op >= B_AND && op <= B_SHR && ((a.isObj() && a.o->type == OT::BigInt) || (b.isObj() && b.o->type == OT::BigInt)) && isIntLike(a) && isIntLike(b)) return bigBits(*this, op, a, b);
    // sequence * huge int: the result could never fit (Python: OverflowError)
    if (op == B_MUL && b.isObj() && b.o->type == OT::BigInt && a.isObj() && (a.o->type == OT::Str || a.o->type == OT::List || a.o->type == OT::Bytes))
        fail("OverflowError", std::string(typeName(a)) + " repetition count too large: result would be too long");
    if (op == B_MUL && a.isObj() && a.o->type == OT::BigInt && b.isObj() && (b.o->type == OT::Str || b.o->type == OT::List || b.o->type == OT::Bytes))
        fail("OverflowError", std::string(typeName(b)) + " repetition count too large: result would be too long");
    // exact integers outside ±2^53
    if ((a.isObj() && a.o->type == OT::BigInt) || (b.isObj() && b.o->type == OT::BigInt)) {
        Value r;
        if (op != B_DIV && bigArith(*this, op, a, b, r)) return r;
        bool aNum = a.isNum() || a.isBool() || (a.isObj() && a.o->type == OT::BigInt), bNum = b.isNum() || b.isBool() || (b.isObj() && b.o->type == OT::BigInt);
        if (aNum && bNum) {          // mixed with a float, true division, negative power → float result
            if (op >= B_AND && op <= B_SHR) fail("OverflowError", "bit operations on integers beyond 2^53 are not supported yet");
            return binary(op, Value::fnum(numArg(a, "")), Value::fnum(numArg(b, "")));
        }
    }
    if (a.isNum() && b.isNum()) {
        double x = a.n, y = b.n;
        bool fl = a.fl || b.fl;     // int op int → int; anything with a float → float (like Python)
        if (!fl && (op == B_ADD || op == B_SUB || op == B_MUL || op == B_POW)) {
            double r = op == B_ADD ? x + y : op == B_SUB ? x - y : op == B_MUL ? x * y : std::pow(x, y);
            if (std::fabs(r) >= 9007199254740992.0 && x == std::floor(x) && y == std::floor(y) && (op != B_POW || y >= 0)) {
                Value out;
                if (bigArith(*this, op, a, b, out)) return out;     // exact result
            }
        }
        switch (op) {
            case B_ADD: return Value::numf(x + y, fl);
            case B_SUB: return Value::numf(x - y, fl);
            case B_MUL: return Value::numf(x * y, fl);
            case B_DIV: if (y == 0) fail("ZeroDivisionError", "division by zero"); return Value::fnum(x / y);
            case B_IDIV: if (y == 0) fail("ZeroDivisionError", "integer division or modulo by zero"); return Value::numf(std::floor(x / y), fl);
            case B_MOD: { if (y == 0) fail("ZeroDivisionError", "integer division or modulo by zero"); double r = std::fmod(x, y); if (r != 0 && ((r < 0) != (y < 0))) r += y; return Value::numf(r, fl); }
            case B_POW: return Value::numf(std::pow(x, y), fl || y < 0 || y != std::floor(y));
            case B_AND: case B_OR: case B_XOR: case B_SHL: case B_SHR: {
                if (fl) fail("TypeError", std::string("unsupported operand type(s) for ") + (op == B_AND ? "&" : op == B_OR ? "|" : op == B_XOR ? "^" : op == B_SHL ? "<<" : ">>") + ": '" + typeName(a) + "' and '" + typeName(b) + "'");
                int64_t p = intArg(a, "bit operator"), q = intArg(b, "bit operator");
                if ((op == B_SHL || op == B_SHR) && q < 0) fail("ValueError", "negative shift count");
                if (op == B_SHL && (q > 52 || std::fabs((double)p * (double)(1LL << q)) >= 9007199254740992.0)) return bigBits(*this, op, a, b);
                if (op == B_SHR && q > 62) return Value::num(p < 0 ? -1 : 0);
                int64_t r = op == B_AND ? (p & q) : op == B_OR ? (p | q) : op == B_XOR ? (p ^ q)
                          : op == B_SHL ? (int64_t)((uint64_t)p << q) : (p >> q);
                return Value::num((double)r);
            }
            case B_MATMUL: break;
        }
    }
    // Vec3: + - with a vector, * / with a number, * with a vector (per component)
    if ((a.isObj() && a.o->type == OT::Vec) || (b.isObj() && b.o->type == OT::Vec)) {
        auto V = [](Value v) { return (ObjVec*)v.o; };
        bool av = a.isObj() && a.o->type == OT::Vec, bv = b.isObj() && b.o->type == OT::Vec;
        if (av && bv) {
            auto *p = V(a), *q = V(b);
            if (op == B_ADD) return vec(p->x + q->x, p->y + q->y, p->z + q->z);
            if (op == B_SUB) return vec(p->x - q->x, p->y - q->y, p->z - q->z);
            if (op == B_MUL) return vec(p->x * q->x, p->y * q->y, p->z * q->z);
        } else if (av && b.isNum()) {
            auto* p = V(a); double k = b.n;
            if (op == B_MUL) return vec(p->x * k, p->y * k, p->z * k);
            if (op == B_DIV) { if (k == 0) fail("ZeroDivisionError", "Vec3 division by zero"); return vec(p->x / k, p->y / k, p->z / k); }
        } else if (bv && a.isNum() && op == B_MUL) {
            auto* q = V(b); double k = a.n;
            return vec(q->x * k, q->y * k, q->z * k);
        }
    }
    // sets: | & - ^
    if (a.isObj() && b.isObj() && a.o->type == OT::Dict && b.o->type == OT::Dict && ((ObjDict*)a.o)->isSet && ((ObjDict*)b.o)->isSet
        && (op == B_OR || op == B_AND || op == B_SUB || op == B_XOR)) {
        auto* x = (ObjDict*)a.o; auto* y = (ObjDict*)b.o;
        NativeScope ns(*this);
        ObjDict* r = dict(); r->isSet = true;
        const ValVec xk = x->keys, yk = y->keys;        // copies: __hash__/__eq__ of the items may change the sets
        if (op == B_OR) { for (auto& k : xk) r->set(k, Value::nil()); for (auto& k : yk) r->set(k, Value::nil()); }
        else if (op == B_AND) { for (auto& k : xk) if (y->find(k)) r->set(k, Value::nil()); }
        else if (op == B_SUB) { for (auto& k : xk) if (!y->find(k)) r->set(k, Value::nil()); }
        else { for (auto& k : xk) if (!y->find(k)) r->set(k, Value::nil()); for (auto& k : yk) if (!x->find(k)) r->set(k, Value::nil()); }
        r->frozen = x->frozen;
        return Value::obj(r);
    }
    if (op == B_OR && a.isObj() && b.isObj() && a.o->type == OT::Dict && b.o->type == OT::Dict && !((ObjDict*)a.o)->isSet && !((ObjDict*)b.o)->isSet) {
        NativeScope ns(*this);
        ObjDict* r = dict();                        // dict | dict: merged copy, the right side wins
        for (ObjDict* s : {(ObjDict*)a.o, (ObjDict*)b.o}) { const ValVec k = s->keys, v = s->vals; for (size_t i = 0; i < k.size(); i++) r->set(k[i], v[i]); }
        return Value::obj(r);
    }
    if (a.isBool() && b.isBool() && (op == B_AND || op == B_OR || op == B_XOR)) return Value::boolean(op == B_AND ? a.b && b.b : op == B_OR ? a.b || b.b : a.b != b.b);
    if ((a.isNum() || a.isBool()) && (b.isNum() || b.isBool())) return binary(op, a.isNum() ? a : Value::num(numArg(a, "")), b.isNum() ? b : Value::num(numArg(b, "")));
    static const char* names[] = {"__add__", "__sub__", "__mul__", "__truediv__", "__floordiv__", "__mod__", "__pow__", "__matmul__", "__and__", "__or__", "__xor__", "__lshift__", "__rshift__"};
    static const char* rnames[] = {"__radd__", "__rsub__", "__rmul__", "__rtruediv__", "__rfloordiv__", "__rmod__", "__rpow__", "__rmatmul__", "__rand__", "__ror__", "__rxor__", "__rlshift__", "__rrshift__"};
    bool done = false;
    Value r = instanceOp(a, names[op], b, done);
    if (done && !isNotImpl(r)) return r;
    bool declined = done;
    if (!(a.isObj() && b.isObj() && a.o->type == OT::Inst && b.o->type == OT::Inst && ((ObjInst*)a.o)->cls == ((ObjInst*)b.o)->cls)) {
        r = instanceOp(b, rnames[op], a, done);      // reflected operand (not for two instances of the same class, like Python)
        if (done && !isNotImpl(r)) return r;
        declined = declined || done;
    }
    if (declined) {                                  // a dunder returned NotImplemented
        static const char* sym[] = {"+", "-", "*", "/", "//", "%", "**", "@", "&", "|", "^", "<<", ">>"};
        fail("TypeError", std::string("unsupported operand type(s) for ") + sym[op] + ": '" + typeName(a) + "' and '" + typeName(b) + "'");
    }
    if (a.isObj() && a.o->type == OT::Bytes) {
        auto& d = ((ObjBytes*)a.o)->data;
        if (op == B_ADD && b.isObj() && b.o->type == OT::Bytes) {
            auto& e = ((ObjBytes*)b.o)->data;
            if (d.size() + e.size() > limits.maxString) error("bytes object too large");
            return bytes(d + e);
        }
        if (op == B_MUL && b.isNum()) {
            int64_t n = intArg(b, "*");
            if (n <= 0) return bytes("");
            if (!d.empty() && (uint64_t)n > limits.maxString / d.size()) error("bytes object too large");
            budget((int64_t)(n * d.size() / 256) + 1);
            std::string t; t.reserve(d.size() * n); for (int64_t i = 0; i < n; i++) t += d;
            return bytes(t);
        }
    }
    if (a.isObj() && a.o->type == OT::Str) {
        auto& s = ((ObjStr*)a.o)->s;
        if (op == B_ADD) {
            std::string t = s + toStr(b);
            return strv(t);
        }
        if (op == B_MUL && b.isNum()) {
            int64_t n = intArg(b, "*");
            if (n <= 0) return strv("");
            if (!s.empty() && (uint64_t)n > limits.maxString / s.size()) error("String would be too long");     // no overflow in the multiplication
            budget((int64_t)(n * s.size() / 256) + 1);
            std::string t; t.reserve(s.size() * n); for (int64_t i = 0; i < n; i++) t += s;
            return strv(t);
        }
        if (op == B_MOD) return strv(percentFormat(*this, s, b));
    }
    if (op == B_ADD && b.isObj() && b.o->type == OT::Str && (a.isNum() || a.isBool() || a.isNil())) return strv(toStr(a) + ((ObjStr*)b.o)->s);
    if (a.isObj() && a.o->type == OT::List) {
        auto* l = (ObjList*)a.o;
        if (op == B_ADD && b.isObj() && b.o->type == OT::List) {
            ObjList* r2 = list(); r2->tuple = l->tuple;
            if (l->v.size() + ((ObjList*)b.o)->v.size() > limits.maxCollection) error("List would be too long");
            budget((int64_t)(l->v.size() + ((ObjList*)b.o)->v.size()) / 32 + 1);
            r2->v = l->v; r2->v.insert(r2->v.end(), ((ObjList*)b.o)->v.begin(), ((ObjList*)b.o)->v.end());
            return Value::obj(r2);
        }
        if (op == B_MUL && b.isNum()) {
            int64_t n = intArg(b, "*");
            ObjList* r2 = list(); r2->tuple = l->tuple;
            if (n > 0) {
                if (!l->v.empty() && (uint64_t)n > limits.maxCollection / l->v.size()) error("List would be too long");
                budget((int64_t)(n * l->v.size()) / 32 + 1);
                for (int64_t i = 0; i < n; i++) r2->v.insert(r2->v.end(), l->v.begin(), l->v.end());
            }
            return Value::obj(r2);
        }
    }
    if (op == B_MUL && a.isNum() && b.isObj() && (b.o->type == OT::List || b.o->type == OT::Str)) return binary(op, b, a);
    static const char* sym[] = {"+", "-", "*", "/", "//", "%", "**", "@", "&", "|", "^", "<<", ">>"};
    fail("TypeError", std::string("Operator ") + sym[op] + " is not supported for: " + typeName(a) + " and " + typeName(b));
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

void VM::enterClosure(ObjClosure* cl, size_t base, size_t ret, int argc, const KwArgs* kw, bool init) {
    budget(8);
    if ((int)frames.size() >= std::min(limits.maxDepth, 1000)) error("Maximum recursion depth exceeded (limit " + std::to_string(limits.maxDepth) + ")");
    ObjFunc* f = cl->fn;
    if (base + f->nlocals + 64 >= STACK_MAX) error("Stack overflow");
    if (argc == f->fastArgc && !kw) [[likely]] {
        // common case: exact positional arguments – only clear the other locals and push the frame
        for (size_t i = (size_t)argc; i < (size_t)f->nlocals; i++) stack[base + i] = Value::nil();
        sp = base + f->nlocals;
        frames.push_back({cl, f->code.data(), (uint32_t)base, (uint32_t)ret, init});
        return;
    }
    const int self = f->isMethod ? 1 : 0;
    size_t n = (size_t)f->nparams;
    size_t npos = (size_t)f->npos;          // positional parameters (the ones after * are keyword-only)
    Value extra = Value::nil(), extraKw = Value::nil();
    if ((size_t)argc > npos) {
        if (f->varargs < 0) fail("TypeError", f->name + "() takes " + std::to_string(f->npos - self) + " arguments, got " + std::to_string(argc - self));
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
            while (k < n && f->paramNames[k] != name) k++;
            if (k == n) {
                if (f->varkw < 0) fail("TypeError", f->name + "() got an unexpected keyword argument '" + name->s + "'");
                if (extraKw.isNil()) { ObjDict* d = dict(); extraKw = Value::obj(d); if (!extra.isNil()) roots.push_back(extra); roots.push_back(extraKw); }
                ((ObjDict*)extraKw.o)->set(Value::obj(name), v);
                continue;
            }
            if (set[k]) fail("TypeError", f->name + "() got multiple values for argument '" + name->s + "'");
            stack[base + k] = v; set[k] = true;
        }
        if (!extraKw.isNil()) { roots.pop_back(); if (!extra.isNil()) roots.pop_back(); }
    }
    for (size_t i = argc; i < n; i++) {
        if (!set.empty() && set[i]) continue;
        if (f->defIdx[i] >= 0) stack[base + i] = cl->defaults[f->defIdx[i]];
        else fail("TypeError", f->name + "() missing required argument '" + f->paramNames[i]->s + "'");
    }
    for (size_t i = n; i < (size_t)f->nlocals; i++) stack[base + i] = Value::nil();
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
    }
}

void VM::callAt(size_t callee, int argc, const KwArgs* kw, bool) {
    Value fn = stack[callee];
    if (!fn.isObj()) fail("TypeError", std::string("Not callable: ") + typeName(fn));
    switch (fn.o->type) {
        case OT::Closure: enterClosure((ObjClosure*)fn.o, callee + 1, callee, argc, kw, false); return;
        case OT::Inst: {        // callable object: obj(...) → obj.__call__(...)
            static const char* CALL = "__call__";
            ObjStr*& key = nameCache[CALL];
            if (!key) key = str(CALL);
            Value* m = ((ObjInst*)fn.o)->cls->lookup(key);
            if (!m) fail("TypeError", "'" + ((ObjInst*)fn.o)->cls->name->s + "' object is not callable");
            if (m->isObj() && m->o->type == OT::Closure) { enterClosure((ObjClosure*)m->o, callee, callee, argc + 1, kw, false); return; }
            fail("TypeError", "__call__ must be a method");
        }
        case OT::Native: {
            auto* nf = (ObjNative*)fn.o;
            Value r;
            { NativeScope ns(*this); r = nf->fn(*this, argc, &stack[callee + 1], kw); }
            sp = callee;
            push(r);
            return;
        }
        case OT::Bound: {
            auto* b = (ObjBound*)fn.o;
            Value m = b->method;
            stack[callee] = b->self;
            if (m.isObj() && m.o->type == OT::Closure) { enterClosure((ObjClosure*)m.o, callee, callee, argc + 1, kw, false); return; }
            if (m.isObj() && m.o->type == OT::Native) {
                Value r;
                { NativeScope ns(*this); r = ((ObjNative*)m.o)->fn(*this, argc + 1, &stack[callee], kw); }
                sp = callee; push(r); return;
            }
            error("Invalid method");
        }
        case OT::Class: {
            auto* c = (ObjClass*)fn.o;
            if (c->flags) [[unlikely]] {            // __new__, an exception, a metaclass
                Value r = Value::nil();
                bool done = false;
                if (c->meta) {
                    if (Value* m = c->meta->lookup(str("__call__"))) {
                        std::vector<Value> a{fn};
                        a.insert(a.end(), stack.begin() + callee + 1, stack.begin() + callee + 1 + argc);
                        r = callValue(*m, argc + 1, a.data(), kw);
                        done = true;
                    }
                }
                if (!done) r = instantiate(c, argc, &stack[callee + 1], kw);
                sp = callee; push(r);
                return;
            }
            ObjInst* in = alloc<ObjInst>(c);
            if (c->fieldHint) in->fields.reserve(c->fieldHint);     // one allocation instead of growing 1, 2, 4, 8
            stack[callee] = Value::obj(in);
            Value* init = c->lookup(s_init);
            if (init && init->isObj() && init->o->type == OT::Closure) { enterClosure((ObjClosure*)init->o, callee, callee, argc + 1, kw, true); return; }
            if (init && init->isObj() && init->o->type == OT::Native) {
                { NativeScope ns(*this); ((ObjNative*)init->o)->fn(*this, argc + 1, &stack[callee], kw); }
                sp = callee; push(Value::obj(in)); return;
            }
            if (argc > 0 || (kw && !kw->empty())) fail("TypeError", c->name->s + "() takes no arguments (no __init__)");
            sp = callee; push(Value::obj(in));
            return;
        }
        default: fail("TypeError", std::string("Not callable: ") + typeName(fn));
    }
}

/** cls(...) the general way: __new__, then __init__ when the result is an instance of the class. */
Value VM::instantiate(ObjClass* c, int argc, Value* args, const KwArgs* kw) {
    std::vector<Value> a{Value::obj(c)};
    a.insert(a.end(), args, args + argc);
    Value* nw = c->flags & ObjClass::F_NEW ? c->lookup(str("__new__")) : nullptr;
    Value o;
    if (nw) {
        Value fn = nw->isObj() && nw->o->type == OT::Desc ? ((ObjDesc*)nw->o)->fn : *nw;
        o = callValue(fn, (int)a.size(), a.data(), kw);
        if (!o.isObj() || o.o->type != OT::Inst || !((ObjInst*)o.o)->cls->isSubclassOf(c)) return o;
        c = ((ObjInst*)o.o)->cls;
    } else o = Value::obj(alloc<ObjInst>(c));
    struct Root { VM& vm; Root(VM& v, Value x) : vm(v) { vm.roots.push_back(x); } ~Root() { vm.roots.pop_back(); } } root(*this, o);
    if (c->flags & ObjClass::F_EXC) {            // args are there even when a subclass does not call super().__init__()
        ObjList* t = list(); t->tuple = true;
        t->v.assign(args, args + argc);
        ((ObjInst*)o.o)->fields[str("args")] = Value::obj(t);
    }
    Value* init = c->lookup(s_init);
    if (init) { a[0] = o; callValue(*init, (int)a.size(), a.data(), kw); }
    else if ((argc > 0 || (kw && !kw->empty())) && !nw) fail("TypeError", c->name->s + "() takes no arguments");
    return o;
}

Value VM::callValue(Value fn, int argc, Value* args, const KwArgs* kw) {
    // args may point into the stack: copy them before writing
    std::vector<Value> copy(args, args + argc);
    size_t base = sp;
    push(fn);
    for (auto& a : copy) push(a);
    size_t depth = frames.size();
    callAt(base, argc, kw, false);
    if (frames.size() > depth) execute(depth);
    Value r = stack[base];
    sp = base;
    return r;
}

Value VM::call(Value fn, const std::vector<Value>& args) {
    bool top = frames.empty();
    if (top) { instructionsLeft = limits.instructionsPerRun; handlers.clear(); }
    try {
        return callValue(fn, (int)args.size(), const_cast<Value*>(args.data()));
    } catch (...) {
        if (top) { closeUpvals(0); frames.clear(); handlers.clear(); sp = 0; }
        throw;
    }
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
    if (g->running) fail("ValueError", "generator already executing");
    if (g->done) {
        if (thr) throwValue(*thr);
        out = g->retval;
        g->retval = Value::nil();
        return false;
    }
    if (g->ip == 0 && !send.isNil() && !thr) fail("TypeError", "can't send non-None value to a just-started generator");
    Value thrown = thr ? *thr : Value::nil();
    if (g->inYieldFrom && (thr || !send.isNil()) && !g->saved.empty()) {
        // suspended in `yield from`: send()/throw() go to the inner generator first (PEP 380)
        Value itv = g->saved.back();
        Value inner = itv.isObj() && itv.o->type == OT::Iter ? ((ObjIter*)itv.o)->src : Value::nil();
        if (inner.isObj() && inner.o->type == OT::Gen) {
            Value x;
            bool has;
            roots.push_back(Value::obj(g));
            size_t fr = frames.size(), st = sp, hd = handlers.size();
            try {
                has = resumeGen((ObjGen*)inner.o, x, send, thr);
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
            if (!thr || thr != &thrown) { ((ObjGen*)inner.o)->retval = x; thr = nullptr; }     // the inner one returned: its value becomes the value of `yield from`
            if (!thr) send = Value::nil();
        } else if (!thr) send = Value::nil();
    }
    if (frames.size() >= (size_t)std::min(limits.maxDepth, 1000)) error("Maximum recursion depth exceeded (limit " + std::to_string(limits.maxDepth) + ")");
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
    for (auto& h : g->handlers) handlers.push_back({me, h.stack + base, h.target});
    g->handlers.clear();
    if (thr) {
        // throw(): raise at the suspended yield. Same steps as the handler search in execute(), done here so the
        // interpreter loop carries no extra check.
        if (thrown.isObj() && thrown.o->type == OT::Class) thrown = callValue(thrown, 0, nullptr);
        if (!(thrown.isObj() && thrown.o->type == OT::Inst)) thrown = makeError("Error", toStr(thrown));
        genThrow = thrown;                       // rooted while the frame runs
        if (handlers.empty() || handlers.back().frame != me) {
            // no try-block in the generator: it ends and the exception goes to the caller
            closeUpvals(base);
            frames.pop_back();
            sp = ret;
            g->done = true;
            g->saved.clear();
            genThrow = Value::nil();
            throwValue(thrown);
        }
        Handler h = handlers.back();
        handlers.pop_back();
        closeUpvals(h.stack);
        sp = h.stack;
        curExc = thrown;
        push(thrown);
        genThrow = Value::nil();
        frames.back().ip = g->cl->fn->code.data() + h.target;
    } else if (!first && !g->inYieldFrom) push(send);             // value of the yield expression
    g->running = true;
    try {
        execute(me);
    } catch (VxError& e) {
        g->running = false;
        g->done = true;                          // an exception ends the generator (like Python)
        g->saved.clear();
        if (isStopIteration(e)) fail("RuntimeError", "generator raised StopIteration");      // PEP 479: never ends the caller's loop silently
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

Value VM::importModule(ObjStr* nameStr) {
    const std::string& name = nameStr->s;
    if (Value* m = modules->find(Value::obj(nameStr))) return *m;
    // built-in modules written partly in VX are installed on first import (keeps VM start-up fast)
    if (name == "hashlib") { installHashlib(); return *modules->find(Value::obj(nameStr)); }
    if (installVxModule(name)) return *modules->find(Value::obj(nameStr));
    if (!moduleLoader) fail("ImportError", "Unknown module '" + name + "'");
    for (char c : name) if (!(std::isalnum((unsigned char)c) || c == '_' || c == '.')) fail("ImportError", "Invalid module name '" + name + "'");
    if (name.find("..") != std::string::npos || name.front() == '.' || name.back() == '.') fail("ImportError", "Invalid module name '" + name + "'");
    for (auto& n : importing) if (n == name) fail("ImportError", "Circular import of module '" + name + "'");
    if (importing.size() >= 64) fail("ImportError", "Imports nested too deeply");
    std::string src, path;
    if (!moduleLoader(name, src, path)) fail("ImportError", "No module named '" + name + "'");
    importing.push_back(name);
    struct Pop { std::vector<std::string>& v; ~Pop() { v.pop_back(); } } popGuard{importing};
    ObjDict* mod = dict();
    roots.push_back(Value::obj(mod));
    mod->set(strv("__name__"), strv(name));
    mod->set(strv("__file__"), strv(path));
    ObjDict* saved = compilingGlobals;
    compilingGlobals = mod;
    ObjFunc* fn;
    try { fn = compile(*this, src, path); } catch (...) { compilingGlobals = saved; roots.pop_back(); throw; }
    compilingGlobals = saved;
    roots.push_back(Value::obj(fn));
    ObjClosure* cl = alloc<ObjClosure>(fn);
    roots.back() = Value::obj(cl);
    try { callValue(Value::obj(cl), 0, nullptr); } catch (...) { roots.pop_back(); roots.pop_back(); throw; }
    roots.pop_back();
    modules->set(Value::obj(nameStr), Value::obj(mod));    // cached: the module runs only once
    roots.pop_back();
    return Value::obj(mod);
}

std::string VM::check(const std::string& source) {
    try { VM vm; compile(vm, source, "check"); return ""; } catch (VxError& e) { return e.full(); }
}

Value VM::global(const std::string& name) { Value* v = globals->find(strv(name)); return v ? *v : Value::nil(); }
bool VM::hasGlobal(const std::string& name) { return globals->find(strv(name)) != nullptr; }
void VM::setGlobal(const std::string& name, Value v) { globals->set(strv(name), v); }
void VM::defineNative(const std::string& name, NativeFn fn) { setGlobal(name, Value::obj(alloc<ObjNative>(name, std::move(fn)))); }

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

void VM::execute(size_t stopDepth) {
    CallFrame* f = &frames.back();
    const uint32_t* ip = f->ip;
    Value* slots = &stack[f->base];
    std::vector<Value>* consts = &f->cl->fn->consts;

#define RELOAD() do { f = &frames.back(); ip = f->ip; slots = &stack[f->base]; consts = &f->cl->fn->consts; G = f->cl->fn->globals ? f->cl->fn->globals : globals; } while (0)
#define SAVE() (f->ip = ip)
#define KSTR(i) ((ObjStr*)(*consts)[i].o)

    ObjDict* G = frames.back().cl->fn->globals ? frames.back().cl->fn->globals : globals;   // globals of the running function's module
    int tick = 64;      // the budget is charged every 64 instructions (a local counter in a register: cheap)
    while (true) {
        try {
            while (true) {
                if (--tick == 0) [[unlikely]] { tick = 64; SAVE(); budget(64); }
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
                        if (v.t == VT::Obj && v.o->type == OT::Str) [[unlikely]] ((ObjStr*)v.o)->owned = false;   // copied: no longer only in this slot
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
                        if (c) [[likely]] {
                            ObjDict* d = (c & 0x80000000u) ? globals : G;
                            uint32_t i = (c & 0x7FFFFFFFu) - 1;
                            if (i < d->keys.size() && d->keys[i].o == key.o) { push(d->vals[i]); break; }
                        }
                        size_t i = G->slot(key);
                        uint32_t tag = 0;
                        ObjDict* d = G;
                        if (i == SIZE_MAX && G != globals) { i = globals->slot(key); d = globals; tag = 0x80000000u; }
                        if (i == SIZE_MAX) { SAVE(); fail("NameError", "Name '" + KSTR(arg)->s + "' is not defined"); }
                        gc_[arg] = (uint32_t)(i + 1) | tag;
                        push(d->vals[i]);
                        break;
                    }
                    case OP_SET_GLOBAL: {
                        auto& gc_ = f->cl->fn->gcache;
                        if (gc_.size() <= arg) gc_.resize(f->cl->fn->consts.size(), 0);
                        uint32_t c = gc_[arg];
                        const Value& key = (*consts)[arg];
                        if (c && !(c & 0x80000000u) && c <= G->keys.size() && G->keys[c - 1].o == key.o) [[likely]] { G->vals[c - 1] = pop(); break; }
                        G->set(key, pop());
                        size_t i = G->slot(key);
                        if (i != SIZE_MAX) gc_[arg] = (uint32_t)(i + 1);
                        break;
                    }
                    case OP_GET_UPVAL: {
                        const Value& v = *f->cl->up[arg]->loc;
                        if (v.t == VT::Obj && v.o->type == OT::Str) [[unlikely]] ((ObjStr*)v.o)->owned = false;
                        push(v);
                        break;
                    }
                    case OP_SET_UPVAL: *f->cl->up[arg]->loc = pop(); break;
                    case OP_GET_ATTR: { SAVE(); Value o = pop(); push(getAttr(o, KSTR(arg))); break; }
                    case OP_SET_ATTR: {
                        Value v = pop(), o = pop();
                        if (o.isObj() && o.o->type == OT::Inst && !((ObjInst*)o.o)->cls->anyProp()) [[likely]] {
                            auto* in = (ObjInst*)o.o;            // plain instance field (no property in the class)
                            in->fields[KSTR(arg)] = v;
                            if (in->fields.size() > in->cls->fieldHint && in->fields.size() <= 64) in->cls->fieldHint = (uint32_t)in->fields.size();
                            break;
                        }
                        SAVE();
                        setAttr(o, KSTR(arg), v);
                        break;
                    }
                    case OP_GET_INDEX: { SAVE(); Value i = pop(); Value o = pop(); push(getIndex(o, i)); break; }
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
                        if (o.isObj() && o.o->type == OT::List && !((ObjList*)o.o)->tuple) {
                            auto& v = ((ObjList*)o.o)->v;
                            v.erase(v.begin() + normIndex(*this, intArg(i, "index"), (int64_t)v.size()));
                        } else if (o.isObj() && o.o->type == OT::Dict) {
                            if (((ObjDict*)o.o)->frozen) fail("TypeError", std::string("'") + typeName(o) + "' object doesn't support item deletion");
                            if (!((ObjDict*)o.o)->erase(i)) failKey(i, "Key not found: " + toStr(i, true));
                        } else if (o.isObj() && o.o->type == OT::Inst) {
                            bool done = false;
                            instanceOp(o, "__delitem__", i, done);
                            if (!done) fail("TypeError", "'" + std::string(typeName(o)) + "' object doesn't support item deletion");
                            RELOAD();
                        } else error("del works on lists and dicts");
                        break;
                    }
                    case OP_SLICE: {
                        SAVE();
                        Value st = pop(), hi = pop(), lo = pop(), o = pop();
                        int64_t step = st.isNil() ? 1 : intArg(st, "slice step");
                        if (step == 0) fail("ValueError", "Slice step cannot be zero");
                        // Python's index rules: [a:b:k]
                        auto indices = [&](int64_t n) {
                            auto bound = [&](Value b, int64_t def, int64_t lowCl, int64_t highCl) {
                                if (b.isNil()) return def;
                                int64_t k = intArg(b, "slice");
                                if (k < 0) k += n;
                                return std::max(lowCl, std::min(highCl, k));
                            };
                            std::vector<int64_t> out;
                            if (step > 0) { int64_t a = bound(lo, 0, 0, n), b = bound(hi, n, 0, n); for (int64_t i = a; i < b; i += step) out.push_back(i); }
                            else { int64_t a = bound(lo, n - 1, -1, n - 1), b = bound(hi, -1, -1, n - 1); for (int64_t i = a; i > b; i += step) out.push_back(i); }
                            return out;
                        };
                        if (o.isObj() && o.o->type == OT::List) {
                            auto& v = ((ObjList*)o.o)->v;
                            ObjList* r = list(); r->tuple = ((ObjList*)o.o)->tuple;
                            if (step == 1) {
                                int64_t n = (int64_t)v.size();
                                auto ix = indices(n);
                                if (!ix.empty()) r->v.assign(v.begin() + ix.front(), v.begin() + ix.back() + 1);
                            } else for (int64_t i : indices((int64_t)v.size())) r->v.push_back(v[i]);
                            push(Value::obj(r));
                        } else if (o.isObj() && o.o->type == OT::Bytes) {
                            auto& d = ((ObjBytes*)o.o)->data;
                            std::string r;
                            for (int64_t i : indices((int64_t)d.size())) r += d[i];
                            push(bytes(r));
                        } else if (o.isObj() && o.o->type == OT::Str) {
                            auto& s = ((ObjStr*)o.o)->s;
                            std::vector<size_t> cs;
                            for (size_t k = 0; k < s.size(); k++) if (((unsigned char)s[k] & 0xC0) != 0x80) cs.push_back(k);
                            int64_t n = (int64_t)cs.size();
                            std::string r;
                            for (int64_t i : indices(n)) r += s.substr(cs[i], (i + 1 < n ? cs[i + 1] : s.size()) - cs[i]);
                            push(strv(r));
                        } else if (o.isObj() && o.o->type == OT::Range) {
                            auto* rg = (ObjRange*)o.o;
                            ObjList* r = list();
                            for (int64_t i : indices(rg->size())) r->v.push_back(Value::num(rg->start + i * rg->step));
                            push(Value::obj(r));
                        } else if (opClass(o)) {           // obj[a:b:c] → __getitem__(slice(a, b, c))
                            push(o);
                            Value args[3] = {lo, hi, st};
                            Value sl = callValue(global("slice"), 3, args);
                            push(sl);
                            bool done = false;
                            Value r = instanceOp(o, "__getitem__", sl, done);
                            sp -= 2;
                            if (!done) fail("TypeError", std::string("'") + typeName(o) + "' object is not subscriptable");
                            push(r);
                        } else fail("TypeError", std::string("Slicing is not supported for type ") + typeName(o));
                        break;
                    }
                    case OP_BIN_K: {
                        Value b = (*consts)[arg >> 4], a = pop();
                        if (a.isNum()) [[likely]] {
                            double x = a.n, y = b.n;
                            bool fl = a.fl || b.fl;
                            constexpr double SAFE = 9007199254740992.0;
                            switch (arg & 15) {
                                case B_ADD: { double r = x + y; if (fl || std::fabs(r) < SAFE) [[likely]] { push(Value::numf(r, fl)); continue; } break; }
                                case B_SUB: { double r = x - y; if (fl || std::fabs(r) < SAFE) [[likely]] { push(Value::numf(r, fl)); continue; } break; }
                                case B_MUL: { double r = x * y; if (fl || std::fabs(r) < SAFE) [[likely]] { push(Value::numf(r, fl)); continue; } break; }
                                case B_DIV: if (y != 0) { push(Value::fnum(x / y)); continue; } break;
                                case B_MOD: if (y > 0 && x >= 0 && x < 9007199254740992.0 && x == (int64_t)x && y == (int64_t)y) { push(Value::numf((double)((int64_t)x % (int64_t)y), fl)); continue; } break;
                                default: break;
                            }
                        }
                        SAVE();
                        push(binary(arg & 15, a, b));
                        break;
                    }
                    case OP_AUG_LOCAL: {
                        Value b = pop();
                        Value& a = slots[arg & 0xFFFF];
                        uint32_t op = arg >> 16;
                        if (a.isNum() && b.isNum()) [[likely]] {
                            bool fl = a.fl || b.fl;
                            double r = op == B_ADD ? a.n + b.n : op == B_SUB ? a.n - b.n : op == B_MUL ? a.n * b.n : 0;
                            if ((op == B_ADD || op == B_SUB || op == B_MUL) && (fl || std::fabs(r) < 9007199254740992.0)) { a.n = r; a.fl = fl; break; }
                        }
                        if (op == B_ADD && a.t == VT::Obj && a.o->type == OT::Str && b.isObj() && b.o->type == OT::Str) {
                            auto* x = (ObjStr*)a.o;
                            const std::string& y = ((ObjStr*)b.o)->s;
                            if (x->owned && !x->interned) {                   // only this slot holds it: append in place
                                if (x->s.size() + y.size() > limits.maxString) { SAVE(); error("String is too long"); }
                                x->s += y;
                                x->hashed = false;
                                strBytes += y.size();
                                if (strBytes >= nextGcBytes) gcPending = true;
                                break;
                            }
                            SAVE();
                            Value r = binary((int)op, a, b);
                            if (r.isObj() && r.o->type == OT::Str && !((ObjStr*)r.o)->interned) ((ObjStr*)r.o)->owned = true;   // new object, only in this slot
                            slots[arg & 0xFFFF] = r;
                            break;
                        }
                        SAVE();
                        Value r = binary((int)op, a, b);
                        slots[arg & 0xFFFF] = r;
                        break;
                    }
                    case OP_CMP_K: {
                        Value b = (*consts)[arg >> 4], a = pop();
                        if (a.isNum()) [[likely]] {
                            double x = a.n, y = b.n;
                            bool r;
                            switch (arg & 15) {
                                case C_LT: r = x < y; break; case C_GT: r = x > y; break;
                                case C_LE: r = x <= y; break; case C_GE: r = x >= y; break;
                                case C_EQ: r = x == y; break; default: r = x != y;
                            }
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
                        if (o.isObj() && o.o->type == OT::Inst) {
                            auto& fl = ((ObjInst*)o.o)->fields;
                            auto it = fl.find(name);
                            if (it != fl.end()) { push(it->second); break; }
                        } else if (o.isObj() && o.o->type == OT::Vec && name->s.size() == 1) {
                            auto* w = (ObjVec*)o.o;
                            char c = name->s[0];
                            if (c == 'x') { push(Value::num(w->x)); break; }
                            if (c == 'y') { push(Value::num(w->y)); break; }
                            if (c == 'z') { push(Value::num(w->z)); break; }
                        }
                        SAVE();
                        if (o.isObj() && o.o->type == OT::Str) ((ObjStr*)o.o)->owned = false;   // a bound method may keep it
                        push(getAttr(o, name));
                        break;
                    }
                    case OP_FOR_LOCAL: {
                        uint32_t target = *ip++;
                        auto* it = (ObjIter*)slots[arg & 0xFFF].o;
                        Value& var = slots[arg >> 12];
                        if (it->src.isObj() && it->src.o->type == OT::Range) [[likely]] {
                            auto* r = (ObjRange*)it->src.o;
                            double v = r->start + (double)it->i * r->step;
                            if (r->step > 0 ? v < r->stop : v > r->stop) { it->i++; var = Value::num(v); }
                            else ip = f->cl->fn->code.data() + target;
                            break;
                        }
                        if (it->src.isObj() && it->src.o->type == OT::List) {
                            auto& lv = ((ObjList*)it->src.o)->v;
                            if (it->i < (int64_t)lv.size()) var = lv[it->i++];
                            else ip = f->cl->fn->code.data() + target;
                            break;
                        }
                        SAVE();
                        Value x;
                        if (iterNext(it, x)) slots[arg >> 12] = x;
                        else ip = f->cl->fn->code.data() + target;
                        break;
                    }
                    case OP_BIN: {
                        Value b = pop(), a = pop();
                        if (a.isNum() && b.isNum()) [[likely]] {
                            double x = a.n, y = b.n;
                            bool fl = a.fl || b.fl;
                            constexpr double SAFE = 9007199254740992.0;
                            switch (arg) {
                                case B_ADD: { double r = x + y; if (fl || std::fabs(r) < SAFE) [[likely]] { push(Value::numf(r, fl)); continue; } break; }
                                case B_SUB: { double r = x - y; if (fl || std::fabs(r) < SAFE) [[likely]] { push(Value::numf(r, fl)); continue; } break; }
                                case B_MUL: { double r = x * y; if (fl || std::fabs(r) < SAFE) [[likely]] { push(Value::numf(r, fl)); continue; } break; }
                                case B_DIV: if (y != 0) { push(Value::fnum(x / y)); continue; } break;
                                case B_IDIV: if (y != 0) { push(Value::numf(std::floor(x / y), fl)); continue; } break;
                                case B_MOD: if (y != 0) {
                                    double r = (y > 0 && x >= 0 && x < 9007199254740992.0 && y < 9007199254740992.0 && x == (int64_t)x && y == (int64_t)y)
                                        ? (double)((int64_t)x % (int64_t)y) : std::fmod(x, y);
                                    if (r != 0 && ((r < 0) != (y < 0))) r += y;
                                    push(Value::numf(r, fl)); continue;
                                } break;
                                default: break;
                            }
                        }
                        SAVE();
                        if (a.isObj() && a.o->type == OT::Inst && inlineBinop(arg, a, b)) { RELOAD(); break; }
                        sp += 2;                        // operands stay visible to the GC while a method runs
                        a = binary(arg, a, b);
                        sp -= 2;
                        push(a);
                        break;
                    }
                    case OP_NEG: {
                        Value a = pop();
                        if (a.isNum()) { push(Value::numf(-a.n, a.fl)); break; }
                        SAVE();
                        if (a.isObj() && a.o->type == OT::Vec) { auto* w = (ObjVec*)a.o; push(vec(-w->x, -w->y, -w->z)); break; }
                        if (a.isObj() && a.o->type == OT::BigInt) { push(binary(B_SUB, Value::num(0), a)); break; }
                        bool done = false;
                        Value r = instanceOp(a, "__neg__", Value::nil(), done);
                        if (!done) error(std::string("Unary minus is not supported for type ") + typeName(a));
                        push(r);
                        break;
                    }
                    case OP_POS: {
                        if (peek().isObj() && peek().o->type == OT::Inst) {
                            SAVE();
                            bool done = false;
                            Value r = instanceOp(peek(), "__pos__", Value::nil(), done);
                            if (!done) error(std::string("Unary plus is not supported for type ") + typeName(peek()));
                            stack[sp - 1] = r;
                            RELOAD();
                        }
                        break;
                    }
                    case OP_NOT: { Value a = pop(); push(Value::boolean(!truthy(a))); break; }
                    case OP_CMP: {
                        Value b = pop(), a = pop();
                        if (a.isNum() && b.isNum()) {
                            bool r;
                            switch (arg) {
                                case C_LT: r = a.n < b.n; break; case C_GT: r = a.n > b.n; break;
                                case C_LE: r = a.n <= b.n; break; case C_GE: r = a.n >= b.n; break;
                                case C_EQ: r = a.n == b.n; break; default: r = a.n != b.n;
                            }
                            if (arg <= C_NE) {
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
                        if (to < ip && gcPending) { SAVE(); safePoint(); }
                        ip = to;
                        break;
                    }
                    case OP_JUMP_IF_FALSE: { Value c = pop(); if (!(c.t == VT::Bool ? c.b : truthy(c))) ip = f->cl->fn->code.data() + arg; break; }
                    case OP_JUMP_IF_FALSE_KEEP: if (!truthy(peek())) ip = f->cl->fn->code.data() + arg; break;
                    case OP_JUMP_IF_TRUE_KEEP: if (truthy(peek())) ip = f->cl->fn->code.data() + arg; break;
                    case OP_CALL: {
                        SAVE();
                        if (gcPending) safePoint();
                        size_t callee = sp - arg - 1;
                        size_t depth = frames.size();
                        const Value& fv = stack[callee];
                        if (fv.isObj() && fv.o->type == OT::Closure) enterClosure((ObjClosure*)fv.o, callee + 1, callee, (int)arg, nullptr, false);
                        else callAt(callee, (int)arg, nullptr, false);
                        if (frames.size() > depth) RELOAD(); else slots = &stack[f->base];
                        break;
                    }
                    case OP_CALL_KW: {
                        uint32_t k = *ip++;
                        SAVE();
                        int argc = arg & 0xFFF, nkw = arg >> 12;
                        auto* names = (ObjList*)(*consts)[k].o;
                        KwArgs kw;
                        for (int i = 0; i < nkw; i++) kw.push_back({(ObjStr*)names->v[i].o, stack[sp - nkw + i]});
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
                            if (recv.o->type == OT::Inst) {
                                auto* in = (ObjInst*)recv.o;
                                auto it = in->fields.find(name);
                                if (it != in->fields.end()) { stack[recvIdx] = it->second; callAt(recvIdx, argc, nullptr, false); handled = true; }
                                else {
                                    Value* m = in->cls->lookup(name);
                                    if (!m) { stack[recvIdx] = getAttr(recv, name); callAt(recvIdx, argc, nullptr, false); handled = true; }      // __getattr__ or AttributeError
                                    else if (m->isObj() && m->o->type == OT::Desc) { stack[recvIdx] = bindMember(recv, *m, in->cls); callAt(recvIdx, argc, nullptr, false); }
                                    else if (m->isObj() && m->o->type == OT::Closure) { enterClosure((ObjClosure*)m->o, recvIdx, recvIdx, argc + 1, nullptr, false); }
                                    else if (m->isObj() && m->o->type == OT::Native) {
                                        Value r;
                                        { NativeScope ns(*this); r = ((ObjNative*)m->o)->fn(*this, argc + 1, &stack[recvIdx], nullptr); }
                                        sp = recvIdx; push(r);
                                    } else { stack[recvIdx] = *m; callAt(recvIdx, argc, nullptr, false); }
                                    handled = true;
                                }
                            } else if (recv.o->type == OT::Class) {
                                stack[recvIdx] = getAttr(recv, name);
                                callAt(recvIdx, argc, nullptr, false);
                                handled = true;
                            } else if (recv.o->type == OT::Native || recv.o->type == OT::Closure || recv.o->type == OT::Bound || recv.o->type == OT::Desc) {
                                stack[recvIdx] = getAttr(recv, name);       // str.maketrans(…), fn.cache_info()
                                callAt(recvIdx, argc, nullptr, false);
                                handled = true;
                            } else if (recv.o->type == OT::Dict && !((ObjDict*)recv.o)->isSet) {
                                Value* v = ((ObjDict*)recv.o)->find(Value::obj(name));
                                if (v) { stack[recvIdx] = *v; callAt(recvIdx, argc, nullptr, false); handled = true; }
                            }
                        }
                        if (!handled) {
                            bool found = false;
                            Value r;
                            { NativeScope ns(*this); r = invokeBuiltinMethod(recv, name, argc, &stack[recvIdx + 1], nullptr, found); }
                            if (!found) fail("AttributeError", std::string(typeName(recv)) + " has no method '" + name->s + "'");
                            sp = recvIdx;
                            push(r);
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
                        size_t me = frames.size() - 1;
                        while (!handlers.empty() && handlers.back().frame >= me) handlers.pop_back();
                        frames.pop_back();
                        sp = ret;
                        push(r);
                        if (frames.size() <= stopDepth) return;
                        RELOAD();
                        break;
                    }
                    case OP_CLOSURE: {
                        auto* fn = (ObjFunc*)(*consts)[arg & 0xFFFF].o;
                        int nd = (int)(arg >> 16);
                        ObjClosure* cl = alloc<ObjClosure>(fn);
                        cl->defaults.assign(&stack[sp - nd], &stack[sp]);
                        sp -= nd;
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
                        for (uint32_t i = 0; i < arg; i++) d->set(stack[sp - 2 * arg + 2 * i], stack[sp - 2 * arg + 2 * i + 1]);
                        sp -= 2 * arg;
                        push(Value::obj(d));
                        break;
                    }
                    case OP_REVERSE: std::reverse(&stack[sp - arg], &stack[sp - 1] + 1); break;
                    case OP_UNPACK: {
                        SAVE();
                        Value v = pop();
                        ValVec items;
                        if (v.isObj() && v.o->type == OT::List) items = ((ObjList*)v.o)->v;
                        else {
                            Value it = iterate(v);
                            Value x;
                            while (iterNext((ObjIter*)it.o, x)) items.push_back(x);
                        }
                        if (items.size() != arg) error("Unpacking: expected " + std::to_string(arg) + " values, got " + std::to_string(items.size()));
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
                            if (!iterNext((ObjIter*)peek().o, x)) {     // inner iterator finished: continue after yield from
                                RELOAD();
                                sp--;
                                push(x);                    // the inner generator's return value
                                break;
                            }
                            RELOAD();
                            v = x;
                            ip--;                                       // resume at this same instruction
                            g->inYieldFrom = true;
                        } else { v = pop(); g->inYieldFrom = false; }
                        // suspend: save the frame's stack slice and its try-blocks, then return v to the caller
                        size_t me = frames.size() - 1;
                        g->saved.assign(stack.begin() + f->base, stack.begin() + sp);
                        g->ip = (uint32_t)(ip - f->cl->fn->code.data());
                        g->handlers.clear();
                        size_t firstH = handlers.size();
                        while (firstH > 0 && handlers[firstH - 1].frame >= me) firstH--;
                        for (size_t k = firstH; k < handlers.size(); k++) g->handlers.push_back({0, handlers[k].stack - f->base, handlers[k].target});
                        handlers.resize(firstH);
                        for (ObjUpval* u = openUpvals; u && u->loc >= &stack[f->base]; u = u->nextOpen) g->ups.push_back({(uint32_t)(u->loc - &stack[f->base]), u});
                        closeUpvals(f->base);
                        size_t ret = f->ret;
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
                        auto* it = (ObjIter*)slots[arg].o;
                        if (it->src.isObj() && it->src.o->type == OT::Range) [[likely]] {
                            auto* r = (ObjRange*)it->src.o;
                            double v = r->start + (double)it->i * r->step;
                            if (r->step > 0 ? v < r->stop : v > r->stop) { it->i++; push(Value::num(v)); }
                            else ip = f->cl->fn->code.data() + target;
                            break;
                        }
                        if (it->src.isObj() && it->src.o->type == OT::List) {
                            auto& lv = ((ObjList*)it->src.o)->v;
                            if (it->i < (int64_t)lv.size()) push(lv[it->i++]);
                            else ip = f->cl->fn->code.data() + target;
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
                            if (part.isObj()) s += ((ObjStr*)part.o)->s;
                            else s += toStr(part);
                            if (s.size() > limits.maxString) { SAVE(); error("String is too long"); }
                        }
                        sp -= arg;
                        SAVE();
                        push(strv(s));
                        break;
                    }
                    case OP_FORMAT: {
                        SAVE();
                        Value v = pop();
                        // numbers, strings etc. without a format become text only in BUILD_STRING (no temporary strings)
                        if (arg == 0xFFFFFE) { Value val = pop(); push(strv(formatSpec(*this, val, toStr(v)))); break; }       // format computed at run time
                        if (arg == 0xFFFFFF) push(!v.isObj() || v.o->type == OT::Str ? v : strv(toStr(v)));
                        else push(strv(formatSpec(*this, v, KSTR(arg)->s)));
                        break;
                    }
                    case OP_CLASS: {
                        auto* c = alloc<ObjClass>(KSTR(arg));
                        if (!objectClass && KSTR(arg)->s == "BaseException") c->flags = ObjClass::F_EXC;
                        push(Value::obj(c));
                        Value* mn = G->find(strv("__name__"));
                        if (mn && mn->isObj() && mn->o->type == OT::Str) c->module = (ObjStr*)mn->o;
                        break;
                    }
                    case OP_CLASS_END: {
                        SAVE();
                        if (gcPending) safePoint();
                        Value kwargs = pop();
                        auto* c = (ObjClass*)peek().o;
                        static const char* NB = "__native_base__";
                        if (kwargs.isObj()) {
                            roots.push_back(kwargs);
                            auto* d = (ObjDict*)kwargs.o;
                            Value mk = strv("metaclass");
                            if (Value* m = d->find(mk)) {
                                if (m->isObj() && m->o->type == OT::Class && (((ObjClass*)m->o)->flags & ObjClass::F_ISMETA)) { c->meta = (ObjClass*)m->o; c->flags |= ObjClass::F_META; }
                                else if (!(m->isObj() && m->o->type == OT::Native && ((ObjNative*)m->o)->name == "type")) { roots.pop_back(); fail("TypeError", "metaclass must be a class derived from type"); }
                                d->erase(mk);
                            }
                            roots.pop_back();
                        }
                        {
                            NativeScope ns(*this);
                            if (auto nb = c->methods.find(str(NB)); nb != c->methods.end() && !(c->meta && c->meta->lookup(str("__native_bases__"))))
                                fail("TypeError", "inheriting from the built-in type '" + ((ObjNative*)nb->second.o)->name + "' is not supported yet (keep it in a field instead)");
                            finishClass(c, kwargs);
                        }
                        RELOAD();
                        break;
                    }
                    case OP_SET_OWNER: if (peek().isObj() && peek().o->type == OT::Closure) ((ObjClosure*)peek().o)->owner = (ObjClass*)slots[arg].o; break;
                    case OP_DEL_ATTR: { SAVE(); Value o = pop(); delAttr(o, KSTR(arg)); break; }
                    case OP_UNPACK_EX: {
                        SAVE();
                        const size_t before = arg & 0xFFF, after = arg >> 12;
                        Value v = pop();
                        roots.push_back(v);
                        ObjList* rest = list();
                        roots.push_back(Value::obj(rest));
                        ValVec items;
                        if (v.isObj() && v.o->type == OT::List) items = ((ObjList*)v.o)->v;
                        else {
                            NativeScope ns(*this);
                            Value it = iterate(v);
                            Value x;
                            while (iterNext((ObjIter*)it.o, x)) { items.push_back(x); if (items.size() > limits.maxCollection) error("Too many items"); }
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
                        auto* l = (ObjList*)peek().o;
                        if (l->v.size() >= limits.maxCollection) { SAVE(); error("List is too large"); }
                        l->v.push_back(v);
                        break;
                    }
                    case OP_LIST_EXTEND: {
                        SAVE();
                        Value src = peek();
                        auto* l = (ObjList*)peek(1).o;
                        if (src.isObj() && src.o->type == OT::List) { auto& sv = ((ObjList*)src.o)->v; if (l->v.size() + sv.size() > limits.maxCollection) error("List is too large"); l->v.insert(l->v.end(), sv.begin(), sv.end()); }
                        else {
                            Value it = iterate(src);
                            push(it);
                            Value x;
                            while (iterNext((ObjIter*)it.o, x)) { l->v.push_back(x); if (l->v.size() > limits.maxCollection) error("List is too large"); }
                            sp--;
                        }
                        sp--;
                        break;
                    }
                    case OP_TO_TUPLE: ((ObjList*)peek().o)->tuple = true; break;
                    case OP_TO_SET: {
                        SAVE();
                        ObjDict* d = dict(); d->isSet = true;
                        NativeScope ns(*this);
                        for (auto& x : ((ObjList*)peek().o)->v) d->set(x, Value::nil());
                        peek() = Value::obj(d);
                        break;
                    }
                    case OP_DICT_PUT: { SAVE(); Value v = peek(), k = peek(1); ((ObjDict*)peek(2).o)->set(k, v); sp -= 2; break; }
                    case OP_DICT_MERGE: {
                        SAVE();
                        Value src = peek();
                        auto* d = (ObjDict*)peek(1).o;
                        if (src.isObj() && src.o->type == OT::Inst) {        // any mapping: keys() and [key]
                            src = callValue(global("dict"), 1, &src);
                            peek() = src;
                        }
                        if (!src.isObj() || src.o->type != OT::Dict || ((ObjDict*)src.o)->isSet) fail("TypeError", std::string("'") + typeName(src) + "' object is not a mapping");
                        auto* s = (ObjDict*)src.o;
                        for (size_t i = 0; i < s->keys.size(); i++) {
                            Value k = s->keys[i], v = s->vals[i];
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
                        peek() = strv(arg == 3 ? asciiRepr(s) : s);
                        break;
                    }
                    case OP_INHERIT: {
                        SAVE();
                        Value base = pop();
                        if (!base.isObj() || base.o->type != OT::Class) {
                            if (base.isObj() && base.o->type == OT::Native && ((ObjNative*)base.o)->isType) {
                                auto& bn = ((ObjNative*)base.o)->name;
                                if (bn == "type") { ((ObjClass*)peek().o)->flags |= ObjClass::F_ISMETA; break; }
                                storeMember(*this, (ObjClass*)peek().o, str("__native_base__"), base);      // allowed only for enumerations (checked at the end of the class)
                                break;
                            }
                            fail("TypeError", std::string("a base class must be a class, not ") + typeName(base));
                        }
                        auto* c = (ObjClass*)peek().o;
                        if (base.o == objectClass) break;               // class X(object): the implicit base
                        c->flags |= ((ObjClass*)base.o)->flags;
                        if (auto* bm = ((ObjClass*)base.o)->meta; bm && (!c->meta || bm->isSubclassOf(c->meta))) c->meta = bm;
                        if (!c->base) c->base = (ObjClass*)base.o;
                        c->bases.push_back((ObjClass*)base.o);
                        computeMro(c);
                        break;
                    }
                    case OP_METHOD: {
                        Value v = pop();
                        auto* c = (ObjClass*)peek().o;
                        if (v.isObj() && v.o->type == OT::Closure) ((ObjClosure*)v.o)->owner = c;
                        if (gcPending) { push(v); safePoint(); sp--; }
                        SAVE();
                        storeMember(*this, c, KSTR(arg), v);
                        break;
                    }
                    case OP_GET_SUPER: {
                        SAVE();
                        Value self = pop();
                        ObjClass* owner = f->cl->owner;
                        // super(): next class after the method's class in the MRO of type(self)
                        ObjClass* start = self.isObj() && self.o->type == OT::Inst ? ((ObjInst*)self.o)->cls : owner;
                        if (self.isObj() && self.o->type == OT::Class && owner) {       // classmethod, __new__ or a method of a metaclass
                            auto* sc = (ObjClass*)self.o;
                            start = sc->isSubclassOf(owner) ? sc : sc->meta && sc->meta->isSubclassOf(owner) ? sc->meta : owner;
                        }
                        Value* m = owner && start ? start->lookupAfter(owner, KSTR(arg)) : nullptr;
                        if (!m) {
                            if (self.isObj() && self.o->type == OT::Class && KSTR(arg)->s == "__call__") {      // super().__call__() in a metaclass
                                push(Value::obj(alloc<ObjBound>(self, Value::obj(alloc<ObjNative>("__call__", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
                                    return vm.instantiate((ObjClass*)a[0].o, argc - 1, a + 1, kw);
                                })))));
                                break;
                            }
                            if (KSTR(arg) != s_init) if (Value* om = objectClass->lookup(KSTR(arg))) {
                                push(om->isObj() && om->o->type == OT::Desc ? ((ObjDesc*)om->o)->fn : Value::obj(alloc<ObjBound>(self, *om)));
                                break;
                            }
                            // super().__init__() with no base class – does nothing
                            if (KSTR(arg) == s_init) { push(Value::obj(alloc<ObjNative>("init", [](VM&, int, Value*, const KwArgs*) { return Value::nil(); }))); break; }
                            fail("AttributeError", "super(): no base class has '" + KSTR(arg)->s + "'");
                        }
                        if (KSTR(arg)->s == "__new__") push(m->isObj() && m->o->type == OT::Desc ? ((ObjDesc*)m->o)->fn : *m);     // a static method
                        else push(bindMember(self, *m, start));
                        break;
                    }
                    case OP_TRY_BEGIN: handlers.push_back({frames.size() - 1, sp, arg}); break;
                    case OP_TRY_END: if (!handlers.empty()) handlers.pop_back(); break;
                    case OP_RAISE: {
                        SAVE();
                        budget(16);
                        if (arg == 2) {                         // raise X from Y
                            Value v = peek(1);
                            if (v.isObj() && v.o->type == OT::Class) { v = callValue(v, 0, nullptr); peek(1) = v; }
                            Value c = peek();
                            if (c.isObj() && c.o->type == OT::Class) { c = callValue(c, 0, nullptr); peek() = c; }
                            if (!c.isNil() && !(c.isObj() && c.o->type == OT::Inst)) fail("TypeError", "exception causes must derive from BaseException");
                            if (v.isObj() && v.o->type == OT::Inst) {
                                ((ObjInst*)v.o)->fields[str("__cause__")] = c;
                                ((ObjInst*)v.o)->fields[str("__suppress_context__")] = Value::boolean(true);
                            }
                            sp--;
                        }
                        Value v = arg == 1 ? curExc : pop();
                        if (arg == 1 && v.isNil()) error("No active exception to re-raise");
                        throwValue(v);
                    }
                    case OP_EXC_MATCH: {
                        Value type = pop(), exc = peek();
                        auto isA = [&](Value t) {
                            if (!t.isObj() || t.o->type != OT::Class) { SAVE(); fail("TypeError", "except: expected an exception class"); }
                            if (!exc.isObj() || exc.o->type != OT::Inst) return false;
                            return ((ObjInst*)exc.o)->cls->isSubclassOf((ObjClass*)t.o);
                        };
                        bool m = false;
                        if (type.isObj() && type.o->type == OT::List) { for (auto& t : ((ObjList*)type.o)->v) if (isA(t)) { m = true; break; } }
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
                            if (!done) fail("TypeError", std::string("bad operand type for unary ~: '") + typeName(a) + "'");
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
                            if (k.isObj() && (k.o->type == OT::List && !((ObjList*)k.o)->tuple)) fail("TypeError", "A list cannot be a set element (use a tuple)");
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
                        ValVec args = ((ObjList*)pos.o)->v;
                        if (!star.isNil()) {
                            if (star.isObj() && star.o->type == OT::List) { auto& v = ((ObjList*)star.o)->v; args.insert(args.end(), v.begin(), v.end()); }
                            else { Value it = iterate(star); push(it); Value x; while (iterNext((ObjIter*)it.o, x)) { args.push_back(x); if (args.size() > 10000) error("*args: too many arguments"); } sp--; }
                        }
                        if (args.size() > 10000) error("*args: too many arguments");
                        KwArgs kw;
                        auto addKw = [&](Value d) {
                            if (!d.isObj() || d.o->type != OT::Dict || ((ObjDict*)d.o)->isSet) fail("TypeError", "**: expected a dict");
                            auto* dd = (ObjDict*)d.o;
                            for (size_t i = 0; i < dd->keys.size(); i++) {
                                if (!dd->keys[i].isObj() || dd->keys[i].o->type != OT::Str) fail("TypeError", "**: keywords must be strings");
                                for (auto& [k, v] : kw) if (k == (ObjStr*)dd->keys[i].o) fail("TypeError", "Duplicate argument '" + k->s + "'");
                                kw.push_back({(ObjStr*)dd->keys[i].o, dd->vals[i]});
                            }
                        };
                        // the GC never runs between popping and the call (alloc only requests it)
                        addKw(named);
                        if (!starKw.isNil()) addKw(starKw);
                        sp = callee + 1;
                        if (callee + 1 + args.size() + 64 >= STACK_MAX) error("Stack overflow");
                        for (auto& v : args) stack[sp++] = v;
                        size_t depth = frames.size();
                        callAt(callee, (int)args.size(), kw.empty() ? nullptr : &kw, false);
                        if (frames.size() > depth) RELOAD(); else slots = &stack[f->base];
                        break;
                    }
                    case OP_IMPORT: {
                        Value* m = modules->find((*consts)[arg]);
                        if (m) { push(*m); break; }
                        SAVE();
                        Value mod = importModule(KSTR(arg));
                        RELOAD();
                        push(mod);
                        break;
                    }
                    case OP_IMPORT_STAR: {
                        Value m = pop();
                        auto* d = (ObjDict*)m.o;
                        for (size_t i = 0; i < d->keys.size(); i++) {
                            if (d->keys[i].isObj() && ((ObjStr*)d->keys[i].o)->s.rfind("_", 0) == 0) continue;   // private names stay private
                            G->set(d->keys[i], d->vals[i]);
                        }
                        break;
                    }
                    case OP_LIST_APPEND: {
                        Value v = pop();
                        auto* l = (ObjList*)slots[arg].o;
                        if (l->v.size() >= limits.maxCollection) { SAVE(); error("List is too large"); }
                        l->v.push_back(v);
                        break;
                    }
                    case OP_SET_SLICE: {
                        SAVE();
                        Value hi = pop(), lo = pop(), o = pop(), v = pop();
                        if (!o.isObj() || o.o->type != OT::List || ((ObjList*)o.o)->tuple) error("Slice assignment works only for lists");
                        auto& l = ((ObjList*)o.o)->v;
                        int64_t n = (int64_t)l.size();
                        auto bound = [&](Value b, int64_t def) { if (b.isNil()) return def; int64_t k = intArg(b, "slice"); if (k < 0) k += n; return std::max<int64_t>(0, std::min<int64_t>(n, k)); };
                        int64_t a = bound(lo, 0), b = std::max(a, bound(hi, n));
                        ValVec items;
                        if (v.isObj() && v.o->type == OT::List) items = ((ObjList*)v.o)->v;
                        else { Value it = iterate(v); Value x; while (iterNext((ObjIter*)it.o, x)) items.push_back(x); }
                        l.erase(l.begin() + a, l.begin() + b);
                        l.insert(l.begin() + a, items.begin(), items.end());
                        break;
                    }
                    case OP_DICT_SET: { SAVE(); Value v = peek(), k = peek(1); auto* d = (ObjDict*)slots[arg].o; if (d->keys.size() >= limits.maxCollection) error("Dict is too large"); d->set(k, v); sp -= 2; break; }
                    default: SAVE(); error("Unknown instruction");
                }
            }
        } catch (VxError& e) {
            int line = e.line ? e.line : currentLine();
            // The nearest try-block in the frames of this execute() call
            if (!e.fatal && !handlers.empty() && handlers.back().frame >= stopDepth && handlers.back().frame < frames.size()) {
                Handler h = handlers.back();
                handlers.pop_back();
                closeUpvals(h.stack);
                frames.resize(h.frame + 1);
                sp = h.stack;
                Value exc = e.payload;
                if (exc.isNil()) {
                    std::string msg = e.what();
                    exc = makeError(e.kind, msg);
                }
                curExc = exc;
                push(exc);
                RELOAD();
                ip = f->cl->fn->code.data() + h.target;
                continue;
            }
            VxError up(e.what(), line, e.kind);
            up.payload = e.payload;
            up.fatal = e.fatal;
            throw up;
        }
    }
#undef RELOAD
#undef SAVE
#undef KSTR
}

}  // namespace vx
