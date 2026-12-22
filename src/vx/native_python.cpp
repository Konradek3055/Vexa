// _cpython: a real CPython inside the process, for packages with compiled extensions (numpy). Its library is loaded when a program with
// the `trusted` profile asks for it; VX itself neither links nor needs it. lib/cpython.vx is the part written in VX.
//
// Rules that keep the two runtimes apart:
//  - Every reference VX holds is an ObjForeign, a VX instance with the PyObject in `host`. Its destructor only notes the reference as dead:
//    it runs inside the GC, and giving up a Python object may run Python code. The next call into Python releases what was noted.
//  - VX objects given to Python stay in `kept` until Python drops its proxy.
//  - The GIL is taken after the lock of VX and given back before VX code runs, so two threads cannot wait for each other.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>

#include "native.h"

namespace vx {
namespace {

struct PyObject;                                    // never looked into, only its reference count
using Ssize = std::ptrdiff_t;
using PyCFn = PyObject* (*)(PyObject*, PyObject*);
struct PyMethodDef { const char* name; PyCFn fn; int flags; const char* doc; };

#define VX_PY_API(X) \
    X(void, Py_InitializeEx, (int)) X(int, Py_IsInitialized, ()) X(const char*, Py_GetVersion, ()) \
    X(int, PyGILState_Ensure, ()) X(void, PyGILState_Release, (int)) X(void*, PyEval_SaveThread, ()) X(void, PyEval_RestoreThread, (void*)) \
    X(void, Py_IncRef, (PyObject*)) X(void, Py_DecRef, (PyObject*)) X(PyObject*, PyObject_Type, (PyObject*)) \
    X(PyObject*, PyImport_ImportModule, (const char*)) X(PyObject*, PyObject_GetAttrString, (PyObject*, const char*)) \
    X(PyObject*, Py_CompileString, (const char*, const char*, int)) X(PyObject*, PyEval_EvalCode, (PyObject*, PyObject*, PyObject*)) \
    X(PyObject*, PyObject_Call, (PyObject*, PyObject*, PyObject*)) X(PyObject*, PyIter_Next, (PyObject*)) X(PyObject*, PyObject_GetIter, (PyObject*)) \
    X(PyObject*, PyErr_Occurred, ()) X(void, PyErr_Clear, ()) X(void, PyErr_SetObject, (PyObject*, PyObject*)) X(void, PyErr_SetString, (PyObject*, const char*)) \
    X(void, PyErr_Fetch, (PyObject**, PyObject**, PyObject**)) X(void, PyErr_NormalizeException, (PyObject**, PyObject**, PyObject**)) \
    X(int, PyException_SetTraceback, (PyObject*, PyObject*)) X(int, PyObject_IsSubclass, (PyObject*, PyObject*)) \
    X(PyObject*, PyBool_FromLong, (long)) X(PyObject*, PyLong_FromLongLong, (long long)) X(PyObject*, PyLong_FromString, (const char*, char**, int)) \
    X(long long, PyLong_AsLongLongAndOverflow, (PyObject*, int*)) X(PyObject*, PyObject_Str, (PyObject*)) \
    X(PyObject*, PyFloat_FromDouble, (double)) X(double, PyFloat_AsDouble, (PyObject*)) \
    X(PyObject*, PyUnicode_DecodeUTF8, (const char*, Ssize, const char*)) X(PyObject*, PyUnicode_AsEncodedString, (PyObject*, const char*, const char*)) \
    X(PyObject*, PyBytes_FromStringAndSize, (const char*, Ssize)) X(int, PyBytes_AsStringAndSize, (PyObject*, char**, Ssize*)) \
    X(PyObject*, PyByteArray_FromStringAndSize, (const char*, Ssize)) \
    X(PyObject*, PyTuple_New, (Ssize)) X(int, PyTuple_SetItem, (PyObject*, Ssize, PyObject*)) X(PyObject*, PyTuple_GetItem, (PyObject*, Ssize)) X(Ssize, PyTuple_Size, (PyObject*)) \
    X(PyObject*, PyList_New, (Ssize)) X(int, PyList_SetItem, (PyObject*, Ssize, PyObject*)) X(PyObject*, PyList_GetItem, (PyObject*, Ssize)) X(Ssize, PyList_Size, (PyObject*)) \
    X(PyObject*, PyDict_New, ()) X(int, PyDict_SetItem, (PyObject*, PyObject*, PyObject*)) X(int, PyDict_SetItemString, (PyObject*, const char*, PyObject*)) \
    X(PyObject*, PyDict_GetItemString, (PyObject*, const char*)) X(int, PyDict_Next, (PyObject*, Ssize*, PyObject**, PyObject**)) X(Ssize, PyDict_Size, (PyObject*)) \
    X(PyObject*, PySet_New, (PyObject*)) X(PyObject*, PyFrozenSet_New, (PyObject*)) X(int, PySet_Add, (PyObject*, PyObject*)) \
    X(PyObject*, PyCFunction_NewEx, (PyMethodDef*, PyObject*, PyObject*))
#define VX_PY_DATA(X) X(_Py_NoneStruct) X(_Py_TrueStruct) X(_Py_FalseStruct) X(PyLong_Type) X(PyFloat_Type) X(PyUnicode_Type) X(PyBytes_Type) \
    X(PyType_Type) X(PyTuple_Type) X(PyList_Type) X(PyDict_Type) X(PySet_Type) X(PyFrozenSet_Type)

struct Api {
#define X(ret, name, args) ret (*name) args = nullptr;
    VX_PY_API(X)
#undef X
#define X(name) PyObject* name = nullptr;
    VX_PY_DATA(X)
#undef X
    PyObject **RuntimeError = nullptr, **SystemExit = nullptr, **BaseException = nullptr;
} py;

/** A Python object seen from VX: an instance of cpython.Object. */
struct ObjForeign : ObjInst {
    explicit ObjForeign(ObjClass* c, PyObject* o) : ObjInst(c) { host = o; }
    ~ObjForeign() override;
};

struct Bridge {
    VM* vm = nullptr;
    ObjClass* cls = nullptr;                                // cpython.Object
    ObjDict* mod = nullptr;                                 // the names of _cpython: `on` and the functions set by lib/cpython.vx
    std::unordered_map<PyObject*, ObjForeign*> seen;        // the same Python object is the same VX object
    std::vector<PyObject*> dead;
    enum { Large = 1, Proxy = 2, Meta = 4 };
    std::unordered_map<PyObject*, int> types;               // Large: objects say how much memory they hold (nbytes); Proxy: VX objects; Meta: classes
    std::unordered_map<PyObject*, Value> errors;            // exception classes of Python and what they are in VX
    std::vector<Value> kept;                                // VX objects Python holds (marked by the VM: VM::pinned)
    std::vector<size_t> freeKept;
    std::mutex m;                                           // for `released`: Python may drop a proxy in any thread
    std::vector<size_t> released;
    std::optional<VxError> fatal;                           // a limit of VX reached inside Python: goes on through the Python frames
} * B = nullptr;
thread_local int depth = 0;                                 // calls from VX into Python in this thread

ObjForeign::~ObjForeign() {
    if (!B) return;
    if (auto it = B->seen.find((PyObject*)host); it != B->seen.end() && it->second == this) B->seen.erase(it);
    B->dead.push_back((PyObject*)host);
}

/** An owned reference. */
struct Ref {
    PyObject* o;
    explicit Ref(PyObject* p = nullptr) : o(p) {}
    Ref(Ref&& r) noexcept : o(r.o) { r.o = nullptr; }
    Ref& operator=(Ref&& r) noexcept { std::swap(o, r.o); return *this; }
    ~Ref() { if (o) py.Py_DecRef(o); }
    PyObject* give() { PyObject* p = o; o = nullptr; return p; }
    explicit operator bool() const { return o; }
};
PyObject* share(PyObject* o) { py.Py_IncRef(o); return o; }
/** References to an object. All supported versions keep the count in the low 32 bits of the first field. */
uint32_t refs(PyObject* o) { uint32_t n; std::memcpy(&n, (void*)o, 4); return n; }

Value fn(const char* name) {
    Value* v = B->mod->find(B->vm->strv(name));
    if (!v) B->vm->fail("RuntimeError", "import cpython, not _cpython");
    return *v;
}

/** In Python: holds the GIL. */
struct Enter {
    int state;
    Enter() {
        if (!B) throw VxError("the CPython bridge is not started", 0, "RuntimeError");
        state = py.PyGILState_Ensure();
        depth++;
        while (!B->dead.empty()) { std::vector<PyObject*> d; d.swap(B->dead); for (PyObject* o : d) py.Py_DecRef(o); }
        std::vector<size_t> gone;
        { std::lock_guard<std::mutex> lk(B->m); gone.swap(B->released); }
        for (size_t i : gone) { B->kept[i] = Value::nil(); B->freeKept.push_back(i); }
    }
    ~Enter() { depth--; py.PyGILState_Release(state); }
};
/** Back in VX for a while: gives the GIL back. */
struct Leave {
    void* state;
    Leave() : state(py.PyEval_SaveThread()) {}
    ~Leave() { py.PyEval_RestoreThread(state); }
};

Value foreign(PyObject* o, bool raw = false) {              // takes a new reference
    if (!raw) if (auto e = B->errors.find(o); e != B->errors.end()) return e->second;
    if (auto it = B->seen.find(o); it != B->seen.end()) return Value::obj(it->second);
    VM& vm = *B->vm;
    PyObject* t = py.PyObject_Type(o);                      // the types in `types` are kept for good
    auto [it, fresh] = B->types.try_emplace(t, 0);
    if (fresh) {
        if (Ref(py.PyObject_GetAttrString(t, "nbytes"))) it->second |= Bridge::Large;
        if (Ref(py.PyObject_GetAttrString(t, "_vx_proxy"))) it->second |= Bridge::Proxy;
        if (py.PyObject_IsSubclass(t, py.PyType_Type) > 0) it->second = Bridge::Meta;
        py.PyErr_Clear();
    } else py.Py_DecRef(t);
    const int kind = it->second;
    if (kind & Bridge::Proxy && !raw) {
        Ref id(py.PyObject_GetAttrString(o, "_vx_id"));
        int over = 0;
        if (id) return B->kept.at((size_t)py.PyLong_AsLongLongAndOverflow(id.o, &over));
        py.PyErr_Clear();
    }
    if (kind & Bridge::Meta && !raw && py.PyObject_IsSubclass(o, *py.BaseException) > 0) {      // `except np.linalg.LinAlgError` needs a class of VX
        Value x = foreign(o, true), r;
        { Leave out; r = vm.callValue(fn("_class"), 1, &x); }
        B->kept.push_back(r);
        B->errors[share(o)] = r;
        return r;
    }
    auto* f = vm.alloc<ObjForeign>(B->cls, share(o));
    if (B->cls->flags & ObjClass::F_GETATTR) f->sub = 2;
    if (!raw) B->seen[o] = f;
    if (kind & Bridge::Large) {                                       // an array of 80 MB behind a small object must count, or the GC runs far too rarely
        Ref n(py.PyObject_GetAttrString(o, "nbytes"));
        int over = 0;
        const long long k = n ? py.PyLong_AsLongLongAndOverflow(n.o, &over) : 0;
        py.PyErr_Clear();
        if (k > 0) { vm.strBytes += (size_t)k; if (vm.strBytes >= vm.nextGcBytes) vm.gcPending = true; }
    }
    return Value::obj(f);
}

[[noreturn]] void pyFail();
void ok(PyObject* o) { if (!o) pyFail(); }

/** Python → VX, borrowed reference. Numbers, texts and tuples become values of VX. A list, dict or set does when nobody but its one owner
    can see it, so that the copy cannot differ from the original later; otherwise it stays a Python object. */
Value toVx(PyObject* o, int level = 0) {
    VM& vm = *B->vm;
    if (o == py._Py_NoneStruct) return Value::nil();
    if (o == py._Py_TrueStruct) return Value::boolean(true);
    if (o == py._Py_FalseStruct) return Value::boolean(false);
    PyObject* t = py.PyObject_Type(o);
    py.Py_DecRef(t);
    if (t == py.PyLong_Type) {
        int over = 0;
        const long long n = py.PyLong_AsLongLongAndOverflow(o, &over);
        if (!over) return bigNum(vm, n);
        Ref s(py.PyObject_Str(o));
        ok(s.o);
        Value text = toVx(s.o), r;
        if (!parseBigInt(vm, ((ObjStr*)text.o())->s, r)) vm.fail("OverflowError", "int too large");
        return r;
    }
    if (t == py.PyFloat_Type) return Value::fnum(py.PyFloat_AsDouble(o));
    if (t == py.PyUnicode_Type) {
        Ref b(py.PyUnicode_AsEncodedString(o, "utf-8", "surrogatepass"));
        ok(b.o);
        char* p;
        Ssize n;
        py.PyBytes_AsStringAndSize(b.o, &p, &n);
        return vm.strv(std::string_view(p, (size_t)n));
    }
    if (t == py.PyBytes_Type) {
        char* p;
        Ssize n;
        py.PyBytes_AsStringAndSize(o, &p, &n);
        return Value::obj(vm.alloc<ObjBytes>(std::string(p, (size_t)n)));
    }
    if (level > 100) return foreign(o);
    if (t == py.PyTuple_Type || (t == py.PyList_Type && refs(o) == 1)) {
        const bool tuple = t == py.PyTuple_Type;
        ObjList* l = vm.list();
        l->tuple = tuple;
        const Ssize n = tuple ? py.PyTuple_Size(o) : py.PyList_Size(o);
        l->v.reserve((size_t)n);
        for (Ssize i = 0; i < n; i++) l->v.push_back(toVx(tuple ? py.PyTuple_GetItem(o, i) : py.PyList_GetItem(o, i), level + 1));
        return Value::obj(l);
    }
    if (refs(o) == 1) {
        if (t == py.PyDict_Type) {
            ObjDict* d = vm.dict();
            Ssize at = 0;
            PyObject *k, *v;
            Rooted<ValVec> all(vm);                         // __hash__ of a key may run Python code: first read, then store
            while (py.PyDict_Next(o, &at, &k, &v)) { all.push_back(toVx(k, level + 1)); all.push_back(toVx(v, level + 1)); }
            for (size_t i = 0; i < all.size(); i += 2) d->set(all[i], all[i + 1]);
            return Value::obj(d);
        }
        if (t == py.PySet_Type || t == py.PyFrozenSet_Type) {
            ObjDict* d = vm.dict();
            d->isSet = true;
            Ref it(py.PyObject_GetIter(o));
            ok(it.o);
            Rooted<ValVec> all(vm);
            while (Ref x{py.PyIter_Next(it.o)}) all.push_back(toVx(x.o, level + 1));
            for (Value v : all) d->set(v, Value::nil());
            d->frozen = t == py.PyFrozenSet_Type;
            return Value::obj(d);
        }
    }
    return foreign(o);
}

/** VX → Python, a new reference. Lists, dicts and sets are copied; what Python has no equal for goes through `_out` in lib/cpython.vx. */
Ref toPy(Value v, int level = 0) {
    VM& vm = *B->vm;
    auto made = [](PyObject* o) { ok(o); return Ref(o); };
    if (v.isNil()) return Ref(share(py._Py_NoneStruct));
    if (v.isBool()) return Ref(share(v.b() ? py._Py_TrueStruct : py._Py_FalseStruct));
    if (v.isNum()) return made(v.fl() ? py.PyFloat_FromDouble(v.n()) : py.PyLong_FromLongLong((long long)v.n()));
    if (level > 200) vm.fail("RecursionError", "a list or dict that contains itself cannot be given to CPython");
    if (v.o()->type == OT::Inst && ((ObjInst*)v.o())->cls == B->cls && ((ObjInst*)v.o())->host) return Ref(share((PyObject*)((ObjInst*)v.o())->host));
    if (!v.o()->sub) switch (v.o()->type) {                     // sub: class X(dict) and the like stay objects of VX
        case OT::Str: { const std::string& s = ((ObjStr*)v.o())->s; return made(py.PyUnicode_DecodeUTF8(s.data(), (Ssize)s.size(), "surrogatepass")); }
        case OT::BigInt: return made(py.PyLong_FromString(bigToString(v).c_str(), nullptr, 10));
        case OT::Bytes: { auto* b = (ObjBytes*)v.o(); return made((b->mut ? py.PyByteArray_FromStringAndSize : py.PyBytes_FromStringAndSize)(b->data.data(), (Ssize)b->data.size())); }
        case OT::List: {
            auto* l = (ObjList*)v.o();
            const bool tuple = l->tuple;
            const size_t n = l->v.size();
            Ref r = made(tuple ? py.PyTuple_New((Ssize)n) : py.PyList_New((Ssize)n));
            for (size_t i = 0; i < n; i++) {
                if (i >= l->v.size()) vm.fail("RuntimeError", "list changed size during conversion");
                (tuple ? py.PyTuple_SetItem : py.PyList_SetItem)(r.o, (Ssize)i, toPy(l->v[i], level + 1).give());
            }
            return r;
        }
        case OT::Dict: {
            auto* d = (ObjDict*)v.o();
            if (d->owner || d->module) break;
            Rooted<ValVec> all(vm);
            for (const Value& k : d->keys()) { all.push_back(k); all.push_back(Value::nil()); }
            if (!d->isSet) for (size_t i = 0; i < all.size(); i += 2) if (Value* x = d->find(all[i])) all[i + 1] = *x;
            if (d->isSet) {
                Ref items = made(py.PyList_New((Ssize)(all.size() / 2)));
                for (size_t i = 0; i < all.size(); i += 2) py.PyList_SetItem(items.o, (Ssize)(i / 2), toPy(all[i], level + 1).give());
                return made((d->frozen ? py.PyFrozenSet_New : py.PySet_New)(items.o));
            }
            Ref r = made(py.PyDict_New());
            for (size_t i = 0; i < all.size(); i += 2) {
                Ref k = toPy(all[i], level + 1), x = toPy(all[i + 1], level + 1);
                if (py.PyDict_SetItem(r.o, k.o, x.o)) pyFail();
            }
            return r;
        }
        default: break;
    }
    Value r;
    { Leave out; r = vm.callValue(fn("_out"), 1, &v); }
    if (!isType(r, OT::Inst) || ((ObjInst*)r.o())->cls != B->cls || !((ObjInst*)r.o())->host) vm.fail("TypeError", std::string("cannot give this ") + vm.typeName(v) + " to CPython");
    return Ref(share((PyObject*)((ObjInst*)r.o())->host));
}

/** The error set in Python as an exception of VX. */
[[noreturn]] void pyFail() {
    VM& vm = *B->vm;
    if (B->fatal) {
        py.PyErr_Clear();
        VxError e = *B->fatal;
        if (depth == 1) B->fatal.reset();
        throw e;
    }
    PyObject *t = nullptr, *v = nullptr, *tb = nullptr;
    py.PyErr_Fetch(&t, &v, &tb);
    if (!t) vm.fail("SystemError", "CPython reported an error without an exception");
    py.PyErr_NormalizeException(&t, &v, &tb);
    Ref a(t), b(v), c(tb);
    if (tb) py.PyException_SetTraceback(v, tb);
    Value e = foreign(v), r;
    { Leave out; r = vm.callValue(fn("_error"), 1, &e); }
    vm.throwValue(r);
}

Value invoke(VM& vm, PyObject* f, int argc, Value* args, const KwArgs* kw, bool raw = false) {
    Enter in;
    Ref a(py.PyTuple_New(argc)), k;
    for (int i = 0; i < argc; i++) py.PyTuple_SetItem(a.o, i, toPy(args[i]).give());
    if (kw && !kw->empty()) {
        k = Ref(py.PyDict_New());
        for (auto& [name, v] : *kw) { Ref n = toPy(Value::obj(name)), x = toPy(v); py.PyDict_SetItem(k.o, n.o, x.o); }
    }
    Ref r(py.PyObject_Call(f, a.o, k.o));
    a = Ref();                                              // before looking at reference counts: f may give back one of its arguments
    k = Ref();
    if (!r || B->fatal) pyFail();
    (void)vm;
    return raw ? foreign(r.o, true) : toVx(r.o);
}
PyObject* hostOf(VM& vm, Value v) {
    if (!isType(v, OT::Inst) || ((ObjInst*)v.o())->cls != B->cls || !((ObjInst*)v.o())->host) vm.fail("TypeError", "expected an object of CPython");
    return (PyObject*)((ObjInst*)v.o())->host;
}

/** _vx.call(op, id, args, kwargs) in Python: runs `_in` of lib/cpython.vx. */
PyObject* callVx(PyObject*, PyObject* args) {
    if (!depth) { py.PyErr_SetString(*py.RuntimeError, "VX functions can only be called from the thread that called CPython, not from threads made by Python"); return nullptr; }
    if (B->fatal) { py.PyErr_SetString(*py.SystemExit, "a limit of VX was reached"); return nullptr; }
    VM& vm = *B->vm;
    VM::Attempt attempt(vm);
    Value raised;
    try {
        Rooted<ValVec> a(vm);
        int over;
        const long long id = py.PyLong_AsLongLongAndOverflow(py.PyTuple_GetItem(args, 1), &over);
        for (Ssize i = 0; i < py.PyTuple_Size(args); i++) a.push_back(i == 1 ? B->kept.at((size_t)id) : toVx(py.PyTuple_GetItem(args, i)));
        Value r;
        { Leave out; r = vm.callValue(fn("_in"), (int)a.size(), a.data()); }
        return toPy(r).give();
    } catch (VxError& e) {
        if (e.fatal) { B->fatal = e; py.PyErr_SetString(*py.SystemExit, "a limit of VX was reached"); return nullptr; }
        raised = e.payload.isNil() ? vm.makeError(e.kind, e.what()) : e.payload;
    } catch (std::exception& e) { py.PyErr_SetString(*py.RuntimeError, e.what()); return nullptr; }
    attempt.undo();
    try {
        Value x;
        { Leave out; x = vm.callValue(fn("_raise"), 1, &raised); }
        PyObject* o = hostOf(vm, x);
        Ref t(py.PyObject_Type(o));
        py.PyErr_SetObject(t.o, o);
    } catch (VxError& e) {
        attempt.undo();
        if (e.fatal) B->fatal = e;
        py.PyErr_SetString(e.fatal ? *py.SystemExit : *py.RuntimeError, "an exception of VX that CPython cannot show");
    }
    return nullptr;
}
/** _vx.drop(id): Python has dropped its last reference to a VX object. Any thread, any moment. */
PyObject* dropVx(PyObject*, PyObject* args) {
    int over;
    const long long id = py.PyLong_AsLongLongAndOverflow(py.PyTuple_GetItem(args, 0), &over);
    { std::lock_guard<std::mutex> lk(B->m); B->released.push_back((size_t)id); }
    return share(py._Py_NoneStruct);
}

#ifdef _WIN32
using Lib = HMODULE;
Lib openLib(const std::string& p) { return LoadLibraryExW(std::filesystem::u8path(p).c_str(), nullptr, p.find_first_of("/\\") == std::string::npos ? 0 : LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS); }
void* symbol(Lib l, const char* n) { return (void*)GetProcAddress(l, n); }
#else
using Lib = void*;
Lib openLib(const std::string& p) { return dlopen(p.c_str(), RTLD_NOW | RTLD_GLOBAL); }     // global: extension modules look for its functions
void* symbol(Lib l, const char* n) { return dlsym(l, n); }
/** The folder CPython belongs to, from the place of its library: otherwise it asks the first `python3` in PATH, which may be another version. */
std::string homeOf(void* sym, const std::string& version) {
    Dl_info info;
    if (!dladdr(sym, &info) || !info.dli_fname) return "";
    std::error_code ec;
    std::filesystem::path p = std::filesystem::canonical(info.dli_fname, ec);
    if (ec) return "";
    for (int i = 0; i < 4 && p.has_parent_path(); i++) {
        p = p.parent_path();
        if (std::filesystem::exists(p / "lib" / ("python" + version) / "os.py", ec)) return p.string();
    }
    return "";
}
#endif

const char* LIBS_ENV = "VX_PYTHON";

/** start(cls, source, places): loads CPython, runs `source` in it and gives back its names. */
Value start(VM& vm, int argc, Value* a, const KwArgs*) {
    needArgs(vm, "start", argc, 3, 3);
    if (!vm.policy.ffi) vm.fail("PermissionError", "CPython needs the trusted profile (vx --profile trusted)");
    if (B) vm.fail("RuntimeError", "CPython runs already in this process");
    if (!isType(a[0], OT::Class) || !isType(a[1], OT::Str) || !isType(a[2], OT::List)) vm.fail("TypeError", "start(class, str, list)");
    Lib lib = nullptr;
    std::string used, missing;
    for (Value v : ((ObjList*)a[2].o())->v) {
        used = strArg(vm, v, "start");
        Lib l = openLib(used);
        if (!l) continue;
        const char* lacks = nullptr;
#define X(ret, name, args) if (void* s = symbol(l, #name)) py.name = (ret (*) args)s; else lacks = #name;
        VX_PY_API(X)
#undef X
#define X(name) if (void* s = symbol(l, #name)) py.name = (PyObject*)s; else lacks = #name;
        VX_PY_DATA(X)
#undef X
        py.RuntimeError = (PyObject**)symbol(l, "PyExc_RuntimeError");
        py.SystemExit = (PyObject**)symbol(l, "PyExc_SystemExit");
        py.BaseException = (PyObject**)symbol(l, "PyExc_BaseException");
        if (lacks) { missing = used + " has no " + lacks; continue; }
        lib = l;
        break;
    }
    if (!lib) vm.fail("ImportError", "no CPython library found (3.10 to 3.14, for example libpython3.13.so or python313.dll)" + (missing.empty() ? std::string() : "; " + missing) + std::string("; ") + LIBS_ENV + " may name one");
    std::string version = py.Py_GetVersion();
    if (version.find("free-threading") != std::string::npos) vm.fail("ImportError", used + ": CPython without the GIL is not supported");
    version = version.substr(0, version.find('.', 2));
    const bool ours = !py.Py_IsInitialized();
    if (ours) {
#ifndef _WIN32
        const std::string home = std::getenv("PYTHONHOME") ? "" : homeOf((void*)py.Py_InitializeEx, version);
        if (!home.empty()) setenv("PYTHONHOME", home.c_str(), 1);
#endif
        py.Py_InitializeEx(0);
#ifndef _WIN32
        if (!home.empty()) unsetenv("PYTHONHOME");
#endif
        py.PyEval_SaveThread();
    }
    B = new Bridge();                                       // stays until the process ends
    B->vm = &vm;
    B->cls = (ObjClass*)a[0].o();
    B->mod = moduleDict(*vm.modules->find(vm.strv("_cpython")));
    vm.pinned.push_back(&B->kept);
    B->kept.push_back(a[0]);                                // id 0: the class and the module stay alive
    B->kept.push_back(*vm.modules->find(vm.strv("_cpython")));
    Enter in;
    Ref names(py.PyDict_New()), builtins(py.PyImport_ImportModule("builtins"));
    static PyMethodDef call{"call", callVx, 1, nullptr}, drop{"drop", dropVx, 1, nullptr};
    Ref c(py.PyCFunction_NewEx(&call, nullptr, nullptr)), d(py.PyCFunction_NewEx(&drop, nullptr, nullptr));
    py.PyDict_SetItemString(names.o, "__builtins__", builtins.o);
    py.PyDict_SetItemString(names.o, "_call", c.o);
    py.PyDict_SetItemString(names.o, "_drop", d.o);
    Ref code(py.Py_CompileString(((ObjStr*)a[1].o())->s.c_str(), "<the VX side of cpython>", 257));
    Ref ran(code ? py.PyEval_EvalCode(code.o, names.o, names.o) : nullptr);
    if (!ran) vm.fail("ImportError", "the CPython bridge does not start in " + used);
    return foreign(names.o);
}

}  // namespace

void installPython(VM& vm) {
    ObjDict* m = vm.module("_cpython");
    put(vm, m, "start", start);
    // function(f): a function of VX that calls f; as an attribute of a class it is a method
    put(vm, m, "function", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "function", argc, 1, 1);
        PyObject* f = hostOf(vm, a[0]);
        return Value::obj(vm.holding("cpython", a[0], [f](VM& vm, int argc, Value* a, const KwArgs* kw) { return invoke(vm, f, argc, a, kw); }));
    });
    put(vm, m, "call", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        if (argc < 1 || !B) vm.fail("TypeError", "call() needs a function");
        return invoke(vm, hostOf(vm, a[0]), argc - 1, a + 1, kw);
    });
    put(vm, m, "raw", [](VM& vm, int argc, Value* a, const KwArgs* kw) {     // the same, and the result stays an object of Python
        if (argc < 1 || !B) vm.fail("TypeError", "raw() needs a function");
        return invoke(vm, hostOf(vm, a[0]), argc - 1, a + 1, kw, true);
    });
    put(vm, m, "hold", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "hold", argc, 1, 1);
        Enter in;
        Ref r = toPy(a[0]);
        return foreign(r.o, true);
    });
    // names(dict): a function that looks a name up there or among the builtins of Python
    put(vm, m, "names", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "names", argc, 1, 1);
        PyObject* d = hostOf(vm, a[0]);
        return Value::obj(vm.holding("names", a[0], [d](VM& vm, int argc, Value* a, const KwArgs*) {
            needArgs(vm, "names", argc, 1, 1);
            const std::string n = strArg(vm, a[0], "names");
            Enter in;
            if (PyObject* o = py.PyDict_GetItemString(d, n.c_str())) return foreign(o, true);
            Ref o(py.PyObject_GetAttrString(py.PyDict_GetItemString(d, "__builtins__"), n.c_str()));
            ok(o.o);
            return foreign(o.o, true);
        }));
    });
    // take(iterator, n): a list of up to n items
    put(vm, m, "take", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "take", argc, 2, 2);
        Enter in;
        PyObject* it = hostOf(vm, a[0]);
        ObjList* l = vm.list();
        for (double n = a[1].isNum() ? a[1].n() : 0; n > 0; n--) {
            Ref x(py.PyIter_Next(it));
            if (!x) { if (py.PyErr_Occurred() || B->fatal) pyFail(); break; }
            l->v.push_back(toVx(x.o));
        }
        return Value::obj(l);
    });
    // keep(x): a number for a VX object that Python gets a proxy of
    put(vm, m, "keep", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "keep", argc, 1, 1);
        size_t i = B->kept.size();
        if (B->freeKept.empty()) B->kept.push_back(a[0]);
        else { i = B->freeKept.back(); B->freeKept.pop_back(); B->kept[i] = a[0]; }
        return Value::num((double)i);
    });
    put(vm, m, "kept", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "kept", argc, 1, 1);
        return a[0].isNum() && a[0].n() >= 0 && a[0].n() < (double)B->kept.size() ? B->kept[(size_t)a[0].n()] : Value::nil();
    });
    put(vm, m, "same", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "same", argc, 2, 2); return Value::boolean(hostOf(vm, a[0]) == hostOf(vm, a[1])); });
}

}  // namespace vx
