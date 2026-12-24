# VX and Python

VX reads like Python on purpose: people and AI models already know the syntax. The implementation is separate: its own
lexer, parser, compiler, virtual machine and standard library in C++20 and VX. What comes next is in `docs/ROADMAP.md`.

## The same as in Python

Checked by running the same programs in both (`tests/compat/`, `tests/packages/`, against CPython 3.13 and 3.14, also in CI):

- **Language:** everything in the grammar of Python 3.13: classes with metaclasses, descriptors, `__slots__`, classes derived
  from built-in types; generators, `async`; `match`; `except*`, exception groups, `__context__`; `def f[T]`, `type X = …`;
  f-strings with any nesting; integers of any size; `\N{…}`; `exec`, `eval`, `compile` (also of `ast` trees).
- **Library:** about 200 modules, among them asyncio, ast, argparse, collections, concurrent.futures, csv, dataclasses,
  datetime with zoneinfo, decimal, doctest, email, enum, fractions, functools, hashlib, http, importlib, inspect, io,
  itertools, json, logging, lzma, multiprocessing (one process), pathlib, pickle, re, shelve, smtplib, socket, sqlite3, ssl,
  statistics, struct, subprocess, tarfile, threading, tokenize, tomllib, typing, unittest with mock, urllib, uuid, wave,
  weakref, xml, xmlrpc, zipfile, zlib.

## Packages from PyPI

Their own test suites, run with pytest inside VX (December 22, 2026, profile `standard`):

| Package | CPython 3.13 | VX | What fails in VX |
|---|---|---|---|
| jinja2 (without the async tests, they need trio) | 784 passed | 784 passed | |
| itsdangerous | 297 passed | 297 passed | |
| pluggy | 219 passed | 219 passed | |
| iniconfig | 54 passed | 54 passed | |
| markupsafe | 39 passed, 41 skipped | the same | |
| idna | 6476 passed | 6473 passed | 3 start another program (needs `trusted`) |
| six | 183 passed | 178 passed | 4 modules and names VX left out, 1 starts another program |
| tabulate | 288 passed, 7 failed | 273 passed, 7 failed, 15 more skipped | needs numpy or another program |
| blinker | 25 passed | 20 passed | weak references are cleared by the collector, not at once |
| attrs | 1382 passed, 1 failed | 1353 passed | details of `repr`, `typing`, weak references; being worked on |

pytest itself and hypothesis (6.130, pure Python) run in VX. A package that is not in this table may work; nobody has checked.

### Packages with compiled extensions: the CPython bridge

`vx --profile trusted pm add --cpython pandas` installs wheels with machine code; `import pandas` then runs them in a real CPython (3.10 to
3.14, found on the computer) inside the VX process. `tests/bridge/` runs the same numpy programs in both and compares the output.
Tried so far: numpy 2.4 and 2.5, pandas 3.1, on Linux with CPython 3.11, 3.12, 3.13 and 3.14.

- Numbers, texts, bytes and tuples are copied. Lists, dicts and sets are copied on the way in; on the way out when nobody in Python can
  still see them, otherwise you get the Python object itself (`cpython.copy(x)` makes values of VX from it).
- Functions, generators and objects of VX can be given to Python. Exceptions keep their classes in both directions.
- A Python function that changes a list you gave it changes a copy; `cpython.keep([…])` gives a list that lives in Python.
- `type(x)` of such an object is `cpython.Object`; `isinstance(x, np.ndarray)` works. `isinstance(np.float64(1), float)` is false.
- Not possible: deriving a VX class from a class of CPython; calling VX functions from threads that Python made; more than one CPython.
- Machine code can do anything: the bridge exists only in the `trusted` profile. The limits of VX do not count what CPython does.

## Different from Python

| Topic | VX |
|---|---|
| Lifetime of objects | A tracing collector, no reference counts: `__del__`, weak reference callbacks and closing of files without `with` happen later, at the latest when the program ends |
| `"a" + 1` | allowed, gives `"a1"`; also `"".join([1, 2])` |
| `d.key` on a dict | reads the key when there is no such method |
| Limits | instructions, memory and recursion have limits; running into the first two ends the program and cannot be caught |
| `sys.setrecursionlimit` | may lower the limit, not raise it above the limit of the host |
| `repr` of objects | `<m.C object>`, without the address |
| Frames of a traceback | code, line and globals, no local variables |
| `sys.settrace`, `sys.setprofile`, `sys.monitoring` | accepted, but nothing is reported; so no `pdb` stepping, `coverage` or `trace`. `cProfile` works (`vx -m cProfile -s time program.vx`): it counts the functions written in VX, built-in ones belong to their callers |
| `multiprocessing` | one process only |
| `marshal`, `dis` | the bytecode of VX is its own; `marshal` stores it in its own format, `dis` does not exist |
| Not there | `ctypes` (on Windows only its names, so that `click` and `colorama` load), `tkinter` (but `turtle` is there: in a game of VX Engine it draws on the screen, with `vx` alone it writes `turtle.svg`), `curses`, `readline`, `termios`, `xml.dom`, `ftplib`, `imaplib`, `poplib`, `mailbox` |

## The tests of CPython itself

`tests/cpython/run.py` runs the files of `Lib/test` of CPython 3.13.5 in VX, without those about the C API, the bytecode, tkinter and the
like. December 22, 2026:

| | first run | now |
|---|---|---|
| Tests that pass | 5751 | 14241 |
| Tests that fail | 4126 | 6155 (many files load only now) |
| Skipped by the tests themselves | 1467 | 2595 |
| Files that do not load | 108 | 71 (a module that VX does not have, or a private name of CPython) |
| Files that stop on the way | 14 | 12 (too slow, or the test ends the program) |

CPython itself loads about 40,800 tests from these files. The largest group is not tests that fail but files that do not load for a missing
name: `email` (1749 tests), `pathlib` (1518), `io` (656), `tarfile` (627), `xml` (about 750), `mailbox` (376); `asyncio` (2659) stops early.

What fails most in the files that load: `sys.settrace` events (`bdb`, `pdb`), the encodings of East Asia, `BufferError` for exported buffers, warnings and exact error messages. `tests/cpython/expected.json` lists what passes: it must not get shorter.

## Only in VX

- Profiles: untrusted code runs in a sandbox without files, network or system access, with budgets it cannot catch or raise.
- `Vec3`, a native 3D vector: arithmetic, `length()`, `normalized()`, `dot()`, `cross()`, `distance()`, `lerp()`.
- Events: `@on("coin")`, `send("coin", 5)`, `off(...)`; `clamp(x, a, b)`, `lerp(a, b, t)`.
- One program file of about 5 MB for the language, the library and the package manager; it embeds into a C++ program.

## Speed

December 22, 2026, one machine (Linux x64, 2 cores), best of nine, milliseconds; less is better. "Interpreter" is `--no-jit`.

| | VX | VX interpreter | CPython 3.13 |
|---|---|---|---|
| arithmetic, 3M steps | 15 | 87 | 146 |
| fib(30) | 23 | 83 | 82 |
| attributes, 300k | 3.5 | 15 | 18 |
| objects of a class, 300k | 13 | 43 | 35 |
| class with operators, 300k | 16 | 59 | 45 |
| dicts as objects, 300k | 35 | 42 | 33 |
| dict with 200k new texts | 163 | 147 | 102 |
| loop with floats, 1M | 2 | 29 | 101 |
| prime sieve to 1M | 35 | 220 | 144 |

The JIT helps code that loops over numbers and calls small functions and methods. It does nothing for code that spends its time in many
different functions: the test suite of jinja2 needs 16 s in VX and 2 s in CPython, that of attrs 75 s and 15 s. Making texts is slower too.
