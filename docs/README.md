# Documentation of Vexa

Vexa is two things that also work without each other: **VX**, a general-purpose programming language, and **VX Engine**, a 2D and 3D engine whose games are written in it.

## The language VX

| | |
|---|---|
| [Getting started](language/getting-started.md) | Installing, the first program, packages, a project |
| [Language guide](language/guide.md) | The whole language with examples |
| [Standard library](language/library.md) | Which modules exist and which profile they need |
| [Command line](language/command-line.md) | `vx` and `vxpm`: every command and switch, profiles and rights |
| [Projects, program files, modules in C and C++](PROJECTS.md) | `vx new`, `vx run`, `vx build`, `vx.toml`, `vx.hpp` |
| [VX and Python](VX_AND_PYTHON.md) | What is the same, what differs, tested packages, the bridge to CPython |

## VX Engine

| | |
|---|---|
| [Getting started](engine/getting-started.md) | The first game in 3D and in 2D |
| [Editor](engine/editor.md) | Windows, tools, importing, blueprints and blocks, library, plugins, shortcuts, settings |
| [Afterglow, Megalith, Continuum, Undertow](engine/systems.md) | The engine's own systems for light, geometry, large worlds and liquids |
| [Scripting](engine/scripting.md) | Behaviours, events, timers, input, 2D, sound, scenes, saved games |
| [**Script reference**](engine/reference.md) | Every function, method and field |
| [Models and materials](engine/models.md) | Importing, surfaces, glass, lights, effects, decals |
| [The picture](engine/rendering.md) | Quality, sky, weather, anti-aliasing, upscaling, frame generation, ray tracing |
| [Large worlds](engine/worlds.md) | Terrain, water, whole countries, files from the internet |
| [Physics and movement](engine/physics.md) | Bodies, joints, cars, ragdolls, animators, finding the way, flat physics |
| [Films](engine/films.md) | Timeline, Blender, rendering |
| [Exporting games](engine/exporting.md) | Windows, Linux, Android |
| [The project file](engine/project-format.md) | The format `.vxp` |
| [AI programs](MCP.md) | Tools for Claude Code, Codex, Cursor and others; JSON commands |
| [NVIDIA DLSS](DLSS.md) | Building Vexa with DLSS, and what its licence asks for |

## For those who work on Vexa itself

| | |
|---|---|
| [AGENTS.md](../AGENTS.md) | Map of the repository, rules, tests |
| [Architecture of the engine](engine/architecture.md) | Modules, a frame, building, tests |
| [Architecture and roadmap of the language](ROADMAP.md) | How VX is built and what comes next |
| [Signing of the Windows programs](CODE_SIGNING.md) | How a release is signed |
| [Plan of the engine](ENGINE_PLAN.md), [hand-over notes](HANDOFF.md), [first beta](RELEASE_BETA.md) | History and decisions; not kept up to date |

The examples are run and the reference is compared with the program by `tests/docs.py`, also in CI.
