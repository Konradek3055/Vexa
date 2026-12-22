// JIT: hot loops become machine code. The interpreter in vm.cpp stays the definition of the language; this file only makes it faster.
//
// How it works
//  - A loop that has run often enough is compiled from its bytecode in one pass. The types are guessed from the values the variables have at
//    that moment ("samples"): a number stays in a register, without its box, as int64 or double.
//  - Every guess is checked. When a check fails, or an instruction is not known here, the code writes all values back to the places where the
//    interpreter expects them and returns the position of that instruction. The interpreter carries on there as if nothing had happened.
//    So machine code never raises an exception, never runs code of the program and never sees a case it was not made for.
//  - Each round of a loop costs budget and looks at gcPending; nothing here allocates.
//  - A guess that fails again and again makes the loop be compiled anew with what was seen, and after a few times not at all.
#include "jit.h"

#include "jit_asm.h"
#include "ops.h"

#ifdef VX_JIT
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace vx {
namespace jit {
namespace {

constexpr int64_t VS = sizeof(Value);
constexpr int VSHIFT = 3;

/** Where the fields of the VM's objects are; measured once on real objects, so no compiler has to be trusted with offsetof. */
struct Layout {
    int instChanged, listChanged, dictChanged, objType, objSub, strOwned, listData, listEnd, listTuple, iterSrc, iterI, rangeStart, rangeStop, rangeStep, instItems, instN, instCap, instDict, gcPending, dictKeys, dictVals, rangeInt, dictVer, classVer, framesD, framesN, framesCap, maxDepth, stackData, nameField, notImpl;
    bool good = false;
    template <class A, class B> static int at(const A* o, const B* f) { return (int)((const char*)f - (const char*)o); }
    explicit Layout(VM& vm) {
        ObjList l;
        l.v.resize(3);
        ObjRange r(1, 2, 3);
        ObjIter* it = nullptr;
        alignas(ObjIter) char mem[sizeof(ObjIter)];
        it = new (mem) ObjIter(Value::nil());
        ObjInst in(nullptr);
        ObjStr s("", 0);
        ObjDict d;
        const Obj* o = &l;
        objType = at(o, &o->type);
        objSub = at(o, &o->sub);
        strOwned = at((Obj*)&s, &s.owned);
        listData = at((Obj*)&l, &l.v);
        listEnd = listData + (int)sizeof(void*);
        listTuple = at((Obj*)&l, &l.tuple);
        iterSrc = at((Obj*)it, &it->src);
        iterI = at((Obj*)it, &it->i);
        rangeStart = at((Obj*)&r, &r.istart);
        rangeStop = at((Obj*)&r, &r.istop);
        rangeStep = at((Obj*)&r, &r.istep);
        rangeInt = at((Obj*)&r, &r.ints);
        instItems = at((Obj*)&in, (const Value*)in.fields.itemsAt());
        instChanged = at((Obj*)&in, &in.fields.changed);
        listChanged = at((Obj*)&l, &l.v.changed);
        dictChanged = at((Obj*)&d, d.changedAt());
        instN = at((Obj*)&in, &in.fields.n);
        instCap = at((Obj*)&in, &in.fields.cap);
        instDict = at((Obj*)&in, &in.fields.dict);
        gcPending = at(&vm, &vm.gcPending);
        dictKeys = at((Obj*)&d, d.rawKeys());
        dictVals = at((Obj*)&d, d.rawVals());
        dictVer = at((Obj*)&d, &d.ver);
        classVer = at(&vm, &vm.classVer);
        framesD = at(&vm, vm.frames.dataAt());
        framesN = at(&vm, vm.frames.sizeAt());
        framesCap = at(&vm, vm.frames.capAt());
        maxDepth = at(&vm, &vm.limits.maxDepth);
        stackData = at(&vm, &vm.stack);
        notImpl = at(&vm, &vm.notImplemented);
        nameField = at((Obj*)&s, &s.field);
        void* p[2];
        std::memcpy((void*)p, (const void*)&l.v, sizeof p);
        good = p[0] == (void*)std::as_const(l.v).data() && p[1] == (void*)(std::as_const(l.v).data() + 3) && sizeof(Value) == 1 << VSHIFT
            && sizeof(FieldMap::Entry) == 16 && sizeof(CallFrame) == 40 && offsetof(CallFrame, ip) == 8 && offsetof(CallFrame, base) == 16 && offsetof(CallFrame, ret) == 20 && offsetof(CallFrame, init) == 24 && offsetof(CallFrame, binop) == 25 && offsetof(CallFrame, gen) == 32 && at(o, o) == 0;
        it->~ObjIter();
    }
};

enum Kind : uint8_t { K_INT, K_FLT, K_BOOL, K_NIL, K_OBJ, K_ANY };
inline Kind kindOf(const Value& v) {
    if (v.isNum()) return v.fl() ? K_FLT : K_INT;
    if (v.isBool()) return K_BOOL;
    if (v.isObj()) return K_OBJ;
    return v.isUnset() ? K_ANY : K_NIL;
}

/** A value during compilation: where it is and what is known about it. */
struct Val {
    enum Where : uint8_t { Const, Reg, Local, Stack } where = Const;       // Local: the register of a variable; Stack: in its place on the stack of the VM
    Kind kind = K_NIL;
    int reg = -1;                                   // R for int, bool and object, F for float and any
    int64_t i = 0;                                  // constant
    double d = 0;
    Value sample;                                   // a value it had when the loop was compiled
    bool sampled = false;
    bool inF() const { return kind == K_FLT || kind == K_ANY; }
};

struct Bail { const char* why; int op; };           // cannot compile this

}  // namespace
static void retry(ObjFunc* fn, Loop& l);
namespace {
/** An exit after a wrong guess in machine code that machine code has called. */
void left(ObjFunc* fn, uint32_t pc) {
    Info& i = *fn->jit.p;
    i.miss(pc);
    i.whole.guards++;
}

double fmodPy(double x, double y) { return modNum(x, y, true); }
double fdivPy(double x, double y) { return floorDiv(x, y); }

// ---- what machine code calls. Nothing may be thrown through it: an exception waits in vm.jitError, and the code returns THROWN.
constexpr int64_t DONE = 0, BAD = -1, THROWN = -2;
template <class F> int64_t safely(VM& vm, F f) {
    try { return f(); } catch (...) { vm.jitError = std::current_exception(); return THROWN; }
}
CallFrame& at(VM& vm, uint32_t pc, uint32_t depth) {
    CallFrame& f = vm.frames.back();
    f.ip = f.cl->fn->code.data() + pc;
    vm.sp = f.base + (size_t)f.cl->fn->nlocals + depth;
    return f;
}
/** Instructions on values of built-in types: done here, without starting the interpreter. false = not one of these, nothing has happened. */
bool shortcut(VM& vm, CallFrame& f, uint32_t w) {
    auto plain = [](const Value& v) { return !v.isObj() || (!v.o()->sub && v.o()->type != OT::Inst && v.o()->type != OT::Class); };
    Value* top = &vm.stack[vm.sp];          // the operands stay on the stack, for the GC, until the result replaces them
    const uint32_t arg = argOf(w);
    auto done = [&](int used, Value r) { vm.sp -= (size_t)used; vm.stack[vm.sp++] = r; return true; };
    switch (opOf(w)) {
        case OP_GET_INDEX: {
            const Value i = top[-1], o = top[-2];
            if (!o.isObj() || o.o()->sub || !plain(i)) return false;
            if (o.o()->type == OT::Dict && !((ObjDict*)o.o())->isSet) {
                const Value* v = ((ObjDict*)o.o())->look(i);
                return v && done(2, *v);
            }
            if (o.o()->type != OT::List && o.o()->type != OT::Str && o.o()->type != OT::Bytes) return false;
            f.ip++;
            return done(2, vm.getIndex(o, i));
        }
        case OP_SET_INDEX: {
            const Value o = arg ? top[-2] : top[-3], i = arg ? top[-1] : top[-2], v = arg ? top[-3] : top[-1];
            if (!o.isObj() || o.o()->sub || !plain(i) || (o.o()->type != OT::List && o.o()->type != OT::Dict && o.o()->type != OT::Bytes)) return false;
            f.ip++;
            vm.setIndex(o, i, v);
            vm.sp -= 3;
            return true;
        }
        case OP_BIN: {
            const Value b = top[-1], a = top[-2];
            if (!plain(a) || !plain(b)) return false;
            f.ip++;
            return done(2, arg & 32 ? vm.inplace((int)(arg & 31), a, b) : vm.binary((int)arg, a, b));
        }
        case OP_GET_ATTR: {
            const Value o = top[-1];
            if (!o.isObj() || !plain(o)) return false;
            f.ip++;
            return done(1, vm.getAttr(o, (ObjStr*)f.cl->fn->consts[arg].o()));
        }
        case OP_NOT: f.ip++; return done(1, Value::boolean(!vm.truthy(top[-1])));
        default: return false;
    }
}
/** One instruction by the interpreter, with the whole call when it is one. */
int64_t step(VM* vm, int64_t pc, int64_t depth) {
    CallFrame& f = at(*vm, (uint32_t)pc, (uint32_t)depth);
    const uint32_t w = f.cl->fn->code[(size_t)pc];
    if (opOf(w) == OP_CMP || opOf(w) == OP_CMP_K) {         // the interpreter would run the jump after it, too
        f.ip++;
        return safely(*vm, [&] {
            const bool k = opOf(w) == OP_CMP_K;
            const Value b = k ? f.cl->fn->consts[argOf(w) >> 4] : vm->stack[vm->sp - 1], x = vm->stack[vm->sp - (k ? 1 : 2)];
            const size_t to = vm->sp - (k ? 1 : 2);
            const Value r = vm->compareOp(k ? argOf(w) & 15 : argOf(w), x, b);
            vm->stack[to] = r;
            return DONE;
        });
    }
    return safely(*vm, [&] {
        const size_t n = vm->frames.size();
        if (opOf(w) == OP_CALL || opOf(w) == OP_INVOKE) {       // most calls: the interpreter is not needed
            f.ip += opOf(w) == OP_CALL ? 1 : 2;                 // the line of an error
            const int argc = (int)argOf(w);
            const size_t base = vm->sp - (size_t)argc - 1;
            if (opOf(w) == OP_CALL ? vm->callBuiltin(base, argc) : vm->invokeBuiltin(base, (ObjStr*)f.cl->fn->consts[f.cl->fn->code[(size_t)pc + 1]].o(), argc)) return DONE;
            vm->frames.back().ip = vm->frames.back().cl->fn->code.data() + pc;
        }
        if (shortcut(*vm, f, w)) return DONE;
        vm->execute(n, true);
        if (vm->frames.size() > n) vm->execute(n);
        return DONE;
    });
}
/** The interpreter finishes a function that machine code has called and that cannot go on by itself. */
int64_t resume(VM* vm, int64_t where) {
    CallFrame& f = at(*vm, (uint32_t)where, (uint32_t)(where >> 32) & 0xFFFF);
    if (where >> 48 & 1) { left(f.cl->fn, (uint32_t)where); if (f.cl->fn->jit.p->whole.guards > 60) retry(f.cl->fn, f.cl->fn->jit.p->whole); }
    return safely(*vm, [&] { vm->execute(vm->frames.size() - 1); return DONE; });
}
/** The truth of the value on top of the stack: 0, 1 or THROWN. */
int64_t truth(VM* vm, int64_t pc, int64_t depth) {
    at(*vm, (uint32_t)pc + 1, (uint32_t)depth);
    return safely(*vm, [&] { return (int64_t)vm->truthy(vm->stack[vm->sp - 1]); });
}
/** Next item of the iterator in a variable: 0 at the end, 1 and the item above the stack. */
int64_t nextItem(VM* vm, int64_t pc, int64_t depth) {
    CallFrame& f = at(*vm, (uint32_t)pc + 2, (uint32_t)depth);
    const uint32_t w = f.cl->fn->code[(size_t)pc];
    return safely(*vm, [&] {
        Value x;
        const size_t base = f.base, sp = vm->sp;
        const uint32_t slot = opOf(w) == OP_FOR_LOCAL ? argOf(w) & 0xFFF : argOf(w);
        if (!vm->iterNext((ObjIter*)vm->stack[base + slot].o(), x)) return (int64_t)0;
        vm->stack[sp] = x;
        return (int64_t)1;
    });
}
/** A new object of a plain class, for its __init__. */
int64_t create(VM* vm, ObjClass* c, Value* to) { return safely(*vm, [&] { *to = Value::obj(vm->newInst(c)); return DONE; }); }
int64_t append(VM* vm, ObjList* l, Value* v) {
    if (l->v.size() >= vm->limits.maxCollection) return BAD;
    return safely(*vm, [&] { l->v.push_back(*v); return DONE; });
}
/** a.__add__(b) gave NotImplemented. */
int64_t declined(VM* vm, int64_t op, Value* a) {
    static const char* sym[] = {"+", "-", "*", "/", "//", "%", "**", "@", "&", "|", "^", "<<", ">>"};
    return safely(*vm, [&]() -> int64_t { vm->fail("TypeError", std::string("unsupported operand type(s) for ") + sym[op] + ": '" + vm->typeName(a[0]) + "' and '" + vm->typeName(a[1]) + "'"); });
}

struct Compiler {
    VM& vm;
    const Layout& L;
    ObjFunc* fn;
    ObjClosure* cl;
    Value* slots;                                   // the running frame: samples
    ObjDict* G;
    uint32_t head, last;                            // first instruction, and the jump back to it
    Info& info;
    Asm a;
    std::vector<Val> st;
    std::vector<uint8_t> localKind;                 // Kind of each variable the loop touches
    std::vector<int> localReg, localUse;
    uint32_t freeR = 0, freeF = 0;                  // bits: positions in the pools
    std::vector<R> pool;
    std::vector<F> fpool;
    struct Merge { Label label; bool seen = false; std::vector<Kind> kinds; std::vector<Value> samples; std::vector<bool> sampled, asg; };
    std::vector<Merge> merges;
    struct Exit { Label label; uint32_t pc; std::vector<Val> st; bool guard; std::vector<bool> asg; bool thrown = false; };
    std::vector<Exit> exits;
    bool again = false;                             // a variable got another type: once more from the start
    int exitNow = -1;                               // exit of the current instruction (made when needed)
    uint32_t pc = 0;
    bool dead = false;
    int spent = 0;                                  // instructions on the way
    bool isFn = false;                              // a whole function, not a loop
    bool calls = false;                             // C++ or other machine code is called on the way
    std::vector<bool> asg;                          // the variable has a value here (functions: at first only the parameters)
    std::vector<bool> inMemory;                     // has a value on some ways into a label only: stays in its box
    std::vector<int> weight;                        // of each instruction: inner loops count more
    int64_t fast = 0, slow = 0;                     // work done here / by the interpreter
    bool met = false;

    Compiler(VM& v, const Layout& l, ObjClosure* c, Value* s, ObjDict* g, uint32_t h, uint32_t e, Info& in)
        : vm(v), L(l), fn(c->fn), cl(c), slots(s), G(g), head(h), last(e), info(in) {
        localKind.assign((size_t)fn->nlocals, 255);
        localUse.assign((size_t)fn->nlocals, 0);
        inMemory.assign((size_t)fn->nlocals, false);
        asg.assign((size_t)fn->nlocals, true);
    }
    [[noreturn]] void bail(const char* why) { throw Bail{why, (int)opOf(fn->code[pc])}; }

    // ---- registers
    static int find(const std::vector<int>& v, int r) { return (int)(std::find(v.begin(), v.end(), r) - v.begin()); }
    /** A register for a temporary value. When none is free, the oldest value on the stack goes to its place in memory. */
    R tempR() {
        if (!freeR) spill(false);
        if (!freeR) bail("registers");
        const int i = std::countr_zero(freeR);
        freeR &= freeR - 1;
        return pool[(size_t)i];
    }
    F tempF() {
        if (!freeF) spill(true);
        if (!freeF) bail("registers");
        const int i = std::countr_zero(freeF);
        freeF &= freeF - 1;
        return fpool[(size_t)i];
    }
    void freeReg(R r) { freeR |= 1u << find(pool, r); }
    void freeFreg(F f) { freeF |= 1u << find(fpool, f); }
    /** The register is free from the next instruction on: until then an exit of this one may still need it. */
    void drop(const Val& v) { if (v.where == Val::Reg && v.kind != K_NIL) (v.inF() ? lateF : lateR) |= 1u << find(v.inF() ? fpool : pool, v.reg); }
    uint32_t lateR = 0, lateF = 0;
    void release() { freeR |= lateR; freeF |= lateF; lateR = lateF = 0; }
    /** An exit made before this moment has the values in their registers and must keep them: so nothing may be spilled once the current
        instruction has an exit. Such loops are not compiled. */
    void spill(bool f) {
        if (exitNow >= 0) bail("registers");
        for (size_t i = 0; i < st.size(); i++) if (st[i].where == Val::Reg && st[i].kind != K_NIL && st[i].inF() == f) {
            const int r = st[i].reg;
            const uint32_t lr = lateR, lf = lateF;
            toStack(i);
            lateR = lr; lateF = lf;
            if (f) freeFreg(r); else freeReg(r);
            if (i < before.size() && before[i].where == Val::Reg && before[i].reg == r && before[i].inF() == f) before[i] = st[i];
            return;
        }
    }

    // ---- values
    int64_t place(size_t i) const { return (int64_t)(fn->nlocals + (int)i) * VS; }
    /** Writes a value into its box. Uses T0, FT0, FT1. */
    void store(const Val& v, R base, int64_t o) {
        constexpr R T0 = Asm::T0;
        if (v.where == Val::Stack) { if (base == Asm::SLOTS && o == v.i) return; a.fld(Asm::FT0, Asm::SLOTS, v.i); a.fst(Asm::FT0, base, o); return; }
        if (v.kind == K_ANY) { a.fst(v.reg, base, o); return; }
        if (v.kind == K_FLT && v.where != Val::Const) {
            a.fst(v.reg, base, o);
            Label number = a.newLabel();
            a.fbr(EQ, v.reg, v.reg, true, number);
            a.imm(T0, (int64_t)Value::NAN_W);           // the processor has made some NaN: in a box there is only one
            a.st(T0, base, o);
            a.bind(number);
            return;
        }
        if (v.kind == K_NIL) a.imm(T0, (int64_t)Value::NIL_W);
        else if (v.where == Val::Const) a.imm(T0, (int64_t)(v.kind == K_INT ? Value::whole(v.i) : v.kind == K_FLT ? Value::fnum(v.d) : v.kind == K_BOOL ? Value::boolean(v.i != 0) : Value::obj((Obj*)(intptr_t)v.i)).w);
        else if (v.kind == K_INT) { a.iop(I_SUB, T0, v.reg, Asm::KREG); a.iopImm(I_SUB, T0, T0, 1); }           // KREG + 1 = 2^51 = -INT0
        else { a.imm(T0, (int64_t)(v.kind == K_BOOL ? Value::FALSE_W : Value::OBJ_W)); a.iop(I_ADD, T0, T0, v.reg); }
        a.st(T0, base, o);
    }
    void toStack(size_t i) {
        Val& v = st[i];
        if (v.where == Val::Stack && v.i == place(i)) return;
        store(v, Asm::SLOTS, place(i));
        drop(v);
        v.where = Val::Stack;
        v.i = place(i);
        v.reg = -1;
    }
    /** T0 holds a box: takes out the value of kind k. With `bad`, anything else jumps there; without, the kind is certain. Uses T0, T1. */
    void unbox(Kind k, int reg, Label bad = {}) {
        constexpr R T0 = Asm::T0, T1 = Asm::T1;
        const bool check = bad.id >= 0;
        switch (k) {
            case K_INT:
                a.iop(I_ADD, reg, T0, Asm::KREG);
                a.iopImm(I_ADD, reg, reg, 1);
                if (check) a.brWide(reg, bad);              // every other box is outside of the range now
                return;
            case K_BOOL:
                a.imm(T1, (int64_t)Value::FALSE_W);
                a.iop(I_SUB, reg, T0, T1);
                if (check) { a.imm(T1, 2); a.brAbove(reg, T1, bad); }
                return;
            case K_OBJ:
                a.imm(T1, (int64_t)Value::OBJ_W);
                a.iop(I_SUB, reg, T0, T1);
                if (check) { a.mov(T1, reg); a.sar(T1, 48); a.brImm(NE, T1, 0, bad); }
                return;
            case K_FLT:
                a.fromBits(reg, T0);
                if (check) isFloat(reg, bad);
                return;
            case K_NIL: if (check) { a.imm(T1, (int64_t)Value::NIL_W); a.br(NE, T0, T1, bad); } return;
            default: bail("kind");
        }
    }
    /** What is no float looks like a NaN; the box of the real NaN is in the register, too. */
    void isFloat(F f, Label bad) {
        Label number = a.newLabel();
        a.fbr(EQ, f, f, true, number);
        a.low(Asm::T0, f);
        a.imm(Asm::T1, (int64_t)Value::NAN_W);
        a.br(NE, Asm::T0, Asm::T1, bad);
        a.bind(number);
    }
    void loadBox(Kind k, int reg, R base, int64_t o, Label bad = {}) {
        if (k == K_FLT) { a.fld(reg, base, o); if (bad.id >= 0) isFloat(reg, bad); return; }
        if (k == K_NIL && bad.id < 0) return;
        a.ld(Asm::T0, base, o);
        unbox(k, reg, bad);
    }
    Val loaded(Kind k) { Val v; v.where = Val::Reg; v.kind = k; if (k != K_NIL) v.reg = v.inF() ? tempF() : tempR(); return v; }
    /** The value of a box in memory. Its kind is guessed from the sample and checked; without a sample it stays `any`. */
    Val load(R base, int64_t o, const Value* sample, bool text = true) {
        const Kind k = sample && !info.wild(pc) ? kindOf(*sample) : K_ANY;
        Val v;
        if (k == K_ANY) {
            v = loaded(K_ANY);
            a.fld(v.reg, base, o);
            Label ok = a.newLabel();
            a.low(Asm::T0, v.reg);
            a.imm(Asm::T1, (int64_t)Value::UNSET_W);
            a.br(EQ, Asm::T0, Asm::T1, guard());
            if (text) { unbox(K_OBJ, Asm::T0, ok); a.br8(NE, Asm::T0, L.objType, (int)OT::Str, ok); unown(Asm::T0); }
            a.bind(ok);
            return v;
        }
        v = loaded(k);
        loadBox(k, v.reg, base, o, guard());
        if (k == K_OBJ) shared(v.reg, *sample);
        v.sample = *sample;
        v.sampled = true;
        return v;
    }
    void unown(R o) { a.imm(Asm::T1, 0); a.st8(Asm::T1, o, L.strOwned); }
    /** A text that gets a second owner may no longer be changed in place (ObjStr::owned). */
    void shared(R o, const Value& sample) {
        if (sample.o()->type == OT::Str) { a.br8(NE, o, L.objType, (int)OT::Str, guard()); unown(o); }
        else a.br8(EQ, o, L.objType, (int)OT::Str, guard());
    }
    void push(Val v) { if ((size_t)fn->nlocals + st.size() > 4000) bail("stack"); st.push_back(std::move(v)); }
    /** Takes a value off the compile-time stack, in a register (or a constant). Its register stays reserved until drop(). */
    Val pop() { Val v = top(0); st.pop_back(); return v; }
    Val top(size_t d) {
        if (st.size() <= d) bail("stack");
        Val& v = st[st.size() - 1 - d];
        if (v.where == Val::Stack) {
            Val n = loaded(v.kind);
            const int64_t at = v.i;
            if (v.kind == K_ANY) a.fld(n.reg, Asm::SLOTS, at); else loadBox(v.kind, n.reg, Asm::SLOTS, at);
            n.sample = v.sample;
            n.sampled = v.sampled;
            // exits made earlier for this instruction still see it on the stack
            st[st.size() - 1 - d] = n;
            return n;
        }
        return v;
    }
    R intReg(Val& v) {
        if (v.where != Val::Const) return v.reg;
        const R r = tempR();
        a.imm(r, v.i);
        v.where = Val::Reg;
        v.reg = r;
        return r;
    }
    F fltReg(Val& v) {
        if (v.where != Val::Const) return v.reg;
        const F f = tempF();
        int64_t bits;
        std::memcpy(&bits, &v.d, 8);
        a.imm(Asm::T0, bits);
        a.fromBits(f, Asm::T0);
        v.where = Val::Reg;
        v.reg = f;
        return f;
    }
    void toFloat(Val& v) {
        if (v.kind == K_FLT) { fltReg(v); return; }
        if (v.where == Val::Const) { v.kind = K_FLT; v.d = (double)v.i; fltReg(v); return; }
        const F f = tempF();
        a.i2f(f, v.reg);
        drop(v);
        v.where = Val::Reg;
        v.kind = K_FLT;
        v.reg = f;
    }
    static Val constant(const Value& v) {
        Val c;
        c.kind = kindOf(v);
        c.sample = v;
        c.sampled = true;
        if (c.kind == K_INT) { c.i = (int64_t)v.n(); c.d = v.n(); if ((double)c.i != v.n()) c.kind = K_ANY; }
        else if (c.kind == K_FLT) c.d = v.n();
        else if (c.kind == K_BOOL) c.i = v.b();
        else if (c.kind == K_OBJ) c.i = (int64_t)(intptr_t)v.o();
        return c;
    }
    /** A value of unknown kind that has to be a number, an object …: looks at the sample, or tries what was seen here before. */
    Val narrow(Val v, Kind want) {
        if (v.kind != K_ANY) return v;
        Kind k = v.sampled ? kindOf(v.sample) : want;
        if (k == K_ANY || info.wild(pc)) bail("type unknown");
        Val n;
        n = loaded(k);
        a.low(Asm::T0, v.reg);
        unbox(k, n.reg, guard());
        n.sample = v.sample;
        n.sampled = v.sampled;
        drop(v);
        return n;
    }

    // ---- ways out
    Label exitAt(uint32_t at, bool isGuard) {
        exits.push_back({a.newLabel(), at, st, isGuard, asg});
        return exits.back().label;
    }
    /** The exit for a wrong guess in the current instruction: as if it had not begun. */
    Label guard() {
        if (exitNow < 0) { exits.push_back({a.newLabel(), pc, before, true, asgBefore}); exitNow = (int)exits.size() - 1; }
        return exits[(size_t)exitNow].label;
    }
    std::vector<Val> before;                        // the stack before the current instruction
    std::vector<bool> asgBefore;
    /** An exception waits in the VM: the variables go home (a try block may be further out in this function), and out. */
    Label thrown() { exits.push_back({a.newLabel(), pc, {}, false, asg, true}); return exits.back().label; }

    // ---- variables
    void bindLocals() {
        // the variables used most get registers; objects and variables of changing type stay in memory
        std::vector<int> order;
        for (int i = 0; i < fn->nlocals; i++) if (localUse[(size_t)i]) order.push_back(i);
        std::stable_sort(order.begin(), order.end(), [&](int x, int y) { return localUse[(size_t)x] > localUse[(size_t)y]; });
        localReg.assign((size_t)fn->nlocals, -1);
        size_t r = 0, f = 0;
        for (int l : order) {
            const uint8_t k = localKind[(size_t)l];
            if (inMemory[(size_t)l]) continue;
            if ((k == K_INT || k == K_BOOL) && r < (calls ? (size_t)Asm::KEPT : 5)) localReg[(size_t)l] = Asm::POOL[r++];
            else if (k == K_FLT && f < (calls ? 4 : 9)) localReg[(size_t)l] = Asm::FPOOL[f++];
        }
        pool.assign(Asm::POOL + r, Asm::POOL + Asm::NPOOL);
        fpool.assign(Asm::FPOOL + f, Asm::FPOOL + Asm::NFPOOL);
        freeR = (1u << pool.size()) - 1;
        freeF = (1u << fpool.size()) - 1;
    }
    Val getLocal(int l, bool text = true) {
        const Kind k = (Kind)localKind[(size_t)l];
        if (localKind[(size_t)l] == 255) bail("variable without a value");
        if (localReg[(size_t)l] >= 0 && !asg[(size_t)l]) bail("variable without a value");
        if (localReg[(size_t)l] >= 0) { Val v; v.where = Val::Local; v.kind = k; v.reg = localReg[(size_t)l]; v.i = l; return v; }
        const int64_t o = (int64_t)l * VS;
        const bool sure = asg[(size_t)l] && !inMemory[(size_t)l];
        if (k == K_ANY) return load(Asm::SLOTS, o, slots[l].isUnset() ? nullptr : &slots[l], text);
        Val v = loaded(k);                          // the value is in memory, and when it is `sure` the kind is certain
        loadBox(k, v.reg, Asm::SLOTS, o, sure ? Label{} : guard());
        if (k == K_NIL) return v;
        v.sampled = kindOf(slots[l]) == k;
        if (v.sampled) v.sample = slots[l];
        if (k == K_OBJ && text) {
            if (v.sampled) shared(v.reg, slots[l]);
            else {
                Label ok = a.newLabel();
                a.br8(NE, v.reg, L.objType, (int)OT::Str, ok);
                unown(v.reg);
                a.bind(ok);
            }
        }
        return v;
    }
    /** Values on the stack that are still in the register of a variable get their own before the variable changes. */
    void detach(int l) {
        for (auto& v : st) if (v.where == Val::Local && v.i == l) {
            const bool f = v.inF();
            const int r = f ? tempF() : tempR();
            if (f) a.fmov(r, v.reg); else a.mov(r, v.reg);
            v.where = Val::Reg;
            v.reg = r;
        }
    }
    void setLocal(int l, Val v) {
        if (localKind[(size_t)l] == 255) { localKind[(size_t)l] = v.kind; again = true; }
        if (v.kind == K_ANY && localKind[(size_t)l] < K_ANY && localKind[(size_t)l] != K_NIL && kindOf(slots[l]) == (Kind)localKind[(size_t)l]) { v.sample = slots[l]; v.sampled = true; v = narrow(v, (Kind)localKind[(size_t)l]); }     // the result of a call: what the variable has now is the best guess
        if (v.kind != localKind[(size_t)l] && localKind[(size_t)l] != K_ANY) { localKind[(size_t)l] = K_ANY; again = true; }
        const int r = localReg[(size_t)l];
        if (r >= 0 && !again) {
            detach(l);
            if (v.where == Val::Const) {
                if (v.kind == K_FLT) { int64_t bits; std::memcpy(&bits, &v.d, 8); a.imm(Asm::T0, bits); a.fromBits(r, Asm::T0); }
                else a.imm(r, v.i);
            } else if (v.kind == K_FLT) a.fmov(r, v.reg);
            else a.mov(r, v.reg);
        } else store(v, Asm::SLOTS, (int64_t)l * VS);
        asg[(size_t)l] = true;
        drop(v);
    }

    // ---- jumps
    /** Everything on the stack goes to memory: the state all ways into a label agree on. */
    void settle() { for (size_t i = 0; i < st.size(); i++) toStack(i); }
    void meet(uint32_t to) {
        Merge& m = merges[to - head];
        met = true;
        if (m.seen) agree(m); else m.asg = asg;
        if (!m.seen) {
            m.seen = true;
            for (auto& v : st) { m.kinds.push_back(v.kind); m.samples.push_back(v.sample); m.sampled.push_back(v.sampled); }
            return;
        }
        if (m.kinds.size() != st.size()) bail("stack at a label");
        for (size_t i = 0; i < st.size(); i++) if (m.kinds[i] != st[i].kind) { m.kinds[i] = K_ANY; m.sampled[i] = false; }
    }
    /** Variables with a value on one way into a label and none on another are kept in memory. */
    void agree(const Merge& m) {
        for (size_t l = 0; l < asg.size(); l++) if (asg[l] != m.asg[l] && !inMemory[l]) { inMemory[l] = true; again = true; }
    }
    /** The label for a jump to `to`; outside of the loop it is a way out. The stack must be settled. */
    Label target(uint32_t to) {
        if (to < head || to > last) return exitAt(to, false);
        if (to <= pc) {
            agree(merges[to - head]);
            if (merges[to - head].kinds.size() != st.size()) bail("stack at a loop");
            for (size_t i = 0; i < st.size(); i++) if (merges[to - head].kinds[i] != st[i].kind) bail("stack at a loop");
            return merges[to - head].label;
        }
        meet(to);
        return merges[to - head].label;
    }
    void jumpTo(uint32_t to) {
        settle();
        if (to <= pc && to >= head) {               // round again: budget and GC
            const Label out = exitAt(to, false);
            a.charge(std::max<int>(4, (int)(pc - to)), out);
            a.br8(NE, Asm::VMREG, L.gcPending, 0, out);
        }
        a.jmp(target(to));
        dead = true;
    }

    // ---- operations
    void arith(int op, Val x, Val y) {
        x = narrow(x, K_INT);
        y = narrow(y, K_INT);
        auto number = [&](Val& v) { if (v.kind == K_BOOL) v.kind = K_INT; if (v.kind != K_INT && v.kind != K_FLT) bail("operands"); };
        if (x.kind == K_BOOL && y.kind == K_BOOL && op >= B_AND) bail("operands");
        number(x);
        number(y);
        Val r;
        r.where = Val::Reg;
        if (x.kind == K_INT && y.kind == K_INT && op != B_DIV) {
            r.kind = K_INT;
            const bool k = y.where == Val::Const && y.i > -1000000000 && y.i < 1000000000;
            switch (op) {
                case B_ADD: case B_SUB: {
                    const R p = intReg(x);
                    if (k) { r.reg = tempR(); a.iopImm(op == B_ADD ? I_ADD : I_SUB, r.reg, p, (int32_t)y.i); }
                    else { const R q = intReg(y); r.reg = tempR(); a.iop(op == B_ADD ? I_ADD : I_SUB, r.reg, p, q); }
                    a.brWide(r.reg, guard());
                    break;
                }
                case B_MUL: { const R p = intReg(x), q = intReg(y); r.reg = tempR(); a.mul(r.reg, p, q, guard()); a.brWide(r.reg, guard()); break; }
                case B_IDIV: case B_MOD: {
                    if (y.where == Val::Const && y.i == 0) bail("division by zero");
                    const bool sure = y.where == Val::Const;
                    const R p = intReg(x), q = intReg(y);
                    if (!sure) a.brImm(EQ, q, 0, guard());
                    r.reg = tempR();
                    a.divmod(r.reg, p, q, op == B_MOD);
                    break;
                }
                case B_AND: case B_OR: case B_XOR: { const R p = intReg(x), q = intReg(y); r.reg = tempR(); a.iop(op == B_AND ? I_AND : op == B_OR ? I_OR : I_XOR, r.reg, p, q); if (op != B_AND) a.brWide(r.reg, guard()); break; }
                case B_SHR: {
                    if (y.where != Val::Const || y.i < 0) bail("shift");
                    const R p = intReg(x);
                    r.reg = tempR();
                    a.mov(r.reg, p);
                    a.sar(r.reg, (int)std::min<int64_t>(y.i, 63));
                    break;
                }
                case B_SHL: {
                    if (y.where != Val::Const || y.i < 0 || y.i > 40) bail("shift");
                    Val f;
                    f.kind = K_INT;
                    f.i = (int64_t)1 << y.i;
                    const R p = intReg(x), q = intReg(f);
                    r.reg = tempR();
                    a.mul(r.reg, p, q, guard());
                    a.brWide(r.reg, guard());
                    drop(f);
                    break;
                }
                case B_POW: {
                    if (y.where != Val::Const || y.i != 2) bail("power");
                    const R p = intReg(x);
                    r.reg = tempR();
                    a.mul(r.reg, p, p, guard());
                    a.brWide(r.reg, guard());
                    break;
                }
                default: bail("operator");
            }
        } else {
            if (op > B_MOD) bail("operator");
            const bool nonZero = y.where == Val::Const && (y.kind == K_INT ? y.i != 0 : y.d != 0);
            toFloat(x);
            toFloat(y);
            r.kind = K_FLT;
            if (op >= B_DIV && !nonZero) { a.imm(Asm::T0, 0); a.fromBits(Asm::FT0, Asm::T0); a.fbr(EQ, y.reg, Asm::FT0, true, guard()); }
            if (op == B_IDIV || op == B_MOD) {
                r.reg = tempF();
                call2((const void*)(op == B_MOD ? fmodPy : fdivPy), r.reg, x.reg, y.reg);
            } else { r.reg = tempF(); a.fop((FOp)op, r.reg, x.reg, y.reg); }
        }
        drop(x);
        drop(y);
        push(r);
    }
    /** double f(double, double) in C++. Registers it may change are saved around the call. */
    void call2(const void* f, F out, F x, F y) {
        std::vector<R> rs;
        std::vector<F> fs;
        auto need = [&](int reg, bool isF) {
            if (isF ? Asm::keptF(reg) : Asm::kept(reg)) return;
            auto& v = isF ? fs : rs;
            if (std::find(v.begin(), v.end(), reg) == v.end()) v.push_back(reg);
        };
        for (size_t l = 0; l < localReg.size(); l++) if (localReg[l] >= 0) need(localReg[l], localKind[l] == K_FLT);
        for (auto& v : st) if (v.where == Val::Reg && v.kind != K_NIL) need(v.reg, v.inF());
        int64_t at = Asm::SAVE_AT + 40;
        for (R r : rs) { a.st(r, Asm::SP, at); at += 8; }
        at = (at + 15) & ~15;
        for (F r : fs) { a.qst(r, Asm::SP, at); at += 16; }
        if (at > a.room()) bail("registers");
        a.fst(y, Asm::SP, Asm::SAVE_AT + 8);
        a.fmov(0, x);
        a.fld(1, Asm::SP, Asm::SAVE_AT + 8);
        a.call(f);
        a.fst(0, Asm::SP, Asm::SAVE_AT + 8);
        at = Asm::SAVE_AT + 40;
        for (R r : rs) { a.ld(r, Asm::SP, at); at += 8; }
        at = (at + 15) & ~15;
        for (F r : fs) { a.qld(r, Asm::SP, at); at += 16; }
        a.fld(out, Asm::SP, Asm::SAVE_AT + 8);
    }
    /** x <op> y. Followed by a conditional jump it is one compare and branch. */
    void compare(int op, Val x, Val y, bool mayJump) {
        const uint32_t next = pc + 1;
        const bool jump = mayJump && opOf(fn->code[next]) == OP_JUMP_IF_FALSE && !merges[next - head].seen;
        if (op == C_IS || op == C_IS_NOT) { isNil(op == C_IS, x, y); return; }
        if (op > C_NE) bail("in");
        x = narrow(x, K_INT);
        y = narrow(y, K_INT);
        if (x.kind == K_BOOL && y.kind == K_BOOL) x.kind = y.kind = K_INT;
        if ((x.kind != K_INT && x.kind != K_FLT) || (y.kind != K_INT && y.kind != K_FLT)) bail("comparison");
        const Cond c = (Cond)op;
        const bool ints = x.kind == K_INT && y.kind == K_INT;
        const bool k = ints && y.where == Val::Const && y.i > -2000000000 && y.i < 2000000000;
        if (ints) { intReg(x); if (!k) intReg(y); } else { toFloat(x); toFloat(y); }
        if (!jump) {
            Val r;
            r.where = Val::Reg;
            r.kind = K_BOOL;
            if (k) intReg(y);
            r.reg = tempR();
            if (ints) a.iset(c, x.reg, y.reg, r.reg); else a.fset(c, x.reg, y.reg, r.reg);
            drop(x); drop(y);
            push(r);
            return;
        }
        drop(x); drop(y);
        pc = next;                                  // the two are one instruction from here on
        settle();                                   // moves only; the operands keep their registers
        const Label l = target(argOf(fn->code[next]));
        if (k) a.brImm(inverse(c), x.reg, (int32_t)y.i, l);
        else if (ints) a.br(inverse(c), x.reg, y.reg, l);
        else a.fbr(c, x.reg, y.reg, false, l);
    }
    void isNil(bool is, Val x, Val y) {
        if (y.kind != K_NIL) bail("is");
        Val r;
        r.kind = K_BOOL;
        if (x.kind != K_ANY) { r.i = (x.kind == K_NIL) == is; drop(x); push(r); return; }
        r.where = Val::Reg;
        r.reg = tempR();
        a.low(Asm::T0, x.reg);
        a.imm(Asm::T1, (int64_t)Value::NIL_W);
        a.iset(is ? EQ : NE, Asm::T0, Asm::T1, r.reg);
        drop(x);
        push(r);
    }
    /** Jumps to `l` when the truth of v is `when`. */
    void branch(Val& v, bool when, Label l) {
        if (v.kind == K_NIL) { if (!when) a.jmp(l); return; }
        if (v.where == Val::Const && (v.kind == K_BOOL || v.kind == K_INT)) { if ((v.i != 0) == when) a.jmp(l); return; }
        if (v.kind == K_BOOL || v.kind == K_INT) { a.brImm(when ? NE : EQ, v.reg, 0, l); return; }
        if (v.kind == K_FLT) { fltReg(v); a.imm(Asm::T0, 0); a.fromBits(Asm::FT0, Asm::T0); a.fbr(EQ, v.reg, Asm::FT0, !when, l); return; }
        bail("truth");
    }
    /** Checks that the object is a plain instance and finds the field: T0 = its entry (name, value). */
    bool field(R obj, const Value& sample, ObjStr* name, int64_t& off, Value& now) {
        if (!sample.isObj() || sample.o()->type != OT::Inst || sample.o()->sub) return false;
        auto& fl = ((ObjInst*)sample.o())->fields;
        if (fl.dict) return false;
        const size_t i = fl.index(name);
        if (i == fl.size()) return false;
        now = fl.at(i).second;
        plain(obj, OT::Inst);
        a.ld32(Asm::T1, obj, L.instN);
        a.brImm(LE, Asm::T1, (int32_t)i, guard());
        a.ld(Asm::T0, obj, L.instItems);
        off = (int64_t)i * (int64_t)sizeof(FieldMap::Entry);
        a.ld(Asm::T1, Asm::T0, off);
        a.imm(KEY, (int64_t)(intptr_t)name);
        a.br(NE, Asm::T1, KEY, guard());
        off += 8;
        return true;
    }
    static constexpr R KEY = Asm::T2;
    /** Type and `sub` of an object: exactly this built-in type (or a plain instance). */
    void plain(R obj, OT t) {
        a.br8(NE, obj, L.objType, (int)t, guard());
        a.br8(NE, obj, L.objSub, 0, guard());
    }
    void getAttr(Val o, ObjStr* name) {
        o = narrow(o, K_OBJ);
        if (o.kind != K_OBJ || !o.sampled) bail("attribute");
        const R obj = intReg(o);
        int64_t off;
        Value now;
        if (!field(obj, o.sample, name, off, now)) bail("attribute");
        // the entry is in T0, which load() needs for itself
        const R entry = tempR();
        a.mov(entry, Asm::T0);
        Val v = load(entry, off, &now);
        freeReg(entry);
        drop(o);
        push(v);
    }
    /** position in T0 = address of the element; checks type and bounds */
    void element(Val& o, Val& i, Value& now, bool write) {
        if (o.kind != K_OBJ || !o.sampled || o.sample.o()->type != OT::List || o.sample.o()->sub) bail("index");
        auto* l = (ObjList*)o.sample.o();
        if (i.kind != K_INT) bail("index");
        const R obj = intReg(o);
        plain(obj, OT::List);
        if (write) { a.br8(NE, obj, L.listTuple, 0, guard()); mayChange(obj, L.listChanged); }
        const R idx = intReg(i);
        a.ld(Asm::T1, obj, L.listData);
        a.ld(Asm::T2, obj, L.listEnd);
        a.iop(I_SUB, Asm::T2, Asm::T2, Asm::T1);
        a.sar(Asm::T2, VSHIFT);
        const R at = tempR();
        a.mov(at, idx);
        if (!(i.sampled && i.sample.isNum() && i.sample.n() >= 0)) {
            Label pos = a.newLabel();
            a.brImm(GE, at, 0, pos);
            a.iop(I_ADD, at, at, Asm::T2);
            a.bind(pos);
        }
        a.brAbove(at, Asm::T2, guard());
        a.elem(Asm::T0, Asm::T1, at, VSHIFT);
        a.mov(at, Asm::T0);
        freeReg(at);
        lastElem = at;
        now = Value::unset();
        if (!l->v.empty()) {
            const int64_t n = (int64_t)l->v.size(), k = i.sampled && i.sample.isNum() ? (int64_t)i.sample.n() : 0;
            now = l->v[(size_t)(k >= 0 && k < n ? k : 0)];
        }
    }
    R lastElem = 0;
    void rangeNext(uint32_t iterSlot, uint32_t to, int varSlot) {
        const Value& cur = slots[iterSlot];
        if (!isIter(cur)) bail("iterator");
        const Value src = ((ObjIter*)cur.o())->src;
        if (!src.isObj()) bail("iterator");
        const R it = tempR();
        loadBox(K_OBJ, it, Asm::SLOTS, (int64_t)iterSlot * VS);
        const R s = tempR();
        loadBox(K_OBJ, s, it, L.iterSrc, guard());
        if (src.o()->type == OT::Range) {
            auto* r = (ObjRange*)src.o();
            if (!r->ints) bail("range");
            a.br8(NE, s, L.objType, (int)OT::Range, guard());
            a.br8(EQ, s, L.rangeInt, 0, guard());
            Val v = loaded(K_INT);
            a.ld(v.reg, it, L.iterI);
            const bool one = r->istep == 1;
            a.ld(Asm::T1, s, L.rangeStep);
            if (one) a.brImm(NE, Asm::T1, 1, guard());
            else {
                if (r->istep > 0) a.brImm(LE, Asm::T1, 0, guard()); else a.brImm(GE, Asm::T1, 0, guard());
                a.mul(v.reg, v.reg, Asm::T1, guard());
            }
            a.ld(Asm::T1, s, L.rangeStart);
            a.iop(I_ADD, v.reg, v.reg, Asm::T1);
            a.ld(Asm::T1, s, L.rangeStop);
            const Label end = over(to);
            a.br(r->istep > 0 ? GE : LE, v.reg, Asm::T1, end);
            a.incMem(it, L.iterI);
            freeReg(it); freeReg(s);
            v.sample = varSlot >= 0 ? slots[varSlot] : Value::num((double)r->istart);
            v.sampled = true;
            if (varSlot >= 0) setLocal(varSlot, v); else push(v);
            return;
        }
        if (src.o()->type != OT::List) bail("iterator");
        auto* l = (ObjList*)src.o();
        a.br8(NE, s, L.objType, (int)OT::List, guard());
        a.ld(Asm::T0, it, L.iterI);
        a.ld(Asm::T1, s, L.listData);
        a.ld(Asm::T2, s, L.listEnd);
        const R e = tempR();
        a.elem(e, Asm::T1, Asm::T0, VSHIFT);
        const Label end = over(to);
        a.brAbove(e, Asm::T2, end);
        const int64_t k = std::max<int64_t>(0, ((ObjIter*)cur.o())->i - 1);
        const Value now = (size_t)k < l->v.size() ? l->v[(size_t)k] : l->v.empty() ? Value::unset() : l->v[0];
        Val v = load(e, 0, now.isUnset() ? nullptr : &now, false);
        a.incMem(it, L.iterI);
        freeReg(it); freeReg(s); freeReg(e);
        if (varSlot >= 0) setLocal(varSlot, v); else push(v);
    }
    /** The label for the end of a for loop: a jump with the stack as it is now. */
    Label over(uint32_t to) {
        for (auto& v : st) if (v.where != Val::Stack && v.where != Val::Const) bail("for inside an expression");
        if (!st.empty()) bail("for inside an expression");
        return target(to);
    }
    static bool isIter(const Value& v) { return v.isObj() && v.o()->type == OT::Iter; }
    /** The entry of a global variable: T0 = address of its value. */
    Value global(uint32_t k, bool write) {
        const Value key = fn->consts[k];
        ObjDict* d = G;
        size_t i = d->slot(key);
        if (i == SIZE_MAX && G != vm.globals && !write) { d = vm.globals; i = d->slot(key); }
        if (i == SIZE_MAX) bail("global");
        if (d != G) { if (calls) { a.imm(Asm::T0, (int64_t)(intptr_t)(Obj*)G); a.ld32(Asm::T0, Asm::T0, L.dictVer); a.imm(Asm::T1, (int64_t)G->ver); a.br(NE, Asm::T0, Asm::T1, guard()); } else if (!usesShadow) usesShadow = again = true; }
        if (d != vm.globals) info.keep(d);
        a.imm(Asm::T0, (int64_t)(intptr_t)(Obj*)d);
        a.ld(Asm::T1, Asm::T0, L.dictKeys + 8);
        a.ld(Asm::T2, Asm::T0, L.dictKeys);
        a.iop(I_SUB, Asm::T1, Asm::T1, Asm::T2);
        a.brImm(LE, Asm::T1, (int32_t)(i * VS), guard());
        a.ld(Asm::T1, Asm::T2, (int64_t)i * VS);
        a.imm(Asm::T2, (int64_t)key.w);
        a.br(NE, Asm::T1, Asm::T2, guard());
        a.ld(Asm::T0, Asm::T0, L.dictVals);
        gOff = (int64_t)i * VS;
        return d->rawVal(i);
    }
    bool usesShadow = false, usesClasses = false;           // the code depends on names the module lacks, on classes having no properties
    int64_t gOff = 0;

    /** Classes are as they were when this was compiled. */
    void checkClasses() {
        if (!calls) { if (!usesClasses) usesClasses = again = true; return; }
        a.ld32(Asm::T0, Asm::VMREG, L.classVer);
        a.imm(Asm::T1, (int64_t)vm.classVer);
        a.br(NE, Asm::T0, Asm::T1, guard());
    }

    // ---- calls
    /** Registers of variables that a call of C++ does not keep. The stack is in memory by then. */
    void around(bool save) {
        int64_t at = Asm::SAVE_AT + 40;
        std::vector<F> fs;
        for (size_t l = 0; l < localReg.size(); l++) {
            const int r = localReg[l];
            if (r < 0) continue;
            if (localKind[l] == K_FLT) { fs.push_back(r); continue; }
            if (Asm::kept(r)) continue;
            if (save) a.st(r, Asm::SP, at); else a.ld(r, Asm::SP, at);
            at += 8;
        }
        for (F f : fs) { if (save) a.fst(f, Asm::SP, at); else a.fld(f, Asm::SP, at); at += 8; }
        if (at > a.room()) bail("registers");
    }
    void needCalls() { if (!calls) { calls = again = true; } }
    void helper(const void* f, int64_t x, int64_t y) {
        around(true);
        a.mov(Asm::ARG[0], Asm::VMREG);
        a.imm(Asm::ARG[1], x);
        a.imm(Asm::ARG[2], y);
        a.call(f);
        around(false);
    }
    /** The variables an instruction reads, back in their boxes: the interpreter will look there. */
    void flushLocals() {
        for (int l = 0; l < fn->nlocals; l++) if (localReg[(size_t)l] >= 0 && asg[(size_t)l]) {
            Val v;
            v.where = Val::Local;
            v.kind = (Kind)localKind[(size_t)l];
            v.reg = localReg[(size_t)l];
            store(v, Asm::SLOTS, (int64_t)l * VS);
        }
    }
    /** What an instruction takes from the stack and leaves there; false: it does more than that. */
    static bool effect(uint32_t w, int& in, int& out, bool& locals) {
        const int n = (int)argOf(w);
        locals = false;
        out = 1;
        switch (opOf(w)) {
            case OP_CALL: in = n + 1; return true;
            case OP_CALL_KW: in = (n & 0xFFF) + (n >> 12) + 1; return true;
            case OP_INVOKE: in = n + 1; return true;
            case OP_GET_ITER: case OP_GET_ATTR: case OP_NEG: case OP_POS: case OP_NOT: case OP_BNOT: case OP_BIN_K: case OP_CMP_K: case OP_TO_TUPLE: case OP_TO_SET: in = 1; return true;
            case OP_BIN: case OP_CMP: case OP_GET_INDEX: in = 2; return true;
            case OP_SET_ATTR: in = 2; out = 0; return true;
            case OP_SET_INDEX: in = 3; out = 0; return true;
            case OP_BUILD_LIST: case OP_BUILD_TUPLE: case OP_BUILD_STRING: case OP_BUILD_SET: in = n; return true;
            case OP_BUILD_DICT: in = 2 * n; return true;
            case OP_BUILD_SLICE: in = 3; return true;
            case OP_SLICE: in = 4; return true;
            case OP_GET_GLOBAL: in = 0; return true;
            case OP_LOCAL_ATTR: case OP_LL_BIN: case OP_LK_BIN: case OP_GET_UPVAL: in = 0; locals = true; return true;
            default: return false;
        }
    }
    void byInterpreter() {
        const uint32_t w = fn->code[pc];
        needCalls();
        if (again) return;
        if (opOf(w) == OP_FOR_LOCAL || opOf(w) == OP_FOR_ITER) { nextByInterpreter(w); return; }
        if (opOf(w) == OP_JUMP_IF_FALSE) {
            settle();
            helper((const void*)truth, pc, (int64_t)st.size());
            a.brImm(EQ, Asm::RET, (int32_t)THROWN, thrown());
            st.pop_back();
            a.brImm(EQ, Asm::RET, 0, target(argOf(w)));
            return;
        }
        int in, out;
        bool locals;
        if (!effect(w, in, out, locals) || (size_t)in > st.size()) throw why;
        settle();
        if (locals) flushLocals();
        helper((const void*)step, pc, (int64_t)st.size());
        a.brImm(NE, Asm::RET, 0, thrown());
        pc += width(w) - 1;
        st.resize(st.size() - (size_t)in);
        if (out) result(K_ANY, pc + 1);
    }
    /** The result of a call is in its place on the stack; the next instruction is at `next`. */
    void result(Kind guess, uint32_t next) {
        Val v;
        v.where = Val::Stack;
        v.i = place(st.size());
        v.kind = K_ANY;
        st.push_back(v);
        if (guess >= K_ANY) return;
        const Label bad = exitAt(next, true);
        const int64_t o = st.back().i;
        Val n = loaded(guess);
        loadBox(guess, n.reg, Asm::SLOTS, o, bad);
        st.back() = n;
    }
    void nextByInterpreter(uint32_t w) {
        const bool local = opOf(w) == OP_FOR_LOCAL;
        if (!st.empty()) throw why;
        helper((const void*)nextItem, pc, 0);
        a.brImm(EQ, Asm::RET, (int32_t)THROWN, thrown());
        const uint32_t to = fn->code[pc + 1];
        a.brImm(EQ, Asm::RET, 0, target(to));
        pc++;
        result(K_ANY, pc + 1);
        if (!local) return;
        // from here on the round has begun: a wrong guess leaves with the variable set
        const int l = (int)(argOf(w) >> 12);
        Val v = pop();
        a.fst(v.reg, Asm::SLOTS, (int64_t)l * VS);
        drop(v);
        if (localKind[(size_t)l] == 255) { localKind[(size_t)l] = K_ANY; again = true; }
        const Kind k = (Kind)localKind[(size_t)l];
        const int r = localReg[(size_t)l];
        asg[(size_t)l] = true;
        if (k == K_ANY) return;
        auto now = asg;
        if (r >= 0) asg[(size_t)l] = false;         // its register has nothing yet, the box is right
        const Label bad = exitAt(pc + 1, true);
        asg = now;
        checkBox(k, r, (int64_t)l * VS, bad);
    }
    /** The box of a variable must be of kind k; its value goes into its register when it has one. */
    void checkBox(Kind k, int r, int64_t o, Label bad) { loadBox(k, r >= 0 ? r : k == K_FLT ? (int)Asm::FT1 : (int)Asm::T0, Asm::SLOTS, o, bad); }
    static bool simple(ObjFunc* f, int argc) { return f->fastArgc == argc && !f->isGenerator && f->async == ObjFunc::Plain; }
    /** Calls the machine code of c. Everything is on the stack; its variables begin at `first`, the result goes to `to`. Without code for it,
        or with other types, the interpreter makes the call. */
    void callFn(ObjClosure* c, size_t first, size_t to, bool init, int binop) {
        ObjFunc* F = c->fn;
        info.keep(c);
        Label slow = a.newLabel(), done = a.newLabel();
        const int64_t base = place(first);
        constexpr R T0 = Asm::T0, T1 = Asm::T1, T2 = Asm::T2;
        around(true);
        a.imm(T1, (int64_t)(intptr_t)&F->entry);
        a.ld(T1, T1, 0);
        a.brImm(EQ, T1, 0, slow);
        a.ld(T0, Asm::VMREG, L.stackData);
        a.lea(T1, Asm::SLOTS, base + ((int64_t)F->nlocals + 64) * VS);
        a.imm(T2, (int64_t)VM::STACK_MAX * VS);
        a.iop(I_ADD, T0, T0, T2);
        a.brAbove(T1, T0, slow);
        a.ld(T0, Asm::VMREG, L.framesN);
        a.ld32(T1, Asm::VMREG, L.maxDepth);
        a.br(GE, T0, T1, slow);
        a.brImm(GE, T0, 1000, slow);
        a.ld(T1, Asm::VMREG, L.framesCap);
        a.br(GE, T0, T1, slow);
        a.mov(T1, T0);
        a.shl(T1, 3);
        a.ld(T2, Asm::VMREG, L.framesD);
        a.iop(I_ADD, T2, T2, T1);
        a.shl(T1, 2);
        a.iop(I_ADD, T2, T2, T1);                   // the new frame
        a.iopImm(I_ADD, T0, T0, 1);
        a.st(T0, Asm::VMREG, L.framesN);
        const R fp = Asm::ARG[3];                   // free here, and none of the scratch registers on ARM64; on x64 it is moved below
        (void)fp;
        a.imm(T0, (int64_t)(intptr_t)c);
        a.st(T0, T2, 0);
        a.ld32(T0, T2, -24);                        // base of this frame
        a.iopImm(I_ADD, T0, T0, (int32_t)(base / VS));
        a.st32(T0, T2, 16);
        if (to != first) a.iopImm(I_ADD, T0, T0, (int32_t)to - (int32_t)first);
        a.st32(T0, T2, 20);
        a.imm(T0, (init ? 1 : 0) | (binop ? binop << 8 : 0));
        a.st(T0, T2, 24);
        a.imm(T0, 0);
        a.st(T0, T2, 32);
        a.imm(T0, (int64_t)(intptr_t)(fn->code.data() + pc + width(fn->code[pc])));
        a.st(T0, T2, -32);                          // where this function goes on, for error messages
        a.imm(T0, (int64_t)(intptr_t)&F->entry);
        a.ld(T0, T0, 0);
        a.lea(Asm::ARG[0], Asm::SLOTS, base);
        a.mov(Asm::ARG[1], Asm::VMREG);
        a.lea(Asm::ARG[2], Asm::SP, Asm::BUDGET_AT);
        if (init) a.imm(Asm::ARG[3], (int64_t)(intptr_t)&vm.jitOut); else a.lea(Asm::ARG[3], Asm::SLOTS, place(to));
        a.callReg(T0);
        around(false);
        a.brImm(EQ, Asm::RET, 0, done);
        a.brImm(EQ, Asm::RET, (int32_t)THROWN, thrown());
        a.ld(T0, Asm::VMREG, L.framesN);
        a.iopImm(I_SUB, T0, T0, 1);
        a.st(T0, Asm::VMREG, L.framesN);
        Label step1 = a.newLabel();
        a.jmp(step1);
        a.bind(slow);
        around(false);
        a.bind(step1);
        slowCall(init);
        a.bind(done);
    }
    void slowCall(bool init) {
        if (init) {                                 // the object exists already: only its __init__ is left
            helper((const void*)initStep, pc, (int64_t)st.size());
        } else {
            // `a + b` of two variables is one instruction: the interpreter fetches them itself
            const Op o = opOf(fn->code[pc]);
            helper((const void*)step, pc, (int64_t)st.size() - (o == OP_LL_BIN || o == OP_LK_BIN ? 2 : 0));
        }
        a.brImm(NE, Asm::RET, 0, thrown());
    }
    /** The interpreter runs __init__ of the object that lies in the place of the class. */
    static int64_t initStep(VM* vm, int64_t pc, int64_t depth) {
        CallFrame& f = at(*vm, (uint32_t)pc, (uint32_t)depth);
        const int argc = (int)argOf(f.cl->fn->code[(size_t)pc]);
        f.ip++;
        return safely(*vm, [&] {
            const size_t callee = vm->sp - (size_t)argc - 1, n = vm->frames.size();
            ObjClass* c = ((ObjInst*)vm->stack[callee].o())->cls;
            vm->enterClosure((ObjClosure*)c->lookup(vm->s_init)->o(), callee, callee, argc + 1, nullptr, true);
            if (vm->frames.size() > n) vm->execute(n);
            return DONE;
        });
    }
    Kind guessOf(ObjFunc* f) const { return f->jit.p && f->jit.p->ret < K_ANY ? (Kind)f->jit.p->ret : K_ANY; }
    void call(int argc) {
        const size_t callee = st.size() - (size_t)argc - 1;
        const Val c = st[callee];
        if (!c.sampled || !c.sample.isObj() || c.kind != K_OBJ) bail("call");
        Obj* o = c.sample.o();
        if (o->type == OT::Closure && simple(((ObjClosure*)o)->fn, argc)) {
            needCalls();
            if (again) return;
            auto* cl2 = (ObjClosure*)o;
            settle();
            same(callee, o);
            callFn(cl2, callee + 1, callee, false, 0);
            st.resize(callee);
            result(guessOf(cl2->fn), pc + 1);
            return;
        }
        if (o->type == OT::Native && argc == 1 && ((ObjNative*)o)->name == "len" && ((ObjNative*)o)->plain) {
            const Val x = top(0);
            if (x.kind != K_OBJ || !x.sampled || x.sample.o()->type != OT::List) bail("len");
            plain(x.reg, OT::List);
            Val f = top(1);
            const R fr = intReg(f);
            info.keep(o);
            a.imm(Asm::T0, (int64_t)(intptr_t)o);
            a.br(NE, fr, Asm::T0, guard());
            Val r = loaded(K_INT);
            a.ld(r.reg, x.reg, L.listEnd);
            a.ld(Asm::T0, x.reg, L.listData);
            a.iop(I_SUB, r.reg, r.reg, Asm::T0);
            a.sar(r.reg, VSHIFT);
            st.pop_back();
            st.pop_back();
            drop(x);
            drop(f);
            r.sample = Value::num(1);
            r.sampled = true;
            push(r);
            return;
        }
        if (o->type == OT::Class) {
            auto* k = (ObjClass*)o;
            Value* init = k->lookup(vm.s_init);
            if (k->flags || k->meta || !init || !init->isObj() || init->o()->type != OT::Closure || !simple(((ObjClosure*)init->o())->fn, argc + 1)) bail("class");
            needCalls();
            if (again) return;
            settle();
            same(callee, o);
            checkClasses();
            around(true);
            a.mov(Asm::ARG[0], Asm::VMREG);
            a.imm(Asm::ARG[1], (int64_t)(intptr_t)k);
            a.lea(Asm::ARG[2], Asm::SLOTS, place(callee));
            a.call((const void*)create);
            around(false);
            a.brImm(NE, Asm::RET, 0, thrown());
            callFn((ObjClosure*)init->o(), callee, callee, true, 0);
            st.resize(callee);
            result(K_OBJ, pc + 1);
            return;
        }
        bail("call");
    }
    /** The object in this place on the stack is the one that was there when the code was made. */
    void same(size_t i, Obj* o) {
        info.keep(o);
        a.ld(Asm::T0, Asm::SLOTS, place(i));
        a.imm(Asm::T1, (int64_t)Value::obj(o).w);
        a.br(NE, Asm::T0, Asm::T1, guard());
    }
    void invoke(int argc, ObjStr* name) {
        const size_t at = st.size() - (size_t)argc - 1;
        const Val c = st[at];
        if (!c.sampled || !c.sample.isObj() || c.kind != K_OBJ) bail("method");
        Obj* o = c.sample.o();
        if (o->type == OT::List && !o->sub && !((ObjList*)o)->tuple && argc == 1 && name->s == "append") {
            needCalls();
            if (again) return;
            settle();
            const R r = tempR();
            loadBox(K_OBJ, r, Asm::SLOTS, place(at));
            plain(r, OT::List);
            a.br8(NE, r, L.listTuple, 0, guard());
            around(true);
            a.mov(Asm::T0, r);
            a.mov(Asm::ARG[1], Asm::T0);
            a.mov(Asm::ARG[0], Asm::VMREG);
            a.lea(Asm::ARG[2], Asm::SLOTS, place(at + 1));
            a.call((const void*)append);
            around(false);
            freeReg(r);
            a.brImm(EQ, Asm::RET, (int32_t)BAD, exitAt(pc, true));       // not guard(): the call has used the registers, the stack is in memory
            a.brImm(NE, Asm::RET, 0, thrown());
            st.resize(at);
            push(Val());
            return;
        }
        if (o->type != OT::Inst || o->sub) bail("method");
        ObjClass* k = ((ObjInst*)o)->cls;
        Value* m = k->lookup(name);
        if (!m || !m->isObj() || m->o()->type != OT::Closure || name->field || !simple(((ObjClosure*)m->o())->fn, argc + 1)) bail("method");
        needCalls();
        if (again) return;
        settle();
        receiver(at, k);
        a.imm(Asm::T0, (int64_t)(intptr_t)name);
        a.br8(NE, Asm::T0, L.nameField, 0, guard());
        auto* f = (ObjClosure*)m->o();
        callFn(f, at, at, false, 0);
        st.resize(at);
        result(guessOf(f->fn), pc + 2);
    }
    /** The value in this place is a plain object of class k, and no class has changed. */
    void receiver(size_t i, ObjClass* k) {
        info.keep(k);
        const R r = tempR();
        loadBox(K_OBJ, r, Asm::SLOTS, place(i));
        plain(r, OT::Inst);
        a.ld(Asm::T0, r, instCls());
        a.imm(Asm::T1, (int64_t)(intptr_t)k);
        a.br(NE, Asm::T0, Asm::T1, guard());
        a.ld(Asm::T0, r, L.instDict);
        a.brImm(NE, Asm::T0, 0, guard());
        freeReg(r);
        checkClasses();
    }
    /** a + b for two objects of the same class with __add__. */
    bool operatorCall(int op) {
        if (op >= 13 || st.size() < 2) return false;
        const Val &x = st[st.size() - 2], &y = st[st.size() - 1];
        if (x.kind != K_OBJ || y.kind != K_OBJ || !x.sampled || !y.sampled || x.sample.o()->type != OT::Inst || y.sample.o()->type != OT::Inst || x.sample.o()->sub || y.sample.o()->sub) return false;
        ObjClass* k = ((ObjInst*)x.sample.o())->cls;
        if (((ObjInst*)y.sample.o())->cls != k) return false;
        static const char* names[] = {"__add__", "__sub__", "__mul__", "__truediv__", "__floordiv__", "__mod__", "__pow__", "__matmul__", "__and__", "__or__", "__xor__", "__lshift__", "__rshift__"};
        Value* m = k->lookup(vm.str(names[op]));
        if (!m || !m->isObj() || m->o()->type != OT::Closure || !simple(((ObjClosure*)m->o())->fn, 2)) return false;
        needCalls();
        if (again) return true;
        settle();
        const size_t at = st.size() - 2;
        receiver(at, k);
        receiver(at + 1, k);
        auto* f = (ObjClosure*)m->o();
        callFn(f, at, at, false, op + 1);
        // NotImplemented: the other class does not know this operator either, it is the same class
        Label fine = a.newLabel();
        a.ld(Asm::T0, Asm::SLOTS, place(at));
        a.ld(Asm::T1, Asm::VMREG, L.notImpl);
        a.br(NE, Asm::T0, Asm::T1, fine);
        around(true);
        a.mov(Asm::ARG[0], Asm::VMREG);
        a.imm(Asm::ARG[1], op);
        a.lea(Asm::ARG[2], Asm::SLOTS, place(at));
        a.call((const void*)declined);
        around(false);
        a.jmp(thrown());
        a.bind(fine);
        st.resize(at);
        result(guessOf(f->fn), pc + 1);
        return true;
    }

    /** Before the first change of an old container since the last GC, the interpreter has to note it (VM::remembered): a way out that is no
        wrong guess. Nothing may have been changed yet by this instruction. */
    void mayChange(R o, int flag) {
        if (exitChange < 0 || changePc != pc) { exits.push_back({a.newLabel(), pc, before, false, asgBefore}); exitChange = (int)exits.size() - 1; changePc = pc; }
        a.br8(EQ, o, flag, 0, exits[(size_t)exitChange].label);
    }
    int exitChange = -1;
    uint32_t changePc = 0;

    void one() {
        const uint32_t w = fn->code[pc], arg = argOf(w);
        auto constAt = [&](uint32_t k) { return constant(fn->consts[k]); };
        switch (opOf(w)) {
            case OP_CONST: { Val c = constAt(arg); if (c.kind == K_ANY) bail("constant"); push(c); break; }
            case OP_NIL: push(Val()); break;
            case OP_TRUE: case OP_FALSE: push(constant(Value::boolean(opOf(w) == OP_TRUE))); break;
            case OP_POP: { Val v = st.back(); st.pop_back(); drop(v); break; }
            case OP_DUP: copy(0); break;
            case OP_DUP2: copy(1); copy(1); break;
            case OP_PICK: copy(arg); break;
            case OP_SWAP: { if (st.size() < 2) bail("stack"); top(0); top(1); if (st.back().where == Val::Stack) bail("registers"); std::swap(st[st.size() - 1], st[st.size() - 2]); break; }
            case OP_GET_LOCAL: push(getLocal((int)arg)); break;
            case OP_SET_LOCAL: { Val v = pop(); setLocal((int)arg, v); break; }
            case OP_AUG_LOCAL: {
                Val y = pop();
                Val x = getLocal((int)(arg & 0xFFFF));
                if (x.kind == K_OBJ) bail("augmented assignment");
                arith((int)(arg >> 16), x, y);
                Val r = pop();
                setLocal((int)(arg & 0xFFFF), r);
                break;
            }
            case OP_LL_BIN: {
                if (localKind[arg & 255] == K_OBJ && localKind[(arg >> 8) & 255] == K_OBJ) { push(getLocal((int)(arg & 255))); push(getLocal((int)((arg >> 8) & 255))); if (!operatorCall((int)(arg >> 20))) bail("operands"); break; }
                Val x = getLocal((int)(arg & 255)), y = getLocal((int)((arg >> 8) & 255)); arith((int)(arg >> 20), x, y); break; }
            case OP_LK_BIN: { Val x = getLocal((int)(arg & 255)), y = constAt((arg >> 8) & 0xFFF); arith((int)(arg >> 20), x, y); break; }
            case OP_LL_CMP: { Val x = getLocal((int)(arg & 255)), y = getLocal((int)((arg >> 8) & 255)); compare((int)(arg >> 20), x, y, true); break; }
            case OP_LK_CMP: { Val x = getLocal((int)(arg & 255)), y = constAt((arg >> 8) & 0xFFF); compare((int)(arg >> 20), x, y, true); break; }
            case OP_BIN_K: { Val x = pop(); arith((int)(arg & 15), x, constAt(arg >> 4)); break; }
            case OP_CMP_K: { Val x = pop(); compare((int)(arg & 15), x, constAt(arg >> 4), true); break; }
            case OP_BIN: { if (!(arg & 32) && operatorCall((int)(arg & 31))) break; Val y = pop(), x = pop(); arith((int)(arg & 31), x, y); break; }
            case OP_CMP: { Val y = pop(), x = pop(); compare((int)arg, x, y, true); break; }
            case OP_NEG: {
                Val x = narrow(pop(), K_INT), r;
                r.where = Val::Reg;
                if (x.kind == K_FLT) { fltReg(x); r.kind = K_FLT; r.reg = tempF(); a.fneg(r.reg, x.reg); }
                else if (x.kind == K_INT) { intReg(x); r.kind = K_INT; r.reg = tempR(); a.neg(r.reg, x.reg); }
                else bail("negation");
                drop(x);
                push(r);
                break;
            }
            case OP_NOT: {
                Val x = narrow(pop(), K_BOOL), r;
                r.kind = K_BOOL;
                if (x.kind == K_NIL) r.i = 1;
                else if (x.kind == K_BOOL || x.kind == K_INT) {
                    intReg(x);
                    r.where = Val::Reg;
                    r.reg = tempR();
                    Val z;
                    z.kind = K_INT;
                    intReg(z);
                    a.iset(EQ, x.reg, z.reg, r.reg);
                    drop(z);
                } else bail("not");
                drop(x);
                push(r);
                break;
            }
            case OP_REVERSE: {
                if (st.size() < arg) bail("stack");
                for (uint32_t i = 0; i < arg; i++) top(i);          // off their places in memory, which now belong to others
                for (uint32_t i = 0; i < arg; i++) if (st[st.size() - 1 - i].where == Val::Stack) bail("registers");      // one went back to make room
                std::reverse(st.end() - arg, st.end());
                break;
            }
            case OP_JUMP: jumpTo(arg); break;
            case OP_CALL: call((int)arg); break;
            case OP_INVOKE: invoke((int)arg, (ObjStr*)fn->consts[fn->code[pc + 1]].o()); pc++; break;
            case OP_RETURN: {
                if (!isFn) { settle(); a.jmp(exitAt(pc, false)); dead = true; break; }
                Val v = pop();
                if (v.where == Val::Const && v.kind == K_OBJ) bail("constant");
                const R out = tempR();
                a.ld(out, Asm::SP, Asm::SAVE_AT + 32);
                store(v, out, 0);
                a.ld(Asm::T0, Asm::VMREG, L.framesN);
                a.iopImm(I_SUB, Asm::T0, Asm::T0, 1);
                a.st(Asm::T0, Asm::VMREG, L.framesN);
                a.imm(Asm::RET, 0);
                a.epilogue();
                freeReg(out);
                drop(v);
                dead = true;
                break;
            }
            case OP_JUMP_IF_FALSE: {
                Val v = narrow(pop(), K_BOOL);
                if (v.kind == K_OBJ) bail("truth");
                drop(v);
                settle();
                branch(v, false, target(arg));
                break;
            }
            case OP_JUMP_IF_FALSE_KEEP: case OP_JUMP_IF_TRUE_KEEP: {
                Val v = top(0);
                if (v.kind == K_ANY || v.kind == K_OBJ) bail("truth");
                const bool own = v.where == Val::Reg && v.kind != K_NIL;
                settle();                           // v keeps its register until the branch is made
                (void)own;
                branch(v, opOf(w) == OP_JUMP_IF_TRUE_KEEP, target(arg));
                break;
            }
            case OP_FOR_LOCAL: rangeNext(arg & 0xFFF, fn->code[pc + 1], (int)(arg >> 12)); pc++; break;
            case OP_FOR_ITER: rangeNext(arg, fn->code[pc + 1], -1); pc++; break;
            case OP_GET_GLOBAL: {
                const Value now = global(arg, false);
                const R at = tempR();
                a.mov(at, Asm::T0);
                Val v = load(at, gOff, &now, true);
                freeReg(at);
                push(v);
                break;
            }
            case OP_SET_GLOBAL: { a.imm(Asm::T0, (int64_t)(intptr_t)(Obj*)G); mayChange(Asm::T0, L.dictChanged); global(arg, true); const R at = tempR(); a.mov(at, Asm::T0); Val v = pop(); store(v, at, gOff); drop(v); freeReg(at); break; }
            case OP_GET_ATTR: { Val o = pop(); getAttr(o, (ObjStr*)fn->consts[arg].o()); break; }
            case OP_LOCAL_ATTR: { Val o = getLocal((int)(arg & 0xFF), false); getAttr(o, (ObjStr*)fn->consts[arg >> 8].o()); break; }
            case OP_SET_ATTR: {
                Val v = pop(), o = narrow(pop(), K_OBJ);
                if (o.kind != K_OBJ || !o.sampled || !o.sample.isObj() || o.sample.o()->type != OT::Inst) bail("attribute");
                ObjClass* c = ((ObjInst*)o.sample.o())->cls;
                if (c->anyProp() || c->slotted) bail("attribute");
                info.keep(c);
                // a class cannot get a property or slots while this code runs, but the object may have another class
                const R obj = intReg(o);
                auto* name = (ObjStr*)fn->consts[arg].o();
                auto& fl = ((ObjInst*)o.sample.o())->fields;
                const size_t i = o.sample.o()->sub || fl.dict ? SIZE_MAX : fl.index(name);
                if (i >= fl.size() || i > 1000 || name->s[0] == '_') bail("attribute");
                plain(obj, OT::Inst);
                a.ld(Asm::T1, obj, instCls());
                a.imm(KEY, (int64_t)(intptr_t)c);
                a.br(NE, Asm::T1, KEY, guard());
                checkClasses();
                mayChange(obj, L.instChanged);
                const R entry = tempR();
                const int64_t off = (int64_t)i * (int64_t)sizeof(FieldMap::Entry) + 8;
                a.ld(entry, obj, L.instItems);
                a.ld32(Asm::T1, obj, L.instN);
                Label there = a.newLabel(), ready = a.newLabel();
                a.brImm(GT, Asm::T1, (int32_t)i, there);
                // a new object gets its fields in the same order as the ones before it: append. Not when the name is there already.
                if (i >= 8) a.jmp(guard());
                else {
                    a.brImm(NE, Asm::T1, (int32_t)i, guard());
                    a.ld(Asm::T0, obj, L.instDict);
                    a.brImm(NE, Asm::T0, 0, guard());
                    a.ld32(Asm::T0, obj, L.instCap);
                    a.brImm(LE, Asm::T0, (int32_t)i, guard());
                    a.imm(KEY, (int64_t)(intptr_t)name);
                    for (size_t k = 0; k < i; k++) { a.ld(Asm::T0, entry, (int64_t)(k * sizeof(FieldMap::Entry))); a.br(EQ, Asm::T0, KEY, guard()); }
                    a.st(KEY, entry, off - 8);
                    a.imm(Asm::T0, (int64_t)i + 1);
                    a.st32(Asm::T0, obj, L.instN);
                    name->field = true;
                    a.jmp(ready);
                }
                a.bind(there);
                a.imm(KEY, (int64_t)(intptr_t)name);
                a.ld(Asm::T1, entry, off - 8);
                a.br(NE, Asm::T1, KEY, guard());
                a.bind(ready);
                store(v, entry, off);
                freeReg(entry);
                drop(o);
                drop(v);
                break;
            }
            case OP_GET_INDEX: {
                Val i = narrow(pop(), K_INT), o = narrow(pop(), K_OBJ);
                Value now;
                element(o, i, now, false);
                const R at = lastElem;
                freeR &= ~(1u << find(pool, at));
                Val v = load(at, 0, now.isUnset() ? nullptr : &now);
                freeReg(at);
                drop(i);
                drop(o);
                push(v);
                break;
            }
            case OP_SET_INDEX: {
                Val v, i, o;
                if (arg == 0) { v = pop(); i = pop(); o = pop(); } else { i = pop(); o = pop(); v = pop(); }
                i = narrow(i, K_INT);
                o = narrow(o, K_OBJ);
                Value now;
                element(o, i, now, true);
                const R at = lastElem;
                freeR &= ~(1u << find(pool, at));
                store(v, at, 0);
                freeReg(at);
                drop(v); drop(i); drop(o);
                break;
            }
            default: bail("instruction");
        }
    }
    int instCls() const { static const int at = [] { ObjInst in(nullptr); return Layout::at((Obj*)&in, &in.cls); }(); return at; }
    void copy(size_t d) {
        Val v = top(d);
        if (v.where == Val::Reg && v.kind != K_NIL) {
            const bool f = v.inF();
            const int r = f ? tempF() : tempR();
            if (f) a.fmov(r, v.reg); else a.mov(r, v.reg);
            v.reg = r;
        }
        push(v);
    }

    // ---- the whole loop
    void scan() {
        // variables, how often they are used (inner loops count more), and the kinds they have now
        weight.assign(last - head + 1, 1);
        for (uint32_t p = head; p <= last; p++) {
            const uint32_t w = fn->code[p];
            if (opOf(w) == OP_JUMP && argOf(w) <= p && argOf(w) >= head) for (uint32_t q = argOf(w); q <= p; q++) weight[q - head] = std::min(weight[q - head] * 8, 4096);
            p += width(w) - 1;
        }
        // variables that functions inside this one share live in memory
        for (uint32_t p = 0; p < fn->code.size(); p++) {
            const uint32_t w = fn->code[p];
            if (opOf(w) == OP_CLOSURE) for (auto& u : ((ObjFunc*)fn->consts[argOf(w) & 0xFFFF].o())->upvals) if (u.local) { if (isFn) throw Bail{"shared variables", OP_CLOSURE}; captured.push_back(u.index); }
            p += width(w) - 1;
        }
        for (uint32_t p = head; p <= last; p++) {
            const uint32_t w = fn->code[p], arg = argOf(w);
            const int k = weight[p - head];
            auto use = [&](uint32_t l) { if (l >= (uint32_t)fn->nlocals) throw Bail{"local", (int)opOf(w)}; localUse[l] += k; localKind[l] = kindOf(slots[l]); if (localKind[l] == K_ANY && isFn) localKind[l] = 255; if (std::find(captured.begin(), captured.end(), l) != captured.end()) localKind[l] = K_ANY; };
            switch (opOf(w)) {
                case OP_GET_LOCAL: case OP_SET_LOCAL: use(arg); break;
                case OP_AUG_LOCAL: use(arg & 0xFFFF); break;
                case OP_LL_BIN: case OP_LL_CMP: use(arg & 255); use((arg >> 8) & 255); break;
                case OP_LK_BIN: case OP_LK_CMP: case OP_LOCAL_ATTR: use(arg & 255); break;
                case OP_FOR_LOCAL: use(arg >> 12); break;
                default: break;
            }
            p += width(w) - 1;
        }
    }
    std::vector<uint32_t> captured;
    static uint32_t width(uint32_t w) { const Op o = opOf(w); return o == OP_FOR_LOCAL || o == OP_FOR_ITER || o == OP_INVOKE || o == OP_CALL_KW ? 2 : 1; }
    /** The code before the loop: checks the kinds of the variables and loads them. */
    void entry() {
        if (isFn) a.compact();
        a.prologue();
        Label bad = a.newLabel();
        if (isFn) {
            // two ways in: from the interpreter, which carries on after an exit; and from machine code, which wants the function finished
            Label both = a.newLabel();
            a.stImm(0, Asm::SP, Asm::SAVE_AT + 24);
            a.st(Asm::ARG[3], Asm::SP, Asm::SAVE_AT + 32);
            a.jmp(both);
            nativeEntry = a.size();
            a.prologue();
            a.stImm(1, Asm::SP, Asm::SAVE_AT + 24);
            a.st(Asm::ARG[3], Asm::SP, Asm::SAVE_AT + 32);
            if (fn->fastArgc < fn->nlocals) a.imm(Asm::T0, (int64_t)Value::UNSET_W);
            for (int l = fn->fastArgc; l < fn->nlocals; l++) a.st(Asm::T0, Asm::SLOTS, (int64_t)l * VS);
            a.bind(both);
        }
        for (int l = 0; l < fn->nlocals; l++) {
            const uint8_t k = localKind[(size_t)l];
            if (!localUse[(size_t)l] || k >= K_ANY || !asg[(size_t)l]) continue;
            const int64_t o = (int64_t)l * VS;
            checkBox((Kind)k, localReg[(size_t)l], o, bad);
        }
        if (usesClasses) { a.ld32(Asm::T0, Asm::VMREG, L.classVer); a.imm(Asm::T1, (int64_t)vm.classVer); a.br(NE, Asm::T0, Asm::T1, bad); }
        if (usesShadow) { a.imm(Asm::T0, (int64_t)(intptr_t)(Obj*)G); a.ld32(Asm::T0, Asm::T0, L.dictVer); a.imm(Asm::T1, (int64_t)G->ver); a.br(NE, Asm::T0, Asm::T1, bad); }
        Label go = a.newLabel();
        a.jmp(go);
        a.bind(bad);
        a.imm(Asm::RET, -1);
        a.epilogue();
        a.bind(go);
        if (isFn) { const Label out = exitAt(0, false); a.charge(8 + (int)fn->code.size() / 2, out); }
    }
    size_t nativeEntry = 0;
    void leave(const Exit& x) {
        a.bind(x.label);
        for (size_t i = 0; i < x.st.size(); i++) store(x.st[i], Asm::SLOTS, place(i));
        for (int l = 0; l < fn->nlocals; l++) if (localReg[(size_t)l] >= 0 && x.asg[(size_t)l]) {
            Val v;
            v.where = Val::Local;
            v.kind = (Kind)localKind[(size_t)l];
            v.reg = localReg[(size_t)l];
            store(v, Asm::SLOTS, (int64_t)l * VS);
        }
        if (x.thrown) { a.imm(Asm::RET, THROWN); a.epilogue(); return; }
        a.imm(Asm::RET, (int64_t)x.pc | (int64_t)x.st.size() << 32 | (int64_t)x.guard << 48 | (int64_t)1 << 49);        // bit 49: never the same as DONE
        if (isFn) a.jmp(tail); else a.epilogue();
    }
    Label tail;
    void ending() {
        if (!isFn) return;
        a.bind(tail);
        Label out = a.newLabel();
        a.br8(EQ, Asm::SP, Asm::SAVE_AT + 24, 0, out);
        a.mov(Asm::ARG[1], Asm::RET);
        a.mov(Asm::ARG[0], Asm::VMREG);
        a.call((const void*)resume);
        a.bind(out);
        a.epilogue();
    }
    /** Is this instruction only reached under a condition? Then what cannot be compiled there may become an exit. */
    bool conditional() const {
        for (uint32_t p = pc + 1; p <= last; p++) if (merges[p - head].seen) return true;
        return false;
    }
    void instruction() {
        const size_t code = a.code.size(), fixes = a.fixes.size(), nexits = exits.size();
        const auto sst = st;
        const auto sasg = asg;
        const uint32_t r = freeR, f = freeF, spc = pc;
        const int64_t w = weight[pc - head];
        met = false;
        auto back = [&] {
            a.code.resize(code);
            a.fixes.resize(fixes);
            exits.resize(nexits);
            st = sst;
            asg = sasg;
            freeR = r; freeF = f; lateR = lateF = 0;
            pc = spc;
            exitNow = exitChange = -1;
        };
        try { one(); fast += w; return; } catch (Bail& b) { if (met) throw; back(); why = b; }
        try { byInterpreter(); slow += w; return; } catch (Bail&) { if (met) throw; back(); }
        if (!conditional()) throw why;
        a.jmp(exitAt(pc, true));
        dead = true;
    }
    Bail why{"", 0};
    bool run() {
        scan();
        for (int round = 0; round < 40; round++) {
            a = Asm();
            st.clear();
            exits.clear();
            before.clear();
            exitNow = exitChange = -1;
            lateR = lateF = 0;
            merges.assign(last - head + 2, Merge());
            for (auto& m : merges) m.label = a.newLabel();
            again = dead = false;
            fast = slow = 0;
            tail = a.newLabel();
            for (int l = 0; l < fn->nlocals; l++) asg[(size_t)l] = !isFn || l < fn->fastArgc;
            bindLocals();
            entry();
            merges[0].seen = true;
            merges[0].asg = asg;
            for (pc = head; pc <= last; pc++) {
                Merge& m = merges[pc - head];
                if (m.seen) {
                    if (!dead) { settle(); if (pc != head) meet(pc); }
                    for (auto& v : st) drop(v);
                    st.clear();
                    for (size_t i = 0; i < m.kinds.size(); i++) {
                        Val v;
                        v.kind = m.kinds[i];
                        v.where = Val::Stack;
                        v.i = place(i);
                        v.sample = m.samples[i];
                        v.sampled = m.sampled[i];
                        st.push_back(v);
                    }
                    dead = false;
                    asg = m.asg;
                    a.bind(m.label);
                } else if (dead) {
                    // a loop further inside is entered from above, so nothing jumps here first
                    pc += width(fn->code[pc]) - 1;
                    continue;
                } else if (isHead(pc)) { settle(); m.seen = true; m.asg = asg; for (auto& v : st) { m.kinds.push_back(v.kind); m.samples.push_back(v.sample); m.sampled.push_back(v.sampled); } a.bind(m.label); }
                for (auto& v : st) if (v.where == Val::Reg && v.kind == K_NIL) v.where = Val::Const;
                release();
                before = st;
                exitNow = -1;
                asgBefore = asg;
                instruction();
                if (again) break;
            }
            if (again) continue;
            if (!dead) bail("end");
            if (slow * 2 > fast) { why = {"mostly work for the interpreter", 0}; throw why; }
            for (size_t i = 0; i < exits.size(); i++) leave(exits[i]);
            ending();
            return a.finish();
        }
        return false;
    }
    bool isHead(uint32_t at) const {
        for (uint32_t p = at; p <= last; p += width(fn->code[p])) if (opOf(fn->code[p]) == OP_JUMP && argOf(fn->code[p]) == at) return true;
        return false;
    }
};

/** Memory for code: written first, then made executable, never both at once. */
void* codeMemory(const void* data, size_t n, size_t& mapped) {
#ifdef _WIN32
    mapped = (n + 4095) & ~(size_t)4095;
    void* p = VirtualAlloc(nullptr, mapped, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!p) return nullptr;
    std::memcpy(p, data, n);
    DWORD old;
    if (!VirtualProtect(p, mapped, PAGE_EXECUTE_READ, &old)) { VirtualFree(p, 0, MEM_RELEASE); return nullptr; }
    FlushInstructionCache(GetCurrentProcess(), p, n);
#else
    const size_t page = (size_t)sysconf(_SC_PAGESIZE);
    mapped = (n + page - 1) & ~(page - 1);
    void* p = mmap(nullptr, mapped, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return nullptr;
    std::memcpy(p, data, n);
    if (mprotect(p, mapped, PROT_READ | PROT_EXEC)) { munmap(p, mapped); return nullptr; }
    __builtin___clear_cache((char*)p, (char*)p + n);
#endif
    return p;
}
void freeCode(void* p, size_t n) {
#ifdef _WIN32
    (void)n;
    VirtualFree(p, 0, MEM_RELEASE);
#else
    munmap(p, n);
#endif
}
const uint32_t hot = [] { const char* e = std::getenv("VX_JIT_HOT"); return e ? (uint32_t)std::max(1, std::atoi(e)) : HEAT; }();      // tests compile at once
const bool TRACE = std::getenv("VX_JIT_TRACE") != nullptr;

}  // namespace

}  // namespace jit
JitPtr::~JitPtr() { delete p; }
namespace jit {
Info::~Info() { for (auto& l : loops) if (l.code) freeCode((void*)l.code, l.mapped); if (whole.code) freeCode((void*)whole.code, whole.mapped); for (auto& o : old) freeCode(o.first, o.second); }

/** The guesses were bad: later once more, with other values; after a few times not again. */
static void retry(ObjFunc* fn, Loop& l) {
    if (!l.code) return;
    fn->jit.p->old.push_back({(void*)l.code, l.mapped});
    l.code = nullptr;
    l.guards = l.count = 0;
    l.rounds = 0;
    l.state = ++l.tries > 5 ? Loop::Off : Loop::Cold;
    const bool whole = &l == &fn->jit.p->whole;
    if (whole) { fn->entry = nullptr; fn->calls = 0; if (l.state == Loop::Off) fn->callOff = true; }
    else if (l.state == Loop::Off) fn->loopOff[l.head] = 1;
}
static const Layout& layoutOf(VM& vm) { static const Layout l(vm); return l; }
static Info& infoOf(ObjFunc* fn) { if (!fn->jit.p) { fn->jit.p = new Info(); fn->loopOff.assign(fn->code.size(), 0); } return *fn->jit.p; }
static bool make(Compiler& c, Loop& l, const char* what) {
    ObjFunc* fn = c.fn;
    static long most = std::getenv("VX_JIT_MAX") ? std::atol(std::getenv("VX_JIT_MAX")) : -1;      // to find the piece of code that goes wrong
    try {
        if (most >= 0 && --most < 0) { most = 0; throw Bail{"limit", 0}; }
        if (c.last - c.head > 20000 || !c.run()) throw Bail{"size", 0};
        size_t mapped = 0;
        void* code = codeMemory(c.a.data(), c.a.size(), mapped);
        if (!code) throw Bail{"memory", 0};
        l.code = (Code)code;
        l.mapped = mapped;
        l.state = Loop::Ready;
        l.rounds = l.guards = 0;
        if (TRACE) {
            fprintf(stderr, "jit: %s:%d %s %s at %u, %u instructions, %zu bytes, work %lld here, %lld by the interpreter\n", fn->file.c_str(), fn->lines[c.head], fn->name.c_str(), what, c.head, c.last - c.head + 1, c.a.size(), (long long)c.fast, (long long)c.slow);
            if (const char* d = std::getenv("VX_JIT_DUMP")) if (FILE* o = fopen(d, "wb")) { fwrite(c.a.data(), 1, c.a.size(), o); fclose(o); }
        }
        return true;
    } catch (Bail& b) {
        if (TRACE) fprintf(stderr, "jit: %s:%d %s %s at %u left to the interpreter: %s (instruction %d, line %d)\n", fn->file.c_str(), fn->lines[c.head], fn->name.c_str(), what, c.head, b.why, b.op, fn->lines[c.pc < fn->lines.size() ? c.pc : c.head]);
        l.state = Loop::Off;
        return false;
    }
}
[[noreturn]] static void raise(VM& vm) { std::exception_ptr e; std::swap(e, vm.jitError); std::rethrow_exception(e); }
constexpr int64_t SLICE = 40000;                            // instructions until the interpreter looks at signals, threads and the budget

void function(VM& vm, CallFrame& f, Value result) {
    ObjFunc* fn = f.cl->fn;
    const Layout& layout = layoutOf(vm);
    Info& info = infoOf(fn);
    if (!layout.good || f.gen || !Compiler::simple(fn, fn->fastArgc) || fn->code.size() > 4000) { fn->callOff = true; return; }
    info.ret = f.init ? 255 : kindOf(result);
    Compiler c(vm, layout, f.cl, &vm.stack[f.base], fn->globals ? fn->globals : vm.globals, 0, (uint32_t)fn->code.size() - 1, info);
    c.isFn = true;
    if (make(c, info.whole, "function")) fn->entry = (char*)info.whole.code + c.nativeEntry;
    else fn->callOff = true;
}

bool enter(VM& vm, CallFrame& f) {
    ObjFunc* fn = f.cl->fn;
    Info& info = *fn->jit.p;
    Loop& l = info.whole;
    int64_t left = SLICE;
    const size_t base = f.base, ret = f.ret;
    const bool init = f.init;
    const int64_t r = (int64_t)l.code(&vm.stack[base], &vm, &left, init ? &vm.jitOut : &vm.stack[ret]);
    if (r == THROWN) raise(vm);
    if (r == DONE) {
        if (init) vm.stack[ret] = vm.stack[base];
        vm.sp = ret + 1;
        vm.budget(SLICE - left);
        return true;
    }
    if (l.guards > 60) { retry(fn, l); if (r == BAD) return false; }
    else if (r == BAD) { l.guards++; return false; }
    const uint32_t pc = (uint32_t)r;
    if (r >> 48 & 1) { info.miss(pc); l.guards++; }
    vm.sp = base + (size_t)fn->nlocals + ((size_t)(r >> 32) & 0xFFFF);
    vm.frames.back().ip = fn->code.data() + pc;             // not f: the frames may have moved
    vm.budget(SLICE - left);
    return false;
}

bool available() { return true; }
uint32_t heatLimit() { return hot; }

/** Called at a jump back to `to`. Gives the instruction to go on with, or nullptr: nothing was done. */
const uint32_t* loop(VM& vm, CallFrame& f, const uint32_t* from, const uint32_t* to, ObjDict* G) {
    const Layout& layout = layoutOf(vm);
    ObjFunc* fn = f.cl->fn;
    Info& info = infoOf(fn);
    const uint32_t head = (uint32_t)(to - fn->code.data());
    Loop* l = nullptr;
    for (auto& x : info.loops) if (x.head == head) { l = &x; break; }
    if (!l) { info.loops.push_back({head}); l = &info.loops.back(); }
    if (l->state == Loop::Off) return nullptr;
    if (l->state == Loop::Cold) {
        if (++l->count < hot * 2) return nullptr;
        l->count = 0;
        if (!layout.good || f.gen || vm.sp != f.base + (size_t)fn->nlocals) { l->state = Loop::Off; fn->loopOff[head] = 1; return nullptr; }
        uint32_t last = (uint32_t)(from - fn->code.data());
        for (uint32_t p = 0; p < fn->code.size(); p++) {
            if (opOf(fn->code[p]) == OP_JUMP && argOf(fn->code[p]) == head && p > last) last = p;
            p += Compiler::width(fn->code[p]) - 1;
        }
        Compiler c(vm, layout, f.cl, &vm.stack[f.base], G, head, last, info);
        if (!make(c, *l, "loop")) { fn->loopOff[head] = 1; return nullptr; }
    }
    int64_t left = SLICE;
    const size_t base = f.base;
    const int64_t r = (int64_t)l->code(&vm.stack[base], &vm, &left, nullptr);
    if (r == THROWN) raise(vm);
    const int64_t used = SLICE - left;
    if (r == BAD) {                                          // the variables have other types now
        if (++l->guards > 20) retry(fn, *l);
        return nullptr;
    }
    const uint32_t pc = (uint32_t)r;
    vm.sp = base + (size_t)fn->nlocals + ((size_t)(r >> 32) & 0xFFFF);
    if (r >> 48 & 1) {
        // a wrong guess: remember where
        l->rounds += used;
        info.miss(pc);
        if (++l->guards > 40 && l->rounds < (int64_t)l->guards * 2000) retry(fn, *l);
    }
    vm.frames.back().ip = fn->code.data() + pc;             // not f: the frames may have moved
    vm.budget(used);
    return fn->code.data() + pc;
}

}  // namespace jit
}  // namespace vx
#else
namespace vx {
JitPtr::~JitPtr() { delete p; }
namespace jit {
Info::~Info() {}
bool available() { return false; }
uint32_t heatLimit() { return HEAT; }
bool enter(VM&, CallFrame&) { return false; }
void function(VM&, CallFrame&, Value) {}
const uint32_t* loop(VM&, CallFrame&, const uint32_t*, const uint32_t*, ObjDict*) { return nullptr; }
}  // namespace jit
}  // namespace vx
#endif
