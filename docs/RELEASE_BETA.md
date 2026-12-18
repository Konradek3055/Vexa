# Vexa – First Beta Release

Vexa is a programming language and development ecosystem built around a custom C++20 bytecode virtual machine.

## VX – General-purpose programming language

VX is an independent, general-purpose programming language. It is not limited to game development.
It is intended for standalone applications, command-line tools, automation, data processing and other software.

The standalone `vx` executable provides:
- Interactive console (REPL).
- Execution of `.vx` programs.
- Functions, classes, closures, collections, generators and exceptions.
- A growing standard library.
- A custom compiler and bytecode VM.

## Execution profiles

VX uses host-selected execution profiles:

- **`sandbox`** – restricted execution used by the game engine for game scripts and AI-generated content.
  Filesystem, network and OS access are disabled by default, with execution and memory budgets.
- **`standard`** – the default profile of the standalone `vx` CLI. It provides filesystem, OS, socket and HTTP modules,
  with larger resource limits.
- **`trusted`** – planned for explicitly trusted code and future native integrations. It is not yet available
  as a complete profile.

Run `vx program.vx` to use the `standard` profile. The engine selects its restricted sandbox internally.
There is currently no public `--profile` switch.

## VXScript and VX Engine

VXScript is the game scripting layer built on the same VM core.
VX Engine is a separate 2D/3D game engine using VXScript and providing rendering, physics, audio and editor tools.

The engine included in this beta is experimental and still under active development.
Some features may be incomplete or unreliable.

## Platforms

This beta includes standalone VX CLI builds for:
- Windows x64
- Linux x64
- Linux ARM64
- Android ARM64

The Windows release also includes an early VX Engine executable.

## What's next?

Future development will focus on:
- Expanding VX syntax and the standard library.
- Performance improvements and VM optimizations.
- Developer tools, debugging and profiling.
- Package management and Python ecosystem compatibility, where technically feasible.
- Continued VX Engine development.

This is an experimental beta release. Features, APIs and behavior may change significantly.
