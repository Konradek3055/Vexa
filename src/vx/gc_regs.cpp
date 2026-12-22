// The registers of the processor that a function must keep: they can hold the only pointer to an object (VM::gcNested).
#if defined(_MSC_VER)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <cstdint>

#include "vx.h"

namespace vx {

bool VM::saveRegs(uintptr_t* r) {
#if defined(_MSC_VER)
    CONTEXT c;
    RtlCaptureContext(&c);
#if defined(_M_X64)
    const uintptr_t v[] = {c.Rbx, c.Rbp, c.Rsi, c.Rdi, c.R12, c.R13, c.R14, c.R15};
#elif defined(_M_ARM64)
    const uintptr_t v[] = {c.X[19], c.X[20], c.X[21], c.X[22], c.X[23], c.X[24], c.X[25], c.X[26], c.X[27], c.X[28], c.Fp};
#else
    return false;
#endif
    for (size_t i = 0; i < 24; i++) r[i] = i < sizeof v / sizeof *v ? v[i] : 0;
    return true;
#elif defined(__x86_64__)
    for (size_t i = 0; i < 24; i++) r[i] = 0;
    __asm__ volatile("movq %%rbx, 0(%0)\n movq %%rbp, 8(%0)\n movq %%r12, 16(%0)\n movq %%r13, 24(%0)\n movq %%r14, 32(%0)\n movq %%r15, 40(%0)" : : "r"(r) : "memory");
#if defined(_WIN32)
    __asm__ volatile("movq %%rsi, 48(%0)\n movq %%rdi, 56(%0)" : : "r"(r) : "memory");
#endif
    return true;
#elif defined(__aarch64__)
    for (size_t i = 0; i < 24; i++) r[i] = 0;
    __asm__ volatile("stp x19, x20, [%0]\n stp x21, x22, [%0, 16]\n stp x23, x24, [%0, 32]\n stp x25, x26, [%0, 48]\n stp x27, x28, [%0, 64]\n str x29, [%0, 80]" : : "r"(r) : "memory");
    return true;
#else
    (void)r;
    return false;
#endif
}

}  // namespace vx
