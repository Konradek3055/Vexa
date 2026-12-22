// import: built-in modules, packages, relative names; names loaded on first use; text of tracebacks.
#include <algorithm>
#include <cctype>

#include "vx.h"

namespace vx {


Value ObjDict::ownerKey(const Value& k) const {
    VM* vm = owner->cls->vm;
    if (!k.isObj() || k.o()->type != OT::Str) vm->fail("TypeError", "attribute names must be strings");
    return Value::obj(vm->intern((ObjStr*)k.o()));
}

Value VM::importModule(ObjStr* nameStr) {
    const std::string name = nameStr->s;
    if (bootModules.empty()) { auto& ks = modules->keys(); auto& vs = modules->vals(); for (size_t i = 0; i < ks.size(); i++) { bootModules.push_back(ks[i]); bootModules.push_back(vs[i]); } }
    if (Value* m = modules->find(Value::obj(nameStr))) {
        if (m->isNil()) fail("ImportError", "import of " + name + " halted; None in sys.modules");
        return *m;
    }
    if (name == "builtins") { const Value m = moduleOf(globals); modules->set(Value::obj(nameStr), m); return m; }
    for (char c : name) if (!(std::isalnum((unsigned char)c) || c == '_' || c == '.' || c == '-' || (unsigned char)c >= 0x80)) fail("ImportError", "Invalid module name '" + name + "'");
    if (name.empty() || name.find("..") != std::string::npos || name.front() == '.' || name.back() == '.') fail("ImportError", "Invalid module name '" + name + "'");
    const size_t dot = name.rfind('.');
    Value parent;
    auto attach = [&](Value mod) {               // `import a.b`: b becomes an attribute of a
        if (dot != std::string::npos && moduleDict(parent)) moduleDict(parent)->set(strv(name.substr(dot + 1)), mod);
        else if (dot != std::string::npos && !parent.isNil()) setAttr(parent, str(name.substr(dot + 1)), mod);
        return mod;
    };
    if (dot != std::string::npos) {
        const std::string pn = name.substr(0, dot);
        if (Value* p = modules->find(strv(pn))) parent = *p;
        else {
            Attempt attempt(*this);
            try { parent = importModule(str(pn)); }
            catch (VxError& e) {
                attempt.undo();
                std::string src, path;                  // pkg.sub exists without pkg/__init__: a namespace package
                if (!errorIs(e, "ModuleNotFoundError") || std::string_view(e.what()).find("'" + pn + "'") == std::string_view::npos || !(installVxModule(name) || (moduleLoader && moduleLoader(name, src, path)))) throw;
                parent = moduleOf(module(pn));
            }
        }
        if (Value* m = modules->find(Value::obj(nameStr))) return attach(*m);       // the parent imported it
    }
    // built-in modules written partly in VX are installed on first import (keeps VM start-up fast)
    if (installVxModule(name)) return attach(*modules->find(Value::obj(nameStr)));
    for (size_t i = 0; i < bootModules.size(); i += 2) if (((ObjStr*)bootModules[i].o())->s == name) { modules->set(Value::obj(nameStr), bootModules[i + 1]); return attach(bootModules[i + 1]); }
    // finders a program has put in sys.meta_path
    if (Value* sys = modules->find(strv("sys")); sys && moduleDict(*sys)) if (Value* mp = moduleDict(*sys)->find(strv("meta_path")); mp && mp->isObj() && mp->o()->type == OT::List && !((ObjList*)mp->o())->v.empty()) {
        Value n = Value::obj(nameStr), m = callValue(getAttr(importModule(str("importlib.util")), str("_from_meta_path")), 1, &n);
        if (!m.isNil()) return attach(m);
    }
    std::string src, path;
    if (!moduleLoader || !moduleLoader(name, src, path)) {
        // an archive in sys.path, or a package that came from one
        Value from = Value::nil();
        const size_t dot = name.rfind('.');
        if (dot != std::string::npos) { if (Value* p = modules->find(strv(name.substr(0, dot))); p && moduleDict(*p)) if (Value* l = moduleDict(*p)->find(strv("__path__"))) from = *l; }
        else if (Value* sys = modules->find(strv("sys")); sys && moduleDict(*sys)) if (Value* l = moduleDict(*sys)->find(strv("path"))) from = *l;
        bool archive = false;
        if (from.isObj() && from.o()->type == OT::List) for (const Value& v : ((ObjList*)from.o())->v) if (v.isObj() && v.o()->type == OT::Str) for (const char* end : {".zip", ".whl", ".egg", ".pyz"}) archive = archive || ((ObjStr*)v.o())->s.find(end) != std::string::npos;
        if (archive) {
            Value args[2] = {Value::obj(nameStr), from};
            const Value m = callValue(getAttr(importModule(str("importlib.util")), str("_from_zip")), 2, args);
            if (!m.isNil()) return attach(m);
        }
        if (findExtension) if (const std::string ext = findExtension(name); !ext.empty()) {
            const Value m = loadExtension(*this, name, ext);
            modules->set(Value::obj(nameStr), m);
            return attach(m);
        }
        if (policy.ffi) {                               // packages that VXPM installed for CPython, and what is inside them
            Value args[2] = {Value::obj(nameStr), parent};
            const Value m = callValue(getAttr(importModule(str("cpython")), str("_import")), 2, args);
            if (!m.isNil()) { modules->set(Value::obj(nameStr), m); return m; }
        }
        fail("ModuleNotFoundError", "No module named '" + name + "'");
    }
    if (importing.size() >= 64) fail("ImportError", "Imports nested too deeply");
    importing.push_back(name);
    struct Pop { std::vector<std::string>& v; ~Pop() { v.pop_back(); } } popGuard{importing};
    ObjDict* mod = dict();
    const size_t nroots = roots.size();
    roots.push_back(Value::obj(mod));
    const size_t slash = path.find_last_of("/\\");
    const std::string file = slash == std::string::npos ? path : path.substr(slash + 1);
    const bool package = file.empty() || file.rfind("__init__.", 0) == 0;
    mod->set(strv("__name__"), strv(name));
    mod->set(strv("__doc__"), Value::nil());
    if (!file.empty()) mod->set(strv("__file__"), strv(path));
    mod->set(strv("__package__"), strv(package ? name : dot == std::string::npos ? "" : name.substr(0, dot)));
    if (package) {
        ObjList* l = list();
        l->v.push_back(strv(slash == std::string::npos ? "." : path.substr(0, slash)));
        mod->set(strv("__path__"), Value::obj(l));
    }
    modules->set(Value::obj(nameStr), moduleOf(mod));     // before it runs: a circular import sees the names defined so far
    ObjDict* saved = compilingGlobals;
    compilingGlobals = mod;
    try {
        ObjFunc* fn;
        try { fn = compileModule(*this, src, path); }
        catch (VxError& e) { compilingGlobals = saved; if (e.kind.empty() && !e.fatal) fail("SyntaxError", std::string(e.what()) + " (" + path + ", line " + std::to_string(e.line) + ")"); throw; }
        compilingGlobals = saved;
        roots.push_back(Value::obj(fn));
        if (fn->doc) mod->set(strv("__doc__"), Value::obj(fn->doc));
        ObjClosure* cl = alloc<ObjClosure>(fn);
        roots.push_back(Value::obj(cl));
        roots.push_back(Value::obj(nameStr));
        roots.push_back(parent);
        GcOpen open(*this);
        callValue(Value::obj(cl), 0, nullptr);
    } catch (...) {
        modules->erase(Value::obj(nameStr));
        roots.resize(nroots);
        throw;
    }
    roots.resize(nroots);
    Value* now = modules->find(Value::obj(nameStr));        // a module may put another object in sys.modules
    return attach(now ? *now : moduleOf(mod));
}

/** `from .x import y` / `from .. import z`: the name is relative to the package of the importing module. */
Value VM::importRelative(const std::string& name, ObjDict* from) {
    size_t dots = 0;
    while (dots < name.size() && name[dots] == '.') dots++;
    Value* pv = from->find(strv("__package__"));
    std::string pkg = pv && pv->isObj() && pv->o()->type == OT::Str ? ((ObjStr*)pv->o())->s : "";
    if (pkg.empty()) fail("ImportError", "attempted relative import with no known parent package");
    for (size_t i = 1; i < dots; i++) {
        size_t p = pkg.rfind('.');
        if (p == std::string::npos) fail("ImportError", "attempted relative import beyond top-level package");
        pkg.resize(p);
    }
    return importModule(str(dots == name.size() ? pkg : pkg + "." + name.substr(dots)));
}

Value VM::importFrom(Value mod, ObjStr* name) {
    std::string mn = "?";
    Attempt attempt(*this);
    if (ObjDict* d = moduleDict(mod)) {
        if (Value* v = d->find(Value::obj(name))) return *v;
        if (Value* n = d->find(strv("__name__")); n && n->isObj() && n->o()->type == OT::Str) mn = ((ObjStr*)n->o())->s;
        if (d == globals) if (Value* v = lazyGlobal(name)) return *v;
        if (Value* s = modules->find(strv(mn + "." + name->s))) return *s;
        if (d->find(strv("__getattr__"))) {
            try { return getAttr(mod, name); } catch (VxError& e) { if (!errorIs(e, "AttributeError")) throw; attempt.undo(); }
        }
        if (d->find(strv("__path__"))) {
            try { return importModule(str(mn + "." + name->s)); }
            catch (VxError& e) { if (!e.fatal && e.kind == "ModuleNotFoundError") finishText(e); if (e.fatal || e.kind != "ModuleNotFoundError" || std::string(e.what()) != "No module named '" + mn + "." + name->s + "'") throw; attempt.undo(); }
        }
    }
    try { return getAttr(mod, name); }
    catch (VxError& e) { if (e.fatal || e.kind != "AttributeError") throw; attempt.undo(); }
    fail("ImportError", "cannot import name '" + name->s + "' from '" + mn + "'");
}

Value* VM::lazyGlobal(ObjStr* name) {
    static const std::unordered_map<std::string, const char*> table = {
        {"complex", "_types"}, {"memoryview", "_types"}, {"_big_range", "_types"}, {"_union_type", "_types"}, {"super", "_types"}, {"_generic_alias", "_types"}, {"_property_base", "_types"}, {"_enumerate_base", "_types"}, {"_zip_base", "_types"}, {"_map_base", "_types"}, {"_filter_base", "_types"}, {"_reversed_base", "_types"}, {"_staticmethod_base", "_types"}, {"_classmethod_base", "_types"}, {"_Traceback", "_types"},
        {"ExceptionGroup", "_excgroup"}, {"BaseExceptionGroup", "_excgroup"}, {"_split_group", "_excgroup"}, {"_join_group", "_excgroup"}};
    auto it = table.find(name->s);
    if (it == table.end()) return nullptr;
    NativeScope ns(*this);
    Value m = importModule(str(it->second));
    Value* v = moduleDict(m) ? moduleDict(m)->find(Value::obj(name)) : nullptr;
    if (!v) return nullptr;
    globals->set(Value::obj(name), *v);
    return globals->find(Value::obj(name));
}

/** What Python prints for an unhandled error: chained errors first, then the frames from the outermost one. */
std::string VM::traceText(const VxError& e) {
    std::string out;
    auto field = [&](ObjInst* in, const char* n) { auto it = in->fields.find(str(n)); return it == in->fields.end() ? Value::nil() : it->second; };
    auto frame = [&](std::string& o, ObjFunc* fn, int line) {
        o += "  File \"" + fn->file + "\", line " + std::to_string(line) + ", in " + (fn->name == fn->file ? "<module>" : fn->name) + "\n";
        auto s = sources.find(fn->file);
        if (s == sources.end() || line < 1) return;
        size_t p = 0;
        for (int i = 1; i < line && p != std::string::npos; i++) { p = s->second.find('\n', p); if (p != std::string::npos) p++; }
        if (p == std::string::npos) return;
        std::string t = s->second.substr(p, s->second.find('\n', p) - p);
        size_t a = t.find_first_not_of(" \t\r"), b = t.find_last_not_of(" \t\r");
        if (a != std::string::npos) o += "    " + t.substr(a, b - a + 1) + "\n";
    };
    auto frames = [&](std::vector<std::pair<ObjFunc*, int>> t) {          // innermost first
        std::string o;
        if (t.empty()) return o;
        o = "Traceback (most recent call last):\n";
        std::string last;
        int same = 0;
        auto flush = [&] { if (same > 3) o += "  [Previous line repeated " + std::to_string(same - 3) + " more times]\n"; };
        for (size_t i = t.size(); i-- > 0;) {
            std::string f;
            frame(f, t[i].first, t[i].second);
            if (f == last) { if (++same > 3) continue; } else { flush(); same = 1; last = f; }
            o += f;
        }
        flush();
        return o;
    };
    auto stored = [&](ObjInst* in) {
        std::vector<std::pair<ObjFunc*, int>> t;
        if (auto* l = (ObjList*)in->aux) for (size_t i = 0; i + 1 < l->v.size(); i += 2) if (l->v[i].isObj() && l->v[i].o()->type == OT::Func) t.push_back({(ObjFunc*)l->v[i].o(), (int)l->v[i + 1].n()});
        return t;
    };
    auto title = [&](ObjInst* in) {
        std::string n = in->cls->name->s, m;
        if (in->cls->module && in->cls->module->s != "__main__" && in->cls->module->s != "builtins") n = in->cls->module->s + "." + n;
        try { m = toStr(Value::obj(in)); } catch (VxError&) { m = "<exception str() failed>"; }
        return n + (m.empty() ? "" : ": " + m) + "\n";
    };
    ObjInst* in = e.payload.isObj() && e.payload.o()->type == OT::Inst ? (ObjInst*)e.payload.o() : nullptr;
    NativeScope ns(*this);
    std::vector<std::pair<ObjInst*, bool>> chain;      // (error, is the cause of the next one)
    for (ObjInst* x = in; x && chain.size() < 20;) {
        Value c = field(x, "__cause__"), ctx = field(x, "__context__");
        ObjInst* nx = nullptr;
        bool cause = false;
        if (c.isObj() && c.o()->type == OT::Inst) { nx = (ObjInst*)c.o(); cause = true; }
        else if (ctx.isObj() && ctx.o()->type == OT::Inst && !truthy(field(x, "__suppress_context__"))) nx = (ObjInst*)ctx.o();
        if (!nx) break;
        if (std::any_of(chain.begin(), chain.end(), [&](auto& p) { return p.first == nx; }) || nx == in) break;
        chain.push_back({nx, cause});
        x = nx;
    }
    if (!in && curExc.isObj() && curExc.o()->type == OT::Inst) chain.push_back({(ObjInst*)curExc.o(), false});       // raised by the VM while handling another one
    for (size_t i = chain.size(); i-- > 0;) {
        out += frames(stored(chain[i].first)) + title(chain[i].first);
        out += chain[i].second ? "\nThe above exception was the direct cause of the following exception:\n\n" : "\nDuring handling of the above exception, another exception occurred:\n\n";
    }
    std::vector<std::pair<ObjFunc*, int>> t;
    if (in) t = stored(in);
    t.insert(t.end(), e.trace.begin(), e.trace.end());
    out += frames(t);
    if (in) out += title(in);
    else out += (e.kind.empty() ? "Error" : e.kind) + (std::string(e.what()).empty() ? "" : ": " + std::string(e.what())) + "\n";
    return out;
}

}  // namespace vx
