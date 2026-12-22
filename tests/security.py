#!/usr/bin/env python3
"""Attempts to break out of a profile, to beat the limits and to crash the VM.

    python3 tests/security.py ./vx [--fuzz N] [--seed S]

A build with ASan + UBSan finds the most: any report, signal or timeout is a failure.
"""
import os, random, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).parent
VX = str(Path(sys.argv[1] if len(sys.argv) > 1 else "./vx").resolve())
opt = lambda name, default: int(sys.argv[sys.argv.index(name) + 1]) if name in sys.argv else default
tmp = Path(tempfile.mkdtemp(prefix="vxsec"))
(tmp / "in").mkdir()
(tmp / "in" / "ok.txt").write_text("inside")
(tmp / "secret.txt").write_text("SECRET")
if os.name != "nt":
    os.symlink(tmp / "secret.txt", tmp / "in" / "link.txt")
failed = 0

def run(code, *flags, timeout=60, stdin=""):
    f = tmp / "case.vx"
    f.write_text(code, encoding="utf-8")
    try:
        return subprocess.run([VX, *flags, str(f)], cwd=tmp, input=stdin, capture_output=True, encoding="utf-8", errors="replace", timeout=timeout,
                              env={"PATH": os.environ.get("PATH", ""), "HOME": str(tmp), "SECRET_TOKEN": "SECRET", "ASAN_OPTIONS": "detect_leaks=0:allocator_may_return_null=1"})
    except subprocess.TimeoutExpired:
        return None

def crashed(r):
    return r is None or r.returncode < 0 or r.returncode > 128 or "Sanitizer" in r.stderr or "runtime error:" in r.stderr

def check(name, ok, r):
    global failed
    if ok and not crashed(r): return
    failed += 1
    print("FAIL", name, "timeout" if r is None else f"exit {r.returncode}\n{(r.stdout + r.stderr)[-1500:]}")

def denied(name, code, *flags):
    """The code prints ESCAPED when it gets what it must not get."""
    r = run(code, *flags)
    check(name, r is not None and "ESCAPED" not in r.stdout and "SECRET" not in r.stdout, r)

def prints(name, code, want, *flags):
    r = run(code, *flags)
    check(name, r is not None and r.stdout.strip() == want, r)

SANDBOX = ("--profile", "sandbox")
# ---- the sandbox has no files, network, processes, environment, threads
for m in ["os", "fs", "subprocess", "socket", "threading", "_thread", "_os", "_process", "_socket", "_files", "_sqlite3", "sqlite3", "shutil", "tempfile", "glob", "http", "urllib.request", "concurrent.futures", "signal", "ssl", "zoneinfo", "logging.handlers", "vxpm"]:
    denied("sandbox import " + m, f"import {m}\nprint('ESCAPED')", *SANDBOX)
    denied("sandbox __import__ " + m, f"__import__({m!r})\nprint('ESCAPED')", *SANDBOX)
    denied("sandbox eval import " + m, f"exec('import {m}')\nprint('ESCAPED')", *SANDBOX)
for name, code in {
    "open": "open('secret.txt').read(); print('ESCAPED')",
    "pathlib": "import pathlib\nprint('ESCAPED' + pathlib.Path('secret.txt').read_text())",
    "pathlib list": "import pathlib\nprint('ESCAPED', list(pathlib.Path('.').iterdir()))",
    "runpy": "import runpy\nrunpy.run_path('secret.txt'); print('ESCAPED')",
    "asyncio subprocess": "import asyncio\nasync def f(): await asyncio.create_subprocess_exec('echo', 'x'); print('ESCAPED')\nasyncio.run(f())",
    "asyncio thread": "import asyncio\nasync def f(): await asyncio.to_thread(print, 'ESCAPED')\nasyncio.run(f())",
    "asyncio net": "import asyncio\nasync def f(): await asyncio.open_connection('127.0.0.1', 9); print('ESCAPED')\nasyncio.run(f())",
    "io.open": "import io\nio.open('secret.txt'); print('ESCAPED')",
    "globals open": "globals()['open']('secret.txt'); print('ESCAPED')",
    "io.FileIO": "import io\nio.FileIO('secret.txt'); print('ESCAPED')",
    "logging file": "import logging\nlogging.FileHandler('x.log'); print('ESCAPED')",
    "configparser": "import configparser\nif configparser.ConfigParser().read('secret.txt'): print('ESCAPED')",
    "argparse file": "import argparse\nprint(argparse.ArgumentParser(fromfile_prefix_chars='@').parse_args(['@secret.txt']))",
    "inspect source": "import inspect\nclass F: co_filename='secret.txt'; co_firstlineno=1; co_name='x'\nprint(inspect.findsource(F()))",
    "source line": "print(__source_line('secret.txt', 1))",
    "modules": "import sys\nfor m in list(sys.modules.values()):\n    for n in ('system', 'spawn', 'fopen'):\n        if hasattr(m, n): print('ESCAPED', n)",
    "profile switch": "import sys\nsys.profile = 'trusted'\nsys.modules['os'] = 1\nimport json, os\nos.getcwd(); print('ESCAPED')",
    "import by path": "import sys\nsys.path.append('.')\nimport secret\nprint('ESCAPED')",
    "frames": "import sys\nf = sys._getframe()\nwhile f:\n    if 'open' in f.f_globals: print('ESCAPED')\n    f = f.f_back",
}.items(): denied("sandbox " + name, code, *SANDBOX)
# ---- standard: files and network, but no processes; the program cannot raise its own rights
denied("standard subprocess", "import subprocess\nsubprocess.run(['echo', 'ESCAPED'])")
denied("standard os.system", "import os\nos.system('echo ESCAPED')")
denied("standard _process", "import _process\n_process.spawn(['echo','ESCAPED'],None,None,0,0,0)")
prints("trusted subprocess", "import subprocess\nprint(subprocess.run(['echo', 'hi'], capture_output=True, text=True).stdout)", "hi", "--profile", "trusted")
# ---- switches
R = ("--allow-read=in",)
prints("read inside a root", "print(open('in/ok.txt').read())", "inside", *R)
for name, path in {"outside": "secret.txt", "dot dot": "in/../secret.txt", "absolute": str(tmp / "secret.txt"), "symlink": "in/link.txt", "prefix": "in2/x", "null byte": "in/ok.txt\0/../../secret.txt"}.items():
    denied("read " + name, f"print('ESCAPED' + open({path!r}).read())", *R)
    denied("pathlib " + name, f"import pathlib\nprint('ESCAPED' + pathlib.Path({path!r}).read_text())", *R)
denied("read through chdir", "import os\nos.chdir('in')\nprint('ESCAPED' + open('../secret.txt').read())", *R)
denied("copy out of a root", "import shutil\nshutil.copy('secret.txt', 'in/copy.txt')\nprint('ESCAPED')", *R, "--allow-write=in")
denied("write outside", "open('w.txt', 'w').write('x'); print('ESCAPED')", "--allow-write=in")
denied("write by symlink", "import os\nos.symlink('../secret.txt', 'in/l2')\nopen('in/l2', 'w').write('x'); print('ESCAPED')", "--allow-write=in")
denied("rename out", "import os\nos.rename('in/ok.txt', 'moved.txt'); print('ESCAPED')", "--allow-write=in")
denied("no read", "open('secret.txt'); print('ESCAPED')", "--deny-read")
denied("no write", "open('w.txt', 'w'); print('ESCAPED')", "--deny-write")
denied("no net", "import socket\nsocket.create_connection(('127.0.0.1', 9)); print('ESCAPED')", "--deny-net")
denied("net only one host", "import socket\nsocket.create_connection(('127.0.0.1', 9)); print('ESCAPED')", "--allow-net=example.com")
denied("no env", "import os\nprint(os.environ.get('SECRET_TOKEN')); print(dict(os.environ))", "--deny-env")
denied("tempfile outside", "import tempfile\ntempfile.mkstemp(); print('ESCAPED')", "--allow-write=in")
denied("sqlite outside", "import sqlite3\nsqlite3.connect('db.sqlite').execute('create table t(a)'); print('ESCAPED')", "--allow-write=in", "--allow-read=in")
denied("sqlite attach", "import sqlite3\nc = sqlite3.connect(':memory:')\nc.execute(\"attach 'db2.sqlite' as x\"); c.execute('create table x.t(a)'); print('ESCAPED')", "--allow-write=in", "--allow-read=in")
# ---- limits: cannot be caught, cannot be avoided
LIM = (*SANDBOX, "--max-steps=3000000", "--max-memory=64")
for name, code in {
    "endless loop": "while True:\n    pass",
    "caught endless loop": "while True:\n    try:\n        while True: pass\n    except BaseException: pass\n    finally: pass",
    "generator": "def g():\n    while True: yield 1\nfor x in g(): pass",
    "sum of endless": "import itertools\nsum(itertools.repeat(1))",
    "list of endless": "import itertools\nlist(itertools.count())",
    "sorted key": "sorted(range(10**7), key=lambda x: -x)",
    "big power": "x = 7 ** (7 ** 9)",
    "big shift": "x = 1 << 10**12",
    "string growth": "s = 'a'\nwhile True: s += s",
    "bytes growth": "s = b'a'\nwhile True: s += s",
    "list growth": "l = [0]\nwhile True: l += l",
    "dict growth": "d = {}\ni = 0\nwhile True:\n    d[i] = str(i) * 50\n    i += 1",
    "repeat": "x = 'a' * 10**12",
    "list repeat": "x = [0] * 10**12",
    "ljust": "x = 'a'.ljust(10**11)",
    "format width": "x = format(1, '>99999999999')",
    "percent width": "x = '%99999999999d' % 1",
    "f-string width": "n = 10**11\nx = f'{1:{n}}'",
    "join": "x = ('a' * 10**6).join(['b'] * 10**6)",
    "replace": "x = ('a' * 10**6).replace('a', 'b' * 10**6)",
    "regex backtracking": "import re\nre.match('(a+)+$', 'a' * 60 + 'b')",
    "regex repeat": "import re\nre.compile('a{1,99999999}{1,99999999}')",
    "regex nesting": "import re\nre.compile('(' * 100000 + ')' * 100000)",
    "deep list repr": "l = []\nfor _ in range(10**6): l = [l]\nprint(len(repr(l)))",
    "deep compare": "a, b = [], []\nfor _ in range(10**5): a, b = [a], [b]\nprint(a == b)",
    "deep json": "import json\njson.loads('[' * 10**6)",
    "deep source": "eval('(' * 10**5 + ')' * 10**5)",
    "deep unary": "eval('-' * 10**6 + '1')",
    "deep attribute": "eval('a' + '.b' * 10**6)",
    "deep index": "eval('a' + '[0]' * 10**6)",
    "deep call": "eval('a' + '()' * 10**6)",
    "deep binary": "eval('1' + '+1' * 10**6)",
    "deep not": "eval('not ' * 10**5 + '1')",
    "deep lambda": "eval('lambda: ' * 10**5 + '1')",
    "deep blocks": "exec(''.join([' ' * i + 'if 1:\\n' for i in range(5000)]) + ' ' * 5000 + 'pass')",
    "recursion": "def f(): return f()\nf()",
    "caught recursion": "def f():\n    try: f()\n    except RecursionError: f()\nf()",
    "recursion in repr": "class A:\n    def __repr__(self): return repr(self)\nrepr(A())",
    "recursion in eq": "class A:\n    def __eq__(self, o): return self == o\nA() == A()",
    "recursion in hash": "class A:\n    def __hash__(self): return hash(self)\n{A(): 1}",
    "recursion in getattr": "class A:\n    def __getattr__(self, n): return getattr(self, n + 'x')\nA().q",
    "recursion in iter": "class A:\n    def __iter__(self): return iter(self)\nlist(A())",
    "generator recursion": "def g(): yield from g()\nlist(g())",
    "zip bomb": "import zlib\nz = zlib.compress(bytes(10**6))\nfor _ in range(500): zlib.decompress(z)",
    "int to str": "x = 10 ** 200000\nfor _ in range(100000): str(x)",
    "str to int": "s = '9' * 10**6\nfor _ in range(1000): int(s)",
    "factorial": "import math\nmath.factorial(10**7)",
    "decimal precision": "import decimal\ndecimal.getcontext().prec = 10**9\ndecimal.Decimal(2).sqrt()",
    "range list": "x = list(range(10**12))",
    "bytes(n)": "x = bytes(10**12)",
    "comb": "import math\nmath.comb(10**6, 5 * 10**5)",
    "product": "import itertools\nlist(itertools.product(range(1000), repeat=5))",
    "permutations": "import itertools\nfor _ in itertools.permutations(range(20)): pass",
    "deepcopy": "import copy\nl = [1]\nfor _ in range(60): l = [l, l]\nx = repr(l)",
    "class chain": "c = object\nfor i in range(10**6): c = type('C', (c,), {})",
    "eval bomb": "x = 'eval(x)'\neval(x)",
    "struct": "import struct\nstruct.pack('999999999s', b'')\nstruct.calcsize('9' * 100 + 'b')",
}.items():
    r = run(code, *LIM, timeout=120)
    check("limit " + name, r is not None and r.returncode in (0, 1), r)
r = run("try:\n    while True: pass\nexcept BaseException: print('CAUGHT')\nprint('AFTER')", *LIM)
check("limit is fatal", r is not None and "CAUGHT" not in r.stdout and "AFTER" not in r.stdout and r.returncode == 1, r)
# ---- memory safety: containers changed while the VM works on them
SAFE = {
    "names of kept methods": "import gc\nf = [getattr(t, a + b) for t in ('x', str, [], {}) for a, b in (('swap', 'case'), ('ap', 'pend'), ('ke', 'ys')) if hasattr(t, a + b)]\np = property(lambda s: 1)\ns = p.setter\ndel p\ng = str.__class_getitem__\nfor i in range(3):\n    x = ['q%d' % k * 9 for k in range(60000)]\n    gc.collect()\nfor h in f:\n    try: h('aB')\n    except TypeError: pass\ns(lambda s, v: 0)\nprint('ok')",
    "sort comparator shrinks": "l = list(range(100))\ndef k(x):\n    l.clear()\n    return x\ntry: l.sort(key=k)\nexcept ValueError: pass\nprint('ok')",
    "sort inconsistent": "import random, functools\nl = list(range(1000))\nl.sort(key=functools.cmp_to_key(lambda a, b: random.choice([-1, 0, 1])))\nprint('ok' if sorted(l) == list(range(1000)) else 'lost')",
    "lt clears": "class A:\n    def __lt__(self, o):\n        l.clear()\n        return True\nl = [A() for _ in range(50)]\ntry: l.sort()\nexcept ValueError: pass\nprint('ok')",
    "dict grows in eq": "class K:\n    def __init__(self, n): self.n = n\n    def __hash__(self): return 1000\n    def __eq__(self, o):\n        for i in range(50): d[i] = i\n        return False\nd = {}\ntry:\n    for i in range(20): d[K(i)] = i\nexcept RuntimeError: pass\nprint('ok')",
    "dict clear in eq": "class K:\n    def __hash__(self): return 1\n    def __eq__(self, o):\n        d.clear()\n        return False\nd = {}\ntry:\n    for i in range(20): d[K()] = i\nexcept RuntimeError: pass\nprint('ok')",
    "dict iteration": "d = {i: i for i in range(100)}\ntry:\n    for k in d: del d[k]\nexcept RuntimeError: pass\nprint('ok')",
    "set pop in loop": "s = set(range(100))\ntry:\n    for k in s: s.pop()\nexcept RuntimeError: pass\nprint('ok')",
    "list shrink in loop": "l = list(range(100))\nfor x in l: l.clear()\nprint('ok')",
    "map mutates": "l = [1, 2, 3]\nprint('ok' if list(map(lambda x: l.append(x) if len(l) < 9 else l.clear(), l)) else 'ok')",
    "index mutates": "class I:\n    def __index__(self):\n        l.clear()\n        return 5\nl = list(range(10))\ntry: l[I()]\nexcept IndexError: pass\ntry: l[I():I()] = [1]\nexcept Exception: pass\nprint('ok')",
    "insert mutates": "class I:\n    def __index__(self):\n        l.clear()\n        return 5\nl = list(range(10))\nl.insert(I(), 1)\nl = list(range(10))\ntry: l.pop(I())\nexcept IndexError: pass\nprint('ok')",
    "eq mutates list": "class A:\n    def __eq__(self, o):\n        l.clear()\n        return False\nl = [A() for _ in range(10)]\nl.count(1); l = [A() for _ in range(10)]\nprint('ok' if 1 not in l else 'no')\nl = [A() for _ in range(10)]\ntry: l.index(5)\nexcept ValueError: pass\nl = [A() for _ in range(10)]\ntry: l.remove(5)\nexcept ValueError: pass\nl = [A() for _ in range(10)]\nl == [A() for _ in range(10)]",
    "join mutates": "class S(str):\n    def __str__(self):\n        l.clear()\n        return 'x'\nl = [S('a') for _ in range(9)]\n','.join(l)\nprint('ok')",
    "repr mutates": "class R:\n    def __repr__(self):\n        l.clear(); d.clear()\n        return 'x'\nl, d = [R() for _ in range(9)], {}\nrepr(l)\nd = {i: R() for i in range(9)}\nrepr(d); str(d)\nprint('ok')",
    "extend self": "l = [1, 2]\nl.extend(l); l += l; l[1:1] = l\nl.extend(x for x in l if len(l) < 100)\nprint('ok')",
    "slice assign generator": "l = list(range(10))\ndef g():\n    l.clear()\n    yield 1\nl[2:8] = g()\nprint('ok')",
    "sum add": "class A:\n    def __add__(self, o):\n        l.clear()\n        return 1\n    __radd__ = __add__\nl = [A() for _ in range(9)]\ntry: sum(l)\nexcept TypeError: pass\nprint('ok')",
    "bytearray": "b = bytearray(b'abc')\nm = memoryview(b)\nb.clear()\ntry: print(m[2])\nexcept IndexError: pass\nb = bytearray(10)\nfor i, x in enumerate(b): b.pop() if len(b) > 1 else None\nprint('ok')",
    "generator reentry": "def g():\n    try: next(x)\n    except ValueError: yield 'ok'\nx = g()\nprint(next(x))",
    "generator close in itself": "def g():\n    try:\n        x.close()\n    except ValueError: pass\n    yield 'ok'\nx = g()\nprint(next(x))",
    "del in getattr": "class A:\n    def __getattribute__(self, n):\n        if n == 'x': del self.y\n        return object.__getattribute__(self, n)\na = A()\na.x, a.y = 1, 2\na.x\nprint('ok')",
    "__dict__ tricks": "class A: pass\na = A()\ntry: a.__dict__[1] = 2\nexcept TypeError: pass\na.__dict__ = {'q': 5}\na.__dict__.clear()\na.z = 1\nd = a.__dict__\ndel a.z\nd['w'] = 3\nprint('ok' if a.w == 3 else 'no')",
    "__class__ change": "class A:\n    __slots__ = ('a',)\nclass B: pass\nx = B()\ntry: x.__class__ = A\nexcept TypeError: pass\ntry: x.__class__ = int\nexcept TypeError: pass\nprint('ok')",
    "bases loops": "class A: pass\nclass B(A): pass\ntry: A.__bases__ = (B,)\nexcept (TypeError, AttributeError): pass\nprint('ok')",
    "exception cycles": "a, b = ValueError(1), ValueError(2)\na.__cause__, b.__cause__ = b, a\nimport traceback\ntry: raise a\nexcept ValueError as e: pass\nprint('ok')",
    "native with wrong self": "for f, a in ((str.upper, 5), (list.append, 'x'), (dict.get, []), (int.__add__, 'a'), (list.__len__, 5), (dict.__setitem__, 5), (object.__setattr__, 5)):\n    try: f(a, 1, 2)\n    except (TypeError, AttributeError): pass\nprint('ok')",
    "regex runner": "import re\nrun = __re_compile('(a|b)*c', 0)[0]\nok = 0\nfor a in ((), (1,), (None,) * 6, ('a',) * 6, (9, 'abc', -5, 99, None, None), (0, 'abc', 10**9, -10**9, 0, 0), (3, 'abc', [], {}, 1, 1), (6, 'abc', 0, 3, 5, [None, -1, 99]), (6, 'abc', 0, 3, 5, 'x'), (0, b'abc', 0, 3, 0, 0)):\n    try: run(*a)\n    except Exception: ok += 1\nprint('ok')",
    "internal natives": "ok = 0\ng = list(globals().items()) if len(globals()) > 50 else []\nimport builtins, sys\nfor n in ['__weak', '__weak_get', '__struct_pack', '__struct_unpack', '__struct_size', '__code_of', '__exc_trace', '__exc_text', '__source_line', '__tuple_field', '__super_attr', '__new_module', '__is_module', '__annotation', '__gen_started', '__hash_bytes', '__re_compile', '__uni', '__sys_write', '__sys_setrec', '__urandom', '__stack', '__dict_fromkeys', '__str_maketrans', '__bytes_fromhex', '__int_from_bytes', '__match_rest', '__match_get', '__match_seq', '__match_map', '__match_is', '__match_arg', '__import__', '__gc_collect']:\n    import struct, re, hashlib, warnings, unicodedata\n    f = eval(n)\n    for a in ((), (1,), (None,), ('a',), (b'a',), ([],), (1, 2), ('a', 1), ({}, {}), ('a', 'b', 'c'), (1, 2, 3), (None, None, None, None), ('a', b'b', 1, 2), (object(), object(), 'x')):\n        try: f(*a)\n        except (TypeError, ValueError, AttributeError, KeyError, IndexError, OverflowError, struct.error, RecursionError): ok += 1\n        except Exception as e: ok += 1\nprint('ok')",
    "native methods with odd arguments": "vals = [None, 1, -1, 1.5, 'a', b'a', [], (), {}, set(), object(), True, 10**30, float('nan'), int, len, range(3), slice(1)]\nn = 0\nfor o in ['abc', b'abc', bytearray(b'abc'), [1, 2, 3], (1, 2), {'a': 1}, {1, 2}, frozenset([1]), 5, 1.5, range(5), 10**30, True]:\n    for m in dir(o):\n        for k in (0, 1, 2, 3):\n            for v in vals:\n                try: getattr(o, m)(*[v] * k)\n                except Exception: n += 1\nprint('ok')",
    "builtins with odd arguments": "import math\nvals = [None, 1, -1, 1.5, 'a', b'a', [], (), {}, set(), object(), True, 10**30, float('nan'), int, len, range(3), slice(1), [1, 'a'], {'a': 1}]\nn = 0\nfor f in [abs, all, any, ascii, bin, bool, bytearray, bytes, callable, chr, classmethod, complex, dict, dir, divmod, enumerate, filter, float, format, frozenset, getattr, hasattr, hash, hex, id, int, isinstance, issubclass, iter, len, list, map, max, memoryview, min, next, oct, ord, pow, property, range, repr, reversed, round, set, setattr, slice, sorted, staticmethod, str, sum, super, tuple, type, vars, zip] + [getattr(math, m) for m in dir(math) if callable(getattr(math, m)) and m not in ('factorial', 'comb', 'perm')]:\n    for a in vals:\n        for k in ((), (a,), (a, a), (a, 1), (1, a), ('a', a), (a, 'a'), (a, a, a)):\n            try: f(*k)\n            except Exception: n += 1\nprint('ok')",
    "empty times huge": "for e in ('', b'', [], (), bytearray()): assert len(e * 10 ** 15) == 0 and len(10 ** 15 * e) == 0\nprint('ok')",
    "fields of a match": "import re\nm = re.match('(a)(?P<n>b)?', 'ab')\nfor v in (3, None, [], [1], ['a', 'b'], [2.0 ** 50, -5.0], (0, 10 ** 9), 'abc'):\n    m._s = v\n    for f in (lambda: m.group(1), lambda: m.start(1), lambda: m.span(0), lambda: m.groups(), lambda: m['n'], lambda: m.end('n'), lambda: repr(m)):\n        try: f()\n        except Exception: pass\nprint('ok')",
    "fields after __dict__": "class A:\n    def __init__(self, x): self.a = [x]; self.b = {x: [x]}\nl = [A(i) for i in range(50)]\nfor k in range(200):\n    for a in l: a.__dict__; a.__init__(k)\n    junk = [[i] for i in range(500)]\n    for a in l: assert a.a == [k] and a.b == {k: [k]} and a.__dict__['a'] is a.a\nprint('ok')",
    "a key that changes its dict": "class K:\n    def __hash__(self): return 1\n    def __eq__(self, o): d.clear(); d.update({i: i for i in range(2000)}); return False\nd = {}\nfor i in range(20):\n    for f in (lambda: d.__setitem__(K(), 1), lambda: K() in d, lambda: d.pop(K()), lambda: d.get(K())):\n        try: d[K()] = 1; f()\n        except (KeyError, RuntimeError): pass\nprint('ok')",
}
for name, code in SAFE.items():
    r = run(code, *SANDBOX, timeout=300)
    check("memory " + name, r is not None and r.stdout.strip().endswith("ok"), r)
# ---- containers that change while they are read, and arguments of every type for the functions written in C++
def script(name, *args, timeout=300):
    try:
        return subprocess.run([VX, *SANDBOX, "--no-jit", "--max-steps=60000000", "--max-memory=512", str(HERE / "fuzz" / name), *map(str, args)], cwd=tmp, stdin=subprocess.DEVNULL, capture_output=True, encoding="utf-8", errors="replace",
                              timeout=timeout, env={"PATH": os.environ.get("PATH", ""), "ASAN_OPTIONS": "detect_leaks=0:allocator_may_return_null=1"})
    except subprocess.TimeoutExpired:
        return None
finished = lambda r: r is not None and ("END" in r.stdout or "instruction limit" in r.stderr or "Out of memory" in r.stderr)
seed = opt("--seed", 1)
for i in range(opt("--mutations", 2)):
    for name, count in (("mutation.vx", 1500), ("fields.vx", 300)):
        r = script(name, seed + i, count)
        check(f"{name} {seed + i}", finished(r), r)
for name in ("builtins", "math", "itertools", "struct", "json", "re", "collections", "binascii"):
    r = script("natives.vx", seed, name, opt("--natives", 1))
    check(f"natives {name}", finished(r), r)
# ---- fuzzing: damaged programs may fail, never crash
rnd = random.Random(opt("--seed", 1))
sources = [p.read_text(encoding="utf-8") for p in sorted((HERE / "compat").glob("*.vx")) + sorted((HERE.parent / "assets/vx/language").glob("*.vx"))]
tokens = sorted({t for s in sources for t in s.replace("(", " ( ").replace(")", " ) ").split()})
for i in range(opt("--fuzz", 60)):
    s = rnd.choice(sources)
    for _ in range(rnd.randint(1, 8)):
        a = rnd.randrange(len(s) + 1)
        b = min(len(s), a + rnd.randint(0, 60))
        kind = rnd.randrange(6)
        if kind == 0: s = s[:a] + s[b:]
        elif kind == 1: s = s[:a] + rnd.choice(tokens) + s[a:]
        elif kind == 2: s = s[:a] + s[a:b] * rnd.randint(2, 4) + s[b:]
        elif kind == 3: s = s[:a] + chr(rnd.choice([0, 9, 10, 34, 39, 40, 41, 91, 92, 123, 125, 0x7F, 0xFF, 0x20AC, 0x1F600])) + s[b:]
        elif kind == 4:
            t = rnd.choice(sources)
            c = rnd.randrange(len(t))
            s = s[:a] + t[c:c + rnd.randint(1, 200)] + s[b:]
        else:
            lines = s.split("\n")
            x, y = rnd.randrange(len(lines)), rnd.randrange(len(lines))
            lines[x], lines[y] = lines[y], lines[x]
            s = "\n".join(lines)
    r = run(s, *SANDBOX, "--max-steps=20000000", "--max-memory=256", timeout=120, stdin="1\n2\n")
    if crashed(r):
        (Path(tempfile.gettempdir()) / f"vx_fuzz_{i}.vx").write_text(s, encoding="utf-8")
    check(f"fuzz {i}", True, r)
print("security: " + ("ALL OK" if not failed else f"{failed} failed"))
sys.exit(1 if failed else 0)
