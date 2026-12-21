// json (every profile) and the start of the standard and trusted profiles (files, network, threads: native_*.cpp).
//
// The host decides the profile: VM::policy. Games and AI-generated code run in the sandbox.
// The `vx` command-line program calls installStandard(), which adds clocks, open() and the modules its policy allows.
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "native.h"

namespace vx {

void installTime(VM& vm);
void installSys(VM& vm, const std::string& name);
void installThreads(VM& vm);
void installSockets(VM& vm);
void installSqlite(VM& vm);
void installZlib(VM& vm);

namespace {

// ---------------------------------------------------------------- json
struct JsonParser {
    VM& vm;
    const std::string& s;
    size_t i = 0;
    int depth = 0;
    Value objectHook, pairsHook, floatHook, intHook;
    [[noreturn]] void bad(const std::string& m) {
        Value args[3] = {vm.strv(m), vm.text(s), Value::num((double)i)};
        vm.throwValue(vm.callValue(vm.getAttr(vm.importModule(vm.str("_json")), vm.str("JSONDecodeError")), 3, args));
    }
    Value hook(Value fn, Value v) { return vm.callValue(fn, 1, &v); }
    void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++; }
    bool lit(const char* w) { size_t n = std::strlen(w); if (s.compare(i, n, w) == 0) { i += n; return true; } return false; }
    static void utf8(std::string& out, uint32_t c) {
        if (c < 0x80) out += (char)c;
        else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 63)); out += (char)(0x80 | (c & 63)); }
        else { out += (char)(0xF0 | (c >> 18)); out += (char)(0x80 | ((c >> 12) & 63)); out += (char)(0x80 | ((c >> 6) & 63)); out += (char)(0x80 | (c & 63)); }
    }
    uint32_t hex4() {
        if (i + 4 > s.size()) bad("bad \\u escape");
        uint32_t c = 0;
        for (int k = 0; k < 4; k++) {
            char h = s[i++];
            c = c * 16 + (h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : (bad("bad \\u escape"), 0));
        }
        return c;
    }
    std::string str() {
        i++;   // "
        std::string out;
        while (true) {
            if (i >= s.size()) bad("unterminated string");
            char c = s[i++];
            if (c == '"') break;
            if (c != '\\') { out += c; continue; }
            if (i >= s.size()) bad("unterminated string");
            char e = s[i++];
            switch (e) {
                case '"': out += '"'; break; case '\\': out += '\\'; break; case '/': out += '/'; break;
                case 'b': out += '\b'; break; case 'f': out += '\f'; break; case 'n': out += '\n'; break;
                case 'r': out += '\r'; break; case 't': out += '\t'; break;
                case 'u': {
                    uint32_t c1 = hex4();
                    if (c1 >= 0xD800 && c1 < 0xDC00 && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        i += 2;
                        uint32_t c2 = hex4();
                        c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                    }
                    utf8(out, c1);
                    break;
                }
                default: bad("bad escape");
            }
            if (out.size() > vm.limits.maxString) vm.error("json: string too long");
        }
        return out;
    }
    Value value() {
        ws();
        if (i >= s.size()) bad("Expecting value");
        if (++depth > 200) bad("nested too deeply");
        struct D { int& d; ~D() { d--; } } dg{depth};
        char c = s[i];
        if (c == '{') {
            i++;
            ObjDict* d = vm.dict();
            ObjList* pairs = pairsHook.isNil() ? nullptr : vm.list();
            Value dv = Value::obj(d);
            vm.roots.push_back(dv);
            auto finish = [&] { vm.roots.pop_back(); return pairs ? hook(pairsHook, Value::obj(pairs)) : objectHook.isNil() ? dv : hook(objectHook, dv); };
            ws();
            if (i < s.size() && s[i] == '}') { i++; return finish(); }
            while (true) {
                ws();
                if (i >= s.size() || s[i] != '"') bad("Expecting property name enclosed in double quotes");
                Value k = vm.strv(str());
                vm.roots.push_back(k);
                ws();
                if (i >= s.size() || s[i] != ':') bad("Expecting ':' delimiter");
                i++;
                Value v = value();
                if (d->size() >= vm.limits.maxCollection) vm.error("json: object too large");
                if (pairs) pairs->v.push_back(tuple(vm, {k, v}));
                d->set(k, v);
                vm.roots.pop_back();
                ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == '}') { i++; break; }
                bad("Expecting ',' delimiter");
            }
            return finish();
        }
        if (c == '[') {
            i++;
            ObjList* l = vm.list();
            Value lv = Value::obj(l);
            vm.roots.push_back(lv);
            ws();
            if (i < s.size() && s[i] == ']') { i++; vm.roots.pop_back(); return lv; }
            while (true) {
                l->v.push_back(value());
                if (l->v.size() > vm.limits.maxCollection) vm.error("json: array too large");
                ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == ']') { i++; break; }
                bad("Expecting ',' delimiter");
            }
            vm.roots.pop_back();
            return lv;
        }
        if (c == '"') return vm.text(str());
        if (lit("true")) return Value::boolean(true);
        if (lit("false")) return Value::boolean(false);
        if (lit("null")) return Value::nil();
        if (lit("NaN")) return Value::fnum(NAN);
        if (lit("Infinity")) return Value::fnum(INFINITY);
        if (lit("-Infinity")) return Value::fnum(-INFINITY);
        size_t st = i;
        if (s[i] == '-') i++;
        while (i < s.size() && std::isdigit((unsigned char)s[i])) i++;
        bool fl = false;
        if (i < s.size() && s[i] == '.') { fl = true; i++; while (i < s.size() && std::isdigit((unsigned char)s[i])) i++; }
        if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) { fl = true; i++; if (i < s.size() && (s[i] == '+' || s[i] == '-')) i++; while (i < s.size() && std::isdigit((unsigned char)s[i])) i++; }
        if (i == st || (i == st + 1 && s[st] == '-')) { i = st; bad("Expecting value"); }
        if (Value h = fl ? floatHook : intHook; !h.isNil()) return hook(h, vm.text(s.substr(st, i - st)));
        const double d = std::strtod(s.c_str() + st, nullptr);
        if (!fl && std::fabs(d) >= 9007199254740992.0) { Value big; if (parseBigInt(vm, s.substr(st, i - st), big)) return big; bad("integer too large"); }
        return Value::numf(d, fl);
    }
};

struct JsonOut {
    std::string indent;             // text of one level; pretty = one item per line
    bool pretty = false, sortKeys = false, ascii = false, allowNan = false;
    std::string itemSep = ", ", keySep = ": ";
    Value def;                      // default=function for other types
};

void jsonEscape(std::string& out, const std::string& s, bool ascii) {
    out += '"';
    char b[16];
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
            case '"': out += "\\\""; break; case '\\': out += "\\\\"; break; case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break; case '\t': out += "\\t"; break; case '\b': out += "\\b"; break; case '\f': out += "\\f"; break;
            default:
                if (c < 0x20) { snprintf(b, sizeof b, "\\u%04x", c); out += b; }
                else if (c < 0x80 || !ascii) out += (char)c;
                else {
                    size_t n = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
                    uint32_t cp = c & (0x7F >> n);
                    for (size_t k = 1; k < n && i + k < s.size(); k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
                    i += n - 1;
                    if (cp >= 0x10000) { cp -= 0x10000; snprintf(b, sizeof b, "\\u%04x\\u%04x", 0xD800 + (cp >> 10), 0xDC00 + (cp & 0x3FF)); }
                    else snprintf(b, sizeof b, "\\u%04x", cp);
                    out += b;
                }
        }
    }
    out += '"';
}

void jsonDump(VM& vm, Value v, std::string& out, const JsonOut& o, int level) {
    if (level > 200) vm.fail("ValueError", "json.dumps: nested too deeply (circular reference?)");
    if (out.size() > vm.limits.maxString) vm.error("json.dumps: result too long");
    auto nl = [&](int lv) { if (o.pretty) { out += '\n'; for (int i = 0; i < lv; i++) out += o.indent; } };
    v = unbox(v);
    if (v.isNil()) { out += "null"; return; }
    if (v.isBool()) { out += v.b ? "true" : "false"; return; }
    if (v.isNum()) {
        if (!std::isfinite(v.n)) {
            if (!o.allowNan) vm.fail("ValueError", "json.dumps: NaN and infinity are not valid JSON");
            out += std::isnan(v.n) ? "NaN" : v.n > 0 ? "Infinity" : "-Infinity";
            return;
        }
        out += vm.toStr(v);
        return;
    }
    if (v.isObj()) {
        switch (v.o->type) {
            case OT::Str: jsonEscape(out, ((ObjStr*)v.o)->s, o.ascii); return;
            case OT::BigInt: out += vm.toStr(v); return;
            case OT::List: {
                const ValVec l = ((ObjList*)v.o)->v;         // a copy: default= may run code that changes the list
                out += '[';
                for (size_t i = 0; i < l.size(); i++) { if (i) out += o.itemSep; nl(level + 1); jsonDump(vm, l[i], out, o, level + 1); }
                if (!l.empty()) nl(level);
                out += ']';
                return;
            }
            case OT::Dict: {
                auto* d = (ObjDict*)v.o;
                if (d->isSet) break;
                const ValVec keys = d->keys(), vals = d->vals();
                std::vector<size_t> order(keys.size());
                for (size_t i = 0; i < order.size(); i++) order[i] = i;
                if (o.sortKeys) {
                    for (auto& k : keys) if (!k.isObj() || k.o->type != OT::Str) vm.fail("TypeError", "json.dumps: sort_keys needs keys that are all str");
                    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return ((ObjStr*)keys[a].o)->s < ((ObjStr*)keys[b].o)->s; });
                }
                out += '{';
                bool first = true;
                for (size_t i : order) {
                    if (!first) out += o.itemSep;
                    first = false;
                    nl(level + 1);
                    Value k = keys[i];
                    if (k.isObj() && k.o->type == OT::Str) jsonEscape(out, ((ObjStr*)k.o)->s, o.ascii);
                    else if (k.isNil() || k.isBool()) out += k.isNil() ? "\"null\"" : k.b ? "\"true\"" : "\"false\"";
                    else if (k.isNum() || k.o->type == OT::BigInt) jsonEscape(out, vm.toStr(k), o.ascii);
                    else vm.fail("TypeError", "json.dumps: keys must be str, int, float, bool or None");
                    out += o.keySep;
                    jsonDump(vm, vals[i], out, o, level + 1);
                }
                if (!keys.empty()) nl(level);
                out += '}';
                return;
            }
            case OT::Vec: { auto* w = (ObjVec*)v.o; out += "[" + vm.toStr(Value::fnum(w->x)) + ", " + vm.toStr(Value::fnum(w->y)) + ", " + vm.toStr(Value::fnum(w->z)) + "]"; return; }
            default: break;
        }
    }
    if (vm.opClass(v)) {            // IntEnum, StrEnum and other number-like members
        bool done = false;
        Value iv = vm.instanceOp(v, "__index__", Value::nil(), done);
        if (done) { jsonDump(vm, iv, out, o, level + 1); return; }
    }
    if (!o.def.isNil()) { jsonDump(vm, vm.callValue(o.def, 1, &v), out, o, level + 1); return; }
    vm.fail("TypeError", std::string("Object of type ") + vm.typeName(v) + " is not JSON serializable");
}

}  // namespace

// json: pure computation, available in every profile (also in games)
void VM::installJson() {
    ObjDict* m = module("json");
    auto option = [](const KwArgs* kw, const char* n) { if (kw) for (auto& [k, v] : *kw) if (k->s == n) return v; return Value::nil(); };
    put(*this, m, "loads", [option](VM& vm, int argc, Value* a, const KwArgs* kw) {
        needArgs(vm, "loads", argc, 1, 1);
        if (Value cls = option(kw, "cls"); !cls.isNil()) {
            Value dec = vm.callValue(cls, 0, nullptr);
            return vm.callValue(vm.getAttr(dec, vm.str("decode")), 1, a);
        }
        std::string s = isType(a[0], OT::Bytes) ? ((ObjBytes*)a[0].o)->data : strArg(vm, a[0], "json.loads");
        if (s.rfind("\xEF\xBB\xBF", 0) == 0) s.erase(0, 3);
        JsonParser p{vm, s, 0, 0, option(kw, "object_hook"), option(kw, "object_pairs_hook"), option(kw, "parse_float"), option(kw, "parse_int")};
        Value v = p.value();
        p.ws();
        if (p.i != s.size()) p.bad("Extra data");
        return v;
    });
    auto options = [](VM& vm, const KwArgs* kw) {
        JsonOut o;
        bool sep = false;
        if (kw) for (auto& [k, v] : *kw) {
            if (k->s == "indent") {
                if (v.isNil()) continue;
                o.pretty = true;
                o.indent = v.isObj() && v.o->type == OT::Str ? ((ObjStr*)v.o)->s.substr(0, 16) : std::string((size_t)std::max<int64_t>(0, std::min<int64_t>(16, vm.intArg(v, "indent"))), ' ');
                if (!sep) o.itemSep = ",";
            } else if (k->s == "sort_keys") o.sortKeys = vm.truthy(v);
            else if (k->s == "ensure_ascii") o.ascii = vm.truthy(v);
            else if (k->s == "allow_nan") o.allowNan = vm.truthy(v);
            else if (k->s == "default") o.def = v;
            else if (k->s == "separators") {
                if (v.isNil()) continue;
                if (!v.isObj() || v.o->type != OT::List || ((ObjList*)v.o)->v.size() != 2) vm.fail("TypeError", "separators must be (item_separator, key_separator)");
                o.itemSep = vm.toStr(((ObjList*)v.o)->v[0]); o.keySep = vm.toStr(((ObjList*)v.o)->v[1]);
                sep = true;
            } else if (k->s == "cls") {               // a JSONEncoder class: its default() handles other types
                if (!v.isNil()) { Value enc = vm.callValue(v, 0, nullptr); vm.roots.push_back(enc); o.def = vm.getAttr(enc, vm.str("default")); vm.roots.pop_back(); }
            } else if (k->s != "skipkeys" && k->s != "check_circular") vm.fail("TypeError", "dumps() got an unexpected keyword argument '" + k->s + "'");
        }
        return o;
    };
    put(*this, m, "dumps", [options](VM& vm, int argc, Value* a, const KwArgs* kw) {
        needArgs(vm, "dumps", argc, 1, 1);
        std::string out;
        jsonDump(vm, a[0], out, options(vm, kw), 0);
        return vm.text(out);
    });
    // dump(obj, file) / load(file): any object with write() / read()
    put(*this, m, "dump", [options](VM& vm, int argc, Value* a, const KwArgs* kw) {
        needArgs(vm, "dump", argc, 2, 2);
        std::string out;
        jsonDump(vm, a[0], out, options(vm, kw), 0);
        Value s = vm.strv(out);
        vm.callValue(vm.getAttr(a[1], vm.str("write")), 1, &s);
        return Value::nil();
    });
    // JSONDecodeError, JSONEncoder, JSONDecoder: written in VX, loaded when first used
    put(*this, m, "__getattr__", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "__getattr__", argc, 1, 1);
        const std::string n = strArg(vm, a[0], "__getattr__");
        if (n != "JSONDecodeError" && n != "JSONEncoder" && n != "JSONDecoder" && n != "decoder" && n != "encoder") vm.fail("AttributeError", "module 'json' has no attribute '" + n + "'");
        return vm.getAttr(vm.importModule(vm.str("_json")), vm.str(n));
    });
    put(*this, m, "load", [](VM& vm, int argc, Value* a, const KwArgs* kw) {
        needArgs(vm, "load", argc, 1, 1);
        Value s = vm.callValue(vm.getAttr(a[0], vm.str("read")), 0, nullptr);
        Value loads = *((ObjDict*)vm.importModule(vm.str("json")).o)->find(vm.strv("loads"));
        return vm.callValue(loads, 1, &s, kw);
    });
}

/** Real clocks, open(), files, network…: whatever `policy` allows. For the `vx` program and other trusted hosts – never for games. */
void VM::installStandard(const std::vector<std::string>& args) {
    if (policy.profile == Policy::Sandbox) policy = Policy::make(Policy::Standard);
    installConsole(args);
    // open(): the file classes are loaded on the first call
    defineNative("open", [](VM& vm, int argc, Value* a, const KwArgs* kw) { return vm.callValue(vm.getAttr(vm.importModule(vm.str("_files")), vm.str("open")), argc, a, kw); });
}

/** Arguments and real clocks: harmless in every profile. */
void VM::installConsole(const std::vector<std::string>& args) {
    ObjList* l = list();
    for (auto& s : args) l->v.push_back(strv(s));
    setGlobal("args", Value::obj(l));
    installTime(*this);
}

/** Closes files and runs what the program registered with atexit. The `vx` program calls it at the end, also after an error. */
void VM::closeFiles() {
    for (const char* n : {"threading", "atexit", "_files"}) {
        Value* m = modules->find(strv(n));
        if (m && m->isObj() && m->o->type == OT::Dict) if (Value* f = ((ObjDict*)m->o)->find(strv("_at_end"))) call(*f, {});
    }
}

bool installNative(VM& vm, const std::string& name) {
    if (name == "fs" || name == "_os" || name == "_process") installSys(vm, name);
    else if (name == "_thread") installThreads(vm);
    else if (name == "_socket") installSockets(vm);
    else if (name == "_sqlite3") installSqlite(vm);
    else if (name == "_deflate") installZlib(vm);
    else return false;
    return true;
}

}  // namespace vx
