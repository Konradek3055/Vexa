# Architecture

For people who build, change or embed the engine. The map of the whole repository is [AGENTS.md](../../AGENTS.md).

## Modules

| Module | Folder | Contents |
|---|---|---|
| vx | `src/vx` | the VX language: lexer, parser, compiler to bytecode, VM with garbage collector and sandbox, JIT, standard library |
| core | `src/core` | 3D maths, JSON, PNG, ZIP, signatures |
| engine | `src/engine` | the scene and its objects, camera, particles, 2D, input, animation, terrain, films, and the functions for scripts |
| physics | `src/physics` | `physics.cpp`: PhysX behind the objects of the scene; `flat.cpp`: Box2D behind `body2d()` |
| audio | `src/audio` | mixer: files, synthesised effects and music, 3D sound |
| gpu | `src/gpu` | one small interface over Vulkan, Direct3D 12 and Direct3D 11; `gpu.h` explains its rules. Upscalers and frame generation: `upscale_*`, `dlss_*`, `between_*` |
| render | `src/render` | `scene.cpp`: the renderer; `shaders/*.hlsl`: written once, compiled for all by `tools/build_shaders.py`. `renderer.cpp` is the old OpenGL ES 3 renderer, only for phones without Vulkan 1.1 |
| app | `src/app` | the project format, blueprints and blocks, export, films, the JSON commands |
| platform | `platform` | `desktop`: the editor, also in its phone layout; `android/app`: the app; `android/vxe_jni.cpp`: the library for VirtualExchange |

## One frame

1. **Input** is read into `Input`.
2. **Scripts**: timers, `update()`, behaviours, films, walking.
3. `sync()` reads the fields of the objects that have changed.
4. **Physics** goes on in small steps; its events call behaviours.
5. **The picture is described** in `FrameData`: instances, lamps, materials, 2D triangles. Nothing of the engine above this line knows the graphics interface.
6. **The renderer** draws it: shadow maps, depth and normals, hidden things left out, ambient occlusion and rays, light, sky and haze, transparent things, anti-aliasing or upscaling, effects of the lens, tone curve, 2D.
7. With **frame generation** a thread of its own shows the pictures of the library and of the game in even steps (`src/gpu/between_d3d12.h`).

## Building

| | |
|---|---|
| Windows | `build.bat`: Visual Studio 2022 or 2026 with *Desktop development with C++*, Git, internet for the first build. Result: `out\VXEngine\vxengine.exe` |
| Linux | `./build_pc.sh`: a compiler with C++20, CMake, the headers of X11 |
| Android | `platform/android/build_apk.sh` with the NDK r28 |
| Shaders | `python3 tools/build_shaders.py` after every change of a shader, with dxc from the Vulkan SDK. The result is in the repository, so nobody else needs it |
| NVIDIA DLSS | not in the repository: [how to add it](../DLSS.md) |

## Tests

| What | How |
|---|---|
| Pictures of a game on any interface | `shot game.vx out 60 1280 720 60 vulkan 3`: frames, width, height, every how many frames, interface (`vulkan` `d3d12` `d3d11` `none`), quality 0 to 3. `VXE_GPU_DEBUG=1` turns on the checks of the driver |
| Physics, flat physics, world | `shot tests/engine/physics.vx - 300 0 0 0 none`, `flat.vx`, `world.vx`, `ragdoll.vx`, `walk.vx` … |
| Functions of the engine called with nonsense | `shot tests/engine/fuzz_api.vx - 600 720 1280 0 none 0 fuzz`, best in a build with ASan and UBSan |
| Every node of blueprints and blocks | `python3 tests/engine/graphs.py path/to/vxengine` |
| Exported games | `tests/engine/export.sh path/to/vxengine` |
| The app | `tests/engine/android.sh app.apk` with an emulator or a phone on `adb` |
| The tools for AI programs | `python3 tests/mcp.py path/to/vxengine` |
| This documentation | `python3 tests/docs.py path/to/vx path/to/shot`: links, examples, and that the reference names every function |

Frame generation with DLSS and FSR is tried with `VXE_BETWEEN=dlss:2` or `fsr:2` and `shot` on Windows: the frames then go to a window, and the generated pictures are saved.

## VirtualExchange

VirtualExchange uses the library `libvxengine.so` through `platform/android/vxe_jni.cpp`: `vkAttach`, `vkFrame` and `vkDetach` draw with the renderer on a Surface; `surfaceCreated` and `frame` with the old one, for phones without Vulkan 1.1.
