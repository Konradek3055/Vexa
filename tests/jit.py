#!/usr/bin/env python3
"""The JIT must never change a result: random programs with loops run with machine code from the first rounds on, in the interpreter of VX
and in CPython.

    python3 tests/jit.py [vx] [--programs N] [--seed S] [--runner "qemu-aarch64 -L /usr/aarch64-linux-gnu"]
"""
import argparse, os, pathlib, random, shlex, subprocess, sys, tempfile

p = argparse.ArgumentParser()
p.add_argument("vx", nargs="?", default="vx")
p.add_argument("--programs", type=int, default=60)
p.add_argument("--seed", type=int, default=random.randrange(10**6))
p.add_argument("--runner", default="")
p.add_argument("--keep", default="")
o = p.parse_args()
r = random.Random(o.seed)

class Gen:
    """One function with loops. Names: a…f numbers that keep their type mostly, xs/ys lists, p/q objects."""
    def __init__(self): self.lines, self.loops, self.count = [], 0, 0
    def num(self): return r.choice(["0", "1", "2", "3", "-1", "7", "10", "255", "1000003", "0.5", "1.5", "-2.25", "3.0", "4503599627370496", "9007199254740991", "True"])
    def var(self): return r.choice("abcdef")
    def atom(self):
        k = r.random()
        if k < .5: return self.var()
        if k < .75: return self.num()
        if k < .85: return f"xs[{self.index()}]"
        if k < .92: return r.choice(["p.x", "p.y", "q.x", "q.y", "u.x"])
        if k < .95: return r.choice(["len(xs)", "fact(6)", "p.size()", "q.climb()", "len(ys)", "weird(i0)", "P(1, i0).x"])
        return r.choice(["g", "h"])
    def index(self): return r.choice(["0", "1", "-1", "i0 % 8", "3", "-8", "i0 & 7"])
    def expr(self, d=0):
        k = r.random()
        if d > 3 or k < .25: return self.atom()
        if k < .75: return f"({self.expr(d + 1)} {r.choice(['+', '-', '*', '+', '-'])} {self.expr(d + 1)})"
        if k < .80: return f"({self.expr(d + 1)} {r.choice(['/', '//', '%'])} {r.choice(['2', '3', '7', '-5', '0.5', '1000003', 'nz', '-3.5'])})"
        if k < .84: return f"(int(0) + {self.var()} if {self.cond(d + 1)} else {self.expr(d + 1)})"
        if k < .87: return f"(-{self.atom()})"
        if k < .89: return r.choice([f"mix({self.atom()}, {self.atom()})", f"p.add({self.atom()})", f"P({self.atom()}, 2).y", f"(u + u).x", f"q.add(mix({self.atom()}, 1))", "(u + q).y"])
        if k < .92: return f"cut({self.expr(d + 1)})" if r.random() < .3 else self.atom()
        if k < .95: return f"((i0 {r.choice(['&', '|', '^'])} {r.choice(['7', '255', '-4', 'k'])}) {r.choice(['>> 1', '<< 3', '>> 40', '+ 0'])})"
        if k < .96: return r.choice(["ord(text[i0 % 9])", "len(text[2:i0 % 9])", "(7 if text[i0 % 9] in 'ace' else 2)", "(i0 in ys) + 0", "table[i0 % 5]", "table.get(i0, 1)", "len(f'{i0}{a}')", "max(i0, 3)"])
        if k < .97: return f"({self.cond(d + 1)})"
        return f"({self.atom()} and {self.atom()})" if r.random() < .5 else f"({self.atom()} or {self.atom()})"
    def cond(self, d=0):
        k = r.random()
        if k < .8 or d > 3: return f"{self.expr(d + 1)} {r.choice(['<', '>', '<=', '>=', '==', '!='])} {self.expr(d + 1)}"
        if k < .87: return f"not ({self.cond(d + 1)})"
        if k < .93: return f"({self.cond(d + 1)} {r.choice(['and', 'or'])} {self.cond(d + 1)})"
        return r.choice(["n is None", "n is not None", "p.z is None", "a"])
    def put(self, d, s): self.lines.append("    " * d + s)
    def block(self, d, loop):
        for _ in range(r.randint(1, 4)): self.stmt(d, loop)
    def stmt(self, d, loop):
        k = r.random()
        self.count += 1
        if self.count > 40: k = min(k, .5)
        if k < .33: self.put(d, f"{self.var()} = cut({self.expr()})" if r.random() < .7 else f"{self.var()} = {self.atom()}")
        elif k < .5:
            v = self.var()
            self.put(d, f"{v} {r.choice(['+=', '-=', '*='])} {self.atom()}")
            self.put(d, f"if {v} > 1e30 or {v} < -1e30: {v} = 1")
        elif k < .56: self.put(d, f"xs[{self.index()}] = {self.atom()}")
        elif k < .62: self.put(d, f"{r.choice(['p.x', 'p.y', 'q.x', 'p.z'])} {r.choice(['=', '='])} {self.atom()}")
        elif k < .66: self.put(d, f"{self.var()}, {self.var()} = {self.atom()}, cut({self.expr(2)})")
        elif k < .69: self.put(d, "n = p if n is None else None")
        elif k < .705: self.put(d, r.choice([f"u = u + P({self.atom()}, 1)", f"u = P(1, {self.atom()})", "zs.append(i0)", f"zs = [{self.atom()}, 1]", "p, q = q, p", f"u.set({self.atom()})", "for z in gen(5): a = z"]))
        elif k < .715:
            self.put(d, "try:"); self.put(d + 1, f"{self.var()} = may({self.atom()})"); self.block(d + 1, False)
            self.put(d, "except ZeroDivisionError as x:"); self.put(d + 1, "e = 2.5")
        elif k < .72: self.put(d, f"global g; g = {self.atom()}" if False else f"g_set({self.atom()})")
        elif k < .85:
            self.put(d, f"if {self.cond()}:"); self.block(d + 1, loop)
            if r.random() < .4: self.put(d, "else:"); self.block(d + 1, loop)
        elif k < .88 and loop: self.put(d, f"if {self.cond()}: {r.choice(['break', 'continue'])}")
        elif self.loops < 6 and d < 5: self.loop(d)
        else: self.put(d, f"{self.var()} = {self.expr()}" if False else f"{self.var()} = 1")
    def loop(self, d):
        n, self.loops = self.loops, self.loops + 1
        kind, times = r.random(), r.choice([3, 8, 17, 40]) if d > 1 else r.choice([30, 90, 200])
        if kind < .45:
            a, s = r.choice([0, 0, 0, -5, 100]), r.choice([1, 1, 1, 2, -1, -3])
            self.put(d, f"for i{n} in range({a}, {a + s * times}, {s}):")
        elif kind < .6: self.put(d, f"for i{n} in {r.choice(['ys', 'ys', '[1, 2.5, 3, None, True, 4]', '(1, 2, 3)'])}:"); self.put(d + 1, f"if i{n} is None: i{n} = 0") if n == 0 else None
        else:
            self.put(d, f"i{n} = 0"); self.put(d, f"while i{n} < {times}:"); self.put(d + 1, f"i{n} += 1")
        self.block(d + 1, True)
        if r.random() < .15: self.put(d, "else:"); self.put(d + 1, "f = 1")
    def program(self):
        self.put(1, "a, b, c, d, e, f = " + ", ".join(self.num() for _ in range(6)))
        self.put(1, "xs = [" + ", ".join(self.num() for _ in range(8)) + "]")
        self.put(1, "ys = " + r.choice(["list(range(50))", "[k * 0.5 for k in range(60)]", "[1, 2, 3.5] * 12", "[True, 2] * 20"]))
        self.put(1, "p, q, n, k, nz, i0, u, zs = P(1, 2.5), P(3, -4), None, 12345, 3, 0, P(2, 0.5), []")
        for _ in range(r.randint(1, 3)): self.loop(1)
        self.put(1, "return a, b, c, d, e, f, xs, p.x, p.y, p.z, q.x, i0, show(u.x), len(zs)")
        return "\n".join(self.lines)

HEAD = """
class P:
    def __init__(self, x, y): self.x = x; self.y = y; self.z = None; self.t = 0
    def add(self, v): return cut(self.x + v)
    def size(self): return len([self.x, self.y])
    def climb(self):
        while self.t < 6: self.t += 1
        self.t = r = self.t - 5
        return r
    def set(self, v):
        if v == 7: self.y = self.x; return
        self.x = v
    def __add__(self, o):
        if o.y == 0: return P(o.x, 3)
        return P(cut(self.x + o.x), o.y)
def mix(a, b):
    if a > b: return a
    t = 0
    for i in range(3): t += i * 2
    return b + t
def fact(n): return 1 if n < 2 else n * fact(n - 1)
def may(v):
    if v == 3 or v == 2: raise ZeroDivisionError("x")
    return 10 / (v - 1)
def weird(n):
    if n % 7 == 3: return 1.5
    if n % 11 == 5: return True
    return n
def gen(n):
    for i in range(n): yield i
g, h = 5, 2.5
text = "abcdefghi"
table = {0: 1, 1: 2.5, 2: 3, 3: 4, 4: 5}
def g_set(v):
    global g
    g = v
def cut(v):
    # numbers stay small enough to print, and there are no infinities whose text differs
    if v is None: return 0
    if v != v or v > 1e200 or v < -1e200: return 1.5
    if v > 10 ** 40 or v < -10 ** 40: return 3
    return v
def show(x):
    if isinstance(x, list): return [show(v) for v in x]
    if isinstance(x, float): return repr(x) if x == x and abs(x) != float("inf") else "odd"
    return repr(x)
"""
TOP = """
s, k = 0, 0.0
for i in range(300):
    s = (s * 3 + i) % 10007
    k = k + s / 7
    if s > 5000: h = h + 1
print(s, k, h)
"""
def run(command, env, limit=60):
    try: x = subprocess.run(command, capture_output=True, text=True, timeout=limit, env={**os.environ, **env})
    except subprocess.TimeoutExpired: return "too slow", ""
    # what went wrong counts, how it is worded does not
    return x.returncode, x.stdout
bad = 0
with tempfile.TemporaryDirectory() as tmp:
    f = pathlib.Path(tmp) / "p.py"
    vx = [*shlex.split(o.runner), o.vx]
    for n in range(o.programs):
        text = HEAD
        for k in range(12):
            text += f"def f{k}():\n{Gen().program()}\n"
        text += "for f in (" + ", ".join(f"f{k}" for k in range(12)) + "):\n    for again in range(2):\n        g, h = 5, 2.5\n        try: print(f.__name__, [show(v) for v in f()], show(g))\n        except Exception as e: print(f.__name__, type(e).__name__)\n" + TOP
        f.write_text(text)
        first = run([sys.executable, "-W", "ignore", str(f)], {}, 2)
        if first[0] == "too slow": continue           # integers with a million digits
        results = [first, run([*vx, "--no-jit", str(f)], {}), run([*vx, "--jit", str(f)], {"VX_JIT_HOT": "1"}), run([*vx, "--jit", str(f)], {"VX_JIT_HOT": str(r.randint(2, 40))})]
        names = ["CPython", "interpreter", "JIT", "JIT later"]
        base = results[1]
        for name, x in zip(names, results):
            if name == "CPython":           # VX takes a float as an index and in a few other places where Python refuses
                lines = x[1].splitlines()
                if len(lines) == len(base[1].splitlines()) and all(u == v or v.endswith("TypeError") for u, v in zip(base[1].splitlines(), lines)): continue
            if x != base:
                bad += 1
                diff = [(u, v) for u, v in zip(base[1].splitlines(), x[1].splitlines()) if u != v]
                print(f"FAIL program {n} (seed {o.seed}): {name} differs from the interpreter, exit codes {base[0]} {x[0]}\n   ", *(diff[0] if diff else ("length",)), sep="\n    ")
                if o.keep: pathlib.Path(o.keep, f"jit_{o.seed}_{n}.py").write_text(text)
print(f"JIT: {o.programs} programs, seed {o.seed}: " + ("ALL OK" if not bad else f"{bad} differences"))
sys.exit(bad != 0)
