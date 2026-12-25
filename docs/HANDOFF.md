# Vexa – handoff for a new chat

Paste this file (or point the assistant at it) when starting a new conversation about the language or the engine.
It summarises everything decided and built so far. Source of truth for the language plan: `docs/ROADMAP.md`.

## 1. What Vexa is

- **Repo:** https://github.com/Konradek3055/vexa (public). Object format **SHA-256**: a SHA-1 repo cannot use it as a git
  submodule. Work on branch `beta`; the owner merges to `main`. Owner-requested migrations may go straight to `main`.
- **VX language** (`src/vx`, C++20): Python-like, its own lexer → parser → bytecode compiler → stack VM with
  mark-and-sweep GC and a sandbox. Runs standalone as `vx` / `vx.exe` (`tools/vx_cli.cpp`) on Windows x64, Linux
  x64/ARM64 and Android ARM64. The name *Vexa* is the project name; the command and the extension are still `vx` / `.vx`.
  A rename of commands, extensions and messages is planned once the owner settles the details.
- **VX Engine** (`src/core`, `src/engine`, `src/render`, `src/audio`, `src/app`, `platform/*`): a 2D/3D engine with
  - one renderer on Vulkan, Direct3D 12 and Direct3D 11 (`src/gpu`, `src/render/scene.cpp`), with ray tracing where the card has it;
  - physics (PhysX 5, Box2D v3), particles, glTF/OBJ models with animation, and audio;
  - visual scripting (graphs on PC, blocks on the phone);
  - a desktop editor (Dear ImGui) and an Android JNI layer;
  - a JSON API for AI tools (`vxengine --api`).
- **Language split:** **VX** is the general-purpose language. **VXScript** is the game layer (engine API on top of the
  same VM core).
- **Consumer:** VirtualExchange (Android + FastAPI game, repo `Konradek3055/VirtualExchange`).
  - It keeps a **copy** of this repo in `engine/`; the version is in `engine/VEXA_VERSION`.
  - It is updated with `python tools/vexa_sync.py [ref]`. Never edit VirtualExchange's `engine/` directly: change Vexa,
    then sync.
  - The game studio there builds games and films from a player's description. The studio uses
    `assets/vx/szablony/*.vx`: `wspolne.vx` plus one template per genre, `film.vx`, and `ai_dane.json` (keywords, names
    and story lines in 5 languages).
  - The final script is `import json` + `CONFIG = json.loads("...")` + `wspolne.vx` + the template. Model output is only
    ever data, never code.

## 2. Rules the owner set (keep them)

- **Language of the project is English:** keywords, error messages, docs, API, build output. Answer the owner in Polish.
- **Never weaken the sandbox.** Prefer strengthening it:
  - games and the studio get no files, network or OS access;
  - instruction, recursion and memory budgets apply;
  - limit errors are fatal and cannot be caught.
- **Every change needs:**
  - regression tests (outputs compared with CPython where it applies);
  - ASan + UBSan clean;
  - a Release benchmark before and after (warm-up + 9 runs, median and spread, identical outputs);
  - no functionality removed.
  - If a change does not help, revert it.
- Do not claim PyPI packages work until they pass their own tests.
- **Commits:** author `Claude <noreply@anthropic.com>`, trailer `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`,
  no session links. Push with `git -c push.negotiate=true push`.
- **CI must be green** (`.github/workflows/ci.yml`: language, engine, cli, windows).

## 3. Language state (December 2026)

Done and verified identical to CPython on test scripts:

- **Numbers:** int and float with an exact int/float flag; exact big integers beyond 2^53 (`bigint.cpp`); `pow(a, b, m)`;
  strict `int(str, base)`; `OverflowError`.
- **Strings and bytes:** Unicode strings (case mapping for Latin incl. Polish, Greek and Cyrillic); `str.format` with
  specs; f-strings; raw strings `r""`, `rb""`, `rf""`; `bytes` with UTF-8 validation.
- **Collections and iteration:** lists, dicts, sets, tuples, slices, comprehensions; lazy `map`/`filter`/`zip`/`enumerate`;
  `any`/`all`.
- **Generators:** `yield`, `yield from`, `send`, `throw`, `close` with `GeneratorExit` and delegation.
- **Object model:**
  - classes with multiple inheritance (C3 MRO), `super()`;
  - `property` (with setter), `staticmethod`, `classmethod`;
  - dunders: `__getattr__`, `__call__`, `__bool__`, `__len__`, `__delitem__`, `__abs__`, `__pos__`, `__round__`,
    `__hash__` (for `hash()`), `__format__`, `__repr__`;
  - `NotImplemented` with reflected operators.
- **Statements:** `with`, `match` (all pattern kinds), walrus `:=`, `assert`; `try/except/else/finally`.
- **Exceptions:** hierarchy `BaseException` → `Error` (= `Exception`) and `GeneratorExit`; `KeyError` str shows the repr of
  the key.
- **Modules:**
  - built-in: `json`, `math`, `random`, `time`;
  - written in VX: `hashlib` (sha256/sha1/md5), `collections` (Counter, defaultdict, deque, namedtuple), `statistics`,
    `re` (own backtracking engine, budget-limited, Unicode), `datetime` (date, time, datetime, timedelta, strftime/strptime;
    naive only).
- **Imports:** per-module globals, `import a, b`, `from m import x as y`, cycle detection.
- **Profiles:**
  - `sandbox`: games and AI;
  - `standard` (the `vx` CLI): `fs`, `os`, `socket`, `http` (http:// only);
  - `trusted`: planned.
- **VM:**
  - 16-byte `Value`; superinstructions (BIN_K, CMP_K, AUG_LOCAL, FOR_LOCAL, LOCAL_ATTR, PICK);
  - global inline caches; flat field maps; small dicts without a hash index; a per-VM object pool;
  - string interning; budget checked every 64 instructions;
  - inline frame stack.
  - Method-name checks in `invokeBuiltinMethod` use the always-inlined `meq()` (length + memcmp).
- **Optimisations (December 18):**
  - operator methods run as inline frames (`inlineBinop`, frame flag `binop`);
  - compare-and-branch fusion (CMP/CMP_K + JUMP_IF_FALSE), direct closure calls in OP_CALL, a fast path in
    `enterClosure` for exact positional arguments;
  - `OP_REVERSE` for `a, b = x, y` (no tuple);
  - `ObjClass::fieldHint` (reserve fields), `hasProp`/`anyProp()` (setattr skips descriptor lookup), OP_SET_ATTR fast path;
  - `ObjDict` open-addressing index (`std::vector<uint32_t>`), small dicts compare interned keys by pointer;
  - strings over `INTERN_MAX` (256 B) are not interned: lazy hash, content equality, `owned` flag → `s += x` appends in place;
    `owned` is cleared by GET_LOCAL, GET_UPVAL and LOCAL_ATTR;
  - the GC counts text bytes (`strBytes`, `nextGcBytes`) and enforces `limits.maxStringBytes`;
  - `is` / `is not` are identity (`C_IS`, `C_IS_NOT`);
  - the `sys` module; `SystemExit`; `sys.setrecursionlimit` cannot exceed `hostMaxDepth`.
- **Owner's `bench_full.vx`** (ms, this machine, VX vs CPython 3.13):
  | Test | VX | CPython |
  |---|---|---|
  | arith 5M | 416 | 757 |
  | dict objects 300k | 230 | 127 |
  | class objects 300k | 183 | 168 |
  | Vec3 500k | 499 | 412 |
  | fib(33) | 454 | 407 |
  | lists 500k | 84 | — |
  | string concat 50k | 13 | 8 |
  | dict insert+lookup 200k | 135 | 111 |
  | physics | 1980 | 956 |

  Next speed targets, in order: dict-literal objects, calls/fib, Vec3/physics (instance creation, attribute inline
  caches). On the owner's PC (MSVC, Python 3.11) VX already wins arith and Vec3 microbenchmarks.

Next: the checklist in `docs/ROADMAP.md`, section 1b (features first, then speed, VM, PyPI). Notes on the items:

0. Speed: beat CPython on every line of `bench_full.vx` (see the table above), without weakening the sandbox.
1. Python compatibility, first package: **done** (star-unpacking, nested and lazy comprehensions, `raise … from`, full
   format specs, dict keys with `__hash__`/`__eq__`, general class bodies, descriptors, `__setattr__`, `__new__`,
   metaclasses without `__new__`, `StopIteration.value`, type objects, `frozenset`, `open()`, big-int bit operations).
   New modules (`modules_std.cpp`): functools, itertools, operator, enum, dataclasses, abc, contextlib, copy, typing, types,
   heapq, bisect, string, textwrap, io, base64, csv. `tests/compat/*.vx` run in VX and CPython (`tests/compat.py`, in CI).
2. `async`/`await` and a task scheduler.
3. Subclassing built-in types (`class D(dict)`: a clear TypeError today), metaclass `__new__`, `__slots__`, `__context__`,
   live `obj.__dict__`, `logging`, `pathlib`, `argparse`, `decimal`, `fractions`.
4. `bytearray`/`memoryview`, `complex`/`cmath`, `zlib`, `sqlite`, threading, lookbehind in
   `re`, `tzinfo`.
5. VM performance: attribute inline caches / hidden classes (the objects benchmark), quickening, a NaN-boxing
   experiment, generational GC. Each change needs a benchmark gate.
6. Later stages (ROADMAP §4):
   - a native C ABI;
   - **VXPM** (package manager);
   - a VX-native Python frontend;
   - an optional CPython bridge;
   - `https` (TLS).
7. Remaining English cleanup: engine, editor and studio templates (ROADMAP 1b, part F).
8. Rename to the final name (command, extensions, messages) when the owner decides.

### December 22, 2026

- CPython bridge (`lib/cpython.vx`, `native_python.cpp`): numpy and pandas in VX programs, `trusted` only. Test: `tests/bridge.py`.
- JIT (`jit.cpp`, `jit_asm.h`) for loops, functions, methods, constructors. Test: `tests/jit.py`; run it with several seeds and also with other
  values of `VX_JIT_HOT` after every change: one bug showed only when the GC interrupted a loop at the first instruction of a function.
- Generational GC. `-DVX_GC_STRESS=331 -DVX_GC_VERIFY` proves that no write was missed.
- Where time goes in large programs: count it per VX function before guessing. `hasattr` on a missing attribute had cost 200 times what it costs
  in CPython, because of a C++ exception; `findAttr` and `handle` in `VM::execute` are the ways around it.

### December 22, 2026, evening

- `Value` has 8 bytes (NaN-boxing). Read the comment on it in `vx.h`. Whole numbers from 2^51 up are BigInt objects; `Value::num()` decides that by
  itself, `Value::whole()` does not check. Objects are at addresses of 48 bits; on Android they come from `mmap`, because `malloc` marks the top byte.
- Compiled modules on disk (`bytecode.cpp`), one-file programs (`bundle.cpp`, `lib/vxbuild.vx`), modules in C and C++ (`native_api.cpp`,
  `include/`). Test: `tests/build.py`. User manual: `PROJECTS.md`.
- The whole engine, the editor, the scenes and the studio templates are in English. Not renamed: files that VirtualExchange loads by name.
- `tests/cpython/run.py` runs the test suite of CPython in VX. Decision of the owner: allowed in a cloud machine, `trusted`. Work on the failures by
  common causes, then `--save`.

## 4. Engine state and next steps

- **State:** the engine was rebuilt on December 23, 2026: renderer on three graphics APIs with ray tracing, PhysX 5 and Box2D v3, blueprints and blocks, a new editor and its
  layout for phones, an app for Android. What is done and what is open stands at the top of `ENGINE_PLAN.md`; how everything is used in `VXENGINE.md`.
- **Rules of the graphics layer** (`src/gpu/gpu.h`): render targets of earlier passes that a pass reads must be in `PassDesc.reads`; sets are bound again in every pass; depth is reversed.
- **Shaders:** edit `src/render/shaders/*.hlsl`, then `tools/build_shaders.py` (CI checks that it was done). Ray tracing shaders have no Direct3D 11 version.
- **The old OpenGL renderer** (`src/render/renderer.cpp`, `tools/headless.cpp`) is only for `vxe_jni.cpp` on phones without Vulkan 1.1. Nothing new goes into it.
- **Font atlas** (`tools/gen_font.py` → `src/render/font_atlas.h`): ASCII + Latin-1 + Latin Extended-A, 512×512.
- **Studio templates:**
  - Game templates: platformer (3D side view), shooter (2D), racing (3D track with rivals), puzzle (match-3),
    tower defense, dungeon (roguelike), rhythm.
  - Film template: 3D cast, shots, camera moves, subtitles.
  - UI texts in 5 languages via `tr()` in `wspolne.vx`; `CONFIG["ui"]` is set by the app to the viewer's language.
  - CI runs each template 600 frames under a simulated player (`tools/shot.cpp … fuzz`).
- **Next for the engine:** the open points of `ENGINE_PLAN.md`; first what the owner's RTX 4070 and phone show.

- **Security tests of the language** (`tests/security.py`, `tests/fuzz/`): `mutation.vx` changes containers while the VM works on them, `natives.vx`
  calls every C++ function with arguments of every type, `fields.vx` replaces the inner fields of library objects. A native function takes its arguments with
  `arg<ObjX>(value)`, never with a plain cast; it asks for the size of a container after everything that may run code of the program. For the GC:
  `-DVX_GC_VERIFY -DVX_GC_STRESS=100` with ASan.

- **December 24–25, 2026:** finding the way (`navigation.cpp`, `walk.cpp`), nothing drawn behind walls (`src/render/hidden.cpp`; `VXE_DRAW_ALL=1 shot …` draws everything: the
  picture has to be the same), breaking objects (`shatter.cpp`), saved games (`saves.cpp`, VX part in the prelude of `engine.cpp`), hands, heads and feet (`limbs.cpp`), a search over
  files, code and all scenes and a brush for objects in the editor, `cProfile` (`native_prof.cpp`) and `turtle`. All texts of the interface are in a professional tone; the owner
  wants new ones so too. The old Polish wording is the language `pl-dawny`.
- **Ideas not begun:** textures loaded by distance, `trace` (needs line events in the VM), flat navigation for 2D games.

## 5. Build and test

Windows: `build.bat` (Visual Studio 2022 or 2026 with C++) gives `out\VXEngine\vxengine.exe` and `vx.exe`.
Linux: `./build_pc.sh`.

```
g++ -std=c++20 -O2 -Wall src/vx/*.cpp tests/vx_tests.cpp -o vx_tests && ./vx_tests          # language tests
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined src/vx/*.cpp tests/vx_tests.cpp -o vx_asan && ./vx_asan
g++ -std=c++20 -O2 src/vx/*.cpp tools/vx_cli.cpp -o vx                                       # the vx program
# pictures and tests of games (Linux; Mesa's lavapipe is enough):
cmake -G Ninja -S . -B build -DCMAKE_BUILD_TYPE=Release -DVXE_DESKTOP=ON && cmake --build build --target shot vxengine
VXE_GPU_DEBUG=1 ./build/shot game.vx shots/game 60 1280 720 60 vulkan 3
```

Owner's PC: Windows 11, i7-13700F, RTX 4070 12 GB, 64 GB RAM; local AI through Ollama (qwen2.5 / qwen2.5-coder).
