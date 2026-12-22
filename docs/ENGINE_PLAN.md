# VX Engine – plan of the rebuild

Written December 22, 2026, after an audit of the code. Work starts after the owner's go-ahead. The aim: a 2D/3D engine whose games look modern on a PC, run
well on a phone, and whose editor is a pleasure to use. Godot is the measure for what it can do, Unreal for how a scene should look. One engine, one project
format, several targets: no separate "mobile engine".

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

1. **Renderer: Vulkan first, OpenGL ES 3 stays** for old phones and as a reference. Between them and the engine lies a thin layer of our own (buffers, textures,
   pipelines, passes as a render graph). The new renderer is made beside the old one and becomes the default when it passes the same pictures.
2. **Two quality paths, one set of materials.** *Desktop*: clustered lights, cascaded shadows, IBL, SSAO, reflections, TAA, volumetric fog. *Mobile*: forward+,
   made for tile-based GPUs, fewer passes, dynamic resolution. Every effect has a switch and a cheaper stand-in.
3. **Ray tracing is an extra, never needed.** Ray queries (`VK_KHR_ray_query`) for shadows, reflections and ambient occlusion on GPUs that report them: RTX/RX
   and Arc on PC, and recent phones of the upper class. The same code serves both; without it the raster effects take over. Off by default on phones (heat, battery).
4. **Physics: Jolt** (MIT) instead of an own solver: rotation, stacks, vehicles, ragdolls, character controller, continuous collision. Fixed step of 1/60 s with interpolation.
   2D physics: Box2D v3 (MIT). Writing these ourselves would take long and end up worse; the VX API over them is ours.
5. **Scene: objects made of components** in tight arrays; VX sees them through live properties instead of copies. Jobs on several cores for culling, animation, particles.
6. **Everything measured.** Reference scenes, pictures compared in CI, frame times written down before and after each stage.

## Stages

Each stage ends with something the owner can start and look at, on `beta`, with CI green and old projects still opening.

| # | Stage | What is there at the end |
|---|---|---|
| 0 | **Safety net** | reference scenes and pictures of today, a benchmark scene (10,000 objects, 100 lights), profiler overlay (CPU, GPU, memory) |
| 1 | **New core** | `engine.cpp` split into modules, components, jobs, fixed step; the same games run as before, measurably faster |
| 2 | **Vulkan renderer, first picture** | render graph, PBR with IBL, cascaded shadows, culling, instancing, HDR and tone mapping, TAA; a showcase scene beside today's |
| 3 | **Physics** | Jolt and Box2D behind the VX API: falling towers, vehicles, characters, ragdolls |
| 4 | **Assets** | import once into a cache: compressed textures (BC7/ASTC), mesh LODs, streaming; hot reload |
| 5 | **Editor** | new look, docking layouts, gizmos and snapping, material editor, animation state machine, terrain, asset browser with previews, build button for Windows, Linux and Android |
| 6 | **Runtime and Android** | small player without the editor, APK export, quality levels chosen from the GPU, thermal control (ADPF), Vulkan with fallback to ES 3 |
| 7 | **The look** | SSR, volumetric fog and clouds, global illumination (probes first), decals, GPU particles, water; ray queries where the GPU has them |
| 8 | **Mobile editor** | an interface made for touch (not a shrunken desktop), on the same core |
| 9 | **AI and network** | the JSON API extended for AI tools, scenes from a description, multiplayer basics |

Stages 0–3 are the foundation and come in this order. After stage 2 the owner looks at the picture and says what should change before the rest follows.

## What this plan does not promise

Nanite, Lumen, MetaHuman and the tools around them are the work of hundreds of people over many years. The aim is a clean, fast engine with modern lighting, whose structure
leaves room for more. Real phones and graphics cards are needed for testing: CI only has a software renderer, so speed and ray tracing are checked on the owner's PC (RTX 4070) and phone.
