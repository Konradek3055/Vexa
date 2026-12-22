// The part of the JIT that the VM sees. See jit.cpp.
#pragma once
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <vector>

#include "vx.h"

namespace vx::jit {

using Code = uint64_t (*)(Value* slots, VM* vm, int64_t* budget, Value* result);

constexpr uint32_t HEAT = 300;          // jumps back in a function before the JIT looks at it

struct Loop {
    uint32_t head;
    enum : uint8_t { Cold, Ready, Off } state = Cold;
    uint8_t tries = 0;
    uint32_t count = 0;
    Code code = nullptr;
    size_t mapped = 0;
    int64_t rounds = 0;         // instructions run between wrong guesses
    uint32_t guards = 0;
};

/** What the JIT knows about one function. */
struct Info {
    std::deque<Loop> loops;                             // stays in place: new ones appear while an older one runs
    Loop whole{0};                                      // the function itself
    uint8_t ret = 255;                                  // kind of its result, 255: not known
    std::vector<std::pair<void*, size_t>> old;          // replaced code; it may still be running further out
    std::vector<Obj*> refs;                             // objects whose addresses are in the code: they live as long as the function
    void keep(Obj* o) { for (Obj* x : refs) if (x == o) return; refs.push_back(o); }
    std::unordered_map<uint32_t, uint32_t> misses;      // instruction → failed guesses
    void miss(uint32_t pc) { misses[pc]++; }
    bool wild(uint32_t pc) const { auto it = misses.find(pc); return it != misses.end() && it->second > 30; }      // no more guessing here
    ~Info();
};

/** Is there machine code for this processor? */
bool available();
uint32_t heatLimit();
/** Runs the machine code of the function that `f` has just entered. true: it has returned, its frame is gone and the result is in its place;
    false: the interpreter goes on at f.ip. */
bool enter(VM& vm, CallFrame& f);
/** Compiles a function that is about to return `result`: its variables have the values a run leaves behind. */
void function(VM& vm, CallFrame& f, Value result);
const uint32_t* loop(VM& vm, CallFrame& f, const uint32_t* from, const uint32_t* to, ObjDict* G);

}  // namespace vx::jit
