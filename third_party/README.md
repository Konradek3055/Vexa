# Code of others in this repository

| Folder | What | Licence |
|---|---|---|
| `physx` | NVIDIA PhysX 5, the CPU part; changes in `README_VEXA.md` | Apache-2.0 (`LICENSE.md`) |
| `box2d` | Box2D v3, Erin Catto; unchanged | MIT (`LICENSE`) |
| `meshoptimizer` | simpler versions of meshes, Arseny Kapoulkine; two of its files, unchanged | MIT (`LICENSE.md`) |
| `cgltf.h` | reader of glTF, Johannes Kuhlmann | MIT |
| `miniaudio.h` | sound, David Reid | public domain or MIT-0 |
| `stb_image.h`, `stb_vorbis.c` | pictures and OGG, Sean Barrett | public domain or MIT |
| `fsr` | headers of AMD FSR (FidelityFX SDK 2.4), upscaling and frame generation, unchanged | MIT (end of `LICENSE.md`) |
| `xess` | headers of Intel XeSS 3, unchanged | MIT; the library itself: `LICENSE.txt` |
| `vulkan` | headers of Vulkan, Khronos Group | Apache-2.0 or MIT |

Downloaded when the editor is built: Dear ImGui (MIT), GLFW (zlib), ImGuiColorTextEdit (MIT).

Not in this repository, but in the packages for Windows (folder `upscalers`): the signed libraries of FSR and XeSS, fetched by `tools/upscalers.ps1` from the repositories of AMD and
Intel and passed on unchanged with their licences.

`arm_asr` – Arm Accuracy Super Resolution, https://github.com/arm/accuracy-super-resolution-generic-library (MIT). Only the ready shaders that the engine uses
(light with a high range, reversed depth) are here; `include/vulkan/vulkan.h` is ours, and three places in its sources are marked "Vexa": two includes, and memory types of graphics
without memory of their own.
