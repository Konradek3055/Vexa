# VX and Python

VX reads like Python on purpose: people and AI models already know the syntax. The implementation is separate: its own
lexer, parser, compiler and virtual machine in C++20. What is planned is in `docs/ROADMAP.md`.

## Running VX

```
vx                      console
vx program.vx a b c     run a program (arguments in `args` and `sys.argv`)
vx --check program.vx   check the syntax only
```

Samples: `assets/vx/language/hello.vx`, `guess.vx`, `speed.vx` (`speed.vx` also runs in Python).

## The same as in Python

Checked by running the same programs in both (`tests/compat/*.vx`, `python3 tests/compat.py path/to/vx`, also in CI):

- functions, closures, decorators, `*args`/`**kwargs`, keyword-only parameters, generators, comprehensions, unpacking with `*`;
- classes: multiple inheritance, `super()`, properties, descriptors, `__new__`, `__init_subclass__`, metaclasses, operators;
- exceptions with `raise … from`, `with`, `match`, f-strings and the whole format mini-language;
- exact integers of any size, `bytes`, sets, `frozenset`;
- modules: abc, base64, bisect, collections, contextlib, copy, csv, dataclasses, datetime, enum, functools, hashlib, heapq,
  io, itertools, json, math, operator, random, re, statistics, string, sys, textwrap, time, types, typing.

A module covers the commonly used part of its Python namesake, not every function.

## Different from Python

| Topic | VX |
|---|---|
| `"a" + 1` | allowed, gives `"a1"` |
| `dict.keys()`, `.values()`, `.items()` | return lists, not live views |
| `obj.__dict__` | a read-only snapshot; use `setattr` |
| `json.dumps` | writes non-ASCII characters as they are (`ensure_ascii=True` escapes them) |
| `class X(dict)`, `class X(int)` | not supported yet: `TypeError` (enumerations such as `class E(str, Enum)` work) |
| `__new__` in a metaclass, `__getattribute__` | not supported yet: a clear error |
| `__slots__` | accepted, not enforced |
| a class with only `__lt__` | also gets `>`, `<=`, `>=` |
| random numbers | a different generator: the same seed gives other numbers |

## Only in VX

- `Vec3`, a native 3D vector: arithmetic, `length()`, `normalized()`, `dot()`, `cross()`, `distance()`, `lerp()`.
- Events: `@on("coin")`, `send("coin", 5)`, `off(...)`.
- `clamp(x, a, b)` and `lerp(a, b, t)`.
- Profiles: games and AI code run in a sandbox without files, network or system access and with limits on instructions,
  recursion and memory that a program cannot catch or raise. `open()`, `fs`, `os`, `socket` and `http` exist only in the
  `vx` program.
