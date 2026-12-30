<img src="assets/brand/vexa.png" width="96" align="right" alt="">

# Vexa

Vexa is the home of the **VX language** and **VX Engine**:

- **VX** – a fast, general-purpose, Python-like programming language with its own compiler and C++20 bytecode VM.
  It is designed for standalone applications, command-line tools, automation, data processing and other software.
  It covers the Python 3.13 language, about 200 modules of its standard library, and installs pure-Python packages from PyPI.
  Runs independently as `vx` / `vx.exe` on Windows, Linux (x64/ARM64) and Android ARM64.
- **VXScript** – the game scripting layer built on the same VM core and engine APIs. It does not replace or limit
  the general-purpose VX language.
- **VX Engine** – a separate 2D/3D game engine using VXScript: Vulkan, Direct3D 12 and 11, ray tracing, PhysX and Box2D, glTF models,
  audio, visual scripting, films, an editor for PC and Android, games for Windows, Linux and Android, and tools for AI (MCP, JSON).

The engine powers the game studio in [VirtualExchange](https://github.com/Konradek3055/VirtualExchange)
(games and films made from a description by the studio AI, templates in `assets/vx/szablony`).

> The language will get its final name later; commands and file extensions are still `vx` / `.vx`.

## Install

Windows: [`VexaSetup-x64.exe`](https://github.com/Konradek3055/Vexa/releases/tag/nightly) (no administrator needed; the program is not signed, so Windows may warn).
Linux x64 and ARM64, Termux on Android:

```
curl -fsSL https://raw.githubusercontent.com/Konradek3055/Vexa/beta/install.sh | sh
```

## What the engine does

| | |
|---|---|
| **Picture** | Physically based light, sky of the earth or an HDRI panorama, clouds with a body, volumetric haze, soft shadows, ambient occlusion, bounced light, motion blur, film looks. Ray tracing in five levels up to path tracing, every part with its own switch |
| **Surfaces** | Normal, roughness, metal, occlusion and height maps, coats, velvet, light that shines through, glass that bends light; procedural patterns; `weathering("snow")` lays snow, dust, sand, moss, ash or frost on everything; `flat_mirror` for ice, polished floors and glass fronts |
| **Upscaling** | DLSS (DLAA at full size), FSR and XeSS on PCs whose cards can, Snapdragon GSR 2 on phones, and an own one everywhere |
| **World** | Terrain, water, forests, worlds of hundreds of kilometres that are read while one moves (maps and heights included), instancing, levels of detail made by the engine |
| **Things** | Models from glTF, OBJ, FBX, STL, PLY and `.blend` (USD and Alembic through an installed Blender), projects from Unity; animation graphs, ragdolls, PhysX in 3D and Box2D in 2D, smoke and fire, things that break |
| **Films** | A timeline with cameras and keys; MP4 (H.264, H.265, AV1), GIF, ProRes with ffmpeg, or single pictures; constant quality, bitrate or file size, 8 or 10 bit, key frame interval |
| **Games** | One click to a program for Windows or Linux or an Android app, with an opening of its own, touch controls, downloads after the installation and settings for the player |
| **Tools for AI** | An MCP server and JSON commands: Claude Code, Codex or Cursor can build scenes, write scripts and look at pictures of them |

How it is used: [docs/VXENGINE.md](docs/VXENGINE.md). The editor speaks English, German, Spanish, French, Polish and Ukrainian.

## Execution profiles

VX uses host-selected execution profiles. They control which capabilities a program receives;
they do not define separate languages or separate virtual machines.

| Profile | What a program may do | Used by |
|---|---|---|
| `sandbox` | No files, network, environment, threads or other programs. Budgets for instructions, memory and recursion that a program cannot catch. | Game scripts and AI code in the engine; `--profile sandbox` |
| `standard` | Files, network, environment, threads. No other programs. | Default of the `vx` command |
| `trusted` | Everything in `standard`, and running other programs (`subprocess`, `os.system`). | `--profile trusted` |

```
vx program.vx                                   standard
vx --profile sandbox program.vx                 for code you do not trust
vx --profile trusted build.vx                   may start other programs
vx --profile sandbox --allow-read=data a.vx     single rights: --allow-… and --deny-… for read, write, net, env, threads, run
```

Hot loops and functions become machine code (x64, ARM64); `--no-jit` turns that off, `--jit` turns it on in the sandbox.

Only the host or the person at the command line chooses the profile. A program cannot change it.

## Projects and program files

```
vx new hello --cpp      a project with a module in C++ (without --cpp: only VX)
vx run                  compile what has changed and start it
vx build                one file, dist/hello or dist\hello.exe, that runs where VX is not installed
vx build program.vx     the same for a single program
```

Programs contain their modules, packages and data. C and C++ functions are exported in a line each (`include/vx.hpp`). Everything about it:
`docs/PROJECTS.md`.

## Packages

```
vxpm install requests            for all your programs, like pip (vxpm uninstall requests, vxpm list -g)
```

The packages go to `~/.vx/packages`; every program finds them, in whatever folder it lies. A project can have packages of its own instead: `vxpm init`,
`vxpm add NAME` write `vx.toml` and put them into its `vx_packages`.

`vx` runs programs and `vxpm` manages packages: two programs, like `python` and `pip` (`vx -m vxpm` works too). `vxpm` installs packages from PyPI that are written in Python: it reads the metadata, solves the versions, checks
SHA-256 hashes, and writes `vx.toml` and `vx.lock`. No code of a package runs during installation.

```
vxpm init · vxpm add jinja2 click · vxpm install --locked · vxpm list | tree | verify | check | run
```

Results of the packages' own test suites are in `docs/VX_AND_PYTHON.md`.

Packages with compiled extensions (numpy, pandas) run in a real CPython inside the VX process. That needs the `trusted` profile and an
installed CPython 3.10–3.14 with its shared library (`libpython3.x.so`, `python3xx.dll`); `VX_PYTHON` may name the library.

```
vxpm --profile trusted add --cpython numpy
vx --profile trusted program.vx                 import numpy as np
```

Without VXPM: `import cpython; np = cpython.import_module("numpy")` takes the packages of that CPython. Details: `docs/VX_AND_PYTHON.md`.

## Build on Windows

Requirements: Visual Studio 2022 or 2026 (or Build Tools) with *Desktop development with C++* (includes CMake), Git,
internet on the first build (downloads GLFW, Dear ImGui and the code editor).

Double-click **`build.bat`** (or run `build.bat Debug`). Result in `out\VXEngine\`:

| Program | What it does |
|---|---|
| `vxengine.exe [project.vxp]` | editor |
| `vxengine.exe --play game.vxp` | run a game |
| `vxengine.exe --test game.vxp --frames 300 --shot test.png` | test without a window |
| `vxengine.exe --mcp` | Tools for Claude Code, Codex, Cursor … ([docs/MCP.md](docs/MCP.md)) |
| `vxengine.exe --film game.vxp "Film 1" film.mp4` | A film as a video |
| `vxengine.exe --api game.vxp` | JSON commands for AI |
| `vx.exe` / `vx.exe program.vx` | the VX language alone: console or a program |

Linux: `./build_pc.sh`.

**Materials, models and skies.** The repository and the installers hold only the list of the library; the files (285 items, about 1.1 GB, CC0 from Poly Haven) are fetched apart:
`get_assets.bat` (Windows) or `./get_assets.sh all`, for all or only `materials`, `models`, `skies`, and with `-To folder` / `--to folder` onto another disk. Every file is checked by its SHA-256
and goes into the folder `library` of the engine (nothing is put on the disk of the system). Without it the editor gets each item when it is used; on phones the panel *Library* has a button for all.

**Updates.** `update.bat` gets the newest sources and builds them; the editor offers it itself, with the list of changes (*Settings → Updates*). Installed copies and the Android app update themselves the same way.
The channel *Nightly* follows every change of `beta`; *Stable* takes only numbered versions. A tag `v1.0` on a commit whose installers are ready publishes one (`.github/workflows/stable.yml`).

## Layout

| Folder | Contents |
|---|---|
| `src/vx` | VX language: lexer, parser, compiler, VM, GC, standard library |
| `include` | headers for modules in C (`vx_api.h`) and C++ (`vx.hpp`) |
| `src/core`, `src/engine`, `src/render`, `src/audio`, `src/app` | engine: math/JSON/PNG, scene, physics, renderer, sound, project format and API |
| `platform/desktop`, `platform/android` | PC editor (Dear ImGui) and Android (JNI) |
| `tools` | `vx` CLI, headless renderer for tests, font generator |
| `tests` | language tests (output compared with CPython) |
| `assets/vx` | examples, models, textures, studio game templates |
| `docs` | engine and language docs, roadmap |

## Tests

```
g++ -std=c++20 -O2 src/vx/*.cpp tests/vx_tests.cpp -o vx_tests -ldl -lpthread && ./vx_tests
python3 tests/compat.py ./vx      # the same programs in VX and CPython
python3 tests/packages.py ./vx    # programs that use packages from PyPI
python3 tests/bridge.py ./vx      # numpy through the CPython bridge
python3 tests/build.py ./vx       # projects, program files, modules in C and C++, the cache
python3 tests/security.py ./vx    # attempts to leave the sandbox or crash the VM
```

CI runs the tests (also under ASan/UBSan), renders the examples headless and builds Windows, Linux and Android.
