/* Every function of vx_api.h once, from plain C (tests/build.py). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vx_api.h"
static const VxApi* vx;
static int destroyed;
static VxRef callback;

static VxValue kinds(VxCtx* c, void* d, int argc, const VxValue* argv) {
    static const char* names[] = {"none", "bool", "int", "float", "str", "bytes", "list", "tuple", "dict", "set", "callable", "native", "object"};
    VxValue l = vx->list(c, 0, NULL);
    for (int i = 0; i < argc; i++) vx->append(c, l, vx->text(c, names[vx->type_of(c, argv[i])], (size_t)-1));
    (void)d;
    return l;
}
static VxValue add(VxCtx* c, void* d, int argc, const VxValue* argv) {
    int64_t a, b;
    if (argc != 2) return vx->raise(c, "TypeError", "add() takes 2 arguments");
    if (!vx->as_int(c, argv[0], &a) || !vx->as_int(c, argv[1], &b)) return NULL;
    return vx->integer(c, a + b + *(int*)d);
}
static VxValue make(VxCtx* c, void* d, int argc, const VxValue* argv) {
    (void)d; (void)argc; (void)argv;
    VxValue x[7] = {vx->none(c), vx->boolean(c, 1), vx->integer(c, INT64_MIN), vx->number(c, 0.5), vx->text(c, "za\xc5\xbc\0\xc3\xb3", 7), vx->bytes(c, "\0\xff", 2), NULL};
    x[6] = vx->tuple(c, 2, x);
    VxValue dict = vx->dict(c), all = vx->list(c, 7, x);
    if (!vx->set_item(c, dict, vx->text(c, "all", 3), all)) return NULL;
    return dict;
}
static VxValue total(VxCtx* c, void* d, int argc, const VxValue* argv) {    /* sum of the values of a dict of lists, with marks */
    size_t at = 0;
    double sum = 0;
    VxValue k, v;
    (void)d; (void)argc;
    while (1) {
        size_t m = vx->mark(c);
        if (!vx->next(c, argv[0], &at, &k, &v)) break;
        int64_t n = vx->length(c, v);
        if (n < 0) return NULL;
        for (int64_t i = 0; i < n; i++) { double x; size_t m2 = vx->mark(c); if (!vx->as_float(c, vx->at(c, v, i), &x)) return NULL; sum += x; vx->rewind(c, m2); }
        vx->rewind(c, m);
    }
    if (vx->error(c)) return NULL;
    return vx->number(c, sum);
}
static void gone(void* p) { destroyed++; free(p); }
static VxValue box(VxCtx* c, void* d, int argc, const VxValue* argv) {
    int64_t n;
    (void)d; (void)argc;
    if (!vx->as_int(c, argv[0], &n)) return NULL;
    int64_t* p = malloc(sizeof *p);
    *p = n;
    return vx->native(c, "box", p, gone);
}
static VxValue unbox(VxCtx* c, void* d, int argc, const VxValue* argv) {
    int64_t* p = vx->as_native(c, argv[0], "box");
    (void)d; (void)argc;
    return p ? vx->integer(c, (*p)++) : NULL;
}
static VxValue wrong(VxCtx* c, void* d, int argc, const VxValue* argv) { (void)d; (void)argc; return vx->as_native(c, argv[0], "other") ? vx->none(c) : NULL; }
static VxValue count(VxCtx* c, void* d, int argc, const VxValue* argv) { (void)d; (void)argc; (void)argv; return vx->integer(c, destroyed); }
static VxValue remember(VxCtx* c, void* d, int argc, const VxValue* argv) {
    (void)d; (void)argc;
    if (callback) vx->drop(c, callback);
    callback = vx->keep(c, argv[0]);
    return vx->none(c);
}
static VxValue fire(VxCtx* c, void* d, int argc, const VxValue* argv) { (void)d; return vx->call(c, vx->kept(c, callback), argc, argv); }
static VxValue attempt(VxCtx* c, void* d, int argc, const VxValue* argv) {    /* calls argv[0]; an exception becomes its text */
    (void)d; (void)argc;
    VxValue r = vx->call(c, argv[0], 0, NULL);
    if (r) return r;
    char text[200];
    snprintf(text, sizeof text, "%s", vx->error(c));
    vx->clear(c);
    return vx->text(c, text, (size_t)-1);
}
static VxValue misc(VxCtx* c, void* d, int argc, const VxValue* argv) {
    (void)d; (void)argc;
    VxValue m = vx->import(c, "math"), a[1];
    a[0] = vx->number(c, 16);
    VxValue root = vx->call(c, vx->get_attr(c, m, "sqrt"), 1, a);
    if (!vx->set_attr(c, argv[0], "root", root)) return NULL;
    void* t = vx->release(c);
    volatile int spin = 0;
    for (int i = 0; i < 1000; i++) spin += i;
    vx->acquire(c, t);
    int yes;
    if (!vx->as_bool(c, argv[0], &yes)) return NULL;
    return vx->repr(c, vx->get_item(c, vx->get_attr(c, argv[0], "data"), vx->integer(c, yes)));
}
static VxValue silent(VxCtx* c, void* d, int argc, const VxValue* argv) { (void)c; (void)d; (void)argc; (void)argv; return NULL; }
static VxValue invalid(VxCtx* c, void* d, int argc, const VxValue* argv) { (void)c; (void)d; (void)argc; (void)argv; return (VxValue)(uintptr_t)123456; }
static VxValue views(VxCtx* c, void* d, int argc, const VxValue* argv) {
    const char* s; const void* b; size_t n, k;
    (void)d; (void)argc;
    if (!vx->as_text(c, argv[0], &s, &n) || !vx->as_bytes(c, argv[1], &b, &k)) return NULL;
    return vx->integer(c, (int64_t)(n * 1000 + k + (s[n] == 0)));
}

VX_EXPORT uint32_t vx_abi_version(void) { return VX_ABI_VERSION; }
VX_EXPORT int vx_module(const VxApi* api, VxCtx* c, VxValue m) {
    static int zero = 0, ten = 10;
    static const struct { const char* n; VxFn f; void* d; } all[] = {{"kinds", kinds, 0}, {"add", add, &zero}, {"add10", add, &ten}, {"make", make, 0}, {"total", total, 0}, {"box", box, 0}, {"unbox", unbox, 0},
        {"wrong", wrong, 0}, {"count", count, 0}, {"remember", remember, 0}, {"fire", fire, 0}, {"attempt", attempt, 0}, {"misc", misc, 0}, {"silent", silent, 0}, {"invalid", invalid, 0}, {"views", views, 0}};
    vx = api;
    if (api->version != 1 || api->size < sizeof(VxApi)) return vx->raise(c, "ImportError", "bad table") != NULL;
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (!vx->set_attr(c, m, all[i].n, vx->function(c, all[i].n, all[i].f, all[i].d))) return 0;
    return 1;
}
