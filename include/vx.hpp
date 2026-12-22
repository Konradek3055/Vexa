// VX extension modules in C++17: ordinary functions, converted by their types. Header only; the C interface below it is vx_api.h.
//
//     #include "vx.hpp"
//     double mean(const std::vector<double>& xs) { if (xs.empty()) throw vx::Error("ValueError", "no numbers"); …}
//     VX_MODULE(m) {
//         m.def("mean", mean);
//         m.def("greet", [](std::string name) { return "hello " + name; });
//         m.set("version", 3);
//     }
//
// Types: bool, integers, float, double, std::string, vx::Bytes, std::vector, std::map and std::unordered_map, std::pair, std::tuple,
// std::optional (None), T* made with vx::own, and vx::Value for anything. C++ exceptions become exceptions of VX.
#pragma once
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#include "vx_api.h"

namespace vx {

inline const VxApi*& api() { static const VxApi* a = nullptr; return a; }

/** Throw this for an exception of VX of a certain class. */
struct Error : std::runtime_error {
    std::string kind;
    Error(std::string k, const std::string& message) : std::runtime_error(message), kind(std::move(k)) {}
};
/** An exception of VX is set already (a call of the API failed): passes it on. */
struct Pending {};

struct Bytes { std::string data; };
template <class T> struct Convert;

/** Any value of VX, valid during the call that got it. */
class Value {
public:
    VxCtx* ctx = nullptr;
    VxValue v = nullptr;
    Value() = default;
    Value(VxCtx* c, VxValue x) : ctx(c), v(x) { if (!x) throw Pending(); }
    VxType type() const { return api()->type_of(ctx, v); }
    bool isNone() const { return type() == VX_NONE; }
    template <class T> T as() const { return Convert<std::decay_t<T>>::from(ctx, v); }
    template <class T> static Value make(VxCtx* c, T&& x) { return Value(c, Convert<std::decay_t<T>>::to(c, std::forward<T>(x))); }
    Value attr(const char* name) const { return Value(ctx, api()->get_attr(ctx, v, name)); }
    template <class T> void set(const char* name, T&& x) const { if (!api()->set_attr(ctx, v, name, make(ctx, std::forward<T>(x)).v)) throw Pending(); }
    template <class K> Value operator[](K&& key) const { return Value(ctx, api()->get_item(ctx, v, make(ctx, std::forward<K>(key)).v)); }
    int64_t size() const { const int64_t n = api()->length(ctx, v); if (n < 0) throw Pending(); return n; }
    template <class... A> Value operator()(A&&... a) const {
        const VxValue args[sizeof...(A) + 1] = {make(ctx, std::forward<A>(a)).v..., nullptr};
        return Value(ctx, api()->call(ctx, v, (int)sizeof...(A), args));
    }
};

/** A value that lives longer than one call, a callback for example. Copies share it. Use it only from the thread that runs VX code. */
class Kept {
    struct Box { VxCtx* ctx; VxRef r; ~Box() { api()->drop(ctx, r); } };
    std::shared_ptr<Box> box;
public:
    Kept() = default;
    explicit Kept(const Value& v) : box(new Box{v.ctx, api()->keep(v.ctx, v.v)}) {}
    Value get(VxCtx* ctx) const { return Value(ctx, api()->kept(ctx, box->r)); }
};

/** Other VX threads run while this is alive. Touch no value of VX meanwhile. */
class Unlocked {
    VxCtx* c;
    void* token;
public:
    explicit Unlocked(VxCtx* ctx) : c(ctx), token(api()->release(ctx)) {}
    ~Unlocked() { api()->acquire(c, token); }
    Unlocked(const Unlocked&) = delete;
};

/** An object of C++ that VX owns from now on: functions may take T* or T&. */
template <class T> struct Own { std::unique_ptr<T> p; };
template <class T, class... A> Own<T> own(A&&... a) { return {std::make_unique<T>(std::forward<A>(a)...)}; }

inline void check(int ok) { if (!ok) throw Pending(); }

template <> struct Convert<Value> { static Value from(VxCtx* c, VxValue v) { return Value(c, v); } static VxValue to(VxCtx*, const Value& v) { return v.v; } };
template <> struct Convert<bool> {
    static bool from(VxCtx* c, VxValue v) { int b; check(api()->as_bool(c, v, &b)); return b != 0; }
    static VxValue to(VxCtx* c, bool b) { return api()->boolean(c, b); }
};
template <class T> struct ConvertInt {
    static T from(VxCtx* c, VxValue v) {
        int64_t n;
        check(api()->as_int(c, v, &n));
        if constexpr (std::is_unsigned_v<T>) { if (n < 0 || (uint64_t)n > (uint64_t)std::numeric_limits<T>::max()) throw Error("OverflowError", "integer out of range"); }
        else if (n < (int64_t)std::numeric_limits<T>::min() || n > (int64_t)std::numeric_limits<T>::max()) throw Error("OverflowError", "integer out of range");
        return (T)n;
    }
    static VxValue to(VxCtx* c, T n) {
        if constexpr (std::is_unsigned_v<T> && sizeof(T) == 8) if (n > (T)INT64_MAX) throw Error("OverflowError", "integer out of range");
        return api()->integer(c, (int64_t)n);
    }
};
template <class T> struct ConvertFloat {
    static T from(VxCtx* c, VxValue v) { double d; check(api()->as_float(c, v, &d)); return (T)d; }
    static VxValue to(VxCtx* c, T d) { return api()->number(c, (double)d); }
};
template <class T> struct Item {                    // a class of C++ that VX owns
    static T& from(VxCtx* c, VxValue v) { void* p = api()->as_native(c, v, typeid(T).name()); if (!p) throw Pending(); return *(T*)p; }
};
template <class T> struct Convert : std::conditional_t<std::is_integral_v<T>, ConvertInt<T>, std::conditional_t<std::is_floating_point_v<T>, ConvertFloat<T>, Item<T>>> {};
template <class T> struct Convert<T*> { static T* from(VxCtx* c, VxValue v) { return &Item<std::remove_const_t<T>>::from(c, v); } };
template <class T> struct Convert<Own<T>> {
    static VxValue to(VxCtx* c, Own<T> o) { return api()->native(c, typeid(T).name(), o.p.release(), [](void* p) { delete (T*)p; }); }
};
template <> struct Convert<std::string> {
    static std::string from(VxCtx* c, VxValue v) { const char* s; size_t n; check(api()->as_text(c, v, &s, &n)); return std::string(s, n); }
    static VxValue to(VxCtx* c, const std::string& s) { return api()->text(c, s.data(), s.size()); }
};
template <> struct Convert<const char*> { static VxValue to(VxCtx* c, const char* s) { return api()->text(c, s, (size_t)-1); } };
template <> struct Convert<char*> : Convert<const char*> {};
template <> struct Convert<Bytes> {
    static Bytes from(VxCtx* c, VxValue v) { const void* s; size_t n; check(api()->as_bytes(c, v, &s, &n)); return {std::string((const char*)s, n)}; }
    static VxValue to(VxCtx* c, const Bytes& b) { return api()->bytes(c, b.data.data(), b.data.size()); }
};
template <class T> struct Convert<std::vector<T>> {
    static std::vector<T> from(VxCtx* c, VxValue v) {
        const VxType t = api()->type_of(c, v);
        if (t != VX_LIST && t != VX_TUPLE) throw Error("TypeError", "a list is needed");
        std::vector<T> out;
        const int64_t n = api()->length(c, v);
        out.reserve((size_t)n);
        for (int64_t i = 0; i < n; i++) {
            const size_t m = api()->mark(c);
            VxValue x = api()->at(c, v, i);
            if (!x) throw Pending();
            out.push_back(Convert<T>::from(c, x));
            if constexpr (!std::is_same_v<T, Value>) api()->rewind(c, m);
        }
        return out;
    }
    static VxValue to(VxCtx* c, const std::vector<T>& xs) {
        VxValue l = api()->list(c, 0, nullptr);
        if (!l) return l;
        for (const auto& x : xs) {
            const size_t m = api()->mark(c);
            VxValue i = Convert<T>::to(c, x);
            if (!i || !api()->append(c, l, i)) return nullptr;
            api()->rewind(c, m);
        }
        return l;
    }
};
template <class M, class K, class T> struct ConvertMap {
    static M from(VxCtx* c, VxValue v) {
        if (api()->type_of(c, v) != VX_DICT) throw Error("TypeError", "a dict is needed");
        M out;
        size_t at = 0;
        VxValue k, x;
        while (true) { const size_t m = api()->mark(c); if (!api()->next(c, v, &at, &k, &x)) break; out.emplace(Convert<K>::from(c, k), Convert<T>::from(c, x)); if constexpr (!std::is_same_v<T, Value>) api()->rewind(c, m); }
        if (api()->error(c)) throw Pending();
        return out;
    }
    static VxValue to(VxCtx* c, const M& m) {
        VxValue d = api()->dict(c);
        for (const auto& [k, x] : m) {
            const size_t at = api()->mark(c);
            VxValue a = Convert<K>::to(c, k), b = a ? Convert<T>::to(c, x) : nullptr;
            if (!b || !api()->set_item(c, d, a, b)) return nullptr;
            api()->rewind(c, at);
        }
        return d;
    }
};
template <class K, class T> struct Convert<std::map<K, T>> : ConvertMap<std::map<K, T>, K, T> {};
template <class K, class T> struct Convert<std::unordered_map<K, T>> : ConvertMap<std::unordered_map<K, T>, K, T> {};
template <class T> struct Convert<std::optional<T>> {
    static std::optional<T> from(VxCtx* c, VxValue v) { if (api()->type_of(c, v) == VX_NONE) return std::nullopt; return Convert<T>::from(c, v); }
    static VxValue to(VxCtx* c, const std::optional<T>& x) { return x ? Convert<T>::to(c, *x) : api()->none(c); }
};
template <class... T> struct Convert<std::tuple<T...>> {
    static std::tuple<T...> from(VxCtx* c, VxValue v) { return read(c, v, std::index_sequence_for<T...>()); }
    static VxValue to(VxCtx* c, const std::tuple<T...>& t) { return write(c, t, std::index_sequence_for<T...>()); }
private:
    template <size_t... I> static std::tuple<T...> read(VxCtx* c, VxValue v, std::index_sequence<I...>) {
        const VxType t = api()->type_of(c, v);
        if ((t != VX_LIST && t != VX_TUPLE) || api()->length(c, v) != (int64_t)sizeof...(T)) throw Error("TypeError", "a tuple of " + std::to_string(sizeof...(T)) + " is needed");
        return std::tuple<T...>{Convert<T>::from(c, api()->at(c, v, (int64_t)I))...};
    }
    template <size_t... I> static VxValue write(VxCtx* c, const std::tuple<T...>& t, std::index_sequence<I...>) {
        const VxValue x[sizeof...(T) + 1] = {Convert<T>::to(c, std::get<I>(t))..., nullptr};
        for (size_t i = 0; i < sizeof...(T); i++) if (!x[i]) return nullptr;
        return api()->tuple(c, sizeof...(T), x);
    }
};
template <class A, class B> struct Convert<std::pair<A, B>> {
    static std::pair<A, B> from(VxCtx* c, VxValue v) { auto t = Convert<std::tuple<A, B>>::from(c, v); return {std::get<0>(t), std::get<1>(t)}; }
    static VxValue to(VxCtx* c, const std::pair<A, B>& p) { return Convert<std::tuple<A, B>>::to(c, std::tuple<A, B>(p.first, p.second)); }
};

// ---- functions
template <class F> struct Signature : Signature<decltype(&F::operator())> {};
template <class R, class... A> struct Signature<R (*)(A...)> { using Result = R; using Args = std::tuple<A...>; };
template <class R, class... A> struct Signature<R (*)(A...) noexcept> : Signature<R (*)(A...)> {};
template <class C, class R, class... A> struct Signature<R (C::*)(A...) const> { using Result = R; using Args = std::tuple<A...>; };
template <class C, class R, class... A> struct Signature<R (C::*)(A...)> { using Result = R; using Args = std::tuple<A...>; };

template <class P> decltype(auto) argument(VxCtx* c, VxValue v) {
    using T = std::remove_cv_t<std::remove_reference_t<P>>;
    if constexpr (std::is_lvalue_reference_v<P> && std::is_base_of_v<Item<T>, Convert<T>>) return Item<T>::from(c, v);       // T&: the object itself
    else return Convert<T>::from(c, v);
}
template <class Args> struct TakesCtx : std::false_type {};
template <class... A> struct TakesCtx<std::tuple<VxCtx*, A...>> : std::true_type {};
template <class R> struct Result { template <class F> static VxValue of(VxCtx* c, F&& f) { return Convert<std::decay_t<R>>::to(c, f()); } };
template <> struct Result<void> { template <class F> static VxValue of(VxCtx* c, F&& f) { f(); return api()->none(c); } };
struct Callable { virtual ~Callable() = default; virtual VxValue run(VxCtx*, int, const VxValue*) = 0; std::string name; };
template <class F> struct CallableOf final : Callable {
    F f;
    explicit CallableOf(F g) : f(std::move(g)) {}
    using S = Signature<std::decay_t<F>>;
    static constexpr size_t N = std::tuple_size_v<typename S::Args>;
    static constexpr bool WITH_CTX = TakesCtx<typename S::Args>::value;
    template <size_t I> static decltype(auto) one(VxCtx* c, const VxValue* v) {
        using P = std::tuple_element_t<I, typename S::Args>;
        if constexpr (I == 0 && WITH_CTX) return (VxCtx*)c; else return argument<P>(c, v[I - (WITH_CTX ? 1 : 0)]);
    }
    template <size_t... I> VxValue go(VxCtx* c, const VxValue* v, std::index_sequence<I...>) {
        (void)v;
        return Result<typename S::Result>::of(c, [&]() -> typename S::Result { return f(one<I>(c, v)...); });
    }
    VxValue run(VxCtx* c, int argc, const VxValue* argv) override {
        constexpr size_t want = N - (WITH_CTX ? 1 : 0);
        if ((size_t)argc != want) throw Error("TypeError", name + "() takes " + std::to_string(want) + " argument" + (want == 1 ? "" : "s") + " but " + std::to_string(argc) + (argc == 1 ? " was" : " were") + " given");
        return go(c, argv, std::make_index_sequence<N>());
    }
};
/** Runs f; what it throws becomes the exception of VX. */
template <class F> VxValue guarded(VxCtx* c, F&& f) {
    try { return f(); }
    catch (Pending&) { return nullptr; }
    catch (Error& e) { return api()->raise(c, e.kind.c_str(), e.what()); }
    catch (std::bad_alloc&) { return api()->raise(c, "MemoryError", "out of memory"); }
    catch (std::out_of_range& e) { return api()->raise(c, "IndexError", e.what()); }
    catch (std::invalid_argument& e) { return api()->raise(c, "ValueError", e.what()); }
    catch (std::exception& e) { return api()->raise(c, "RuntimeError", e.what()); }
    catch (...) { return api()->raise(c, "RuntimeError", "unknown C++ exception"); }
}
inline VxValue trampoline(VxCtx* c, void* data, int argc, const VxValue* argv) { return guarded(c, [&] { return ((Callable*)data)->run(c, argc, argv); }); }

class Module : public Value {
public:
    using Value::Value;
    template <class F> Module& def(const char* name, F f) {
        static std::vector<std::unique_ptr<Callable>> all;      // they live as long as the module: until the process ends
        auto* p = new CallableOf<F>(std::move(f));
        all.emplace_back(p);
        p->name = name;
        Value::set(name, Value(ctx, api()->function(ctx, name, trampoline, p)));
        return *this;
    }
};

}  // namespace vx

#define VX_MODULE(m)                                                                                                \
    static void vx_fill(vx::Module& m);                                                                             \
    extern "C" VX_EXPORT uint32_t vx_abi_version(void) { return VX_ABI_VERSION; }                                   \
    extern "C" VX_EXPORT int vx_module(const VxApi* a, VxCtx* c, VxValue v) {                                       \
        vx::api() = a;                                                                                              \
        return vx::guarded(c, [&] { vx::Module x(c, v); vx_fill(x); return v; }) != nullptr;                        \
    }                                                                                                               \
    static void vx_fill(vx::Module& m)
