// Threads. One thread runs VX code at a time (like CPython with its lock); the others wait with their own stack put aside.
// A running thread hands over between instructions, a waiting one (sleep, lock, socket, child process) at once.
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "native.h"

namespace vx {

struct VM::Threads {
    std::mutex m;
    std::condition_variable turn, changed;      // turn: the VM is free; changed: a lock was released or a thread ended
    bool held = true;                           // the VM belongs to somebody
    int waiting = 0;
    int alive = 0;                              // threads besides the main one
    uint64_t epoch = 0;                         // counts `changed`
    int64_t next = 1;
    bool stopping = false;
    int ticks = 0;
    std::vector<std::thread> joinable;
};

void VM::swapContext(Context& c) {
    stack.swap(c.stack); roots.swap(c.roots); frames.swap(c.frames); handlers.swap(c.handlers); importing.swap(c.importing);
    std::swap(sp, c.sp); std::swap(openUpvals, c.openUpvals);
    std::swap(curExc, c.curExc); std::swap(prevExc, c.prevExc); std::swap(genThrow, c.genThrow);
    std::swap(pendingClass, c.pendingClass); std::swap(compilingGlobals, c.compilingGlobals);
    std::swap(nativeDepth, c.nativeDepth); std::swap(dataDepth, c.dataDepth); std::swap(bareRaise, c.bareRaise); std::swap(stackBase, c.stackBase); std::swap(localRoots, c.localRoots);
}

namespace {

thread_local VM::Context* mine = nullptr;       // context of this OS thread while it does not run
thread_local int64_t myId = 0;

void release(VM& vm, std::unique_lock<std::mutex>& lk) {
    (void)lk;
    auto& t = *vm.threads;
    if (!mine) mine = new VM::Context();
    mine->safe = vm.nativeDepth <= 1;
    if (!mine->safe) { mine->scannable = VM::saveRegs(mine->regs); mine->stackTop = (const char*)((uintptr_t)VM::stackNow() & ~(uintptr_t)15); }
    vm.swapContext(*mine);
    vm.contexts.push_back(mine);
    t.held = false;
    t.turn.notify_one();
}
void acquire(VM& vm, std::unique_lock<std::mutex>& lk) {
    auto& t = *vm.threads;
    t.waiting++;
    t.turn.wait(lk, [&] { return !t.held; });
    t.waiting--;
    t.held = true;
    vm.contexts.erase(std::find(vm.contexts.begin(), vm.contexts.end(), mine));
    vm.swapContext(*mine);
}
[[noreturn]] void stop() {
    VxError e("the program is ending", 0, "SystemExit");
    e.fatal = true;
    throw e;
}

void tick(VM& vm) {
    auto& t = *vm.threads;
    if (++t.ticks < 128) return;                // about 8000 instructions
    t.ticks = 0;
    std::unique_lock<std::mutex> lk(t.m);
    if (t.stopping && myId) { lk.unlock(); stop(); }
    if (!t.waiting) return;
    release(vm, lk);
    lk.unlock();
    std::this_thread::yield();
    lk.lock();
    acquire(vm, lk);
}

/** Waits for a change (a released lock, an ended thread) or the end of the time. The VM is free meanwhile. */
bool waitChange(VM& vm, std::unique_lock<std::mutex>& lk, uint64_t seen, std::chrono::steady_clock::time_point until, bool forever) {
    auto& t = *vm.threads;
    release(vm, lk);
    auto ready = [&] { return t.epoch != seen || (t.stopping && myId); };
    bool ok = true;
    if (forever) t.changed.wait(lk, ready); else ok = t.changed.wait_until(lk, until, ready);
    acquire(vm, lk);
    if (t.stopping && myId) { lk.unlock(); stop(); }
    return ok;
}

}  // namespace

VM::Unlocked::Unlocked(VM& v) : vm(v) {
    if (!vm.threads || !vm.threads->alive) return;
    std::unique_lock<std::mutex> lk(vm.threads->m);
    release(vm, lk);
}
VM::Unlocked::~Unlocked() {
    if (!mine || !vm.threads) return;
    std::unique_lock<std::mutex> lk(vm.threads->m);
    if (std::find(vm.contexts.begin(), vm.contexts.end(), mine) != vm.contexts.end()) acquire(vm, lk);
}

/** Ends the program's threads; called by the host before the VM is destroyed. false = some are stuck in a system call. */
bool VM::stopThreads(double seconds) {
    if (!threads) return true;
    std::unique_lock<std::mutex> lk(threads->m);
    if (!threads->alive) { lk.unlock(); for (auto& t : threads->joinable) t.join(); threads->joinable.clear(); return true; }
    threads->stopping = true;
    threads->changed.notify_all();
    release(*this, lk);
    const bool ok = threads->turn.wait_for(lk, std::chrono::duration<double>(seconds), [&] { threads->turn.notify_one(); return !threads->alive; });
    if (ok) {
        acquire(*this, lk);
        lk.unlock();
        for (auto& t : threads->joinable) t.join();
        threads->joinable.clear();
    }
    return ok;
}

void installThreads(VM& vm) {
    if (!vm.policy.threads) vm.fail("ImportError", "threads are not available in this profile");
    if (!vm.threads) vm.threads = std::make_shared<VM::Threads>();
    ObjDict* m = vm.module("_threads");
    // start(fn, args): runs fn(*args) in a new thread → its number. The function must handle its own errors.
    put(vm, m, "start", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "start", argc, 2, 2);
        if (!isType(a[1], OT::List)) vm.fail("TypeError", "arguments must be a tuple");
        auto& t = *vm.threads;
        if (t.alive >= 200) vm.fail("RuntimeError", "can't start new thread (limit 200)");
        for (size_t i = t.joinable.size(); i-- > 0;) if (!t.joinable[i].joinable()) t.joinable.erase(t.joinable.begin() + (std::ptrdiff_t)i);
        auto* c = new VM::Context();
        c->stack.resize(VM::STACK_MAX + 8);
        c->stack[0] = a[0];
        c->stack[1] = a[1];
        c->sp = 2;
        c->safe = true;
        const int64_t id = t.next++;
        vm.onTick = tick;
        std::unique_lock<std::mutex> lk(t.m);
        vm.contexts.push_back(c);               // the GC sees the function and its arguments from now on
        t.alive++;
        t.joinable.emplace_back([&vm, c, id] {
            mine = c;
            myId = id;
            auto& t = *vm.threads;
            {
                std::unique_lock<std::mutex> lk(t.m);
                acquire(vm, lk);
            }
            vm.stackBase = VM::stackNow();
            if (!t.stopping) {
                try {
                    Rooted<std::vector<Value>> args(vm);
                    for (auto& x : ((ObjList*)vm.stack[1].o())->v) args.push_back(x);
                    vm.callValue(vm.stack[0], (int)args.size(), args.data());
                } catch (VxError& e) {
                    if (!e.fatal) vm.emitText("Exception in thread " + std::to_string(id) + "\n" + vm.traceText(e), true, true);
                } catch (std::exception& e) { vm.emitText(std::string("Exception in thread: ") + e.what() + "\n", true, true); }
            }
            std::unique_lock<std::mutex> lk(t.m);
            vm.closeUpvals(0);
            vm.frames.clear(); vm.handlers.clear(); vm.roots.clear();
            vm.sp = 0;
            vm.curExc = vm.prevExc = vm.genThrow = Value::nil();
            vm.nativeDepth = vm.dataDepth = 0;
            vm.swapContext(*c);
            t.held = false;
            t.alive--;
            t.epoch++;
            t.changed.notify_all();
            t.turn.notify_all();
            lk.unlock();
            delete c;
            mine = nullptr;
        });
        return Value::num((double)id);
    });
    put(vm, m, "ident", [](VM&, int, Value*, const KwArgs*) { return Value::num((double)myId); });
    put(vm, m, "count", [](VM& vm, int, Value*, const KwArgs*) { return Value::num(vm.threads->alive + 1); });
    // A lock is a list [taken]; these two functions change it without interruption.
    put(vm, m, "acquire", [](VM& vm, int argc, Value* a, const KwArgs*) {           // (lock, seconds or None) → got it?
        needArgs(vm, "acquire", argc, 2, 2);
        if (!isType(a[0], OT::List) || ((ObjList*)a[0].o())->v.empty()) vm.fail("TypeError", "not a lock");
        auto* l = (ObjList*)a[0].o();
        const bool forever = a[1].isNil();
        const double s = forever ? 0 : vm.numArg(a[1], "timeout");
        const auto until = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(std::max(0.0, std::min(s, 1e8))));
        while (!l->v.empty() && vm.truthy(l->v[0])) {
            if (!forever && s <= 0) return Value::boolean(false);
            std::unique_lock<std::mutex> lk(vm.threads->m);
            if (!vm.threads->alive && forever) { lk.unlock(); vm.fail("RuntimeError", "deadlock: the lock is taken and no other thread is running"); }
            if (!waitChange(vm, lk, vm.threads->epoch, until, forever)) { lk.unlock(); if (vm.truthy(l->v[0])) return Value::boolean(false); }
        }
        if (l->v.empty()) vm.fail("RuntimeError", "broken lock");
        l->v[0] = Value::boolean(true);
        return Value::boolean(true);
    });
    put(vm, m, "release", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "release", argc, 1, 1);
        if (!isType(a[0], OT::List) || ((ObjList*)a[0].o())->v.empty() || !vm.truthy(((ObjList*)a[0].o())->v[0])) vm.fail("RuntimeError", "release unlocked lock");
        ((ObjList*)a[0].o())->v[0] = Value::boolean(false);
        std::unique_lock<std::mutex> lk(vm.threads->m);
        vm.threads->epoch++;
        vm.threads->changed.notify_all();
        return Value::nil();
    });
}

}  // namespace vx
