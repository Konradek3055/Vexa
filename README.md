# Vexa

Vexa is the home of the **VX language** and **VX Engine**:

- **VX** – a fast, general-purpose, Python-like programming language with its own compiler and C++20 bytecode VM.
  It is designed for standalone applications, command-line tools, automation, data processing and other software.
  It supports generators, `match`, big integers, `re`, `datetime`, `collections`, `hashlib` and more.
  Runs independently as `vx` / `vx.exe` on Windows, Linux (x64/ARM64) and Android ARM64.
- **VXScript** – the game scripting layer built on the same VM core and engine APIs. It does not replace or limit
  the general-purpose VX language.
- **VX Engine** – a separate 2D/3D game engine using VXScript: PBR renderer, physics, particles, glTF models,
  audio, visual scripting, PC/Android editor and JSON API for AI tools.

The engine powers the game studio in [VirtualExchange](https://github.com/Konradek3055/VirtualExchange)
(games and films made from a description by the studio AI, templates in `assets/vx/szablony`).

> The language will get its final name later; commands and file extensions are still `vx` / `.vx`.

## Execution profiles

VX uses host-selected execution profiles. They control which capabilities a program receives;
they do not define separate languages or separate virtual machines.

| Profile | Purpose | Current status |
|---|---|---|
| `sandbox` | Restricted execution for game scripts and AI-generated content. Filesystem, network and OS access are disabled by default; execution and memory budgets apply. | Used by the engine host. |
| `standard` | Standalone applications with filesystem, OS, socket and HTTP modules, plus larger resource limits. | Default profile of the standalone `vx` CLI. |
| `trusted` | Intended for explicitly trusted code and future native integrations. | Planned; not yet available as a complete profile. |

### Selecting a profile

- `vx program.vx` runs in `standard` automatically.
- Running `vx` without a file starts the REPL in `standard`.
- VX Engine creates a restricted `sandbox` VM for its game scripts.
- There is currently no public `--profile` command-line switch.
- `trusted` cannot currently be selected.

Profile selection is controlled by the host application. A VX program cannot grant itself
additional permissions by changing its source code.

## Build on Windows

Requirements: Visual Studio 2022 or 2026 (or Build Tools) with *Desktop development with C++* (includes CMake), Git,
internet on the first build (downloads GLFW, Dear ImGui and the code editor).

Double-click **`build.bat`** (or run `build.bat Debug`). Result in `out\VXEngine\`:

| Program | What it does |
|---|---|
| `vxengine.exe [project.vxp]` | editor |
| `vxengine.exe --play game.vxp` | run a game |
| `vxengine.exe --test game.vxp --frames 300 --shot test.png` | test without a window |
| `vxengine.exe --api game.vxp` | JSON commands for AI |
| `vx.exe` / `vx.exe program.vx` | the VX language alone: console or a program |

Linux: `./build_pc.sh`.

## Layout

| Folder | Contents |
|---|---|
| `src/vx` | VX language: lexer, parser, compiler, VM, GC, standard library |
| `src/core`, `src/engine`, `src/render`, `src/audio`, `src/app` | engine: math/JSON/PNG, scene and physics, renderer, sound, project format and API |
| `platform/desktop`, `platform/android` | PC editor (Dear ImGui) and Android (JNI) |
| `tools` | `vx` CLI, headless renderer for tests, font generator |
| `tests` | language tests (output compared with CPython) |
| `assets/vx` | examples, models, textures, studio game templates |
| `docs` | engine and language docs, roadmap |

## Tests

```
g++ -std=c++20 -O2 src/vx/*.cpp tests/vx_tests.cpp -o vx_tests && ./vx_tests
```

CI runs the tests (also under ASan/UBSan), renders the examples headless and builds Windows, Linux and Android.
