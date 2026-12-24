// VX – the virtual machine and the public C++ interface of the language.
//
// Source text (indentation, def, class, lists, dicts, f-strings, comprehensions) is compiled to bytecode and run by a
// stack VM written for VX.
//
// Sandbox: a program has no access to files, the network or the system, only to functions registered by the host.
// Limits: instructions per entry into the VM, call depth, size of lists and strings, memory of objects.
#pragma once

#ifdef _MSC_VER
#include <intrin.h>
#endif
#include <algorithm>
#include <cstdint>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <random>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <initializer_list>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <new>
#include <unordered_map>
#include <vector>

#if defined(_MSC_VER)
#define VX_INLINE __forceinline
#else
#define VX_INLINE inline __attribute__((always_inline))
#endif

namespace vx {

struct Obj;
struct VM;
struct ObjInst;
struct ObjClass;


// VX_INLINE: small functions of the interpreter loop; without it GCC stops inlining when the loop grows.

enum class VT : uint8_t { Nil, Bool, Num, Obj };

/** Whole numbers below this (2^51) are kept inside a Value, larger ones are BigInt objects. */
constexpr double INT_LIMIT = 2251799813685248.0;
struct Value;
Value bigValue(double v);       // bigint.cpp: a whole number that does not fit into a Value, as an object of the VM of this thread

/** One value in 8 bytes: a double, or something else in the bit patterns that no computed double has (they would all be "not a number").
 *
 *    below 7FF8…, 8000… to FFF0…     float; the only NaN is 7FF8 0000 0000 0000
 *    7FFA 0000 0000 000x             None, no value, False, True
 *    7FFC pppp pppp pppp             object: its address in 48 bits
 *    FFF0 0000 0000 0001 …           int: FFF8 0000 0000 0000 + n, for |n| < 2^51 */
struct Value {
    static constexpr uint64_t INT0 = 0xFFF8000000000000ull, INT_MIN_W = 0xFFF0000000000001ull, NAN_W = 0x7FF8000000000000ull;
    static constexpr uint64_t NIL_W = 0x7FFA000000000000ull, UNSET_W = NIL_W + 1, FALSE_W = NIL_W + 2, TRUE_W = NIL_W + 3, OBJ_W = 0x7FFC000000000000ull;
    uint64_t w = NIL_W;
    Value() = default;
    static Value raw(uint64_t bits) { Value x; x.w = bits; return x; }
    static Value nil() { return Value(); }
    static Value unset() { return raw(UNSET_W); }                 // local variable without a value (reads as an error, never leaves its slot)
    static Value boolean(bool v) { return raw(FALSE_W + v); }
    /** For |v| < 2^51. */
    static Value whole(int64_t v) { return raw(INT0 + (uint64_t)v); }
    static Value fnum(double v) { return raw(v == v ? std::bit_cast<uint64_t>(v) : NAN_W); }
    /** An int; a number with a fraction, infinity and NaN become a float. */
    static Value num(double v) {
        if (v > -INT_LIMIT && v < INT_LIMIT) [[likely]] { const int64_t n = (int64_t)v; return (double)n == v ? whole(n) : fnum(v); }
        return bigValue(v);
    }
    static Value numf(double v, bool isFloat) { return isFloat ? fnum(v) : num(v); }
    static Value obj(Obj* v) { return raw(OBJ_W | (uint64_t)(uintptr_t)v); }
    bool isUnset() const { return w == UNSET_W; }
    bool isNil() const { return (w & ~1ull) == NIL_W; }
    bool isBool() const { return (w | 1) == TRUE_W; }
    bool isObj() const { return w >> 50 == OBJ_W >> 50; }
    bool isNum() const { return w - NIL_W >= 0x0006000000000000ull; }
    bool isInt() const { return w >= INT_MIN_W; }
    bool isFloat() const { return w < INT_MIN_W && isNum(); }
    VT t() const { return isNum() ? VT::Num : isObj() ? VT::Obj : isBool() ? VT::Bool : VT::Nil; }
    bool fl() const { return isFloat(); }                         // a number that is a float
    bool b() const { return w & 1; }
    int64_t i() const { return (int64_t)(w - INT0); }             // of an int
    double f() const { return std::bit_cast<double>(w); }         // of a float
    double n() const { return isInt() ? (double)i() : f(); }
    Obj* o() const { return (Obj*)(uintptr_t)(w & 0x0000FFFFFFFFFFFFull); }
};

enum class OT : uint8_t { Str, List, Dict, Func, Closure, Upval, Native, Class, Inst, Bound, Range, Iter, Vec, Gen, Desc, Lazy, Bytes, BigInt, View, NumBox, Weak, Module };

struct Obj {
    OT type;
    uint8_t marked = 0;     // reached by the last GC: an old object. New ones are 0. 3: also in VM::others
    uint8_t sub = 0;        // 1 = instance of a VX class derived from a built-in type (class X(dict)): class and attributes in SubInfo;
                            // 2 = instance whose class defines __getattribute__ (no attribute fast paths)
    uint8_t pool = 0;       // size class in the VM's pool (0 = plain new/delete)
    uint32_t bigSize = 0;   // size of a large object outside the pool (counted in the memory limit)
    explicit Obj(OT t) : type(t) {}
    virtual ~Obj() = default;
};

struct ObjStr : Obj {
    std::string s;
    size_t hash;
    // Names and constants (VM::str) up to INTERN_MAX bytes are interned: one object per text, equality = same pointer.
    // Results of computations (VM::newStr) are not: building text costs no table lookup.
    // Not interned: equal by content, hash computed on first use, and while a single local variable owns one
    // (`s += x` in a loop) it is appended in place instead of copied – O(n) instead of O(n²).
    bool interned = true;
    bool hashed = true;
    bool field = false;     // some object has or had an attribute of this name in its own fields: a method of that name may be hidden
    bool owned = false;
    int8_t ofDict = -1;     // the name of a method of dict (-1 = not checked yet)
    int8_t ascii = -1;      // all bytes < 0x80 (-1 = not checked yet): character positions are byte positions
    uint32_t nchars = UINT32_MAX;                // characters in a text that is not ASCII (UINT32_MAX = not counted yet)
    std::unique_ptr<uint32_t[]> marks;           // … and where every 64th of them starts, for long texts: indexing takes no walk from the start
    ObjStr(std::string v, size_t h) : Obj(OT::Str), s(std::move(v)), hash(h) {}
    static bool plain(const std::string& t) {
        size_t i = 0;
        const char* p = t.data();
        for (; i + 32 <= t.size(); i += 32) { uint64_t a[4]; std::memcpy(a, p + i, 32); if ((a[0] | a[1] | a[2] | a[3]) & 0x8080808080808080ull) return false; }
        for (; i < t.size(); i++) if ((unsigned char)p[i] > 127) return false;
        return true;
    }
    static bool starts(char c) { return ((unsigned char)c & 0xC0) != 0x80; }
    bool isAscii() { if (ascii < 0) ascii = plain(s); return ascii == 1; }
    size_t chars();
    size_t byteAt(size_t ch);                    // first byte of a character; the size of the text past its end
    size_t charAt(size_t byte);                  // number of the character that starts there
    void changed() { hashed = false; ascii = -1; nchars = UINT32_MAX; marks.reset(); }
    size_t getHash() { if (!hashed) { hash = std::hash<std::string>()(s); hashed = true; } return hash; }
};
constexpr size_t INTERN_MAX = 256;
inline bool sameText(ObjStr* a, ObjStr* b) {
    if (a->interned && b->interned) return a == b;
    if (a->hashed && b->hashed && a->hash != b->hash) return false;
    return a->s == b->s;
}

/** Hash of a dict key / set item. Instances with __hash__ run VX code; lists, dicts and sets raise TypeError. */
/** Hash of a number as a key. Equal numbers have equal hashes: 1, 1.0 and True, and a long integer that a float can hold. */
inline size_t numHash(double d) {
    uint64_t x;
    if (d == 0) d = 0;          // -0.0
    std::memcpy(&x, &d, 8);
    x = (x ^ (x >> 32)) * 0x9E3779B97F4A7C15ull;
    return (size_t)(x ^ (x >> 29));
}
struct ValueHash { size_t operator()(const Value& v) const; };
/** Same, but an instance's hash computed by the last ValueHash is reused: no VX code runs while a table is rebuilt. */
size_t cachedHash(const Value& v);
/** Keys whose hashing or comparison may need more than a look at the value itself. */
inline bool complexKey(const Value& v);
struct ValueEq { bool operator()(const Value& a, const Value& b) const; };

/** Memory of lists, dicts and long integers outside the object pool, counted per VM while it is held. */
struct VM;
struct MemCount {
    VM* vm = nullptr;
    std::atomic<int64_t> bytes{0};
    int64_t soft = 32 << 20;            // above this the GC runs at the next safe point
    int64_t hard = INT64_MAX;           // above this the program ends (sandbox limit)
    bool* pending = nullptr;
    static constexpr size_t FROM = 256; // smaller blocks are bounded by the number of objects
    static MemCount*& current() { static thread_local MemCount* c = nullptr; return c; }       // of the VM running in this thread
    static void grow(size_t n);
    static void shrink(size_t n) noexcept { if (MemCount* c = current()) c->bytes.fetch_sub((int64_t)n, std::memory_order_relaxed); }
};
template <class T> struct CountAlloc {
    using value_type = T;
    using is_always_equal = std::true_type;
    CountAlloc() = default;
    template <class U> CountAlloc(const CountAlloc<U>&) noexcept {}
    T* allocate(size_t n) {
        const size_t b = n * sizeof(T);
        if (n > SIZE_MAX / sizeof(T)) throw std::bad_alloc();
        if (b >= MemCount::FROM) MemCount::grow(b);
        return (T*)::operator new(b);
    }
    void deallocate(T* p, size_t n) noexcept {
        if (n * sizeof(T) >= MemCount::FROM) MemCount::shrink(n * sizeof(T));
        ::operator delete((void*)p);
    }
    template <class U> bool operator==(const CountAlloc<U>&) const noexcept { return true; }
};
/** Array of values in a list or dict. Every way to change it notes that it was changed: the GC looks again only at old containers that were
 *  (VM::gc). So code that only reads should take it as const; code that forgets is slower, never wrong. */
/** An old container is changed for the first time since the last GC (`part` is a member of it): VM::remembered. */
void rememberOwner(const void* part);

class ValVec : private std::vector<Value, CountAlloc<Value>> {
    using Base = std::vector<Value, CountAlloc<Value>>;
    friend struct ObjDict;
    Base& w() { if (!changed) [[unlikely]] { changed = true; rememberOwner(this); } return *this; }
public:
    bool changed = true;
    using Base::value_type;
    using Base::iterator;
    using Base::const_iterator;
    using Base::reverse_iterator;
    using Base::difference_type;
    using Base::size_type;
    using Base::reference;
    using Base::const_reference;
    using Base::size;
    using Base::empty;
    using Base::capacity;
    using Base::reserve;
    using Base::pop_back;
    using Base::clear;
    using Base::cbegin;
    using Base::cend;
    ValVec() = default;
    ValVec(const ValVec& o) : Base(o) {}
    ValVec(ValVec&& o) noexcept : Base(std::move((Base&)o)) {}
    explicit ValVec(size_t n) : Base(n) {}
    ValVec(size_t n, const Value& v) : Base(n, v) {}
    ValVec(std::initializer_list<Value> l) : Base(l) {}
    template <class It> requires (!std::is_integral_v<It>) ValVec(It a, It b) : Base(a, b) {}
    ValVec& operator=(const ValVec& o) { w() = (const Base&)o; return *this; }
    ValVec& operator=(ValVec&& o) { o.w(); w() = std::move((Base&)o); return *this; }
    ValVec& operator=(std::initializer_list<Value> l) { w() = l; return *this; }
    void swap(ValVec& o) { o.w(); w().swap(o); }
    const Value* data() const { return Base::data(); }
    Value* data() { return w().data(); }
    const Value& operator[](size_t i) const { return Base::operator[](i); }
    Value& operator[](size_t i) { return w()[i]; }
    const_iterator begin() const { return Base::begin(); }
    const_iterator end() const { return Base::end(); }
    iterator begin() { return w().begin(); }
    iterator end() { return w().end(); }
    reverse_iterator rbegin() { return w().rbegin(); }
    reverse_iterator rend() { return w().rend(); }
    const Value& back() const { return Base::back(); }
    Value& back() { return w().back(); }
    const Value& front() const { return Base::front(); }
    Value& front() { return w().front(); }
    void push_back(const Value& v) { w().push_back(v); }
    template <class... A> Value& emplace_back(A&&... x) { return w().emplace_back(std::forward<A>(x)...); }
    void resize(size_t n) { w().resize(n); }
    void resize(size_t n, const Value& v) { w().resize(n, v); }
    template <class... A> void assign(A&&... x) { w().assign(std::forward<A>(x)...); }
    template <class... A> iterator insert(const_iterator at, A&&... x) { return w().insert(at, std::forward<A>(x)...); }
    iterator insert(const_iterator at, std::initializer_list<Value> l) { return w().insert(at, l); }
    iterator erase(const_iterator a) { return w().erase(a); }
    iterator erase(const_iterator a, const_iterator b) { return w().erase(a, b); }
};

struct ObjList : Obj {
    ValVec v;
    bool tuple = false;
    ObjList() : Obj(OT::List) {}
};

/** Dict that keeps insertion order (like Python).
 *  Small dicts (up to SMALL items) have no hash table: a linear search is faster and allocates nothing. */
struct ObjDict : Obj {
    static constexpr size_t SMALL = 8;
    bool isSet = false;     // a set: same structure, values unused
    bool frozen = false;    // frozenset, or a read-only view (obj.__dict__)
    Value ownerKey(const Value& k) const;       // attribute names are interned strings
    Obj* module = nullptr;      // the ObjModule whose names these are
    ObjInst* owner = nullptr;   // obj.__dict__: this table holds the attributes of that instance
    uint32_t shadows = 0;   // names of a module: how often one appeared that hides a built-in name
    uint32_t ver = 0;       // changes with every structural change: detects a __hash__/__eq__ that modifies this table
    ObjDict() : Obj(OT::Dict) {}
    static size_t mix(size_t h) { h ^= h >> 33; h *= 0xff51afd7ed558ccdULL; h ^= h >> 33; return h; }
    ObjDict(const ObjDict&) = delete;
    size_t size() const { return ks.size() - holes; }
    bool empty() const { return size() == 0; }
    /** Keys and values without gaps, in insertion order. */
    ValVec& keys() { if (holes) [[unlikely]] compact(); return ks; }
    ValVec& vals() { if (holes) [[unlikely]] compact(); return vs; }
    // raw positions: a removed entry stays as a hole until the table is rebuilt (erase is O(1))
    size_t rawSize() const { return ks.size(); }
    size_t rawFirst() const { return head; }
    const ValVec* rawKeys() const { return &ks; }
    const ValVec* rawVals() const { return &vs; }
    uint32_t epoch = 0;     // changes when holes are squeezed out: raw positions moved
    bool rawLive(size_t i) const { return !ks[i].isUnset(); }
    const Value& rawKey(size_t i) const { return ks[i]; }
    Value& rawVal(size_t i) { return vs[i]; }
    const Value& rawVal(size_t i) const { return vs[i]; }
    bool changed() const { return ks.changed || vs.changed; }
    const void* changedAt() const { return &vs.changed; }
    /** find() for a reader. */
    const Value* look(Value k) const { const size_t i = slot(k); return i == SIZE_MAX ? nullptr : &vs[i]; }
    void touch() { ks.w(); }
    void settled() { ks.changed = vs.changed = false; }
    void copyFrom(ObjDict* o) { ver++; ks = o->keys(); vs = o->vals(); index = o->index; tombs = o->tombs; holes = head = 0; }
    void reserve(size_t n) { ks.reserve(n); vs.reserve(n); }
    /** Position of a key (raw), or SIZE_MAX. */
    size_t slot(Value k, int tries = 0) const {
        if (index.empty()) {
            const size_t n = ks.size();
            if (k.t() == VT::Obj && k.o()->type == OT::Str && ((ObjStr*)k.o())->interned) {     // interned text: same object = same key
                for (size_t i = 0; i < n; i++) if (ks[i].t() == VT::Obj) {
                    Obj* o = ks[i].o();
                    if (o == k.o()) return i;
                    if (o->type == OT::Str) { if (!((ObjStr*)o)->interned && ((ObjStr*)o)->s == ((ObjStr*)k.o())->s) return i; }
                    else if (o->type == OT::Inst && sameKey(i, k)) return i;
                }
                return SIZE_MAX;
            }
            if (k.t() == VT::Num && k.n() < INT_LIMIT && k.n() > -INT_LIMIT) {       // larger floats may equal a long integer
                for (size_t i = 0; i < n; i++) if ((ks[i].t() == VT::Num && ks[i].n() == k.n()) || (ks[i].t() == VT::Bool && (ks[i].b() ? 1.0 : 0.0) == k.n()) || (ks[i].t() == VT::Obj && complexKey(ks[i]) && sameKey(i, k))) return i;
                return SIZE_MAX;
            }
            const uint32_t v0 = ver;
            if (complexKey(k)) { (void)ValueHash()(k); if (ver != v0) [[unlikely]] return again(k, tries); }      // unhashable → TypeError; refreshes the cached hash
            ValueEq eq;
            for (size_t i = 0; i < n; i++) {
                const Value key = ks[i];
                if (eq(key, k)) { if (ver != v0) [[unlikely]] return again(k, tries); return i; }
                if (ver != v0) [[unlikely]] return again(k, tries);
            }
            return SIZE_MAX;
        }
        const size_t mask = index.size() - 1;
        if (k.t() == VT::Obj && k.o()->type == OT::Str && !k.o()->sub) [[likely]] {
            auto* str = (ObjStr*)k.o();
            const size_t h0 = str->getHash();
            for (size_t h = mix(h0) & mask;; h = (h + 1) & mask) {
                const uint32_t e = index[h];
                if (!e) return SIZE_MAX;
                if (e == TOMB) continue;
                const Value& key = ks[e - 1];
                if (key.t() != VT::Obj) continue;
                if (key.o() == k.o()) return e - 1;
                if (key.o()->type == OT::Str && !key.o()->sub) {
                    auto* o = (ObjStr*)key.o();
                    if (!(o->interned && str->interned) && o->getHash() == h0 && o->s == str->s) return e - 1;
                    continue;
                }
                const uint32_t v0 = ver;
                const Value kv = key;
                const bool same = ValueEq()(kv, k);
                if (ver != v0) [[unlikely]] return again(k, tries);
                if (same) return e - 1;
            }
        }
        const uint32_t v0 = ver;
        const size_t hv = mix(ValueHash()(k));
        if (ver != v0) [[unlikely]] return again(k, tries);
        ValueEq eq;
        for (size_t h = hv & mask;; h = (h + 1) & mask) {
            const uint32_t e = index[h];
            if (!e) return SIZE_MAX;
            if (e == TOMB) continue;
            const Value key = ks[e - 1];
            if (k.t() == VT::Num && key.t() == VT::Num) { if (key.n() == k.n()) return e - 1; continue; }
            if (eq(key, k)) { if (ver != v0) [[unlikely]] return again(k, tries); return e - 1; }
            if (ver != v0) [[unlikely]] return again(k, tries);
        }
    }
    /** __eq__ or __hash__ of a key has changed the dict: the search starts again, a limited number of times. */
    size_t again(const Value& k, int tries) const { if (tries > 100) changedDuringLookup(); return slot(k, tries + 1); }
    Value* find(Value k) { size_t i = slot(k); return i == SIZE_MAX ? nullptr : &vs[i]; }
    void set(Value k0, Value v) {
        const Value k = owner ? ownerKey(k0) : k0;
        size_t i = slot(k);
        if (i != SIZE_MAX) { vs[i] = v; return; }
        ver++;
        if (ks.size() == ks.capacity() || vs.size() == vs.capacity()) { const size_t n = std::max<size_t>(4, ks.size() * 2); ks.reserve(n); vs.reserve(n); }      // may throw: before anything changes
        ks.push_back(k); vs.push_back(v);
        if (!index.empty()) { if ((ks.size() + tombs) * 2 > index.size()) reindex(ks.size() - holes < index.size() / 4 ? index.size() : index.size() * 2); else insertIndex(ks.size() - 1); }
        else if (ks.size() > SMALL) reindex(32);
    }
    bool erase(Value k) {
        size_t i = slot(k);
        if (i == SIZE_MAX) return false;
        ver++;
        if (index.empty()) { ks.erase(ks.begin() + i); vs.erase(vs.begin() + i); return true; }
        for (size_t mask = index.size() - 1, h = mix(cachedHash(ks[i])) & mask;; h = (h + 1) & mask) if (index[h] == (uint32_t)(i + 1)) { index[h] = TOMB; break; }
        tombs++;
        if (i + 1 == ks.size()) {
            do { ks.pop_back(); vs.pop_back(); if (!ks.empty() && ks.back().isUnset()) holes--; else break; } while (true);
            if (ks.empty()) clear();
            else if (head >= ks.size()) head = 0;
            return true;
        }
        ks[i] = Value::unset();
        vs[i] = Value();
        holes++;
        if (i == head) while (ks[head].isUnset()) head++;
        if (holes > 32 && holes > ks.size() / 2) compact();
        return true;
    }
    void clear() { ver++; ks.clear(); vs.clear(); index.clear(); holes = tombs = head = 0; }
private:
    static constexpr uint32_t TOMB = 0xFFFFFFFFu;
    ValVec ks, vs;
    size_t holes = 0, tombs = 0, head = 0;      // removed entries in ks, removed marks in index, first live position
    // Open-addressing index over ks (0 = empty, otherwise position + 1); empty while the dict is small.
    // One allocation for the whole table instead of one node per key (std::unordered_map).
    std::vector<uint32_t, CountAlloc<uint32_t>> index;
    /** key number i == k, where __eq__ of the program may run and change this dict: then the search is over with an error. */
    bool sameKey(size_t i, const Value& k) const { const uint32_t v0 = ver; const Value key = ks[i]; const bool same = ValueEq()(key, k); checkVer(v0); return same; }
    void checkVer(uint32_t v0) const { if (ver != v0) [[unlikely]] changedDuringLookup(); }
    [[noreturn]] static void changedDuringLookup();
    void compact() {
        size_t o = 0;
        for (size_t i = 0; i < ks.size(); i++) if (!ks[i].isUnset()) { ks[o] = ks[i]; vs[o] = vs[i]; o++; }
        ks.resize(o); vs.resize(o);
        holes = head = 0;
        epoch++;
        reindex(32);
    }
    void insertIndex(size_t i) {
        size_t mask = index.size() - 1;
        size_t h = mix(cachedHash(ks[i])) & mask;
        while (index[h] && index[h] != TOMB) h = (h + 1) & mask;
        if (index[h] == TOMB) tombs--;
        index[h] = (uint32_t)(i + 1);
    }
    void reindex(size_t n) {
        while (n < (ks.size() - holes) * 2 + 2) n *= 2;
        if (holes) {
            size_t o = 0;
            for (size_t i = 0; i < ks.size(); i++) if (!ks[i].isUnset()) { ks[o] = ks[i]; vs[o] = vs[i]; o++; }
            ks.resize(o); vs.resize(o);
            holes = head = 0;
            epoch++;
        }
        index.assign(n, 0);
        tombs = 0;
        for (size_t i = 0; i < ks.size(); i++) insertIndex(i);
    }
};

/** A module. Its names are in a dict of their own: module.__dict__, globals(). */
struct ObjModule : Obj {
    ObjDict* d;
    explicit ObjModule(ObjDict* names) : Obj(OT::Module), d(names) {}
};
/** The names of a module, or null when the value is something else. */
inline ObjDict* moduleDict(const Value& v) { return v.isObj() && v.o()->type == OT::Module ? ((ObjModule*)v.o())->d : nullptr; }

/** Cache of one attribute access in the code: where the name was found last time. */
struct AttrIC {
    ObjClass* cls = nullptr;    // class for which `m` is valid (together with VM::classVer)
    Value m;                    // the class member
    uint32_t ver = 0;
    uint32_t slot = 0;          // position among the instance's fields
};

struct UpvalDesc { bool local; uint16_t index; };

namespace jit { struct Info; }
/** What the JIT made for a function. A copy of the function starts without it. */
struct JitPtr {
    jit::Info* p = nullptr;
    JitPtr() = default;
    JitPtr(const JitPtr&) {}
    JitPtr& operator=(const JitPtr&) { return *this; }
    ~JitPtr();
};
struct ObjFunc : Obj {
    JitPtr jit;
    void* entry = nullptr;                  // machine code of the whole function (called by other machine code)
    uint32_t calls = 0;                     // calls so far, up to the number that wakes the JIT
    bool callOff = false;                   // the function as a whole stays with the interpreter
    uint32_t heat = 0;                      // jumps back so far, up to the number that wakes the JIT
    std::vector<uint8_t> loopOff;           // instruction → 1: the loop that begins there stays with the interpreter
    std::string name;
    int nparams = 0;            // including the ones with defaults
    std::vector<int16_t> defIdx;    // parameter → position in the closure's defaults, -1 = required
    int fastArgc = -1;              // positional arguments that need no further processing (-1: never)
    int nlocals = 0;
    std::vector<ObjStr*> paramNames;
    std::vector<std::string> localNames;    // slot → name, for UnboundLocalError
    std::vector<uint32_t> code;
    std::vector<int> lines;
    std::vector<Value> consts;
    std::vector<UpvalDesc> upvals;
    std::vector<std::string> upNames;       // names of `upvals`
    /** Places of the variables of a closure in the order of their names (as in Python); upvals.size() stands for the class. */
    std::vector<size_t> freeOrder(bool cls) const {
        std::vector<size_t> o;
        for (size_t i = 0; i < upvals.size() + cls; i++) o.push_back(i);
        auto n = [&](size_t i) { return i < upNames.size() ? upNames[i] : std::string("__class__"); };
        std::sort(o.begin(), o.end(), [&](size_t a, size_t b) { return n(a) < n(b); });
        return o;
    }
    int firstLine = 0;                      // of its def, its first decorator or its lambda
    bool usesClass = false;                 // super() or __class__: its closure has a cell for the class
    std::vector<uint16_t> icIdx;    // instruction → position in `ic` + 1 (attribute instructions only)
    std::vector<AttrIC> ic;
    std::string file;
    enum : uint8_t { Plain, Coroutine, AsyncGen } async = Plain;     // async def
    std::vector<uint32_t> gcache;   // inline cache of globals: constant → index in globals + 1
    uint32_t gshadows = 0;          // ObjDict::shadows of its module when the built-in names in gcache were found
    bool isMethod = false;
    bool isGenerator = false;   // contains yield: calling it returns a generator
    int npos = 0;               // positional parameters before *args
    std::string qual;           // qualified name when it differs from `name`: Class.method, f.<locals>.g
    const std::string& qualname() const { return qual.empty() ? name : qual; }
    int posOnly = 0;            // parameters before `/`: not accepted by name
    VX_INLINE AttrIC& cacheAt(size_t at) {
        if (!icIdx.empty()) [[likely]] { if (uint16_t i = icIdx[at]) [[likely]] return ic[i]; }
        return newCache(at);
    }
    AttrIC& newCache(size_t at) {
        if (icIdx.empty()) { icIdx.assign(code.size(), 0); ic.reserve(8); ic.emplace_back(); }
        if (ic.size() > 60000) return ic[0];
        icIdx[at] = (uint16_t)ic.size();
        return ic.emplace_back();
    }
    ObjDict* globals = nullptr; // module globals (nullptr = the VM's root globals)
    ObjStr* doc = nullptr;
    int varargs = -1, varkw = -1;   // slots of *args / **kwargs (−1: none)
    ObjFunc() : Obj(OT::Func) {}
    /** Everything but the header of the GC; the caches start empty. */
    void copyFrom(const ObjFunc& o) { const Obj header = *this; *this = o; (Obj&)*this = header; icIdx.clear(); ic.clear(); gcache.clear(); heat = calls = 0; entry = nullptr; callOff = false; loopOff.clear(); }
};

struct ObjUpval : Obj {
    Value* loc;
    Value closed;
    ObjUpval* nextOpen = nullptr;
    explicit ObjUpval(Value* l) : Obj(OT::Upval), loc(l) {}
};

struct ObjClass;

struct ObjClosure : Obj {
    ObjFunc* fn;
    std::vector<ObjUpval*> up;
    std::vector<Value> defaults;
    ObjClass* owner = nullptr;      // class of the method (for super())
    ObjDict* attrs = nullptr;       // fn.name = value (created on first use)
    ObjDict* own = nullptr;         // changed __name__, __doc__ …
    ObjList* defTuple = nullptr;    // f.__defaults__ = … : what was set, also when the function has no use for it
    ObjDict* kwDict = nullptr;      // f.__kwdefaults__ once somebody has asked for it: changes in it count at the next call
    Obj* annot = nullptr;           // function that builds __annotations__, then the dict itself
    explicit ObjClosure(ObjFunc* f) : Obj(OT::Closure), fn(f) {}
};

using KwArgs = std::vector<std::pair<ObjStr*, Value>>;
using NativeFn = std::function<Value(VM&, int argc, Value* args, const KwArgs* kw)>;

struct ObjNative : Obj {
    std::string name;
    NativeFn fn;
    Value self;                       // for methods of built-in types
    Value keep;                       // an object the C++ function has captured: alive as long as the function
    bool isType = false;              // int, str, list…: a type object (isinstance, type(x) is int)
    uint8_t minArgs = 0, maxArgs = 255;     // checked before every call
    bool noKeywords = false;                // named arguments are an error
    bool plain = false;               // a global function like len(): as a class attribute it does not become a method
    bool binds() const { return !isType && !plain; }
    ObjNative(std::string n, NativeFn f) : Obj(OT::Native), name(std::move(n)), fn(std::move(f)) {}
};

struct ObjClass : Obj {
    ObjStr* name;
    ObjClass* base = nullptr;                     // first base (kept for simple single-inheritance code paths)
    std::vector<ObjClass*> bases;                 // all bases, in declaration order
    std::vector<ObjClass*> mro;                   // C3 linearisation: this class first (empty = only this class)
    std::unordered_map<ObjStr*, Value> methods;   // methods and class attributes
    uint32_t fieldHint = 0;                       // most fields an instance had: new instances reserve this many
    bool hasProp = false;                         // a property, data descriptor or __setattr__ was stored here (slow setattr)
    enum : uint8_t { F_NEW = 1, F_EXC = 2, F_META = 4, F_ISMETA = 8, F_NAT = 16, F_GETATTR = 32 };
    uint8_t flags = 0;                            // F_NEW: __new__, F_EXC: exception, F_META: has a metaclass, F_ISMETA: is one,
                                                  // F_NAT: derived from a built-in type, F_GETATTR: defines __getattribute__
    bool scope = false;                           // not a class: `ns` holds the locals of exec()
    Value ns;                                     // the namespace __prepare__ returned, while the class body runs
    ObjNative* nat = nullptr;                     // the built-in type (dict, list, str, int…) for F_NAT
    bool plain = false;                           // class X(object): the base was written
    int natAt = -1;                               // its place among the direct bases, -1: a base brought it
    bool open = false;                            // its class statement is still running
    bool slotted = false;                         // every class in the MRO has __slots__: only these names may be set
    std::vector<ObjStr*> slots;
    bool slotAllowed(ObjStr* n) const { for (auto* s : slots) if (s == n) return true; return false; }
    Value* initM = nullptr;                       // cached lookup of __init__ (valid for initVer == VM::classVer)
    uint32_t initVer = 0, propVer = 0;
    bool propCache = false;
    ObjClass* meta = nullptr;                     // metaclass: its methods work on the class itself
    ObjStr* qual = nullptr;                       // __qualname__ when it differs from the name
    ObjStr* qualname() const { return qual ? qual : name; }
    ObjStr* module = nullptr;                     // __module__ (null = built in)
    std::vector<ObjStr*> order;                   // definition order of `methods`
    ObjDict* view = nullptr;                      // the __dict__ made last, valid while viewVer == VM::classVer
    uint32_t viewVer = 0;
    uint32_t serial = 0;                          // order of creation
    VM* vm = nullptr;                             // for hashing and comparing instances used as dict keys
    void define(ObjStr* k, Value v);
    void defineRaw(ObjStr* k, Value v) { if (methods.find(k) == methods.end()) order.push_back(k); methods[k] = v; }
    inline bool anyProp();
    bool findProp() const { if (hasProp) return true; for (ObjClass* c : mro) if (c->hasProp) return true; return false; }
    explicit ObjClass(ObjStr* n) : Obj(OT::Class), name(n) {}
    Value* lookup(ObjStr* k) {
        if (mro.empty()) { auto it = methods.find(k); return it == methods.end() ? nullptr : &it->second; }
        for (ObjClass* c : mro) { auto it = c->methods.find(k); if (it != c->methods.end()) return &it->second; }
        return nullptr;
    }
    /** Lookup starting after class `after` in this class's MRO (for super()). */
    Value* lookupAfter(ObjClass* after, ObjStr* k) {
        bool past = false;
        for (ObjClass* c : mro.empty() ? std::vector<ObjClass*>{this} : mro) {
            if (past) { auto it = c->methods.find(k); if (it != c->methods.end()) return &it->second; }
            if (c == after) past = true;
        }
        return nullptr;
    }
    bool isSubclassOf(const ObjClass* k) const {
        if (k == this) return true;
        for (ObjClass* c : mro) if (c == k) return true;
        return false;
    }
};

/** Exact integer outside ±2^53 (sign + magnitude, base 2^32). Smaller integers are plain numbers. */
using Words = std::vector<uint32_t, CountAlloc<uint32_t>>;      // digits of a long integer in base 2^32, the lowest one first
struct ObjBigInt : Obj {
    bool neg = false;
    Words mag;
    ObjBigInt() : Obj(OT::BigInt) {}
};
struct VM;
bool isIntLike(Value v);
double bigToDouble(Value v);
bool bigEquals(Value v, double d);              // exactly
bool bigArith(VM& vm, int op, Value a, Value b, Value& out);
void sortValues(VM& vm, ValVec& v, Value key, bool reverse);     // stable; safe with any __lt__
Value makeInt(VM& vm, bool neg, Words mag);
Value intOf(VM& vm, double whole);              // a float without a fraction as an exact integer
int bigCompare(VM& vm, Value a, Value b);
std::string bigToString(Value v);
bool builtinHas(const std::string& type, const std::string& n);
/** Digits of |v| in the given base (2, 8, 10 or 16); neg = sign. */
std::string intDigits(VM& vm, Value v, int base, bool& neg);
/** & | ^ << >> on integers of any size (two's complement, like Python). */
Value bigBits(VM& vm, int op, Value a, Value b);
int64_t bitLength(VM& vm, Value v, int64_t* ones = nullptr);
size_t bigHash(Value v);
bool parseBigInt(VM& vm, const std::string& s, Value& out);
bool parseInt(VM& vm, const std::string& s, int base, Value& out);

/** Immutable byte string (Python `bytes`): b"..." literals, str.encode(), bytes(...). Not interned. */
struct ObjBytes : Obj {
    std::string data;
    bool mut = false;       // bytearray
    explicit ObjBytes(std::string d) : Obj(OT::Bytes), data(std::move(d)) {}
};

/** Lazy iterator of map / filter / zip / enumerate: produces items only while being iterated (like Python). */
struct ObjLazy : Obj {
    enum Kind : uint8_t { Map, Filter, Zip, Enumerate, AGen } kind;     // AGen: `agen.__anext__()` and friends, waiting for await
    Value fn;                   // map/filter function (filter: None = truthiness)
    std::vector<Value> its;     // source iterators (ObjIter)
    double counter = 0;         // enumerate
    bool done = false, started = false, strict = false;     // zip(strict=True)
    explicit ObjLazy(Kind k) : Obj(OT::Lazy), kind(k) {}
};

/** Descriptor stored in a class: staticmethod, classmethod or property (getter + optional setter). */
struct ObjDesc : Obj {
    enum Kind : uint8_t { Static, ClassMethod, Property } kind;
    Value fn, setter, deleter;
    ObjDict* attrs = nullptr;                          // attributes set on a staticmethod or classmethod object
    ObjDesc(Kind k, Value f) : Obj(OT::Desc), kind(k), fn(f) {}
};

/** Live view of a dict: d.keys(), d.values(), d.items(). */
struct ObjView : Obj {
    enum Kind : uint8_t { Keys, Values, Items } kind;
    ObjDict* d;
    ObjView(Kind k, ObjDict* x) : Obj(OT::View), kind(k), d(x) {}
};

/** Value of a class derived from int or float (class Meters(float)). */
struct ObjNumBox : Obj {
    Value v;
    explicit ObjNumBox(Value x) : Obj(OT::NumBox), v(x) {}
};
/** Handle of a weak reference: the collector clears `target` instead of keeping it alive. */
struct ObjWeak : Obj {
    Obj* target;
    Obj* owner;             // object to call when the target dies (null: nobody), itself held weakly
    ObjWeak(Obj* t, Obj* o) : Obj(OT::Weak), target(t), owner(o) {}
};
inline Value unbox(Value v) { return v.t() == VT::Obj && v.o()->type == OT::NumBox ? ((ObjNumBox*)v.o())->v : v; }

/** Class and attributes of an instance of a class derived from a built-in type; stored right after the object. */
struct SubInfo { ObjClass* cls = nullptr; ObjInst* attrs = nullptr; size_t hcache = 0; };
inline SubInfo* subInfo(Obj* o) {
    switch (o->type) {
        case OT::Str: return (SubInfo*)((ObjStr*)o + 1);
        case OT::List: return (SubInfo*)((ObjList*)o + 1);
        case OT::Dict: return (SubInfo*)((ObjDict*)o + 1);
        case OT::Bytes: return (SubInfo*)((ObjBytes*)o + 1);
        default: return (SubInfo*)((ObjNumBox*)o + 1);
    }
}

/** Instance fields: an array of pairs in insertion order, plus a small hash index when there are many. The first fields
 *  live inside the instance's own memory block, so creating an object is one allocation. After obj.__dict__ was asked
 *  for, the fields live in that dict: both always show the same attributes. */
class FieldMap {
public:
    using Entry = std::pair<ObjStr*, Value>;
    struct Ref { ObjStr* first; Value& second; const Ref* operator->() const { return this; } };
    struct iterator {
        FieldMap* m;
        size_t i;
        Ref operator*() const { return m->at(i); }
        Ref operator->() const { return m->at(i); }
        iterator& operator++() { i++; return *this; }
        bool operator==(const iterator& o) const { return i == o.i; }
        bool operator!=(const iterator& o) const { return i != o.i; }
    };
    ObjDict* dict = nullptr;        // fields moved here (obj.__dict__)
    const Entry* entries() const { return items; }
    Entry* change() { touch(); return items; }
    void touch() { if (!changed) [[unlikely]] { changed = true; rememberOwner(this); } }
    uint32_t n = 0, cap = 0;
    bool inl = false;               // items is inside the instance
    bool changed = true;            // since the last GC (see ValVec)
    const void* itemsAt() const { return &items; }
    FieldMap() = default;
    FieldMap(const FieldMap&) = delete;
    FieldMap& operator=(const FieldMap&) = delete;
    ~FieldMap() { if (items && !inl) std::free((void*)items); std::free(table); }
    void useInline(void* mem, uint32_t c) { items = (Entry*)mem; cap = c; inl = true; }
    Ref at(size_t i) { touch(); if (dict) [[unlikely]] return {(ObjStr*)dict->keys()[i].o(), dict->vals()[i]}; return {items[i].first, items[i].second}; }
    size_t size() const { return dict ? dict->size() : n; }
    bool empty() const { return size() == 0; }
    iterator begin() { return {this, 0}; }
    iterator end() { return {this, size()}; }
    /** The value at a position, only to read it. */
    const Value& read(size_t i) const { if (dict) [[unlikely]] return ((const ObjDict*)dict)->rawVal(i); return items[i].second; }
    size_t index(ObjStr* k) {
        if (dict) [[unlikely]] { (void)dict->keys(); size_t i = dict->slot(Value::obj((Obj*)k)); return i == SIZE_MAX ? dict->size() : i; }
        if (!table) { for (uint32_t i = 0; i < n; i++) if (items[i].first == k) return i; return n; }
        size_t mask = tcap - 1;
        for (size_t h = hash(k) & mask;; h = (h + 1) & mask) {
            uint32_t i = table[h];
            if (i == 0) return n;
            if (items[i - 1].first == k) return i - 1;
        }
    }
    iterator find(ObjStr* k) { return {this, index(k)}; }
    size_t count(ObjStr* k) { return index(k) != size() ? 1 : 0; }
    /** The attributes are from now on those of `d` (obj.__dict__ = d). The JIT looks at `dict`, so names need no mark here. */
    void adopt(ObjDict* d) { touch(); n = 0; std::free(table); table = nullptr; tcap = 0; dict = d; }
    void reserve(size_t c) { if (c > cap && !dict) grow((uint32_t)c); }
    bool erase(ObjStr* k) {
        if (dict) return dict->erase(Value::obj((Obj*)k));
        size_t i = index(k);
        if (i == n) return false;
        for (size_t j = i + 1; j < n; j++) items[j - 1] = items[j];
        n--;
        if (table) rehash(tcap);       // positions after the removed field moved
        return true;
    }
    Value& operator[](ObjStr* k) {
        touch();
        size_t i = index(k);
        if (i == size()) k->field = true;
        if (dict) [[unlikely]] { if (i == dict->size()) { dict->set(Value::obj((Obj*)k), Value()); i = dict->slot(Value::obj((Obj*)k)); } return dict->vals()[i]; }
        if (i != n) return items[i].second;
        if (n == cap) grow(cap ? cap * 2 : 4);
        new (&items[n]) Entry(k, Value());
        n++;
        if (table) { if (n * 2 > tcap) rehash(tcap * 2); else insertIndex(n - 1); }
        else if (n > SMALL) rehash(32);
        return items[n - 1].second;
    }
    void moveTo(ObjDict* d) {
        touch();
        for (uint32_t i = 0; i < n; i++) d->set(Value::obj((Obj*)items[i].first), items[i].second);
        n = 0;
        std::free(table); table = nullptr; tcap = 0;
        dict = d;
    }
private:
    Entry* items = nullptr;
    static constexpr size_t SMALL = 8;
    uint32_t* table = nullptr;       // 0 = empty, otherwise index + 1
    uint32_t tcap = 0;
    void grow(uint32_t c) {
        Entry* p = (Entry*)std::malloc(sizeof(Entry) * c);
        if (!p) throw std::bad_alloc();
        for (uint32_t i = 0; i < n; i++) new (&p[i]) Entry(items[i]);
        if (items && !inl) std::free((void*)items);
        items = p; cap = c; inl = false;
    }
    static size_t hash(ObjStr* k) { auto x = (uintptr_t)k; x ^= x >> 17; x *= 0xed5ad4bbu; x ^= x >> 11; return (size_t)x; }
    void insertIndex(size_t i) {
        size_t mask = tcap - 1;
        size_t h = hash(items[i].first) & mask;
        while (table[h]) h = (h + 1) & mask;
        table[h] = (uint32_t)(i + 1);
    }
    void rehash(size_t c) {
        std::free(table);
        table = (uint32_t*)std::calloc(c, sizeof(uint32_t));
        if (!table) { tcap = 0; throw std::bad_alloc(); }
        tcap = (uint32_t)c;
        for (size_t i = 0; i < n; i++) insertIndex(i);
    }
};

struct ObjInst : Obj {
    ObjClass* cls;
    FieldMap fields;
    /** Host data (e.g. a scene object of the engine); not reachable from scripts. */
    void* host = nullptr;
    size_t hcache = 0;      // last value of __hash__ (0 = none)
    Obj* aux = nullptr;     // exceptions: list of [function, line, …] for the traceback
    explicit ObjInst(ObjClass* c) : Obj(OT::Inst), cls(c) {}
};

struct ObjBound : Obj {
    Value self;
    Value method;
    ObjBound(Value s, Value m) : Obj(OT::Bound), self(s), method(m) {}
};

struct ObjRange : Obj {
    double start, stop, step;
    int64_t istart = 0, istop = 0, istep = 0;       // the same as integers, when `ints` (for the JIT)
    bool ints;
    ObjRange(double a, double b, double s) : Obj(OT::Range), start(a), stop(b), step(s) {
        constexpr double M = INT_LIMIT;
        ints = std::fabs(a) < M && std::fabs(b) < M && std::fabs(s) < M;
        if (ints) { istart = (int64_t)a; istop = (int64_t)b; istep = (int64_t)s; ints = (double)istart == a && (double)istop == b && (double)istep == s; }
    }
    int64_t size() const;
};

/** Native 3D vector (Vec3): numbers inside the object, arithmetic in C++ without VX method calls. */
struct ObjVec : Obj {
    double x, y, z;
    ObjVec(double a, double b, double c) : Obj(OT::Vec), x(a), y(b), z(c) {}
};

struct ObjIter : Obj {
    Value src;
    int64_t i = 0;
    uint32_t seen = 0, epoch = 0;       // dict: items given so far, ObjDict::epoch
    bool reversed = false;              // made by reversed(): `src` holds the items in the order in which they are given
    size_t n = 0;       // size of a dict when the iteration began: adding or removing keys meanwhile is an error
    void start(ObjDict* d) { n = d->size(); i = (int64_t)d->rawFirst(); epoch = d->epoch; }
    /** Raw position of the next key of a dict, or -1 at the end. The caller has checked the size. */
    int64_t nextKey(ObjDict* d) {
        if (i == INT64_MAX) return -1;
        if (epoch != d->epoch) { epoch = d->epoch; i = seen; }
        while (i < (int64_t)d->rawSize() && !d->rawLive((size_t)i)) i++;
        if (i >= (int64_t)d->rawSize()) { i = INT64_MAX; return -1; }
        seen++;
        return i++;
    }
    explicit ObjIter(Value s) : Obj(OT::Iter), src(s) {
        if (s.isObj() && s.o()->type == OT::Dict) start((ObjDict*)s.o());
        else if (s.isObj() && s.o()->type == OT::View) start(((ObjView*)s.o())->d);
    }
};

/** Script error: a message with a line number. */
struct VxError : std::runtime_error {
    int line;
    std::string kind;       // error class seen by the script (empty = Error)
    Value payload;          // the object given to raise (nil = create it from kind and the message)
    std::vector<std::pair<ObjFunc*, int>> trace;    // innermost frame first; valid until the error is handled
    size_t traceLo = (size_t)-1;                    // lowest frame already noted
    bool fatal = false;     // sandbox limit (time, memory): scripts cannot catch it
    bool pending = false;   // `text` is not made yet: str(payload) may run code of the program (VM::finishText)
    std::string text;       // message set later, "" = the one given at the start
    const char* what() const noexcept override { return text.empty() ? std::runtime_error::what() : text.c_str(); }
    VxError(const std::string& m, int l = 0, std::string k = {}) : std::runtime_error(m), line(l), kind(std::move(k)) {}
    std::string full() const { return line > 0 ? "Line " + std::to_string(line) + ": " + what() : what(); }
};

/** Mersenne Twister MT19937: the same seed gives the same numbers as Python's random module. */
struct Twister {
    static constexpr uint32_t N = 624;
    uint32_t s[N];
    uint32_t i = N;
    explicit Twister(uint32_t n = 0) { seed(&n, 1); }
    void seed(const uint32_t* key, size_t len);
    void refill();
    uint32_t next() {
        if (i >= N) refill();
        uint32_t y = s[i++];
        y ^= y >> 11; y ^= y << 7 & 0x9d2c5680u; y ^= y << 15 & 0xefc60000u;
        return y ^ y >> 18;
    }
    double real() { const uint32_t a = next() >> 5, b = next() >> 6; return (a * 67108864.0 + b) / 9007199254740992.0; }
    uint64_t bits(int k) {              // k <= 64
        if (k <= 0) return 0;
        if (k <= 32) return next() >> (32 - k);
        const uint64_t low = next();
        return low | (uint64_t)(next() >> (64 - k)) << 32;
    }
    uint64_t below(uint64_t n) {        // 0 <= r < n
        if (n < 2) { return 0; }
        const int k = 64 - std::countl_zero(n);
        uint64_t r;
        do r = bits(k); while (r >= n);
        return r;
    }
};

struct Limits {
    int64_t instructionsPerRun = 5'000'000;   // per call from the host (e.g. the update of one frame)
    int maxDepth = 200;
    size_t maxCollection = 1'000'000;
    size_t maxString = 1'000'000;
    size_t maxObjects = 2'000'000;
    size_t maxPoolBytes = 256u << 20;         // memory of the object pool (released with the VM)
    size_t maxStringBytes = 512u << 20;       // all live text, bytes, lists, dicts and long integers together (they live outside the pool)
    size_t maxIntWords = 4096;                // digits of an integer in base 2^32: 4096 = about 39 000 decimal digits
#if defined(__SANITIZE_ADDRESS__)
    size_t nativeStack = 6u << 20;
#else
    size_t nativeStack = 512u << 10;          // C++ stack for built-ins and VX code calling each other (threads often have only 1 MB)
#endif
};

/** What a program may do outside the VM. The host sets it before running a program; no VX code can change it.
 *  sandbox (default): nothing. standard: files, network, environment, threads. trusted: also other programs and native libraries. */
struct Policy {
    enum Profile : uint8_t { Sandbox, Standard, Trusted } profile = Sandbox;
    bool read = false, write = false, net = false, env = false, run = false, threads = false, ffi = false;
    std::vector<std::string> readRoots, writeRoots;     // not empty: only inside these folders
    std::vector<std::string> hosts;                     // not empty: only these hosts (host or host:port)
    static Policy make(Profile p) {
        Policy x;
        x.profile = p;
        x.read = x.write = x.net = x.env = x.threads = p != Sandbox;
        x.run = x.ffi = p == Trusted;
        return x;
    }
};

struct DepthGuard {
    int& d;
    explicit DepthGuard(int& x) : d(x) { d++; }
    ~DepthGuard() { d--; }
};

struct ObjGen;
struct ObjLazy;
struct CallFrame {
    ObjClosure* cl;
    const uint32_t* ip;
    uint32_t base;          // first slot index (slot 0 = first parameter / self); 32 bits keep the frame at 40 bytes
    uint32_t ret;           // where the result goes after return
    bool init = false;      // __init__: returns the object instead of None
    uint8_t binop = 0;      // inlined operator method (op + 1): NotImplemented → TypeError
    ObjGen* gen = nullptr;  // this frame runs a generator (yield suspends it)
};

struct Handler { size_t frame; size_t stack; uint32_t target; Value exc; };     // exc: the error being handled around this try

/** Values in containers that C++ code keeps on the heap (see VM::gcNested). */
struct LocalRoots {
    LocalRoots*& head;
    LocalRoots* prev;
    explicit LocalRoots(VM& vm);
    LocalRoots(const LocalRoots&) = delete;
    LocalRoots& operator=(const LocalRoots&) = delete;
    virtual void mark(VM& vm) const = 0;
protected:
    ~LocalRoots() { head = prev; }
};
/** Rooted<ValVec> v(vm): a container whose values stay alive as long as it does. */
template <class C> struct Rooted final : C, LocalRoots {
    template <class... A> explicit Rooted(VM& vm, A&&... a) : C(std::forward<A>(a)...), LocalRoots(vm) {}
    Rooted& operator=(C o) { C::operator=(std::move(o)); return *this; }
    void mark(VM& vm) const override;
};

/** Generator: a suspended function. Its frame (locals + temporaries) and try-blocks are saved here between yields. */
struct ObjGen : Obj {
    ObjClosure* cl;
    std::vector<Value> saved;           // stack slice of the frame from its base
    uint32_t ip = 0;                    // offset into cl->fn->code
    std::vector<Handler> handlers;      // try-blocks of the frame (frame = 0, stack relative to base)
    bool running = false, done = false;
    bool wrapped = false;               // async generator: the last yield was `yield`, not `await`
    std::vector<std::pair<uint32_t, ObjUpval*>> ups;    // variables shared with closures, reattached on resume
    Value retval;                       // value of `return` kept for an outer `yield from`
    Value exc;                          // error the generator is handling while it is suspended
    bool inYieldFrom = false;           // suspended inside `yield from` (resumes the same instruction)
    explicit ObjGen(ObjClosure* c) : Obj(OT::Gen), cl(c) {}
};

/** The object behind an argument of a built-in function, which must be of this type: programs can call every built-in function with anything. */
template <class T> struct TypeTag;
struct ObjStr;
template <> struct TypeTag<ObjStr> { static constexpr OT type = OT::Str; };
struct ObjList;
template <> struct TypeTag<ObjList> { static constexpr OT type = OT::List; };
struct ObjDict;
template <> struct TypeTag<ObjDict> { static constexpr OT type = OT::Dict; };
struct ObjFunc;
template <> struct TypeTag<ObjFunc> { static constexpr OT type = OT::Func; };
struct ObjClosure;
template <> struct TypeTag<ObjClosure> { static constexpr OT type = OT::Closure; };
struct ObjNative;
template <> struct TypeTag<ObjNative> { static constexpr OT type = OT::Native; };
struct ObjClass;
template <> struct TypeTag<ObjClass> { static constexpr OT type = OT::Class; };
struct ObjBigInt;
template <> struct TypeTag<ObjBigInt> { static constexpr OT type = OT::BigInt; };
struct ObjBytes;
template <> struct TypeTag<ObjBytes> { static constexpr OT type = OT::Bytes; };
struct ObjLazy;
template <> struct TypeTag<ObjLazy> { static constexpr OT type = OT::Lazy; };
struct ObjDesc;
template <> struct TypeTag<ObjDesc> { static constexpr OT type = OT::Desc; };
struct ObjView;
template <> struct TypeTag<ObjView> { static constexpr OT type = OT::View; };
struct ObjNumBox;
template <> struct TypeTag<ObjNumBox> { static constexpr OT type = OT::NumBox; };
struct ObjWeak;
template <> struct TypeTag<ObjWeak> { static constexpr OT type = OT::Weak; };
struct ObjInst;
template <> struct TypeTag<ObjInst> { static constexpr OT type = OT::Inst; };
struct ObjBound;
template <> struct TypeTag<ObjBound> { static constexpr OT type = OT::Bound; };
struct ObjRange;
template <> struct TypeTag<ObjRange> { static constexpr OT type = OT::Range; };
struct ObjVec;
template <> struct TypeTag<ObjVec> { static constexpr OT type = OT::Vec; };
struct ObjIter;
template <> struct TypeTag<ObjIter> { static constexpr OT type = OT::Iter; };
struct ObjGen;
template <> struct TypeTag<ObjGen> { static constexpr OT type = OT::Gen; };
struct ObjModule;
template <> struct TypeTag<ObjModule> { static constexpr OT type = OT::Module; };
[[noreturn]] inline void badArgument() { throw VxError("bad argument type for a built-in function", 0, "TypeError"); }
template <class T> inline T* arg(const Value& v) {
    if (!v.isObj() || v.o()->type != TypeTag<T>::type) [[unlikely]] badArgument();
    return (T*)v.o();
}
/** A built-in function may look at arguments it did not get: they have no value, and not that of an earlier call. */
[[noreturn]] void wrongCount(const ObjNative* f, int argc);
/** Before every call of a C++ function: the number of arguments is right, and those that are missing read as unset. */
inline void noMore(const ObjNative* f, Value* a, int argc) {
    if (argc < f->minArgs || (argc > f->maxArgs && f->maxArgs != 255)) [[unlikely]] wrongCount(f, argc);
    for (int i = argc; i < 6; i++) a[i] = Value::unset();
}

struct VM {
    VM();
    ~VM();
    VM(const VM&) = delete;
    VM& operator=(const VM&) = delete;

    Limits limits;
    std::function<void(const std::string&)> print = [](const std::string&) {};
    std::function<void(const std::string&, bool err)> writeRaw;     // optional: text as it is written, not line by line; an empty text = flush()
    std::atomic<bool> interrupted{false};           // set from a signal handler or another thread: KeyboardInterrupt
    std::string printPending;                       // print(..., end=...) text not yet ended by a newline
    std::function<void(const std::string&)> printErr;   // sys.stderr lines (empty: same as print)
    std::string errPending;
    std::vector<std::string> sysArgv, sysPath;      // sys.argv / sys.path (set by the host; empty in games)
    int hostMaxDepth = 0;                           // recursion cap set by the host; sys.setrecursionlimit cannot exceed it
    void emitText(const std::string& text, bool err, bool flush = false);   // writes text, whole lines go to the host
    void installSysNatives();
    bool inlineBinop(uint32_t op, Value a, Value b);
    ObjStr* binopNames[13] = {};

    /** Compiles and runs module code (functions, classes, globals). */
    void runMain(const std::string& source, const std::string& name);
    void shadowed(ObjDict* mod);
    void run(const std::string& source, const std::string& name = "main");
    /** Compiles without running: returns the syntax error or an empty string. */
    static std::string check(const std::string& source);

    Value call(Value fn, const std::vector<Value>& args);
    Value exceptionOf(Value v);             // what `raise v` raises: an exception object, or a TypeError
    Value global(const std::string& name);
    bool hasGlobal(const std::string& name);
    void setGlobal(const std::string& name, Value v);
    void defineNative(const std::string& name, NativeFn fn);
    /** Values held by the host: the GC will not free them. */
    std::vector<Value> roots;
    /** Optional: called while marking (the host marks its own objects). */
    std::function<void(VM&)> markHost;

    /** Call-frame stack. A thin wrapper over std::vector so that push_back is always inlined in the call path. */
    struct FrameStack {
        CallFrame* d = nullptr;
        size_t n = 0, cap = 0;
        FrameStack() = default;
        FrameStack(const FrameStack&) = delete;
        void swap(FrameStack& o) { std::swap(d, o.d); std::swap(n, o.n); std::swap(cap, o.cap); }
        FrameStack& operator=(const FrameStack&) = delete;
        ~FrameStack() { delete[] d; }
        void grow(size_t want) {
            size_t c = cap ? cap * 2 : 64;
            while (c < want) c *= 2;
            CallFrame* nd = new CallFrame[c];
            for (size_t i = 0; i < n; i++) nd[i] = d[i];
            delete[] d;
            d = nd; cap = c;
        }
        VX_INLINE void push_back(const CallFrame& f) { if (n == cap) [[unlikely]] grow(n + 1); d[n++] = f; }
        VX_INLINE CallFrame& back() { return d[n - 1]; }
        VX_INLINE void pop_back() { n--; }
        VX_INLINE size_t size() const { return n; }
        VX_INLINE bool empty() const { return n == 0; }
        void clear() { n = 0; }
        void resize(size_t k) { if (k > cap) grow(k); for (size_t i = n; i < k; i++) d[i] = CallFrame{}; n = k; }
        void reserve(size_t k) { if (k > cap) grow(k); }
        const void* dataAt() const { return &d; }
        const void* sizeAt() const { return &n; }
        const void* capAt() const { return &cap; }
        CallFrame& operator[](size_t i) { return d[i]; }
        CallFrame* begin() { return d; }
        CallFrame* end() { return d + n; }
    };
    FrameStack frames;
    bool ownsProcess = false;       // the vx command: the program may redirect the standard streams
    Policy policy;
    void checkRead(const std::string& path);        // PermissionError when the policy does not allow it
    void checkWrite(const std::string& path);
    void checkNet(const std::string& host, int port);
    void checkRun();

    // ---- threads: one runs at a time; the others keep their own stack here
    struct Context {
        std::vector<Value> stack, roots;
        size_t sp = 0;
        FrameStack frames;
        std::vector<Handler> handlers;
        ObjUpval* openUpvals = nullptr;
        Value curExc, prevExc, genThrow;
        std::vector<std::string> importing;
        ObjClass* pendingClass = nullptr;
        ObjDict* compilingGlobals = nullptr;
        int nativeDepth = 0, dataDepth = 0;
        const char* stackBase = nullptr;
        LocalRoots* localRoots = nullptr;
        uintptr_t regs[24];
        const char* stackTop = nullptr;
        bool scannable = false;                     // regs is filled: the stack below stackBase can be searched for pointers
        bool bareRaise = false, safe = false;       // safe: suspended where every object it uses is on its stack
    };
    void swapContext(Context& c);
    std::vector<Context*> contexts;                 // the suspended ones
    std::unordered_map<std::string, std::shared_ptr<void>> nativeState;     // open files, child processes… of the library
    struct Threads;
    std::shared_ptr<Threads> threads;
    bool stopThreads(double seconds);
    /** Lets other threads run while this one waits (sleep, lock, socket): blocking native calls keep it in scope. */
    struct Unlocked { VM& vm; explicit Unlocked(VM& v); ~Unlocked(); };

    // ---- objects
    ObjStr* str(std::string_view s);                // interned: names, constants
    ObjStr* newStr(std::string s);                  // result of a computation
    Value text(std::string s) { return Value::obj(newStr(std::move(s))); }
    ObjStr* intern(ObjStr* s) { return s->interned ? s : str(s->s); }
    ObjStr* charStr[128] = {};                      // one-character strings
    Value strv(std::string_view s) { return Value::obj(str(s)); }
    ObjList* list();
    ObjDict* dict();
    Value bytes(std::string d) {
        if (d.size() > limits.maxString) error("bytes object too large");
        if (d.size() > 64) { strBytes += d.size(); if (strBytes >= nextGcBytes) gcPending = true; }
        return Value::obj(alloc<ObjBytes>(std::move(d)));
    }
    Value vec(double x, double y, double z) { return Value::obj(alloc<ObjVec>(x, y, z)); }
    /** A native function whose C++ closure holds `kept`. */
    ObjNative* holding(const std::string& name, Value kept, NativeFn fn) { ObjNative* n = alloc<ObjNative>(name, std::move(fn)); n->keep = kept; return n; }
    template <class T, class... A> T* alloc(A&&... a) { return allocX<T>(0, std::forward<A>(a)...); }
    template <class T, class... A> T* allocX(size_t extra, A&&... a);      // extra bytes right after the object
    void mark(Value v);
    std::vector<Value> bootModules;               // name, module, name, module …: made in C++ at the start; a program may take one out of sys.modules and import it again
    std::vector<std::vector<Value>*> pinned;      // values C++ code keeps for good (CPython bridge)
    void markObj(Obj* o);
    MemCount mem;
    std::vector<Obj*> reprPath;             // containers whose text is being made
    size_t strBytes = 0, nextGcBytes = 32u << 20;   // text bytes since the last GC / threshold
    /** Without `full` only what is new since the last time is looked at, unless it is time for everything. */
    void gc(bool full = false, bool nested = false);
    void markRoots();
    void children(Obj* o);                  // marks what an object refers to
    void spread();                          // … and what those refer to, until nothing is left on markStack
    size_t oldAfterFull = 0;                // objects that lived after the last full GC
    size_t objectCount() const { return nobjects; }

    // ---- helpers (used by the built-ins and the engine)
    std::string toStr(Value v, bool repr = false);
    bool truthy(Value v) const;
    bool equal(Value a, Value b);
    double numArg(Value v, const char* what);
    int64_t intArg(Value v, const char* what);
    int64_t sizeArg(Value v, const char* what);     // a position or a count: numbers out of range mean "as far as possible" (sys.maxsize)
    [[noreturn]] void error(const std::string& m);
    /** An error of a given class (TypeError, IndexError, KeyError, …) that except can catch. */
    [[noreturn]] void fail(const char* kind, const std::string& m);
    Value keyError(Value key, const std::string& m);
    [[noreturn]] void failKey(Value key, const std::string& m);    // KeyError with args == (key,) like Python
    /** raise value: an error instance or class, or any value (becomes Error). */
    [[noreturn]] void throwValue(Value v);
    /** Error object of class `kind` with a message. */
    Value makeError(const std::string& kind, const std::string& msg);
    Value curExc;                                   // the error being handled (for a bare `raise`)
    std::unordered_map<std::string, ObjClass*> errClasses;
    Twister rng{12345};                             // every VM has its own random generator
    Value getAttr(Value obj, ObjStr* name);
    bool findAttr(Value obj, ObjStr* name, Value& out);
    bool quietMiss = false, missed = false;         // between findAttr and getAttrRaw
    void setAttr(Value obj, ObjStr* name, Value v);
    Value getIndex(Value obj, Value idx);
    void setIndex(Value obj, Value idx, Value v);
    Value iterate(Value src);          // iterator
    bool iterNext(ObjIter* it, Value& out);
    int64_t length(Value v);
    Value callValue(Value fn, int argc, Value* args, const KwArgs* kw = nullptr);
    int compare(Value a, Value b);
    bool richCompare(int op, Value a, Value b);     // < > <= >= for anything but two numbers
    Value compareOp(int op, Value a, Value b);      // every comparison operator, including in / is
    Value makeFunction(int argc, Value* args, const KwArgs* kw);
    struct Counted { const ObjStr* name = nullptr; uint32_t key = 0; };
    Counted counted[512];                           // calls of built-in methods whose number of arguments was right
    /** A call that needs no new frame: of a built-in function, or of a method of a built-in type. false = not one of these, nothing has happened. */
    bool callBuiltin(size_t callee, int argc);
    bool invokeBuiltin(size_t recvIdx, ObjStr* name, int argc);
    static bool isDictMethod(ObjStr* name);
    void checkCount(Value recv, ObjStr* name, int argc, bool keywords);
    Value typeOf(Value v);                          // type(v)
    std::unordered_map<std::string, ObjNative*> typeObjs;
    ObjClass* objectClass = nullptr;
    uint32_t classes = 0;                   // classes made so far
    uint32_t classVer = 1;                          // changes with every change of any class: validates AttrIC
    void toSub(Obj* o, ObjClass* c);                // o was allocated with room for a SubInfo
    Value getAttrRaw(Value obj, ObjStr* name);      // without __getattribute__
    const char* rawTypeName(Value v);               // the built-in type behind an instance of class X(dict)
    Value newNative(ObjClass* c, int argc, Value* args, const KwArgs* kw);
    Value typeDunder(const std::string& type, ObjStr* name);        // dict.__getitem__, (5).__add__ … or None
    Value rawOp(const std::string& name, int argc, Value* a, const KwArgs* kw);
    void pickMeta(ObjClass* c, ObjDict* kw);        // takes metaclass= out of the keywords of a class statement
    void prepareClass(ObjClass* c, Value kwargs);
    Value makeClass(ObjClass* meta, int argc, Value* a, const KwArgs* kw);      // type(name, bases, dict)
    ObjClass* pendingClass = nullptr;               // class statement that waits for the metaclass's __new__
    void inherit(ObjClass* c, Value base);
    [[noreturn]] void stopInside(Value cause, const std::string& text);
    bool showValues = false;            // compile() mode "single": the values of expressions go to sys.displayhook
    void finishText(VxError& e);
    Value memberOf(Value obj, Value m, ObjClass* cls, ObjStr* name, bool hook = true);
    bool skipGetattr = false;
    Value concat(ObjStr* a, ObjStr* b);
    Value asBytes(Value v);             // an object with __buffer__ (memoryview, array) → its bytes; anything else as it is
    void inheritAll(ObjClass* c, ObjList* written);
    void basesOf(ObjClass* c, ValVec& out);
    ObjInst* newInst(ObjClass* c);
    Value sliceGet(Value o, Value lo, Value hi, Value st);
    void delIndex(Value o, Value i);
    void setSlice(Value o, Value lo, Value hi, Value st, Value v);
    Value instDict(ObjInst* in);
    void setInstDict(ObjInst* in, Value v);
    void noteTrace(VxError& e, size_t from);
    std::string traceText(const VxError& e);        // "Traceback (most recent call last): …" for an unhandled error
    bool viewMethod(ObjView* v, const std::string& m, int argc, Value* a, Value& out);
    Value viewSet(ObjView* v);
    bool isView(Value v) const { return v.isObj() && v.o()->type == OT::View; }
    std::function<void(VM&)> onTick;                // called now and then between instructions (thread switch, Ctrl+C)
    double lastHash = -1;                           // last result of hash(x) and the full key hash behind it, so that an
    size_t lastKeyHash = 0;                         // object whose __hash__ is hash(x) matches x itself as a dict key
    Value instantiate(ObjClass* c, int argc, Value* args, const KwArgs* kw);
    void setAttrRaw(Value obj, ObjStr* name, Value v);
    void delAttr(Value obj, ObjStr* name);
    void delAttrRaw(Value obj, ObjStr* name);
    ObjClass* sliceClass = nullptr;
    Value finishClass(ObjClass* c, Value kwargs);
    void readyClass(ObjClass* c, const KwArgs& kw);
    Value inplace(int op, Value a, Value b);        // a op= b
    std::unordered_map<std::string, ObjNative*> dunderCache;
    void settleError(VxError& e, Value exc);
    void installObject();
    ObjClass* opClass(Value v) const;               // class whose dunder methods apply to v (instance or class with a metaclass)
    [[noreturn]] void stopIteration(Value result);
    bool isStopIteration(const VxError& e);
    const char* typeName(Value v);
    int64_t instructionsLeft = 0;
    int currentLine();

    // ---- internals
    static constexpr size_t STACK_MAX = 1 << 16;
    std::vector<Value> stack;     // fixed size (upvalues point at slots)
    size_t sp = 0;
    VX_INLINE void push(Value v) { if (sp >= STACK_MAX) [[unlikely]] stackOverflow(); stack[sp++] = v; }
    [[noreturn]] void stackOverflow();
    VX_INLINE Value pop() { return stack[--sp]; }
    VX_INLINE Value& peek(size_t d = 0) { return stack[sp - 1 - d]; }
    /** Work limit: charged in blocks (every 64 instructions, calls, built-ins), not on each instruction. */
    void budget(int64_t cost) { if ((instructionsLeft -= cost) < 0) [[unlikely]] outOfBudget(); }
    [[noreturn]] void outOfBudget();
    [[noreturn]] void outOfMemory();
    std::vector<Handler> handlers;
    std::vector<Value> profRoots;
    std::shared_ptr<struct Profile> profKeep;
    struct Profile* prof = nullptr;                 // cProfile: counts and times the calls (native_prof.cpp)
    void profEnter();
    void profLeave();
    Value prevExc;                                  // error handled before the one just caught (saved by OP_EXC_SAVE)
    ObjDict* globals;
    ObjDict* modules;
    /** Loads the source of a module that is not built in: `import name` → (source, path). Not set = file imports
     *  are disabled (sandbox). The host decides where modules may come from. */
    std::function<bool(const std::string& name, std::string& source, std::string& path)> moduleLoader;
    std::string compilingFile;
    bool fromProgram = false;                       // compile() and exec() of a program are running
    bool keepSources = false;                       // tracebacks show the source lines
    std::unordered_map<std::string, std::string> sources;
    ObjDict* compilingGlobals = nullptr;      // set while compiling a module: functions get these globals
    std::vector<std::string> importing;       // modules being imported right now (cycle detection)
    Value importModule(ObjStr* name);
    Value moduleOf(ObjDict* names);         // the module object of a dict of names (made on first use)
    Value superAttr(Value self, ObjClass* owner, ObjStr* name);
    Value bindMember(Value self, Value m, ObjClass* cls);
    void computeMro(ObjClass* c);
    /** json module (pure; every profile). Called by the VM constructor. */
    void installJson();
    void installHashNatives();
    void installBase64Natives();
    void installCodecNatives();
    void installStructNatives();
    bool installVxModule(const std::string& name);
    void runModule(const std::string& name, const std::string& src);
    void installRegexNatives();
    void installUnicodeNatives();
    /** Standard profile: fs, os, socket, http. Only for trusted hosts like the `vx` program – never for games. */
    void installStandard(const std::vector<std::string>& args);
    void installConsole(const std::vector<std::string>& args);
    void closeFiles();
    /** Runs a generator to its next yield. false = finished (StopIteration). */
    std::string lastTrace;                          // Python-style traceback of the last error that reached the host
    bool bareRaise = false;
    [[noreturn]] void unbound(ObjFunc* fn, size_t slot);
    bool resumeIter(ObjIter* it, Value& out, Value send, const Value* thr);
    bool agenStep(ObjLazy* z, Value& out, Value send, const Value* thr);
    Value importRelative(const std::string& name, ObjDict* from);
    Value importFrom(Value mod, ObjStr* name);
    Value* lazyGlobal(ObjStr* name);                // built-in names whose code is loaded on first use (complex, memoryview…)
    bool resumeGen(ObjGen* g, Value& out, Value send = Value::nil(), const Value* thr = nullptr);   // send()/throw()
    Value notImplemented;                           // the NotImplemented singleton (binary dunders return it to decline)
    bool isNotImpl(Value v) const { return v.isObj() && notImplemented.isObj() && v.o() == notImplemented.o(); }
    Value genThrow;                                 // exception thrown into a generator as it resumes
    std::vector<std::function<void()>> onDestroy;      // host/stdlib cleanup (closes sockets)     // sockets opened by this VM (only these may be used or closed)
    /** Registers a module for import (math, random, the engine). */
    ObjDict* module(const std::string& name);
    ObjUpval* openUpvals = nullptr;
    // String interning: an open-addressing table (hash computed once, no copy of the text)
    std::vector<ObjStr*> itab;
    size_t icount = 0;
    void internInsert(ObjStr* s);
    // Memory pool for small objects (size classes in 16-byte steps up to 256 bytes)
    static constexpr size_t POOL_GRAN = 16, POOL_MAX = 256, CHUNK = 64 * 1024;
    struct FreeNode { void* zero; FreeNode* next; };          // zero: where a live object has the pointer to its virtual functions
    /** A chunk of blocks of one size; it begins with this. Its address is a multiple of its size, so every object finds its chunk. */
    struct alignas(64) Chunk {
        VM* vm;
        FreeNode* free;         // free blocks, when it is not the chunk in use
        uint32_t nfree;
        uint8_t cls;            // size class
        bool used;              // something was allocated here since the last GC
        bool waits;             // in `avail`
        char* first() { return (char*)(this + 1); }
        size_t step() const { return cls * POOL_GRAN; }
        size_t count() const { return (CHUNK - sizeof(Chunk)) / step(); }
    };
    static Chunk* chunkOf(const void* p) { return (Chunk*)((uintptr_t)p & ~(uintptr_t)(CHUNK - 1)); }
    std::vector<Chunk*> avail[POOL_MAX / POOL_GRAN + 1];      // chunks with free blocks
    std::vector<Obj*> remembered;                             // old containers that were changed since the last GC
    std::vector<ObjClass*> allClasses;                        // that exist, the oldest first
    std::vector<Obj*> others;                                 // old objects of the kinds that are always looked at
    std::map<uintptr_t, size_t> bigObjs;                      // objects outside the pool: address, size
    FreeNode* freeLists[POOL_MAX / POOL_GRAN + 1] = {};
    std::vector<Chunk*> poolChunks;
    void sweepChunk(Chunk* c, size_t& freed, size_t& bytes, bool full);
    void survivor(Obj* o);
    void internRemove(ObjStr* s);
    size_t poolBytes = 0;
    void* poolAlloc(size_t n, uint8_t& cls);
    void freeObj(Obj* o);
    void poolFree(void* p, uint8_t cls, size_t big = 0);
    std::vector<Obj*> markStack;
    /** Calls f(object) for every object that exists; f must not make or free any. */
    template <class F> void eachObj(F f) {
        for (size_t i = 0; i < poolChunks.size(); i++) {
            const size_t sz = poolChunks[i]->step();
            for (char *p = poolChunks[i]->first(), *e = p + sz * poolChunks[i]->count(); p < e; p += sz) if (((FreeNode*)(void*)p)->zero) f((Obj*)(void*)p);
        }
        for (auto& [a, n] : bigObjs) f((Obj*)a);
    }
    size_t nobjects = 0;
    size_t nextGc = 50000;
    bool gcBlocked() const { for (auto* c : contexts) if (!c->safe) return true; return false; }
    // GC while built-in functions are running (a program inside exec(), a property, a callback …): their C++ stack may hold the
    // only pointer to an object, so everything on it that looks like one counts as used. Containers of values on the heap
    // that belong to C++ code must be Rooted<…>.
    static bool saveRegs(uintptr_t* out);                     // false: not possible on this processor
    void gcNested();
    void markNested();
    const uintptr_t* nestedRegs = nullptr;
    size_t oldNow = 0;                      // objects after the last GC
    void scanStack(const uintptr_t* from, const char* to);
    void markWord(uintptr_t w);
    std::vector<uintptr_t> chunkMap;                          // sorted chunks, made for scanStack
    LocalRoots* localRoots = nullptr;
    bool gcPending = false;
    std::exception_ptr jitError;                    // an exception on its way through machine code
    Value jitOut;                                   // result of an __init__ nobody needs
    /** Extension modules (.vxn): where to look, and whether machine code from there may run. Not set: none. */
    std::function<std::string(const std::string& module)> findExtension;
    std::string executable;         // sys.executable; empty: unknown
    std::string bundleRoot;         // the folder of a program made with `vx build`: sys._MEIPASS
    std::string cacheDir;                           // compiled modules of earlier runs ("" = none), see bytecode.cpp
    bool cacheWrite = false;
    bool useCache(const std::string& base, const std::string& build, bool write);
    const uint32_t jitHeat;
    bool jitOn = false;                             // the host may turn it on; it changes speed, never results
#ifdef VX_GC_STRESS
    size_t stress = 0;
#endif
    uint64_t gcRuns = 0;                    // a cached pointer to an object is valid only within one of these
    std::vector<ObjWeak*> weaks;
    std::vector<Value> weakDead;            // references whose target died and whose callback has not run yet
    void runWeakCallbacks();
    int nativeDepth = 0;     // the GC runs only outside built-ins (their temporaries are not on the stack)
    /** Around a call of a native function: four empty slots after its arguments, so a missing argument reads as None, never as an old value. */
    static const char* stackNow() {
#ifdef _MSC_VER
        return (const char*)_AddressOfReturnAddress();
#else
        return (const char*)__builtin_frame_address(0);
#endif
    }
    const char* stackBase = nullptr;        // about where the C++ stack was when the host called the VM
    void tooDeep(const char* what);         // data inside data: a RecursionError when it gets dangerous
    void checkStack(size_t need = 0) {
        const char* p = stackNow();
        const size_t used = p < stackBase ? (size_t)(stackBase - p) : (size_t)(p - stackBase);
        if (stackBase && used + need > limits.nativeStack) fail("RecursionError", "Maximum recursion depth exceeded (built-in functions calling each other)");
    }
    struct ArgScope {
        VM& vm;
        explicit ArgScope(VM& v) : vm(v) { for (int i = 0; i < 4; i++) vm.stack[vm.sp + i] = Value::nil(); vm.sp += 4; }
        ~ArgScope() { vm.sp -= 4; }
    };
    struct NativeScope { VM& vm; explicit NativeScope(VM& v) : vm(v) { vm.nativeDepth++; } ~NativeScope() { vm.nativeDepth--; } };
    /** Lets the GC run again inside a native function whose own values are all on the stack or in `roots` (exec, import): the VX code it
        runs may be a whole program. If another native function is active further out, the GC stays off. */
    struct GcOpen { VM& vm; int was; explicit GcOpen(VM& v) : vm(v), was(v.nativeDepth) { if (was > 0) vm.nativeDepth--; } ~GcOpen() { vm.nativeDepth = was; } };
    struct RootScope { VM& vm; size_t n; explicit RootScope(VM& v) : vm(v), n(v.roots.size()) {} ~RootScope() { vm.roots.resize(n); } };
    /** The state to go back to when C++ code catches an error of VX code and carries on: without undo() the stack keeps the dead frames. */
    struct Attempt {
        VM& vm; size_t frames, sp, handlers;
        explicit Attempt(VM& v) : vm(v), frames(v.frames.size()), sp(v.sp), handlers(v.handlers.size()) {}
        void undo() { vm.closeUpvals(sp); vm.frames.resize(frames); vm.sp = sp; vm.handlers.resize(handlers); }
    };
    void safePoint() { if (gcPending) { if (nativeDepth == 0 && (contexts.empty() || !gcBlocked())) gc(); else gcNested(); } }
    ObjStr* s_init; ObjStr* s_str; ObjStr* s_len; ObjStr* s_empty = nullptr;
    std::unordered_map<const char*, ObjStr*> nameCache;
    int dataDepth = 0;      // recursion depth of toStr/equal/compare

    void execute(size_t stopDepth, bool single = false);      // single: one instruction (its call, if it is one, begins but does not run)
    void callAt(size_t callee, int argc, const KwArgs* kw, bool selfInSlot);
    [[noreturn]] void badCall(ObjClosure* cl, int argc, const KwArgs* kw);
    void enterClosure(ObjClosure* cl, size_t base, size_t ret, int argc, const KwArgs* kw, bool init);
    Value instanceOp(Value a, const char* name, Value b, bool& done);
    ObjUpval* capture(size_t slot);
    void closeUpvals(size_t from);
    void builtins();
    Value invokeBuiltinMethod(Value recv, ObjStr* name, int argc, Value* args, const KwArgs* kw, bool& found);
    bool bytesMethod(ObjBytes* b, const std::string& m, int argc, Value* a, const KwArgs* kw, Value& out);
    bool errorIs(const VxError& e, const char* kind);
    bool isInstance(Value v, Value k);
    bool isInstanceOf(Value v, Value k);
    bool isSubclass(Value c, Value k);
    Value stdoutObj;                                // replaces standard output when a program assigns sys.stdout
    ObjDict* moduleGlobals() { ObjDict* g = frames.empty() ? nullptr : frames.back().cl->fn->globals; return g ? g : globals; }
    bool genMethod(ObjGen* g, const std::string& m, int argc, Value* a, Value& result);
    Value binary(int op, Value a, Value b);
    bool contains(Value container, Value item);
};

inline bool complexKey(const Value& v) {
    return v.t() == VT::Obj && (v.o()->type == OT::Inst || v.o()->type == OT::List || v.o()->type == OT::Dict || v.o()->type == OT::NumBox || v.o()->sub);
}
inline bool ObjClass::anyProp() {
    if (propVer != vm->classVer) { propVer = vm->classVer; propCache = findProp(); }
    return propCache;
}
inline void ObjClass::define(ObjStr* k, Value v) { vm->classVer++; defineRaw(k, v); }

template <class T, class... A> T* VM::allocX(size_t extra, A&&... a) {
    if (nobjects >= nextGc) gcPending = true;
#ifdef VX_GC_STRESS                          // tests: a collection after every VX_GC_STRESS new objects
    if (++stress % VX_GC_STRESS == 0) gcPending = true;
#endif
    if (nobjects >= limits.maxObjects) [[unlikely]] outOfMemory();
    uint8_t cls = 0;
    static_assert(alignof(T) <= POOL_GRAN, "the pool gives 16-byte alignment");
    void* mem = poolAlloc(sizeof(T) + extra, cls);
    T* o;
    try { o = new (mem) T(std::forward<A>(a)...); } catch (...) { poolFree(mem, cls, cls ? 0 : sizeof(T) + extra); throw; }
    o->pool = cls;
    if (!cls) o->bigSize = (uint32_t)(sizeof(T) + extra);
    if constexpr (std::is_same_v<T, ObjClass>) { o->vm = this; o->serial = ++classes; allClasses.push_back(o); }
    nobjects++;
    return o;
}

/** Compiles source to a module function (used by VM::run). */
ObjFunc* compile(VM& vm, const std::string& src, const std::string& name, bool expr = false, bool scope = false);      // expr: one expression, returned by the function; scope: exec() with locals

#ifdef _WIN32
std::string setIcon(const std::string& file, const std::string& ico);       // bundle.cpp; empty: done, otherwise what went wrong
#endif
/** The program inside an executable made by `vx build` (bundle.cpp). */
struct Bundle {
    std::map<std::string, std::string> files, manifest;
    std::set<std::string> folders;
    std::vector<std::string> onDisk;
    std::string id, root, error;
    int open(const std::string& file);
    bool unpack(const std::string& base);
    const std::string* find(const std::string& path) const;
    bool folder(const std::string& path) const;
};
Value loadExtension(VM& vm, const std::string& name, const std::string& file);      // native_api.cpp
ObjFunc* compileModule(VM& vm, const std::string& src, const std::string& name);      // of a file or the library: may come from the cache
std::string saveCode(ObjFunc* f);
ObjFunc* loadCode(VM& vm, const std::string& data);

std::string fmtNum(double d);
double floorDiv(double x, double y);
/** An integer has no negative zero: 0 * -5 is 0. */
inline double mulNum(double x, double y, bool fl) { return fl ? x * y : x * y + 0.0; }
/** x % y, y != 0: the sign of the divisor, also for a zero. */
inline double modNum(double x, double y, bool fl) {
    double r = std::fmod(x, y);
    if (r != 0) { if ((r < 0) != (y < 0)) r += y; return r; }
    return fl ? std::copysign(0.0, y) : 0.0;
}

inline LocalRoots::LocalRoots(VM& vm) : head(vm.localRoots), prev(vm.localRoots) { head = this; }
template <class C> void Rooted<C>::mark(VM& vm) const {
    for (const auto& x : static_cast<const C&>(*this)) {
        if constexpr (requires { x.first; x.second; }) {
            if constexpr (std::is_same_v<std::decay_t<decltype(x.first)>, Value>) vm.mark(x.first); else vm.markObj(x.first);
            if constexpr (std::is_same_v<std::decay_t<decltype(x.second)>, Value>) vm.mark(x.second);
        } else if constexpr (std::is_same_v<std::decay_t<decltype(x)>, Value>) vm.mark(x);
        else vm.markObj(x);
    }
}

}  // namespace vx
