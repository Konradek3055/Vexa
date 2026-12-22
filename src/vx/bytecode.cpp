// Compiled modules as bytes: the cache of imports, and the programs `vx build` makes.
//
// Loading trusts the instructions, as the interpreter does with those of the compiler. So nothing a program hands over may get here: the cache
// is a private folder of the user, only the runtime reads it, and a checksum finds damaged files. The format is that of one build of VX.
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "vx.h"

namespace vx {

std::string sha256Of(const std::string& s);

namespace {
struct Cannot {};               // a constant without a form as bytes

struct Writer {
    std::string out;
    void u8(uint8_t v) { out += (char)v; }
    void num(int64_t v) { do { uint8_t b = v & 127; v >>= 7; const bool more = !((v == 0 && !(b & 64)) || (v == -1 && (b & 64))); u8(b | (more ? 128 : 0)); if (!more) break; } while (true); }
    void text(const std::string& s) { num((int64_t)s.size()); out += s; }
    void value(const Value& v) {
        if (v.isNil()) { u8(v.isUnset() ? 1 : 0); return; }
        if (v.isBool()) { u8(v.b() ? 3 : 2); return; }
        if (v.isNum()) { u8(v.fl() ? 5 : 4); const double d = v.n(); out.append((const char*)&d, 8); return; }
        if (v.o()->sub) throw Cannot();
        switch (v.o()->type) {
            case OT::Str: u8(6); text(((ObjStr*)v.o())->s); return;
            case OT::Bytes: if (((ObjBytes*)v.o())->mut) throw Cannot(); u8(7); text(((ObjBytes*)v.o())->data); return;
            case OT::BigInt: u8(8); text(bigToString(v)); return;
            case OT::Func: u8(9); func((ObjFunc*)v.o()); return;
            case OT::List: {
                const auto& l = std::as_const(((ObjList*)v.o())->v);
                u8(((ObjList*)v.o())->tuple ? 10 : 11);
                num((int64_t)l.size());
                for (const Value& x : l) value(x);
                return;
            }
            default: throw Cannot();
        }
    }
    void func(ObjFunc* f) {
        text(f->name); text(f->qual); text(f->file);
        for (int64_t n : {(int64_t)f->nparams, (int64_t)f->fastArgc, (int64_t)f->nlocals, (int64_t)f->firstLine, (int64_t)f->npos, (int64_t)f->posOnly, (int64_t)f->varargs, (int64_t)f->varkw}) num(n);
        u8((uint8_t)((f->usesClass ? 1 : 0) | (f->isMethod ? 2 : 0) | (f->isGenerator ? 4 : 0) | (f->doc ? 8 : 0) | (int)f->async << 4));
        if (f->doc) text(f->doc->s);
        num((int64_t)f->defIdx.size());
        for (auto x : f->defIdx) num(x);
        num((int64_t)f->paramNames.size());
        for (auto* x : f->paramNames) text(x->s);
        num((int64_t)f->localNames.size());
        for (auto& x : f->localNames) text(x);
        num((int64_t)f->upvals.size());
        for (auto& u : f->upvals) { u8(u.local); num(u.index); }
        num((int64_t)f->upNames.size());
        for (auto& x : f->upNames) text(x);
        num((int64_t)f->code.size());
        out.append((const char*)f->code.data(), f->code.size() * 4);
        int last = 0;                                       // most lines are those of the instruction before
        size_t same = 0;
        for (int l : f->lines) { if (l == last) { same++; continue; } num((int64_t)same); num(l - last); last = l; same = 1; }
        num((int64_t)same);
        num((int64_t)f->consts.size());
        for (auto& c : f->consts) value(c);
    }
};

struct Bad {};
struct Reader {
    VM& vm;
    const char *p, *end;
    int depth = 0;
    uint8_t u8() { if (p >= end) throw Bad(); return (uint8_t)*p++; }
    int64_t num() {
        uint64_t v = 0;
        for (int shift = 0; shift < 64; shift += 7) { const uint8_t b = u8(); v |= (uint64_t)(b & 127) << shift; if (!(b & 128)) { if ((b & 64) && shift + 7 < 64) v |= ~(uint64_t)0 << (shift + 7); return (int64_t)v; } }
        throw Bad();
    }
    size_t count(size_t each = 1) { const int64_t n = num(); if (n < 0 || (uint64_t)n > (uint64_t)(end - p) / each) throw Bad(); return (size_t)n; }
    std::string text() { const size_t n = count(); std::string s(p, n); p += n; return s; }
    int small() { const int64_t n = num(); if (n < -1 || n > 1 << 24) throw Bad(); return (int)n; }
    Value value() {
        if (++depth > 200) throw Bad();
        struct Leave { int& d; ~Leave() { d--; } } leave{depth};
        const uint8_t t = u8();
        switch (t) {
            case 0: return Value::nil();
            case 1: return Value::unset();
            case 2: case 3: return Value::boolean(t == 3);
            case 4: case 5: { if (end - p < 8) throw Bad(); double d; std::memcpy(&d, p, 8); p += 8; return Value::numf(d, t == 5); }
            case 6: return vm.strv(text());
            case 7: return Value::obj(vm.alloc<ObjBytes>(text()));
            case 8: { Value v; if (!parseBigInt(vm, text(), v)) throw Bad(); return v; }
            case 9: return Value::obj(func());
            case 10: case 11: {
                ObjList* l = vm.list();
                l->tuple = t == 10;
                vm.roots.push_back(Value::obj(l));
                for (size_t n = count(); n > 0; n--) l->v.push_back(value());
                vm.roots.pop_back();
                return Value::obj(l);
            }
            default: throw Bad();
        }
    }
    ObjFunc* func() {
        ObjFunc* f = vm.alloc<ObjFunc>();
        vm.roots.push_back(Value::obj(f));
        f->name = text(); f->qual = text(); f->file = text();
        f->globals = vm.compilingGlobals;
        f->nparams = small(); f->fastArgc = small(); f->nlocals = small(); f->firstLine = small(); f->npos = small(); f->posOnly = small(); f->varargs = small(); f->varkw = small();
        const uint8_t flags = u8();
        f->usesClass = flags & 1; f->isMethod = flags & 2; f->isGenerator = flags & 4;
        if (flags >> 4 > 2) throw Bad();
        f->async = (decltype(f->async))(flags >> 4);
        if (flags & 8) f->doc = vm.str(text());
        for (size_t n = count(); n > 0; n--) f->defIdx.push_back((int16_t)small());
        for (size_t n = count(); n > 0; n--) f->paramNames.push_back(vm.str(text()));
        for (size_t n = count(); n > 0; n--) f->localNames.push_back(text());
        for (size_t n = count(); n > 0; n--) { const bool local = u8(); f->upvals.push_back({local, (uint16_t)small()}); }
        for (size_t n = count(); n > 0; n--) f->upNames.push_back(text());
        const size_t n = count(4);
        f->code.resize(n);
        std::memcpy((void*)f->code.data(), p, n * 4);
        p += n * 4;
        f->lines.reserve(n);
        int line = 0;
        while (true) {
            const int64_t same = num();
            if (same < 0 || (uint64_t)same > n - f->lines.size()) throw Bad();
            f->lines.insert(f->lines.end(), (size_t)same, line);
            if (f->lines.size() == n) break;
            line += (int)num();
        }
        for (size_t k = count(); k > 0; k--) f->consts.push_back(value());
        vm.roots.pop_back();
        return f;
    }
};
constexpr char MAGIC[] = "VXC1";
}  // namespace

/** The bytes of a compiled module, or "" when it holds something that has none. */
std::string saveCode(ObjFunc* f) {
    Writer w;
    try { w.func(f); } catch (Cannot&) { return ""; }
    return MAGIC + sha256Of(w.out) + w.out;
}
/** nullptr: damaged. The function gets VM::compilingGlobals, like one that was just compiled. */
ObjFunc* loadCode(VM& vm, const std::string& data) {
    if (data.size() < 36 || data.compare(0, 4, MAGIC, 4) != 0) return nullptr;
    const std::string body = data.substr(36);
    if (data.compare(4, 32, sha256Of(body)) != 0) return nullptr;
    const VM::RootScope scope(vm);
    VM::NativeScope ns(vm);
    Reader r{vm, body.data(), body.data() + body.size()};
    try { ObjFunc* f = r.func(); return r.p == r.end ? f : nullptr; } catch (Bad&) { return nullptr; }
}

/** compile() for modules: takes the result of last time from the cache of the user when the text is the same. */
ObjFunc* compileModule(VM& vm, const std::string& src, const std::string& name) {
    namespace fs = std::filesystem;
    if (vm.cacheDir.empty() || src.size() < 1500) return compile(vm, src, name);
    static const char* hex = "0123456789abcdef";
    std::string key;
    for (unsigned char c : sha256Of(name + '\0' + src).substr(0, 20)) { key += hex[c >> 4]; key += hex[c & 15]; }
    const fs::path file = fs::u8path(vm.cacheDir) / (key + ".vxc");
    std::error_code ec;
    {
        std::ifstream in(file, std::ios::binary);
        if (in) {
            const std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (ObjFunc* f = loadCode(vm, data)) { if (vm.keepSources) vm.sources[name] = src; return f; }
        }
    }
    ObjFunc* f = compile(vm, src, name);
    if (!vm.cacheWrite) return f;
    const std::string data = saveCode(f);
    if (data.empty()) return f;
    // written beside it and renamed: another process never sees half a file
    static std::mt19937_64 rnd(std::random_device{}() ^ (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count());
    const fs::path part = fs::u8path(vm.cacheDir) / (key + "." + std::to_string(rnd()) + ".part");
    { std::ofstream o(part, std::ios::binary); if (!o.write(data.data(), (std::streamsize)data.size())) { o.close(); fs::remove(part, ec); return f; } }
    fs::rename(part, file, ec);
    if (ec) fs::remove(part, ec);
    return f;
}

/** Prepares the folder `base`/`build` for the cache; false: it cannot be used. Folders of builds nobody has used for a month go away. */
bool VM::useCache(const std::string& base, const std::string& build, bool write) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::u8path(base), dir = root / build;
    if (!fs::is_directory(dir, ec)) {
        if (!write) return false;
        fs::create_directories(dir, ec);
        if (ec) return false;
        fs::permissions(root, fs::perms::owner_all, ec);
        fs::permissions(dir, fs::perms::owner_all, ec);
        const auto old = fs::file_time_type::clock::now() - std::chrono::hours(24 * 30);
        for (auto it = fs::directory_iterator(root, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            std::error_code e2;
            if (it->path() != dir && it->is_directory(e2) && !it->is_symlink(e2) && fs::last_write_time(it->path(), e2) < old && !e2) fs::remove_all(it->path(), e2);
        }
    }
#ifndef _WIN32
    // instructions from here are trusted: only the user may write them
    for (const fs::path& p : {root, dir}) { struct stat s; if (lstat(p.c_str(), &s) || !S_ISDIR(s.st_mode) || s.st_uid != geteuid() || (s.st_mode & 022)) return false; }
#endif
    cacheDir = dir.u8string().empty() ? "" : base + "/" + build;
    cacheWrite = write;
    return true;
}

}  // namespace vx
