# VX Engine – plan of the rebuild

Written December 22, 2026, after an audit of the code; changed December 23 after the owner's remarks (DirectX 11 and 12, PhysX, closer to Unity). The owner gave the go-ahead on December 23; what is done stands below. The aim: a 2D/3D engine whose games look modern on a PC, run
well on a phone, and whose editor is a pleasure to use. Unity is the measure for how one works with it and what it can do, Unreal for how a scene should look. One engine, one project
format, several targets: no separate "mobile engine".

## Where it stands (December 23, 2026)

| # | Stage | State |
|---|---|---|
| 0 | Safety net | reference pictures in CI on three APIs, profiler in the editor; **no** benchmark scene with 10,000 objects |
| 1 | New core | physics, 2D physics, terrain, water and the export are modules of their own; `engine.cpp` still holds the scene, the bindings and input together |
| 2 | Renderer | **done**: Vulkan, Direct3D 12, Direct3D 11; IBL, cascades, clustered lamps, culling, instancing, TAA, HDR |
| 3 | Physics | **done**: PhysX 5 on Windows, Linux and Android (the build for Android worked, 4.1 is not needed), Box2D v3, ragdolls |
| 4 | Assets | simpler meshes far away (LOD) are made at loading; **open**: compressed textures, streaming, an import cache |
| 5 | Editor | launcher with templates, profiler, material editor, terrain brushes, export with one click, rings for turning, portable version, animator with states, blends and transitions |
| 6 | Runtime and Android | one-file games for Windows, Linux and Android, resolution that follows the speed on phones; **open**: thermal control |
| 7 | The look | haze, clouds, reflections, water, grass, bounced light on every card (screen) and with rays (Ultra); decals; **open**: GPU particles |
| 8 | Mobile editor | **done**: the editor's own layout for fingers |
| 9 | AI and network | **open** |

Added to the plan: blueprints as in Unreal and blocks as in Scratch (done). Nothing of this has run on the owner's RTX 4070 or on a real phone yet: CI has software cards only
(lavapipe, WARP, an emulator), so speed, the look on real drivers and Direct3D's checks on NVIDIA are still to be seen.

What differs from the decisions below: OpenGL ES 3 did not get a version of the new renderer; phones without Vulkan 1.1 keep the old one, inside VirtualExchange only. For Direct3D 11 the
shaders are compiled by FXC, not through SPIRV-Cross. Compatibility with old projects was given up for the time of the rebuild, by the owner's word; from now on it counts again.

## What the audit found

| Part | Now | Verdict |
|---|---|---|
| Renderer (`src/render`, 1100 lines) | OpenGL 3.3 / ES 3; one forward shader; one shadow map for the sun; a few of the nearest lights per object; bloom and simple SSAO | **replace** |
| – missing | light from the surroundings (IBL), shadow cascades, shadows of lamps, culling of what is not in view, instancing, LOD, reflections, temporal anti-aliasing, streaming | |
| Physics (inside `engine.cpp`) | own solver, two rounds, step = time of the frame; bodies have no rotation of their own (a box does not tip over) | **replace** |
| Scene (`engine.cpp`, 2000 lines) | scene, physics, animation, input, 2D and the VX bindings in one file and one class; the fields of every object are copied to VX each frame | **split up, new storage** |
| Assets (`assets.cpp`) | glTF, OBJ, PNG/JPG, sound: read again at every start, no compressed textures | keep the readers, **add an import step** |
| Animation | clips, cross-fade, attachment to bones | keep, add blend trees, state machine, IK |
| Sound (`audio.cpp`) | mixer, effects, 3D | keep, add buses and reverb |
| Editor (Dear ImGui) | hierarchy, inspector, scripts, graphs, play mode, undo | keep the structure, **new look and work flow** |
| Scripts | the VX VM, sandboxed, API and visual graphs | **keep**; there is no second VM |
| Project format `.vxp`, JSON API, templates, Android JNI | work, used by VirtualExchange | **keep compatible**: old projects must open |

## Decisions

1. **Renderer: four graphics APIs behind one thin layer of our own** (buffers, textures, pipelines, passes as a render graph). The engine above it does not know which one runs.

   | API | Where | Role |
   |---|---|---|
   | Direct3D 12 | Windows 10/11 | default on Windows; ray tracing (DXR), mesh shaders later |
   | Vulkan 1.3 (1.1 on phones) | Android, Linux, Windows by choice | default on Android and Linux; ray queries |
   | Direct3D 11 | older Windows PCs and cards | the same picture without ray tracing and the heaviest effects |
   | OpenGL ES 3 | old phones | fallback |

   Shaders are written once in HLSL: DXC makes DXIL (D3D12) and SPIR-V (Vulkan), SPIRV-Cross makes the versions for D3D11 and ES 3. Vulkan and D3D12 come first and together, because they
   work alike and keep the layer honest; D3D11 follows. The API is chosen by itself, or in the settings and with `--gfx d3d12|d3d11|vulkan|gles`. The new renderer is made beside the old one and
   becomes the default when it passes the same pictures. CI can check D3D11 and D3D12 without a graphics card (WARP), and Vulkan with lavapipe.
2. **Two quality paths, one set of materials.** *Desktop*: clustered lights, cascaded shadows, IBL, SSAO, reflections, TAA, volumetric fog. *Mobile*: forward+,
   made for tile-based GPUs, fewer passes, dynamic resolution. Every effect has a switch and a cheaper stand-in.
3. **Ray tracing is an extra, never needed.** DXR 1.1 on D3D12 and `VK_KHR_ray_query` on Vulkan for shadows, reflections and ambient occlusion on GPUs that report them: RTX/RX
   and Arc on PC, and recent phones of the upper class. The same code serves both; without it the raster effects take over. Off by default on phones (heat, battery).
4. **Physics: NVIDIA PhysX 5**, the family of engines behind the 3D physics of Unity (open source, Apache 2.0/BSD-3), instead of an own solver: rotation, stacks, vehicles, ragdolls, character controller,
   continuous collision. It runs on the CPU everywhere; simulation on an NVIDIA GPU is an extra for PCs. Fixed step of 1/60 s with interpolation. 2D physics: Box2D v3 (MIT), which Unity uses as well.
   NVIDIA ships build files for Windows and Linux (x64, ARM64) but not for Android; the O3DE project has run PhysX 5.1 there. So stage 3 starts with an Android build of the CPU part. Should that fail, phones
   get PhysX 4.1, which supports Android officially, behind the same VX API.
5. **Scene: objects made of components** in tight arrays; VX sees them through live properties instead of copies. The model is the one Unity users know: GameObject + components, prefabs with variants, scenes, `start()` / `update()` / `fixed_update()` / `on_collision_enter()`. Jobs on several cores for culling, animation, particles.
6. **Everything measured.** Reference scenes, pictures compared in CI, frame times written down before and after each stage.

## Stages

Each stage ends with something the owner can start and look at, on `beta`, with CI green and old projects still opening.

| # | Stage | What is there at the end |
|---|---|---|
| 0 | **Safety net** | reference scenes and pictures of today, a benchmark scene (10,000 objects, 100 lights), profiler overlay (CPU, GPU, memory) |
| 1 | **New core** | `engine.cpp` split into modules, components, jobs, fixed step; the same games run as before, measurably faster |
| 2 | **New renderer, first picture** (D3D12 and Vulkan, then D3D11) | render graph, PBR with IBL, cascaded shadows, culling, instancing, HDR and tone mapping, TAA; a showcase scene beside today's |
| 3 | **Physics** | PhysX and Box2D behind the VX API: falling towers, vehicles, characters, ragdolls |
| 4 | **Assets** | import once into a cache: compressed textures (BC7/ASTC), mesh LODs, streaming; hot reload |
| 5 | **Editor** | laid out like Unity (Hierarchy, Scene/Game, Inspector, Project, Console), docking layouts, gizmos and snapping, material editor, animation state machine, terrain, asset browser with previews, build button for Windows, Linux and Android |
| 6 | **Runtime and Android** | small player without the editor, APK export, quality levels chosen from the GPU, thermal control (ADPF), Vulkan with fallback to ES 3; on Windows the best of D3D12, Vulkan and D3D11 |
| 7 | **The look** | SSR, volumetric fog and clouds, global illumination (probes first), decals, GPU particles, water; ray queries where the GPU has them |
| 8 | **Mobile editor** | an interface made for touch (not a shrunken desktop), on the same core |
| 9 | **AI and network** | the JSON API extended for AI tools, scenes from a description, multiplayer basics |

Stages 0–3 are the foundation and come in this order. After stage 2 the owner looks at the picture and says what should change before the rest follows.

## What this plan does not promise

Four graphics APIs cost time: every effect has to be right on each of them. That is why D3D11 and ES 3 get the simpler versions of the heavy effects.

Nanite, Lumen, MetaHuman and the tools around them are the work of hundreds of people over many years. The aim is a clean, fast engine with modern lighting, whose structure
leaves room for more. Real phones and graphics cards are needed for testing: CI only has a software renderer, so speed and ray tracing are checked on the owner's PC (RTX 4070) and phone.

## Asked for by the owner, not begun (December 23, 2026)

- [x] Upscaling on phones as a choice of its own: Arm Accuracy Super Resolution, which is AMD's FSR 2 made lighter for phones (MIT), on Vulkan, for every maker of chips
- [ ] Snapdragon Game Super Resolution 2 (BSD-3, two passes: lighter), as a second choice for weak phones. MediaTek and Samsung have no open one of their own that was found
- [ ] The film section and the lessons on phones
