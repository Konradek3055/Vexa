// What every file with functions for scripts needs: reading arguments, making values.
#pragma once

#include <cmath>
#include <initializer_list>
#include <string>

#include "engine.h"

namespace vxe {

using vx::KwArgs;
using vx::ObjInst;
using vx::ObjList;
using vx::ObjStr;
using vx::Value;
using vx::VM;

/** "#ff8800", "red" or (r, g, b); an error in the script when it is none of them. */
Color parseColor(VM& vm, Value v, Color def = {});

inline const char* const SHAPES[] = {"cube", "sphere", "plane", "cylinder", "cone", "pyramid", "disc", "torus", "capsule", "water", "decal"};

inline ObjStr* K(VM& vm, const char* s) { return vm.str(s); }

inline double fieldNum(VM& vm, ObjInst* in, const char* k, double def) {
    auto it = in->fields.find(K(vm, k));
    if (it == in->fields.end()) return def;
    if (it->second.isNum()) return it->second.n();
    if (it->second.isBool()) return it->second.b() ? 1 : 0;
    return def;
}

/** 0 for what is not a number one can count with. */
inline double finite(double v) { return std::isfinite(v) && std::fabs(v) < 1e12 ? v : 0; }

inline Value kw(const KwArgs* kw, const char* n) {
    if (kw) for (auto& [k, v] : *kw) if (k->s == n) return v;
    return Value::nil();
}

inline double num(VM& vm, int argc, Value* a, int i, const KwArgs* k, const char* name, double def) {
    if (i < argc && !a[i].isNil()) return vm.numArg(a[i], name);
    Value v = kw(k, name);
    return v.isNil() ? def : vm.numArg(v, name);
}

inline Value argOrKw(int argc, Value* a, int i, const KwArgs* k, const char* name) {
    if (i < argc) return a[i];
    return kw(k, name);
}

inline Entity* ent(VM& vm, Value v) {
    if (!v.isObj() || v.o()->type != vx::OT::Inst || !((ObjInst*)v.o())->host) vm.error("Expected a scene object (Entity)");
    auto* e = (Entity*)((ObjInst*)v.o())->host;
    if (e->dead) vm.error("This object has been removed already (destroy)");
    return e;
}

/** (x, y, z) */
inline V3 point(VM& vm, Value v, const char* f) {
    if (!v.isObj() || (v.o()->type != vx::OT::List) || ((ObjList*)v.o())->v.size() != 3) vm.error(std::string(f) + ": a point is (x, y, z)");
    auto& l = ((ObjList*)v.o())->v;
    return V3((float)vm.numArg(l[0], f), (float)vm.numArg(l[1], f), (float)vm.numArg(l[2], f));
}

inline Value tuple(VM& vm, std::initializer_list<double> xs) {
    ObjList* l = vm.list();
    l->tuple = true;
    for (double x : xs) l->v.push_back(Value::num(x));
    return Value::obj(l);
}

}  // namespace vxe
