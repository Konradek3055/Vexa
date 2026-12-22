# VX Engine

A 2D/3D game engine: a core in C++ (VM of the VX language, scene, physics, OpenGL renderer), one project format
and one application for PC (editor + game + tests + API). On Android the same core runs in VirtualExchange Studio.

## Modules (C++)

| Module | Folder | Contents |
|---|---|---|
| vx | `src/vx` | the VX language: lexer, parser, compiler to bytecode, VM with GC and sandbox |
| core | `src/core` | 3D maths, JSON, PNG |
| engine | `src/engine` | scene (objects, behaviours), physics, camera, particles, 2D, input, VX bindings |
| audio | `src/audio` | mixer: synthesised effects, music, files, 3D sound |
| render | `src/render` | renderer: OpenGL ES 3 (Android) / OpenGL 3.3 (PC) – PBR, shadow map, sky, patterns |
| app | `src/app` | project format `.vxp`, visual scripts, and the JSON command API (shared by the editor, tests, AI and Android) |
| platform | `platform` | `desktop` (Dear ImGui editor + modes) and `android` (JNI) |

## The application on PC

```
vxengine.exe [project.vxp]                          editor
vxengine.exe --play project.vxp                     game in a window
vxengine.exe --test project.vxp --frames 300 --shot test.png --keys right,space
vxengine.exe --api [project.vxp]                    JSON commands (one per line) → JSON answer
```

## Project format `.vxp`

```json
{
  "format": "vx-project", "version": 1, "name": "My game",
  "settings": {"start_scene": "main", "screen_width": 360},
  "scenes": {
    "main": {
      "environment": {"sky_top": "#4a90d9", "sky_bottom": "#cfe6f5", "sun": [-0.5, -1, -0.35], "sun_color": "#fff4e0",
                      "sun_power": 1, "ambient": "#8fa6c4", "fog": ["#cfe6f5", 40, 150], "shadows": true, "shadow_size": 25,
                      "exposure": 1, "gravity": 20, "camera": {"pos": [0, 6, 12], "target": [0, 0, 0], "fov": 60}},
      "entities": [
        {"id": 2, "name": "Player", "shape": "capsule", "pos": [0, 1.5, 0], "rot": [0, 0, 0], "scale": [1, 2, 1],
         "color": "#42a5f5", "roughness": 0.3, "metal": 0, "emissive": 0, "pattern": "", "pattern_color": "#00000040",
         "pattern_scale": 1, "body": "dynamic", "gravity": 1, "bounce": 0, "friction": 0.85, "tag": "", "parent": 0,
         "script": "Player", "props": {"speed": 6}}
      ]
    }
  },
  "scripts": {"main.vx": "def start(): ...", "player.vx": "class Player(Behaviour): ..."},
  "assets": {}
}
```

- `shape`: cube, sphere, plane, cylinder, cone, pyramid, disc, torus, capsule
- `body`: none, static, dynamic, kinematic
- `pattern`: checker, grid, noise, stripes, bricks, wood, tiles
- `script`: name of a behaviour class (from any `.vx` file); `props` become fields of the object (`self.entity.speed`)
- When the game starts: first every script file except `main.vx`, then the objects of the scene and their behaviours, then `main.vx`.

## API for AI (`--api`)

| Command | Fields |
|---|---|
| `help` | list of the commands |
| `new` / `open` / `save` | `name` / `path` / `path` |
| `get_project` / `set_project` | – / `project` |
| `list` | objects of the scene |
| `add` / `set` / `remove` | `entity` / `id`, `entity` / `id` |
| `env` | `environment` (partial change) |
| `set_script` / `get_script` / `delete_script` | `file`, `code` |
| `check` | syntax errors of all scripts |
| `run` | `frames`, `keys` or `timeline`, `screenshot`, `width`, `height` |
| `screenshot` | `path`, `edit` |
| `graph_nodes`, `set_graph`, `get_graph` | – / `name`, `graph` (returns the generated code) / `name` |
| `assets`, `import_asset`, `add_asset` | – / `file`, `embed` / `name`, `data_base64` |
| `scenes`, `add_scene`, `set_start_scene` | – / `name` / `name` |
| `prefabs`, `make_prefab`, `delete_prefab` | – / `id`, `name` / `name` |

Every answer is one line of JSON with `ok` (and `error` when something went wrong).

## Scripts

Game scripts are written in VX (`docs/VX_AND_PYTHON.md`), in the profile `sandbox`: no files, network or system; limits for the instructions per
frame, recursion and memory. The standard library that needs no rights is there (`math`, `random`, `json`, `re`, `dataclasses`, …).
Functions of the engine (the code editor suggests them): spawn, camera, camera_follow, sun, ambient, sky, fog, shadows, exposure, emit,
raycast, find, with_tag, entities, rect, circle, line, tri, poly, text, screen, width, height, pad, taps, touches,
use_pad, key, sfx, tone, music, stop_music, time, after, every, tween, cancel, Behaviour, Vec3.

## Editor (PC)

The layout is that of Unity/Unreal: Hierarchy (left), Scene / Game / Scripts / Graphs (middle), Inspector / World (right),
Project / Console / Animation (bottom). Toolbar: tools Q/W/E/R, world/object axes, snapping, grid, Play / Pause / Step.

* Scene camera: RMB + mouse and W S A D / Q E (Shift is faster), Alt + LMB – orbit, middle button – pan, wheel – zoom, F – show the selected.
* Handles: moving along axes and planes, rotation rings, scale; Ctrl snaps, Alt + drag copies.
* Import: drag `.glb .gltf .obj .png .jpg .wav .mp3 .ogg .flac .vx` files from the Explorer onto the window. Assets may lie
  beside the project or be embedded in the `.vxp` file (a single file is handy for the phone).
* An asset dragged from the Project onto the scene: model → new object (fitted scale, start animation), image → texture,
  sound → 3D sound of the object, script → behaviour, prefab → copy.
* Play mode: Hierarchy and Inspector show the live objects of the game (changes are gone after Stop, as in Unity).

## Assets and graphics

* Models glTF 2.0 / GLB (meshes, PBR materials, textures, skeletons, animations) and OBJ + MTL.
* Animations: `e.play("Run", fade=0.25, speed=1, loop=True)`, `e.stop_anim()`, `e.animations()`, `e.bone("Head")`,
  attachment to a bone: the field `parent_bone`.
* Materials: `texture`, `normal_map`, `uv_scale`, `roughness`, `metal`, `emissive`, procedural patterns.
* Lights: `spawn("light", x, y, z, color=..., intensity=2, range=10)`, spot light: `light="spot", spot_angle=40`.
* Effects: `bloom(0.6)`, `ambient_occlusion(0.6)`, `vignette(0.3)` (or in the settings of the world).
* 2D: `sprite("hero.png", x, y, w, h, cols=4, frame=k, flip=True)`, `image_size()`, `pixel_art()`.

## Physics and sound

* Colliders: `collider="box" | "sphere" | "capsule" | "none"` (boxes may be rotated), `mass`, `bounce`, `friction`.
* Triggers: `trigger=True` → methods `on_trigger_enter(other)`, `on_trigger_exit(other)`, `on_trigger_stay(other)`.
* Joints: `joint(a, b, length=None, stiffness=1)`, `unjoint(a)`.
* Sound from files: `play_sound("boom.ogg", volume=1, loop=False, pitch=1)`, `e.play_sound(...)` (3D), `play_music("music.mp3")`,
  `stop_sound(id)`, `volume(0.8)`; in the editor the component Sound.

## Scenes and prefabs

* `load_scene("level2")`, `scene_name()`; a prefab of an object and its children: Edit → Make a prefab, in a script `spawn_prefab("Enemy", x, y, z)`.

## Visual scripts (graph / blocks)

The node graph on PC and the blocks on the phone (like Scratch) are one format: `project.graphs[name]`. A graph compiles to the
class `Graf_<Name>`, which is attached to an object like any other behaviour. Events: start, every frame, key, touch, collision, zone,
every few seconds. Actions: move, rotate, jump, variables, properties, animation, sound, prefab, destroy, particles, scene, camera, wait,
if, repeat. Data: numbers, comparisons, random numbers, keys.

## Android

The same C++ core (`libvxengine.so`). Project editor on the phone: 3D scene (one finger – rotate, two – zoom), objects, properties, adding
shapes and models, blocks, VX code, world settings, running the game. The game studio of the application keeps the whole `.vxp` file.

## Building it yourself

Windows: `build.bat` (Visual Studio 2022 or 2026 with C++; internet at the first build). The program is `out\VXEngine\vxengine.exe`.
Linux: `./build_pc.sh`. The same program is in the artifact `VXEngine-Windows` of GitHub Actions.
