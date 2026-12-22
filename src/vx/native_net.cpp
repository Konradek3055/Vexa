// Sockets and TLS (standard and trusted profiles). Every connection is checked against VM::policy.
// TLS uses the system's library, loaded when it is first needed: OpenSSL, or WinHTTP for whole https requests on Windows.
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "winhttp.lib")
#else
#include <arpa/inet.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "native.h"

namespace vx {
namespace {

#ifdef _WIN32
using sock_t = SOCKET;
const sock_t BAD = INVALID_SOCKET;
void closeSock(sock_t s) { closesocket(s); }
int lastError() {
    switch (int e = WSAGetLastError()) {
        case WSAECONNREFUSED: return ECONNREFUSED; case WSAECONNRESET: return ECONNRESET; case WSAECONNABORTED: return ECONNABORTED; case WSAETIMEDOUT: return ETIMEDOUT;
        case WSAEWOULDBLOCK: return EAGAIN; case WSAEINPROGRESS: return EINPROGRESS; case WSAEADDRINUSE: return EADDRINUSE; case WSAEACCES: return EACCES; case WSAENOTCONN: return ENOTCONN;
        case WSAEHOSTUNREACH: return EHOSTUNREACH; case WSAENETUNREACH: return ENETUNREACH;
        default: return e;
    }
}
int pollSock(WSAPOLLFD* p, unsigned long n, int ms) { return WSAPoll(p, n, ms); }
using pollfd_t = WSAPOLLFD;
const int NOSIG = 0;
#else
using sock_t = int;
const sock_t BAD = -1;
void closeSock(sock_t s) { close(s); }
int lastError() { return errno; }
int pollSock(pollfd* p, nfds_t n, int ms) { return poll(p, n, ms); }
using pollfd_t = pollfd;
#ifdef MSG_NOSIGNAL
const int NOSIG = MSG_NOSIGNAL;
#else
const int NOSIG = 0;
#endif
#endif

struct Tls { void* ssl = nullptr; };
struct Sock { sock_t s = BAD; double timeout = -1; void* ssl = nullptr; int family = AF_INET; };       // timeout < 0: wait forever, 0: never wait
struct SockTable {
    std::unordered_map<int64_t, Sock> list;
    ~SockTable();
};
SockTable& socks(VM& vm) {
    auto& p = vm.nativeState["sockets"];
    if (!p) {
#ifdef _WIN32
        static const bool started = [] { WSADATA w; return WSAStartup(MAKEWORD(2, 2), &w) == 0; }();
        (void)started;
#else
        signal(SIGPIPE, SIG_IGN);
#endif
        p = std::make_shared<SockTable>();
    }
    return *(SockTable*)p.get();
}
Sock& sockOf(VM& vm, Value v) {
    auto& l = socks(vm).list;
    auto it = l.find(vm.intArg(v, "socket"));
    if (it == l.end()) osFail(vm, EBADF);
    return it->second;
}
Value addSock(VM& vm, sock_t s, int family) {
#ifdef _WIN32
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
    fcntl(s, F_SETFD, FD_CLOEXEC);
#endif
    Sock x;
    x.s = s;
    x.family = family;
    socks(vm).list[(int64_t)s] = x;
    return bigNum(vm, (int64_t)s);
}

/** Waits until the socket is ready. Raises TimeoutError / BlockingIOError by the socket's timeout. */
void waitFor(VM& vm, Sock& k, bool write) {
    if (k.timeout == 0) osFail(vm, EAGAIN);
    const sock_t s = k.s;
    const double limit = k.timeout;
    const auto t0 = std::chrono::steady_clock::now();
    int r = 0, e = 0;
    {
        VM::Unlocked u(vm);
        while (true) {
            pollfd_t p{};
            p.fd = s;
            p.events = write ? POLLOUT : POLLIN;
            int ms = 1000;
            if (limit > 0) { const double left = limit - std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); if (left <= 0) break; ms = (int)std::min(1000.0, left * 1000 + 1); }
            r = pollSock(&p, 1, ms);
            if (r < 0) { e = lastError(); if (e == EINTR) continue; }
            if (r) break;
        }
    }
    if (r < 0) osFail(vm, e);
    if (r == 0) vm.fail("TimeoutError", "timed out");
}

std::string hostOf(const sockaddr* a) {
    char b[INET6_ADDRSTRLEN] = "";
    if (a->sa_family == AF_INET) inet_ntop(AF_INET, (void*)&((const sockaddr_in*)a)->sin_addr, b, sizeof b);
    else if (a->sa_family == AF_INET6) inet_ntop(AF_INET6, (void*)&((const sockaddr_in6*)a)->sin6_addr, b, sizeof b);
    return b;
}
int portOf(const sockaddr* a) { return a->sa_family == AF_INET ? ntohs(((const sockaddr_in*)a)->sin_port) : a->sa_family == AF_INET6 ? ntohs(((const sockaddr_in6*)a)->sin6_port) : 0; }
Value address(VM& vm, const sockaddr* a) { return tuple(vm, {vm.strv(hostOf(a)), Value::num(portOf(a))}); }

struct Found { int family, type, proto; sockaddr_storage addr; socklen_t len; };
std::vector<Found> resolve(VM& vm, const std::string& host, int port, int family, int type, bool passive) {
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = family;
    hints.ai_socktype = type;
    if (passive) hints.ai_flags = AI_PASSIVE;
    int r;
    const std::string p = std::to_string(port);
    { VM::Unlocked u(vm); r = getaddrinfo(host.empty() ? nullptr : host.c_str(), p.c_str(), &hints, &res); }
    if (r != 0 || !res) vm.fail("OSError", "[Errno " + std::to_string(r) + "] cannot resolve host '" + host + "'");
    std::vector<Found> out;
    for (addrinfo* a = res; a; a = a->ai_next) { Found f{a->ai_family, a->ai_socktype, a->ai_protocol, {}, (socklen_t)a->ai_addrlen}; std::memcpy(&f.addr, a->ai_addr, a->ai_addrlen); out.push_back(f); }
    freeaddrinfo(res);
    return out;
}

// ---------------------------------------------------------------- OpenSSL, loaded at run time

struct OpenSsl {
    void* (*TLS_client_method)() = nullptr;
    void* (*CTX_new)(void*) = nullptr;
    void (*CTX_free)(void*) = nullptr;
    int (*CTX_default_paths)(void*) = nullptr;
    int (*CTX_load)(void*, const char*, const char*) = nullptr;
    void (*CTX_set_verify)(void*, int, void*) = nullptr;
    void* (*New)(void*) = nullptr;
    void (*Free)(void*) = nullptr;
    int (*set_fd)(void*, int) = nullptr;
    long (*ctrl)(void*, int, long, void*) = nullptr;
    int (*set1_host)(void*, const char*) = nullptr;
    int (*Connect)(void*) = nullptr;
    int (*Read)(void*, void*, int) = nullptr;
    int (*Write)(void*, const void*, int) = nullptr;
    int (*Shutdown)(void*) = nullptr;
    int (*get_error)(const void*, int) = nullptr;
    long (*verify_result)(const void*) = nullptr;
    void* (*get0_param)(void*) = nullptr;
    unsigned long (*ERR_get)() = nullptr;
    void (*ERR_text)(unsigned long, char*, size_t) = nullptr;
    const char* (*verify_text)(long) = nullptr;
    int (*param_ip)(void*, const char*) = nullptr;
    void* (*CTX_store)(const void*) = nullptr;
    int (*STORE_add)(void*, void*) = nullptr;
    void* (*X509_read)(void**, const unsigned char**, long) = nullptr;
    void (*X509_free)(void*) = nullptr;
    /** The certificates Windows trusts: OpenSSL does not look there by itself. */
    void systemRoots(void* ctx) {
#ifdef _WIN32
        void* store = CTX_store(ctx);
        for (const wchar_t* name : {L"ROOT", L"CA"}) {
            HCERTSTORE h = CertOpenSystemStoreW(0, name);
            if (!h) continue;
            for (PCCERT_CONTEXT x = nullptr; (x = CertEnumCertificatesInStore(h, x));) {
                if (!(x->dwCertEncodingType & X509_ASN_ENCODING)) continue;
                const unsigned char* p = x->pbCertEncoded;
                if (void* cert = X509_read(nullptr, &p, (long)x->cbCertEncoded)) { STORE_add(store, cert); X509_free(cert); }
            }
            CertCloseStore(h, 0);
        }
#else
        (void)ctx;
#endif
    }
    bool ok = false;
    OpenSsl() {
#ifdef _WIN32
        HMODULE s = LoadLibraryA("libssl-3-x64.dll"), c = LoadLibraryA("libcrypto-3-x64.dll");
        if (!s || !c) {                 // not in PATH: Git for Windows and Python bring the library along
            std::vector<std::string> dirs;
            auto add = [&](const char* var, const std::string& rest) { if (const char* d = std::getenv(var)) dirs.push_back(std::string(d) + rest); };
            add("ProgramFiles", "\\Git\\mingw64\\bin\\");
            add("ProgramFiles", "\\Git\\ucrt64\\bin\\");             // Git from 2.56 on
            add("ProgramFiles", "\\OpenSSL-Win64\\bin\\");
            add("ProgramFiles", "\\OpenSSL\\bin\\");
            add("LOCALAPPDATA", "\\Programs\\Git\\mingw64\\bin\\");
            for (const char* v : {"13", "14", "12", "11"}) { add("LOCALAPPDATA", std::string("\\Programs\\Python\\Python3") + v + "\\DLLs\\"); add("ProgramFiles", std::string("\\Python3") + v + "\\DLLs\\"); }
            for (auto& d : dirs) for (const char* end : {"-3-x64.dll", "-3.dll"}) {
                c = LoadLibraryExA((d + "libcrypto" + end).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
                s = c ? LoadLibraryExA((d + "libssl" + end).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH) : nullptr;
                if (s) goto found;
            }
        found:;
        }
        auto sym = [&](const char* n) { void* p = s ? (void*)GetProcAddress(s, n) : nullptr; return p ? p : c ? (void*)GetProcAddress(c, n) : nullptr; };
#else
        void *s = nullptr, *c = nullptr;
        for (const char* n : {"libssl.so.3", "libssl.so.1.1", "libssl.so", "libssl.3.dylib", "/opt/homebrew/opt/openssl@3/lib/libssl.3.dylib", "/usr/local/opt/openssl@3/lib/libssl.3.dylib", "/data/data/com.termux/files/usr/lib/libssl.so"}) if ((s = dlopen(n, RTLD_NOW | RTLD_GLOBAL))) break;
        for (const char* n : {"libcrypto.so.3", "libcrypto.so.1.1", "libcrypto.so", "libcrypto.3.dylib", "/opt/homebrew/opt/openssl@3/lib/libcrypto.3.dylib", "/usr/local/opt/openssl@3/lib/libcrypto.3.dylib", "/data/data/com.termux/files/usr/lib/libcrypto.so"}) if ((c = dlopen(n, RTLD_NOW | RTLD_GLOBAL))) break;
        auto sym = [&](const char* n) { void* p = s ? dlsym(s, n) : nullptr; return p ? p : c ? dlsym(c, n) : nullptr; };
#endif
        ok = true;
        auto load = [&](auto& f, const char* n) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(sym(n)); if (!f) ok = false; };
        load(TLS_client_method, "TLS_client_method"); load(CTX_new, "SSL_CTX_new"); load(CTX_free, "SSL_CTX_free"); load(CTX_default_paths, "SSL_CTX_set_default_verify_paths");
        load(CTX_load, "SSL_CTX_load_verify_locations"); load(CTX_set_verify, "SSL_CTX_set_verify"); load(New, "SSL_new"); load(Free, "SSL_free"); load(set_fd, "SSL_set_fd"); load(ctrl, "SSL_ctrl");
        load(set1_host, "SSL_set1_host"); load(Connect, "SSL_connect"); load(Read, "SSL_read"); load(Write, "SSL_write"); load(Shutdown, "SSL_shutdown"); load(get_error, "SSL_get_error");
        load(verify_result, "SSL_get_verify_result"); load(get0_param, "SSL_get0_param"); load(ERR_get, "ERR_get_error"); load(ERR_text, "ERR_error_string_n"); load(verify_text, "X509_verify_cert_error_string"); load(param_ip, "X509_VERIFY_PARAM_set1_ip_asc");
        load(CTX_store, "SSL_CTX_get_cert_store"); load(STORE_add, "X509_STORE_add_cert"); load(X509_read, "d2i_X509"); load(X509_free, "X509_free");
    }
};
OpenSsl& ssl() { static OpenSsl s; return s; }

SockTable::~SockTable() { for (auto& [id, k] : list) { if (k.ssl) ssl().Free(k.ssl); closeSock(k.s); } }

[[noreturn]] void sslFail(VM& vm, Sock& k, const std::string& what) {
    std::string t = what;
    if (k.ssl) if (const long v = ssl().verify_result(k.ssl); v != 0) vm.fail("OSError", "certificate verify failed: " + std::string(ssl().verify_text(v)));
    char b[256];
    while (unsigned long e = ssl().ERR_get()) { ssl().ERR_text(e, b, sizeof b); t += std::string(": ") + b; }
    vm.fail("OSError", t);
}
/** Runs an SSL call until it is done, waiting for the network when it asks to. */
int sslLoop(VM& vm, Sock& k, const char* what, const std::function<int()>& f) {
    while (true) {
        const int r = f();
        if (r > 0) return r;
        const int e = ssl().get_error(k.ssl, r);
        if (e == 2 || e == 3) { waitFor(vm, k, e == 3); continue; }           // WANT_READ / WANT_WRITE
        if (e == 6) return 0;                                                 // the other side closed the connection
        if (e == 5 && !ssl().ERR_get()) return 0;
        sslFail(vm, k, what);
    }
}

int recvSome(VM& vm, Sock& k, char* b, int n, int flags = 0) {
    if (k.ssl) return sslLoop(vm, k, "TLS read", [&] { return ssl().Read(k.ssl, b, n); });
    while (true) {
        const int r = (int)recv(k.s, b, (size_t)n, flags);
        if (r >= 0) return r;
        const int e = lastError();
        if (e == EINTR) continue;
        if (e != EAGAIN && e != EWOULDBLOCK) osFail(vm, e);
        waitFor(vm, k, false);
    }
}
int sendSome(VM& vm, Sock& k, const char* b, size_t n) {
    const int want = (int)std::min<size_t>(n, 1 << 18);
    if (k.ssl) return sslLoop(vm, k, "TLS write", [&] { return ssl().Write(k.ssl, b, want); });
    while (true) {
        const int r = (int)send(k.s, b, (size_t)want, NOSIG);
        if (r >= 0) return r;
        const int e = lastError();
        if (e == EINTR) continue;
        if (e != EAGAIN && e != EWOULDBLOCK) osFail(vm, e);
        waitFor(vm, k, true);
    }
}

void connectTo(VM& vm, Sock& k, const std::string& host, int port) {
    vm.checkNet(host, port);
    int err = EHOSTUNREACH;
    for (auto& f : resolve(vm, host, port, k.family, SOCK_STREAM, false)) {
        if (connect(k.s, (sockaddr*)&f.addr, f.len) == 0) return;
        err = lastError();
        if (err == EINPROGRESS || err == EAGAIN || err == EWOULDBLOCK) {
            if (k.timeout == 0) osFail(vm, EINPROGRESS);
            waitFor(vm, k, true);
            int e = 0;
            socklen_t l = sizeof e;
            getsockopt(k.s, SOL_SOCKET, SO_ERROR, (char*)&e, &l);
            if (!e) return;
            err = e;
        }
        break;
    }
    osFail(vm, err);
}

}  // namespace

void installSockets(VM& vm) {
    ObjDict* m = vm.module("_socket");
    auto def = [&](const char* n, int lo, int hi, NativeFn f) {
        put(vm, m, n, [n, lo, hi, f = std::move(f)](VM& vm, int argc, Value* a, const KwArgs* kw) {
            if (!vm.policy.net) osFail(vm, EPERM, "", "network access is not allowed");
            needArgs(vm, n, argc, lo, hi);
            return f(vm, argc, a, kw);
        });
    };
    def("open", 2, 3, [](VM& vm, int argc, Value* a, const KwArgs*) {
        socks(vm);
        if (socks(vm).list.size() > 4000) osFail(vm, EMFILE);
        const int family = (int)vm.intArg(a[0], "family");
        const sock_t s = socket(family, (int)vm.intArg(a[1], "type"), argc > 2 ? (int)vm.intArg(a[2], "proto") : 0);
        if (s == BAD) osFail(vm, lastError());
        return addSock(vm, s, family);
    });
    def("connect", 3, 3, [](VM& vm, int, Value* a, const KwArgs*) { connectTo(vm, sockOf(vm, a[0]), strArg(vm, a[1], "connect"), (int)vm.intArg(a[2], "port")); return Value::nil(); });
    // dial(host, port, timeout) → socket: tries every address of the host
    def("dial", 3, 3, [](VM& vm, int, Value* a, const KwArgs*) {
        const std::string host = strArg(vm, a[0], "connect");
        const int port = (int)vm.intArg(a[1], "port");
        vm.checkNet(host, port);
        socks(vm);
        int err = EHOSTUNREACH;
        for (auto& f : resolve(vm, host, port, AF_UNSPEC, SOCK_STREAM, false)) {
            const sock_t s = socket(f.family, f.type, f.proto);
            if (s == BAD) { err = lastError(); continue; }
            Value id = addSock(vm, s, f.family);
            Sock& k = sockOf(vm, id);
            k.timeout = a[2].isNil() ? -1 : vm.numArg(a[2], "timeout");
            int e = connect(s, (sockaddr*)&f.addr, f.len) == 0 ? 0 : lastError();
            if (e == EINPROGRESS || e == EAGAIN || e == EWOULDBLOCK) {
                try { waitFor(vm, k, true); } catch (...) { closeSock(s); socks(vm).list.erase((int64_t)s); throw; }
                socklen_t l = sizeof e;
                e = 0;
                getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&e, &l);
            }
            if (!e) { int yes = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&yes, sizeof yes); return id; }
            err = e;
            closeSock(s);
            socks(vm).list.erase((int64_t)s);
        }
        osFail(vm, err, "", "cannot connect to " + host + ":" + std::to_string(port) + " (" + std::strerror(err) + ")");
    });
    def("bind", 3, 3, [](VM& vm, int, Value* a, const KwArgs*) {
        Sock& k = sockOf(vm, a[0]);
        const std::string host = strArg(vm, a[1], "bind");
        const int port = (int)vm.intArg(a[2], "port");
        vm.checkNet(host, port);
        auto f = resolve(vm, host, port, k.family, 0, true);
        if (bind(k.s, (sockaddr*)&f[0].addr, f[0].len) != 0) osFail(vm, lastError());
        return Value::nil();
    });
    def("listen", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) { if (listen(sockOf(vm, a[0]).s, (int)vm.intArg(a[1], "listen")) != 0) osFail(vm, lastError()); return Value::nil(); });
    def("accept", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        while (true) {
            Sock& k = sockOf(vm, a[0]);
            sockaddr_storage ad{};
            socklen_t l = sizeof ad;
            const sock_t c = accept(k.s, (sockaddr*)&ad, &l);
            if (c != BAD) { Value id = addSock(vm, c, k.family); return tuple(vm, {id, address(vm, (sockaddr*)&ad)}); }
            const int e = lastError();
            if (e == EINTR || e == ECONNABORTED) continue;
            if (e != EAGAIN && e != EWOULDBLOCK) osFail(vm, e);
            waitFor(vm, k, false);
        }
    });
    def("recv", 2, 3, [](VM& vm, int argc, Value* a, const KwArgs*) {
        const int64_t n = vm.intArg(a[1], "recv");
        if (n < 0 || n > (64 << 20)) vm.fail("ValueError", "bad buffer size in recv");
        std::string b((size_t)n, '\0');
        b.resize((size_t)recvSome(vm, sockOf(vm, a[0]), b.data(), (int)n, argc > 2 ? (int)vm.intArg(a[2], "flags") : 0));
        return vm.bytes(std::move(b));
    });
    def("send", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) { const std::string d = bytesArg(vm, a[1], "send"); return Value::num(sendSome(vm, sockOf(vm, a[0]), d.data(), d.size())); });
    def("sendall", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        const std::string d = bytesArg(vm, a[1], "sendall");
        for (size_t off = 0; off < d.size();) { const int n = sendSome(vm, sockOf(vm, a[0]), d.data() + off, d.size() - off); if (!n) osFail(vm, EPIPE); off += (size_t)n; }
        return Value::nil();
    });
    def("sendto", 4, 4, [](VM& vm, int, Value* a, const KwArgs*) {
        Sock& k = sockOf(vm, a[0]);
        const std::string d = bytesArg(vm, a[1], "sendto"), host = strArg(vm, a[2], "sendto");
        const int port = (int)vm.intArg(a[3], "port");
        vm.checkNet(host, port);
        auto f = resolve(vm, host, port, k.family, SOCK_DGRAM, false);
        const int r = (int)sendto(k.s, d.data(), d.size(), NOSIG, (sockaddr*)&f[0].addr, f[0].len);
        if (r < 0) osFail(vm, lastError());
        return Value::num(r);
    });
    def("recvfrom", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        const int64_t n = vm.intArg(a[1], "recvfrom");
        if (n < 0 || n > (16 << 20)) vm.fail("ValueError", "bad buffer size in recvfrom");
        std::string b((size_t)n, '\0');
        while (true) {
            Sock& k = sockOf(vm, a[0]);
            sockaddr_storage ad{};
            socklen_t l = sizeof ad;
            const int r = (int)recvfrom(k.s, b.data(), b.size(), 0, (sockaddr*)&ad, &l);
            if (r >= 0) { b.resize((size_t)r); Value d = vm.bytes(std::move(b)); return tuple(vm, {d, address(vm, (sockaddr*)&ad)}); }
            const int e = lastError();
            if (e == EINTR) continue;
            if (e != EAGAIN && e != EWOULDBLOCK) osFail(vm, e);
            waitFor(vm, k, false);
        }
    });
    def("shutdown", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) { shutdown(sockOf(vm, a[0]).s, (int)vm.intArg(a[1], "shutdown")); return Value::nil(); });
    def("close", 1, 1, [](VM& vm, int, Value* a, const KwArgs*) {
        auto& l = socks(vm).list;
        auto it = l.find(vm.intArg(a[0], "close"));
        if (it == l.end()) return Value::nil();
        if (it->second.ssl) { ssl().Shutdown(it->second.ssl); ssl().Free(it->second.ssl); }
        closeSock(it->second.s);
        l.erase(it);
        return Value::nil();
    });
    def("settimeout", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) { sockOf(vm, a[0]).timeout = a[1].isNil() ? -1 : std::max(0.0, vm.numArg(a[1], "timeout")); return Value::nil(); });
    def("setsockopt", 4, 4, [](VM& vm, int, Value* a, const KwArgs*) { const int v = (int)vm.intArg(a[3], "value"); if (setsockopt(sockOf(vm, a[0]).s, (int)vm.intArg(a[1], "level"), (int)vm.intArg(a[2], "option"), (const char*)&v, sizeof v) != 0) osFail(vm, lastError()); return Value::nil(); });
    def("name", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        sockaddr_storage ad{};
        socklen_t l = sizeof ad;
        const sock_t s = sockOf(vm, a[0]).s;
        if ((vm.truthy(a[1]) ? getpeername(s, (sockaddr*)&ad, &l) : getsockname(s, (sockaddr*)&ad, &l)) != 0) osFail(vm, lastError());
        return address(vm, (sockaddr*)&ad);
    });
    def("resolve", 4, 4, [](VM& vm, int, Value* a, const KwArgs*) {
        const std::string host = strArg(vm, a[0], "getaddrinfo");
        const int port = (int)vm.intArg(a[1], "port");
        vm.checkNet(host, port);
        socks(vm);
        ObjList* l = vm.list();
        for (auto& f : resolve(vm, host, port, (int)vm.intArg(a[2], "family"), (int)vm.intArg(a[3], "type"), false)) l->v.push_back(tuple(vm, {Value::num(f.family), Value::num(f.type), Value::num(f.proto), address(vm, (sockaddr*)&f.addr)}));
        return Value::obj(l);
    });
    // poll([(socket, events)], seconds or None) → [(socket, events)]: 1 = readable, 2 = writable
    def("poll", 2, 2, [](VM& vm, int, Value* a, const KwArgs*) {
        if (!isType(a[0], OT::List)) vm.fail("TypeError", "poll: expected a list");
        std::vector<pollfd_t> ps;
        std::vector<int64_t> ids;
        for (auto& x : arg<ObjList>(a[0])->v) {
            if (!isType(x, OT::List) || ((ObjList*)x.o())->v.size() != 2) vm.fail("TypeError", "poll: expected (socket, events)");
            pollfd_t p{};
            const Value id = ((ObjList*)x.o())->v[0];
            const int64_t ev = vm.intArg(((ObjList*)x.o())->v[1], "events");
            p.fd = sockOf(vm, id).s;
            p.events = (short)((ev & 1 ? POLLIN : 0) | (ev & 2 ? POLLOUT : 0));
            ps.push_back(p);
            ids.push_back(vm.intArg(id, "socket"));
        }
        const double limit = a[1].isNil() ? 1e9 : std::max(0.0, vm.numArg(a[1], "timeout"));
        {
            VM::Unlocked u(vm);
            const auto t0 = std::chrono::steady_clock::now();
            while (true) {
                const double left = limit - std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                const int ms = (int)std::max(0.0, std::min(500.0, left * 1000 + 0.999));
                if (ps.empty()) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); if (left <= 0.001) break; continue; }
                if (pollSock(ps.data(), (unsigned)ps.size(), ms) != 0 || left <= 0.001) break;
            }
        }
        ObjList* l = vm.list();
        for (size_t i = 0; i < ps.size(); i++) if (ps[i].revents) l->v.push_back(tuple(vm, {bigNum(vm, ids[i]), Value::num(((ps[i].revents & (POLLIN | POLLHUP | POLLERR)) ? 1 : 0) | ((ps[i].revents & (POLLOUT | POLLERR)) ? 2 : 0))}));
        return Value::obj(l);
    });
    // start_tls(socket, host, verify, ca file or None): from now on the connection is encrypted
    def("start_tls", 4, 4, [](VM& vm, int, Value* a, const KwArgs*) {
        Sock& k = sockOf(vm, a[0]);
        auto& o = ssl();
        if (!o.ok) vm.fail("OSError", "https needs OpenSSL: install the system package with libssl (version 1.1 or 3)");
        const std::string host = strArg(vm, a[1], "server_hostname");
        const bool verify = vm.truthy(a[2]);
        void* ctx = o.CTX_new(o.TLS_client_method());
        if (!ctx) sslFail(vm, k, "TLS");
        if (verify) {
            if (!a[3].isNil()) { const std::string ca = pathArg(vm, a[3], "cafile"); vm.checkRead(ca); if (o.CTX_load(ctx, ca.c_str(), nullptr) != 1) { o.CTX_free(ctx); osFail(vm, ENOENT, ca); } }
            else {
                o.CTX_default_paths(ctx);
                for (const char* f : {"/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/cert.pem", "/data/data/com.termux/files/usr/etc/tls/cert.pem"}) if (o.CTX_load(ctx, f, nullptr) == 1) break;
                o.systemRoots(ctx);
                while (o.ERR_get()) {}
            }
        }
        o.CTX_set_verify(ctx, verify ? 1 : 0, nullptr);
        void* s = o.New(ctx);
        o.CTX_free(ctx);                        // the connection keeps its own reference
        if (!s) sslFail(vm, k, "TLS");
        k.ssl = s;
        o.set_fd(s, (int)k.s);
        in6_addr ip;
        const bool isIp = inet_pton(AF_INET, host.c_str(), &ip) == 1 || inet_pton(AF_INET6, host.c_str(), &ip) == 1;
        if (!isIp) o.ctrl(s, 55, 0, (void*)host.c_str());           // SSL_CTRL_SET_TLSEXT_HOSTNAME
        if (verify) { if (isIp) o.param_ip(o.get0_param(s), host.c_str()); else o.set1_host(s, host.c_str()); }
        if (sslLoop(vm, k, "TLS handshake", [&] { return o.Connect(s); }) <= 0) sslFail(vm, k, "TLS handshake: the connection was closed");
        return Value::nil();
    });
    def("has_tls", 0, 0, [](VM&, int, Value*, const KwArgs*) { return Value::boolean(ssl().ok); });
#ifdef _WIN32
    // https(method, host, port, path, header text, body, seconds) → (status, header text, body), by the system's own TLS
    def("https", 7, 7, [](VM& vm, int, Value* a, const KwArgs*) {
        auto wide = [](const std::string& s) { std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; };
        const std::string host = strArg(vm, a[1], "host");
        const int port = (int)vm.intArg(a[2], "port");
        vm.checkNet(host, port);
        const std::wstring method = wide(strArg(vm, a[0], "method")), h = wide(host), path = wide(strArg(vm, a[3], "path")), head = wide(strArg(vm, a[4], "headers"));
        const std::string body = bytesArg(vm, a[5], "body");
        const int ms = a[6].isNil() ? 0 : (int)(vm.numArg(a[6], "timeout") * 1000);
        std::string out, headers;
        DWORD status = 0, err = 0;
        bool big = false;
        {
            VM::Unlocked u(vm);
            HINTERNET s = WinHttpOpen(L"vx", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0), c = nullptr, r = nullptr;
            if (s && ms) WinHttpSetTimeouts(s, ms, ms, ms, ms);
            if (s) c = WinHttpConnect(s, h.c_str(), (INTERNET_PORT)port, 0);
            if (c) r = WinHttpOpenRequest(c, method.c_str(), path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
            DWORD off = WINHTTP_DISABLE_REDIRECTS;
            if (r) WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
            if (r && WinHttpSendRequest(r, head.c_str(), (DWORD)-1, (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0) && WinHttpReceiveResponse(r, nullptr)) {
                DWORD n = sizeof status;
                WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &n, nullptr);
                n = 0;
                WinHttpQueryHeaders(r, WINHTTP_QUERY_RAW_HEADERS_CRLF, nullptr, nullptr, &n, nullptr);
                std::wstring w(n / sizeof(wchar_t), L'\0');
                if (n && WinHttpQueryHeaders(r, WINHTTP_QUERY_RAW_HEADERS_CRLF, nullptr, w.data(), &n, nullptr)) for (wchar_t ch : w) if (ch) headers += (char)ch;
                char b[65536];
                DWORD got = 0;
                while (WinHttpReadData(r, b, sizeof b, &got) && got) { out.append(b, got); if (out.size() > vm.limits.maxString) { big = true; break; } }
            } else err = GetLastError();
            for (HINTERNET x : {r, c, s}) if (x) WinHttpCloseHandle(x);
        }
        if (big) vm.fail("MemoryError", "response too large");
        if (!status) { if (err == ERROR_WINHTTP_TIMEOUT) vm.fail("TimeoutError", "timed out"); vm.fail("OSError", "https request failed (Windows error " + std::to_string(err) + ")"); }
        Value ho = vm.text(headers), bo = vm.bytes(std::move(out));
        return tuple(vm, {Value::num(status), ho, bo});
    });
#endif
    auto num = [&](const char* n, int v) { m->set(vm.strv(n), Value::num(v)); };
    num("AF_INET", AF_INET); num("AF_INET6", AF_INET6); num("AF_UNSPEC", AF_UNSPEC); num("SOCK_STREAM", SOCK_STREAM); num("SOCK_DGRAM", SOCK_DGRAM);
    num("SOL_SOCKET", SOL_SOCKET); num("SO_REUSEADDR", SO_REUSEADDR); num("SO_KEEPALIVE", SO_KEEPALIVE); num("SO_BROADCAST", SO_BROADCAST); num("SO_RCVBUF", SO_RCVBUF); num("SO_SNDBUF", SO_SNDBUF);
    num("IPPROTO_TCP", IPPROTO_TCP); num("IPPROTO_UDP", IPPROTO_UDP); num("TCP_NODELAY", TCP_NODELAY); num("MSG_PEEK", MSG_PEEK);
#ifndef _WIN32
    num("SHUT_RD", SHUT_RD); num("SHUT_WR", SHUT_WR); num("SHUT_RDWR", SHUT_RDWR);
#else
    num("SHUT_RD", SD_RECEIVE); num("SHUT_WR", SD_SEND); num("SHUT_RDWR", SD_BOTH);
#endif
}

}  // namespace vx
