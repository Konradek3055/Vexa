// What cProfile is made of: the interpreter says when a function begins and ends, here the calls are counted and timed.
// A function that is left by an exception does not say so: it is found out at the next call, by the depth of the frames.
#include <chrono>
#include <map>
#include <unordered_map>

#include "native.h"
#include "vx.h"

namespace vx {

struct Profile {
    using Clock = std::chrono::steady_clock;
    struct Edge { long long calls = 0, whole = 0; double own = 0, all = 0; };               // whole: calls that are not inside of another call of the same function
    struct Row { std::string file, name; int line = 0; Edge sum; int open = 0; std::unordered_map<ObjFunc*, Edge> from; };
    struct Open { ObjFunc* fn; size_t depth; Clock::time_point began; double inside; int same; };        // inside: seconds that calls out of it took; same: calls of it from the same caller that are open
    std::unordered_map<ObjFunc*, Row> rows;
    std::map<std::pair<ObjFunc*, ObjFunc*>, int> pairs;
    std::vector<Open> open;
    bool jit = false;

    void close(size_t depth, Clock::time_point now) {
        while (!open.empty() && open.back().depth >= depth) {
            const Open o = open.back();
            open.pop_back();
            const double t = std::chrono::duration<double>(now - o.began).count(), own = t - o.inside;
            Row& r = rows[o.fn];
            ObjFunc* caller = open.empty() ? nullptr : open.back().fn;
            r.sum.own += own;
            if (--r.open == 0) { r.sum.all += t; r.sum.whole++; }
            if (caller) {
                Edge& e = r.from[caller];
                e.own += own;
                if (--pairs[{caller, o.fn}] == 0) { e.all += t; e.whole++; }
                open.back().inside += t;
            }
        }
    }
};

void VM::profEnter() {
    const auto now = Profile::Clock::now();
    const size_t depth = frames.size() - 1;
    prof->close(depth, now);
    ObjFunc* fn = frames.back().cl->fn;
    Profile::Row& r = prof->rows[fn];
    if (r.name.empty()) {
        // the name and place now: the function may be gone when the result is read
        r.name = fn->name; r.file = fn->file; r.line = fn->firstLine;
        profRoots.push_back(Value::obj(fn));
    }
    r.sum.calls++;
    r.open++;
    if (!prof->open.empty()) { ObjFunc* caller = prof->open.back().fn; r.from[caller].calls++; prof->pairs[{caller, fn}]++; }
    prof->open.push_back({fn, depth, Profile::Clock::now(), 0, 0});
}

void VM::profLeave() { prof->close(frames.size() - 1, Profile::Clock::now()); }

void installProf(VM& vm) {
    ObjDict* m = vm.module("_prof");
    auto def = [&](const char* name, NativeFn fn) { m->set(vm.strv(name), Value::obj(vm.alloc<ObjNative>(name, fn))); };
    def("start", [](VM& vm, int, Value*, const KwArgs*) {
        if (vm.prof) vm.fail("ValueError", "Another profiling tool is already active");
        vm.profKeep = std::make_shared<Profile>();
        vm.prof = vm.profKeep.get();
        vm.prof->jit = vm.jitOn;
        vm.jitOn = false;                                                                             // machine code calls without telling
        return Value::nil();
    });
    // stop() → [((file, line, name), whole calls, calls, own seconds, seconds, [(caller, calls, whole calls, own seconds, seconds)…])…]
    def("stop", [](VM& vm, int, Value*, const KwArgs*) {
        ObjList* l = vm.list();
        if (!vm.prof) return Value::obj(l);
        Profile& p = *std::exchange(vm.prof, nullptr);
        vm.jitOn = p.jit;
        p.close(0, Profile::Clock::now());
        p.rows.erase(nullptr);
        vm.roots.push_back(Value::obj(l));
        const auto tuple = [&](std::initializer_list<Value> v) {
            for (const Value& x : v) vm.roots.push_back(x);
            ObjList* t = vm.list();
            t->tuple = true;
            for (const Value& x : v) t->v.push_back(x);
            vm.roots.resize(vm.roots.size() - v.size());
            return Value::obj(t);
        };
        const auto key = [&](const Profile::Row& r) { return tuple({vm.strv(r.file), Value::num(r.line), vm.strv(r.name)}); };
        for (auto& [fn, r] : p.rows) {
            ObjList* from = vm.list();
            vm.roots.push_back(Value::obj(from));
            for (auto& [c, e] : r.from) { const Value k = key(p.rows[c]); from->v.push_back(tuple({k, Value::num((double)e.calls), Value::num((double)e.whole), Value::fnum(e.own), Value::fnum(e.all)})); }
            const Value k = key(r);
            l->v.push_back(tuple({k, Value::num((double)r.sum.whole), Value::num((double)r.sum.calls), Value::fnum(r.sum.own), Value::fnum(r.sum.all), Value::obj(from)}));
            vm.roots.pop_back();
        }
        vm.roots.pop_back();
        vm.profRoots.clear();
        vm.profKeep.reset();
        return Value::obj(l);
    });
}

}  // namespace vx
