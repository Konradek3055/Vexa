// The C interface for extension modules (include/vx_api.h): files NAME.vxn, shared libraries that `import NAME` loads.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <cstring>
#include <exception>
#include <filesystem>
#include <memory>

#include "../../include/vx_api.h"
#include "native.h"

using namespace vx;

/** One call: its handles are positions in `values`, counted from 1. */
struct VxCtx {
    VM& vm;
    Rooted<ValVec> values;
    std::exception_ptr error;
    Rooted<ValVec> thrown;          // its object, alive while the module may still ask for it
    std::string text;               // for error()
    explicit VxCtx(VM& v) : vm(v), values(v), thrown(v) {}
    VxValue give(Value v) {
        if (v.isObj() && v.o()->type == OT::Str) ((ObjStr*)v.o())->owned = false;       // from now on more than one place holds it
        values.push_back(v);
        return (VxValue)(uintptr_t)values.size();
    }
    Value get(VxValue h) {
        const size_t i = (size_t)(uintptr_t)h;
        if (!i || i > values.size()) vm.fail("SystemError", "an extension module used a handle that is not valid");
        return std::as_const((ValVec&)values)[i - 1];
    }
    void rethrow() { std::exception_ptr e; std::swap(e, error); std::rethrow_exception(e); }
};
struct VxKept { std::shared_ptr<std::vector<Value>> all; size_t at; };        // a module may drop it after the VM is gone

namespace {
/** Nothing may be thrown through the code of the module: an exception waits in the context. */
template <class R, class F> R guarded(VxCtx* c, R bad, F f) {
    if (c->error) return bad;                       // a call after one that failed does nothing: the first error is the interesting one
    VM::Attempt attempt(c->vm);
    try { return f(); }
    catch (VxError& e) { c->error = std::current_exception(); c->thrown.push_back(e.payload); }
    catch (...) { c->error = std::current_exception(); }
    attempt.undo();
    return bad;
}
#define GIVE(body) return guarded<VxValue>(c, nullptr, [&]() -> VxValue body)
#define OK(body) return guarded<int>(c, 0, [&]() -> int body)

struct Pointer { std::string type; void* p; void (*destroy)(void*); ~Pointer() { if (destroy) destroy(p); } };
/** The box of a native pointer: a function object that only holds it. */
struct Holder { std::shared_ptr<Pointer> p; Value operator()(VM& vm, int, Value*, const KwArgs*) const { vm.fail("TypeError", "a native pointer cannot be called"); } };
Pointer* held(Value v) {
    if (!v.isObj() || v.o()->type != OT::Native) return nullptr;
    const auto* h = ((ObjNative*)v.o())->fn.target<Holder>();
    return h ? h->p.get() : nullptr;
}

std::shared_ptr<std::vector<Value>> keptOf(VM& vm) {
    // values modules keep, marked by the GC through VM::pinned
    auto& s = vm.nativeState["extension values"];
    if (!s) { auto v = std::make_shared<std::vector<Value>>(); vm.pinned.push_back(v.get()); s = v; }
    return std::static_pointer_cast<std::vector<Value>>(s);
}

VxType typeOf(VxCtx* c, VxValue h) {
    return guarded<VxType>(c, VX_NONE, [&]() -> VxType {
        const Value v = c->get(h);
        if (v.isNil()) return VX_NONE;
        if (v.isBool()) return VX_BOOL;
        if (v.isNum()) return v.fl() ? VX_FLOAT : VX_INT;
        switch (v.o()->type) {
            case OT::BigInt: return VX_INT;
            case OT::Str: return VX_STR;
            case OT::Bytes: return VX_BYTES;
            case OT::List: return ((ObjList*)v.o())->tuple ? VX_TUPLE : VX_LIST;
            case OT::Dict: return ((ObjDict*)v.o())->isSet ? VX_SET : VX_DICT;
            case OT::Closure: case OT::Bound: case OT::Class: return VX_CALLABLE;
            case OT::Native: return held(v) ? VX_NATIVE : VX_CALLABLE;
            default: return VX_OBJECT;
        }
    });
}
VxValue makeList(VxCtx* c, size_t n, const VxValue* items, bool tuple) {
    GIVE({
        ObjList* l = c->vm.list();
        const VxValue h = c->give(Value::obj(l));
        for (size_t i = 0; i < n; i++) l->v.push_back(c->get(items[i]));
        l->tuple = tuple;
        return h;
    });
}
VxValue callFn(VxCtx* c, VxFn fn, void* data, int argc, Value* args) {
    std::vector<VxValue> in;
    for (int i = 0; i < argc; i++) in.push_back(c->give(args[i]));
    return fn(c, data, argc, in.data());
}

const VxApi API = {
    VX_ABI_VERSION, sizeof(VxApi), typeOf,
    [](VxCtx* c) -> VxValue { GIVE({ return c->give(Value::nil()); }); },
    [](VxCtx* c, int b) -> VxValue { GIVE({ return c->give(Value::boolean(b != 0)); }); },
    [](VxCtx* c, int64_t n) -> VxValue { GIVE({ return c->give(bigNum(c->vm, n)); }); },
    [](VxCtx* c, double d) -> VxValue { GIVE({ return c->give(Value::fnum(d)); }); },
    [](VxCtx* c, const char* s, size_t n) -> VxValue { GIVE({
        if (!s) c->vm.fail("SystemError", "an extension module gave a text that is NULL");
        return c->give(c->vm.strv(std::string_view(s, n == (size_t)-1 ? std::strlen(s) : n)));
    }); },
    [](VxCtx* c, const void* p, size_t n) -> VxValue { GIVE({ return c->give(c->vm.bytes(std::string((const char*)p, n))); }); },
    [](VxCtx* c, size_t n, const VxValue* items) -> VxValue { return makeList(c, n, items, false); },
    [](VxCtx* c, size_t n, const VxValue* items) -> VxValue { return makeList(c, n, items, true); },
    [](VxCtx* c) -> VxValue { GIVE({ return c->give(Value::obj(c->vm.dict())); }); },
    [](VxCtx* c, const char* name, VxFn fn, void* data) -> VxValue { GIVE({
        auto* f = c->vm.alloc<ObjNative>(name, [fn, data, n = std::string(name)](VM& vm, int argc, Value* a, const KwArgs* kw) -> Value {
            if (kw && !kw->empty()) vm.fail("TypeError", n + "() takes no keyword arguments");
            VxCtx c(vm);
            const VxValue r = callFn(&c, fn, data, argc, a);
            if (c.error) c.rethrow();
            if (!r) vm.fail("SystemError", n + "() of an extension module failed without an exception");
            return c.get(r);
        });
        f->plain = true;
        return c->give(Value::obj(f));
    }); },
    [](VxCtx* c, const char* type, void* p, void (*destroy)(void*)) -> VxValue {
        auto box = std::shared_ptr<Pointer>(new Pointer{type, p, destroy});     // destroyed even when the next lines fail
        GIVE({ return c->give(Value::obj(c->vm.alloc<ObjNative>("native pointer", Holder{box}))); });
    },
    [](VxCtx* c, VxValue v, int* out) -> int { OK({ *out = c->vm.truthy(c->get(v)); return 1; }); },
    [](VxCtx* c, VxValue v, int64_t* out) -> int { OK({
        const Value x = c->get(v);
        if (x.isNum() && x.fl()) c->vm.fail("TypeError", "'float' object cannot be interpreted as an integer");
        *out = c->vm.intArg(x, "argument");
        return 1;
    }); },
    [](VxCtx* c, VxValue v, double* out) -> int { OK({
        const Value x = c->get(v);
        if (x.isNum()) *out = x.n();
        else if (x.isBool()) *out = x.b();
        else if (x.isObj() && x.o()->type == OT::BigInt) *out = bigToDouble(x);
        else {
            bool done = false;
            const Value r = c->vm.opClass(x) ? c->vm.instanceOp(x, "__float__", Value::nil(), done) : Value::nil();
            if (!done || !r.isNum()) c->vm.fail("TypeError", std::string("must be real number, not ") + (x.isNil() ? "NoneType" : c->vm.typeName(x)));
            *out = r.n();
        }
        return 1;
    }); },
    [](VxCtx* c, VxValue v, const char** out, size_t* n) -> int { OK({
        const Value x = c->get(v);
        if (!isType(x, OT::Str)) c->vm.fail("TypeError", std::string("expected a str, got ") + (x.isNil() ? "NoneType" : c->vm.typeName(x)));
        *out = ((ObjStr*)x.o())->s.c_str();
        if (n) *n = ((ObjStr*)x.o())->s.size();
        return 1;
    }); },
    [](VxCtx* c, VxValue v, const void** out, size_t* n) -> int { OK({
        const Value x = c->get(v);
        const std::string& d = bytesArg(c->vm, x, "argument");
        *out = d.data();
        if (n) *n = d.size();
        return 1;
    }); },
    [](VxCtx* c, VxValue v, const char* type) -> void* { return guarded<void*>(c, nullptr, [&]() -> void* {
        Pointer* p = held(c->get(v));
        if (!p || p->type != type) c->vm.fail("TypeError", "this argument is not the native object the function needs");
        return p->p;
    }); },
    [](VxCtx* c, VxValue v) -> int64_t { return guarded<int64_t>(c, -1, [&]() -> int64_t {
        const Value x = c->get(v);
        if (isType(x, OT::List) && !x.o()->sub) return (int64_t)((ObjList*)x.o())->v.size();
        if (isType(x, OT::Dict) && !x.o()->sub) return (int64_t)((ObjDict*)x.o())->size();
        return c->vm.intArg(c->vm.call(*c->vm.globals->find(c->vm.strv("len")), {x}), "len");
    }); },
    [](VxCtx* c, VxValue o, VxValue k) -> VxValue { GIVE({ return c->give(c->vm.getIndex(c->get(o), c->get(k))); }); },
    [](VxCtx* c, VxValue o, VxValue k, VxValue v) -> int { OK({ c->vm.setIndex(c->get(o), c->get(k), c->get(v)); return 1; }); },
    [](VxCtx* c, VxValue o, int64_t i) -> VxValue { GIVE({
        const Value x = c->get(o);
        if (isType(x, OT::List) && !x.o()->sub) { const auto& l = std::as_const(((ObjList*)x.o())->v); if (i >= 0 && i < (int64_t)l.size()) return c->give(l[(size_t)i]); }
        return c->give(c->vm.getIndex(x, bigNum(c->vm, i)));
    }); },
    [](VxCtx* c, VxValue o, VxValue v) -> int { OK({
        const Value x = c->get(o);
        if (!isType(x, OT::List) || ((ObjList*)x.o())->tuple) c->vm.fail("TypeError", "append() needs a list");
        if (((ObjList*)x.o())->v.size() >= c->vm.limits.maxCollection) c->vm.error("List is too large");
        ((ObjList*)x.o())->v.push_back(c->get(v));
        return 1;
    }); },
    [](VxCtx* c, VxValue o, size_t* at, VxValue* k, VxValue* v) -> int { OK({
        const Value x = c->get(o);
        if (!isType(x, OT::Dict)) c->vm.fail("TypeError", "next() needs a dict");
        const auto* d = (const ObjDict*)x.o();
        while (*at < d->rawSize() && !d->rawLive(*at)) ++*at;
        if (*at >= d->rawSize()) return 0;
        if (k) *k = c->give(d->rawKey(*at));
        if (v) *v = c->give(d->rawVal(*at));
        ++*at;
        return 1;
    }); },
    [](VxCtx* c, VxValue o, const char* n) -> VxValue { GIVE({ return c->give(c->vm.getAttr(c->get(o), c->vm.str(n))); }); },
    [](VxCtx* c, VxValue o, const char* n, VxValue v) -> int { OK({ c->vm.setAttr(c->get(o), c->vm.str(n), c->get(v)); return 1; }); },
    [](VxCtx* c, VxValue f, int argc, const VxValue* argv) -> VxValue { GIVE({
        Rooted<ValVec> a(c->vm);
        for (int i = 0; i < argc; i++) a.push_back(c->get(argv[i]));
        return c->give(c->vm.callValue(c->get(f), argc, a.data()));
    }); },
    [](VxCtx* c, const char* n) -> VxValue { GIVE({ return c->give(c->vm.importModule(c->vm.str(n))); }); },
    [](VxCtx* c, VxValue v) -> VxValue { GIVE({ return c->give(c->vm.strv(c->vm.toStr(c->get(v), true))); }); },
    [](VxCtx* c, const char* kind, const char* text) -> VxValue { GIVE({ c->vm.fail(c->vm.errClasses.count(kind) ? kind : "RuntimeError", text ? text : ""); }); },
    [](VxCtx* c) -> const char* {
        if (!c->error) return nullptr;
        try { std::rethrow_exception(c->error); }
        catch (VxError& e) {
            c->text = (e.kind.empty() ? "Error" : e.kind) + ": " + e.what();
            if (e.payload.isObj() && e.payload.o()->type == OT::Inst) {
                const std::string kind = c->vm.typeName(e.payload);
                const VM::RootScope scope(c->vm);
                c->vm.roots.push_back(e.payload);
                std::string text;
                try { text = c->vm.toStr(e.payload); } catch (...) { text = "<exception str() failed>"; }
                c->text = text.empty() ? kind : kind + ": " + text;
            }
        }
        catch (std::exception& e) { c->text = std::string("RuntimeError: ") + e.what(); }
        catch (...) { c->text = "RuntimeError"; }
        return c->text.c_str();
    },
    [](VxCtx* c) {
        if (!c->error) return;
        try { std::rethrow_exception(c->error); } catch (VxError& e) { if (e.fatal) return; } catch (...) {}         // the limits of VX cannot be cleared
        c->error = nullptr;
        c->thrown.clear();
    },
    [](VxCtx* c, VxValue v) -> VxRef { return guarded<VxRef>(c, nullptr, [&]() -> VxRef {
        const Value x = c->get(v);
        auto all = keptOf(c->vm);
        auto& k = *all;
        size_t i = 0;
        while (i < k.size() && !k[i].isUnset()) i++;
        if (i == k.size()) k.push_back(x); else k[i] = x;
        return new VxKept{all, i};
    }); },
    [](VxCtx* c, VxRef r) -> VxValue { GIVE({ if (!r) c->vm.fail("SystemError", "an extension module used a NULL reference"); return c->give((*r->all)[r->at]); }); },
    [](VxCtx*, VxRef r) { if (r) { (*r->all)[r->at] = Value::unset(); delete r; } },
    [](VxCtx* c) -> void* { return new VM::Unlocked(c->vm); },
    [](VxCtx* c, void* t) { try { delete (VM::Unlocked*)t; } catch (...) { if (!c->error) c->error = std::current_exception(); } },
    [](VxCtx* c) -> size_t { return c->values.size(); },
    [](VxCtx* c, size_t m) { if (m < c->values.size()) c->values.resize(m); },
};
}  // namespace

namespace vx {
/** Loads `file` as the module `name`. */
Value loadExtension(VM& vm, const std::string& name, const std::string& file) {
    std::error_code ec;
    const auto real = std::filesystem::weakly_canonical(std::filesystem::u8path(file), ec).u8string();
    const std::string full = ec || real.empty() ? file : std::string(real.begin(), real.end());
#ifdef _WIN32
    HMODULE h = LoadLibraryExW(std::filesystem::u8path(full).c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!h) vm.fail("ImportError", full + ": Windows cannot load it (error " + std::to_string(GetLastError()) + ")");
    auto sym = [&](const char* n) { return (void*)GetProcAddress(h, n); };
#else
    void* h = dlopen(full.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!h) { const char* e = dlerror(); vm.fail("ImportError", e ? e : full); }
    auto sym = [&](const char* n) { return dlsym(h, n); };
#endif
    auto version = (uint32_t (*)())sym("vx_abi_version");
    auto fill = (VxModuleFn)sym("vx_module");
    if (!version || !fill) vm.fail("ImportError", full + " is not an extension module of VX");
    if (version() > VX_ABI_VERSION) vm.fail("ImportError", full + " was built for a newer VX");
    ObjDict* d = vm.dict();
    const VM::RootScope scope(vm);
    vm.roots.push_back(Value::obj(d));
    d->set(vm.strv("__name__"), vm.strv(name));
    d->set(vm.strv("__file__"), vm.strv(file));
    d->set(vm.strv("__doc__"), Value::nil());
    const Value m = vm.moduleOf(d);
    vm.roots.push_back(m);
    VxCtx c(vm);
    const int ok = fill(&API, &c, c.give(m));
    if (c.error) c.rethrow();
    if (!ok) vm.fail("ImportError", full + " failed without an exception");
    return m;
}
}  // namespace vx
