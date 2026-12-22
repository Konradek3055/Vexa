// Object model beyond plain instances: special methods of the built-in types, classes derived from them
// (class X(dict)), classes made at run time, live dict views, slices, tracebacks.
#include <sstream>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <set>

#include "ops.h"
#include "vx.h"

namespace vx {

std::string formatSpec(VM& vm, Value v, const std::string& spec);

namespace {

bool is(Value v, OT t) { return v.isObj() && v.o()->type == t; }
bool isTuple(Value v) { return is(v, OT::List) && ((ObjList*)v.o())->tuple; }

/** Raw behaviour of a built-in type: special methods of the derived class are not looked up for this object. */
struct NoSub {
    Obj* o;
    uint8_t old = 0;
    explicit NoSub(Value v) : o(v.isObj() ? v.o() : nullptr) { if (o) { old = o->sub; if (old == 1) o->sub = 0; } }
    ~NoSub() { if (o) o->sub = old; }
};

const std::set<std::string>& dunders(const std::string& type) {
    static const std::set<std::string> common = {"__eq__", "__ne__", "__str__", "__repr__", "__hash__", "__format__", "__init__", "__new__", "__sizeof__", "__reduce__", "__reduce_ex__", "__getstate__"};
    auto with = [&](std::initializer_list<const char*> more) { std::set<std::string> s = common; for (auto m : more) s.insert(m); return s; };
    static const std::set<std::string> seq = with({"__len__", "__getitem__", "__iter__", "__contains__", "__lt__", "__le__", "__gt__", "__ge__", "__add__", "__mul__", "__rmul__"});
    static const std::set<std::string> str = [&] { auto s = seq; s.insert("__mod__"); return s; }();
    static const std::set<std::string> list = [&] { auto s = seq; for (auto m : {"__setitem__", "__delitem__", "__iadd__", "__imul__", "__reversed__"}) s.insert(m); return s; }();
    static const std::set<std::string> dict = with({"__len__", "__getitem__", "__setitem__", "__delitem__", "__iter__", "__contains__", "__or__", "__ror__", "__ior__", "__reversed__"});
    static const std::set<std::string> fset = with({"__len__", "__iter__", "__contains__", "__and__", "__or__", "__sub__", "__xor__", "__rand__", "__ror__", "__rsub__", "__rxor__", "__lt__", "__le__", "__gt__", "__ge__"});
    static const std::set<std::string> set = [&] { auto s = fset; for (auto m : {"__iand__", "__ior__", "__isub__", "__ixor__"}) s.insert(m); return s; }();
    static const std::set<std::string> flt = with({"__add__", "__radd__", "__sub__", "__rsub__", "__mul__", "__rmul__", "__truediv__", "__rtruediv__", "__floordiv__", "__rfloordiv__", "__mod__", "__rmod__",
        "__pow__", "__rpow__", "__divmod__", "__rdivmod__", "__neg__", "__pos__", "__abs__", "__int__", "__float__", "__round__", "__trunc__", "__floor__", "__ceil__", "__bool__", "__lt__", "__le__", "__gt__", "__ge__"});
    static const std::set<std::string> num = [&] { auto s = flt; for (auto m : {"__index__", "__invert__", "__and__", "__rand__", "__or__", "__ror__", "__xor__", "__rxor__", "__lshift__", "__rlshift__", "__rshift__", "__rrshift__"}) s.insert(m); return s; }();
    static const std::set<std::string> iter = with({"__iter__", "__next__"});
    static const std::set<std::string> view = with({"__iter__", "__len__", "__contains__"});
    static const std::set<std::string> range = with({"__iter__", "__len__", "__contains__", "__getitem__", "__reversed__"});
    static const std::set<std::string> none = with({"__bool__"});
    static const std::set<std::string> meta = with({"__call__", "__setattr__", "__delattr__", "__getattribute__", "__prepare__", "__instancecheck__", "__subclasscheck__", "__subclasses__"});
    if (type == "type") return meta;
    if (type == "str" || type == "bytes") return str;
    if (type == "tuple") return seq;
    if (type == "list" || type == "bytearray") return list;
    if (type == "dict" || type == "mappingproxy") return dict;
    if (type == "set") return set;
    if (type == "frozenset") return fset;
    if (type == "int" || type == "bool") return num;
    if (type == "float") return flt;
    if (type == "range") return range;
    if (type == "generator" || type == "map" || type == "filter" || type == "zip" || type == "enumerate" || type == "object" || (type.size() > 8 && type.compare(type.size() - 8, 8, "iterator") == 0)) return iter;
    if (type == "dict_keys" || type == "dict_values" || type == "dict_items") return view;
    if (type == "None" || type == "NoneType") return none;
    return common;
}

bool number(Value v) { return v.isNum() || v.isBool() || is(v, OT::BigInt); }

/** Can the raw binary operator work on these operands? Otherwise the special method returns NotImplemented. */
bool operands(int op, Value a, Value b) {
    if (number(a) && number(b)) return true;
    if (!a.isObj()) return false;
    switch (a.o()->type) {
        case OT::Str: case OT::Bytes: return op == B_MOD || (op == B_MUL && number(b)) || (op == B_ADD && is(b, a.o()->type));
        case OT::List: return (op == B_MUL && number(b)) || (op == B_ADD && is(b, OT::List) && ((ObjList*)a.o())->tuple == ((ObjList*)b.o())->tuple);
        case OT::Dict: return is(b, OT::Dict) && ((ObjDict*)a.o())->isSet == ((ObjDict*)b.o())->isSet;
        default: return false;
    }
}

const std::pair<const char*, int> OPS[] = {{"add", B_ADD}, {"sub", B_SUB}, {"mul", B_MUL}, {"truediv", B_DIV}, {"floordiv", B_IDIV}, {"mod", B_MOD}, {"pow", B_POW},
    {"and", B_AND}, {"or", B_OR}, {"xor", B_XOR}, {"lshift", B_SHL}, {"rshift", B_SHR}};

}  // namespace

bool hasTypeDunder(const std::string& type, const std::string& n) { return dunders(type).count(n) != 0; }

void VM::toSub(Obj* o, ObjClass* c) {
    auto* si = new (subInfo(o)) SubInfo();
    si->cls = c;
    o->sub = 1;
}

/** An object of class c, which is derived from a built-in type: `X(args)` before __init__, dict.__new__(cls) … */
Value VM::newNative(ObjClass* c, int argc, Value* args, const KwArgs* kw) {
    const std::string& t = c->nat->name;
    constexpr size_t EX = sizeof(SubInfo);
    if (t == "dict") { auto* d = allocX<ObjDict>(EX); toSub(d, c); return Value::obj(d); }
    if (t == "set") { auto* d = allocX<ObjDict>(EX); d->isSet = true; toSub(d, c); return Value::obj(d); }
    if (t == "list") { auto* l = allocX<ObjList>(EX); toSub(l, c); return Value::obj(l); }
    NativeScope ns(*this);
    Value v = c->nat->fn(*this, argc, args, kw);
    if (t == "int" || t == "float") {
        v = unbox(v);
        auto* b = allocX<ObjNumBox>(EX, v);
        toSub(b, c);
        return Value::obj(b);
    }
    if (is(v, OT::Str)) {
        auto* s = allocX<ObjStr>(EX, ((ObjStr*)v.o())->s, 0);
        s->interned = s->hashed = false;
        strBytes += s->s.size();
        toSub(s, c);
        return Value::obj(s);
    }
    if (is(v, OT::List)) { auto* l = allocX<ObjList>(EX); l->tuple = ((ObjList*)v.o())->tuple; l->v = ((ObjList*)v.o())->v; toSub(l, c); return Value::obj(l); }
    if (is(v, OT::Dict)) {
        auto *d = allocX<ObjDict>(EX), *x = (ObjDict*)v.o();
        d->isSet = x->isSet; d->frozen = x->frozen; d->copyFrom(x);
        toSub(d, c);
        return Value::obj(d);
    }
    if (is(v, OT::Bytes)) { auto* b = allocX<ObjBytes>(EX, ((ObjBytes*)v.o())->data); b->mut = ((ObjBytes*)v.o())->mut; toSub(b, c); return Value::obj(b); }
    fail("TypeError", "type '" + t + "' is not an acceptable base type");
}

Value VM::typeDunder(const std::string& type, ObjStr* name) {
    {   // property.__get__, type(f).__get__ …: the method of the object given first
        const bool fn = type == "function", st = type == "staticmethod" || type == "classmethod";
        const std::string& n = name->s;
        if (((type == "property" || st || fn) && n == "__get__") || (type == "property" && (n == "__set__" || n == "__delete__" || n == "fget" || n == "fset" || n == "fdel" || n == "getter" || n == "setter" || n == "deleter")))
            return Value::obj(alloc<ObjNative>(n, [n](VM& vm, int argc, Value* a, const KwArgs*) -> Value {
                if (argc < 1) vm.fail("TypeError", "unbound method " + n + "() needs an argument");
                return vm.callValue(vm.getAttr(a[0], vm.str(n)), argc - 1, a + 1);
            }));
    }
    if (type == "type" && objectClass && (name->s == "__eq__" || name->s == "__ne__" || name->s == "__hash__")) if (Value* m = objectClass->lookup(name)) return *m;        // classes compare by identity
    if (name->s.size() < 5 || !dunders(type).count(name->s)) return Value::nil();
    ObjNative*& n = dunderCache[type + "." + name->s];
    if (!n) {
        n = alloc<ObjNative>(name->s, [nm = name->s, type](VM& vm, int argc, Value* a, const KwArgs* kw) -> Value {
            if (type == "type" && nm != "__repr__" && nm != "__str__" && nm != "__eq__" && nm != "__ne__" && nm != "__hash__" && nm != "__format__") {
                if (nm == "__init__") return Value::nil();
                if (nm == "__prepare__") return Value::obj(vm.dict());
                if (argc < 1 || !is(a[0], OT::Class)) { if (nm == "__call__" && argc == 2) return vm.typeOf(a[1]); vm.fail("TypeError", "type." + nm + "(X): X is not a type object"); }
                if (nm == "__new__") return vm.makeClass(arg<ObjClass>(a[0]), argc - 1, a + 1, kw);
                if (nm == "__call__") return vm.instantiate(arg<ObjClass>(a[0]), argc - 1, a + 1, kw);
                if (nm == "__instancecheck__" || nm == "__subclasscheck__") {        // the plain rule, without asking the metaclass again
                    if (argc < 2) vm.fail("TypeError", "type." + nm + "() needs an argument");
                    struct Plain { ObjClass* c; ObjClass* m; ~Plain() { c->meta = m; } } plain{arg<ObjClass>(a[0]), arg<ObjClass>(a[0])->meta};
                    plain.c->meta = nullptr;
                    return Value::boolean(nm[2] == 'i' ? vm.isInstance(a[1], a[0]) : vm.isSubclass(a[1], a[0]));
                }
                if (nm == "__subclasses__") return vm.callValue(vm.getAttrRaw(a[0], vm.str("__subclasses__")), 0, nullptr);
                if (argc < 2 || !is(a[1], OT::Str)) vm.fail("TypeError", "attribute name must be string");
                ObjStr* an = vm.intern(arg<ObjStr>(a[1]));
                if (nm == "__setattr__") { vm.setAttrRaw(a[0], an, argc > 2 ? a[2] : Value::nil()); return Value::nil(); }
                if (nm == "__delattr__") { vm.delAttrRaw(a[0], an); return Value::nil(); }
                return vm.getAttrRaw(a[0], an);
            }
            if (nm == "__new__") {
                if (argc < 1 || !is(a[0], OT::Class)) {
                    if (argc && is(a[0], OT::Native) && arg<ObjNative>(a[0])->isType) return arg<ObjNative>(a[0])->fn(vm, argc - 1, a + 1, kw);
                    vm.fail("TypeError", type + ".__new__(X): X is not a type object");
                }
                auto* c = arg<ObjClass>(a[0]);
                if (!c->nat || c->nat->name != type) vm.fail("TypeError", type + ".__new__(" + c->name->s + "): " + c->name->s + " is not a subtype of " + type);
                return vm.newNative(c, argc - 1, a + 1, kw);
            }
            if (argc < 1) vm.fail("TypeError", "unbound method " + type + "." + nm + "() needs an argument");
            if (nm == "__reduce__" || nm == "__reduce_ex__" || nm == "__getstate__") return vm.callValue(vm.getAttr(vm.importModule(vm.str("copyreg")), vm.str("_object" + nm)), argc, a, kw);
            if (std::string(vm.rawTypeName(a[0])) != type && !(type == "int" && a[0].isBool()) && !(type == "NoneType" && a[0].isNil()))
                vm.fail("TypeError", "descriptor '" + nm + "' requires a '" + type + "' object but received a '" + vm.typeName(a[0]) + "'");
            return vm.rawOp(nm, argc, a, kw);
        });
    }
    return Value::obj(n);
}

/** How many arguments the methods of the built-in types take. */
static void methodCounts(std::unordered_map<std::string, std::pair<int, int>>& out) {
    struct Row { int lo, hi; const char *types, *names; };
    static const Row rows[] = {
        {0, 0, "bool bytes float int str tuple", "__getnewargs__"},
        {0, 0, "bool float int", "__abs__ __ceil__ __float__ __floor__ __int__ __neg__ __pos__ __trunc__ as_integer_ratio conjugate is_integer"},
        {0, 0, "bool float int range", "__bool__"},
        {0, 0, "bool int", "__index__ __invert__ bit_count bit_length"},
        {0, 0, "bytearray bytes dict dict_items dict_keys dict_values frozenset list range set str tuple", "__iter__ __len__"},
        {0, 0, "bytearray bytes str", "capitalize isalnum isalpha isascii isdigit islower isspace istitle isupper lower swapcase title upper"},
        {0, 0, "bytearray dict frozenset list set", "copy"},
        {0, 0, "bytearray dict list set", "clear"},
        {0, 0, "bytearray list", "reverse"},
        {0, 0, "bytes", "__bytes__"},
        {0, 0, "dict", "items keys popitem values"},
        {0, 0, "dict dict_items dict_keys dict_values list range", "__reversed__"},
        {0, 0, "float", "hex"},
        {0, 0, "list", "sort"},
        {0, 0, "set", "pop"},
        {0, 0, "str", "casefold isdecimal isidentifier isnumeric isprintable"},
        {0, 1, "bool float int", "__round__"},
        {0, 1, "bytearray bytes str", "expandtabs lstrip rstrip splitlines strip"},
        {0, 1, "bytearray list", "pop"},
        {0, 1, "dict", "update"},
        {0, 2, "bool int", "to_bytes"},
        {0, 2, "bytearray bytes", "decode hex"},
        {0, 2, "bytearray bytes str", "rsplit split"},
        {0, 2, "str", "encode"},
        {1, 1, "bool bytearray bytes dict dict_items dict_keys dict_values float frozenset int list range set str tuple", "__eq__ __format__ __ge__ __gt__ __le__ __lt__ __ne__"},
        {1, 1, "bool bytearray bytes float int list str tuple", "__add__ __mul__ __rmul__"},
        {1, 1, "bool bytearray bytes float int str", "__mod__ __rmod__"},
        {1, 1, "bool dict dict_items dict_keys frozenset int set", "__or__ __ror__"},
        {1, 1, "bool dict_items dict_keys float frozenset int set", "__rsub__ __sub__"},
        {1, 1, "bool dict_items dict_keys frozenset int set", "__and__ __rand__ __rxor__ __xor__"},
        {1, 1, "bool float int", "__divmod__ __floordiv__ __radd__ __rdivmod__ __rfloordiv__ __rtruediv__ __truediv__"},
        {1, 1, "bool int", "__lshift__ __rlshift__ __rrshift__ __rshift__"},
        {1, 1, "bytearray bytes dict dict_items dict_keys frozenset list range set str tuple", "__contains__"},
        {1, 1, "bytearray bytes dict list range str tuple", "__getitem__"},
        {1, 1, "bytearray bytes float", "fromhex"},
        {1, 1, "bytearray bytes str", "join partition removeprefix removesuffix rpartition zfill"},
        {1, 1, "bytearray dict list", "__delitem__"},
        {1, 1, "bytearray list", "__iadd__ __imul__ append extend"},
        {1, 1, "bytearray list set", "remove"},
        {1, 1, "dict set", "__ior__"},
        {1, 1, "dict_items dict_keys frozenset set", "isdisjoint"},
        {1, 1, "frozenset set", "issubset issuperset symmetric_difference"},
        {1, 1, "list range tuple", "count"},
        {1, 1, "range", "index"},
        {1, 1, "set", "__iand__ __isub__ __ixor__ add discard symmetric_difference_update"},
        {1, 1, "str", "format_map translate"},
        {1, 2, "bool float int", "__pow__ __rpow__"},
        {1, 2, "bool int", "from_bytes"},
        {1, 2, "bytearray bytes", "translate"},
        {1, 2, "bytearray bytes str", "center ljust rjust"},
        {1, 2, "dict", "fromkeys get pop setdefault"},
        {1, 3, "bytearray bytes list str tuple", "index"},
        {1, 3, "bytearray bytes str", "count endswith find rfind rindex startswith"},
        {1, 3, "str", "maketrans"},
        {2, 2, "bytearray bytes", "maketrans"},
        {2, 2, "bytearray dict list", "__setitem__"},
        {2, 2, "bytearray list", "insert"},
        {2, 3, "bytearray bytes str", "replace"},
    };
    for (const Row& r : rows) {
        std::istringstream types(r.types);
        for (std::string t; types >> t;) {
            std::istringstream names(r.names);
            for (std::string n; names >> n;) out[t + "." + n] = {r.lo, r.hi};
        }
    }
}
/** TypeError when a method of a built-in type gets too many or too few arguments. What was right once is remembered. */
void VM::checkCount(Value recv, ObjStr* name, int argc, bool keywords) {
    if (!recv.isObj() && !recv.isNum() && !recv.isBool()) return;
    const uint32_t kind = recv.isObj() ? ((uint32_t)recv.o()->type << 2) + (recv.o()->type == OT::List ? ((ObjList*)recv.o())->tuple : recv.o()->type == OT::Dict ? ((ObjDict*)recv.o())->isSet * 2 + ((ObjDict*)recv.o())->frozen : recv.o()->type == OT::Bytes ? ((ObjBytes*)recv.o())->mut : recv.o()->type == OT::View ? ((ObjView*)recv.o())->kind : 0)
                                      : 0xFFF0 + (recv.isBool() ? 0 : recv.fl() ? 1 : 2);
    const uint32_t key = (kind << 9) + ((uint32_t)std::min(argc, 255) << 1) + keywords;
    auto& known = counted[(((uintptr_t)name >> 4) ^ (key * 0x9E3779B1u >> 20)) % (sizeof counted / sizeof *counted)];
    if (known.name == name && known.key == key) [[likely]] return;
    static const auto table = [] { std::unordered_map<std::string, std::pair<int, int>> t; methodCounts(t); return t; }();
    const auto it = table.find(std::string(rawTypeName(recv)) + "." + name->s);
    if (it != table.end()) {
        const auto [lo, hi] = it->second;
        if ((argc < lo && !keywords) || (argc > hi && hi != 255)) {
            const std::string n = rawTypeName(recv) + ("." + name->s), got = std::to_string(argc);
            if (!hi) fail("TypeError", n + "() takes no arguments (" + got + " given)");
            if (lo == 1 && hi == 1) fail("TypeError", n + "() takes exactly one argument (" + got + " given)");
            const int need = argc < lo ? lo : hi;
            fail("TypeError", name->s + " expected " + (lo == hi ? "" : argc < lo ? "at least " : "at most ") + std::to_string(need) + (need == 1 ? " argument" : " arguments") + ", got " + got);
        }
    }
    known = {name, key};
}

/** Special method `n` of a built-in type; a[0] is the object. */
Value VM::rawOp(const std::string& n, int argc, Value* a, const KwArgs* kw) {
    const Value orig = a[0];
    NoSub raw(orig);
    const Value self = unbox(orig);
    if (argc > 1 || n != "__init__") checkCount(self, str(n), argc - 1, kw && !kw->empty());
    auto need = [&](int k) { if (argc != k + 1) fail("TypeError", "expected " + std::to_string(k) + " argument" + (k == 1 ? "" : "s") + ", got " + std::to_string(argc - 1)); };
    const std::string m = n.substr(2, n.size() - 4);
    if (m == "init") {
        if (argc == 1 && (!kw || kw->empty())) return Value::nil();
        if (is(self, OT::Dict) && !((ObjDict*)self.o())->isSet) { bool f; invokeBuiltinMethod(self, str("update"), argc - 1, a + 1, kw, f); }
        else if (is(self, OT::Dict) && !((ObjDict*)self.o())->frozen) { bool f; ((ObjDict*)self.o())->clear(); invokeBuiltinMethod(self, str("update"), argc - 1, a + 1, kw, f); }
        else if (is(self, OT::List) && !isTuple(self)) { bool f; ((ObjList*)self.o())->v.clear(); invokeBuiltinMethod(self, str("extend"), 1, a + 1, nullptr, f); }
        return Value::nil();
    }
    if (m == "len") { need(0); return Value::num((double)length(self)); }
    if (m == "getitem") { need(1); return getIndex(self, a[1]); }
    if (m == "setitem") { need(2); setIndex(self, a[1], a[2]); return Value::nil(); }
    if (m == "delitem") { need(1); delIndex(self, a[1]); return Value::nil(); }
    if (m == "contains") { need(1); return Value::boolean(contains(self, a[1])); }
    if (m == "iter") { need(0); return is(self, OT::Gen) || is(self, OT::Lazy) || is(self, OT::Iter) ? orig : iterate(self); }
    if (m == "next") { bool f; return invokeBuiltinMethod(self, str("__next__"), 0, nullptr, nullptr, f); }
    if (m == "reversed") { Value x = self; return callValue(global("reversed"), 1, &x); }
    if (m == "str") return text(toStr(self));
    if (m == "repr") return text(toStr(self, true));
    if (m == "format") { need(1); if (!is(unbox(a[1]), OT::Str)) fail("TypeError", std::string("__format__() argument must be str, not ") + typeName(a[1])); return text(formatSpec(*this, self, toStr(a[1]))); }
    if (m == "hash") { need(0); Value x = self; return callValue(global("hash"), 1, &x); }
    if (m == "bool") return Value::boolean(truthy(self));
    if (m == "sizeof") return Value::num(64);
    if (m == "eq" || m == "ne") {
        need(1);
        const Value o = unbox(a[1]);
        if (isIntLike(self) && o.isNum() && o.fl()) return notImplemented;
        bool same = (number(self) && number(o)) || (self.isObj() && o.isObj() && self.o()->type == o.o()->type && (!is(self, OT::List) || isTuple(self) == isTuple(o)) && (!is(self, OT::Dict) || ((ObjDict*)self.o())->isSet == ((ObjDict*)o.o())->isSet)) || (self.isNil() && o.isNil());
        if (!same) return notImplemented;
        NoSub raw2(a[1]);
        return Value::boolean(equal(self, o) == (m == "eq"));
    }
    if (m == "lt" || m == "le" || m == "gt" || m == "ge") {
        need(1);
        const Value o = unbox(a[1]);
        if (isIntLike(self) && o.isNum() && o.fl()) return notImplemented;
        if (!((number(self) && number(o)) || (self.isObj() && o.isObj() && self.o()->type == o.o()->type && isTuple(self) == isTuple(o) && !(is(self, OT::Dict) && (!((ObjDict*)self.o())->isSet || !((ObjDict*)o.o())->isSet))))) return notImplemented;
        NoSub raw2(a[1]);
        return Value::boolean(richCompare(m == "lt" ? C_LT : m == "gt" ? C_GT : m == "le" ? C_LE : C_GE, self, o));
    }
    if (m == "neg") return self.isNum() ? Value::numf(self.fl() ? -self.n() : 0.0 - self.n(), self.fl()) : binary(B_SUB, Value::num(0), self);
    if (m == "pos") return self.isBool() ? Value::num(self.b()) : self;
    if (m == "abs") { Value x = self; return callValue(global("abs"), 1, &x); }
    if (m == "invert") return binary(B_SUB, binary(B_MUL, self, Value::num(-1)), Value::num(1));
    if (m == "int" || m == "trunc") { Value x = self; return callValue(global("int"), 1, &x); }
    if (m == "index") return self.isBool() ? Value::num(self.b()) : self;
    if (m == "float") { Value x = self; return callValue(global("float"), 1, &x); }
    if (m == "floor" || m == "ceil") {
        if (isIntLike(self)) return self.isBool() ? Value::num(self.b()) : self;
        Value x = Value::fnum(m == "floor" ? std::floor(self.n()) : std::ceil(self.n()));
        return callValue(global("int"), 1, &x);
    }
    if (m == "round") { Value x[2] = {self, argc > 1 ? a[1] : Value::nil()}; return callValue(global("round"), argc > 1 ? 2 : 1, x); }
    if (m == "divmod" || m == "rdivmod") { need(1); Value o = unbox(a[1]); if (!number(o) || (isIntLike(self) && o.isNum() && o.fl())) return notImplemented; Value x[2] = {m[0] == 'r' ? o : self, m[0] == 'r' ? self : o}; return callValue(global("divmod"), 2, x); }
    for (auto& [name, op] : OPS) {
        need(1);
        const Value o = unbox(a[1]);
        if (isIntLike(self) && o.isNum() && o.fl()) return notImplemented;
        if (m == name) { if (!operands(op, self, o)) return notImplemented; NoSub raw2(a[1]); return binary(op, self, o); }
        if (m[0] == 'r' && m.compare(1, std::string::npos, name) == 0) {
            if (op == B_MUL && !number(self)) return number(o) ? binary(op, self, o) : notImplemented;
            if (!operands(op, o, self)) return notImplemented;
            NoSub raw2(a[1]);
            return binary(op, o, self);
        }
        if (m[0] == 'i' && m.compare(1, std::string::npos, name) == 0) { inplace(op, self, a[1]); return orig; }
    }
    fail("AttributeError", std::string("'") + rawTypeName(self) + "' object has no attribute '" + n + "'");
}

/** a op= b: lists, sets, dicts and bytearrays change in place (every name of the object sees it), like Python. */
Value VM::inplace(int op, Value a, Value b) {
    if (op == 0 && is(a, OT::Bytes) && ((ObjBytes*)a.o())->mut && !a.o()->sub && is(b, OT::Bytes) && a.o() != b.o()) {      // bytearray += bytes: at the end, in place
        std::string &x = ((ObjBytes*)a.o())->data, &y = ((ObjBytes*)b.o())->data;
        if (x.size() + y.size() <= limits.maxString) { x.append(y); return a; }
    }
    if (a.isObj()) {
        if (a.o()->type == OT::Inst || a.o()->sub == 1) {
            static const char* names[] = {"__iadd__", "__isub__", "__imul__", "__itruediv__", "__ifloordiv__", "__imod__", "__ipow__", "__imatmul__", "__iand__", "__ior__", "__ixor__", "__ilshift__", "__irshift__"};
            bool done = false;
            Value r = instanceOp(a, names[op], b, done);
            if (done && !isNotImpl(r)) return r;
            if (a.o()->type == OT::Inst || opClass(a)->lookup(str(std::string("__") + (names[op] + 3)))) return binary(op, a, b);
        }
        if (a.o()->type == OT::List && !((ObjList*)a.o())->tuple && (op == B_ADD || op == B_MUL)) {
            bool f;
            if (op == B_ADD) { invokeBuiltinMethod(a, str("extend"), 1, &b, nullptr, f); return a; }
            NativeScope ns(*this);
            Value r = binary(op, a, b);
            ((ObjList*)a.o())->v = ((ObjList*)r.o())->v;
            return a;
        }
        if (a.o()->type == OT::Dict && !((ObjDict*)a.o())->frozen && b.isObj()) {
            auto* d = (ObjDict*)a.o();
            const bool other = b.o()->type == OT::Dict || b.o()->type == OT::View;
            NativeScope ns(*this);
            if (!d->isSet && op == B_OR) { bool f; invokeBuiltinMethod(a, str("update"), 1, &b, nullptr, f); return a; }
            if (d->isSet && other && (op == B_OR || op == B_AND || op == B_SUB || op == B_XOR)) {
                Value r = binary(op, a, b);
                auto* x = (ObjDict*)r.o();
                d->ver++;
                d->copyFrom(x);
                return a;
            }
        }
        if (a.o()->type == OT::Bytes && ((ObjBytes*)a.o())->mut && (op == B_ADD || op == B_MUL)) {
            NativeScope ns(*this);
            if (op == B_ADD && !is(b, OT::Bytes)) fail("TypeError", std::string("can't concat ") + typeName(b) + " to bytearray");
            Value r = binary(op, a, b);
            ((ObjBytes*)a.o())->data = ((ObjBytes*)r.o())->data;
            return a;
        }
    }
    return binary(op, a, b);
}

// ---------------------------------------------------------------------- classes

/** Adds a base class (or a built-in type) to a class that is being made. */
Value VM::asBytes(Value v) {
    for (int i = 0; i < 3 && v.isObj() && v.o()->type == OT::Inst; i++) {
        auto* c = ((ObjInst*)v.o())->cls;
        if (Value* m = c->lookup(str("tobytes")); m && c->lookup(str("__buffer__"))) return callValue(*m, 1, &v);
        Value* b = c->lookup(str("__buffer__"));
        if (!b) return v;
        Value args[2] = {v, Value::num(284)};
        v = callValue(*b, 2, args);
    }
    return v;
}
/** The bases of a class statement. Objects that are no classes (typing.NamedTuple, Generic[T] …) name their replacement. */
void VM::inheritAll(ObjClass* c, ObjList* written) {
    Rooted<ValVec> out(*this);
    bool changed = false;
    const RootScope scope(*this);
    for (size_t i = 0; i < written->v.size(); i++) {
        const Value base = written->v[i];
        Value* m = base.isObj() && base.o()->type == OT::Inst ? ((ObjInst*)base.o())->cls->lookup(str("__mro_entries__")) : nullptr;
        if (!m) { out.push_back(base); continue; }
        Value args[2] = {base, Value::obj(written)};
        Value r = callValue(*m, 2, args);
        if (!is(r, OT::List) || !((ObjList*)r.o())->tuple) fail("TypeError", "__mro_entries__ must return a tuple");
        roots.push_back(r);
        for (Value b : ((ObjList*)r.o())->v) out.push_back(b);
        changed = true;
    }
    for (Value b : out) inherit(c, b);
    if (changed) c->defineRaw(str("__orig_bases__"), Value::obj(written));
}
/** The direct bases without `object`. */
void VM::basesOf(ObjClass* c, ValVec& out) {
    for (size_t i = 0; i <= c->bases.size(); i++) {
        if ((int)i == c->natAt && c->nat) out.push_back(Value::obj(c->nat));
        if (i < c->bases.size()) out.push_back(Value::obj(c->bases[i]));
    }
    if (c->plain && out.empty()) out.push_back(Value::obj(objectClass));
}

void VM::inherit(ObjClass* c, Value base) {
    if (is(base, OT::Native) && ((ObjNative*)base.o())->isType) {
        auto* n = (ObjNative*)base.o();
        if (n->name == "type") { c->flags |= ObjClass::F_ISMETA; return; }
        if (n->name == "property" || n->name == "staticmethod" || n->name == "classmethod" || n->name == "enumerate" || n->name == "zip" || n->name == "map" || n->name == "filter" || n->name == "reversed") return inherit(c, *lazyGlobal(str("_" + n->name + "_base")));
        static const std::set<std::string> ok = {"dict", "list", "set", "frozenset", "str", "bytes", "bytearray", "tuple", "int", "float"};
        if (!ok.count(n->name)) fail("TypeError", "type '" + n->name + "' is not an acceptable base type");
        if (c->nat && c->nat != n) fail("TypeError", "multiple bases have instance lay-out conflict");
        c->nat = n;
        if (c->natAt < 0) c->natAt = (int)c->bases.size();
        c->flags |= ObjClass::F_NAT;
        return;
    }
    if (!is(base, OT::Class)) fail("TypeError", std::string("a base class must be a class, not ") + typeName(base));
    if (base.o() == objectClass) c->plain = true;
    if (base.o() == objectClass || base.o() == c) return;               // class X(object): the implicit base
    auto* b = (ObjClass*)base.o();
    if (b->nat) {
        if (c->nat && c->nat != b->nat) fail("TypeError", "multiple bases have instance lay-out conflict");
        c->nat = b->nat;
    }
    c->flags |= b->flags;
    if (b->meta && (!c->meta || b->meta->isSubclassOf(c->meta))) c->meta = b->meta;
    if (!c->base) c->base = b;
    c->bases.push_back(b);
    c->fieldHint = std::max(c->fieldHint, b->fieldHint);
    computeMro(c);
    classVer++;
}

/** Everything type.__new__ does after the namespace is known: __slots__, __set_name__, __init_subclass__. */
void VM::readyClass(ObjClass* c, const KwArgs& kw) {
    Value self = Value::obj(c);
    if (auto it = c->methods.find(str("__slots__")); it != c->methods.end()) {
        Rooted<ValVec> names(*this);
        Value sv = it->second;
        if (is(sv, OT::Str)) names.push_back(sv);
        else if (is(sv, OT::List)) names = ((ObjList*)sv.o())->v;
        else { Value i = iterate(sv), x; roots.push_back(i); while (iterNext((ObjIter*)i.o(), x)) names.push_back(x); roots.pop_back(); }
        bool all = !c->nat;
        for (auto* b : c->bases) all = all && b->slotted;
        c->slots.clear();
        for (auto* b : c->bases) c->slots.insert(c->slots.end(), b->slots.begin(), b->slots.end());
        for (auto& n : names) {
            if (!is(n, OT::Str)) fail("TypeError", "__slots__ items must be strings");
            if (((ObjStr*)n.o())->s == "__dict__") all = false;
            ObjStr* k = intern((ObjStr*)n.o());
            c->slots.push_back(k);
            // private names are mangled inside methods the same way
            if (k->s.size() > 2 && k->s[0] == '_' && k->s[1] == '_' && k->s.back() != '_') c->slots.push_back(str("_" + c->name->s + k->s));
        }
        c->slotted = all;
        classVer++;
    }
    const std::vector<ObjStr*> names = c->order;
    for (ObjStr* n : names) {
        auto it = c->methods.find(n);
        if (it == c->methods.end() || !is(it->second, OT::Inst)) continue;
        Value v = it->second;
        if (Value* sn = ((ObjInst*)v.o())->cls->lookup(str("__set_name__"))) { Value args[3] = {v, self, Value::obj(n)}; callValue(*sn, 3, args); }
    }
    if (Value* m = c->lookupAfter(c, str("__init_subclass__"))) {
        Value fn = is(*m, OT::Desc) ? ((ObjDesc*)m->o())->fn : *m;     // implicitly a classmethod
        callValue(fn, 1, &self, kw.empty() ? nullptr : &kw);
    } else if (!kw.empty() && !c->meta) fail("TypeError", c->name->s + ".__init_subclass__() takes no keyword arguments");
}

void VM::pickMeta(ObjClass* c, ObjDict* kw) {
    const Value key = strv("metaclass");
    Value* m = kw->find(key);
    if (!m) return;
    if (is(*m, OT::Class) && (((ObjClass*)m->o())->flags & ObjClass::F_ISMETA)) {
        auto* want = (ObjClass*)m->o();
        if (!c->meta || want->isSubclassOf(c->meta)) c->meta = want;
        else if (!c->meta->isSubclassOf(want)) fail("TypeError", "metaclass conflict: the metaclass of a derived class must be a (non-strict) subclass of the metaclasses of all its bases");
        c->flags |= ObjClass::F_META;
    } else if (!(is(*m, OT::Native) && ((ObjNative*)m->o())->name == "type")) fail("TypeError", "metaclass must be a class derived from type");
    kw->erase(key);
}

/** Before the body of a class statement: a metaclass with its own __prepare__ gives the mapping the body writes to. */
void VM::prepareClass(ObjClass* c, Value kwargs) {
    if (kwargs.isObj()) pickMeta(c, (ObjDict*)kwargs.o());
    if (!c->meta) return;
    Value* m = c->meta->lookup(str("__prepare__"));
    if (!m) return;
    Rooted<KwArgs> kw(*this);
    if (kwargs.isObj()) { auto* d = (ObjDict*)kwargs.o(); for (size_t i = 0; i < d->size(); i++) kw.push_back({intern(arg<ObjStr>(d->keys()[i])), d->vals()[i]}); }
    const RootScope keep(*this);
    ObjList* b = list(); b->tuple = true;
    roots.push_back(Value::obj(b));
    basesOf(c, b->v);
    Value args[2] = {Value::obj(c->name), Value::obj(b)};
    Value ns = callValue(getAttr(Value::obj(c->meta), str("__prepare__")), 2, args, kw.empty() ? nullptr : &kw);
    if (is(ns, OT::Dict) && !ns.o()->sub && ((ObjDict*)ns.o())->empty()) return;           // an ordinary dict: nothing special
    c->ns = ns;
    if (c->module) setIndex(ns, strv("__module__"), Value::obj(c->module));
    setIndex(ns, strv("__qualname__"), Value::obj(c->qualname()));
}

/** The class statement has run its body: the metaclass (if any) finishes the class. Returns what the name is bound to. */
Value VM::finishClass(ObjClass* c, Value kwargs) {
    Rooted<KwArgs> kw(*this);
    if (kwargs.isObj()) { auto* d = (ObjDict*)kwargs.o(); for (size_t i = 0; i < d->size(); i++) kw.push_back({intern(arg<ObjStr>(d->keys()[i])), d->vals()[i]}); }
    Value self = Value::obj(c);
    if (!c->meta) { readyClass(c, kw); return self; }
    ObjList* b = list(); b->tuple = true;
    roots.push_back(Value::obj(b));
    struct Pop { VM& vm; ~Pop() { vm.roots.pop_back(); } } pop{*this};
    basesOf(c, b->v);
    Value space = c->ns;
    c->ns = Value::nil();
    if (space.isNil()) space = Value::obj(dict());
    roots.push_back(space);
    Pop pop2{*this};
    if (is(space, OT::Dict) && ((ObjDict*)space.o())->empty()) {
        auto* ns = (ObjDict*)space.o();
        if (c->module) ns->set(strv("__module__"), Value::obj(c->module));
        ns->set(strv("__qualname__"), Value::obj(c->qualname()));
        for (auto* k : c->order) if (auto it = c->methods.find(k); it != c->methods.end()) ns->set(Value::obj(k), it->second);
    }
    Value args[4] = {Value::obj(c->meta), Value::obj(c->name), Value::obj(b), space};
    Value r = self;
    if (Value* nw = c->meta->lookup(str("__new__"))) {
        ObjClass* saved = pendingClass;
        pendingClass = c;
        struct Restore { VM& vm; ObjClass* s; ~Restore() { vm.pendingClass = s; } } rs{*this, saved};
        r = callValue(is(*nw, OT::Desc) ? ((ObjDesc*)nw->o())->fn : *nw, 4, args, kw.empty() ? nullptr : &kw);
    } else if (const bool made = is(space, OT::Dict) && std::all_of(c->order.begin(), c->order.end(), [&](ObjStr* k) { Value* v = ((ObjDict*)space.o())->find(Value::obj(k)); auto it = c->methods.find(k); return v && it != c->methods.end() && v->t() == it->second.t() && (v->isObj() ? v->o() == it->second.o() : ValueEq()(*v, it->second)); }); !made) {
        ObjClass* saved = pendingClass;
        pendingClass = c;
        struct Restore { VM& vm; ObjClass* s; ~Restore() { vm.pendingClass = s; } } rs{*this, saved};
        r = makeClass(c->meta, 3, args + 1, kw.empty() ? nullptr : &kw);
    } else readyClass(c, {});
    if (!is(r, OT::Class) || !((ObjClass*)r.o())->meta || !((ObjClass*)r.o())->meta->isSubclassOf(c->meta)) return r;
    if (Value* m = c->meta->lookup(s_init)) { args[0] = r; roots.push_back(r); Pop pop3{*this}; callValue(*m, 4, args, kw.empty() ? nullptr : &kw); }
    return r;
}

/** type(name, bases, namespace) and type.__new__(meta, name, bases, namespace, **kw). */
Value VM::makeClass(ObjClass* meta, int argc, Value* a, const KwArgs* kw) {
    if (argc != 3) fail("TypeError", "type.__new__() takes exactly 3 arguments (" + std::to_string(argc) + " given)");
    if (!is(a[0], OT::Str) || !is(a[1], OT::List) || !is(a[2], OT::Dict) || arg<ObjDict>(a[2])->isSet) fail("TypeError", "type() arguments must be (str, tuple, dict)");
    NativeScope scope(*this);
    auto* ns = arg<ObjDict>(a[2]);
    ObjClass* c = pendingClass;
    if (c && arg<ObjStr>(a[0])->s != c->name->s) {          // the metaclass makes some other class first
        Value* q = ns->find(strv("__qualname__"));
        if (!q || !is(*q, OT::Str) || ((ObjStr*)q->o())->s != c->qualname()->s) c = nullptr;
    }
    if (c) {
        // the class of the running class statement: its methods already belong to it, only differences are applied
        pendingClass = nullptr;
        const std::vector<ObjStr*> had = c->order;
        for (auto* k : had) if (!ns->find(Value::obj(k))) { c->methods.erase(k); c->order.erase(std::find(c->order.begin(), c->order.end(), k)); }
        Rooted<ValVec> now(*this);
        basesOf(c, now);
        auto& want = arg<ObjList>(a[1])->v;
        bool same = now.size() == want.size();
        for (size_t i = 0; same && i < now.size(); i++) same = now[i].o() == want[i].o();
        if (!same) { c->bases.clear(); c->mro.clear(); c->base = nullptr; c->nat = nullptr; c->natAt = -1; for (Value b : Rooted<ValVec>(*this, want)) inherit(c, b); }
        c->meta = nullptr;                                  // chosen again: the one that is asked for now, or that of a base
        for (auto* b : c->bases) if (b->meta && (!c->meta || b->meta->isSubclassOf(c->meta))) c->meta = b->meta;
        c->name = intern(arg<ObjStr>(a[0]));
    } else {
        c = alloc<ObjClass>(intern(arg<ObjStr>(a[0])));
        Value* mn = nullptr;
        if (!frames.empty()) mn = (frames.back().cl->fn->globals ? frames.back().cl->fn->globals : globals)->find(strv("__name__"));
        c->module = mn && is(*mn, OT::Str) ? intern((ObjStr*)mn->o()) : str("__main__");
        for (Value b : Rooted<ValVec>(*this, arg<ObjList>(a[1])->v)) inherit(c, b);
    }
    if (meta && (!c->meta || meta->isSubclassOf(c->meta))) c->meta = meta;
    if (c->meta) c->flags |= ObjClass::F_META;
    Value cv = Value::obj(c);
    for (size_t i = 0; i < ns->size(); i++) {
        if (!is(ns->keys()[i], OT::Str)) fail("TypeError", "names in a class namespace must be strings");
        ObjStr* k = intern(arg<ObjStr>(ns->keys()[i]));
        Value v = ns->vals()[i];
        if (k->s == "__module__" || k->s == "__qualname__") { if (is(v, OT::Str)) (k->s == "__module__" ? c->module : c->qual) = intern((ObjStr*)v.o()); continue; }
        auto it = c->methods.find(k);
        if (it != c->methods.end() && it->second.t() == v.t() && (v.isObj() ? it->second.o() == v.o() : ValueEq()(it->second, v))) continue;
        if (is(v, OT::Closure) && !((ObjClosure*)v.o())->owner) ((ObjClosure*)v.o())->owner = c;
        setAttrRaw(cv, k, v);
    }
    readyClass(c, kw ? *kw : KwArgs{});
    return cv;
}

// ---------------------------------------------------------------------- dict views

Value VM::viewSet(ObjView* v) {
    if (v->kind == ObjView::Values) return Value::obj(v);           // values() compare only by identity
    NativeScope ns(*this);
    ObjDict* s = dict(); s->isSet = true;
    for (size_t i = 0; i < v->d->size(); i++) {
        if (v->kind == ObjView::Keys) { s->set(v->d->keys()[i], Value::nil()); continue; }
        ObjList* t = list(); t->tuple = true; t->v = {v->d->keys()[i], v->d->vals()[i]};
        s->set(Value::obj(t), Value::nil());
    }
    return Value::obj(s);
}

bool VM::viewMethod(ObjView* v, const std::string& m, int argc, Value* a, Value& out) {
    if (m == "isdisjoint" && argc == 1) {
        Value it = iterate(a[0]), x;
        roots.push_back(it);
        bool hit = false;
        while (!hit && iterNext((ObjIter*)it.o(), x)) hit = contains(Value::obj(v), x);
        roots.pop_back();
        out = Value::boolean(!hit);
        return true;
    }
    if (m == "mapping") { out = Value::obj(v->d); return true; }
    // VX: list methods of the former d.keys() list that do not change it
    if (m == "index" || m == "count" || m == "copy") {
        Value l = callValue(global("list"), 1, std::array<Value, 1>{Value::obj(v)}.data());
        roots.push_back(l);
        bool f;
        out = invokeBuiltinMethod(l, str(m), argc, a, nullptr, f);
        roots.pop_back();
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------- slices

namespace {
struct Span { int64_t from, step, count; int64_t at(int64_t i) const { return from + i * step; } };
}
/** The size is asked for last: __index__ of the program may change it. */
template <class F> static Span spanOf(VM& vm, F size, Value lo, Value hi, Value st) {
    for (Value* v : {&st, &lo, &hi}) if (!v->isNil() && !v->isInt()) {
        if (is(*v, OT::BigInt)) { *v = Value::whole(bigToDouble(*v) < 0 ? -1000000000000000 : 1000000000000000); continue; }
        const double d = vm.numArg(*v, "slice");
        if (std::isnan(d)) vm.fail("TypeError", "slice indices must be integers or None");
        *v = Value::whole((int64_t)std::floor(std::max(-1e15, std::min(1e15, d))));
    }
    const int64_t n = (int64_t)size();
    int64_t step = st.isNil() ? 1 : vm.intArg(st, "slice step");
    if (step == 0) vm.fail("ValueError", "slice step cannot be zero");
    if (step < -n - 1) step = -n - 1;           // no overflow for huge steps
    if (step > n + 1) step = n + 1;
    const int64_t low = step > 0 ? 0 : -1, high = step > 0 ? n : n - 1;
    auto bound = [&](Value b, int64_t def) {
        if (b.isNil()) return def;
        double d = vm.numArg(b, "slice");
        if (std::isnan(d)) vm.fail("TypeError", "slice indices must be integers or None");
        int64_t k = d > 4e18 ? high : d < -4e18 ? low - 1 : (int64_t)std::floor(d);
        if (k < 0) k += n;
        return std::max(low, std::min(high, k));
    };
    int64_t a = bound(lo, step > 0 ? 0 : n - 1), b = bound(hi, step > 0 ? n : -1);
    int64_t cnt = step > 0 ? (b > a ? (b - a + step - 1) / step : 0) : (a > b ? (a - b - step - 1) / -step : 0);
    return {a, step, cnt};
}

Value VM::sliceGet(Value o, Value lo, Value hi, Value st) {
    if (o.isObj()) switch (o.o()->type) {
        case OT::List: {
            auto& v = ((ObjList*)o.o())->v;
            Span s = spanOf(*this, [&] { return v.size(); }, lo, hi, st);
            budget(s.count / 32 + 1);
            ObjList* r = list(); r->tuple = ((ObjList*)o.o())->tuple;
            if (s.step == 1) r->v.assign(v.begin() + s.from, v.begin() + s.from + s.count);
            else { r->v.reserve((size_t)s.count); for (int64_t i = 0; i < s.count; i++) r->v.push_back(v[s.at(i)]); }
            return Value::obj(r);
        }
        case OT::Bytes: {
            auto& d = ((ObjBytes*)o.o())->data;
            Span s = spanOf(*this, [&] { return d.size(); }, lo, hi, st);
            std::string r;
            if (s.step == 1) r = d.substr((size_t)s.from, (size_t)s.count);
            else for (int64_t i = 0; i < s.count; i++) r += d[s.at(i)];
            Value b = bytes(std::move(r));
            ((ObjBytes*)b.o())->mut = ((ObjBytes*)o.o())->mut;
            return b;
        }
        case OT::Str: {
            auto* x = (ObjStr*)o.o();
            const std::string& s = x->s;
            if (x->isAscii()) {
                Span sp1 = spanOf(*this, [&] { return s.size(); }, lo, hi, st);
                if (sp1.step == 1) return text(s.substr((size_t)sp1.from, (size_t)sp1.count));
                std::string r;
                for (int64_t i = 0; i < sp1.count; i++) r += s[sp1.at(i)];
                return text(std::move(r));
            }
            if (x->nchars == UINT32_MAX) budget((int64_t)s.size() / 256 + 1);
            Span sp1 = spanOf(*this, [&] { return x->chars(); }, lo, hi, st);
            std::string r;
            if (sp1.step == 1) { if (sp1.count) { const size_t from = x->byteAt((size_t)sp1.from); r = s.substr(from, x->byteAt((size_t)(sp1.from + sp1.count)) - from); } return text(std::move(r)); }
            budget((int64_t)s.size() / 256 + 1);
            std::vector<uint32_t> cs;
            for (size_t k = 0; k < s.size(); k++) if (ObjStr::starts(s[k])) cs.push_back((uint32_t)k);
            cs.push_back((uint32_t)s.size());
            for (int64_t i = 0; i < sp1.count; i++) { int64_t k = sp1.at(i); r.append(s, cs[k], cs[k + 1] - cs[k]); }
            return text(std::move(r));
        }
        case OT::Range: {
            auto* rg = (ObjRange*)o.o();
            Span s = spanOf(*this, [&] { return rg->size(); }, lo, hi, st);
            return Value::obj(alloc<ObjRange>(rg->start + s.from * rg->step, rg->start + (s.from + s.count * s.step) * rg->step, s.step * rg->step));
        }
        case OT::View: { Value l = callValue(global("list"), 1, &o); return sliceGet(l, lo, hi, st); }
        default: break;
    }
    fail("TypeError", std::string("'") + (o.isNil() ? "NoneType" : typeName(o)) + "' object is not subscriptable with a slice");
}

void VM::setSlice(Value o, Value lo, Value hi, Value st, Value v) {
    const bool isBytes = is(o, OT::Bytes) && ((ObjBytes*)o.o())->mut;
    if (!isBytes && (!is(o, OT::List) || isTuple(o))) fail("TypeError", std::string("'") + typeName(o) + "' object does not support slice assignment");
    NativeScope ns(*this);
    Rooted<ValVec> items(*this);
    if (is(v, OT::List)) items = ((ObjList*)v.o())->v;
    else { Value it = iterate(v), x; while (iterNext((ObjIter*)it.o(), x)) { items.push_back(x); if (items.size() > limits.maxCollection) error("Too many items"); } }
    auto put = [&](auto& l, auto conv) {
        typename std::remove_reference<decltype(l)>::type mid;
        for (auto& x : items) mid.push_back(conv(x));               // before the size is looked at: __index__ may change it
        Span s = spanOf(*this, [&] { return l.size(); }, lo, hi, st);
        if (s.step != 1) {
            if ((int64_t)items.size() != s.count) fail("ValueError", "attempt to assign sequence of size " + std::to_string(items.size()) + " to extended slice of size " + std::to_string(s.count));
            for (int64_t i = 0; i < s.count; i++) l[s.at(i)] = mid[i];
            return;
        }
        if (l.size() - s.count + items.size() > limits.maxCollection) error("List is too large");
        l.erase(l.begin() + s.from, l.begin() + s.from + s.count);
        l.insert(l.begin() + s.from, mid.begin(), mid.end());
    };
    if (isBytes) put(((ObjBytes*)o.o())->data, [&](Value x) { int64_t b = intArg(x, "bytearray"); if (b < 0 || b > 255) fail("ValueError", "byte must be in range(0, 256)"); return (char)b; });
    else put(((ObjList*)o.o())->v, [](Value x) { return x; });
}

void VM::delIndex(Value o, Value i) {
    if (o.isObj() && (o.o()->sub == 1 || o.o()->type == OT::Inst || o.o()->type == OT::Class)) {
        bool done = false;
        instanceOp(o, "__delitem__", i, done);
        if (done) return;
    }
    if (is(i, OT::Inst) && ((ObjInst*)i.o())->cls == sliceClass && (is(o, OT::List) || is(o, OT::Bytes))) {
        auto part = [&](const char* n) { return getAttr(i, str(n)); };
        Value lo = part("start"), hi = part("stop"), st = part("step");
        auto cutOut = [&](auto& l) {
            Span s = spanOf(*this, [&] { return l.size(); }, lo, hi, st);
            if (s.step < 0 && s.count) s = {s.at(s.count - 1), -s.step, s.count};
            typename std::remove_reference<decltype(l)>::type keep;
            int64_t next = s.from, left = s.count;
            for (int64_t k = 0; k < (int64_t)l.size(); k++) { if (left && k == next) { next += s.step; left--; } else keep.push_back(l[k]); }
            l = keep;
        };
        if (is(o, OT::List) && !isTuple(o)) { cutOut(((ObjList*)o.o())->v); return; }
        if (is(o, OT::Bytes) && ((ObjBytes*)o.o())->mut) { cutOut(((ObjBytes*)o.o())->data); return; }
    }
    auto pos = [&](auto& of) {
        if (is(i, OT::BigInt)) fail("IndexError", "cannot fit 'int' into an index-sized integer");
        int64_t k = intArg(i, "index");
        const int64_t n = (int64_t)of.size();
        if (k < 0) k += n;
        if (k < 0 || k >= n) fail("IndexError", "Index out of range (" + std::to_string(k) + ", length " + std::to_string(n) + ")");
        return k;
    };
    if (is(o, OT::List) && !isTuple(o)) { auto& v = ((ObjList*)o.o())->v; v.erase(v.begin() + pos(v)); return; }
    if (is(o, OT::Bytes) && ((ObjBytes*)o.o())->mut) { auto& d = ((ObjBytes*)o.o())->data; d.erase((size_t)pos(d), 1); return; }
    if (is(o, OT::Dict) && !((ObjDict*)o.o())->isSet && !((ObjDict*)o.o())->frozen) {
        if (!((ObjDict*)o.o())->erase(i)) failKey(i, "Key not found: " + toStr(i, true));
        return;
    }
    fail("TypeError", std::string("'") + (o.isNil() ? "NoneType" : typeName(o)) + "' object doesn't support item deletion");
}

// ---------------------------------------------------------------------- tracebacks

/** Notes the frames from the innermost one down to `from` (each frame only once, however often the error is rethrown). */
void VM::noteTrace(VxError& e, size_t from) {
    for (size_t i = std::min(frames.size(), e.traceLo); i-- > from;) {
        auto& f = frames[i];
        size_t at = f.ip - f.cl->fn->code.data();
        if (at > 0) at--;
        if (e.trace.size() < 1200) e.trace.push_back({f.cl->fn, at < f.cl->fn->lines.size() ? f.cl->fn->lines[at] : 0});
    }
    e.traceLo = std::min(e.traceLo, from);
}

/** An error reaches an except block: remembers what was being handled when it was raised, and the frames it passed. */
void VM::settleError(VxError& e, Value exc) {
    if (!is(exc, OT::Inst)) return;
    auto* in = (ObjInst*)exc.o();
    if (is(curExc, OT::Inst) && curExc.o() != exc.o()) {
        ObjStr* ck = str("__context__");
        if (!in->fields.count(ck)) {
            // no cycles: exc may already be in the chain of the error being handled
            Value c = curExc;
            bool cycle = false;
            for (int i = 0; i < 1000 && is(c, OT::Inst); i++) {
                if (c.o() == exc.o()) { cycle = true; break; }
                auto it = ((ObjInst*)c.o())->fields.find(ck);
                c = it == ((ObjInst*)c.o())->fields.end() ? Value::nil() : it->second;
            }
            if (!cycle) in->fields[ck] = curExc;
        }
    }
    if (e.trace.empty()) return;
    auto* l = (ObjList*)in->aux;
    if (!l) { l = list(); l->v = {Value::nil(), Value::num(0)}; in->aux = l; in->fields.touch(); }        // the first pair: the traceback object made last and its length
    if (l->v.size() < 4000) for (auto& [fn, line] : e.trace) { l->v.push_back(Value::obj(fn)); l->v.push_back(Value::num(line)); }
    e.trace.clear();
}

}  // namespace vx
