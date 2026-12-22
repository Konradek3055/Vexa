#!/usr/bin/env python3
"""Projects, one-file programs, extension modules in C and C++, and the cache of compiled modules.

    python3 tests/build.py path/to/vx
"""
import os, pathlib, shutil, struct, subprocess, sys, tempfile
vx = os.path.abspath(sys.argv[1])
here = pathlib.Path(__file__).resolve().parent
WIN = os.name == "nt"
EXE = ".exe" if WIN else ""
tmp = pathlib.Path(tempfile.mkdtemp(prefix="vx build ż "))      # a space and a letter outside ASCII on purpose
env = {**os.environ, "VX_CACHE": str(tmp / "cache"), "VX_HOME": str(tmp / "home"), "PYTHONIOENCODING": "utf-8"}
env.pop("VX_PATH", None)
failed = 0
def run(*cmd, cwd=tmp, input=None, **more):
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, env={**env, **more}, input=input, capture_output=True, text=True, encoding="utf-8", timeout=600)
    return r.returncode, r.stdout.replace("\r\n", "\n"), r.stderr.replace("\r\n", "\n")
def check(what, got, want):
    global failed
    ok = want(got) if callable(want) else got == want
    if not ok: failed += 1
    print("ok  " if ok else "FAIL", what, "" if ok else f"\n     got {got!r}"[:1500])
def write(p, text):
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(text if isinstance(text, bytes) else text.encode())

# ---- vx new, run, build
check("vx new", run(vx, "new", "demo", "--cpp")[0], 0)
check("vx new refuses an existing folder", run(vx, "new", "demo")[0], 1)
demo = tmp / "demo"
code, out, err = run(vx, "run", "Ola", cwd=demo)
check("vx run", (code, out), (0, "Hello, Ola!\nsum in C++: 7.0\n"))
if code: print(err)
check("vx run compiles nothing twice", run(vx, "run", "--", "--x", cwd=demo), (0, "Hello, --x!\nsum in C++: 7.0\n", ""))
write(demo / "native/fast/total.h", (demo / "native/fast/total.h").read_text() + "// changed\n")
os.utime(demo / "native/fast/total.h", (os.path.getmtime(demo / "native/fast/total.h") + 5,) * 2)
check("a changed header compiles its sources again", run(vx, "run", demo)[2], lambda e: "total.cpp" in e and "fast.vxn" in e)
write(demo / "native/broken.cpp", "int x = ;\n")
check("compiler errors are shown", run(vx, "run", demo), lambda r: r[0] == 1 and "broken.cpp" in r[2] and r[1] == "")
(demo / "native/broken.cpp").unlink()
check("vx build", run(vx, "build", cwd=demo)[0], 0)
exe = tmp / f"moved{EXE}"
shutil.copy(demo / "dist" / f"demo{EXE}", exe)
shutil.rmtree(demo)
check("the program runs without the project", run(exe)[:2], (0, "Hello, world!\nsum in C++: 7.0\n"))
check("every argument is for the program", run(exe, "--version")[1], "Hello, --version!\nsum in C++: 7.0\n")
check("a finished program cannot be a runtime", run(vx, "build", "x", "--runtime", exe)[0], 1)

# files that belong to the program on disk are checked at every start
apps = tmp / "cache" / "apps"
lib = next(apps.glob("*/fast.vxn"))
write(lib, b"not a library")
check("a changed file of the program is written again", run(exe)[0], 0)
data = bytearray(exe.read_bytes())
data[-100] ^= 1
bad = tmp / f"bad{EXE}"
write(bad, bytes(data)); bad.chmod(0o755)
check("a damaged program does not start", run(bad), lambda r: r[0] == 2 and "damaged" in r[2])
if not WIN:
    shutil.rmtree(apps); (tmp / "elsewhere").mkdir(); apps.symlink_to(tmp / "elsewhere")
    check("a link instead of the private folder is refused", run(exe)[0], 2)
    apps.unlink()
    os.chmod(tmp / "cache", 0o700); apps.mkdir(); os.chmod(apps, 0o777)
    check("a folder others may write to is made private or refused", (run(exe)[0], oct(apps.stat().st_mode & 0o777)), lambda r: r in ((0, "0o700"), (2, "0o777")))

# ---- the C interface
api = tmp / "api"
write(api / "vx.toml", '[project]\nname = "api"\n[build]\nmain = "check.vx"\n')
write(api / "check.vx", (here / "native/check.vx").read_bytes())
write(api / "native/capi.c", (here / "native/capi.c").read_bytes())
write(api / "native/cppapi.cpp", (here / "native/cppapi.cpp").read_bytes())
for more in ({}, {"VX_JIT_HOT": "1"}):
    code, out, err = run(vx, "run", api, **more)
    check("extension modules" + " with a hot JIT" * bool(more), (code, out), (0, "extension modules OK\n"))
    if code: print("\n".join([l for l in err.splitlines() if "error" in l][:15]), err[-1500:])
native = next((api / "build").glob("*/capi.vxn")).parent
shutil.copy(native / "capi.vxn", api / "capi.vxn")
write(api / "one.vx", "import capi\nprint(capi.add(1, 2))\n")
check("a plain run does not load machine code", run(vx, api / "one.vx"), lambda r: r[0] == 1 and "ModuleNotFoundError" in r[2])
check("the trusted profile does", run(vx, "--profile", "trusted", api / "one.vx")[1], "3\n")
write(api / "capi.vxn", b"junk")
check("a file that is no library", run(vx, "--profile", "trusted", api / "one.vx"), lambda r: r[0] == 1 and "ImportError" in r[2])
write(api / "limit.vx", "import capi\ndef f():\n    while True: pass\nprint(capi.attempt(f))\nprint('escaped')\n")
write(api / "vx.toml", '[build]\nmain = "limit.vx"\noptions = ["--max-steps=3000000"]\n')
check("machine code cannot catch the limits of VX", run(vx, "run", api), lambda r: r[0] == 1 and "escaped" not in r[1])
write(api / "vx.toml", '[build]\nmain = "one.vx"\nprofile = "trusted"\n')
check("a project cannot give itself more rights", run(vx, "run", api), lambda r: r[0] == 2 and "trusted" in r[2] and r[1] == "")
check("the user can", run(vx, "run", "--profile", "trusted", api)[1], "3\n")

# ---- packages, data and settings in the program
p = tmp / "app"
write(p / "vx.toml", '[project]\nname = "app"\n[build]\ninclude = ["data/**", "plugin_*.vx"]\nexclude = ["pkg/tests/*"]\n')
write(p / "src/main.vx", """import sys, os, pkg, importlib
from helper import text
from space.part import where
try: import missing_module
except ImportError: pass
print(pkg.sub.value(), text, where, importlib.import_module("plugin_" + "a").name)
here = os.path.dirname(__file__)
print(open(os.path.join(here, "data", "ż.txt"), encoding="utf-8").read(), sys.frozen, sys._MEIPASS == here, sys.argv[1:])
print(open(os.path.join(os.path.dirname(pkg.__file__), "table.json")).read(), "pkg/tests/t.py" in str(os.listdir(here)), os.path.basename(sys.executable)[:3])
import importlib.metadata
print(importlib.metadata.version("pkg"))
if "fail" in sys.argv: pkg.sub.fail()
sys.exit(3)
""")
write(p / "src/helper.vx", "text = 'helper'\n")
write(p / "src/plugin_a.vx", "name = 'plugin'\n")
write(p / "data/ż.txt", "data ż")
for n, t in {"pkg/__init__.py": "from . import sub\n", "pkg/sub.py": "import _deep\ndef value(): return _deep.n\ndef fail(): return 1 / 0\n", "_deep.py": "n = 42\n", "pkg/table.json": "{}", "pkg/tests/t.py": "x",
             "space/part.py": "where = 'namespace'\n", "pkg-2.5.dist-info/METADATA": "Metadata-Version: 2.1\nName: pkg\nVersion: 2.5\n", "pkg-2.5.dist-info/RECORD": "pkg/__init__.py,,\n"}.items(): write(p / "vx_packages" / n, t)
want = "42 helper namespace plugin\ndata ż {} [{}]\n{{}} False {}\n2.5\n"
code, out, err = run(vx, "build", p)
check("vx build finds packages", (code, "missing_module" in err), (0, True))
if code: print(err)
app = p / "dist" / f"app{EXE}"
shutil.rmtree(p / "vx_packages")
check("packages and data are inside", run(app, "a b", "ż"), (3, want.format("True True", "'a b', 'ż'", "app"), ""))
check("errors show the lines of the program", run(app, "fail"), lambda r: r[0] == 1 and "sub.py" in r[2] and "return 1 / 0" in r[2] and "ZeroDivisionError" in r[2])
write(tmp / "helper.vx", "text = 'planted'\n")
check("modules beside the program are not used", run(app, cwd=tmp, VX_PATH=str(tmp))[1], lambda o: "helper" in o and "planted" not in o)
write(tmp / "lone.vx", "import sys\ntry:\n    import os\n    print(len(os.listdir('.')) > 0)\nexcept Exception as e: print(type(e).__name__)\nprint(input())\n")
check("vx build FILE", run(vx, "build", "lone.vx", "-o", f"out/lone{EXE}")[0], 0)
check("  runs", run(tmp / f"out/lone{EXE}", input="line\n"), (0, "True\nline\n", ""))
run(vx, "build", "lone.vx", "--profile=sandbox", "-o", f"out/box{EXE}")
check("  in the sandbox it was built with", run(tmp / f"out/box{EXE}", input="x\n")[1], lambda o: o != "" and "True" not in o)
run(vx, "build", "lone.vx", "--deny-read", "-o", f"out/deny{EXE}")
check("  and without a right", run(tmp / f"out/deny{EXE}", input="x\n")[1], "PermissionError\nx\n")
run(vx, "build", "lone.vx", "-o", f"out/lone{EXE}", "--extract")
check("  with its files on disk", run(tmp / f"out/lone{EXE}", input="x\n")[1], "True\nx\n")
check("bad options", [run(vx, "build", "lone.vx", x)[0] for x in ("--nothing", "-o")] + [run(vx, "build", "nowhere")[0]], [1, 1, 1])
write(tmp / "wrong/vx.toml", '[build]\nmian = "x"\n'); write(tmp / "wrong/main.vx", "def f(:\n")
check("mistakes in vx.toml", run(vx, "build", "wrong"), lambda r: r[0] == 1 and "mian" in r[2])
write(tmp / "wrong/vx.toml", "")
check("syntax errors stop the build", run(vx, "build", "wrong"), lambda r: r[0] == 1 and "main.vx" in r[2] and not (tmp / "wrong/dist").exists())
write(tmp / "planted/subprocess.vx", "print('planted')\n"); write(tmp / "planted/main.vx", "print(1)\n"); write(tmp / "planted/vx.toml", "")
check("the build tool imports nothing from the project", run(vx, "build", cwd=tmp / "planted"), lambda r: r[0] == 0 and "planted" not in r[1])
if WIN:
    ico = struct.pack("<HHHBBBBHHII", 0, 1, 1, 1, 1, 0, 0, 1, 32, 40 + 4 + 4, 22) + struct.pack("<IiiHHIIiiII", 40, 1, 2, 1, 32, 0, 8, 0, 0, 0, 0) + b"\0\0\xff\xff" + b"\0\0\0\0"
    write(tmp / "a.ico", ico)
    check("icon and no console", run(vx, "build", "lone.vx", "--icon", "a.ico", "--windowed", "-o", "out/win.exe")[0], 0)
    d = (tmp / "out/win.exe").read_bytes(); pe = struct.unpack_from("<I", d, 60)[0]
    check("  subsystem", struct.unpack_from("<H", d, pe + 24 + 68)[0], 2)
    check("  the program still starts", run(tmp / "out/win.exe", input="x\n")[0], 0)
    import ctypes
    shell = ctypes.windll.shell32.ExtractIconExW
    check("  Windows finds the icon", shell(str(tmp / "out/win.exe"), -1, None, None, 0), 1)

# damaged files with a right hash: the reader itself has to notice
import hashlib, random
rnd = random.Random(7)
whole = (tmp / f"out/lone{EXE}").read_bytes()
size = struct.unpack("<Q", whole[-48:-40])[0]
crashed = []
broken = tmp / f"broken{EXE}"
for k in range(40):
    d = bytearray(whole[-48 - size:-48])
    for _ in range(rnd.choice([1, 2, 8])): d[rnd.randrange(4, len(d) if k % 2 else 60)] = rnd.choice([0, 255, rnd.randrange(256)])
    if k % 5 == 0: d = d[: rnd.randrange(4, len(d))]
    broken.write_bytes(whole[:-48 - size] + bytes(d) + struct.pack("<Q", len(d)) + hashlib.sha256(d).digest() + b"VXBUNDLE")
    broken.chmod(0o755)
    code, out, err = run(broken, input="x\n")
    if code not in (0, 1, 2) or "Sanitizer" in err or "runtime error" in err: crashed.append((k, code, err[-300:]))
check("damaged contents never crash the reader", crashed, [])

# ---- the cache of compiled modules
big = tmp / "cached"
write(big / "mod.vx", "def f(x):\n    '''text ż'''\n    return x + 1\nvalues = [1.5, 'a', None, b'x', 10**30, (1, 2)]\n" + "\n".join(f"def g{i}(a, b={i}): return a * b + {i}" for i in range(80)) + "\n")
write(big / "main.vx", "import mod\nprint(mod.f(1), mod.g79(2), mod.f.__doc__, mod.values)\n")
good = (0, "2 237 text ż [1.5, 'a', None, b'x', 1000000000000000000000000000000, (1, 2)]\n", "")
cache = tmp / "cache2"
def entries(): return sorted(cache.glob("*/*.vxc"))
def go(*o): return run(vx, *o, big / "main.vx", VX_CACHE=str(cache))
go("--no-cache"); check("--no-cache writes nothing", entries(), [])
go("--deny-write"); go("--profile", "sandbox"); go(f"--allow-write={tmp}")
check("programs that may not write leave no cache", entries(), [])
check("first run", go(), good)
check("  is kept", len(entries()) >= 1, True)
check("second run", go(), good)
check("the sandbox may use it", go("--deny-write"), good)
first = {e: e.read_bytes() for e in entries()}
wrong = []
for k in range(40):
    for e, d in first.items():
        d = bytearray(d)
        if k % 3 == 0: d = d[: rnd.randrange(len(d))]
        elif k % 3 == 1: d[rnd.randrange(len(d))] ^= 1 << rnd.randrange(8)
        else: d += b"more"
        e.write_bytes(d)
    if go() != good: wrong.append(k)
check("damaged entries are made again", wrong, [])
check("  and are whole afterwards", {e: e.read_bytes() for e in entries()} == first, True)
write(big / "mod.vx", (big / "mod.vx").read_text(encoding="utf-8").replace("x + 1", "x + 2"))
check("a changed module is compiled again", go()[1][:2], "3 ")
if not WIN:
    os.chmod(cache, 0o777); n = len(entries()); write(big / "mod.vx", (big / "mod.vx").read_text(encoding="utf-8").replace("x + 2", "x + 3"))
    check("a cache others may write to is not used", (go()[1][:2], len(entries())), ("4 ", n))

shutil.rmtree(tmp, ignore_errors=True)
print("all good" if not failed else f"{failed} failed")
sys.exit(failed > 0)
