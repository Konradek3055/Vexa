/* VX extension modules in C (or anything that can export C functions).
 *
 *   #include "vx_api.h"
 *   static VxValue add(VxCtx* c, void* data, int argc, const VxValue* argv) {
 *       int64_t a, b;
 *       if (argc != 2) return vx->raise(c, "TypeError", "add() takes 2 arguments");
 *       if (!vx->as_int(c, argv[0], &a) || !vx->as_int(c, argv[1], &b)) return NULL;
 *       return vx->integer(c, a + b);
 *   }
 *   VX_MODULE_C(c, module) { return vx->set_attr(c, module, "add", vx->function(c, "add", add, NULL)); }
 *
 * Build it as a shared library and name it NAME.vxn: `import NAME` finds it in the program's folder or in the project
 * (`vx run` and `vx build` compile the .c and .cpp files of a project themselves). For C++ see vx.hpp.
 *
 * Rules
 *  - A VxValue is a handle. It is valid until the function that got it returns; keep() makes one that lasts.
 *  - NULL (or 0 from a function that gives an int) means: an exception is set. Return NULL to pass it on, or clear() it.
 *  - Machine code is not limited by the profile of VX: it can do anything the user can. VX loads it only in the trusted profile,
 *    or when it belongs to the project or program that is started.
 *  - The table only grows at its end. A module made for version 1 works with every later VX that has version 1. */
#ifndef VX_API_H
#define VX_API_H
#include <stddef.h>
#include <stdint.h>

#define VX_ABI_VERSION 1

#ifdef __cplusplus
extern "C" {
#endif

typedef struct VxCtx VxCtx;                     /* one call from VX */
typedef struct VxHandle* VxValue;
typedef struct VxKept* VxRef;                   /* a value that stays alive until drop() */
typedef VxValue (*VxFn)(VxCtx* ctx, void* data, int argc, const VxValue* argv);

typedef enum { VX_NONE, VX_BOOL, VX_INT, VX_FLOAT, VX_STR, VX_BYTES, VX_LIST, VX_TUPLE, VX_DICT, VX_SET, VX_CALLABLE, VX_NATIVE, VX_OBJECT } VxType;

typedef struct VxApi {
    uint32_t version;                           /* VX_ABI_VERSION of the VX that runs */
    uint32_t size;                              /* bytes of this table */
    VxType (*type_of)(VxCtx*, VxValue);

    /* making values */
    VxValue (*none)(VxCtx*);
    VxValue (*boolean)(VxCtx*, int);
    VxValue (*integer)(VxCtx*, int64_t);
    VxValue (*number)(VxCtx*, double);
    VxValue (*text)(VxCtx*, const char* utf8, size_t length);           /* length (size_t)-1: up to the 0 */
    VxValue (*bytes)(VxCtx*, const void* data, size_t length);
    VxValue (*list)(VxCtx*, size_t count, const VxValue* items);        /* items may be NULL when count is 0 */
    VxValue (*tuple)(VxCtx*, size_t count, const VxValue* items);
    VxValue (*dict)(VxCtx*);
    VxValue (*function)(VxCtx*, const char* name, VxFn fn, void* data);
    /* A pointer of yours inside a VX object. destroy(pointer) runs when nobody uses it any more; type tells kinds of pointers apart. */
    VxValue (*native)(VxCtx*, const char* type, void* pointer, void (*destroy)(void*));

    /* reading them: 1, or 0 with an exception set. The memory of a text or bytes stays valid as long as the handle. */
    int (*as_bool)(VxCtx*, VxValue, int* out);                          /* truth, of any value */
    int (*as_int)(VxCtx*, VxValue, int64_t* out);
    int (*as_float)(VxCtx*, VxValue, double* out);
    int (*as_text)(VxCtx*, VxValue, const char** out, size_t* length);
    int (*as_bytes)(VxCtx*, VxValue, const void** out, size_t* length);
    void* (*as_native)(VxCtx*, VxValue, const char* type);              /* NULL with an exception when it is something else */

    /* containers: works for every object with these operations */
    int64_t (*length)(VxCtx*, VxValue);                                 /* -1: exception */
    VxValue (*get_item)(VxCtx*, VxValue, VxValue key);
    int (*set_item)(VxCtx*, VxValue, VxValue key, VxValue item);
    VxValue (*at)(VxCtx*, VxValue list, int64_t index);
    int (*append)(VxCtx*, VxValue list, VxValue item);
    int (*next)(VxCtx*, VxValue dict, size_t* position, VxValue* key, VxValue* value);      /* start with 0; 0 at the end */

    VxValue (*get_attr)(VxCtx*, VxValue, const char* name);
    int (*set_attr)(VxCtx*, VxValue, const char* name, VxValue value);
    VxValue (*call)(VxCtx*, VxValue function, int argc, const VxValue* argv);
    VxValue (*import)(VxCtx*, const char* module);
    VxValue (*repr)(VxCtx*, VxValue);

    /* exceptions */
    VxValue (*raise)(VxCtx*, const char* exception, const char* message);                   /* always NULL */
    const char* (*error)(VxCtx*);                                       /* "ValueError: text", or NULL when none is set */
    void (*clear)(VxCtx*);

    /* values beyond one call; only from the thread that runs VX code */
    VxRef (*keep)(VxCtx*, VxValue);
    VxValue (*kept)(VxCtx*, VxRef);
    void (*drop)(VxCtx*, VxRef);

    /* Other VX threads may run between release() and acquire(). Touch no value and call nothing else of this table meanwhile. */
    void* (*release)(VxCtx*);
    void (*acquire)(VxCtx*, void* token);

    /* handles for a stretch of a long loop: everything made after mark() is given up by rewind(mark) */
    size_t (*mark)(VxCtx*);
    void (*rewind)(VxCtx*, size_t mark);
} VxApi;

#if defined(_WIN32)
#define VX_EXPORT __declspec(dllexport)
#else
#define VX_EXPORT __attribute__((visibility("default")))
#endif

/* What a module exports: the version it was built with, and the function that fills the module (1, or 0 with an exception). */
typedef int (*VxModuleFn)(const VxApi* api, VxCtx* ctx, VxValue module);

#ifdef __cplusplus
}
#define VX_EXTERN extern "C"
#else
#define VX_EXTERN
#endif

#define VX_MODULE_C(ctx, module)                                                                    \
    static const VxApi* vx;                                                                         \
    static int vx_fill(VxCtx* ctx, VxValue module);                                                 \
    VX_EXTERN VX_EXPORT uint32_t vx_abi_version(void) { return VX_ABI_VERSION; }                    \
    VX_EXTERN VX_EXPORT int vx_module(const VxApi* a, VxCtx* c, VxValue m) { vx = a; return vx_fill(c, m); } \
    static int vx_fill(VxCtx* ctx, VxValue module)
#endif
