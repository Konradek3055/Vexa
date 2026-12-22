// Compiles the syntax tree to VM bytecode.
#include <algorithm>
#include <cmath>
#include <set>
#include <unordered_map>

#include "ast.h"
#include "ops.h"
#include "vx.h"

namespace vx {

namespace {

struct Loop { uint32_t start; std::vector<size_t> breaks, continues; size_t tryLevel = 0; };

struct FuncState {
    ObjFunc* fn;
    FuncState* enclosing = nullptr;
    bool module = false;
    std::unordered_map<std::string, int> locals;
    std::set<std::string> globals;
    std::vector<std::string> upvalNames;
    std::map<uint64_t, uint32_t> constAt;       // of many constants: value → position
    size_t constSeen = 0;
    std::vector<Loop> loops;
    /** Active try-blocks of this function, outermost first: the finally block, or null (except only). */
    struct TryCtx { const Block* fin; int restore = -1; const std::string* unset = nullptr; };       // restore >= 0: inside an except / finally body
    std::vector<TryCtx> tries;
    bool async = false, yields = false, awaits = false;
    bool inlined = false;           // a list, set or dict comprehension: in Python it is part of the code around it
    /** Class bodies being compiled in this function: the class object sits in a temporary, its names are its attributes. */
    struct ClassCtx { int slot; std::set<std::string> members; std::string qual; bool scope = false; std::vector<std::string> globals = {}; };      // scope: not a class but exec() with its own locals
    std::vector<ClassCtx> classes;
    bool inClass() const { return !classes.empty() && !classes.back().scope; }
    int nslots = 0;         // local slots handed out so far
};

/** A docstring without the indentation its lines share (as Python 3.13 stores it). */
std::string cleanDoc(const std::string& given) {
    std::string s;
    size_t col = 0;
    for (char c : given) {
        if (c == '\t') { do { s += ' '; } while (++col % 8); continue; }
        s += c;
        col = c == '\n' ? 0 : col + (((unsigned char)c & 0xC0) != 0x80);
    }
    size_t margin = std::string::npos;
    for (size_t i = s.find('\n'); i != std::string::npos; i = s.find('\n', i + 1)) {
        size_t k = i + 1;
        while (k < s.size() && s[k] == ' ') k++;
        if (k < s.size() && s[k] != '\n') margin = std::min(margin, k - i - 1);
    }
    std::string out;
    size_t i = 0;
    while (i < s.size() && s[i] == ' ') i++;
    for (; i < s.size(); i++) {
        out += s[i];
        if (s[i] == '\n') for (size_t k = 0; k < (margin == std::string::npos ? s.size() : margin) && i + 1 < s.size() && s[i + 1] == ' '; k++) i++;
    }
    return out;
}

class Compiler {
public:
    Compiler(VM& vm) : vm(vm) {}

    ObjFunc* module(const Block& body, const std::string& name, bool expr = false, bool scope = false) {
        ObjFunc* fn = vm.alloc<ObjFunc>();
        vm.roots.push_back(Value::obj(fn));
        fn->name = name;
        fn->globals = vm.compilingGlobals;
        FuncState fs;
        fs.fn = fn;
        fs.module = true;
        fn->file = name;
        file = name;
        if (!body.empty() && body[0]->k == SK::Expr && body[0]->e && body[0]->e->k == EK::Str) fn->doc = vm.str(cleanDoc(body[0]->e->s));
        cur = &fs;
        { std::set<std::string> globs; collect(body, moduleNames, globs); if (scope) fs.globals = globs; }
        if (scope) {                    // the argument holds the locals; names are looked up like in the body of a class
            fn->nparams = fn->npos = 1;
            fn->defIdx = {-1};
            fn->paramNames = {vm.str(".0")};
            fn->localNames = {".0"};
            fs.nslots = 1;
            fs.classes.push_back({0, {}, "", true});
        }
        if (expr) this->expr(body[0]->e.get());
        else {
            if (annotated(body)) {
                if (scope) { emit(OP_BUILD_DICT, 0, 0); storeName("__annotations__", 0); }
                else { emit(OP_GET_GLOBAL, nameConst("__annotated"), 0); emit(OP_CALL, 0, 0); emit(OP_POP, 0, 0); }
            } for (auto& s : body) stmt(s.get()); emit(OP_NIL, 0, 0); }
        emit(OP_RETURN, 0, 0);
        fn->nlocals = fs.nslots;
        fn->fastArgc = scope ? 1 : 0;
        vm.roots.pop_back();
        return fn;
    }

private:
    VM& vm;
    FuncState* cur = nullptr;
    std::string file;
    bool futureAnnotations = false;
    std::set<std::string> moduleNames;      // names assigned anywhere at module level

    // ------------------------------------------------------------------ emitting
    size_t emit(Op op, uint32_t arg, int line) {
        if (arg > 0xFFFFFF) throw VxError("Script too large (instruction argument overflow)", line);
        cur->fn->code.push_back(enc(op, arg));
        cur->fn->lines.push_back(line);
        return cur->fn->code.size() - 1;
    }
    size_t raw(uint32_t w, int line) { cur->fn->code.push_back(w); cur->fn->lines.push_back(line); return cur->fn->code.size() - 1; }
    uint32_t here() const { return (uint32_t)cur->fn->code.size(); }
    void patch(size_t at, uint32_t target) { cur->fn->code[at] = enc(opOf(cur->fn->code[at]), target); }
    void patchRaw(size_t at, uint32_t v) { cur->fn->code[at] = v; }

    static uint64_t constKey(const Value& v) { return v.w; }
    uint32_t constant(Value v) {
        auto& c = cur->fn->consts;
        // functions with many constants: a table instead of looking at each
        if (c.size() > 24 && (v.isNum() || v.isObj())) {
            auto& t = cur->constAt;
            while (cur->constSeen < c.size()) { const Value& x = c[cur->constSeen]; if (x.isNum() || x.isObj()) t.emplace(constKey(x), (uint32_t)cur->constSeen); cur->constSeen++; }
            const auto [it, fresh] = t.emplace(constKey(v), (uint32_t)c.size());
            if (fresh) { c.push_back(v); cur->constSeen++; }
            return it->second;
        }
        for (size_t i = 0; i < c.size(); i++) {
            if (c[i].t() == v.t() && ((v.isNum() && c[i].n() == v.n() && c[i].fl() == v.fl() && std::signbit(c[i].n()) == std::signbit(v.n())) || (v.isObj() && c[i].o() == v.o()))) return (uint32_t)i;
        }
        c.push_back(v);
        return (uint32_t)(c.size() - 1);
    }
    uint32_t nameConst(const std::string& s) { return constant(vm.strv(s)); }

    int newTemp() {
        int slot = cur->nslots++;
        if (cur->nslots > cur->fn->nlocals) cur->fn->nlocals = cur->nslots;
        return slot;
    }

    // ------------------------------------------------------------------ scope analysis (Python's rules)
    void collectTarget(Expr* e, std::set<std::string>& out) {
        if (!e) return;
        if (e->k == EK::Name) out.insert(e->s);
        else if (e->k == EK::Star) collectTarget(e->a.get(), out);
        else if (e->k == EK::List || e->k == EK::Tuple) for (auto& x : e->items) collectTarget(x.get(), out);
    }
    void collectExpr(Expr* e, std::set<std::string>& out) {
        if (!e) return;
        for (auto& f : e->fors) { collectExpr(f.src.get(), out); for (auto& c : f.ifs) collectExpr(c.get(), out); }   // := inside a comprehension binds outside it
        for (auto& x : e->specs) collectExpr(x.get(), out);
        if (e->k == EK::Lambda) return;
        if (e->k == EK::Bind) out.insert(e->s);
        collectExpr(e->a.get(), out); collectExpr(e->b.get(), out); collectExpr(e->c.get(), out);
        for (auto& x : e->items) collectExpr(x.get(), out);
        collectExpr(e->starArgs.get(), out); collectExpr(e->starKw.get(), out);
        for (auto& x : e->items2) collectExpr(x.get(), out);
    }
    void collect(const Block& b, std::set<std::string>& out, std::set<std::string>& globs) {
        for (auto& s : b) {
            switch (s->k) {
                case SK::Assign: for (auto& t : s->targets) collectTarget(t.get(), out); collectExpr(s->v.get(), out); break;
                case SK::Aug: collectTarget(s->e.get(), out); collectExpr(s->v.get(), out); break;
                case SK::For: collectTarget(s->e.get(), out); collectExpr(s->v.get(), out); collect(s->body, out, globs); collect(s->orelse, out, globs); break;
                case SK::Def: case SK::Class:
                    out.insert(s->name);
                    for (auto& d : s->decos) collectExpr(d.get(), out);
                    if (s->k == SK::Class) for (auto& t : s->targets) collectExpr(t.get(), out);
                    break;
                case SK::Import:
                    if (s->names.empty()) out.insert(s->alias.empty() ? s->name.substr(0, s->name.find('.')) : s->alias);
                    else for (auto& n : s->names) if (n != "*") out.insert(n.find('\x01') != std::string::npos ? n.substr(n.find('\x01') + 1) : n);
                    break;
                case SK::Global: for (auto& n : s->names) globs.insert(s->op == "nonlocal" ? "\x02" + n : n); break;
                case SK::If: for (auto& c : s->conds) { collectExpr(c.first.get(), out); collect(c.second, out, globs); } collect(s->orelse, out, globs); break;
                case SK::While: collectExpr(s->e.get(), out); collect(s->body, out, globs); collect(s->orelse, out, globs); break;
                case SK::Try:
                    collect(s->body, out, globs); collect(s->orelse, out, globs); collect(s->fin, out, globs);
                    for (auto& c : s->conds) collect(c.second, out, globs);
                    for (auto& n : s->names) if (!n.empty()) out.insert(n);
                    break;
                case SK::Expr: case SK::Return: case SK::Assert: case SK::Raise: case SK::Del: collectExpr(s->e.get(), out); collectExpr(s->v.get(), out); break;
                default: break;
            }
        }
    }

    // ------------------------------------------------------------------ names
    int resolveUpval(FuncState* fs, const std::string& n) {
        if (n == ".0" && fs->enclosing && fs->enclosing->module && !fs->enclosing->classes.empty() && fs->enclosing->classes.back().scope) {        // the locals of exec() in a comprehension
            for (size_t i = 0; i < fs->upvalNames.size(); i++) if (fs->upvalNames[i] == n) return (int)i;
            fs->upvalNames.push_back(n); fs->fn->upNames.push_back(n);
            fs->fn->upvals.push_back({true, 0});
            return (int)fs->upvalNames.size() - 1;
        }
        if (!fs->enclosing || fs->enclosing->module) return -1;
        for (size_t i = 0; i < fs->upvalNames.size(); i++) if (fs->upvalNames[i] == n) return (int)i;
        FuncState* enc = fs->enclosing;
        auto it = enc->locals.find(n);
        if (it != enc->locals.end() && !enc->globals.count(n)) {
            fs->upvalNames.push_back(n); fs->fn->upNames.push_back(n);
            fs->fn->upvals.push_back({true, (uint16_t)it->second});
            return (int)fs->upvalNames.size() - 1;
        }
        if (enc->globals.count(n)) return -1;
        int up = resolveUpval(enc, n);
        if (up < 0) return -1;
        fs->upvalNames.push_back(n); fs->fn->upNames.push_back(n);
        fs->fn->upvals.push_back({false, (uint16_t)up});
        return (int)fs->upvalNames.size() - 1;
    }

    /** Slot of a local variable (not an upvalue or global), or -1. */
    int localSlot(const std::string& n) {
        if (cur->module || cur->globals.count(n) || !cur->classes.empty()) return -1;
        auto it = cur->locals.find(n);
        return it == cur->locals.end() ? -1 : it->second;
    }

    void loadName(const std::string& n, int line) {
        if (const int h = hiddenSlot(n); h >= 0) { emit(OP_GET_LOCAL, h, line); return; }
        if (cur->inClass() && cur->classes.back().members.count(n)) {     // defined earlier in this class body
            emit(OP_GET_LOCAL, cur->classes.back().slot, line);
            emit(OP_CLASS_NAME, nameConst(n), line);
            return;
        }
        if (!cur->module && !cur->globals.count(n)) {
            auto it = cur->locals.find(n);
            if (it != cur->locals.end()) { emit(OP_GET_LOCAL, it->second, line); return; }
            int up = resolveUpval(cur, n);
            if (up >= 0) { emit(OP_GET_UPVAL, up, line); return; }
            if (cur->inlined) if (const int s = resolveUpval(cur, ".0"); s >= 0) { emit(OP_GET_UPVAL, s, line); emit(OP_CLASS_NAME, nameConst(n), line); return; }
            if (n == "__class__") { cur->fn->usesClass = true; emit(OP_NIL, 0, line); emit(OP_GET_SUPER, nameConst(""), line); return; }      // the class around this method
        }
        if (!cur->classes.empty() && !cur->globals.count(n)) { emit(OP_GET_LOCAL, cur->classes.back().slot, line); emit(OP_CLASS_NAME, nameConst(n), line); return; }
        emit(OP_GET_GLOBAL, nameConst(n), line);
    }

    /** `with` and `match` keep values under names of their own; in exec() with locals they must not show up there. */
    int hiddenSlot(const std::string& n) {
        if (n[0] != '_' || cur->classes.empty() || !cur->classes.back().scope || (n.rfind("__with_", 0) && n.rfind("__match_", 0) && n.rfind("__eg_", 0))) return -1;
        auto it = cur->locals.find(n);
        return it != cur->locals.end() ? it->second : cur->locals[n] = newTemp();
    }
    void storeName(const std::string& n, int line) {
        if (const int h = hiddenSlot(n); h >= 0) { emit(OP_SET_LOCAL, h, line); return; }
        if (!cur->classes.empty() && !cur->globals.count(n)) {
            auto& c = cur->classes.back();
            emit(OP_GET_LOCAL, c.slot, line);
            emit(OP_SWAP, 0, line);
            emit(OP_METHOD, nameConst(n), line);
            emit(OP_POP, 0, line);
            if (!c.scope || n == "__annotations__") c.members.insert(n);
            return;
        }
        if (!cur->module && !cur->globals.count(n)) {
            auto it = cur->locals.find(n);
            if (it != cur->locals.end()) { emit(OP_SET_LOCAL, it->second, line); return; }
            int up = resolveUpval(cur, n);
            if (up >= 0) { emit(OP_SET_UPVAL, up, line); return; }
        }
        emit(OP_SET_GLOBAL, nameConst(n), line);
    }

    // Value on the stack → assignment target (pops the value)
    void store(Expr* t) {
        switch (t->k) {
            case EK::Name: storeName(t->s, t->line); break;
            case EK::Attr: expr(t->a.get()); emit(OP_SWAP, 0, t->line); emit(OP_SET_ATTR, nameConst(t->s), t->line); break;
            case EK::Index:
                // stack: val → obj idx are pushed above it
                expr(t->a.get()); expr(t->b.get());
                emit(OP_SET_INDEX, 1, t->line);     // arg 1: the value is below the object and the index
                break;
            case EK::Slice:
                expr(t->a.get());
                if (t->b) expr(t->b.get()); else emit(OP_NIL, 0, t->line);
                if (t->c) expr(t->c.get()); else emit(OP_NIL, 0, t->line);
                if (t->starArgs) expr(t->starArgs.get());
                emit(OP_SET_SLICE, t->starArgs ? 1 : 0, t->line);
                break;
            case EK::List: case EK::Tuple: {
                size_t star = t->items.size();
                for (size_t i = 0; i < t->items.size(); i++) if (t->items[i]->k == EK::Star) star = i;
                if (star == t->items.size()) emit(OP_UNPACK, (uint32_t)t->items.size(), t->line);
                else {
                    if (t->items.size() > 4000) throw VxError("Too many names in an unpacking assignment", t->line);
                    emit(OP_UNPACK_EX, (uint32_t)star | ((uint32_t)(t->items.size() - star - 1) << 12), t->line);
                }
                for (auto& x : t->items) store(x->k == EK::Star ? x->a.get() : x.get());
                break;
            }
            default: throw VxError("Cannot assign to this expression", t->line);
        }
    }

    // ------------------------------------------------------------------ statements
    void block(const Block& b) { for (auto& s : b) stmt(s.get()); }

    void stmt(Stmt* s) {
        int l = s->line;
        switch (s->k) {
            case SK::Expr:
                if (vm.showValues && cur->module && !cur->inClass()) {
                    emit(OP_GET_GLOBAL, nameConst("__display"), l);
                    expr(s->e.get());
                    emit(OP_CALL, 1, l);
                } else expr(s->e.get());
                emit(OP_POP, 0, l);
                break;
            case SK::Assign:
                if (s->targets.size() == 1 && (s->targets[0]->k == EK::Tuple || s->targets[0]->k == EK::List) &&
                    (s->v->k == EK::Tuple || s->v->k == EK::List) && s->v->items.size() == s->targets[0]->items.size() &&
                    s->v->items.size() >= 2 && s->v->items.size() <= 255 && !hasStar(s->v.get()) && !hasStar(s->targets[0].get())) {
                    // `a, b = x, y` / `self.x, self.y = x, y`: values straight onto the stack, no tuple object
                    // (same order as Python: all values first, left to right, then the targets left to right)
                    for (auto& x : s->v->items) expr(x.get());
                    emit(OP_REVERSE, (uint32_t)s->v->items.size(), l);
                    for (auto& x : s->targets[0]->items) store(x.get());
                    break;
                }
                if ((!cur->classes.empty() || cur->module) && !s->op.empty() && s->targets[0]->k == EK::Name) annotate(s->targets[0]->s, s->ann.get(), s->op, l);
                expr(s->v.get());
                for (size_t i = 0; i < s->targets.size(); i++) {
                    if (i + 1 < s->targets.size()) emit(OP_DUP, 0, l);
                    store(s->targets[i].get());
                }
                break;
            case SK::Aug: {
                Expr* t = s->e.get();
                uint32_t op = binop(s->op, l);
                if (int sl = t->k == EK::Name ? localSlot(t->s) : -1; sl >= 0 && sl < 0x10000) {
                    expr(s->v.get()); emit(OP_AUG_LOCAL, (uint32_t)sl | (op << 16), l);   // x op= v on a local variable
                } else if (t->k == EK::Name) {
                    loadName(t->s, l); expr(s->v.get()); emit(OP_BIN, op | 32, l); storeName(t->s, l);
                } else if (t->k == EK::Attr) {
                    expr(t->a.get()); emit(OP_DUP, 0, l); emit(OP_GET_ATTR, nameConst(t->s), l);
                    expr(s->v.get()); emit(OP_BIN, op | 32, l);
                    emit(OP_SET_ATTR, nameConst(t->s), l);
                } else if (t->k == EK::Index || t->k == EK::Slice) {
                    expr(t->a.get());
                    if (t->k == EK::Index) expr(t->b.get()); else sliceObject(t);
                    emit(OP_DUP2, 0, l); emit(OP_GET_INDEX, 0, l);
                    expr(s->v.get()); emit(OP_BIN, op | 32, l);
                    emit(OP_SET_INDEX, 0, l);
                } else throw VxError("Cannot modify this expression", l);
                break;
            }
            case SK::If: {
                std::vector<size_t> ends;
                for (auto& c : s->conds) {
                    expr(c.first.get());
                    size_t jf = emit(OP_JUMP_IF_FALSE, 0, l);
                    block(c.second);
                    ends.push_back(emit(OP_JUMP, 0, l));
                    patch(jf, here());
                }
                block(s->orelse);
                for (auto e : ends) patch(e, here());
                break;
            }
            case SK::While: {
                uint32_t start = here();
                cur->loops.push_back({start, {}, {}, cur->tries.size()});
                expr(s->e.get());
                size_t jf = emit(OP_JUMP_IF_FALSE, 0, l);
                block(s->body);
                emit(OP_JUMP, start, l);
                patch(jf, here());
                endLoop(s->orelse);
                break;
            }
            case SK::For: {
                if (s->async) { asyncFor(s); break; }
                int it = newTemp();
                expr(s->v.get());
                emit(OP_GET_ITER, 0, l);
                emit(OP_SET_LOCAL, it, l);
                uint32_t start = here();
                cur->loops.push_back({start, {}, {}, cur->tries.size()});
                int vs = s->e->k == EK::Name ? localSlot(s->e->s) : -1;
                size_t fi;
                if (vs >= 0 && vs < 0x1000 && it < 0x1000) { fi = emit(OP_FOR_LOCAL, (uint32_t)it | ((uint32_t)vs << 12), l); raw(0, l); }
                else { fi = emit(OP_FOR_ITER, it, l); raw(0, l); store(s->e.get()); }
                block(s->body);
                emit(OP_JUMP, start, l);
                patchRaw(fi + 1, here());
                endLoop(s->orelse);
                break;
            }
            case SK::Break:
                if (cur->loops.empty()) throw VxError("'break' outside loop", l);
                unwindTries(cur->loops.back().tryLevel, l);
                cur->loops.back().breaks.push_back(emit(OP_JUMP, 0, l));
                break;
            case SK::Continue:
                if (cur->loops.empty()) throw VxError("'continue' outside loop", l);
                unwindTries(cur->loops.back().tryLevel, l);
                emit(OP_JUMP, cur->loops.back().start, l);
                break;
            case SK::Pass: if ((!cur->classes.empty() || cur->module) && s->e && s->e->k == EK::Name) annotate(s->e->s, s->ann.get(), s->op, l); break;
            case SK::Global:            // in a class body it holds for this body only
                if (!cur->classes.empty() && s->op != "nonlocal") for (auto& n : s->names) if (cur->globals.insert(n).second) cur->classes.back().globals.push_back(n);
                break;
            case SK::Return:
                if (cur->module) throw VxError("'return' outside function", l);
                if (s->e && cur->async && cur->yields) throw VxError("'return' with value in async generator", l);
                if (s->e) expr(s->e.get()); else emit(OP_NIL, 0, l);
                if (!cur->tries.empty()) {
                    // the value waits in a temporary: a finally block may use the stack or jump away
                    int t = newTemp();
                    emit(OP_SET_LOCAL, t, l);
                    unwindTries(0, l);
                    emit(OP_GET_LOCAL, t, l);
                }
                emit(OP_RETURN, 0, l);
                break;
            case SK::Def:
                for (auto& d : s->decos) expr(d.get());
                defLine = s->decos.empty() ? 0 : s->decos[0]->line;
                function(s->name, s->params, s->body, nullptr, l, cur->inClass() || (cur->fn && cur->fn->isMethod && cur->fn->name.rfind("<generic parameters of ", 0) == 0), s->async, s->ann.get());
                if (cur->inClass()) emit(OP_SET_OWNER, cur->classes.back().slot, l);
                for (size_t i = 0; i < s->decos.size(); i++) emit(OP_CALL, 1, l);
                storeName(s->name, l);
                break;
            case SK::Class: classDef(s); break;
            case SK::Import:
                if (s->name == "__future__") for (auto& n : s->names) if (n.rfind("annotations", 0) == 0) futureAnnotations = true;
                emit(OP_IMPORT, nameConst(s->name), l);
                if (s->names.empty() && s->alias.empty() && s->name.find('.') != std::string::npos) {      // import a.b binds a
                    emit(OP_POP, 0, l);
                    emit(OP_IMPORT, nameConst(s->name.substr(0, s->name.find('.'))), l);
                }
                if (s->names.empty()) storeName(s->alias.empty() ? s->name.substr(0, s->name.find('.')) : s->alias, l);
                else if (s->names.size() == 1 && s->names[0] == "*") emit(OP_IMPORT_STAR, 0, l);
                else {
                    for (auto& n : s->names) {
                        size_t sep = n.find('\x01');
                        std::string src = n.substr(0, sep), dst = sep == std::string::npos ? n : n.substr(sep + 1);
                        emit(OP_IMPORT_FROM, nameConst(src), l); storeName(dst, l);
                    }
                    emit(OP_POP, 0, l);
                }
                break;
            case SK::Del: {
                auto one = [&](auto& self, Expr* t) -> void {
                    if (t->k == EK::Tuple || t->k == EK::List) for (auto& x : t->items) self(self, x.get());
                    else if (t->k == EK::Index) { expr(t->a.get()); expr(t->b.get()); emit(OP_DEL_INDEX, 0, l); }
                    else if (t->k == EK::Attr) { expr(t->a.get()); emit(OP_DEL_ATTR, nameConst(t->s), l); }
                    else if (t->k == EK::Slice) { expr(t->a.get()); sliceObject(t); emit(OP_DEL_INDEX, 0, l); }
                    else if (t->k == EK::Name && !cur->classes.empty() && !cur->globals.count(t->s)) { emit(OP_GET_LOCAL, cur->classes.back().slot, l); emit(OP_DEL_ATTR, nameConst(t->s), l); cur->classes.back().members.erase(t->s); }
                    else if (t->k == EK::Name) unsetName(t->s, l, false);
                    else throw VxError("Cannot delete this expression", l);
                };
                one(one, s->e.get());
                break;
            }
            case SK::Assert: {
                expr(s->e.get());
                size_t jf = emit(OP_JUMP_IF_FALSE, 0, l);
                size_t jok = emit(OP_JUMP, 0, l);
                patch(jf, here());
                loadName("AssertionError", l);
                if (s->v) { expr(s->v.get()); emit(OP_CALL, 1, l); } else emit(OP_CALL, 0, l);
                emit(OP_RAISE, 0, l);
                patch(jok, here());
                break;
            }
            case SK::Raise:
                if (s->e && s->v) { expr(s->e.get()); expr(s->v.get()); emit(OP_RAISE, 2, l); }
                else if (s->e) { expr(s->e.get()); emit(OP_RAISE, 0, l); }
                else emit(OP_RAISE, 1, l);          // bare raise: re-raises the error being handled
                break;
            case SK::Try: {
                // [finally: TRY_BEGIN F] [except: TRY_BEGIN H] body [TRY_END] else … JUMP end
                // H: (error on the stack) EXC_SAVE; match the except clauses, EXC_RESTORE; no match → RAISE (on to F)
                // F: (error on the stack) finally; RAISE.   end: [TRY_END F] finally
                bool hasFin = !s->fin.empty();
                size_t fb = 0;
                if (hasFin) { fb = emit(OP_TRY_BEGIN, 0, l); cur->tries.push_back({&s->fin}); }
                if (!s->conds.empty()) {
                    size_t tb = emit(OP_TRY_BEGIN, 0, l);
                    cur->tries.push_back({nullptr});
                    block(s->body);
                    cur->tries.pop_back();
                    emit(OP_TRY_END, 0, l);
                    block(s->orelse);
                    std::vector<size_t> ends{emit(OP_JUMP, 0, l)};
                    patch(tb, here());
                    int outer = newTemp();
                    emit(OP_EXC_SAVE, outer, l);
                    bool catchAll = false;
                    for (size_t i = 0; i < s->conds.size() && !catchAll; i++) {
                        auto& [type, body] = s->conds[i];
                        size_t jf = 0;
                        if (type) { emit(OP_DUP, 0, l); expr(type.get()); emit(OP_EXC_MATCH, 0, l); jf = emit(OP_JUMP_IF_FALSE, 0, l); }
                        else catchAll = true;
                        const std::string* nm = s->names[i].empty() ? nullptr : &s->names[i];
                        if (nm) storeName(*nm, l); else emit(OP_POP, 0, l);
                        cur->tries.push_back({nullptr, outer, nm});
                        block(body);
                        cur->tries.pop_back();
                        emit(OP_EXC_RESTORE, outer, l);
                        if (nm) unsetName(*nm, l, true);         // Python: the name is gone after the except block
                        ends.push_back(emit(OP_JUMP, 0, l));
                        if (type) patch(jf, here());
                    }
                    if (!catchAll) emit(OP_RAISE, 3, l);     // no clause matches: the error goes on
                    for (auto j : ends) patch(j, here());
                } else block(s->body);
                if (hasFin) {
                    cur->tries.pop_back();
                    emit(OP_TRY_END, 0, l);
                    size_t jn = emit(OP_JUMP, 0, l);
                    patch(fb, here());
                    int outer = newTemp(), exc = newTemp();
                    emit(OP_EXC_SAVE, outer, l);
                    emit(OP_SET_LOCAL, exc, l);
                    cur->tries.push_back({nullptr, outer, nullptr});
                    block(s->fin);
                    cur->tries.pop_back();
                    emit(OP_EXC_RESTORE, outer, l);
                    emit(OP_GET_LOCAL, exc, l);
                    emit(OP_RAISE, 3, l);
                    patch(jn, here());
                    block(s->fin);
                }
                break;
            }
        }
    }

    /** Before break/continue/return: leaves the try-blocks down to `level` and runs their finally. */
    void unwindTries(size_t level, int l) {
        if (cur->tries.size() <= level) return;
        if (++unwindDepth > 40) throw VxError("Too many nested finally blocks with jumps", l);
        auto saved = cur->tries;
        for (size_t i = saved.size(); i-- > level;) {
            if (saved[i].restore >= 0) {
                emit(OP_EXC_RESTORE, saved[i].restore, l);
                if (saved[i].unset) unsetName(*saved[i].unset, l, true);
                cur->tries.resize(i);
                continue;
            }
            emit(OP_TRY_END, 0, l);
            cur->tries.resize(i);
            if (saved[i].fin) {
                if (cur->fn->code.size() > 4000000) throw VxError("Script too large", l);       // finally blocks are copied for every jump out of them
                block(*saved[i].fin);
            }
        }
        cur->tries = saved;
        unwindDepth--;
    }
    int unwindDepth = 0;

    /** del name. quiet: end of `except … as name` (the body may have deleted it already). */
    void unsetName(const std::string& n, int l, bool quiet) {
        if (!cur->classes.empty() && !cur->globals.count(n)) {
            if (quiet) { emit(OP_NIL, 0, l); storeName(n, l); }
            emit(OP_GET_LOCAL, cur->classes.back().slot, l);
            emit(OP_DEL_ATTR, nameConst(n), l);
            cur->classes.back().members.erase(n);
            return;
        }
        if (!cur->module && !cur->globals.count(n)) {
            auto it = cur->locals.find(n);
            if (it != cur->locals.end()) {
                if (quiet) { emit(OP_NIL, 0, l); emit(OP_SET_LOCAL, it->second, l); }
                emit(OP_UNSET, it->second, l);
                return;
            }
            int up = resolveUpval(cur, n);
            if (up >= 0) { emit(OP_UNSET_UP, up, l); return; }
        }
        const uint32_t k = nameConst(n);
        if (k >= 0x800000) throw VxError("Script too large", l);
        emit(OP_DEL_GLOBAL, k | (quiet ? 0x800000 : 0), l);
    }

    void sliceObject(Expr* t) {
        for (Expr* x : {t->b.get(), t->c.get(), t->starArgs.get()}) if (x) expr(x); else emit(OP_NIL, 0, t->line);
        emit(OP_BUILD_SLICE, 0, t->line);
    }

    // ------------------------------------------------------------------ async
    void needAsync(int l, const char* what) {
        if (!cur->async) throw VxError(std::string("'") + what + "' outside async function", l);
        cur->fn->isGenerator = true;
        cur->awaits = true;
    }
    void awaitTop(int l) { emit(OP_AWAIT, 0, l); emit(OP_YIELD_FROM, 0, l); }       // value on the stack → its result

    /** Pushes the next item of the asynchronous iterator in `it`; returns where to patch the jump taken at its end. */
    size_t asyncNext(int it, int l) {
        size_t tb = emit(OP_TRY_BEGIN, 0, l);
        emit(OP_GET_LOCAL, it, l);
        emit(OP_INVOKE, 0, l);
        raw(nameConst("__anext__"), l);
        awaitTop(l);
        emit(OP_TRY_END, 0, l);
        size_t ok = emit(OP_JUMP, 0, l);
        patch(tb, here());
        int outer = newTemp();
        emit(OP_EXC_SAVE, outer, l);
        emit(OP_DUP, 0, l);
        emit(OP_GET_GLOBAL, nameConst("StopAsyncIteration"), l);
        emit(OP_EXC_MATCH, 0, l);
        size_t no = emit(OP_JUMP_IF_FALSE, 0, l);
        emit(OP_POP, 0, l);
        emit(OP_EXC_RESTORE, outer, l);
        size_t end = emit(OP_JUMP, 0, l);
        patch(no, here());
        emit(OP_RAISE, 3, l);
        patch(ok, here());
        return end;
    }
    void asyncIter(Expr* src, int it, int l) {
        expr(src);
        emit(OP_INVOKE, 0, l);
        raw(nameConst("__aiter__"), l);
        emit(OP_SET_LOCAL, it, l);
    }
    void asyncFor(Stmt* s) {
        int l = s->line;
        needAsync(l, "async for");
        int it = newTemp();
        asyncIter(s->v.get(), it, l);
        uint32_t start = here();
        cur->loops.push_back({start, {}, {}, cur->tries.size()});
        size_t end = asyncNext(it, l);
        store(s->e.get());
        block(s->body);
        emit(OP_JUMP, start, l);
        patch(end, here());
        endLoop(s->orelse);
    }

    // ------------------------------------------------------------------ private names: __x in class C is _C__x
    static bool isPrivate(const std::string& n) { if (n.rfind("__vxn_", 0) == 0) return false;        // a name of a syntax tree that is no VX name
        return n.size() > 2 && n[0] == '_' && n[1] == '_' && !(n[n.size() - 1] == '_' && n[n.size() - 2] == '_') && n.find('.') == std::string::npos && n.rfind("__with_", 0) != 0 && n.rfind("__match_", 0) != 0 && n.rfind("__eg_", 0) != 0; }
    struct Mangler {
        VM& vm;
        std::string prefix;
        void name(std::string& n, bool variable = false) {
            size_t sep = n.find('\x01');
            if (sep != std::string::npos) { std::string a = n.substr(0, sep), b = n.substr(sep + 1); name(b); n = a + "\x01" + b; return; }
            if (isPrivate(n) && !(variable && vm.globals->find(vm.strv(n)))) n = prefix + n;        // __type and other internal names stay
        }
        void params(std::vector<Param>& ps) { for (auto& p : ps) { name(p.name); expr(p.def.get()); } }
        void expr(Expr* e) {
            if (!e) return;
            if (e->k == EK::Name || e->k == EK::Attr || e->k == EK::Bind) name(e->s, e->k == EK::Name);
            if (e->k == EK::Call) for (auto& o : e->ops) name(o);
            if (e->k == EK::Lambda) params(e->params);
            for (Expr* x : {e->a.get(), e->b.get(), e->c.get(), e->starArgs.get(), e->starKw.get()}) expr(x);
            for (auto& x : e->items) expr(x.get());
            for (auto& x : e->items2) expr(x.get());
            for (auto& x : e->specs) expr(x.get());
            for (auto& f : e->fors) { expr(f.target.get()); expr(f.src.get()); for (auto& c : f.ifs) expr(c.get()); }
        }
        void block(Block& b) { for (auto& s : b) stmt(s.get()); }
        void stmt(Stmt* s) {
            expr(s->e.get()); expr(s->v.get());
            for (auto& t : s->targets) expr(t.get());
            for (auto& d : s->decos) expr(d.get());
            for (auto& n : s->names) name(n);
            if (s->k == SK::Def || s->k == SK::Class) name(s->name);
            if (s->k == SK::Import) name(s->alias);
            if (s->k == SK::Class) { for (auto& p : s->params) expr(p.def.get()); return; }      // its body uses the name of that class
            params(s->params);
            for (auto& [c, b] : s->conds) { expr(c.get()); block(b); }
            block(s->body); block(s->orelse); block(s->fin);
        }
    };

    /** The end of a loop: `else` already belongs to the code around it (its break and continue mean the outer loop). */
    void endLoop(const Block& orelse) {
        Loop lp = std::move(cur->loops.back());
        cur->loops.pop_back();
        block(orelse);
        for (auto b : lp.breaks) patch(b, here());
    }

    /** Class body: ordinary statements whose names are stored as attributes of the class (kept in a temporary slot). */
    void classDef(Stmt* s) {
        int l = s->line;
        {
            size_t u = s->name.find_first_not_of('_');
            if (u != std::string::npos) { Mangler m{vm, "_" + s->name.substr(u)}; m.block(s->body); }
        }
        for (auto& d : s->decos) expr(d.get());
        emit(OP_CLASS, nameConst(qualify(s->name)), l);
        for (auto& b : s->targets) { const bool star = b->k == EK::Star; expr(star ? b->a.get() : b.get()); emit(OP_INHERIT, (star ? 1 : 0) | (&b == &s->targets.back() ? 2 : 0), l); }
        int slot = newTemp();
        emit(OP_SET_LOCAL, slot, l);
        // keyword arguments are evaluated outside the body
        int kwSlot = -1;
        if (!s->params.empty()) {
            kwSlot = newTemp();
            emit(OP_BUILD_DICT, 0, l);
            for (auto& p : s->params) {
                if (p.star == 2) { expr(p.def.get()); emit(OP_DICT_MERGE, 1, l); continue; }
                emit(OP_CONST, nameConst(p.name), l); expr(p.def.get()); emit(OP_DICT_PUT, 0, l);
            }
            emit(OP_SET_LOCAL, kwSlot, l);
        }
        if (kwSlot >= 0 || !s->targets.empty()) {
            emit(OP_GET_LOCAL, slot, l);
            if (kwSlot >= 0) emit(OP_GET_LOCAL, kwSlot, l); else emit(OP_NIL, 0, l);
            emit(OP_CLASS_PREP, 0, l);
        }
        auto loops = std::move(cur->loops);         // break/continue cannot leave the class body
        cur->loops.clear();
        auto tries = std::move(cur->tries);
        cur->tries.clear();
        cur->classes.push_back({slot, {}, qualify(s->name)});
        if (!s->body.empty() && s->body[0]->k == SK::Expr && s->body[0]->e->k == EK::Str) {
            emit(OP_CONST, nameConst(cleanDoc(s->body[0]->e->s)), l);
            storeName("__doc__", l);
        }
        if (annotated(s->body)) { emit(OP_BUILD_DICT, 0, l); storeName("__annotations__", l); }
        for (auto& m : s->body) {
            if (m->k == SK::Return) throw VxError("'return' outside function", m->line);
            stmt(m.get());
        }
        for (auto& n : cur->classes.back().globals) cur->globals.erase(n);
        cur->classes.pop_back();
        cur->loops = std::move(loops);
        cur->tries = std::move(tries);
        emit(OP_GET_LOCAL, slot, l);
        if (kwSlot >= 0) emit(OP_GET_LOCAL, kwSlot, l); else emit(OP_NIL, 0, l);
        emit(OP_CLASS_END, 0, l);
        for (size_t i = 0; i < s->decos.size(); i++) emit(OP_CALL, 1, l);
        storeName(s->name, l);
    }

    /** Name with the classes and functions around it: Class.method, f.<locals>.g */
    std::string qualify(const std::string& name) {
        if (!cur) return name;
        if (cur->inClass()) return cur->classes.back().qual + "." + name;
        if (cur->module) return name;
        const std::string& q = cur->fn->qualname();
        if (const size_t g = q.rfind("<generic parameters of "); g != std::string::npos && q.back() == '>') return q.substr(0, g) + name;
        return q + ".<locals>." + name;
    }
    /** Pushes the value of an annotation; when it cannot be evaluated (a name defined later, a type only a checker knows) its text. */
    void annotation(Expr* type, const std::string& text, int l) {
        if (type->k == EK::Str || type->k == EK::Nil) { expr(type); return; }
        if (futureAnnotations) { emit(OP_CONST, nameConst(text), l); return; }
        emit(OP_GET_GLOBAL, nameConst("__annotation"), l);
        function("__annotation__", {}, {}, type->k == EK::Star ? type->a.get() : type, l, false);
        emit(OP_CONST, nameConst(text), l);
        emit(OP_CALL, 2, l);
    }
    /** Short text of a type for messages and for types that cannot be evaluated. */
    static std::string typeText(const Expr* e) {
        if (!e) return "";
        auto list = [](const std::vector<EP>& v) { std::string s; for (auto& x : v) s += (s.empty() ? "" : ", ") + typeText(x.get()); return s; };
        switch (e->k) {
            case EK::Name: return e->s;
            case EK::Str: return "'" + e->s + "'";
            case EK::Nil: return "None";
            case EK::Num: { std::string s = std::to_string(e->num); return s.substr(0, s.find('.')); }
            case EK::Attr: return typeText(e->a.get()) + "." + e->s;
            case EK::Index: return typeText(e->a.get()) + "[" + typeText(e->b.get()) + "]";
            case EK::Tuple: return list(e->items);
            case EK::List: return "[" + list(e->items) + "]";
            case EK::Star: return "*" + typeText(e->a.get());
            case EK::Bin: return typeText(e->a.get()) + " " + e->s + " " + typeText(e->b.get());
            default: return "...";
        }
    }
    /** Is there a `name: type` in this block (functions and classes inside it do not count)? */
    static bool annotated(const Block& b) {
        for (auto& s : b) {
            if (s->k == SK::Assign && !s->op.empty() && s->ann && s->targets[0]->k == EK::Name) return true;
            if (s->k == SK::Pass && s->e && s->e->k == EK::Name && s->ann) return true;
            if (s->k == SK::Def || s->k == SK::Class) continue;
            if (annotated(s->body) || annotated(s->orelse) || annotated(s->fin)) return true;
            for (auto& c : s->conds) if (annotated(c.second)) return true;
        }
        return false;
    }
    /** `name: type` in a class body or a module → __annotations__[name] = type. */
    void annotate(const std::string& name, Expr* type, const std::string& text, int l) {
        loadName("__annotations__", l);
        emit(OP_CONST, nameConst(name), l);
        annotation(type, text, l);
        emit(OP_SET_INDEX, 0, l);           // a program may have put anything under that name
    }

    static bool hasStar(const Expr* e) { for (auto& x : e->items) if (x && x->k == EK::Star) return true; return false; }
    void starList(const std::vector<EP>& items, int l) {
        size_t k = 0;
        while (k < items.size() && items[k]->k != EK::Star) expr(items[k++].get());
        emit(OP_BUILD_LIST, (uint32_t)k, l);
        for (; k < items.size(); k++) {
            bool star = items[k]->k == EK::Star;
            expr(star ? items[k]->a.get() : items[k].get());
            emit(star ? OP_LIST_EXTEND : OP_LIST_PUSH, 0, l);
        }
    }

    /** Does the body of an async function contain `yield` (→ async generator)? Nested functions do not count. */
    struct YieldFinder {
        bool found = false;
        void expr(Expr* e) {
            if (!e || found || e->k == EK::Lambda || e->k == EK::GenExp) return;
            if (e->k == EK::Yield) { found = true; return; }
            for (Expr* x : {e->a.get(), e->b.get(), e->c.get(), e->starArgs.get(), e->starKw.get()}) expr(x);
            for (auto& x : e->items) expr(x.get());
            for (auto& x : e->items2) expr(x.get());
            for (auto& x : e->specs) expr(x.get());
            for (auto& f : e->fors) { expr(f.src.get()); for (auto& c : f.ifs) expr(c.get()); }
        }
        void stmt(Stmt* s) {
            if (found) return;
            for (auto& d : s->decos) expr(d.get());
            for (auto& t : s->targets) expr(t.get());
            if (s->k == SK::Def || s->k == SK::Class) return;
            expr(s->e.get()); expr(s->v.get());
            for (auto& [c, b] : s->conds) { expr(c.get()); for (auto& x : b) stmt(x.get()); }
            for (auto* b : {&s->body, &s->orelse, &s->fin}) for (auto& x : *b) stmt(x.get());
        }
    };
    static void nameSlots(ObjFunc* fn, FuncState& fs) {
        fn->localNames.resize((size_t)fn->nlocals);
        for (auto& [n, slot] : fs.locals) if (slot < fn->nlocals) fn->localNames[(size_t)slot] = n;
    }

    int defLine = 0;                     // line of the first decorator of the next function
    void function(const std::string& name, const std::vector<Param>& params, const Block& body, Expr* lambdaBody, int line, bool method, bool async = false, Expr* returns = nullptr) {
        const std::string qual = qualify(name);
        // Default values are evaluated in the defining scope
        int nd = 0;
        bool optional = false, kwOnly = false;
        for (auto& p : params) {
            if (p.star) kwOnly = true;
            if (p.def) { expr(p.def.get()); nd++; optional = true; }
            else if (optional && !kwOnly) throw VxError("parameter without a default follows parameter with a default", line);
        }
        if (nd > 255) throw VxError("Too many default values", line);
        ObjFunc* fn = vm.alloc<ObjFunc>();
        uint32_t k = constant(Value::obj(fn));
        fn->name = name;
        fn->globals = vm.compilingGlobals;
        fn->firstLine = defLine ? defLine : line;
        defLine = 0;
        if (qual != name) fn->qual = qual;
        fn->isMethod = method;
        fn->file = file;
        FuncState fs;
        fs.fn = fn;
        fs.enclosing = cur;
        fs.async = async;
        // ordinary parameters in slots 0..n-1, then *args and **kwargs
        int npos = -1, di = 0;
        for (auto& p : params) {
            if (p.star == 1 || p.star == 3) { if (npos >= 0) throw VxError("* may appear only once in the parameters", line); npos = (int)fs.locals.size(); continue; }
            if (p.star) continue;
            if (fs.locals.count(p.name)) throw VxError("Duplicate parameter '" + p.name + "'", line);
            fs.locals[p.name] = (int)fs.locals.size();
            fn->paramNames.push_back(vm.str(p.name));
            fn->defIdx.push_back(p.def ? (int16_t)di++ : (int16_t)-1);
            if (p.posOnly) fn->posOnly = (int)fs.locals.size();
        }
        fn->nparams = (int)fs.locals.size();
        for (auto& p : params) {
            if (!p.star || p.star == 3) continue;
            if (fs.locals.count(p.name)) throw VxError("Duplicate parameter '" + p.name + "'", line);
            int slot = (int)fs.locals.size();
            fs.locals[p.name] = slot;
            if (p.star == 1) fn->varargs = slot; else fn->varkw = slot;
        }
        fn->npos = npos >= 0 ? npos : fn->nparams;
        std::set<std::string> assigned, globs;
        if (lambdaBody) { collectExpr(lambdaBody, assigned); } else collect(body, assigned, globs);
        for (auto& g : globs) if (g[0] != '\x02') fs.globals.insert(g);
        for (auto& n : assigned) if (!globs.count(n) && !globs.count("\x02" + n) && !fs.locals.count(n)) fs.locals[n] = (int)fs.locals.size();
        fs.nslots = fn->nlocals = (int)fs.locals.size();
        if (!body.empty() && body[0]->k == SK::Expr && body[0]->e && body[0]->e->k == EK::Str) fn->doc = vm.str(cleanDoc(body[0]->e->s));
        FuncState* saved = cur;
        cur = &fs;
        if (async) { YieldFinder y; for (auto& s2 : body) y.stmt(s2.get()); fs.yields = y.found; }
        if (lambdaBody) { expr(lambdaBody); emit(OP_RETURN, 0, line); }
        else { block(body); emit(OP_NIL, 0, line); emit(OP_RETURN, 0, line); }
        fn->nlocals = fs.nslots;
        if (async) { fn->isGenerator = true; fn->async = fs.yields ? ObjFunc::AsyncGen : ObjFunc::Coroutine; }
        nameSlots(fn, fs);
        if (fn->varargs < 0 && fn->varkw < 0 && !fn->isGenerator && fn->npos == fn->nparams) fn->fastArgc = fn->nparams;
        cur = saved;
        emit(OP_CLOSURE, k | ((uint32_t)nd << 16), line);
        bool annotated = returns != nullptr;
        for (auto& p : params) annotated |= p.ann != nullptr;
        if (annotated) { annotationsOf(params, returns, line); emit(OP_SET_ANNOT, 0, line); }
    }

    /** A function that builds the __annotations__ of another one; it runs only when somebody asks for them. */
    void annotationsOf(const std::vector<Param>& params, Expr* returns, int line) {
        ObjFunc* fn = vm.alloc<ObjFunc>();
        uint32_t k = constant(Value::obj(fn));
        fn->name = "__annotate__";
        fn->globals = vm.compilingGlobals;
        fn->file = file;
        FuncState fs;
        fs.fn = fn;
        fs.enclosing = cur;
        FuncState* saved = cur;
        cur = &fs;
        emit(OP_BUILD_DICT, 0, line);
        auto put = [&](const std::string& name, Expr* type) {
            if (!type) return;
            emit(OP_CONST, nameConst(name), line);
            annotation(type, typeText(type), line);
            emit(OP_DICT_PUT, 0, line);
        };
        for (auto& p : params) put(p.name, p.ann.get());
        put("return", returns);
        emit(OP_RETURN, 0, line);
        fn->nlocals = fs.nslots;
        fn->fastArgc = 0;
        nameSlots(fn, fs);
        cur = saved;
        emit(OP_CLOSURE, k, line);
    }

    // ------------------------------------------------------------------ expressions
    uint32_t binop(const std::string& o, int l) {
        static const std::unordered_map<std::string, BinOp> ops = {
            {"+", B_ADD}, {"-", B_SUB}, {"*", B_MUL}, {"/", B_DIV}, {"//", B_IDIV}, {"%", B_MOD}, {"**", B_POW}, {"@", B_MATMUL},
            {"&", B_AND}, {"|", B_OR}, {"^", B_XOR}, {"<<", B_SHL}, {">>", B_SHR}};
        if (auto it = ops.find(o); it != ops.end()) return it->second;
        throw VxError("Unknown operator " + o, l);
    }
    uint32_t cmpop(const std::string& o) {
        static const std::unordered_map<std::string, CmpOp> ops = {
            {"<", C_LT}, {">", C_GT}, {"<=", C_LE}, {">=", C_GE}, {"==", C_EQ}, {"!=", C_NE}, {"in", C_IN}, {"is", C_IS}, {"is not", C_IS_NOT}};
        auto it = ops.find(o);
        return it != ops.end() ? it->second : C_NOT_IN;
    }

    /** One instruction for `x op y` / `x op 1` when the operands are local variables or a small number. */
    bool fused(Expr* a, Expr* b, uint32_t op, Op ll, Op lk, int l) {
        const int x = a->k == EK::Name ? localSlot(a->s) : -1;
        if (x < 0 || x > 255) return false;
        if (b->k == EK::Name) {
            const int y = localSlot(b->s);
            if (y < 0 || y > 255) return false;
            emit(ll, (uint32_t)x | (uint32_t)y << 8 | op << 20, l);
            return true;
        }
        if (b->k != EK::Num || !(b->isFloat || std::fabs(b->num) < INT_LIMIT)) return false;
        const uint32_t k = constant(Value::numf(b->num, b->isFloat));
        if (k > 0xFFF) return false;
        emit(lk, (uint32_t)x | k << 8 | op << 20, l);
        return true;
    }

    void expr(Expr* e) {
        int l = e->line;
        switch (e->k) {
            case EK::Num: {
                if (!e->isFloat && std::fabs(e->num) >= INT_LIMIT && !e->s.empty()) {   // exact big integer literal
                    Value big;
                    if (parseBigInt(vm, e->s, big)) { emit(OP_CONST, constant(big), l); break; }
                }
                emit(OP_CONST, constant(Value::numf(e->num, e->isFloat)), l);
                break;
            }
            case EK::Str: emit(OP_CONST, constant(vm.strv(e->s)), l); break;
            case EK::Bytes: emit(OP_CONST, constant(vm.bytes(e->s)), l); break;
            case EK::Bind:      // name := value   (num == 1: the expression's value is True – used by match patterns)
                expr(e->a.get());
                emit(OP_DUP, 0, l);
                storeName(e->s, l);
                if (e->num == 1) { emit(OP_POP, 0, l); emit(OP_TRUE, 0, l); }
                break;
            case EK::Nil: emit(OP_NIL, 0, l); break;
            case EK::True: emit(OP_TRUE, 0, l); break;
            case EK::False: emit(OP_FALSE, 0, l); break;
            case EK::Name: loadName(e->s, l); break;
            case EK::FStr: {
                int n = 0;
                for (size_t i = 0; i < e->items.size(); i++) {
                    if (!e->texts[i].empty()) { emit(OP_CONST, constant(vm.strv(e->texts[i])), l); n++; }
                    expr(e->items[i].get());
                    if (char c = e->convs.size() > i ? e->convs[i] : 0) emit(OP_CONVERT, c == 'r' ? 1 : c == 's' ? 2 : 3, l);
                    if (e->specs.size() > i && e->specs[i]) { expr(e->specs[i].get()); emit(OP_FORMAT, 0xFFFFFE, l); n++; continue; }
                    emit(OP_FORMAT, e->fmts[i].empty() ? 0xFFFFFF : constant(vm.strv(e->fmts[i])), l);
                    n++;
                }
                if (!e->texts.back().empty()) { emit(OP_CONST, constant(vm.strv(e->texts.back())), l); n++; }
                emit(OP_BUILD_STRING, n, l);
                break;
            }
            case EK::List: case EK::Tuple:
                if (hasStar(e)) { starList(e->items, l); if (e->k == EK::Tuple) emit(OP_TO_TUPLE, 0, l); break; }
                for (auto& x : e->items) expr(x.get());
                emit(e->k == EK::List ? OP_BUILD_LIST : OP_BUILD_TUPLE, (uint32_t)e->items.size(), l);
                break;
            case EK::Star: throw VxError("Can't use a starred expression here", l);
            case EK::Set:
                if (hasStar(e)) { starList(e->items, l); emit(OP_TO_SET, 0, l); break; }
                for (auto& x : e->items) expr(x.get());
                emit(OP_BUILD_SET, (uint32_t)e->items.size(), l);
                break;
            case EK::Yield:
                if (cur->module) throw VxError("'yield' outside function", l);
                cur->fn->isGenerator = true;
                cur->yields = true;
                if (e->a) expr(e->a.get()); else emit(OP_NIL, 0, l);
                emit(OP_YIELD, 0, l);           // leaves the value sent in (None) on the stack
                break;
            case EK::Await:
                needAsync(l, "await");
                expr(e->a.get());
                awaitTop(l);
                break;
            case EK::YieldFrom:
                if (cur->module) throw VxError("'yield' outside function", l);
                cur->fn->isGenerator = true;
                expr(e->a.get());
                emit(OP_GET_ITER, 0, l);
                emit(OP_YIELD_FROM, 0, l);      // repeats itself until the inner iterator ends; then None
                break;
            case EK::Dict:
                if (std::any_of(e->items2.begin(), e->items2.end(), [](const EP& k) { return !k; })) {     // {**a, k: v}
                    emit(OP_BUILD_DICT, 0, l);
                    for (size_t i = 0; i < e->items.size(); i++) {
                        if (!e->items2[i]) { expr(e->items[i].get()); emit(OP_DICT_MERGE, 0, l); continue; }
                        expr(e->items2[i].get()); expr(e->items[i].get()); emit(OP_DICT_PUT, 0, l);
                    }
                    break;
                }
                for (size_t i = 0; i < e->items.size(); i++) { expr(e->items2[i].get()); expr(e->items[i].get()); }
                emit(OP_BUILD_DICT, (uint32_t)e->items.size(), l);
                break;
            case EK::Unary:
                expr(e->a.get());
                emit(e->s == "not" ? OP_NOT : e->s == "-" ? OP_NEG : e->s == "~" ? OP_BNOT : OP_POS, 0, l);
                break;
            case EK::Bin: {
                uint32_t op = binop(e->s, l);
                if (fused(e->a.get(), e->b.get(), op, OP_LL_BIN, OP_LK_BIN, l)) break;
                expr(e->a.get());
                if (e->b->k == EK::Num && (e->b->isFloat || std::fabs(e->b->num) < INT_LIMIT)) { uint32_t k = constant(Value::numf(e->b->num, e->b->isFloat)); if (k < 0x100000) { emit(OP_BIN_K, op | (k << 4), l); break; } }
                expr(e->b.get());
                emit(OP_BIN, op, l);
                break;
            }
            case EK::And: { expr(e->a.get()); size_t j = emit(OP_JUMP_IF_FALSE_KEEP, 0, l); emit(OP_POP, 0, l); expr(e->b.get()); patch(j, here()); break; }
            case EK::Or: { expr(e->a.get()); size_t j = emit(OP_JUMP_IF_TRUE_KEEP, 0, l); emit(OP_POP, 0, l); expr(e->b.get()); patch(j, here()); break; }
            case EK::Compare: {
                if (e->ops.size() == 1) {
                    uint32_t c = cmpop(e->ops[0]);
                    if (c <= C_NE && fused(e->items[0].get(), e->items[1].get(), c, OP_LL_CMP, OP_LK_CMP, l)) break;
                    expr(e->items[0].get());
                    if (e->items[1]->k == EK::Num && c <= C_NE && (e->items[1]->isFloat || std::fabs(e->items[1]->num) < INT_LIMIT)) { uint32_t k = constant(Value::numf(e->items[1]->num, e->items[1]->isFloat)); if (k < 0x100000) { emit(OP_CMP_K, c | (k << 4), l); break; } }
                    expr(e->items[1].get());
                    emit(OP_CMP, c, l);
                    break;
                }
                int t = newTemp();
                std::vector<size_t> ends;
                expr(e->items[0].get());
                for (size_t i = 0; i < e->ops.size(); i++) {
                    expr(e->items[i + 1].get());
                    bool last = i + 1 == e->ops.size();
                    if (!last) { emit(OP_DUP, 0, l); emit(OP_SET_LOCAL, t, l); }
                    emit(OP_CMP, cmpop(e->ops[i]), l);
                    if (!last) { ends.push_back(emit(OP_JUMP_IF_FALSE_KEEP, 0, l)); emit(OP_POP, 0, l); emit(OP_GET_LOCAL, t, l); }
                }
                for (auto j : ends) patch(j, here());
                break;
            }
            case EK::Cond: {
                expr(e->c.get());
                size_t jf = emit(OP_JUMP_IF_FALSE, 0, l);
                expr(e->a.get());
                size_t je = emit(OP_JUMP, 0, l);
                patch(jf, here());
                expr(e->b.get());
                patch(je, here());
                break;
            }
            case EK::Call: call(e); break;
            case EK::Index: expr(e->a.get()); expr(e->b.get()); emit(OP_GET_INDEX, 0, l); break;
            case EK::Slice:
                if (!e->a) { sliceObject(e); break; }        // inside x[1:2, 3]
                expr(e->a.get());
                if (e->b) expr(e->b.get()); else emit(OP_NIL, 0, l);
                if (e->c) expr(e->c.get()); else emit(OP_NIL, 0, l);
                if (e->starArgs) expr(e->starArgs.get()); else emit(OP_NIL, 0, l);
                emit(OP_SLICE, 0, l);
                break;
            case EK::Attr:
                if (isSuper(e->a.get())) { loadSelf(l); emit(OP_GET_SUPER, nameConst(e->s), l); break; }
                if (int sl = e->a->k == EK::Name ? localSlot(e->a->s) : -1; sl >= 0 && sl < 0x100) {
                    uint32_t k = nameConst(e->s);
                    if (k < 0x10000) { emit(OP_LOCAL_ATTR, (uint32_t)sl | (k << 8), l); break; }     // self.x
                }
                expr(e->a.get());
                emit(OP_GET_ATTR, nameConst(e->s), l);
                break;
            case EK::Lambda: function("<lambda>", e->params, Block(), e->a.get(), l, false); break;
            case EK::ListComp: case EK::DictComp: case EK::SetComp: case EK::GenExp: comprehension(e, e->k); break;
        }
    }

    /** super() without arguments: the class and the object are those of the method around it. */
    bool isSuper(Expr* e) {
        if (!(e->k == EK::Call && e->a->k == EK::Name && e->a->s == "super" && e->items.empty() && e->ops.empty())) return false;
        // a function made outside of a class whose surroundings define __class__ themselves (attrs builds methods this way)
        if (cur->fn && !cur->module && !cur->fn->paramNames.empty()) for (FuncState* f = cur; f && !f->module; f = f->enclosing) if (f->locals.count("__class__")) {
            for (const std::string& n : {std::string("__class__"), cur->fn->paramNames[0]->s}) { auto x = std::make_unique<Expr>(EK::Name, e->line); x->s = n; e->items.push_back(std::move(x)); }
            return false;
        }
        if (cur->fn) cur->fn->usesClass = true;
        return true;
    }
    void loadSelf(int l) {
        FuncState* m = cur;
        while (m && !m->module && (!m->fn->isMethod || (m->fn->nparams == 0 && m->fn->varargs != 0))) m = m->enclosing;
        if (!m || m->module) { emit(OP_GET_GLOBAL, nameConst("__super_fail"), l); emit(OP_CALL, 0, l); return; }      // RuntimeError when it runs
        if (m->fn->nparams == 0) {                // def f(*args): super().f()
            if (m == cur) emit(OP_GET_LOCAL, 0, l); else for (auto& [n, slot] : m->locals) if (slot == 0) { loadName(n, l); break; }
            emit(OP_CONST, constant(Value::num(0)), l);
            emit(OP_GET_INDEX, 0, l);
        } else if (m == cur) emit(OP_GET_LOCAL, 0, l);
        else loadName(m->fn->paramNames[0]->s, l);
    }

    void call(Expr* e) {
        int l = e->line;
        if (e->a->k == EK::Name && e->a->s == "vars" && e->items.empty() && e->ops.empty()) e->a->s = "locals";         // vars() is locals(); the function vars() would see its own names
        if (isSuper(e)) {               // s = super()
            emit(OP_GET_GLOBAL, nameConst("super"), l);
            emit(OP_NIL, 0, l); emit(OP_GET_SUPER, nameConst(""), l);
            loadSelf(l);
            emit(OP_CALL, 2, l);
            return;
        }
        if (hasStar(e) || std::find(e->ops.begin(), e->ops.end(), "**") != e->ops.end()) {     // f(*a, b, *c, **d, k=1, **e)
            expr(e->a.get());
            starList(e->items, l);
            emit(OP_NIL, 0, l);
            emit(OP_BUILD_DICT, 0, l);
            for (size_t i = 0; i < e->ops.size(); i++) {
                if (e->ops[i] == "**") { expr(e->items2[i].get()); emit(OP_DICT_MERGE, 1, l); continue; }
                emit(OP_BUILD_DICT, 0, l);
                emit(OP_CONST, nameConst(e->ops[i]), l); expr(e->items2[i].get()); emit(OP_DICT_PUT, 0, l);
                emit(OP_DICT_MERGE, 1, l);
            }
            emit(OP_NIL, 0, l);
            emit(OP_CALL_EX, 0, l);
            return;
        }
        // A generator expression that the function reads to the end at once: a list gives the same result faster.
        if (eagerGenArg(e)) {
            if (e->a->k == EK::Attr) {
                expr(e->a->a.get());
                comprehension(e->items[0].get(), EK::ListComp);
                emit(OP_INVOKE, 1, l);
                raw(nameConst(e->a->s), l);
            } else {
                expr(e->a.get());
                comprehension(e->items[0].get(), EK::ListComp);
                emit(OP_CALL, 1, l);
            }
            return;
        }
        if (e->starArgs || e->starKw) {
            // f(a, *items, k=1, **d) → fn, [a], items|None, {k: 1}, d|None, CALL_EX
            expr(e->a.get());
            for (auto& x : e->items) expr(x.get());
            emit(OP_BUILD_LIST, (uint32_t)e->items.size(), l);
            if (e->starArgs) expr(e->starArgs.get()); else emit(OP_NIL, 0, l);
            for (size_t i = 0; i < e->ops.size(); i++) { emit(OP_CONST, nameConst(e->ops[i]), l); expr(e->items2[i].get()); }
            emit(OP_BUILD_DICT, (uint32_t)e->ops.size(), l);
            if (e->starKw) expr(e->starKw.get()); else emit(OP_NIL, 0, l);
            emit(OP_CALL_EX, 0, l);
            return;
        }
        bool kw = !e->ops.empty();
        if (e->a->k == EK::Attr && !kw) {
            // obj.method(args) without creating a bound-method object
            if (isSuper(e->a->a.get())) { loadSelf(l); emit(OP_GET_SUPER, nameConst(e->a->s), l); }
            else {
                expr(e->a->a.get());
                for (auto& x : e->items) expr(x.get());
                emit(OP_INVOKE, (uint32_t)e->items.size(), l);
                raw(nameConst(e->a->s), l);
                return;
            }
        } else expr(e->a.get());
        for (auto& x : e->items) expr(x.get());
        if (kw) {
            for (auto& x : e->items2) expr(x.get());
            ObjList* names = vm.list();
            vm.roots.push_back(Value::obj(names));
            for (auto& n : e->ops) names->v.push_back(vm.strv(n));
            uint32_t k = constant(Value::obj(names));
            vm.roots.pop_back();
            emit(OP_CALL_KW, (uint32_t)e->items.size() | ((uint32_t)e->ops.size() << 12), l);
            raw(k, l);
        } else emit(OP_CALL, (uint32_t)e->items.size(), l);
    }

    /** sum(x for …), list(…), "".join(…): builtins (not redefined by the program) that consume the whole iterator at once. */
    bool eagerGenArg(Expr* e) {
        if (e->items.size() == 1 && e->items[0]->k == EK::GenExp) for (auto& f : e->items[0]->fors) if (f.async) return false;
        if (e->items.size() != 1 || e->items[0]->k != EK::GenExp || !e->ops.empty() || e->starArgs || e->starKw) return false;
        if (e->a->k == EK::Attr) return e->a->s == "join" && e->a->a->k == EK::Str;
        static const std::set<std::string> names = {"sum", "list", "tuple", "set", "frozenset", "sorted", "min", "max", "dict"};
        if (e->a->k != EK::Name || !names.count(e->a->s) || moduleNames.count(e->a->s)) return false;
        if (!cur->classes.empty() && cur->classes.back().members.count(e->a->s)) return false;
        for (FuncState* f = cur; f; f = f->enclosing) if (f->locals.count(e->a->s)) return false;
        return true;
    }

    /** Does the expression create a function (lambda, lazy generator) that could capture a loop variable? */
    bool makesClosure(Expr* e) {
        if (!e) return false;
        if (e->k == EK::Lambda || e->k == EK::GenExp) return true;
        if (e->k == EK::Call && eagerGenArg(e)) {
            Expr* g = e->items[0].get();
            if (makesClosure(e->a.get()) || makesClosure(g->a.get())) return true;
            return forsMakeClosure(g);
        }
        for (Expr* x : {e->a.get(), e->b.get(), e->c.get(), e->starArgs.get(), e->starKw.get()}) if (makesClosure(x)) return true;
        for (auto& x : e->items) if (makesClosure(x.get())) return true;
        for (auto& x : e->items2) if (makesClosure(x.get())) return true;
        for (auto& x : e->specs) if (makesClosure(x.get())) return true;
        return forsMakeClosure(e);
    }
    bool forsMakeClosure(Expr* e) {
        for (auto& f : e->fors) {
            if (makesClosure(f.src.get())) return true;
            for (auto& c : f.ifs) if (makesClosure(c.get())) return true;
        }
        return false;
    }

    /** Comprehensions. Loop variables never leak out. Inside a function the loops run in place with renamed variables (fast);
     *  at module or class level, and when a lambda could capture a loop variable, they run in a function of their own.
     *  `kind` may differ from e->k: a generator expression consumed at once is compiled as a list. */
    void comprehension(Expr* e, EK kind) {
        int l = e->line;
        bool own = kind == EK::GenExp || cur->module || !cur->classes.empty();
        if (!own) {
            own = makesClosure(e->a.get()) || makesClosure(e->b.get());
            for (size_t i = 0; i < e->fors.size() && !own; i++) {
                if (i > 0 && makesClosure(e->fors[i].src.get())) own = true;
                for (auto& c : e->fors[i].ifs) if (makesClosure(c.get())) own = true;
            }
        }
        std::set<std::string> targets;
        for (auto& f : e->fors) collectTarget(f.target.get(), targets);
        if (!own) {
            expr(e->fors[0].src.get());             // the first iterable does not see the loop variables
            firstIter(e, l);
            std::vector<std::pair<std::string, int>> saved;
            std::set<std::string> globs;
            for (auto& n : targets) {
                auto it = cur->locals.find(n);
                saved.push_back({n, it == cur->locals.end() ? -1 : it->second});
                cur->locals[n] = newTemp();
                if (cur->globals.erase(n)) globs.insert(n);
            }
            compLoops(e, kind);
            for (auto& [n, slot] : saved) { if (slot < 0) cur->locals.erase(n); else cur->locals[n] = slot; }
            cur->globals.insert(globs.begin(), globs.end());
            return;
        }
        ObjFunc* fn = vm.alloc<ObjFunc>();
        uint32_t k = constant(Value::obj(fn));
        fn->name = kind == EK::GenExp ? "<genexpr>" : kind == EK::DictComp ? "<dictcomp>" : kind == EK::SetComp ? "<setcomp>" : "<listcomp>";
        fn->globals = vm.compilingGlobals;
        fn->nparams = fn->npos = 1;
        fn->paramNames.push_back(vm.str(".0"));
        fn->defIdx.push_back(-1);
        FuncState fs;
        fs.fn = fn;
        fs.enclosing = cur;
        fs.inlined = kind != EK::GenExp;
        fs.async = cur->async || kind == EK::GenExp;
        fn->file = file;
        fs.nslots = 1;
        for (auto& n : targets) fs.locals[n] = fs.nslots++;
        fn->nlocals = fs.nslots;
        FuncState* savedCur = cur;
        cur = &fs;
        emit(OP_GET_LOCAL, 0, l);
        if (!e->fors[0].async) emit(OP_GET_ITER, 0, l);         // an iterator already, except when a program calls this code with something else
        compLoops(e, kind);
        emit(OP_RETURN, 0, l);
        fn->nlocals = fs.nslots;
        nameSlots(fn, fs);
        if (!fn->isGenerator) fn->fastArgc = 1;
        if (fs.awaits) fn->async = kind == EK::GenExp ? ObjFunc::AsyncGen : ObjFunc::Coroutine;
        cur = savedCur;
        emit(OP_CLOSURE, k, l);
        expr(e->fors[0].src.get());
        firstIter(e, l);
        emit(OP_CALL, 1, l);
        if (fs.awaits && kind != EK::GenExp) { needAsync(l, "asynchronous comprehension"); awaitTop(l); }
    }

    void firstIter(Expr* e, int l) {
        if (!e->fors[0].async) { emit(OP_GET_ITER, 0, l); return; }
        emit(OP_INVOKE, 0, l);
        raw(nameConst("__aiter__"), l);
    }
    /** The loops themselves; the first iterator is on the stack. Leaves the result (None for a generator) on the stack. */
    void compLoops(Expr* e, EK kind) {
        int l = e->line;
        int it = newTemp(), acc = kind == EK::GenExp ? -1 : newTemp();
        emit(OP_SET_LOCAL, it, l);
        if (acc >= 0) { emit(kind == EK::DictComp ? OP_BUILD_DICT : OP_BUILD_LIST, 0, l); emit(OP_SET_LOCAL, acc, l); }
        struct Level { uint32_t start; size_t fi; std::vector<size_t> skips; bool async = false; };
        std::vector<Level> levels;
        for (size_t i = 0; i < e->fors.size(); i++) {
            auto& f = e->fors[i];
            if (i > 0) { it = newTemp(); if (f.async) asyncIter(f.src.get(), it, l); else { expr(f.src.get()); emit(OP_GET_ITER, 0, l); emit(OP_SET_LOCAL, it, l); } }
            uint32_t start = here();
            if (f.async) {
                needAsync(l, "asynchronous comprehension");
                size_t end = asyncNext(it, l);
                store(f.target.get());
                levels.push_back({start, end, {}, true});
                for (auto& c : f.ifs) { expr(c.get()); levels.back().skips.push_back(emit(OP_JUMP_IF_FALSE, 0, l)); }
                continue;
            }
            int vs = f.target->k == EK::Name ? localSlot(f.target->s) : -1;
            size_t fi;
            if (vs >= 0 && vs < 0x1000 && it < 0x1000) { fi = emit(OP_FOR_LOCAL, (uint32_t)it | ((uint32_t)vs << 12), l); raw(0, l); }
            else { fi = emit(OP_FOR_ITER, it, l); raw(0, l); store(f.target.get()); }
            levels.push_back({start, fi, {}});
            for (auto& c : f.ifs) {
                expr(c.get());
                levels.back().skips.push_back(emit(OP_JUMP_IF_FALSE, 0, l));
            }
        }
        if (kind == EK::DictComp) { expr(e->b.get()); expr(e->a.get()); emit(OP_DICT_SET, acc, l); }
        else {
            expr(e->a.get());
            if (kind == EK::GenExp) { cur->fn->isGenerator = true; emit(OP_YIELD, 0, l); emit(OP_POP, 0, l); }
            else emit(OP_LIST_APPEND, acc, l);
        }
        for (size_t i = levels.size(); i-- > 0;) {
            for (size_t j : levels[i].skips) patch(j, here());
            emit(OP_JUMP, levels[i].start, l);
            if (levels[i].async) patch(levels[i].fi, here()); else patchRaw(levels[i].fi + 1, here());
        }
        if (acc >= 0) emit(OP_GET_LOCAL, acc, l); else emit(OP_NIL, 0, l);
        if (kind == EK::SetComp) emit(OP_TO_SET, 0, l);
    }
};

}  // namespace

ObjFunc* compile(VM& vm, const std::string& src, const std::string& name, bool expr, bool scope) {
    vm.checkStack(vm.limits.nativeStack / 4);       // the parser and the compiler recurse too
    if (vm.keepSources && (!vm.fromProgram || name.empty() || name[0] == '<')) vm.sources[name] = src;       // compile(…, "file"): the lines shown are those of the file
    Block b = parseVx(expr ? src.substr(std::min(src.size(), src.find_first_not_of(" \t\n"))) : src);
    if (expr && (b.size() != 1 || b[0]->k != SK::Expr || !b[0]->e)) throw VxError("invalid syntax", b.empty() ? 1 : b.back()->line);
    Compiler c(vm);
    return c.module(b, name, expr, scope);
}

ObjFunc* compileBlock(VM& vm, const Block& b, const std::string& name) {
    Compiler c(vm);
    return c.module(b, name);
}

}  // namespace vx
