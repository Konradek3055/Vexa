// Helpers shared by the native parts of the standard library.
#pragma once
#include <string>

#include "vx.h"

namespace vx {


inline bool isType(Value v, OT t) { return v.isObj() && v.o()->type == t; }
inline void put(VM& vm, ObjDict* m, const char* name, NativeFn fn) { m->set(vm.strv(name), Value::obj(vm.alloc<ObjNative>(name, std::move(fn)))); }
inline void needArgs(VM& vm, const char* fn, int argc, int lo, int hi) {
    if (argc >= lo && argc <= hi) return;
    const std::string n = fn, got = std::to_string(argc);
    auto many = [](int k) { return std::to_string(k) + (k == 1 ? " argument" : " arguments"); };
    if (!hi) vm.fail("TypeError", n + "() takes no arguments (" + got + " given)");
    if (lo == hi && lo == 1) vm.fail("TypeError", n + "() takes exactly one argument (" + got + " given)");
    vm.fail("TypeError", n + " expected " + (lo == hi ? "" : argc < lo ? "at least " : "at most ") + many(argc < lo ? lo : hi) + ", got " + got);
}
/** Text argument; objects with __fspath__ (pathlib.Path) are accepted too. */
inline std::string strArg(VM& vm, Value v, const char* fn) {
    if (isType(v, OT::Str)) return ((ObjStr*)v.o())->s;
    if (vm.opClass(v)) { bool done = false; Value r = vm.instanceOp(v, "__fspath__", Value::nil(), done); if (done && isType(r, OT::Str)) return ((ObjStr*)r.o())->s; }
    vm.fail("TypeError", std::string(fn) + ": expected a str, got " + (v.isNil() ? "NoneType" : vm.typeName(v)));
}
inline std::string pathArg(VM& vm, Value v, const char* fn) {
    std::string p = isType(v, OT::Bytes) ? ((ObjBytes*)v.o())->data : strArg(vm, v, fn);
    if (p.find('\0') != std::string::npos) vm.fail("ValueError", "embedded null byte");
    return p;
}
inline const std::string& bytesArg(VM& vm, Value v, const char* fn) {
    if (isType(v, OT::Bytes)) return ((ObjBytes*)v.o())->data;
    vm.fail("TypeError", std::string(fn) + ": a bytes-like object is required, not '" + (v.isNil() ? "NoneType" : vm.typeName(v)) + "'");
}
inline Value tuple(VM& vm, std::initializer_list<Value> v) { ObjList* l = vm.list(); l->tuple = true; l->v = v; return Value::obj(l); }
/** Whole numbers beyond 2^53 stay exact. */
inline Value bigNum(VM& vm, int64_t n) {
    if (n > -(int64_t)INT_LIMIT && n < (int64_t)INT_LIMIT) return Value::whole(n);
    Value r;
    parseBigInt(vm, std::to_string(n), r);
    return r;
}
/** OSError (or its subclass for the code) with errno, text and file name. */
[[noreturn]] void osFail(VM& vm, int code, const std::string& path = "", const std::string& text = "");

/** Module functions written in C++, installed on first import. false = no such module. */
bool installNative(VM& vm, const std::string& name);

}  // namespace vx
