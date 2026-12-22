// vx – the stand-alone interpreter of the VX language (without the game engine).
//
//   vx                          interactive console (REPL)
//   vx [options] program.vx …   runs a program (also .py); its arguments are in `args` and sys.argv
//   vx -c "code"  /  vx -m name code from the command line / a module as a program
//   vx --check program.vx       checks the syntax without running
//   vx pm …                     package manager (vx pm help)
//
// The profile says what a program may do outside the VM: sandbox (nothing), standard (files, network; the default), trusted (also other
// programs). Only these switches choose it; no program can change its own rights.
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "../src/vx/vx.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#endif

using namespace vx;
namespace fs = std::filesystem;

static const char* VERSION = "VX 1.1 (C++20, bytecode VM)";
static VM* running = nullptr;
static bool onTerminal = false;

static const char* HELP = R"(
  vx                        interactive console
  vx [options] program.vx   run a program (its arguments follow; they are in `args` and sys.argv)
  vx [options] -c "code"    run code from the command line
  vx [options] -m module    run a module as a program
  vx --check program.vx     check the syntax only
  vx pm help                package manager
  vx --version

What the program may do (only you decide, a program cannot change it):
  --profile sandbox         no files, network, environment, threads or other programs
  --profile standard        files, network, environment, threads (the default)
  --profile trusted         everything, also running other programs
  --allow-read[=DIR,…]  --allow-write[=DIR,…]  --allow-net[=HOST,…]  --allow-env  --allow-threads  --allow-run
  --deny-read  --deny-write  --deny-net  --deny-env  --deny-threads  --deny-run
                            change single rights; with a list only these folders or hosts
Speed:
  --jit  --no-jit           machine code for hot loops; on by default, off in the sandbox
Limits:
  --max-steps=N             stop after about N instructions
  --max-memory=MB           limit of the memory for objects
)";

struct Options {
    Policy policy = Policy::make(Policy::Standard);
    int jit = -1;                                   // -1: on, except in the sandbox
    int64_t steps = 0;
    size_t memory = 0;
};

static void setupConsole() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    onTerminal = _isatty(1) != 0;
#else
    onTerminal = isatty(1) != 0;
    signal(SIGPIPE, SIG_IGN);
#endif
    signal(SIGINT, [](int) { if (running) running->interrupted = true; });
}

static bool readFile(const std::string& path, std::string& out) {
    std::error_code ec;
    if (!fs::is_regular_file(fs::u8path(path), ec)) return false;
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

/** Folder of packages installed for this user. */
static std::string userPackages() {
    if (const char* p = std::getenv("VX_HOME")) return std::string(p) + "/packages";
#ifdef _WIN32
    const char* h = std::getenv("USERPROFILE");
#else
    const char* h = std::getenv("HOME");
#endif
    return h ? std::string(h) + "/.vx/packages" : "";
}

// `import name`: name.vx, name/__init__.vx, name.py or name/__init__.py in the program's folder, vx_packages, the folders of VX_PATH and
// the packages of the user. Folders are looked up at every import, so a program can add to sys.path.
static void setupImports(VM& vm, const std::string& baseDir) {
    std::vector<std::string> dirs{baseDir.empty() ? "." : baseDir};
    dirs.push_back(dirs[0] + "/vx_packages");
    if (const char* env = std::getenv("VX_PATH")) {
        std::string e = env, cur;
#ifdef _WIN32
        const char sep = ';';
#else
        const char sep = ':';
#endif
        for (char c : e) { if (c == sep) { if (!cur.empty()) dirs.push_back(cur); cur.clear(); } else cur += c; }
        if (!cur.empty()) dirs.push_back(cur);
    }
    if (std::string u = userPackages(); !u.empty()) dirs.push_back(u);
    vm.sysPath = dirs;
    const bool sandbox = vm.policy.profile == Policy::Sandbox;
    vm.moduleLoader = [&vm, dirs, sandbox](const std::string& name, std::string& src, std::string& path) {
        std::string rel = name;
        for (char& c : rel) if (c == '.') c = '/';
        std::vector<std::string> where = dirs;
        if (!sandbox) if (Value* sys = vm.modules->find(vm.strv("sys"))) if (moduleDict(*sys)) if (Value* p = moduleDict(*sys)->find(vm.strv("path")); p && p->isObj() && p->o->type == OT::List) {
            where.clear();
            for (auto& x : ((ObjList*)p->o)->v) if (x.isObj() && x.o->type == OT::Str) where.push_back(((ObjStr*)x.o)->s.empty() ? "." : ((ObjStr*)x.o)->s);
        }
        const size_t dot = name.rfind('.');
        if (!sandbox && dot != std::string::npos) if (Value* parent = vm.modules->find(vm.strv(name.substr(0, dot)))) {        // pkg.sub: in the places the package names
            Value p;
            VM::Attempt attempt(vm);
            try { p = vm.getAttr(*parent, vm.str("__path__")); } catch (VxError& e) { if (e.fatal) throw; attempt.undo(); }
            if (p.isObj() && p.o->type == OT::List) {
                where.clear();
                rel = name.substr(dot + 1);
                for (auto& x : ((ObjList*)p.o)->v) if (x.isObj() && x.o->type == OT::Str) where.push_back(((ObjStr*)x.o)->s);
            }
        }
        std::error_code ec;
        std::string folder;
        for (auto& d : where) {
            for (const char* end : {".vx", "/__init__.vx", "/init.vx", ".py", "/__init__.py"}) {
                const std::string cand = d + "/" + rel + end;
                if (readFile(cand, src)) { path = std::string(end) == "/init.vx" ? d + "/" + rel + "/__init__.vx" : cand; return true; }
            }
            if (folder.empty() && fs::is_directory(fs::u8path(d + "/" + rel), ec)) folder = d + "/" + rel + "/";
        }
        if (folder.empty()) return false;
        src.clear();                    // a folder without __init__: a namespace package
        path = folder;
        return true;
    };
}

static void configure(VM& vm, const std::vector<std::string>& args, const Options& o) {
    vm.limits.instructionsPerRun = o.steps ? o.steps : 50'000'000'000LL;   // a few minutes of computing per run
    vm.limits.maxDepth = 1000;
    vm.limits.maxObjects = 50'000'000;
    vm.limits.maxCollection = 50'000'000;
    vm.limits.maxString = 256u << 20;
    vm.limits.maxIntWords = 1u << 22;           // about 40 million digits
    vm.limits.maxStringBytes = (size_t)4 << 30;
    vm.limits.maxPoolBytes = o.memory ? o.memory << 20 : (size_t)4 << 30;
    if (o.memory) { vm.limits.maxStringBytes = o.memory << 20; vm.limits.maxString = std::min<size_t>(vm.limits.maxString, o.memory << 18); vm.limits.maxCollection = std::min<size_t>(vm.limits.maxCollection, o.memory << 14); }
    vm.keepSources = true;
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
    vm.limits.nativeStack = std::max<size_t>(vm.limits.nativeStack, 2u << 20);       // the stacks have 8 MB here (Windows: CMakeLists.txt)
#endif
    vm.policy = o.policy;
    vm.jitOn = o.jit < 0 ? o.policy.profile != Policy::Sandbox : o.jit == 1;
    auto write = [](const std::string& s, bool err) {
        if (err) { fflush(stdout); fwrite(s.data(), 1, s.size(), stderr); fflush(stderr); return; }
        fwrite(s.data(), 1, s.size(), stdout);
        if (onTerminal) fflush(stdout);
    };
    vm.writeRaw = write;
    vm.print = [write](const std::string& s) { write(s + "\n", false); };
    vm.printErr = [write](const std::string& s) { write(s + "\n", true); };
    vm.defineNative("input", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc > 0) { std::string p = vm.toStr(a[0]); fwrite(p.data(), 1, p.size(), stdout); }
        fflush(stdout);
        std::string line;
        bool ok;
        { VM::Unlocked u(vm); ok = (bool)std::getline(std::cin, line); }
        if (!ok) { std::cin.clear(); clearerr(stdin); if (vm.interrupted.exchange(false)) vm.fail("KeyboardInterrupt", ""); vm.fail("EOFError", "EOF when reading a line"); }
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() > vm.limits.maxString) vm.error("input(): line too long");
        return vm.text(line);
    });
    for (const char* n : {"exit", "quit"}) vm.defineNative(n, [](VM& vm, int argc, Value* a, const KwArgs*) -> Value { vm.throwValue(vm.callValue(vm.global("SystemExit"), argc ? 1 : 0, a)); });
    if (vm.policy.profile == Policy::Sandbox) vm.installConsole(args); else vm.installStandard(args);
}

static int finish(VM& vm) {
    fflush(stdout);
    if (ferror(stdout)) return 1;
    (void)vm;
    return 0;
}

/** An error reached the top: prints it like Python (traceback on stderr) → exit status. */
static int finish(VM& vm, VxError& e, const std::string& path) {
    const std::string trace = vm.lastTrace;
    vm.lastTrace.clear();
    const bool exits = e.payload.isObj() && e.payload.o->type == OT::Inst && vm.isInstance(e.payload, vm.global("SystemExit"));
    int code = 1;
    std::string text;
    if (exits) {                                // sys.exit(code): number → status, text → stderr and status 1
        Value c = vm.getAttr(e.payload, vm.str("code"));
        if (c.isNil()) code = 0;
        else if (c.isNum() || c.isBool()) code = (int)vm.intArg(c, "exit");
        else text = vm.toStr(c) + "\n";
    } else {
        text = !trace.empty() ? trace : path + ": " + e.full() + "\n";
        if (vm.errorIs(e, "KeyboardInterrupt")) code = 130;
    }
    if (!e.fatal) try { vm.instructionsLeft = vm.limits.instructionsPerRun; vm.closeFiles(); } catch (VxError& e2) { text += e2.full() + "\n"; }
    fflush(stdout);
    fwrite(text.data(), 1, text.size(), stderr);
    fflush(stderr);
    return code;
}

static int repl(const Options& o) {
    VM vm;
    running = &vm;
    configure(vm, {}, o);
    setupImports(vm, ".");
    printf("%s – console. Type VX code; an empty line ends a block (def/if/for…). exit() quits.\n", VERSION);
    std::string line;
    while (true) {
        printf(">>> ");
        fflush(stdout);
        if (!std::getline(std::cin, line)) { printf("\n"); return 0; }
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.find_first_not_of(" \t") == std::string::npos) continue;
        std::string code = line;
        // a block continues when the line ends with ':' or brackets are open
        auto needsMore = [](const std::string& c) {
            std::string t = c;
            while (!t.empty() && (t.back() == ' ' || t.back() == '\t')) t.pop_back();
            int depth = 0;
            for (char ch : c) { if (ch == '(' || ch == '[' || ch == '{') depth++; if (ch == ')' || ch == ']' || ch == '}') depth--; }
            return (!t.empty() && t.back() == ':') || depth > 0;
        };
        if (needsMore(line)) {
            while (true) {
                printf("... ");
                fflush(stdout);
                std::string more;
                if (!std::getline(std::cin, more)) break;
                if (!more.empty() && more.back() == '\r') more.pop_back();
                if (more.find_first_not_of(" \t") == std::string::npos) break;
                code += "\n" + more;
            }
        }
        try {
            // a bare expression → print its value
            std::string probe = "__repl_value = (" + code + ")\n";
            if (code.find('\n') == std::string::npos && VM::check(probe).empty()) {
                vm.runMain(probe + "if __repl_value is not None: print(repr(__repl_value))", "console");
            } else vm.runMain(code, "console");
        } catch (VxError& e) {
            if (vm.errorIs(e, "SystemExit") || (e.payload.isObj() && std::string(vm.typeName(e.payload)) == "SystemExit")) return finish(vm, e, "console");
            printf("%s", vm.lastTrace.empty() ? (e.full() + "\n").c_str() : vm.lastTrace.c_str());
        } catch (std::exception& e) {
            printf("Error: %s\n", e.what());
        }
    }
}

static bool list(const std::string& a, const char* name, std::vector<std::string>& out, bool& on) {
    const std::string n = name;
    if (a == n) { on = true; out.clear(); return true; }
    if (a.rfind(n + "=", 0) != 0) return false;
    on = true;
    std::string cur;
    for (char c : a.substr(n.size() + 1) + ",") { if (c == ',') { if (!cur.empty()) out.push_back(cur); cur.clear(); } else cur += c; }
    return true;
}

int main(int argc, char** argv) {
    setupConsole();
    Options o;
    std::string mode, target;
    int i = 1;
    std::vector<std::string> none;
    for (; i < argc; i++) {
        const std::string a = argv[i];
        auto& p = o.policy;
        if (a == "--version" || a == "-V" || a == "-v") { printf("%s\n", VERSION); return 0; }
        if (a == "--help" || a == "-h") { printf("%s\n%s", VERSION, HELP); return 0; }
        if (a == "--profile" || a.rfind("--profile=", 0) == 0) {
            const std::string v = a == "--profile" ? (++i < argc ? argv[i] : "") : a.substr(10);
            if (v == "sandbox") p = Policy::make(Policy::Sandbox);
            else if (v == "standard") p = Policy::make(Policy::Standard);
            else if (v == "trusted") p = Policy::make(Policy::Trusted);
            else { fprintf(stderr, "vx: --profile must be sandbox, standard or trusted\n"); return 2; }
            continue;
        }
        if (list(a, "--allow-read", p.readRoots, p.read) || list(a, "--allow-write", p.writeRoots, p.write) || list(a, "--allow-net", p.hosts, p.net) ||
            list(a, "--allow-env", none, p.env) || list(a, "--allow-threads", none, p.threads) || list(a, "--allow-run", none, p.run)) {
            // modules like os and socket exist from the standard profile up; the single rights still decide
            if (p.profile == Policy::Sandbox) p.profile = Policy::Standard;
            continue;
        }
        if (a == "--deny-read") { p.read = false; continue; }
        if (a == "--deny-write") { p.write = false; continue; }
        if (a == "--deny-net") { p.net = false; continue; }
        if (a == "--deny-env") { p.env = false; continue; }
        if (a == "--deny-threads") { p.threads = false; continue; }
        if (a == "--deny-run") { p.run = false; continue; }
        if (a == "--jit" || a == "--no-jit") { o.jit = a == "--jit"; continue; }
        if (a.rfind("--max-steps=", 0) == 0) { o.steps = std::max(1LL, std::atoll(a.c_str() + 12)); continue; }
        if (a.rfind("--max-memory=", 0) == 0) { o.memory = (size_t)std::max(1LL, std::atoll(a.c_str() + 13)); continue; }
        if (a == "--check" || a == "-c" || a == "-m") { mode = a; target = ++i < argc ? argv[i] : ""; i++; break; }
        if (a.size() > 1 && a[0] == '-') { fprintf(stderr, "vx: unknown option %s (vx --help)\n", a.c_str()); return 2; }
        if (a == "pm") { mode = "-m"; target = "vxpm"; i++; break; }
        target = a;
        i++;
        break;
    }
    // running programs also means running them with any rights: limited files or network would be easy to get around
    if (o.policy.run && (!o.policy.readRoots.empty() || !o.policy.writeRoots.empty() || !o.policy.hosts.empty())) fprintf(stderr, "vx: note: a program that may run other programs can get around the limits on files and hosts\n");
    if (target.empty() && mode.empty()) return repl(o);
    if (target.empty()) { fprintf(stderr, "vx: %s needs an argument\n", mode.c_str()); return 2; }
    std::string src, path = target, base = ".";
    if (mode == "-c") { src = target; path = "<command>"; }
    else if (mode == "-m") {
        for (char c : target) if (!(std::isalnum((unsigned char)c) || c == '_' || c == '.')) { fprintf(stderr, "vx: bad module name\n"); return 2; }
        path = "<" + target + ">";
        src = "from runpy import _main\n_main(" + std::string("\"") + target + "\")\n";
    } else if (path == "-") { std::stringstream ss; ss << std::cin.rdbuf(); src = ss.str(); path = "<stdin>"; }
    else {
        std::error_code ec;
        if (fs::is_directory(fs::u8path(path), ec)) for (const char* n : {"/__main__.vx", "/main.vx", "/__main__.py"}) if (fs::exists(fs::u8path(path + n), ec)) { path += n; break; }
        if (!readFile(path, src)) { fprintf(stderr, "vx: cannot open file '%s'\n", path.c_str()); return 2; }
        const size_t slash = path.find_last_of("/\\");
        base = slash == std::string::npos ? "." : slash == 0 ? "/" : path.substr(0, slash);
    }
    if (mode == "--check") {
        const std::string err = VM::check(src);
        if (err.empty()) { printf("%s: syntax OK\n", path.c_str()); return 0; }
        fprintf(stderr, "%s: %s\n", path.c_str(), err.c_str());
        return 1;
    }
    std::vector<std::string> args;
    for (; i < argc; i++) args.push_back(argv[i]);
    int code = 0;
    {
        auto* vm = new VM();
        running = vm;
        configure(*vm, args, o);
        vm->ownsProcess = true;
        vm->sysArgv.push_back(mode == "-c" ? "-c" : path);
        for (auto& a : args) vm->sysArgv.push_back(a);
        setupImports(*vm, base);
        if (path[0] != '<') vm->setGlobal("__file__", vm->strv(path));
        try {
            vm->runMain(src, path);
            vm->closeFiles();
            code = finish(*vm);
        } catch (VxError& e) { code = finish(*vm, e, path); }
        catch (std::exception& e) { fflush(stdout); fprintf(stderr, "%s: error: %s\n", path.c_str(), e.what()); code = 1; }
        running = nullptr;
        fflush(stdout);
        if (!vm->stopThreads(2)) { fflush(stderr); std::_Exit(code); }        // a daemon thread sits in a system call
        // the memory is given back by the system: freeing millions of objects one by one would only delay the exit
        vm->nativeState.clear();
        fflush(stderr);
#ifndef __SANITIZE_ADDRESS__
        std::_Exit(code);
#else
        delete vm;
#endif
    }
    return code;
}
