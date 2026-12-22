// Files, folders, environment, clocks and other programs (standard and trusted profiles). Every function checks VM::policy.
#include "native.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <io.h>
#include <process.h>
#include <fcntl.h>
#include <sys/stat.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/utsname.h>
#include <unistd.h>
#ifndef __ANDROID__
extern char** environ;
#endif
#endif

namespace vx {

namespace fs = std::filesystem;
namespace {

fs::path P(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string U(const fs::path& p) { auto s = p.generic_u8string(); return std::string(s.begin(), s.end()); }
std::string native_(const fs::path& p) { auto s = p.u8string(); return std::string(s.begin(), s.end()); }

/** Is `path` inside one of the folders? Symbolic links are resolved first. */
bool inside(const std::string& path, const std::vector<std::string>& roots) {
    std::error_code ec;
    fs::path p = fs::weakly_canonical(fs::absolute(P(path), ec), ec);
    if (ec) return false;
    for (auto& r : roots) {
        fs::path b = fs::weakly_canonical(fs::absolute(P(r), ec), ec);
        if (ec) continue;
        auto x = p.begin();
        bool ok = true;
        for (const fs::path part : b) { if (part.empty()) continue; if (x == p.end() || *x != part) { ok = false; break; } ++x; }
        if (ok) return true;
    }
    return false;
}

struct File { FILE* f = nullptr; bool canRead = false, canWrite = false; int last = 0; bool dirty = false; };     // last: 1 = read, 2 = write (C needs a seek between them)
struct FileTable {
    std::unordered_map<int, File> open;
    int next = 3;
    ~FileTable() { for (auto& [id, f] : open) fclose(f.f); }
};
FileTable& files(VM& vm) {
    auto& p = vm.nativeState["files"];
    if (!p) p = std::make_shared<FileTable>();
    return *(FileTable*)p.get();
}
File& fileOf(VM& vm, Value v, int dir) {
    auto& t = files(vm).open;
    auto it = t.find((int)vm.intArg(v, "file"));
    if (it == t.end()) vm.fail("ValueError", "I/O operation on closed file.");
    File& f = it->second;
    if (dir && f.last && f.last != dir) fseek(f.f, 0, SEEK_CUR);
    if (dir) f.last = dir;
    f.dirty |= dir == 2;
    return f;
}
/** 0, 1 and 2 are the standard streams of the process. */
bool std_(VM& vm, Value v) { const int64_t n = vm.intArg(v, "file"); return n >= 0 && n < 3; }
int sysFd(VM& vm, Value v) {
    if (std_(vm, v)) { fflush(stdout); return (int)v.n(); }
    auto& t = files(vm).open;
    auto it = t.find((int)vm.intArg(v, "file"));
    if (it == t.end()) osFail(vm, EBADF);
    if (it->second.dirty) { fflush(it->second.f); it->second.dirty = false; }
#ifdef _WIN32
    return _fileno(it->second.f);
#else
    return fileno(it->second.f);
#endif
}
Value newFd(VM& vm, int fd, bool rd, bool wr) {
#ifdef _WIN32
    FILE* f = _fdopen(fd, rd && wr ? "r+b" : wr ? "wb" : "rb");
#else
    FILE* f = fdopen(fd, rd && wr ? "r+b" : wr ? "wb" : "rb");
#endif
    if (!f) osFail(vm, errno);
    setvbuf(f, nullptr, _IONBF, 0);         // os.read() and os.write() work on the descriptor itself
    auto& t = files(vm);
    t.open[t.next] = {f, rd, wr, 0};
    return Value::num(t.next++);
}
/** What a program wrote is visible to its next file operation even when it forgot close(): open(p, "w").write(x); open(p).read() */
void settle(VM& vm) {
    auto it = vm.nativeState.find("files");
    if (it == vm.nativeState.end() || !it->second) return;
    for (auto& [id, f] : ((FileTable*)it->second.get())->open) if (f.dirty) { fflush(f.f); f.dirty = false; }
}
FILE* openPath(const std::string& p, const std::string& mode) {
#ifdef _WIN32
    return _wfopen(P(p).c_str(), std::wstring(mode.begin(), mode.end()).c_str());
#else
    return fopen(p.c_str(), (mode + "e").c_str());
#endif
}
int64_t tell64(FILE* f) {
#ifdef _WIN32
    return _ftelli64(f);
#else
    return (int64_t)ftello(f);
#endif
}
int seek64(FILE* f, int64_t p, int w) {
#ifdef _WIN32
    return _fseeki64(f, p, w);
#else
    return fseeko(f, (off_t)p, w);
#endif
}

double fileTime(fs::file_time_type t) {
    using namespace std::chrono;
    auto s = time_point_cast<system_clock::duration>(t - fs::file_time_type::clock::now() + system_clock::now());
    return duration<double>(s.time_since_epoch()).count();
}

Value statOf(VM& vm, const std::string& p, bool follow) {
    // mode, size, mtime, atime, ctime, inode, links, uid, gid, dev
#ifdef _WIN32
    std::error_code ec;
    fs::file_status st = follow ? fs::status(P(p), ec) : fs::symlink_status(P(p), ec);
    if (ec || st.type() == fs::file_type::not_found) osFail(vm, ENOENT, p);
    int mode = (int)st.permissions() & 0777;
    mode |= st.type() == fs::file_type::directory ? 0040000 : st.type() == fs::file_type::symlink ? 0120000 : 0100000;
    double size = st.type() == fs::file_type::regular ? (double)fs::file_size(P(p), ec) : 0;
    double mt = fileTime(fs::last_write_time(P(p), ec));
    return tuple(vm, {Value::num(mode), Value::num(size), Value::fnum(mt), Value::fnum(mt), Value::fnum(mt), Value::num(0), Value::num(1), Value::num(0), Value::num(0), Value::num(0)});
#else
    struct stat s;
    if ((follow ? stat(p.c_str(), &s) : lstat(p.c_str(), &s)) != 0) osFail(vm, errno, p);
#ifdef __APPLE__
    const auto &m = s.st_mtimespec, &a = s.st_atimespec, &c = s.st_ctimespec;
#else
    const auto &m = s.st_mtim, &a = s.st_atim, &c = s.st_ctim;
#endif
    auto t = [](const timespec& x) { return Value::fnum((double)x.tv_sec + (double)x.tv_nsec / 1e9); };
    return tuple(vm, {Value::num(s.st_mode), bigNum(vm, (int64_t)s.st_size), t(m), t(a), t(c), bigNum(vm, (int64_t)s.st_ino), Value::num((double)s.st_nlink), Value::num(s.st_uid), Value::num(s.st_gid), bigNum(vm, (int64_t)s.st_dev)});
#endif
}

void check(VM& vm, const std::error_code& ec, const std::string& p) {
    if (!ec) return;
#ifdef _WIN32
    osFail(vm, ec.default_error_condition().value(), p);
#else
    osFail(vm, ec.value(), p);
#endif
}

void installFs(VM& vm) {
    ObjDict* m = vm.module("fs");
    auto slurp = [](VM& vm, const std::string& p) {
        vm.checkRead(p);
        std::error_code ec;
        if (fs::is_directory(P(p), ec)) osFail(vm, EISDIR, p);
        FILE* f = openPath(p, "rb");
        if (!f) osFail(vm, errno, p);
        std::string d;
        char buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) { d.append(buf, n); if (d.size() > vm.limits.maxString) { fclose(f); vm.fail("OSError", "File too large: " + p); } }
        fclose(f);
        return d;
    };
    auto spit = [](VM& vm, const std::string& p, const std::string& d, const char* mode) {
        vm.checkWrite(p);
        FILE* f = openPath(p, mode);
        if (!f) osFail(vm, errno, p);
        const bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
        if ((fclose(f) != 0) || !ok) osFail(vm, errno ? errno : EIO, p);
        return Value::nil();
    };
    put(vm, m, "read_text", [slurp](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "read_text", argc, 1, 1); return vm.text(slurp(vm, pathArg(vm, a[0], "fs.read_text"))); });
    put(vm, m, "read_bytes", [slurp](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "read_bytes", argc, 1, 1); return vm.bytes(slurp(vm, pathArg(vm, a[0], "fs.read_bytes"))); });
    put(vm, m, "write_text", [spit](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "write_text", argc, 2, 2); return spit(vm, pathArg(vm, a[0], "fs.write_text"), strArg(vm, a[1], "fs.write_text"), "wb"); });
    put(vm, m, "write_bytes", [spit](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "write_bytes", argc, 2, 2); return spit(vm, pathArg(vm, a[0], "fs.write_bytes"), bytesArg(vm, a[1], "fs.write_bytes"), "wb"); });
    put(vm, m, "append_text", [spit](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "append_text", argc, 2, 2); return spit(vm, pathArg(vm, a[0], "fs.append_text"), strArg(vm, a[1], "fs.append_text"), "ab"); });
    auto test = [&](const char* n, bool (*fn)(const fs::path&, std::error_code&)) {
        put(vm, m, n, [n, fn](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, n, argc, 1, 1); auto p = pathArg(vm, a[0], n); vm.checkRead(p); std::error_code ec; return Value::boolean(fn(P(p), ec)); });
    };
    test("exists", [](const fs::path& p, std::error_code& ec) { return fs::exists(p, ec); });
    test("is_file", [](const fs::path& p, std::error_code& ec) { return fs::is_regular_file(p, ec); });
    test("is_dir", [](const fs::path& p, std::error_code& ec) { return fs::is_directory(p, ec); });
    test("is_link", [](const fs::path& p, std::error_code& ec) { return fs::is_symlink(p, ec); });
    put(vm, m, "size", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "size", argc, 1, 1); auto p = pathArg(vm, a[0], "fs.size"); vm.checkRead(p); std::error_code ec; auto n = fs::file_size(P(p), ec); check(vm, ec, p); return bigNum(vm, (int64_t)n); });
    put(vm, m, "list_dir", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "list_dir", argc, 0, 1);
        std::string p = argc ? pathArg(vm, a[0], "fs.list_dir") : ".";
        vm.checkRead(p);
        std::error_code ec;
        fs::directory_iterator it(P(p), ec);
        check(vm, ec, p);
        std::vector<std::string> names;
        for (; it != fs::directory_iterator(); it.increment(ec)) { if (ec) check(vm, ec, p); names.push_back(U(it->path().filename())); if (names.size() > vm.limits.maxCollection) vm.error("fs.list_dir: too many entries"); }
        std::sort(names.begin(), names.end());
        ObjList* l = vm.list();
        for (auto& n : names) l->v.push_back(vm.strv(n));
        return Value::obj(l);
    });
    put(vm, m, "mkdir", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "mkdir", argc, 1, 1); auto p = pathArg(vm, a[0], "fs.mkdir"); vm.checkWrite(p); std::error_code ec; fs::create_directories(P(p), ec); check(vm, ec, p); return Value::nil(); });
    put(vm, m, "remove", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "remove", argc, 1, 1);
        auto p = pathArg(vm, a[0], "fs.remove");
        vm.checkWrite(p);
        std::error_code ec;
        const auto st = fs::symlink_status(P(p), ec);
        if (st.type() == fs::file_type::not_found) osFail(vm, ENOENT, p);
        if (st.type() == fs::file_type::directory) osFail(vm, EISDIR, p);         // no recursive delete by accident
        fs::remove(P(p), ec);
        check(vm, ec, p);
        return Value::nil();
    });
    put(vm, m, "rename", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "rename", argc, 2, 2);
        auto p = pathArg(vm, a[0], "fs.rename"), q = pathArg(vm, a[1], "fs.rename");
        vm.checkWrite(p); vm.checkWrite(q);
        std::error_code ec; fs::rename(P(p), P(q), ec); check(vm, ec, p);
        return Value::nil();
    });
}

void installOs(VM& vm) {
    ObjDict* m = vm.module("_os");
    auto def = [&](const char* n, int lo, int hi, NativeFn f) { put(vm, m, n, [n, lo, hi, f = std::move(f)](VM& vm, int argc, Value* a, const KwArgs* kw) { needArgs(vm, n, argc, lo, hi); return f(vm, argc, a, kw); }); };
    // ---- open files
    def("fopen", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        const std::string p = pathArg(vm, a[0], "open"), mode = strArg(vm, a[1], "open");       // rb wb ab xb, with +
        const bool plus = mode.find('+') != std::string::npos, rd = mode[0] == 'r' || plus, wr = mode[0] != 'r' || plus;
        if (rd) vm.checkRead(p);
        if (wr) vm.checkWrite(p);
        std::error_code ec;
        if (fs::is_directory(P(p), ec)) osFail(vm, EISDIR, p);
        if (files(vm).open.size() > 4000) osFail(vm, EMFILE, p);
        FILE* f = nullptr;
        if (mode[0] == 'x') {
#ifdef _WIN32
            int fd = _wopen(P(p).c_str(), _O_CREAT | _O_EXCL | _O_RDWR | _O_BINARY, _S_IREAD | _S_IWRITE);
            if (fd < 0) osFail(vm, errno, p);
            f = _fdopen(fd, plus ? "w+b" : "wb");
#else
            int fd = ::open(p.c_str(), O_CREAT | O_EXCL | O_RDWR | O_CLOEXEC, 0666);
            if (fd < 0) osFail(vm, errno, p);
            f = fdopen(fd, plus ? "w+b" : "wb");
#endif
        } else f = openPath(p, mode);
        if (!f) osFail(vm, errno, p);
        auto& t = files(vm);
        t.open[t.next] = {f, rd, wr, 0};
        return Value::num(t.next++);
    });
    def("fread", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        File& f = fileOf(vm, a[0], 1);
        const int64_t want = a[1].isNil() ? -1 : vm.intArg(a[1], "read");
        std::string d;
        char buf[65536];
        while (want < 0 || (int64_t)d.size() < want) {
            const size_t n = fread(buf, 1, want < 0 ? sizeof buf : (size_t)std::min<int64_t>((int64_t)sizeof buf, want - (int64_t)d.size()), f.f);
            if (!n) break;
            d.append(buf, n);
            if (d.size() > vm.limits.maxString) vm.fail("MemoryError", "file too large to read at once");
        }
        if (ferror(f.f)) { clearerr(f.f); osFail(vm, EIO); }
        return vm.bytes(std::move(d));
    });
    def("freadline", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {          // up to and with "\n", or `limit` bytes
        File& f = fileOf(vm, a[0], 1);
        const int64_t limit = a[1].isNil() ? -1 : vm.intArg(a[1], "readline");
        std::string d;
        char buf[4096];
        while (limit < 0 || (int64_t)d.size() < limit) {
            const int room = limit < 0 ? (int)sizeof buf : (int)std::min<int64_t>((int64_t)sizeof buf, limit - (int64_t)d.size() + 1);
            // fgets loses zero bytes, so read by hand
            int n = 0, c = 0;
            while (n < room - 1 && (c = getc(f.f)) != EOF) { buf[n++] = (char)c; if (c == '\n') break; }
            d.append(buf, (size_t)n);
            if (c == '\n' || c == EOF || n == 0) break;
            if (d.size() > vm.limits.maxString) vm.fail("MemoryError", "line too long");
        }
        return vm.bytes(std::move(d));
    });
    def("fwrite", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        File& f = fileOf(vm, a[0], 2);
        const std::string& d = bytesArg(vm, a[1], "write");
        if (fwrite(d.data(), 1, d.size(), f.f) != d.size()) osFail(vm, errno ? errno : EIO);
        return Value::num((double)d.size());
    });
    def("fflush", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { if (fflush(fileOf(vm, a[0], 0).f) != 0) osFail(vm, errno); return Value::nil(); });
    def("fseek", 3, 3, [](VM& vm, int, Value* a, const KwArgs*) {
        File& f = fileOf(vm, a[0], 0);
        const int64_t w = vm.intArg(a[2], "seek");
        if (w < 0 || w > 2) vm.fail("ValueError", "invalid whence (" + std::to_string(w) + ", should be 0, 1 or 2)");
        if (seek64(f.f, vm.intArg(a[1], "seek"), w == 0 ? SEEK_SET : w == 1 ? SEEK_CUR : SEEK_END) != 0) osFail(vm, errno);
        f.last = 0;
        return bigNum(vm, tell64(f.f));
    });
    def("ftell", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { return bigNum(vm, tell64(fileOf(vm, a[0], 0).f)); });
    def("ftruncate", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        File& f = fileOf(vm, a[0], 0);
        fflush(f.f);
#ifdef _WIN32
        if (_chsize_s(_fileno(f.f), vm.intArg(a[1], "truncate")) != 0) osFail(vm, errno);
#else
        if (ftruncate(fileno(f.f), (off_t)vm.intArg(a[1], "truncate")) != 0) osFail(vm, errno);
#endif
        return a[1];
    });
    // os.open() and friends. The numbers are handles of this VM, not of the process: a program cannot reach files of its host.
    def("fd_open", 3, 3, [](VM& vm, int, Value* a, const KwArgs*) {
        const std::string p = pathArg(vm, a[0], "open");
        const int64_t flags = vm.intArg(a[1], "open"), mode = vm.intArg(a[2], "open");
        const int access = (int)(flags & 3);
        const bool rd = access != 1, wr = access != 0 || (flags & (64 | 512));
        if (rd) vm.checkRead(p);
        if (wr) vm.checkWrite(p);
        if (files(vm).open.size() > 4000) osFail(vm, EMFILE, p);
#ifdef _WIN32
        int f = (access == 0 ? _O_RDONLY : access == 1 ? _O_WRONLY : _O_RDWR) | _O_BINARY | _O_NOINHERIT;
        if (flags & 64) f |= _O_CREAT;
        if (flags & 128) f |= _O_EXCL;
        if (flags & 512) f |= _O_TRUNC;
        if (flags & 1024) f |= _O_APPEND;
        const int fd = _wopen(P(p).c_str(), f, mode & 0200 ? _S_IREAD | _S_IWRITE : _S_IREAD);
#else
        int f = (access == 0 ? O_RDONLY : access == 1 ? O_WRONLY : O_RDWR) | O_CLOEXEC;
        if (flags & 64) f |= O_CREAT;
        if (flags & 128) f |= O_EXCL;
        if (flags & 512) f |= O_TRUNC;
        if (flags & 1024) f |= O_APPEND;
        if (flags & 2048) f |= O_NONBLOCK;
        if (flags & 65536) f |= O_DIRECTORY;
        if (flags & 131072) f |= O_NOFOLLOW;
        const int fd = ::open(p.c_str(), f, (mode_t)mode);
#endif
        if (fd < 0) osFail(vm, errno, p);
        return newFd(vm, fd, rd, access != 0);
    });
    def("fd_pipe", 0, 0, [](VM& vm, int, Value*, const KwArgs*) {
        int p[2];
#ifdef _WIN32
        if (_pipe(p, 65536, _O_BINARY | _O_NOINHERIT) != 0) osFail(vm, errno);
#else
        if (pipe(p) != 0) osFail(vm, errno);
        for (int x : p) fcntl(x, F_SETFD, FD_CLOEXEC);
#endif
        const Value r = newFd(vm, p[0], true, false), w = newFd(vm, p[1], false, true);
        return tuple(vm, {r, w});
    });
    def("fd_dup", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        const int fd = sysFd(vm, a[0]);
        File f = std_(vm, a[0]) ? File{nullptr, fd == 0, fd != 0} : fileOf(vm, a[0], 0);
#ifndef _WIN32
        if (fd < 3) { const int how = fcntl(fd, F_GETFL) & O_ACCMODE; f.canRead = how != O_WRONLY; f.canWrite = how != O_RDONLY; }
#endif
#ifdef _WIN32
        const int n = _dup(fd);
#else
        const int n = fcntl(fd, F_DUPFD_CLOEXEC, 3);
#endif
        if (n < 0) osFail(vm, errno);
        return newFd(vm, n, f.canRead, f.canWrite);
    });
    // dup2(): the target is an open file of the program, or a standard stream when the process belongs to the program (the vx command)
    def("fd_dup2", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        const int from = sysFd(vm, a[0]);
        if (std_(vm, a[1]) && !vm.ownsProcess) osFail(vm, EPERM);
        const int to = sysFd(vm, a[1]);
        fflush(stdout);
        fflush(stderr);
#ifdef _WIN32
        if (_dup2(from, to) != 0) osFail(vm, errno);
#else
        if (dup2(from, to) < 0) osFail(vm, errno);
#endif
        return a[1];
    });
    def("fd_read", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        const int64_t want = std::min<int64_t>(vm.intArg(a[1], "read"), 1 << 30);
        if (want < 0) osFail(vm, EINVAL);
        const int fd = sysFd(vm, a[0]);
        if ((size_t)want > vm.limits.maxStringBytes) vm.fail("MemoryError", "read of too many bytes");
        std::string d((size_t)want, 0);
        int64_t n;
        int err;
        { VM::Unlocked u(vm); do n = ::read(fd, d.data(), (unsigned)want); while (n < 0 && errno == EINTR); err = errno; }
        if (n < 0) osFail(vm, err);
        d.resize((size_t)n);
        return vm.bytes(std::move(d));
    });
    def("fd_write", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        const int fd = sysFd(vm, a[0]);
        const std::string d = arg<ObjBytes>(a[1])->data;
        int64_t n;
        int err;
        { VM::Unlocked u(vm); do n = ::write(fd, d.data(), (unsigned)std::min<size_t>(d.size(), 1 << 30)); while (n < 0 && errno == EINTR); err = errno; }
        if (n < 0) osFail(vm, err);
        return Value::num((double)n);
    });
    def("fd_sync", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        const int fd = sysFd(vm, a[0]);
#ifdef _WIN32
        if (_commit(fd) != 0) osFail(vm, errno);
#else
        if (fsync(fd) != 0) osFail(vm, errno);
#endif
        return Value::nil();
    });
    def("fd_info", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {        // (mode, size, inode, links, uid, gid, device, atime, mtime, ctime)
        const int fd = sysFd(vm, a[0]);
#ifdef _WIN32
        struct _stat64 s{};
        if (_fstat64(fd, &s) != 0) osFail(vm, errno);
#else
        struct stat s{};
        if (fstat(fd, &s) != 0) osFail(vm, errno);
#endif
#ifdef _WIN32
        const Value atime = Value::fnum((double)s.st_atime), mtime = Value::fnum((double)s.st_mtime), ctime = Value::fnum((double)s.st_ctime);
#elif defined(__APPLE__)
        auto exact = [](const timespec& t) { return Value::fnum((double)t.tv_sec + (double)t.tv_nsec * 1e-9); };
        const Value atime = exact(s.st_atimespec), mtime = exact(s.st_mtimespec), ctime = exact(s.st_ctimespec);
#else
        auto exact = [](const timespec& t) { return Value::fnum((double)t.tv_sec + (double)t.tv_nsec * 1e-9); };
        const Value atime = exact(s.st_atim), mtime = exact(s.st_mtim), ctime = exact(s.st_ctim);
#endif
        return tuple(vm, {Value::num((double)s.st_mode), Value::num((double)s.st_size), Value::num((double)s.st_ino), Value::num((double)s.st_nlink), Value::num((double)s.st_uid), Value::num((double)s.st_gid),
                          Value::num((double)s.st_dev), atime, mtime, ctime});
    });
    def("fd_flags", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { const File& f = fileOf(vm, a[0], 0); return tuple(vm, {Value::boolean(f.canRead), Value::boolean(f.canWrite)}); });
    def("fclose", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        auto& t = files(vm).open;
        auto it = t.find((int)vm.intArg(a[0], "close"));
        if (it == t.end()) return Value::nil();
        FILE* f = it->second.f;
        t.erase(it);
        if (fclose(f) != 0) osFail(vm, errno);
        return Value::nil();
    });
    // ---- folders and file information
    def("stat", 1, 2, [](VM& vm, int argc, Value* a, const KwArgs*) { auto p = pathArg(vm, a[0], "stat"); vm.checkRead(p); return statOf(vm, p, argc < 2 || vm.truthy(a[1])); });
    def("scandir", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {        // [(name, is_dir, is_file, is_link), …] in the order of the system
        auto p = pathArg(vm, a[0], "scandir");
        vm.checkRead(p);
        std::error_code ec, e2;
        fs::directory_iterator it(P(p), ec);
        check(vm, ec, p);
        ObjList* l = vm.list();
        for (; it != fs::directory_iterator(); it.increment(ec)) {
            if (ec) check(vm, ec, p);
            if (l->v.size() >= vm.limits.maxCollection) vm.error("too many files in a folder");
            l->v.push_back(tuple(vm, {vm.strv(U(it->path().filename())), Value::boolean(it->is_directory(e2)), Value::boolean(it->is_regular_file(e2)), Value::boolean(it->is_symlink(e2))}));
        }
        return Value::obj(l);
    });
    def("mkdir", 1, 2, [](VM& vm, [[maybe_unused]] int argc, Value* a, const KwArgs*) {
        auto p = pathArg(vm, a[0], "mkdir");
        vm.checkWrite(p);
        std::error_code ec;
#ifndef _WIN32
        if (::mkdir(p.c_str(), argc > 1 ? (mode_t)vm.intArg(a[1], "mkdir") : 0777)) osFail(vm, errno, p);
#else
        if (!fs::create_directory(P(p), ec) && !ec) osFail(vm, EEXIST, p);
        check(vm, ec, p);
#endif
        return Value::nil();
    });
    def("rmdir", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        auto p = pathArg(vm, a[0], "rmdir");
        vm.checkWrite(p);
        std::error_code ec;
        const auto st = fs::symlink_status(P(p), ec);
        if (st.type() == fs::file_type::not_found) osFail(vm, ENOENT, p);
        if (st.type() != fs::file_type::directory) osFail(vm, ENOTDIR, p);
        fs::remove(P(p), ec);
        check(vm, ec, p);
        return Value::nil();
    });
    def("readlink", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { auto p = pathArg(vm, a[0], "readlink"); vm.checkRead(p); std::error_code ec; auto r = fs::read_symlink(P(p), ec); check(vm, ec, p); return vm.text(native_(r)); });
    def("symlink", 2, 3, [](VM& vm, int argc, Value* a, const KwArgs*) {
        auto src = pathArg(vm, a[0], "symlink"), dst = pathArg(vm, a[1], "symlink");
        if (!vm.policy.readRoots.empty() || !vm.policy.writeRoots.empty()) osFail(vm, EPERM, dst, "links are not allowed while file access is limited to folders");
        vm.checkWrite(dst);
        std::error_code ec;
        if (argc > 2 && vm.truthy(a[2])) fs::create_directory_symlink(P(src), P(dst), ec); else fs::create_symlink(P(src), P(dst), ec);
        check(vm, ec, dst);
        return Value::nil();
    });
    def("realpath", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { auto p = pathArg(vm, a[0], "realpath"); vm.checkRead(p); std::error_code ec; auto r = fs::weakly_canonical(fs::absolute(P(p), ec), ec); return vm.text(ec ? p : native_(r)); });
    def("copyfile", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        auto p = pathArg(vm, a[0], "copyfile"), q = pathArg(vm, a[1], "copyfile");
        vm.checkRead(p); vm.checkWrite(q);
        std::error_code ec;
        if (!fs::exists(P(p), ec)) osFail(vm, ENOENT, p);
        fs::copy_file(P(p), P(q), fs::copy_options::overwrite_existing, ec);
        check(vm, ec, p);
        return Value::nil();
    });
    def("chmod", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) { auto p = pathArg(vm, a[0], "chmod"); vm.checkWrite(p); std::error_code ec; fs::permissions(P(p), (fs::perms)(vm.intArg(a[1], "chmod") & 07777), ec); check(vm, ec, p); return Value::nil(); });
    def("utime", 2, 3, [](VM& vm, int argc, Value* a, const KwArgs*) {        // path, time of the change, time of the last use
        auto p = pathArg(vm, a[0], "utime");
        vm.checkWrite(p);
#ifdef _WIN32
        std::error_code ec;
        const double d = a[1].isNil() ? 0 : vm.numArg(a[1], "utime") - std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
        fs::last_write_time(P(p), fs::file_time_type::clock::now() + std::chrono::duration_cast<fs::file_time_type::duration>(std::chrono::duration<double>(d)), ec);
        check(vm, ec, p);
        (void)argc;
#else
        struct timespec t[2];
        for (int i = 0; i < 2; i++) {
            const Value v = i == 1 ? a[1] : argc > 2 ? a[2] : a[1];
            if (v.isNil()) { t[i].tv_sec = 0; t[i].tv_nsec = UTIME_NOW; continue; }
            const double d = vm.numArg(v, "utime"), whole = std::floor(d);
            if (!(std::fabs(d) < 1e15)) vm.fail("OverflowError", "timestamp out of range");
            t[i].tv_sec = (time_t)whole;
            t[i].tv_nsec = std::min(999999999L, (long)std::llround((d - whole) * 1e9));
        }
        if (utimensat(AT_FDCWD, p.c_str(), t, 0) != 0) osFail(vm, errno);
#endif
        return Value::nil();
    });
    def("disk", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { auto p = pathArg(vm, a[0], "disk_usage"); vm.checkRead(p); std::error_code ec; auto s = fs::space(P(p), ec); check(vm, ec, p); return tuple(vm, {bigNum(vm, (int64_t)s.capacity), bigNum(vm, (int64_t)(s.capacity - s.free)), bigNum(vm, (int64_t)s.available)}); });
    // ---- process-wide state
    def("getcwd", 0, 0, [](VM& vm, int, Value*, const KwArgs*) { std::error_code ec; auto p = fs::current_path(ec); check(vm, ec, "."); return vm.text(native_(p)); });
    def("chdir", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { auto p = pathArg(vm, a[0], "chdir"); vm.checkRead(p); std::error_code ec; fs::current_path(P(p), ec); check(vm, ec, p); return Value::nil(); });
    def("environ", 0, 0, [](VM& vm, int, Value*, const KwArgs*) {
        ObjDict* d = vm.dict();
        if (!vm.policy.env) return Value::obj(d);
        auto add = [&](const std::string& s) { size_t e = s.find('=', 1); if (e != std::string::npos) d->set(vm.strv(s.substr(0, e)), vm.text(s.substr(e + 1))); };
#ifdef _WIN32
        wchar_t* env = GetEnvironmentStringsW();
        for (wchar_t* w = env; w && *w; w += wcslen(w) + 1) add(native_(fs::path(w)));
        if (env) FreeEnvironmentStringsW(env);
#else
        for (char** e = environ; e && *e; e++) add(*e);
#endif
        return Value::obj(d);
    });
    def("setenv", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        if (!vm.policy.env) osFail(vm, EPERM, "", "the environment is not accessible in this profile");
        const std::string k = pathArg(vm, a[0], "putenv");
        if (k.empty() || k.find('=') != std::string::npos) vm.fail("ValueError", "illegal environment variable name");
#ifdef _WIN32
        _wputenv_s(P(k).c_str(), a[1].isNil() ? L"" : fs::path(P(pathArg(vm, a[1], "putenv"))).c_str());
#else
        if (a[1].isNil()) unsetenv(k.c_str()); else setenv(k.c_str(), pathArg(vm, a[1], "putenv").c_str(), 1);
#endif
        return Value::nil();
    });
#ifndef _WIN32
    def("uname", 0, 0, [](VM& vm, int, Value*, const KwArgs*) {
        utsname u{};
        ::uname(&u);
        ObjList* l = vm.list();
        for (const char* s : {u.sysname, u.nodename, u.release, u.version, u.machine}) l->v.push_back(vm.strv(s));
        return Value::obj(l);
    });
#endif
    def("getpid", 0, 0, [](VM&, int, Value*, const KwArgs*) {
#ifdef _WIN32
        return Value::num(_getpid());
#else
        return Value::num(getpid());
#endif
    });
    def("cpu_count", 0, 0, [](VM&, int, Value*, const KwArgs*) { return Value::num(std::max(1u, std::thread::hardware_concurrency())); });
    def("isatty", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        const int64_t fd = vm.intArg(a[0], "isatty");
#ifdef _WIN32
        return Value::boolean(fd >= 0 && fd <= 2 && _isatty((int)fd));
#else
        return Value::boolean(fd >= 0 && fd <= 2 && isatty((int)fd));
#endif
    });
    def("access", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        auto p = pathArg(vm, a[0], "access");
        const int mode = (int)vm.intArg(a[1], "access");
        vm.checkRead(p);
#ifdef _WIN32
        return Value::boolean(_waccess(P(p).c_str(), mode & 6) == 0);
#else
        return Value::boolean(access(p.c_str(), mode) == 0);
#endif
    });
    m->set(vm.strv("strerror"), Value::obj(vm.alloc<ObjNative>("strerror", [](VM& vm, int argc, Value* a, const KwArgs*) { needArgs(vm, "strerror", argc, 1, 1); return vm.text(std::strerror((int)vm.intArg(a[0], "strerror"))); })));
#ifdef _WIN32
    m->set(vm.strv("name"), vm.strv("nt"));
#else
    m->set(vm.strv("name"), vm.strv("posix"));
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
    m->set(vm.strv("arch"), vm.strv("arm64"));
#elif defined(__x86_64__) || defined(_M_X64)
    m->set(vm.strv("arch"), vm.strv("x64"));
#else
    m->set(vm.strv("arch"), vm.strv("other"));
#endif
}

// ---------------------------------------------------------------------- other programs (trusted profile)

#ifdef _WIN32
using Pid = HANDLE;
using Fd = HANDLE;
const Fd NOFD = nullptr;
#else
using Pid = pid_t;
using Fd = int;
const Fd NOFD = -1;
#endif

struct Child { Pid pid{}; bool done = false; int code = 0; };
struct Children {
    std::unordered_map<int64_t, Child> list;
    std::vector<int64_t> pipes;
    ~Children() {
        for (auto p : pipes) closePipe(p);
#ifdef _WIN32
        for (auto& [id, c] : list) CloseHandle(c.pid);
#endif
    }
    static void closePipe(int64_t p) {
#ifdef _WIN32
        CloseHandle((HANDLE)(intptr_t)p);
#else
        close((int)p);
#endif
    }
};
Children& children(VM& vm) {
    auto& p = vm.nativeState["children"];
    if (!p) p = std::make_shared<Children>();
    return *(Children*)p.get();
}
Child& childOf(VM& vm, Value v) {
    auto& l = children(vm).list;
    auto it = l.find(vm.intArg(v, "pid"));
    if (it == l.end()) osFail(vm, ESRCH);
    return it->second;
}
int64_t pipeOf(VM& vm, Value v) {
    const int64_t p = vm.intArg(v, "pipe");
    auto& l = children(vm).pipes;
    if (std::find(l.begin(), l.end(), p) == l.end()) vm.fail("ValueError", "I/O operation on closed file.");
    return p;
}
/** Has the program ended? Sets its exit code (negative signal number when killed by a signal, like Python). */
bool pollChild(Child& c) {
    if (c.done) return true;
#ifdef _WIN32
    if (WaitForSingleObject(c.pid, 0) != WAIT_OBJECT_0) return false;
    DWORD code = 0;
    GetExitCodeProcess(c.pid, &code);
    c.code = (int)code;
#else
    int st = 0;
    const pid_t r = waitpid(c.pid, &st, WNOHANG);
    if (r == 0) return false;
    c.code = r < 0 ? 0 : WIFSIGNALED(st) ? -WTERMSIG(st) : WEXITSTATUS(st);
#endif
    return c.done = true;
}
void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

#ifdef _WIN32
std::wstring W(const std::string& s) { return P(s).native(); }
/** One argument quoted by the rules of CommandLineToArgvW. */
std::wstring quoteArg(const std::wstring& a) {
    if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) return a;
    std::wstring o = L"\"";
    size_t bs = 0;
    for (wchar_t c : a) {
        if (c == L'\\') { bs++; continue; }
        o.append(c == L'"' ? bs * 2 + 1 : bs, L'\\');
        bs = 0;
        o += c;
    }
    o.append(bs * 2, L'\\');
    return o + L"\"";
}
#endif

void installProcess(VM& vm) {
    ObjDict* m = vm.module("_process");
    auto def = [&](const char* n, int lo, int hi, NativeFn f) { put(vm, m, n, [n, lo, hi, f = std::move(f)](VM& vm, int argc, Value* a, const KwArgs* kw) { vm.checkRun(); needArgs(vm, n, argc, lo, hi); return f(vm, argc, a, kw); }); };
    // spawn(argv, cwd, env, stdin, stdout, stderr): None = inherit, -1 = pipe, -2 = same as stdout, -3 = discard, id = open file → (id, in, out, err)
    def("spawn", 6, 6, [](VM& vm, int, Value* a, const KwArgs*) {
        std::vector<std::string> argv;
        bool raw = false;                   // Windows: a text is the command line itself, as the program will see it
#ifdef _WIN32
        if (isType(a[0], OT::Str)) { raw = true; argv.push_back(pathArg(vm, a[0], "subprocess")); }
#endif
        if (!raw && !isType(a[0], OT::List)) vm.fail("TypeError", "the program and its arguments must be a list");
        if (!raw) for (auto& x : arg<ObjList>(a[0])->v) argv.push_back(pathArg(vm, x, "subprocess"));
        if (argv.empty() || argv[0].empty()) vm.fail("ValueError", "empty command");
        const std::string cwd = a[1].isNil() ? "" : pathArg(vm, a[1], "cwd");
        std::vector<std::string> env;
        if (!a[2].isNil()) {
            if (!isType(a[2], OT::Dict)) vm.fail("TypeError", "env must be a dict");
            auto* d = arg<ObjDict>(a[2]);
            for (size_t i = 0; i < d->size(); i++) env.push_back(pathArg(vm, d->keys()[i], "env") + "=" + pathArg(vm, d->vals()[i], "env"));
        }
        int mode[3];
        for (int i = 0; i < 3; i++) mode[i] = a[3 + i].isNil() ? -100 : (int)vm.intArg(a[3 + i], "stdio");
        auto& ch = children(vm);
        fflush(nullptr);
#ifdef _WIN32
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        HANDLE give[3], keep[3] = {nullptr, nullptr, nullptr};
        std::vector<HANDLE> toClose;
        for (int i = 0; i < 3; i++) {
            const bool in = i == 0;
            if (mode[i] == -1) {
                HANDLE r, w;
                if (!CreatePipe(&r, &w, &sa, 0)) osFail(vm, EMFILE);
                give[i] = in ? r : w;
                keep[i] = in ? w : r;
                SetHandleInformation(keep[i], HANDLE_FLAG_INHERIT, 0);
                toClose.push_back(give[i]);
            } else if (mode[i] == -2) give[i] = give[1];
            else if (mode[i] == -3) { give[i] = CreateFileW(L"NUL", in ? GENERIC_READ : GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr); toClose.push_back(give[i]); }
            else if (mode[i] >= 0) {
                HANDLE h = (HANDLE)_get_osfhandle(_fileno(fileOf(vm, a[3 + i], 0).f));
                DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &give[i], 0, TRUE, DUPLICATE_SAME_ACCESS);
                toClose.push_back(give[i]);
            } else give[i] = GetStdHandle(i == 0 ? STD_INPUT_HANDLE : i == 1 ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);
        }
        std::wstring cmd, block;
        for (auto& x : argv) { if (!cmd.empty()) cmd += L' '; cmd += raw ? W(x) : quoteArg(W(x)); }
        for (auto& e : env) { block += W(e); block += L'\0'; }
        block += L'\0';
        STARTUPINFOEXW ex{};
        STARTUPINFOW& si = ex.StartupInfo;
        si.cb = sizeof ex;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = give[0]; si.hStdOutput = give[1]; si.hStdError = give[2];
        PROCESS_INFORMATION pi{};
        const std::wstring wd = W(cwd);
        // the program gets its three streams and nothing else: another one would keep files and pipes of this one open
        std::vector<HANDLE> pass;
        for (HANDLE h : give) {
            DWORD flags = 0;
            if (h && h != INVALID_HANDLE_VALUE && GetHandleInformation(h, &flags) && std::find(pass.begin(), pass.end(), h) == pass.end()) { SetHandleInformation(h, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT); pass.push_back(h); }
        }
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        std::vector<char> room(bytes);
        ex.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)room.data();
        const bool listed = !pass.empty() && InitializeProcThreadAttributeList(ex.lpAttributeList, 1, 0, &bytes);
        const bool limited = listed && UpdateProcThreadAttribute(ex.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, pass.data(), pass.size() * sizeof(HANDLE), nullptr, nullptr);
        if (!limited) { ex.lpAttributeList = nullptr; si.cb = sizeof si; }
        const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_UNICODE_ENVIRONMENT | (limited ? EXTENDED_STARTUPINFO_PRESENT : 0), a[2].isNil() ? nullptr : block.data(), cwd.empty() ? nullptr : wd.c_str(), &si, &pi);
        const DWORD err = GetLastError();
        if (listed) DeleteProcThreadAttributeList((LPPROC_THREAD_ATTRIBUTE_LIST)room.data());
        for (HANDLE h : toClose) CloseHandle(h);
        if (!ok) { for (HANDLE h : keep) if (h) CloseHandle(h); osFail(vm, err == ERROR_ACCESS_DENIED ? EACCES : ENOENT, argv[0]); }
        CloseHandle(pi.hThread);
        const int64_t id = (int64_t)pi.dwProcessId;
        ch.list[id] = {pi.hProcess};
        auto pipe = [&](int i) { if (!keep[i]) return Value::nil(); ch.pipes.push_back((int64_t)(intptr_t)keep[i]); return Value::num((double)(intptr_t)keep[i]); };
#else
        // everything is prepared before fork(): the child may only make system calls (other threads of the host may hold locks)
        std::vector<std::string> tries;
        if (argv[0].find('/') != std::string::npos) tries.push_back(argv[0]);
        else {
            const char* path = getenv("PATH");
            std::string p = path ? path : "/usr/local/bin:/usr/bin:/bin", cur;
            for (auto& e : env) if (e.rfind("PATH=", 0) == 0) p = e.substr(5);
            for (char c : p + ":") { if (c == ':') { tries.push_back((cur.empty() ? "." : cur) + "/" + argv[0]); cur.clear(); } else cur += c; }
        }
        std::vector<char*> av, ev;
        for (auto& x : argv) av.push_back(x.data());
        av.push_back(nullptr);
        for (auto& x : env) ev.push_back(x.data());
        ev.push_back(nullptr);
        char** envp = a[2].isNil() ? environ : ev.data();
        int give[3] = {-1, -1, -1}, keep[3] = {-1, -1, -1}, report[2];
        std::vector<int> toClose;
        auto cleanup = [&](int e) { for (int f : toClose) close(f); for (int f : keep) if (f >= 0) close(f); osFail(vm, e, argv[0]); };
        auto cloexec = [](int fd) { fcntl(fd, F_SETFD, FD_CLOEXEC); };
        for (int i = 0; i < 3; i++) {
            const bool in = i == 0;
            if (mode[i] == -1) {
                int p[2];
                if (pipe(p) != 0) cleanup(errno);
                cloexec(p[0]); cloexec(p[1]);
                give[i] = p[in ? 0 : 1];
                keep[i] = p[in ? 1 : 0];
                toClose.push_back(give[i]);
            } else if (mode[i] == -3) { give[i] = ::open("/dev/null", (in ? O_RDONLY : O_WRONLY) | O_CLOEXEC); toClose.push_back(give[i]); }
            else if (mode[i] >= 0) give[i] = fileno(fileOf(vm, a[3 + i], 0).f);
        }
        if (mode[2] == -2) give[2] = give[1] >= 0 ? give[1] : 1;
        if (pipe(report) != 0) cleanup(errno);
        cloexec(report[0]); cloexec(report[1]);
        toClose.push_back(report[1]);
        // descriptors 0–2 may be targets of each other: move the sources above them first
        const pid_t pid = fork();
        if (pid == 0) {
            int src[3];
            for (int i = 0; i < 3; i++) src[i] = give[i] >= 0 ? fcntl(give[i], F_DUPFD, 10) : -1;
            for (int i = 0; i < 3; i++) if (src[i] >= 0) { dup2(src[i], i); close(src[i]); }
            signal(SIGPIPE, SIG_DFL);
            int e = 0;
            if (!cwd.empty() && chdir(cwd.c_str()) != 0) e = errno;
            if (!e) for (auto& t : tries) { execve(t.c_str(), av.data(), envp); if (errno != ENOENT && errno != ENOTDIR) { e = errno; if (e != EACCES) break; } else if (!e) e = errno; }
            ssize_t r = write(report[1], &e, sizeof e);
            (void)r;
            _exit(127);
        }
        const int ferr = errno;
        if (pid < 0) { close(report[0]); cleanup(ferr); }
        for (int f : toClose) close(f);
        toClose.clear();
        int e = 0;
        ssize_t got;
        while ((got = read(report[0], &e, sizeof e)) < 0 && errno == EINTR) {}
        close(report[0]);
        if (got == (ssize_t)sizeof e) { waitpid(pid, nullptr, 0); cleanup(e); }
        const int64_t id = pid;
        ch.list[id] = {pid};
        auto pipe = [&](int i) { if (keep[i] < 0) return Value::nil(); ch.pipes.push_back(keep[i]); return Value::num(keep[i]); };
#endif
        Value in = pipe(0), out = pipe(1), er = pipe(2);
        return tuple(vm, {Value::num((double)id), in, out, er});
    });
    def("poll", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) { Child& c = childOf(vm, a[0]); return pollChild(c) ? Value::num(c.code) : Value::nil(); });
    def("wait", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {               // None after the timeout
        Child& c = childOf(vm, a[0]);
        const double limit = a[1].isNil() ? -1 : vm.numArg(a[1], "wait");
        const auto t0 = std::chrono::steady_clock::now();
        VM::Unlocked u(vm);
        for (int ms = 1; !pollChild(c); ms = std::min(20, ms * 2)) {
            if (limit >= 0 && std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() >= limit) return Value::nil();
            nap(ms);
        }
        return Value::num(c.code);
    });
    def("kill", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        Child& c = childOf(vm, a[0]);
        if (pollChild(c)) return Value::nil();
#ifdef _WIN32
        TerminateProcess(c.pid, 1);
#else
        if (kill(c.pid, (int)vm.intArg(a[1], "signal")) != 0) osFail(vm, errno);
#endif
        return Value::nil();
    });
    def("close", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        auto& l = children(vm).pipes;
        auto it = std::find(l.begin(), l.end(), vm.intArg(a[0], "close"));
        if (it != l.end()) { Children::closePipe(*it); l.erase(it); }
        return Value::nil();
    });
    def("write", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        const int64_t p = pipeOf(vm, a[0]);
        const std::string d = bytesArg(vm, a[1], "write");
        size_t off = 0;
        int err = 0;
        {
            VM::Unlocked u(vm);
            while (off < d.size()) {
#ifdef _WIN32
                DWORD n = 0;
                if (!WriteFile((HANDLE)(intptr_t)p, d.data() + off, (DWORD)std::min<size_t>(d.size() - off, 1 << 16), &n, nullptr)) { err = EPIPE; break; }
#else
                const ssize_t n = write((int)p, d.data() + off, std::min<size_t>(d.size() - off, 1 << 16));
                if (n < 0) { if (errno == EINTR) continue; err = errno; break; }
#endif
                off += (size_t)n;
            }
        }
        if (err) osFail(vm, err);
        return Value::num((double)d.size());
    });
    def("read", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {        // at most n bytes, b"" at the end; n < 0: everything
        const int64_t p = pipeOf(vm, a[0]), want = vm.intArg(a[1], "read");
        std::string d;
        {
            VM::Unlocked u(vm);
            char buf[65536];
            while (true) {
                const size_t room = want < 0 ? sizeof buf : (size_t)std::min<int64_t>((int64_t)sizeof buf, want - (int64_t)d.size());
                if (!room) break;
#ifdef _WIN32
                DWORD n = 0;
                if (!ReadFile((HANDLE)(intptr_t)p, buf, (DWORD)room, &n, nullptr) || !n) break;
#else
                const ssize_t n = read((int)p, buf, room);
                if (n < 0 && errno == EINTR) continue;
                if (n <= 0) break;
#endif
                d.append(buf, (size_t)n);
                if (want >= 0 || d.size() > vm.limits.maxString) break;
            }
        }
        if (d.size() > vm.limits.maxString) vm.fail("MemoryError", "too much output");
        return vm.bytes(std::move(d));
    });
    // communicate(id, in, out, err, data, timeout) → (out, err, finished): feeds stdin and collects both outputs at the same time
    def("communicate", 6, 6, [](VM& vm, int, Value* a, const KwArgs*) {
        Child& c = childOf(vm, a[0]);
        int64_t fd[3];
        for (int i = 0; i < 3; i++) fd[i] = a[1 + i].isNil() ? -1 : pipeOf(vm, a[1 + i]);
        const std::string in = a[4].isNil() ? "" : bytesArg(vm, a[4], "input");
        const double limit = a[5].isNil() ? -1 : vm.numArg(a[5], "timeout");
        std::string out[3];
        size_t off = 0;
        bool finished = true, tooMuch = false;
        auto drop = [&](int i) { auto& l = children(vm).pipes; Children::closePipe(fd[i]); l.erase(std::find(l.begin(), l.end(), fd[i])); fd[i] = -1; };
        const auto t0 = std::chrono::steady_clock::now();
        auto late = [&] { return limit >= 0 && std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() >= limit; };
        {
            VM::Unlocked u(vm);
#ifndef _WIN32
            if (fd[0] >= 0) fcntl((int)fd[0], F_SETFL, O_NONBLOCK);
#endif
            if (fd[0] >= 0 && in.empty()) drop(0);
            while (fd[0] >= 0 || fd[1] >= 0 || fd[2] >= 0) {
                if (late()) { finished = false; break; }
#ifdef _WIN32
                bool any = false;
                if (fd[0] >= 0) {
                    DWORD n = 0;
                    if (!WriteFile((HANDLE)(intptr_t)fd[0], in.data() + off, (DWORD)std::min<size_t>(in.size() - off, 4096), &n, nullptr)) drop(0);
                    else { off += n; any = true; if (off >= in.size()) drop(0); }
                }
                for (int i = 1; i < 3; i++) if (fd[i] >= 0) {
                    DWORD av = 0, n = 0;
                    char buf[65536];
                    if (!PeekNamedPipe((HANDLE)(intptr_t)fd[i], nullptr, 0, nullptr, &av, nullptr)) { drop(i); continue; }
                    if (av && ReadFile((HANDLE)(intptr_t)fd[i], buf, std::min<DWORD>(av, sizeof buf), &n, nullptr)) { out[i].append(buf, n); any = true; }
                }
                if (!any) Sleep(2);
#else
                pollfd ps[3];
                int which[3], n = 0;
                for (int i = 0; i < 3; i++) if (fd[i] >= 0) { ps[n] = {(int)fd[i], (short)(i ? POLLIN : POLLOUT), 0}; which[n++] = i; }
                if (poll(ps, (nfds_t)n, 50) <= 0) continue;
                for (int k = 0; k < n; k++) {
                    if (!ps[k].revents) continue;
                    const int i = which[k];
                    if (i == 0) {
                        const ssize_t w = write((int)fd[0], in.data() + off, in.size() - off);
                        if (w < 0 && errno != EAGAIN && errno != EINTR) { drop(0); continue; }       // the program does not read its input: not an error
                        if (w > 0 && (off += (size_t)w) >= in.size()) drop(0);
                        continue;
                    }
                    char buf[65536];
                    const ssize_t r = read((int)fd[i], buf, sizeof buf);
                    if (r > 0) out[i].append(buf, (size_t)r); else if (r == 0 || errno != EINTR) drop(i);
                }
#endif
                if (out[1].size() + out[2].size() > vm.limits.maxString) { tooMuch = true; break; }
            }
            for (int ms = 1; finished && !tooMuch && !pollChild(c); ms = std::min(20, ms * 2)) { if (late()) { finished = false; break; } nap(ms); }
        }
        if (tooMuch) vm.fail("MemoryError", "too much output");
        Value o = vm.bytes(out[1]), e = vm.bytes(out[2]);
        return tuple(vm, {o, e, Value::boolean(finished)});
    });
}

// ---------------------------------------------------------------------- time

double clockNow(int which) {          // 0 = wall clock, 1 = monotonic since the start, 2 = processor time
    using namespace std::chrono;
    static const auto t0 = steady_clock::now();
    if (which == 0) return duration<double>(system_clock::now().time_since_epoch()).count();
    if (which == 1) return duration<double>(steady_clock::now() - t0).count();
    return (double)std::clock() / CLOCKS_PER_SEC;
}

}  // namespace

void osFail(VM& vm, int code, const std::string& path, const std::string& text) {
    const char* kind = "OSError";
    switch (code) {
        case ENOENT: kind = "FileNotFoundError"; break;
        case EACCES: case EPERM: kind = "PermissionError"; break;
        case EEXIST: kind = "FileExistsError"; break;
        case ENOTDIR: kind = "NotADirectoryError"; break;
        case EISDIR: kind = "IsADirectoryError"; break;
        case EPIPE: kind = "BrokenPipeError"; break;
        case ECONNREFUSED: kind = "ConnectionRefusedError"; break;
        case ECONNRESET: kind = "ConnectionResetError"; break;
        case ECONNABORTED: kind = "ConnectionAbortedError"; break;
        case ETIMEDOUT: kind = "TimeoutError"; break;
        case ECHILD: kind = "ChildProcessError"; break;
        case ESRCH: kind = "ProcessLookupError"; break;
        case EINTR: kind = "InterruptedError"; break;
        case EAGAIN: kind = "BlockingIOError"; break;
        default: break;
    }
    Value args[3] = {Value::num(code), vm.strv(text.empty() ? std::strerror(code) : text.c_str()), vm.strv(path)};
    vm.throwValue(vm.callValue(Value::obj(vm.errClasses[kind]), path.empty() ? 2 : 3, args));
}

void VM::checkRead(const std::string& path) {
    settle(*this);
    if (!policy.read) osFail(*this, EPERM, path, "reading files is not allowed (sandbox)");
    if (!policy.readRoots.empty() && !inside(path, policy.readRoots)) osFail(*this, EPERM, path, "reading is allowed only in the folders given with --allow-read");
}
void VM::checkWrite(const std::string& path) {
    settle(*this);
    if (!policy.write) osFail(*this, EPERM, path, "writing files is not allowed (sandbox)");
    if (!policy.writeRoots.empty() && !inside(path, policy.writeRoots)) osFail(*this, EPERM, path, "writing is allowed only in the folders given with --allow-write");
}
void VM::checkNet(const std::string& host, int port) {
    if (!policy.net) osFail(*this, EPERM, host, "network access is not allowed");
    if (policy.hosts.empty()) return;
    for (auto& h : policy.hosts) if (h == host || h == host + ":" + std::to_string(port)) return;
    osFail(*this, EPERM, host, "this host is not in the list given with --allow-net");
}
void VM::checkRun() {
    settle(*this);
    if (!policy.run) osFail(*this, EPERM, "", "running other programs needs the trusted profile (vx --profile trusted, or --allow-run)");
}

void installTime(VM& vm) {
    ObjDict* m = vm.module("time");
    auto num = [&](const char* n, int which) { put(vm, m, n, [which](VM&, int, Value*, const KwArgs*) { return Value::fnum(clockNow(which)); }); };
    num("time", 0); num("perf_counter", 1); num("monotonic", 1); num("process_time", 2); num("thread_time", 2);
    auto ns = [&](const char* n, bool wall) {
        put(vm, m, n, [wall](VM& vm, int, Value*, const KwArgs*) {
            using namespace std::chrono;
            return bigNum(vm, wall ? (int64_t)duration_cast<nanoseconds>(system_clock::now().time_since_epoch()).count() : (int64_t)(clockNow(1) * 1e9));
        });
    };
    ns("time_ns", true); ns("perf_counter_ns", false); ns("monotonic_ns", false); ns("process_time_ns", false);
    put(vm, m, "sleep", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "sleep", argc, 1, 1);
        const double s = vm.numArg(a[0], "sleep");
        if (!(s >= 0)) vm.fail("ValueError", "sleep length must be non-negative");
        if (vm.policy.profile == Policy::Sandbox) vm.budget((int64_t)(std::min(s, 1e9) * 1e8));       // waiting is work, too: a script must not stand still for ever
        fflush(stdout);
        VM::Unlocked u(vm);
        std::this_thread::sleep_for(std::chrono::duration<double>(std::min(s, 1e9)));
        return Value::nil();
    });
    // strftime, localtime, struct_time…: written in VX, loaded when somebody asks
    put(vm, m, "__getattr__", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "__getattr__", argc, 1, 1);
        if (!isType(a[0], OT::Str)) vm.fail("TypeError", "attribute name must be string");
        const std::string& n = arg<ObjStr>(a[0])->s;
        if (n.rfind("__", 0) == 0) vm.fail("AttributeError", "module 'time' has no attribute '" + n + "'");
        return vm.getAttr(vm.importModule(vm.str("_time")), arg<ObjStr>(a[0]));
    });
    // offset from UTC in seconds at a moment of the wall clock, whether it is summer time, and the zone's name
    put(vm, m, "_local", [](VM& vm, int argc, Value* a, const KwArgs*) {
        needArgs(vm, "_local", argc, 1, 1);
        const time_t t = (time_t)vm.intArg(a[0], "localtime");
        std::tm l{}, g{};
#ifdef _WIN32
        if (localtime_s(&l, &t) != 0 || gmtime_s(&g, &t) != 0) vm.fail("OverflowError", "timestamp out of range");
        const char* zone = "";
        char zn[64] = "";
        size_t zl = 0;
        _get_tzname(&zl, zn, sizeof zn, l.tm_isdst > 0 ? 1 : 0);
        zone = zn;
        std::tm c = l;
        const double off = (double)(_mkgmtime(&c) - t);
#else
        if (!localtime_r(&t, &l) || !gmtime_r(&t, &g)) vm.fail("OverflowError", "timestamp out of range");
        const char* zone = l.tm_zone ? l.tm_zone : "";
        const double off = (double)l.tm_gmtoff;
#endif
        return tuple(vm, {Value::num(off), Value::num(l.tm_isdst > 0), vm.strv(zone)});
    });
}

void installSys(VM& vm, const std::string& name) {
    if (name == "fs") installFs(vm);
    else if (name == "_os") installOs(vm);
    else if (name == "_process") installProcess(vm);
}

}  // namespace vx
