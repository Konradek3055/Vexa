# Map of the repository for AI agents

Read this first, then open only the files you need. Project language: **English** (code, messages, docs).

## What is where

| Path | What it holds | Look here for |
|---|---|---|
| `src/vx/` | The VX language: lexer, parser, compiler, bytecode VM, native modules (C++20, no dependencies) | anything about the language |
| `src/vx/lib/*.vx` | Standard library written in VX; file name = module name (`os.path.vx`) | a library function: **start here** |
| `src/engine/`, `src/audio/`, `src/app/` | VX Engine: scene and script API, sound, project files, blueprints and blocks | games, 2D/3D, assets |
| `src/gpu/{upscale,dlss,between}_d3d12.*`, `upscale_vulkan.*` | Upscalers and frame generation: FSR, XeSS, DLSS, GSR; `between` shows the pictures in even steps on a thread of its own | DLSS, FSR |
| `src/gpu/`, `src/render/scene.cpp`, `src/render/shaders/` | One interface over Vulkan, Direct3D 12 and 11; the renderer; shaders in HLSL (after a change: `tools/build_shaders.py`) | the picture, ray tracing |
| `src/engine/terrain.*`, `world.cpp`, `surfaces.cpp` | Hills and their brushes · terrain and water in games and scripts · textures that the engine paints itself | ground, water |
| `src/app/exporter.*`, `src/core/{zip,sign}.*` | Finished games: one file for Windows, Linux, Android (icon, manifest, signature) | export; test: `tests/engine/export.sh` |
| `src/physics/` | `physics.cpp` PhysX 5 for the scene, `flat.cpp` Box2D for `body2d()` | bodies, joints, cars |
| `src/core/` | JSON, PNG, math shared by the engine | |
| `platform/desktop/` | The editor: `main.cpp` window, `editor*.cpp` panels, `editor_phone.cpp` its layout for fingers, `hub.cpp` the launcher, `settings.h` where things are kept (also portable) | windows, input, editor UI |
| `platform/desktop/editor_film.*`, `src/engine/film.*`, `src/app/{filmmaker,video}.*` | The section Film · tracks and keys · videos | films |
| `platform/desktop/mcp.cpp` | Tools for AI programs (`--mcp`), test: `tests/mcp.py` | |
| `platform/android/` | `app/` the app (Java and C++), `build_apk.sh`, `vxe_jni.cpp` for VirtualExchange | Android |
| `tools/vx_cli.cpp` | The `vx` command: profiles and switches, `-c`, `-m`, `--check`, `pm` | command line |
| `tools/shot.cpp` | Runs a game without a window: pictures on any graphics API, tests | |
| `tools/embed_lib.py` | Packs `src/vx/lib` into `src/vx/lib_embedded.cpp` | |
| `tests/vx_tests.cpp` | Unit tests: `expect(name, source, output)`, `expectError(…)` | behaviour of VX itself, limits, sandbox |
| `tests/compat/*.vx` | Programs that must print the same in VX and CPython (`tests/compat.py`) | Python compatibility |
| `tests/packages/`, `tests/packages.py` | Programs that use packages from PyPI, compared with CPython | packages |
| `tests/jit.py` | Random programs: JIT = interpreter = CPython | every change in `jit*` or in number operations of the VM |
| `tests/bridge.py`, `tests/bridge/` | numpy programs through the bridge, compared with CPython | bridge |
| `tests/build.py`, `tests/native/` | `vx new/run/build`, program files, modules in C and C++, the cache of compiled modules | `bundle.cpp`, `native_api.cpp`, `bytecode.cpp`, `lib/vxbuild.vx`, `include/`, the CLI |
| `include/` | Headers for extension modules: `vx_api.h` (C, a stable table: only add at its end), `vx.hpp` (C++). Embedded by `tools/embed_lib.py` | |
| `tests/cpython/` | Runs CPython's own `Lib/test` (not in this repository) in VX; `expected.json` = what passes | broad changes of the language or library |
| `tests/engine/` | Physics, 2D physics, visual scripts, nonsense calls, the app in an emulator | every change of the engine |
| `tests/security.py` | Attempts to break out of the sandbox or crash the VM | security |
| `assets/vx/` | Example games; `language/` = CLI examples; `szablony/` = studio templates (VirtualExchange loads them **by name**, do not rename) | |
| `docs/language/`, `docs/engine/` | The manuals; `docs/README.md` is their list. `docs/engine/reference.md` names every function, method and field of scripts, and `tests/docs.py` fails when one is missing | how something is meant to be used |
| `docs/ROADMAP.md`, `docs/VX_AND_PYTHON.md` | Architecture and plan of the language · differences from Python. `ENGINE_PLAN.md` and `HANDOFF.md` are history | |

## Inside `src/vx/`

| File | Contents |
|---|---|
| `vx.h` | Every type (`Value`: 8 bytes, read the comment on it; `Obj…`), the class `VM`, `Limits`, `Policy` (profiles) |
| `ast.h`, `parse_vx.cpp` | Syntax tree · lexer and parser |
| `ops.h`, `compiler.cpp` | Bytecode · syntax tree → bytecode |
| `vm.cpp` | Interpreter loop (`run`), attributes, operators, calls, garbage collector |
| `types.cpp` | Classes, inheritance from built-in types, slices, dict views |
| `builtins.cpp` | `print`, `len`, … and the methods of `str`, `list`, `dict`, … |
| `text.cpp`, `codecs.cpp`, `regex.cpp`, `bigint.cpp`, `hashing.cpp`, `structs.cpp` | Unicode text, encodings, `re` engine, big integers, hashes, binary records |
| `VM::gc` in `vm.cpp`, `ValVec` and `FieldMap` in `vx.h` | Generational mark and sweep. Containers note their own changes: read lists and dicts as `const` (`std::as_const`, `look()`, `read()`), and never write through a pointer kept from before a GC |
| `gc_regs.cpp`, `VM::gcNested` in `vm.cpp` | GC while C++ code runs: its stack is searched for pointers. **Containers of values in C++ code must be `Rooted<…>`** |
| `unicode.cpp`, `unidata.cpp`, `uninames.cpp`, `codepages.cpp` | Unicode; the last three are GENERATED (`tools/gen_unicode.py`, `gen_names.py`, `gen_codepages.py`) |
| `imports.cpp`, `modules_vx.cpp`, `stdlib.cpp` | `import`, tracebacks · library modules · JSON and host set-up |
| `native_sys/net/thread/zlib/pack/sqlite.cpp`, `native.h` | Files, processes, time, sockets, threads, deflate, bz2/xz, SQLite. **Every call checks `Policy`** |
| `lib/vxpm.vx` · `lib/ast.vx` · `lib/_async_net.vx` | package manager, started by the program `vxpm` (`tools/vxpm_cli.cpp`) · parser and writer of syntax trees · asyncio over sockets |
| `jit.cpp`, `jit_asm.h`, `jit.h` | JIT for hot loops: bytecode → x64 / ARM64. Read the top of `jit.cpp`. `VX_JIT_TRACE=1` says what is compiled and why not, `VX_JIT_HOT=1` compiles at once, `--no-jit` turns it off |
| `native_python.cpp`, `lib/cpython.vx` | CPython bridge: loads libpython at run time, wraps its objects, callbacks, GIL. Read the rules at its top first |
| `bytecode.cpp` | Compiled modules kept on disk. A new field in `ObjFunc` or a new constant type must be written and read here |
| `native_api.cpp` | The C interface: `VxCtx` holds the handles of one call; nothing may be thrown through a module |
| `bundle.cpp`, `lib/vxbuild.vx` | Reader · writer of program files; projects and calls of the C++ compiler |
| `lib_embedded.cpp` | GENERATED: never read or edit it |

## Rules

1. **Never weaken the sandbox.** Games and AI-written code run in the profile `sandbox`: no files, network, processes or environment. Rights come only from the host or the command line, never from a program. Limits (instructions, memory, recursion) cannot be caught.
2. After changing `src/vx/lib/` or `include/`: `python3 tools/embed_lib.py`, and commit the generated file.
3. A module that needs more than the sandbox starts with `# profile: standard` or `# profile: trusted`.
4. New behaviour gets a test; behaviour that Python also has goes to `tests/compat/`. A new function, method or field for scripts gets a line in `docs/engine/reference.md` and in `platform/desktop/vx_lang.h`; run `python3 tests/docs.py ./vx ./shot`.
5. After changing the VM or the GC, also build with `-fsanitize=address,undefined -DVX_GC_STRESS=331 -DVX_GC_VERIFY` and run `tests/compat.py`.
6. C++20 for GCC, Clang (NDK) and MSVC; string literals under 16 KB; no new dependencies.
7. Texts of the interface are English and professional, in calls of ImGui or in `T()`; after a change add the translations of all complete languages (`python3 tools/strings.py --check`).
8. The SDK of NVIDIA is never committed (`docs/DLSS.md`), and no key, password or generated signature either.
9. Work on the branch `beta`; `main` belongs to the owner.

## Build and test

```bash
g++ -std=c++20 -O2 src/vx/*.cpp tools/vx_cli.cpp -o vx -ldl -lpthread
g++ -std=c++20 -O2 src/vx/*.cpp tests/vx_tests.cpp -o vx_tests -ldl -lpthread && ./vx_tests
python3 tests/compat.py ./vx            # or one program: tests/compat.py ./vx errors
python3 tests/security.py ./vx
python3 tests/docs.py ./vx ./shot        # links, examples and the reference in docs/
```
The engine and the editor: `CMakeLists.txt`, `build_pc.sh`, `build_pc.bat`.
