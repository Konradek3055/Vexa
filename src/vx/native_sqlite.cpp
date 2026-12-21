// sqlite3: the system's SQLite library, loaded when the module is first imported (standard and trusted profiles).
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include "native.h"

namespace vx {
namespace {

struct Sqlite {
    int (*open)(const char*, void**, int, const char*) = nullptr;
    int (*close)(void*) = nullptr;
    int (*prepare)(void*, const char*, int, void**, const char**) = nullptr;
    int (*step)(void*) = nullptr;
    int (*finalize)(void*) = nullptr;
    int (*reset)(void*) = nullptr;
    int (*bind_count)(void*) = nullptr;
    const char* (*bind_name)(void*, int) = nullptr;
    int (*bind_null)(void*, int) = nullptr;
    int (*bind_int)(void*, int, long long) = nullptr;
    int (*bind_double)(void*, int, double) = nullptr;
    int (*bind_text)(void*, int, const char*, int, void*) = nullptr;
    int (*bind_blob)(void*, int, const void*, int, void*) = nullptr;
    int (*columns)(void*) = nullptr;
    const char* (*column_name)(void*, int) = nullptr;
    int (*column_type)(void*, int) = nullptr;
    long long (*column_int)(void*, int) = nullptr;
    double (*column_double)(void*, int) = nullptr;
    const unsigned char* (*column_text)(void*, int) = nullptr;
    const void* (*column_blob)(void*, int) = nullptr;
    int (*column_bytes)(void*, int) = nullptr;
    const char* (*errmsg)(void*) = nullptr;
    int (*errcode)(void*) = nullptr;
    int (*changes)(void*) = nullptr;
    int (*total_changes)(void*) = nullptr;
    long long (*last_rowid)(void*) = nullptr;
    int (*autocommit)(void*) = nullptr;
    int (*readonly)(void*) = nullptr;
    int (*busy_timeout)(void*, int) = nullptr;
    const char* (*version)() = nullptr;
    int (*limit)(void*, int, int) = nullptr;
    int (*config)(void*, int, ...) = nullptr;
    int (*authorizer)(void*, int (*)(void*, int, const char*, const char*, const char*, const char*), void*) = nullptr;
    void (*progress)(void*, int, int (*)(void*), void*) = nullptr;
    bool ok = false;
    Sqlite() {
#ifdef _WIN32
        HMODULE h = LoadLibraryA("winsqlite3.dll");
        if (!h) h = LoadLibraryA("sqlite3.dll");
        auto sym = [&](const char* n) { return h ? (void*)GetProcAddress(h, n) : nullptr; };
#else
        void* h = nullptr;
        for (const char* n : {"libsqlite3.so.0", "libsqlite3.so", "libsqlite3.dylib", "/data/data/com.termux/files/usr/lib/libsqlite3.so"}) if ((h = dlopen(n, RTLD_NOW))) break;
        auto sym = [&](const char* n) { return h ? dlsym(h, n) : nullptr; };
#endif
        ok = true;
        auto load = [&](auto& f, const char* n) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(sym(n)); if (!f) ok = false; };
        load(open, "sqlite3_open_v2"); load(close, "sqlite3_close_v2"); load(prepare, "sqlite3_prepare_v2"); load(step, "sqlite3_step"); load(finalize, "sqlite3_finalize"); load(reset, "sqlite3_reset");
        load(bind_count, "sqlite3_bind_parameter_count"); load(bind_name, "sqlite3_bind_parameter_name"); load(bind_null, "sqlite3_bind_null"); load(bind_int, "sqlite3_bind_int64"); load(bind_double, "sqlite3_bind_double");
        load(bind_text, "sqlite3_bind_text"); load(bind_blob, "sqlite3_bind_blob"); load(columns, "sqlite3_column_count"); load(column_name, "sqlite3_column_name"); load(column_type, "sqlite3_column_type");
        load(column_int, "sqlite3_column_int64"); load(column_double, "sqlite3_column_double"); load(column_text, "sqlite3_column_text"); load(column_blob, "sqlite3_column_blob"); load(column_bytes, "sqlite3_column_bytes");
        load(errmsg, "sqlite3_errmsg"); load(errcode, "sqlite3_extended_errcode"); load(changes, "sqlite3_changes"); load(total_changes, "sqlite3_total_changes"); load(last_rowid, "sqlite3_last_insert_rowid");
        load(autocommit, "sqlite3_get_autocommit"); load(readonly, "sqlite3_stmt_readonly"); load(busy_timeout, "sqlite3_busy_timeout"); load(version, "sqlite3_libversion"); load(limit, "sqlite3_limit");
        load(config, "sqlite3_db_config"); load(authorizer, "sqlite3_set_authorizer"); load(progress, "sqlite3_progress_handler");
    }
};
Sqlite& lib() { static Sqlite s; return s; }

struct Dbs {
    std::unordered_map<int64_t, void*> db;
    std::unordered_map<int64_t, std::pair<void*, int64_t>> st;        // statement, its database
    int64_t next = 1;
    ~Dbs() { for (auto& [i, s] : st) lib().finalize(s.first); for (auto& [i, d] : db) lib().close(d); }
};
Dbs& dbs(VM& vm) { auto& p = vm.nativeState["sqlite"]; if (!p) p = std::make_shared<Dbs>(); return *(Dbs*)p.get(); }
void* dbOf(VM& vm, Value v) { auto& d = dbs(vm).db; auto it = d.find(vm.intArg(v, "db")); if (it == d.end()) vm.fail("ValueError", "Cannot operate on a closed database."); return it->second; }
void* stOf(VM& vm, Value v) { auto& d = dbs(vm).st; auto it = d.find(vm.intArg(v, "statement")); if (it == d.end()) vm.fail("ValueError", "Cannot operate on a closed cursor."); return it->second.first; }
/** The VX side turns ("sqlite", code, text) into sqlite3.OperationalError and friends. */
[[noreturn]] void dbFail(VM& vm, void* db) {
    Value args[1] = {tuple(vm, {vm.strv("sqlite"), Value::num(lib().errcode(db)), vm.strv(lib().errmsg(db))})};
    vm.throwValue(vm.callValue(Value::obj(vm.errClasses["RuntimeError"]), 1, args));
}
/** ATTACH opens other files: allowed only when file access is not limited to folders. */
int authorize(void* p, int action, const char* file, const char*, const char*, const char*) {
    auto& vm = *(VM*)p;
    if (action != 24 || !file || !*file || std::string(file) == ":memory:") return 0;      // SQLITE_ATTACH
    return vm.policy.read && vm.policy.write && vm.policy.readRoots.empty() && vm.policy.writeRoots.empty() ? 0 : 1;
}
int tooLong(void* p) { auto& vm = *(VM*)p; vm.instructionsLeft -= 1000; return vm.instructionsLeft < 0; }

}  // namespace

void installSqlite(VM& vm) {
    if (!lib().ok) vm.fail("ImportError", "sqlite3 needs the SQLite library of the system (libsqlite3)");
    ObjDict* m = vm.module("_sqlite3");
    m->set(vm.strv("version"), vm.strv(lib().version()));
    auto def = [&](const char* n, int k, NativeFn f) { put(vm, m, n, [n, k, f = std::move(f)](VM& vm, int argc, Value* a, const KwArgs* kw) { needArgs(vm, n, argc, k, k); return f(vm, argc, a, kw); }); };
    def("open", 2, [](VM& vm, int, Value* a, const KwArgs*) {
        const std::string p = pathArg(vm, a[0], "connect");
        if (p.rfind("file:", 0) == 0) vm.fail("ValueError", "sqlite3: file: addresses are not supported");
        if (p != ":memory:" && !p.empty()) { vm.checkRead(p); vm.checkWrite(p); }
        void* db = nullptr;
        if (lib().open(p.c_str(), &db, 0x2 | 0x4 | 0x10000, nullptr) != 0) {
            const std::string t = db ? lib().errmsg(db) : "out of memory";
            if (db) lib().close(db);
            Value args[1] = {tuple(vm, {vm.strv("sqlite"), Value::num(14), vm.strv(t)})};
            vm.throwValue(vm.callValue(Value::obj(vm.errClasses["RuntimeError"]), 1, args));
        }
        lib().busy_timeout(db, (int)(vm.numArg(a[1], "timeout") * 1000));
        lib().config(db, 1005, 0, nullptr);         // extensions (native code) cannot be loaded
        if (!vm.policy.readRoots.empty() || !vm.policy.writeRoots.empty()) lib().limit(db, 7, 0);     // no other files: ATTACH, VACUUM INTO
        lib().authorizer(db, authorize, &vm);
        lib().progress(db, 10000, tooLong, &vm);
        auto& d = dbs(vm);
        d.db[d.next] = db;
        return Value::num((double)d.next++);
    });
    def("close", 1, [](VM& vm, int, Value* a, const KwArgs*) {
        auto& d = dbs(vm);
        const int64_t id = vm.intArg(a[0], "db");
        auto it = d.db.find(id);
        if (it == d.db.end()) return Value::nil();
        for (auto s = d.st.begin(); s != d.st.end();) if (s->second.second == id) { lib().finalize(s->second.first); s = d.st.erase(s); } else ++s;
        lib().close(it->second);
        d.db.erase(it);
        return Value::nil();
    });
    // prepare(db, sql, offset) → (statement or None, offset of the rest, column names, changes data?, parameter names)
    def("prepare", 3, [](VM& vm, int, Value* a, const KwArgs*) {
        void *db = dbOf(vm, a[0]), *st = nullptr;
        const std::string sql = strArg(vm, a[1], "execute");
        const int64_t off = vm.intArg(a[2], "offset");
        if (off < 0 || off > (int64_t)sql.size()) vm.fail("ValueError", "bad offset");
        const char* rest = nullptr;
        if (lib().prepare(db, sql.c_str() + off, -1, &st, &rest) != 0) dbFail(vm, db);
        const Value end = Value::num((double)(rest - sql.c_str()));
        if (!st) return tuple(vm, {Value::nil(), end, Value::nil(), Value::boolean(false), Value::nil()});
        auto& d = dbs(vm);
        d.st[d.next] = {st, vm.intArg(a[0], "db")};
        const Value id = Value::num((double)d.next++);
        ObjList *cols = vm.list(), *names = vm.list();
        for (int i = 0; i < lib().columns(st); i++) cols->v.push_back(vm.strv(lib().column_name(st, i)));
        for (int i = 1; i <= lib().bind_count(st); i++) { const char* n = lib().bind_name(st, i); names->v.push_back(n ? vm.strv(n) : Value::nil()); }
        return tuple(vm, {id, end, Value::obj(cols), Value::boolean(!lib().readonly(st)), Value::obj(names)});
    });
    def("bind", 3, [](VM& vm, int, Value* a, const KwArgs*) {
        void* st = stOf(vm, a[0]);
        const int i = (int)vm.intArg(a[1], "index");
        const Value v = unbox(a[2]);
        void* copy = (void*)-1;                     // SQLITE_TRANSIENT: SQLite makes its own copy
        int r = 0;
        if (v.isNil()) r = lib().bind_null(st, i);
        else if (v.isBool()) r = lib().bind_int(st, i, v.b);
        else if (isType(v, OT::Str)) { auto& s = ((ObjStr*)v.o)->s; r = lib().bind_text(st, i, s.data(), (int)s.size(), copy); }
        else if (isType(v, OT::Bytes)) { auto& s = ((ObjBytes*)v.o)->data; r = lib().bind_blob(st, i, s.data(), (int)s.size(), copy); }
        else if (v.isNum() && v.fl) r = lib().bind_double(st, i, v.n);
        else if (isIntLike(v)) {
            if (v.isObj() && (vm.compare(v, bigNum(vm, INT64_MAX)) > 0 || vm.compare(v, bigNum(vm, INT64_MIN)) < 0)) vm.fail("OverflowError", "Python int too large to convert to SQLite INTEGER");
            r = lib().bind_int(st, i, v.isNum() ? (long long)v.n : std::stoll(bigToString(v)));
        } else return Value::boolean(false);
        return Value::boolean(r == 0);
    });
    def("step", 2, [](VM& vm, int, Value* a, const KwArgs*) {        // the next row as a tuple, or None at the end
        void *st = stOf(vm, a[0]), *db = dbOf(vm, a[1]);
        int r;
        r = lib().step(st);
        if (r == 101) return Value::nil();
        if (r != 100) { lib().reset(st); if (vm.instructionsLeft < 0) vm.budget(1); dbFail(vm, db); }
        ObjList* l = vm.list();
        l->tuple = true;
        for (int i = 0; i < lib().columns(st); i++) switch (lib().column_type(st, i)) {
            case 1: l->v.push_back(bigNum(vm, lib().column_int(st, i))); break;
            case 2: l->v.push_back(Value::fnum(lib().column_double(st, i))); break;
            case 3: { const char* t = (const char*)lib().column_text(st, i); l->v.push_back(vm.text(std::string(t, (size_t)lib().column_bytes(st, i)))); break; }
            case 4: { const char* t = (const char*)lib().column_blob(st, i); l->v.push_back(vm.bytes(t ? std::string(t, (size_t)lib().column_bytes(st, i)) : "")); break; }
            default: l->v.push_back(Value::nil());
        }
        return Value::obj(l);
    });
    def("finalize", 1, [](VM& vm, int, Value* a, const KwArgs*) { auto& d = dbs(vm).st; auto it = d.find(vm.intArg(a[0], "statement")); if (it != d.end()) { lib().finalize(it->second.first); d.erase(it); } return Value::nil(); });
    def("info", 1, [](VM& vm, int, Value* a, const KwArgs*) { void* db = dbOf(vm, a[0]); return tuple(vm, {Value::num(lib().changes(db)), Value::num(lib().total_changes(db)), bigNum(vm, lib().last_rowid(db)), Value::boolean(!lib().autocommit(db))}); });
}

}  // namespace vx
