// Standard modules written in VX itself (pure computation, every profile). Installed on first import.
#include <cstring>

#include "lib_embedded.h"
#include "native.h"
#include "vx.h"

namespace vx {

// Returns true and installs the module if `name` is one of the VX-written standard modules.
void VM::emitText(const std::string& text, bool err, bool flush) {
    if (writeRaw) { if (!text.empty()) writeRaw(text, err); if (flush) writeRaw("", err); return; }
    std::string& pend = err ? errPending : printPending;
    auto& out = err && printErr ? printErr : print;
    std::string all = pend + text;
    pend.clear();
    size_t st = 0;
    for (size_t nl; (nl = all.find('\n', st)) != std::string::npos; st = nl + 1) out(all.substr(st, nl - st));
    pend = all.substr(st);
    if (pend.size() > limits.maxString) pend.clear();
    if (flush && !pend.empty()) { out(pend); pend.clear(); }
}

void VM::installSysNatives() {
    if (hostMaxDepth == 0) hostMaxDepth = limits.maxDepth;
    defineNative("__sys_platform", [](VM& vm, int, Value*, const KwArgs*) {
#if defined(__ANDROID__)
        return vm.text("android");
#elif defined(_WIN32)
        return vm.text("win32");
#elif defined(__APPLE__)
        return vm.text("darwin");
#else
        return vm.text("linux");
#endif
    });
    auto strList = [](VM& vm, const std::vector<std::string>& v) {
        ObjList* l = vm.list();
        vm.roots.push_back(Value::obj(l));
        for (auto& s : v) l->v.push_back(vm.strv(s));
        vm.roots.pop_back();
        return Value::obj(l);
    };
    defineNative("__sys_argv", [strList](VM& vm, int, Value*, const KwArgs*) { return strList(vm, vm.sysArgv.empty() ? std::vector<std::string>{""} : vm.sysArgv); });
    defineNative("__sys_path", [strList](VM& vm, int, Value*, const KwArgs*) { return strList(vm, vm.sysPath); });
    defineNative("__sys_write", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 2) vm.fail("TypeError", "write() takes 1 argument");
        vm.emitText(vm.toStr(a[0]), vm.truthy(a[1]));
        return Value::nil();
    });
    defineNative("__sys_flush", [](VM& vm, int, Value* a, const KwArgs*) { vm.emitText("", vm.truthy(a[0]), true); return Value::nil(); });
    defineNative("__sys_program", [strList](VM& vm, int, Value*, const KwArgs*) { return strList(vm, {vm.executable, vm.bundleRoot}); });
    defineNative("__sys_modules", [](VM& vm, int, Value*, const KwArgs*) { return Value::obj(vm.modules); });
    defineNative("__sys_library", [](VM& vm, int, Value*, const KwArgs*) {
        ObjList* l = vm.list();
        for (const LibModule* m = LIB_MODULES; m->name; m++) if (m->name[0] != '_') l->v.push_back(vm.strv(m->name));
        for (const char* n : {"math", "json", "random", "time", "fs"}) l->v.push_back(vm.strv(n));
        return Value::obj(l);
    });
    defineNative("__sys_getrec", [](VM& vm, int, Value*, const KwArgs*) { return Value::num(vm.limits.maxDepth); });
    defineNative("__sys_setrec", [](VM& vm, int, Value* a, const KwArgs*) {
        int64_t n = vm.intArg(a[0], "setrecursionlimit");
        if (n < 1) vm.fail("ValueError", "recursion limit must be greater or equal than 1");
        if (n < (int64_t)vm.frames.size() + 3) vm.fail("RecursionError", "cannot set the recursion limit to " + std::to_string(n) + " at the recursion depth " + std::to_string(vm.frames.size()) + ": the limit is too low");
        // the host's limit is a sandbox guarantee: programs may lower it, never raise it above the host's value
        vm.limits.maxDepth = (int)std::min<int64_t>(n, vm.hostMaxDepth);
        return Value::nil();
    });
}

/** Runs the source of a built-in module. While it runs, the module is already registered (circular imports). */
void VM::runModule(const std::string& name, const std::string& src) {
    ObjDict* mod = module(name);
    mod->set(strv("__name__"), strv(name));
    const size_t dot = name.rfind('.');
    bool package = false;               // `from importlib import metadata` looks for submodules only in packages
    for (const LibModule* m = LIB_MODULES; m->name && !package; m++) package = std::string_view(m->name).size() > name.size() && std::string_view(m->name).substr(0, name.size()) == name && m->name[name.size()] == '.';
    if (package) mod->set(strv("__path__"), Value::obj(list()));
    mod->set(strv("__package__"), strv(package ? name : dot == std::string::npos ? "" : name.substr(0, dot)));
    ObjDict* saved = compilingGlobals;
    compilingGlobals = mod;
    NativeScope ns(*this);
    ObjFunc* fn;
    try { fn = compileModule(*this, src, "<" + name + ">"); } catch (VxError& e) { compilingGlobals = saved; modules->erase(strv(name)); if (e.kind.empty() && !e.fatal) fail("SyntaxError", std::string(e.what()) + " (<" + name + ">, line " + std::to_string(e.line) + ")"); throw; }
    compilingGlobals = saved;
    try { callValue(Value::obj(alloc<ObjClosure>(fn)), 0, nullptr); } catch (...) { modules->erase(strv(name)); throw; }
}

bool VM::installVxModule(const std::string& name) {
    const int level = (int)policy.profile;
    auto blocked = [&](int need) { fail("ModuleNotFoundError", "No module named '" + name + "' in the " + (level ? "standard" : "sandbox") + " profile (it needs " + (need == 2 ? "trusted" : "standard") + ")"); };
    if (name == "re") installRegexNatives();
    if (name == "sys") installSysNatives();
    if (name == "hashlib") installHashNatives();
    if (name == "codecs") installCodecNatives();
    if (name == "base64") installBase64Natives();
    if (name == "struct") installStructNatives();
    if (name == "unicodedata") installUnicodeNatives();
    static const std::unordered_map<std::string, int> native = {{"fs", 1}, {"_os", 1}, {"_process", 1}, {"_threads", 1}, {"_socket", 1}, {"_sqlite3", 1}, {"_deflate", 0}, {"_pack", 0}, {"_prof", 1}, {"_cpython", 2}};
    if (auto it = native.find(name); it != native.end()) {
        if (level < it->second) blocked(it->second);
        return installNative(*this, name);
    }
    for (const LibModule* m = LIB_MODULES; m->name; m++) {
        if (name != m->name) continue;
        if (level < m->level) blocked(m->level);
        std::string src;
        for (const char* const* p = m->parts; *p; p++) src += *p;
        runModule(name, src);
        return true;
    }
    return false;
}

}  // namespace vx
