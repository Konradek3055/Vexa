// Machine code for the JIT (jit.cpp): one small set of operations, written for x64 and for ARM64. No other file knows instructions.
// R = general register, F = floating point register (64-bit double, or 16 bytes when a whole Value is moved).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#if (defined(__x86_64__) || defined(_M_X64)) && !defined(VX_NO_JIT)
#define VX_JIT_X64 1
#elif (defined(__aarch64__) || defined(_M_ARM64)) && !defined(VX_NO_JIT) && !defined(__APPLE__)
#define VX_JIT_A64 1
#endif

#if defined(VX_JIT_X64) || defined(VX_JIT_A64)
#define VX_JIT 1

namespace vx::jit {

using R = int;
using F = int;
struct Label { int id = -1; };
enum Cond : uint8_t { LT, GT, LE, GE, EQ, NE };           // the order of CmpOp
enum IOp : uint8_t { I_ADD, I_SUB, I_AND, I_OR, I_XOR };
enum FOp : uint8_t { F_ADD, F_SUB, F_MUL, F_DIV };
inline Cond inverse(Cond c) { constexpr Cond t[] = {GE, LE, GT, LT, NE, EQ}; return t[c]; }

class AsmBase {
public:
    std::vector<int64_t> labels;                          // position, or -1
    Label newLabel() { labels.push_back(-1); return {(int)labels.size() - 1}; }
    bool bound(Label l) const { return labels[(size_t)l.id] >= 0; }
};

#ifdef VX_JIT_X64
/** x64. Scratch registers of the operations themselves: rax, rcx, rdx, xmm0, xmm1. */
class Asm : public AsmBase {
public:
    std::vector<uint8_t> code;
    struct Fix { size_t at; int label; };
    std::vector<Fix> fixes;
    static constexpr R RAX = 0, RCX = 1, RDX = 2, RBX = 3, RSP = 4, RBP = 5, RSI = 6, RDI = 7, R14 = 14, R15 = 15;
    static constexpr R SLOTS = RBX, VMREG = R15, KREG = R14, SP = RSP, T0 = RAX, T1 = RCX, T2 = RDX, RET = RAX;
    static constexpr F FT0 = 0, FT1 = 1;
    static constexpr R POOL[] = {12, 13, RBP, RSI, RDI, 8, 9, 10, 11};      // the first KEPT survive a call of C++
    static constexpr int KEPT = 3;
    static constexpr F FPOOL[] = {8, 9, 10, 11, 12, 13, 14, 15, 7, 6, 5, 4, 3, 2};
    static constexpr int NPOOL = 9, NFPOOL = 14;
#ifdef _WIN32
    static constexpr R ARG[] = {1, 2, 8, 9};
    static constexpr int SHADOW = 32;
    static bool kept(R r) { return r == 12 || r == 13 || r == RBP || r == RSI || r == RDI; }      // a C function keeps them
    static bool keptF(F f) { return f >= 6; }
#else
    static constexpr R ARG[] = {RDI, RSI, RDX, RCX};
    static constexpr int SHADOW = 0;
    static bool kept(R r) { return r == 12 || r == 13 || r == RBP; }
    static bool keptF(F) { return false; }
#endif
    static constexpr int BIG = 16 * 24 + 40, LITTLE = 168;   // own data at [SP + SHADOW…]; keeps the stack aligned after the pushes
#ifdef _WIN32
    int FRAME = BIG;
    void compact() {}
    int room() const { return FRAME - 168; }
#else
    int FRAME = BIG;
    void compact() { FRAME = LITTLE; }                        // functions: many of them may be active at once
    int room() const { return FRAME; }
#endif
    void b(int x) { code.push_back((uint8_t)x); }
    void d32(int64_t x) { for (int i = 0; i < 4; i++) b((int)(x >> (8 * i)) & 255); }
    void d64(uint64_t x) { for (int i = 0; i < 8; i++) b((int)(x >> (8 * i)) & 255); }
    void rex(bool w, int reg, int rm, bool force = false) { int r = 0x40 | (w << 3) | ((reg >> 3) << 2) | (rm >> 3); if (r != 0x40 || force) b(r); }
    void modMem(int reg, R base, int64_t disp) {
        const bool one = disp >= -128 && disp < 128;
        b((one ? 0x40 : 0x80) | ((reg & 7) << 3) | (base & 7));
        if ((base & 7) == 4) b(0x24);
        if (one) b((int)disp & 255); else d32(disp);
    }
    void modReg(int reg, int rm) { b(0xC0 | ((reg & 7) << 3) | (rm & 7)); }
    // moves
    void mov(R d, R s) { if (d == s) return; rex(true, s, d); b(0x89); modReg(s, d); }
    void imm(R d, int64_t v) {
        if (v == 0) { rex(false, d, d); b(0x31); modReg(d, d); }
        else if (v > 0 && v <= 0xFFFFFFFFll) { rex(false, 0, d); b(0xB8 | (d & 7)); d32(v); }
        else if (v == (int32_t)v) { rex(true, 0, d); b(0xC7); modReg(0, d); d32(v); }
        else { rex(true, 0, d); b(0xB8 | (d & 7)); d64((uint64_t)v); }
    }
    void ld(R d, R m, int64_t o) { rex(true, d, m); b(0x8B); modMem(d, m, o); }
    void ld32(R d, R m, int64_t o) { rex(false, d, m); b(0x8B); modMem(d, m, o); }
    void ld16(R d, R m, int64_t o) { rex(false, d, m); b(0x0F); b(0xB7); modMem(d, m, o); }
    void ld8(R d, R m, int64_t o) { rex(false, d, m); b(0x0F); b(0xB6); modMem(d, m, o); }
    void st(R s, R m, int64_t o) { rex(true, s, m); b(0x89); modMem(s, m, o); }
    void st32(R s, R m, int64_t o) { rex(false, s, m); b(0x89); modMem(s, m, o); }
    void st8(R s, R m, int64_t o) { rex(false, s, m, true); b(0x88); modMem(s, m, o); }
    void stImm(int32_t v, R m, int64_t o) { rex(true, 0, m); b(0xC7); modMem(0, m, o); d32(v); }          // 8 bytes, sign extended
    void incMem(R m, int64_t o, int32_t by = 1) { rex(true, 0, m); b(0x81); modMem(0, m, o); d32(by); }
    void elem(R d, R basePtr, R index, int shift) {         // d = base + (index << shift); d differs from base
        mov(d, index);
        shl(d, shift);
        iop(I_ADD, d, d, basePtr);
    }
    // floating point
    void sse(int pre, int op, int reg, int rm) { if (pre) b(pre); rex(false, reg, rm); b(0x0F); b(op); modReg(reg, rm); }
    void sseM(int pre, int op, int reg, R m, int64_t o) { if (pre) b(pre); rex(false, reg, m); b(0x0F); b(op); modMem(reg, m, o); }
    void fmov(F d, F s) { if (d != s) sse(0, 0x28, d, s); }
    void fld(F d, R m, int64_t o) { sseM(0xF2, 0x10, d, m, o); }
    void fst(F s, R m, int64_t o) { sseM(0xF2, 0x11, s, m, o); }
    void qld(F d, R m, int64_t o) { sseM(0, 0x10, d, m, o); }
    void qst(F s, R m, int64_t o) { sseM(0, 0x11, s, m, o); }
    void fromBits(F d, R s) { b(0x66); rex(true, d, s); b(0x0F); b(0x6E); modReg(d, s); }
    void low(R d, F s) { b(0x66); rex(true, s, d); b(0x0F); b(0x7E); modReg(s, d); }                      // first 8 bytes of a Value
    void high(R d, F s) { sse(0, 0x28, FT1, s); sse(0, 0x12, FT1, s); low(d, FT1); }                      // … the last 8 (movhlps)
    void i2f(F d, R s) { sse(0, 0x57, d, d); b(0xF2); rex(true, d, s); b(0x0F); b(0x2A); modReg(d, s); }
    void f2i(R d, F s) { b(0xF2); rex(true, d, s); b(0x0F); b(0x2C); modReg(d, s); }
    void fop(FOp op, F d, F a, F c) {
        constexpr int o[] = {0x58, 0x5C, 0x59, 0x5E};
        if (d == c && d != a) { if (op == F_ADD || op == F_MUL) std::swap(a, c); else { fmov(FT1, c); c = FT1; } }
        fmov(d, a);
        sse(0xF2, o[op], d, c);
    }
    void fneg(F d, F s) { imm(T0, INT64_MIN); fromBits(FT1, T0); if (d != s) fmov(d, s); sse(0x66, 0x57, d, FT1); }
    void fsqrt(F d, F s) { sse(0xF2, 0x51, d, s); }
    // integers
    void iop(IOp op, R d, R a, R c) {
        constexpr int o[] = {0x01, 0x29, 0x21, 0x09, 0x31};
        if (d == c && d != a) { if (op != I_SUB) std::swap(a, c); else { mov(T0, a); a = T0; rex(true, c, a); b(0x29); modReg(c, a); mov(d, T0); return; } }
        mov(d, a);
        rex(true, c, d); b(o[op]); modReg(c, d);
    }
    void iopImm(IOp op, R d, R a, int32_t v) {
        constexpr int o[] = {0, 5, 4, 1, 6};
        if (op == I_ADD && d != a) { rex(true, d, a); b(0x8D); modMem(d, a, v); return; }
        mov(d, a);
        rex(true, 0, d); b(0x81); modReg(o[op], d); d32(v);
    }
    void shl(R d, int n) { rex(true, 0, d); b(0xC1); modReg(4, d); b(n); }
    void sar(R d, int n) { rex(true, 0, d); b(0xC1); modReg(7, d); b(n); }
    void neg(R d, R a) { mov(d, a); rex(true, 0, d); b(0xF7); modReg(3, d); }
    void lnot(R d, R a) { mov(d, a); rex(true, 0, d); b(0xF7); modReg(2, d); }
    void mul(R d, R a, R c, Label overflow) {
        if (d == c) std::swap(a, c);
        mov(d, a);
        rex(true, d, c); b(0x0F); b(0xAF); modReg(d, c);
        jump(0x80, overflow);
    }
    /** Floor division as in Python; the divisor is not 0 and the quotient fits. `d` gets the quotient or the remainder. */
    void divmod(R d, R a, R c, bool rem) {
        // both below 2^32: the short division is several times faster
        Label slow = newLabel(), done = newLabel();
        mov(T0, a);
        mov(T1, c);
        mov(T2, T0);
        rex(true, T1, T2); b(0x09); modReg(T1, T2);
        rex(true, 0, T2); b(0xC1); modReg(5, T2); b(32);
        jump(0x85, slow);
        b(0x31); modReg(T2, T2);
        b(0xF7); modReg(6, T1);
        jmp(done);
        bind(slow);
        rex(true, 0, 0); b(0x99);                           // cqo
        rex(true, 0, T1); b(0xF7); modReg(7, T1);
        // the remainder has the sign of the divisor
        rex(true, T2, T2); b(0x85); modReg(T2, T2);
        jump(0x84, done);
        mov(T1, c);
        rex(true, T2, T1); b(0x31); modReg(T2, T1);
        jump(0x89, done);
        rex(true, 0, T0); b(0x83); modReg(5, T0); b(1);
        rex(true, c, T2); b(0x01); modReg(c, T2);
        bind(done);
        mov(d, rem ? T2 : T0);
    }
    // compare and branch
    void jump(int cc, Label l) { b(0x0F); b(cc); fixes.push_back({code.size(), l.id}); d32(0); }
    void jmp(Label l) { b(0xE9); fixes.push_back({code.size(), l.id}); d32(0); }
    static int cc(Cond c) { constexpr int t[] = {0x8C, 0x8F, 0x8E, 0x8D, 0x84, 0x85}; return t[c]; }
    void cmp(R a, R c) { rex(true, c, a); b(0x39); modReg(c, a); }
    void cmpImm(R a, int32_t v) { if (!v) { rex(true, a, a); b(0x85); modReg(a, a); return; } rex(true, 0, a); b(0x81); modReg(7, a); d32(v); }
    void br(Cond c, R a, R d, Label l) { cmp(a, d); jump(cc(c), l); }
    void brImm(Cond c, R a, int32_t v, Label l) { cmpImm(a, v); jump(cc(c), l); }
    void brAbove(R a, R d, Label l) { cmp(a, d); jump(0x83, l); }                                         // unsigned a >= d
    void br16(Cond c, R m, int64_t o, int v, Label l) { b(0x66); rex(false, 0, m); b(0x81); modMem(7, m, o); b(v & 255); b(v >> 8); jump(cc(c), l); }
    void br8(Cond c, R m, int64_t o, int v, Label l) { rex(false, 0, m); b(0x80); modMem(7, m, o); b(v); jump(cc(c), l); }
    void set(Cond c, R a, R d) { cmp(a, d); setcc(cc(c) + 0x10, T0); }
    /** T0 = a <c> d. NaN: only != is true. */
    void fset(Cond c, F a, F d, R out) {
        const bool sw = c == LT || c == LE;
        sse(0x66, 0x2E, sw ? d : a, sw ? a : d);
        if (c == EQ || c == NE) {
            setcc(c == EQ ? 0x9B : 0x9A, T0);
            setcc(c == EQ ? 0x94 : 0x95, T1);
            rex(false, T1, T0); b(c == EQ ? 0x21 : 0x09); modReg(T1, T0);
        } else setcc(c == LT || c == GT ? 0x97 : 0x93, T0);
        mov(out, T0);
    }
    void setcc(int op, R d) { rex(false, 0, d, true); b(0x0F); b(op); modReg(0, d); rex(false, d, d, true); b(0x0F); b(0xB6); modReg(d, d); }
    void iset(Cond c, R a, R d, R out) { set(c, a, d); mov(out, T0); }
    /** Jumps to l when (a <c> d) == when. */
    void fbr(Cond c, F a, F d, bool when, Label l) {
        const bool sw = c == LT || c == LE;
        sse(0x66, 0x2E, sw ? d : a, sw ? a : d);
        if (c == EQ || c == NE) {
            if ((c == EQ) == when) { Label no = newLabel(); jump(0x8A, no); jump(0x84, l); bind(no); }     // equal and ordered
            else { jump(0x8A, l); jump(0x85, l); }
            return;
        }
        const bool strict = c == LT || c == GT;
        jump(when ? (strict ? 0x87 : 0x83) : (strict ? 0x86 : 0x82), l);
    }
    /** Jumps to l unless -2^53 < a < 2^53. */
    void brWide(R a, Label l) { iopImm(I_ADD, T0, a, 0); rex(true, KREG, T0); b(0x01); modReg(KREG, T0); rex(true, T0, SP); b(0x3B); modMem(T0, SP, LIMIT_AT); jump(0x87, l); }
    static constexpr int LIMIT_AT = SHADOW, BUDGET_AT = SHADOW + 8, SAVE_AT = SHADOW + 16;
    void bind(Label l) { labels[(size_t)l.id] = (int64_t)code.size(); }
    /** uint64 f(Value* slots, VM* vm, budget*) */
    void prologue() {
        for (R r : {RBP, RBX, 12, 13, R14, R15}) push(r);
#ifdef _WIN32
        push(RSI); push(RDI);
        rex(true, 0, RSP); b(0x81); modReg(5, RSP); d32(FRAME);
        for (int i = 0; i < 10; i++) qst(6 + i, RSP, FRAME - 168 + 16 * i);
#else
        rex(true, 0, RSP); b(0x81); modReg(5, RSP); d32(FRAME);
#endif
        mov(SLOTS, ARG[0]);
        mov(VMREG, ARG[1]);
        st(ARG[2], SP, SAVE_AT);                            // where the budget comes from
        ld(T0, ARG[2], 0);
        st(T0, SP, BUDGET_AT);
        imm(KREG, (1ll << 53) - 1);
        imm(T0, (1ll << 54) - 2);
        st(T0, SP, LIMIT_AT);
    }
    void epilogue() {                                       // the result is in RET
        ld(T1, SP, SAVE_AT);
        ld(T2, SP, BUDGET_AT);
        st(T2, T1, 0);
#ifdef _WIN32
        for (int i = 0; i < 10; i++) qld(6 + i, RSP, FRAME - 168 + 16 * i);
        rex(true, 0, RSP); b(0x81); modReg(0, RSP); d32(FRAME);
        pop(RDI); pop(RSI);
#else
        rex(true, 0, RSP); b(0x81); modReg(0, RSP); d32(FRAME);
#endif
        for (R r : {R15, R14, 13, 12, RBX, RBP}) pop(r);
        b(0xC3);
    }
    void push(R r) { rex(false, 0, r); b(0x50 | (r & 7)); }
    void pop(R r) { rex(false, 0, r); b(0x58 | (r & 7)); }
    void call(const void* f) { imm(T0, (int64_t)(intptr_t)f); callReg(T0); }
    void callReg(R r) { rex(false, 0, r); b(0xFF); modReg(2, r); }
    void lea(R d, R m, int64_t o) { rex(true, d, m); b(0x8D); modMem(d, m, o); }
    /** The budget: [BUDGET] -= n; jumps to l below 0. */
    void charge(int32_t n, Label l) { rex(true, 0, SP); b(0x81); modMem(5, SP, BUDGET_AT); d32(n); jump(0x88, l); }
    bool finish() {
        for (auto& f : fixes) { const int64_t to = labels[(size_t)f.label]; if (to < 0) return false; const int32_t d = (int32_t)(to - (int64_t)f.at - 4); std::memcpy(&code[f.at], &d, 4); }
        return true;
    }
    size_t size() const { return code.size(); }
    const void* data() const { return code.data(); }
};
#endif

#ifdef VX_JIT_A64
/** ARM64. Scratch: x9-x12, v0-v2. */
class Asm : public AsmBase {
public:
    std::vector<uint32_t> code;
    struct Fix { size_t at; int label; bool cond; };
    std::vector<Fix> fixes;
    static constexpr R SLOTS = 19, VMREG = 20, KREG = 21, LREG = 22, SP = 31, T0 = 9, T1 = 10, T2 = 11, T3 = 12, RET = 0, ZR = 31;
    static constexpr F FT0 = 0, FT1 = 1, FT2 = 2;
    static constexpr R POOL[] = {23, 24, 25, 26, 27, 28, 13, 14, 15, 3, 4, 5, 6, 7};
    static constexpr int KEPT = 6;
    static constexpr F FPOOL[] = {8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23};
    static constexpr int NPOOL = 14, NFPOOL = 16;
    static constexpr R ARG[] = {0, 1, 2, 3};
    static bool kept(R r) { return r >= 19 && r <= 28; }
    static bool keptF(F) { return false; }                  // only their low halves: not enough for a Value
    static constexpr int BUDGET_AT = 8, SAVE_AT = 16;
    static constexpr int BIG = 16 * 26 + 32, LITTLE = 16 * 12;
    int FRAME = BIG;
    void compact() { FRAME = LITTLE; }
    int room() const { return FRAME; }
    void e(uint32_t x) { code.push_back(x); }
    void mov(R d, R s) { if (d != s) e(0xAA0003E0u | (uint32_t)s << 16 | (uint32_t)d); }
    void imm(R d, int64_t v) {
        const uint64_t u = (uint64_t)v;
        const bool neg = v < 0;
        bool first = true;
        for (int i = 0; i < 4; i++) {
            const uint32_t part = (uint32_t)(u >> (16 * i)) & 0xFFFF;
            if (part == (neg ? 0xFFFFu : 0u)) continue;
            if (first) e((neg ? 0x92800000u : 0xD2800000u) | (uint32_t)i << 21 | (neg ? part ^ 0xFFFF : part) << 5 | (uint32_t)d);
            else e(0xF2800000u | (uint32_t)i << 21 | part << 5 | (uint32_t)d);
            first = false;
        }
        if (first) e((neg ? 0x92800000u : 0xD2800000u) | (uint32_t)d);
    }
    /** Loads and stores: the scaled form when the offset fits, otherwise through T3. */
    void mem(uint32_t scaled, uint32_t indexed, int shift, int reg, R m, int64_t o) {
        if (o >= 0 && !(o & ((1 << shift) - 1)) && (o >> shift) < 4096) { e(scaled | (uint32_t)(o >> shift) << 10 | (uint32_t)m << 5 | (uint32_t)reg); return; }
        imm(T3, o);
        e(indexed | (uint32_t)T3 << 16 | (uint32_t)m << 5 | (uint32_t)reg);
    }
    void ld(R d, R m, int64_t o) { mem(0xF9400000u, 0xF8606800u, 3, d, m, o); }
    void ld32(R d, R m, int64_t o) { mem(0xB9400000u, 0xB8606800u, 2, d, m, o); }
    void ld16(R d, R m, int64_t o) { mem(0x79400000u, 0x78606800u, 1, d, m, o); }
    void ld8(R d, R m, int64_t o) { mem(0x39400000u, 0x38606800u, 0, d, m, o); }
    void st(R s, R m, int64_t o) { mem(0xF9000000u, 0xF8206800u, 3, s, m, o); }
    void st32(R s, R m, int64_t o) { mem(0xB9000000u, 0xB8206800u, 2, s, m, o); }
    void st8(R s, R m, int64_t o) { mem(0x39000000u, 0x38206800u, 0, s, m, o); }
    void stImm(int32_t v, R m, int64_t o) { if (!v) { st(ZR, m, o); return; } imm(T2, v); st(T2, m, o); }
    void incMem(R m, int64_t o, int32_t by = 1) { ld(T2, m, o); iopImm(I_ADD, T2, T2, by); st(T2, m, o); }
    void elem(R d, R basePtr, R index, int shift) { e(0x8B000000u | (uint32_t)index << 16 | (uint32_t)shift << 10 | (uint32_t)basePtr << 5 | (uint32_t)d); }
    void fmov(F d, F s) { if (d != s) e(0x4EA01C00u | (uint32_t)s << 16 | (uint32_t)s << 5 | (uint32_t)d); }
    void fld(F d, R m, int64_t o) { mem(0xFD400000u, 0xFC606800u, 3, d, m, o); }
    void fst(F s, R m, int64_t o) { mem(0xFD000000u, 0xFC206800u, 3, s, m, o); }
    void qld(F d, R m, int64_t o) { mem(0x3DC00000u, 0x3CE06800u, 4, d, m, o); }
    void qst(F s, R m, int64_t o) { mem(0x3D800000u, 0x3CA06800u, 4, s, m, o); }
    void fromBits(F d, R s) { e(0x9E670000u | (uint32_t)s << 5 | (uint32_t)d); }
    void low(R d, F s) { e(0x9E660000u | (uint32_t)s << 5 | (uint32_t)d); }
    void high(R d, F s) { e(0x4E183C00u | (uint32_t)s << 5 | (uint32_t)d); }
    void i2f(F d, R s) { e(0x9E620000u | (uint32_t)s << 5 | (uint32_t)d); }
    void f2i(R d, F s) { e(0x9E780000u | (uint32_t)s << 5 | (uint32_t)d); }
    void fop(FOp op, F d, F a, F c) { constexpr uint32_t o[] = {0x1E602800u, 0x1E603800u, 0x1E600800u, 0x1E601800u}; e(o[op] | (uint32_t)c << 16 | (uint32_t)a << 5 | (uint32_t)d); }
    void fneg(F d, F s) { e(0x1E614000u | (uint32_t)s << 5 | (uint32_t)d); }
    void fsqrt(F d, F s) { e(0x1E61C000u | (uint32_t)s << 5 | (uint32_t)d); }
    void iop(IOp op, R d, R a, R c) { constexpr uint32_t o[] = {0x8B000000u, 0xCB000000u, 0x8A000000u, 0xAA000000u, 0xCA000000u}; e(o[op] | (uint32_t)c << 16 | (uint32_t)a << 5 | (uint32_t)d); }
    void iopImm(IOp op, R d, R a, int32_t v) {
        if ((op == I_ADD || op == I_SUB) && v > -4096 && v < 4096) {
            const bool sub = (op == I_SUB) != (v < 0);
            e((sub ? 0xD1000000u : 0x91000000u) | (uint32_t)(v < 0 ? -v : v) << 10 | (uint32_t)a << 5 | (uint32_t)d);
            return;
        }
        imm(T3, v);
        iop(op, d, a, T3);
    }
    void shl(R d, int n) { e(0xD3400000u | (uint32_t)((64 - n) & 63) << 16 | (uint32_t)(63 - n) << 10 | (uint32_t)d << 5 | (uint32_t)d); }
    void sar(R d, int n) { e(0x9340FC00u | (uint32_t)n << 16 | (uint32_t)d << 5 | (uint32_t)d); }
    void neg(R d, R a) { iop(I_SUB, d, ZR, a); }
    void lnot(R d, R a) { e(0xAA2003E0u | (uint32_t)a << 16 | (uint32_t)d); }
    void mul(R d, R a, R c, Label overflow) {
        e(0x9B407C00u | (uint32_t)c << 16 | (uint32_t)a << 5 | (uint32_t)T0);      // smulh
        e(0x9B007C00u | (uint32_t)c << 16 | (uint32_t)a << 5 | (uint32_t)T1);
        e(0xEB80FC1Fu | (uint32_t)T1 << 16 | (uint32_t)T0 << 5);                   // cmp T0, T1 asr 63
        jcc(1, overflow);
        mov(d, T1);
    }
    void divmod(R d, R a, R c, bool rem) {
        Label done = newLabel();
        e(0x9AC00C00u | (uint32_t)c << 16 | (uint32_t)a << 5 | (uint32_t)T0);      // sdiv
        e(0x9B008000u | (uint32_t)c << 16 | (uint32_t)a << 10 | (uint32_t)T0 << 5 | (uint32_t)T1);      // msub: a - q * c
        brImm(EQ, T1, 0, done);
        iop(I_XOR, T2, T1, c);
        brImm(GE, T2, 0, done);
        iopImm(I_SUB, T0, T0, 1);
        iop(I_ADD, T1, T1, c);
        bind(done);
        mov(d, rem ? T1 : T0);
    }
    void jcc(int cond, Label l) { fixes.push_back({code.size(), l.id, true}); e(0x54000000u | (uint32_t)cond); }
    void jmp(Label l) { fixes.push_back({code.size(), l.id, false}); e(0x14000000u); }
    static int cc(Cond c) { constexpr int t[] = {11, 12, 13, 10, 0, 1}; return t[c]; }
    static int fcc(Cond c) { constexpr int t[] = {4, 12, 9, 10, 0, 1}; return t[c]; }       // right for NaN, and so are their opposites
    void cmp(R a, R c) { e(0xEB00001Fu | (uint32_t)c << 16 | (uint32_t)a << 5); }
    void cmpImm(R a, int32_t v) {
        if (v > -4096 && v < 4096) { e((v < 0 ? 0xB100001Fu : 0xF100001Fu) | (uint32_t)(v < 0 ? -v : v) << 10 | (uint32_t)a << 5); return; }
        imm(T3, v);
        cmp(a, T3);
    }
    void br(Cond c, R a, R d, Label l) { cmp(a, d); jcc(cc(c), l); }
    void brImm(Cond c, R a, int32_t v, Label l) { cmpImm(a, v); jcc(cc(c), l); }
    void brAbove(R a, R d, Label l) { cmp(a, d); jcc(2, l); }
    void br16(Cond c, R m, int64_t o, int v, Label l) { ld16(T2, m, o); brImm(c, T2, v, l); }
    void br8(Cond c, R m, int64_t o, int v, Label l) { ld8(T2, m, o); brImm(c, T2, v, l); }
    void cset(R d, int cond) { e(0x9A9F07E0u | (uint32_t)(cond ^ 1) << 12 | (uint32_t)d); }
    void iset(Cond c, R a, R d, R out) { cmp(a, d); cset(out, cc(c)); }
    void fcmp(F a, F c) { e(0x1E602000u | (uint32_t)c << 16 | (uint32_t)a << 5); }
    void fset(Cond c, F a, F d, R out) { fcmp(a, d); cset(out, fcc(c)); }
    void fbr(Cond c, F a, F d, bool when, Label l) { fcmp(a, d); jcc(when ? fcc(c) : fcc(c) ^ 1, l); }
    void brWide(R a, Label l) { iop(I_ADD, T2, a, KREG); cmp(T2, LREG); jcc(8, l); }
    void bind(Label l) { labels[(size_t)l.id] = (int64_t)code.size(); }
    void prologue() {
        e(0xA9BA7BFDu);                                     // stp x29, x30, [sp, #-96]!
        for (int i = 0; i < 5; i++) e(0xA9000000u | (uint32_t)(2 + 2 * i) << 15 | (uint32_t)(20 + 2 * i) << 10 | 31u << 5 | (uint32_t)(19 + 2 * i));
        e(0xD10103FFu);                                     // sub sp, sp, #64
        for (int i = 0; i < 4; i++) e(0x6D000000u | (uint32_t)(2 * i) << 15 | (uint32_t)(9 + 2 * i) << 10 | 31u << 5 | (uint32_t)(8 + 2 * i));
        e(0xD1000000u | (uint32_t)FRAME << 10 | 31u << 5 | 31u);
        mov(SLOTS, ARG[0]);
        mov(VMREG, ARG[1]);
        st(ARG[2], SP, SAVE_AT);
        ld(T0, ARG[2], 0);
        st(T0, SP, BUDGET_AT);
        imm(KREG, (1ll << 53) - 1);
        imm(LREG, (1ll << 54) - 2);
    }
    void epilogue() {
        ld(T1, SP, SAVE_AT);
        ld(T2, SP, BUDGET_AT);
        st(T2, T1, 0);
        e(0x91000000u | (uint32_t)FRAME << 10 | 31u << 5 | 31u);
        for (int i = 0; i < 4; i++) e(0x6D400000u | (uint32_t)(2 * i) << 15 | (uint32_t)(9 + 2 * i) << 10 | 31u << 5 | (uint32_t)(8 + 2 * i));
        e(0x910103FFu);
        for (int i = 0; i < 5; i++) e(0xA9400000u | (uint32_t)(2 + 2 * i) << 15 | (uint32_t)(20 + 2 * i) << 10 | 31u << 5 | (uint32_t)(19 + 2 * i));
        e(0xA8C67BFDu);
        e(0xD65F03C0u);
    }
    void call(const void* f) { imm(T0, (int64_t)(intptr_t)f); callReg(T0); }
    void callReg(R r) { e(0xD63F0000u | (uint32_t)r << 5); }
    void lea(R d, R m, int64_t o) { if (o >= 0 && o < 4096) e(0x91000000u | (uint32_t)o << 10 | (uint32_t)m << 5 | (uint32_t)d); else { imm(T3, o); iop(I_ADD, d, m, T3); } }
    void charge(int32_t n, Label l) { ld(T0, SP, BUDGET_AT); iopImm(I_SUB, T0, T0, n); st(T0, SP, BUDGET_AT); brImm(LT, T0, 0, l); }
    bool finish() {
        for (auto& f : fixes) {
            const int64_t to = labels[(size_t)f.label];
            if (to < 0) return false;
            const int64_t d = to - (int64_t)f.at;
            if (f.cond) { if (d < -(1 << 18) || d >= (1 << 18)) return false; code[f.at] |= ((uint32_t)d & 0x7FFFF) << 5; }
            else code[f.at] |= (uint32_t)d & 0x3FFFFFF;
        }
        return true;
    }
    size_t size() const { return code.size() * 4; }
    const void* data() const { return code.data(); }
};
#endif

}  // namespace vx::jit
#endif
