# VX Engine

A 2D/3D game engine in C++ with games written in VX: one project format, one editor for PC and phone, and the same renderer on Vulkan,
Direct3D 12 and Direct3D 11. Physics by PhysX 5 (3D) and Box2D v3 (2D).

## Modules (C++)

| Module | Folder | Contents |
|---|---|---|
| vx | `src/vx` | the VX language: lexer, parser, compiler to bytecode, VM with GC and sandbox |
| core | `src/core` | 3D maths, JSON, PNG |
| engine | `src/engine` | scene (objects, behaviours), camera, particles, 2D, input, animation, VX bindings |
| physics | `src/physics` | `physics.cpp`: PhysX behind the objects of the scene; `flat.cpp`: Box2D behind `body2d()` |
| audio | `src/audio` | mixer: synthesised effects, music, files, 3D sound |
| gpu | `src/gpu` | one small interface over Vulkan, Direct3D 12 and Direct3D 11 (`gpu.h` explains the rules) |
| render | `src/render` | `scene.cpp`: the renderer; `shaders/*.hlsl`: written once, compiled for all by `tools/build_shaders.py`; `renderer.cpp`: the old OpenGL ES 3 renderer, only for Android phones without Vulkan 1.1 |
| app | `src/app` | project format `.vxp`, blueprints and blocks (`visual.cpp`), the JSON command API (editor, tests, AI, Android) |
| platform | `platform` | `desktop` (the editor, also its phone layout), `android/app` (the app), `android/vxe_jni.cpp` (VirtualExchange) |

## The picture

Sun with soft cascaded shadows, lamps by the hundred (clustered) with shadows, physically based materials lit by the sky, ambient occlusion
(GTAO), reflections of the screen, haze with shafts of light, clouds, temporal anti-aliasing, glow, AgX or ACES tones. What is not in view is not
drawn, nor is what stands completely behind walls, houses and other large solid objects (`src/render/hidden.cpp`: a small picture of depths made on
the processor for the same frame, so nothing appears late); equal objects are drawn together.

| Quality | For | What it adds |
|---|---|---|
| Low | phones | sun with 2 cascades, 4 shadow maps for lamps |
| Medium | tablets, older PCs | occlusion, reflections, haze |
| High | PCs (the default there) | larger shadow maps, more samples |
| Ultra | cards with ray queries: Vulkan `VK_KHR_ray_query`, Direct3D 12 with DXR 1.1 | light that bounces from surface to surface, reflections of things that are off the screen, shadows of every lamp |

Large pictures of surfaces (from 1024 points on) come in steps: a small version is there at once, larger ones when somebody is near enough to see them. When they take more
than 40% of the memory of the card, those that are far away give it back. The picture is the same; films always have all of it.

A sky, a fog and their colours look on the screen as they were given.

### The sky and the light

`real_sky(clouds, dust)` (new projects have it; *World → Real sky*) works out the sky from the air of the earth and the place of the sun: blue at noon, orange in the evening, stars at night; far things take the colour of the sky behind them. Clouds have a body, let light through and throw shadows on the ground; they lie between 1200 and 2700 metres, and one can fly through and above them. `hour(18.5)` puts the sun where it stands at that time. `auto_exposure(0.6)` lets the picture adapt to the light as the eye does.

`rain(0.6, wet=0.8)` and `wet(0.8)` (*World → Air*): what soaks up water gets darker, everything shines more, puddles stand on flat ground and mirror; drops and rings while it rains. It is everywhere under the sky and under a roof alike: it does not know what is covered. Lamps light the haze too, with their shadows, without ray tracing. *Local exposure* (`local_light`) lifts shadows and holds back bright places for themselves, as an eye does; *Surface variation* (`surface_life`) makes surfaces without pictures a little uneven in gloss and shape.

`weathering("snow", 0.7)` (*World → Atmosphere → Weathering*; also `dust`, `sand`, `moss`, `ash`, `frost`, and `none`) lays a cover on everything that faces up, without a texture or a second model: thick where a
surface is flat, in patches where it slopes, in the joints first. It is worked out in the space of each object and stays on it when that moves. The second number is how much (0 … 1), `scale` how large the patches are.
`weathered = False` keeps one object clean. It does not know what stands under a roof.

`flat_mirror = True` on a plane or a box (*Object → Planar reflections*): the scene is drawn a second time from a camera behind that surface, so ice, a polished floor or a glass front mirrors what is outside of the
picture, too. Roughness blurs it, a normal map bends it. One such surface at a time, the nearest; it costs about as much as the scene without its shadows. From *Medium* on. With reflections by rays it is not needed and is left out.

The patterns bricks, wood, tiles, stone, concrete and metal are surfaces with depth: joints, grain, unevenness, places that shine more and less. The scene can be drawn with more points than the picture has (*Render scale*: 125, 150, 200%); FSR, XeSS and DLSS then smooth the large scene before it is made small.

### Ray tracing

It is an option of its own beside the quality (toolbar and *Settings → Graphics*, in scripts `ray_tracing("off" | "minimum" | "medium" | "high" | "ultra" | "path")`), for cards with ray queries on Vulkan and Direct3D 12:

| Level | Rays |
|---|---|
| Minimum | shadows of the sun: sharp where things touch, softer with the distance |
| Medium | and reflections of what is not on the screen, shadows of the 4 most important lamps without a map, *light of rooms*: points in the air around the camera (two boxes of 16 × 8 × 16) measure what comes from every side, so light goes on from wall to wall, also where the camera does not look |
| High | and light that surfaces throw at each other (one ray for 2 × 2 pixels), all lamps, 2 rays to the sun |
| Ultra | a bounced ray for every pixel, 4 rays to the sun, reflections of rougher surfaces too |
| Path tracing | a switch of its own over the levels, with everything in it: the light is followed over four surfaces from every pixel, every rough surface mirrors by rays. For strong cards and films |

Every part has its own switch, whatever the level is (also when it is *Off*): shadows of the sun, shadows of lamps, reflections, bounced light, light of rooms. The level says how fine they are.
Below them are extras that no level has, not even path tracing: *Volumetric lighting* (shafts of light from the sun and lamps; the scene needs haze), *Recursive reflections*, *Glass and water*
(they mirror what is not on the screen), *Ray-traced ambient occlusion* (ambient occlusion by rays) and *Soft shadows for all lights*. In scripts:
`ray_option("haze", True)` with sun, lamps, reflections, light, haze, mirrors, glass, corners, soft_lamps or rooms; `ray_option("haze", "auto")` leaves it to the level again.

Films have the same rows in the dialog of the video, `vxengine --film … --rays path --ray-options haze,mirrors` and `rays`, `ray_options` of the MCP tool `film_video`. Path tracing wants 64 pictures for a frame or more.

*From quality preset* means: High with the quality Ultra, else off. Figures that are bent by bones are in the scene of the rays too (up to 250 000 points within 60 m).

A game also has a lens and a shutter: `depth_of_field(distance, blur)` and `motion_blur(strength)`, or in the settings of the world.

## The application on PC

`Ctrl+K` finds everything: actions, settings, weather, files, objects of all scenes (by their name, shape, model, tag, script or picture), and what stands in the scripts: functions, classes and lines. The small sun over the scene has the time of the day and the weather, with eight ready ones. The colour of the interface is in *Settings → General*.

**Several objects.** Shift or Ctrl and a click, or a frame drawn in the empty scene; `Ctrl+A` takes all. They move, turn and scale together, and what is changed in the Inspector changes on all of them.
`Ctrl+C / X / V` also between scenes and projects (materials come along). `Ctrl+G` makes a group, `Ctrl+Shift+G` takes it apart, `End` puts things on the ground, `L` locks (clicks go through), `H` hides.
*Edit → Arrange* (`Alt+A`): lining up, equal gaps, copies in a row, a grid, a circle or mirrored, copies scattered on the ground or painted with a brush (*Object brush*: drag over the scene, Ctrl erases), everything like the chosen object, the look of one for all, names for many. *Edit → Validate scene* finds missing files, scripts and parents, objects that lie in each other or will fall for ever, and films that move what is gone. In the move mode the middle of the arrows with Shift slides an object over whatever is under the mouse.
`Ctrl+1 … 9` remembers a view, `1 … 9` goes there. Every key can be another one: *Settings → Keyboard and mouse*.

The page *Learn* of the launcher (and the menu *Help*) has two lessons, a first game and a first film: a card over the editor says what to do next, marks the place and sees when it is done (`platform/desktop/editor_guide.cpp`).

```
vxengine.exe [project.vxp]                          editor
vxengine.exe --play project.vxp                     game in a window
vxengine.exe --d3d12 | --d3d11 | --vulkan           a certain graphics API (by itself: D3D12, Vulkan, D3D11 on Windows, Vulkan elsewhere)
vxengine.exe --phone                                the editor as on a phone (with the film section; Android writes .mp4 with the encoders of the phone), to try it out
vxengine.exe --test project.vxp --frames 300 --shot test.png --keys right,space
vxengine.exe --api [project.vxp]                    JSON commands (one per line) → JSON answer
```

On a phone the menu is a sheet of tiles; Hierarchy, Inspector, World and Arrange share one sheet with the scene: tabs change between them, and held upright its head is pulled higher or lower.
A scene that does not change is not drawn again: the phone stays cool until a finger comes. The screen is asked for as many pictures a second as the setting *Target frame rate* says.

## Project format `.vxp`

```json
{
  "format": "vx-project", "version": 1, "name": "My game",
  "settings": {"start_scene": "main", "screen_width": 360},
  "scenes": {
    "main": {
      "environment": {"sky_top": "#4a90d9", "sky_bottom": "#cfe6f5", "sun": [-0.5, -1, -0.35], "sun_color": "#fff4e0",
                      "sun_power": 1, "ambient": "#8fa6c4", "fog": ["#cfe6f5", 40, 150], "shadows": true, "shadow_size": 25,
                      "exposure": 1, "clouds": 0.4, "haze": 0.003, "gravity": 20, "camera": {"pos": [0, 6, 12], "target": [0, 0, 0], "fov": 60}},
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
- `body`: none, static, dynamic, kinematic, character
- `pattern`: checker, grid, noise, stripes, bricks, wood, tiles
- `script`: name of a behaviour class (from any `.vx` file); `props` become fields of the object (`self.entity.speed`)
- When the game starts: first every script file except `main.vx`, then the objects of the scene and their behaviours, then `main.vx`.

## API for AI (`--api`)

For Claude Code, Codex, Cursor and others there is a server of its own: [MCP.md](MCP.md). `--api` is the simple form of it.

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
haze, clouds, film, quality, ray_tracing, ray_option, depth_of_field, motion_blur, pressed, released, upscaling, sky_light, reflections, smoothing, terrain, ground_height, water_height, mark, raycast, bodies_in, explode, navigation, navigation_changed, find_path, nearest_place, save_game, load_game, saved_games, delete_game, scene_state, restore_scene, joint, broadcast, label, find, with_tag, entities, body2d, joint2d, ground2d, raycast2d, gravity2d, rect, circle, line, tri, poly, text, screen, width, height, pad, taps, touches,
use_pad, key, mouse, mouse_lock, stick, canvas, ground_look, cover, cover_glow, stream_world, stream_state, stream_map, fullscreen, change_sound, sfx, tone, music, stop_music, time, after, every, every_frame, every_draw, not_every, frame_number, game_speed, escape_quits, quit_game, camera_view, tween, cancel, Behaviour, Vec3.

* An object may have several behaviours: `script` is `"Health, Inventory"`; `e.behaviour("Health")` gives one of them (or `None`).
* `every_frame(f)` and `every_draw(f)` call `f(dt)` and `f()` beside the `update` and `draw` of the game: for modules that need no line in `main.vx`. Methods of a behaviour end with its object.
* `game_speed(0)` pauses: only drawing goes on. `escape_quits(False)` gives the key `escape` to the game, for a menu; `quit_game()` ends it.
* `fullscreen(True)` takes the whole screen, `fullscreen(False)` a window, `fullscreen()` tells which it is (on a computer; a phone always shows the whole screen).
* `camera_view()`: where the camera is and looks (`x y z dir right up fov`).

### Saved games

```python
save_game("slot 1", {"level": 3, "coins": 120, "scene": scene_state()})
data = load_game("slot 1", {"level": 1, "coins": 0})
restore_scene(data["scene"])
```

* `save_game(name, data)` keeps numbers, text, `True`/`False`/`None`, lists, dictionaries, sets, `Vec3` and objects of the scene (a tuple comes back as a list).
  `load_game(name, default=None)`, `saved_games()` (names, the latest first), `delete_game(name)`. A save is written completely or not at all;
  up to 200 saves of 16 MB each.
* `scene_state()` describes all objects: their fields, those of your own too, and the fields of their behaviours. `restore_scene(state)` puts everything
  back: it loads the scene if another one is open, makes the objects that are gone and removes those that were not there. Timers, tweens,
  flat bodies (`body2d`) and global variables are not part of it.
* The files are in `%APPDATA%\VX Games\<package name>` (Linux: `~/.local/share/vxgames`, Android: the folder of the app, portable version: `saves` beside the
  program). A script gives a name, never a path. The editor and the finished game use the same saves.

### Drawing in 2D

`rect`, `circle`, `line`, `tri`, `poly`, `text` and `sprite` draw over the scene, in `draw()`. `poly(points, color)` fills any polygon, also hollow ones and stars.
`from turtle import *` brings the turtles of Python: they draw step by step on the screen, and `Screen().update()` stands for their `update()`, which here is
the function of the game.

## Editor (PC)

The layout is that of Unity/Unreal: Hierarchy (left), Scene / Game / Scripts / Graphs (middle), Inspector / World (right),
Project / Console / Animation (bottom). Toolbar: tools Q/W/E/R/T (T: all handles at once), world/object axes, snapping, grid, Play / Pause / Step.

* Scene camera: RMB + mouse and W S A D / Q E (Shift is faster), Alt + LMB – orbit, middle button – pan, wheel – zoom, F – show the selected.
* Handles: moving along axes and planes, scale, and rings around the object as in Blender: a ring turns about its axis (the slice and
  the number show how far), the white one about the view, dragging inside turns freely. Ctrl snaps, Alt + drag copies. The ball of axes in the corner turns the view.
* Import: drag `.glb .gltf .obj .png .jpg .wav .mp3 .ogg .flac .vx` files from the Explorer onto the window. Assets may lie
  beside the project or be embedded in the `.vxp` file (a single file is handy for the phone).
* An asset dragged from the Project onto the scene: model → new object (fitted scale, start animation), image → texture,
  sound → 3D sound of the object, script → behaviour, prefab → copy.
* Play mode: Hierarchy and Inspector show the live objects of the game (changes are gone after Stop, as in Unity).

### Settings and languages

Edit → Settings (`Ctrl+,`), the same page on the first screen and in the menu of the phone: language, size of the interface, automatic copies, quality, upscaler, limits of
frames, the mouse and the steps in the scene, the script editor, all keys. They lie in `vxengine_settings.json` in the folder of the user (Windows: `%APPDATA%\VX Engine`), so a new version or a build of your own keeps them; a portable copy has them beside the program. While something is not saved, a copy of the
project goes to `.vx/<project>.autosave.vxp` every few minutes; if the program ends badly, the editor offers it at the next start.

The interface is written in English; other languages are files in `assets/vx/lang` (`pl.json`: Polish). A new one needs no code: `python3 tools/strings.py --todo de` prints
the texts to translate, the file goes beside the others and appears in the list. In the code, texts between quotes in calls of ImGui are translated by themselves
(`platform/desktop/lang.h`), others with `T()` or, for labels, `L()`; names of the user never are. `tools/strings.py --check` (in CI) finds what is missing.
A variant of a language has `"base": "pl"` and only the texts that differ (`pl-dawny.json`: Polish with the wording used before December 2026).

## Assets and graphics

* Models glTF 2.0 / GLB (meshes, PBR materials, textures, skeletons, animations) and OBJ + MTL.
* Files of other programs are imported like any other file (Import…, dragged onto the window, `asset_import` of MCP) and become `.glb` in the project:

  | File | What comes along |
  | --- | --- |
  | `.blend` | With Blender installed everything that Blender exports: modifiers, bones, animations. Without it (also on phones): meshes with the modifiers Mirror, Subdivision Surface, Array, Solidify, Weld and Armature, shape keys as they stand, materials with pictures, places, collections, skeletons, things on bones, actions and NLA strips (compared point by point with Blender 3.6, 4.2 and 5.3). Left out, and named in the console: other modifiers, geometry nodes, curves and text. Constraints and drivers stay as they were when the file was saved |
  | `.fbx` | Meshes, materials, pictures (inside or beside it), bones, all animations; not blend shapes |
  | `.stl`, `.ply` | The mesh (3D printing, scans); Z up becomes Y up |
  | `.usd`, `.usda`, `.usdc`, `.usdz`, `.abc`, `.dae` | Only through an installed Blender; Collada (`.dae`) only up to Blender 4 |
  | `.unitypackage`, `.unity`, `.prefab` | Prefabs as models with their materials (Built-in, URP, HDRP), scenes with models, lights, camera and simple bodies, sounds, pictures. Scripts, shaders, particles, terrains and animators stay in Unity. A `.unity` or `.prefab` has to lie in its project (the folder with `Assets`) |
  | Unreal | `.uasset` is a closed format that only Unreal reads. In Unreal: right click on the asset, *Asset Actions → Export*, choose `.fbx` or `.glb`; that file is imported here |

  Blender is not a part of Vexa: when it is installed, it is started in the background (*Settings → General → Blender*), and programs hidden in `.blend` files do not run.
  A model remembers the file it came from. Save it again in the other program and the model in the project follows by itself; a `.blend` or `.fbx` that is put into the
  folder of the project is imported without asking. Pictures that Blender computes (procedural colours) have to be baked first; the Console says what did not come along.
* Colours of corners (`COLOR_0`), a second set of texture coordinates and moved, turned or scaled textures (`KHR_texture_transform`) come along. All maps of a material follow the first one; what lies differently is named in the Console.
* Pictures may be up to 8192 points on a side (Android 4096); larger ones are made smaller and the Console says so.
* Animations: `e.play("Run", fade=0.25, speed=1, loop=True)`, `e.stop_anim()`, `e.animations()`, `e.bone("Head")`,
  attachment to a bone: the field `parent_bone`.
* Boxes have round, slightly worn edges and pictures without a normal map get a little relief; how much is `surface_life` of the world (0: none).
* Materials: `texture`, `normal_map`, `uv_scale` (repeats) or `uv_size` (metres that one repeat covers: a wall of any size shows bricks of the same size), `roughness`, `metal`, `emissive`, procedural patterns; `coat` (varnish: paint of cars, lacquer), `light_through` (leaves, skin, wax: they glow with the light behind them, and the edge of the shadow is soft) and `velvet` (cloth), each 0 to 1; `flakes` (tiny mirrors in the paint of cars, best under a `coat`). Models bring them along (glTF clearcoat, sheen, diffuse transmission); leaves that are cut out and seen from both sides let 40% through by themselves.
* Glass: `glass` 0 to 1 is how much light goes straight through a body, `bend` how much it is bent: 1 a thin pane, 1.31 ice, 1.33 water, 1.5 glass, 2.4 diamond. The colour of the thing tints what is seen through it,
  `roughness` frosts it. With ray tracing light goes in and out of the body as in a real one and panes throw tinted shadows, lenses bright spots; without it the picture behind is bent. A lower `alpha` in a colour is still the cheap way.
  Models bring it along (glTF transmission, ior, volume; the Transmission and IOR of Blender; transparency of `.fbx`).
* `ground` (0): for models that lie under an aerial or satellite photograph: how many metres one pixel of it is. Seen from nearer, the engine makes up what lies between the pixels: ragged edges, parcels of fields, tufts, clods and blades of grass.
* `glow` (1): how strongly what shines in a model of its own shines: 0 in the day, 1 at night for windows, lamps and towns.
* Things that glow (`emissive`) light what is around them: with ray tracing from *High* on with soft shadows, from the quality *High* on also without it. A long thing is a line of light, a tube of neon for example.
* Relief: a `normal_map` with a `height_map` (white is high) gets a real depth, `relief` 0 to 1 says how much: the line of sight goes into the picture, stones hide the joints behind them and
  throw shadows on each other. The surfaces of the engine (`texture="rock"`, `"bricks"`, `"planks"`, `"tiles"`…) have it by themselves.
* `surface_map`: one picture with ambient occlusion in red, roughness in green and metallic in blue (ORM, ARM; what Poly Haven and glTF use). `roughness` and `metal` then multiply it and are 1 when they are not given.
* Mirrors without ray tracing: what is not on the screen is taken from a cube that shows the surroundings of the camera, one side of it is drawn in every frame (from the quality *Medium* on).
* Lights: `spawn("light", x, y, z, color=..., intensity=2, range=10)`, spot light: `light="spot", spot_angle=40`.
* Smoke, fire, dust, sparks: `spawn("fire", x, y, z, effect_size=2)`, or the field `effect` of any object: `smoke`, `steam`, `fire`, `dust`, `burnout` (tyres), `sparks`, `embers`, and what happens once:
  `explosion`, `impact` (something heavy hits the ground). `effect_amount` 0 to 4 (0: off; what happens once does so when it leaves 0), `effect_size`, `effect_speed`, `effect_start` (seconds), `effect_color`.
  In the editor: *Add → Effect*, in films the amount and the size can be animated. At once from a script: `burst("explosion", x, y, z, size=1.5)`. The pictures come from a simulation of a gas; sun, lamps and
  the sky shine on the smoke, it throws a shadow on the ground and on itself, and fire lights what is around it. Mirrors made by rays see it as soft clouds, without its small shapes.
* A photograph as the sky (HDRI): `sky_picture("place.hdr", turn=0, power=1, ground=0, size=40, sun=True)`, or *World → Panorama (HDRI)*; in a project `sky_picture`, `sky_turn`, `sky_power`, `sky_sun`,
  `sky_ground`, `sky_ground_size`. Files `.hdr` (Radiance, as Poly Haven gives them away) up to 8192 pixels wide, or ordinary pictures twice as wide as high. It is the sky, the light on everything and what
  mirrors in paint and glass; its sun is found and throws sharp shadows. `ground` is the height at which it was taken (most: 1.6): then what lies below is a real ground, and an object with
  `shadow_catcher = True` shows nothing but the shadows of the scene on it.
* `"fog": null` in the environment of a scene, or `fog(None)`: no fog.
* Shallow water draws a net of sunlight on the ground under it (from the quality *Medium* on).
* Effects of the picture: `bloom(0.6)`, `ambient_occlusion(0.6)`, `vignette(0.3)`, `haze(density, falloff, level)` (with `far=True` also on what is kilometres away: `haze(0.00005, falloff=0.0002, far=True)` is a clear day from an aircraft), `clouds(0.5)`, `reflections(1)`,
  `smoothing("taa" | "tsr" | "msaa" | "smaa" | "fxaa" | "ssaa" | "off", sharpness=0.6, level=8)`, `film("agx" | "aces", contrast, saturation, grain)` (or in the settings of the world).
* The look of a film: `look("cinema" | "blockbuster" | "golden" | "nordic" | "faded" | "bleach" | "noir" | "night" | "vivid", strength)` colours the finished picture, also with a table
  of another program (`look("looks/mine.cube")`, 3D tables up to 128). `lens(flare, streaks, fringe, halation)`: ghosts of lamps, the long lines of anamorphic lenses, coloured edges, and the
  red light that film gets around bright things. In the editor: *World → Cinematic effects*, with *Apply cinematic preset* for all of it at once; films can change them over time.
* Smooth edges: `smoothing("taa")` gathers several frames (the best for thin things and for noise of light and rays, and what the upscalers need), `"smaa"` looks for the edges of one
  picture and keeps everything else as sharp as it was drawn, `"fxaa"` does that quickly for weak devices, `"ssaa"` draws several points for each pixel (slow, and nothing smears), `"off"` leaves
  every pixel as it is. `True` and `False` still mean `"taa"` and `"off"`. `"msaa"` keeps several points of the shapes in each pixel, but works out the light only once for each thing in it: clean edges for a part
  of the price of `"ssaa"`. What is not a shape (holes in leaves, letters, panes) is smoothed as with `"smaa"`; shadows and reflections stay those of whole pixels.
  `"tsr"` gathers frames like `"taa"`, but into a picture that is finer than the window, and brings it down at the end: the sharpest of those that gather, for more memory of the graphics card.
* How much of it: `level` is 2, 4, 8 or 16 (without it: 16 for `"taa"`, 8 for `"tsr"`, `"smaa"` and `"fxaa"`, 4 for `"msaa"` and `"ssaa"`). In the editor: *AA level*. It means something else for each way:

  | | 2x … 16x |
  |---|---|
  | `"taa"` | how many frames, each a little aside, make up the picture. Fewer: less smear behind what moves, more: calmer |
  | `"tsr"` | how many points are gathered for each pixel, in a picture that is up to twice as wide and high |
  | `"msaa"` | how many points of the shapes a pixel has. Graphics cards go up to 8, some phones to 4; 16 is 8 points in a picture 1.41 times as wide and high. What a card does not have becomes the next lower one |
  | `"ssaa"` | how many points of the whole picture are worked out for a pixel. 16 is 4 times the width and the height, at most 7680 points wide |
  | `"fxaa"`, `"smaa"` | how far along an edge its ends are searched: more makes long, nearly level edges smoother |
* Frame generation: `frame_generation("fsr" | "dlss" | "off", times=2)` shows pictures between the frames of the game. The libraries of AMD and NVIDIA work them out from two frames, their
  depth and the motion of everything in them; the 2D (letters, menus) is drawn anew on top of them, so it stays sharp. `most_frame_generation("dlss")` says how many pictures for each frame
  the graphics card can show, 0 when it does not work here: DLSS needs a GeForce RTX 40 (2) or 50 (more), and a Vexa that was built with it (`docs/DLSS.md`); FSR does 2 on most cards with
  Direct3D 12. It gives back what it does, 1 means nothing. `shown_fps()` counts the pictures in the window. In the editor: Export → *Frame generation* (Windows), so that a game has it without
  a line of script. It works in the window of a game, not in the view of the editor. The game itself does not get faster by it, and answers the hand a little later, since a frame has to wait for the
  picture before it: use it when the game already does 50 to 60 frames.
* `quality("low" | "medium" | "high" | "ultra")` lets a game with a settings menu choose; without an argument it says what was chosen.
* `upscaling("vexa" | "fsr" | "xess" | "dlss" | "gsr", size=0.67)`: the scene is drawn smaller (0.33 … 1 of the width and height) and made large again out of several frames; at the full size it only smooths (with DLSS that is DLAA), up to 2 it draws more than is shown. More points than the
  picture has are brought down first. Vexa's own works everywhere, Snapdragon GSR 2 (Qualcomm, the cheapest one, only on phones), FSR (AMD) and XeSS (Intel) on Direct3D 12 with the folder `upscalers` beside the program; what a PC does not have is done by the engine. In the editor: the list of qualities.
* 2D: `sprite("hero.png", x, y, w, h, cols=4, frame=k, flip=True)`, `area=(0.2, 0, 0.8, 1)` for a part of the picture (left, top, right, bottom), `round=16` for round corners (also of `rect`; or four numbers, from the left top corner clockwise), `image_size()`, `pixel_art()`.

* Ready surfaces that the engine paints itself, for `texture` and `normal_map`, without files: grass, rock, dirt, sand, snow, gravel, moss, bricks, planks,
  concrete, metal, tiles, fabric, bark.
* Materials of the project (World → Materials) are shared: `spawn("cube", material="Rust")`, `e.set_material("Rust")`; a change shows on every object that wears it.
* Bounced light: at High a cheap version of it works on every card (from what is on the screen); Ultra follows real rays.
* Far away a mesh is drawn with fewer triangles by itself; nothing has to be prepared.

## Terrain and water

```python
ground = terrain(size=240, height=30, seed=7, island=True, detail=257)
sea = spawn("water", 0, 0, 0, size=1400, waves=0.4, wave_length=11)
y = ground.height_at(10, 5)
```

* `terrain(size, height, seed, rough=0.4, island=False, detail=129, sea=…, grass=1, grass_height=0.45, grass_color=…, layers=["grass", "rock", "dirt", "sand"])`: the same
  number gives the same hills. `height=0` is flat ground. In the editor: Add → Terrain, with brushes that raise, lower, smooth, flatten and paint.
* `e.height_at(x, z)`, `e.normal_at(x, z)`, `ground_height(x, z, default=0)` (the highest terrain there), `water_height(x, z)` (None without water).
* While the game runs: `e.raise_ground(x, z, radius, metres)`, `e.flatten_ground(x, z, radius, height)`, `e.smooth_ground(x, z, radius)`,
  `e.paint_ground(x, z, radius, "rock")`. Collisions follow.
* `spawn("water", x, y, z, size, waves, wave_length, wave_dir, foam, clear)`; `clear` is how many metres deep one can see. Dynamic bodies float: `floats=1` lies in the water up to
  its half, `0` sinks. `e.in_water` says how much of a body is under water (0 … 1); a character swims.

Files that lie in the project folder but do not belong to the finished game are named in `"settings": {"leave_out": ["models/old.glb"]}`: an export leaves them out.

Fingers on a phone: `touches()` gives `[(x, y), …]`, `touches(ids=True)` `[(x, y, number), …]`. A finger keeps its number until it is lifted, so that a stick or a lever stays in the hand that took it, wherever the thumb slides.

## Files from the internet

A game may bring pictures, sounds and data in while it runs, for example a map that would be too large for an app. The project names the hosts, `"settings": {"internet": ["example.com"]}`; everything else is refused.

```python
if on_phone() and download_state()["here"]:
    download("https://example.com/map/3_4.jpg", "map/3_4.jpg")     # goes on in the background, four at a time
if downloaded("map/3_4.jpg"):
    sprite("map/3_4.jpg", 0, 0, 200, 200)                          # from now on it is a file of the project, stream_world() reads it too
print(download_state())       # {"here", "waiting", "done", "failed", "bytes", "error"}
download_stop()               # what waits is forgotten, what is there stays
download_buildings("https://example.com/town.zip", "map/h/town.txt", west=165000, north=780000, tile=2048)     # houses of a real place, see below
print(downloaded_text("map/h/town.txt"))                           # a text that was brought in, or None
```

`download_buildings` takes a ZIP file with CityGML of the level LoD1, as surveys give it away (in Poland GUGiK, by district), and turns it into the houses of `stream_world()`: tiles `x_z.vxb` in the folder of the mark, which is written when all of them are there. `west` and `north` are the corner of tile 0_0 in the coordinates of the survey. Districts that share a tile are put together, and the houses appear while the game runs.

Only https, no other port, only names that end in jpg, jpeg, png, webp, hdr, ogg, mp3, wav, json, txt, csv, bin or glb, at most 64 MB a file. The files lie in a folder of the game (Android: its own storage, removed with the app). An exported Android game asks for the right to use the internet only when its project names hosts.

## Physics

* Bodies: `body="dynamic"`, `"static"`, `"kinematic"` (moved by the script, pushes others) or `"character"` (walks, climbs steps, never tips over).
* Colliders: `collider="box" | "sphere" | "capsule" | "hull" | "mesh" | "none"`, `mass`, `bounce`, `friction`, `damping`, `spin_damping`,
  `upright=True` (does not tip over), `fast=True` (does not fly through thin walls).
* Pushing: `e.impulse(x, y, z)`, `e.force(…)`, `e.twist(…)`, the fields `vx vy vz` and `spin_x spin_y spin_z`, `explode(x, y, z, radius, speed)`.
* Decals: the shape `decal` puts its texture (or a soft spot of its colour) on whatever lies in its box, from above along its Y, lit like everything else: dirt, paint, signs, holes.
  `mark(hit, size=0.3, texture="hole.png")` puts one where a `raycast` met something; of more than 256 the oldest go.
* Looking: `raycast(x, y, z, dx, dy, dz, max=100, radius=0)`, `bodies_in(x, y, z, radius)`.
* Joints: `joint(a, b, kind="distance" | "fixed" | "hinge" | "ball" | "slider" | "spring", anchor=…, axis=…, limits=(low, high), motor=…, force=…, breaks=…)`, `unjoint(a, b)`.
* Cars: `e.car(wheels, …)`, then `e.drive(gas, steer, brake)`, `e.speed()`.
* Ragdolls: `e.ragdoll()` lets a figure fall, `e.get_up(fade=0.5)` brings it back to its animation. The capsules and how far the joints bend are read from the model and its
  animations. `strength=0…1` gives it muscles that pull towards the animation, `push=(x, y, z), bone="Head"` hits it somewhere; `impulse`, `force`, `explode`, joints and water
  work on it, and `e.x e.y e.z` follow where it lies.
* Events of behaviours: `on_collision_enter(other)`, `on_collision(other)`, `on_collision_exit(other)`; with `trigger=True` `on_trigger_enter`, `on_trigger_stay`, `on_trigger_exit`.

### The animator

An animator chooses the animation of a figure by itself: *Animation → States*. A state is a clip, or several clips that blend by a number (walking at speed 1.5, running at 5; their
steps stay together). Transitions lead from state to state, or from *any state*, when all their conditions are true, when a part of the clip has played, or both; the poses fade into
each other, also when one change interrupts another. The same animator can be used by many figures; it lies in the project under `animators`, the object names it in `animator`.

* Measured by themselves: `speed` (along the ground, m/s), `up` (m/s), `turn` (degrees per second), `ground` (1 on the ground).
* `e.anim_set("tired", 0.7)` sets a value of your own; `e.anim_set("jump")` with the condition `once` makes a transition happen one time.
* `e.anim_get("speed")`, `e.anim_state()` (the name of the state), `e.anim_go("Jump", fade=0.2)` without waiting for a condition, `e.animator = "Soldier"` takes another one.
* `e.play("Wave")` takes over from the animator until `e.stop_anim()`.

### Hands, heads and feet

The pose of an animation can be bent afterwards, for models with bones (`e.bones()` lists them):

* `e.reach(bone, target, weight=1, pole=None, speed=5)`: the hand (or foot) goes to a place or follows an object; the two bones above it bend. `pole` is a place
  to which the elbow or knee points. `e.reach(bone, None)` lets go. Name the last joint of the limb: the wrist, not a finger.
* `e.look_with(bone, target, weight=1, limit=75, speed=5)`: the head turns to it, up to `limit` degrees; the neck helps.
* `e.feet("left ankle", "right ankle", height=0.5)`: the feet stand on stairs, stones and slopes as they are, up to `height` above or below the origin of the
  model, and the hips go down when one foot has to. `e.feet()` turns it off.

Changes come softly. What is attached to a bone goes with it; a figure that is a ragdoll is left alone.

### Breaking

`e.shatter(pieces=12, at=None, force=3, life=0)` breaks an object into 2 to 64 solid pieces with closed faces, which fly apart and fall as bodies of their own;
it returns them as a list and removes the object. `at=(x, y, z)`: where it was hit, the pieces are smaller there (glass). `force`: how fast they fly apart, in
metres per second; `life`: after so many seconds they disappear, 0: they stay. The pieces keep colour, textures, material, speed and share of the mass. It works
for the built-in shapes and for models of up to 60000 triangles; figures with bones break as they stand at rest. Equal objects share their pieces, so the
hundredth crate costs nothing more. `scene_state()` leaves pieces out.

### Finding the way

`navigation(x, z, width, depth)` looks at the still objects (`body="static"`) and the ground of an area around `x, z` and remembers where one can
stand and walk, also on several floors above each other, up stairs and slopes. Options: `cell=0.5` (how finely it looks), `radius=0.4`, `height=1.8`,
`step=0.45` and `slope=45` of those who walk, `top=` and `bottom=` of the area. It returns the number of places; at most 1048576 cells.

```python
def start():
    navigation(0, 0, 100, 100)
    guard.walk_to(player, speed=4)            # follows an object; walk_to((x, y, z)) goes to a place

class Guard(Behaviour):
    def on_arrive(self):
        self.entity.walk_to((10, 0, 5))
```

* `e.walk_to(goal, speed=3, stop=0.3, turn=True)` is `False` when there is no way. It works for `character` and `dynamic` bodies, which then
  get a speed, and for objects without a body, which are moved. Those who walk go round each other, and look for a new way when they get stuck.
  `e.stop_walking()`, `e.is_walking()`.
* `find_path(start, goal, partly=False)` gives the corners of the way as `(x, y, z)`, `[]` when there is none; with `partly=True` the way to the
  nearest place that can be reached. `nearest_place(at, reach=4)` gives the place to stand next to a point, or `None`.
* `navigation()` without numbers takes the area of everything that stands still. `navigation_ready()` tells whether there is one.
* In the editor the button *Walkable area* above the scene shows in blue where a figure of the usual size can walk.
* *Add component → Bot (guard)* gives an object the script `bot.vx`: it walks about, sees and hears its target (a name or a tag), follows it round walls,
  strikes, flees when badly hurt and goes home. Its numbers are custom fields; what it does is changed in the script. Without it no game has a bot. The template *Night watch* is a small game made of it.
* Blueprints and blocks have the same under *Finding the way*, with the event *On arrival*.
* A door has opened, a wall has gone: `navigation_changed(x, z, radius)` looks at that part again.
* Moving bodies are not walls for it. After `load_scene()` it has to be called again.

### Flat games

`body2d()` makes a body in the units of the 2D screen (y goes down); the game draws it as it likes.

```python
def start():
    global box
    ground2d([(0, 600), (200, 600), (300, 560), (400, 600)])       # a hill
    box = body2d(100, 300, 40, 40, bounce=0.2, tag="crate")        # x, y, width, height

def draw():
    rect(box.x - 20, box.y - 20, 40, 40, "orange")

def on_touch2d(a, b):                                              # None is the ground
    if b is None:
        sfx("hit")
```

* `body2d(x, y, w, h, kind="dynamic", shape="box" | "circle" | "capsule" | "triangle", angle, bounce, friction, density, sensor, upright, fast, damping, tag)`;
  fields `x y angle vx vy spin tag alive`, methods `impulse(x, y)`, `force(x, y)`, `on_ground()`, `touching()`, `destroy()`.
* `joint2d(a, b=None, kind="hinge" | "distance" | "weld" | "slider", x, y, length, stiffness, motor, force, limits)`; without `b` it is joined to the background.
* `raycast2d(x, y, x2, y2)`, `gravity2d(x, y)`, `clear2d()`.
* Games seen from above: `navigation2d(x, y, width, height, cell=16, radius=12)` looks once where one can go (static bodies and lines of `ground2d` are in the way),
  `find_path2d(x, y, x2, y2, partly=False)` gives the corners of the way round them as `[(x, y), …]`, or `[]`.

## Sound

* Sound from files: `play_sound("boom.ogg", volume=1, loop=False, pitch=1)`, `e.play_sound(...)` (3D), `play_music("music.mp3")`,
  `stop_sound(id)`, `volume(0.8)`; in the editor the component Sound.

* `id = play_sound("engine.ogg", loop=True)`, then `change_sound(id, volume=0.6, pitch=1.2, pan=0, muffle=0)` while it plays. `muffle` (0 to 1, also of `play_sound`) takes the high notes away: a sound behind a wall, inside a cabin or far off.
  Up to 64 sounds play at once; the oldest short one makes room, loops stay. When all of them together get too loud, a limiter turns them down for a moment instead of cutting the waves off.

## Screens, dials and boards in the scene

`canvas("radar", 512, 512)` sends the 2D functions (`rect`, `circle`, `line`, `poly`, `text`, …) that follow onto a picture instead of the screen; `canvas()` goes back.
`width()` and `height()` are then those of the picture. Anything in the scene shows it: `e.texture = "canvas:radar"`; with `e.emissive = 1` it shines like a real screen.
What is not drawn in a frame stays as it was, so several displays can take turns. At most 64 canvases of up to 2048 × 2048.

`ground_look("grass.jpg", size=3)`: a photograph (or scan) of the ground from a step away, `size` metres wide. It lies on all models with the field `ground` when one comes near.

## A country full of woods and villages

`cover("land.png", x, z, 128, {1: ["wood_a.glb", "wood_b.glb"], 2: "village.glb"}, {1: "wood_far.glb"}, heights=[0], detail=1000, reach=6000)` fills a whole country: one pixel of
the picture (lossless, grey) is one tile of the ground, here 128 m wide; `x`, `z` is its north-west corner in the big world (`world_origin`). The models are as wide as a tile and stand on its middle.

* Bits 0–2 of a pixel say what stands there (0: nothing), bits 3–4 how often it is turned by 90°, bits 5–7 which one of `heights` the ground has.
* Closer than `detail` metres the first models are drawn, up to `reach` the second ones; a kind without a far model ends at `detail`. `shadow=False` leaves the shadows out.
* Nothing of this is an object of the scene, so a million tiles cost nothing until the camera comes near. `cover(None)` takes all of it away.
* `cover_glow(strength)`: how brightly the glowing parts of these models shine, for lit windows at night.

### A country that is larger than the memory

`stream_world("land", y=0, reach=60000, houses=6000, walls="facade.jpg", windows="lit.jpg", wall_size=12, woods=False, keep_out=[], light=1, color="#fff3dc")` shows a folder of small files as one ground, with
the houses that stand on it. They are read beside the game, the nearest first; a coarse picture is shown until the finer ones over it are ready, and what the camera has left is given back.
A game with a hundred gigabytes of ground needs a few hundred megabytes of memory. It says `False` when there is no such folder, so a game can do without it; `stream_world(None)` ends it.

| File | What is in it |
|---|---|
| `land/map.json` | `{"x": 0, "z": 0, "width": 200000, "height": 100000, "tile": 2048, "levels": 5, "points": 1024, "border": 16}`: the north-west corner, the size in metres, metres of one of the finest pictures, how many sizes there are, points of a picture along its side, and how many of them are a border that also shows a little of its neighbours. `"blank": 255`: white parts lie outside of the country and show nothing |
| `land/g0/12_34.jpg` | the finest picture of column 12 from the west and row 34 from the north; `g1` has pictures of twice the width and height, `g2` of four times … Any may be missing: then the coarser one is seen |
| `land/h/12_34.vxb` | houses on the ground of `g0/12_34`: `VXB1`, their number as uint32, then for each uint8 corners, uint8 roof (0 flat, 1 pitched), uint16 height in decimetres, and two uint16 for each corner: decimetres to the east and to the south of the corner of the tile. All little-endian |

* `towers` and `tower_windows`: other walls for what is higher than 42 metres, for example glass. `light`: how bright the pictures are shown.
* `lamps=True`: at night lamps shine along the streets, found in the pictures themselves; their strength is `cover_glow()`.
* `houses`: how far they are seen (beyond a third of it only the large ones, and rays do not see them); roofs look as the picture shows them from above. `windows` glows by `cover_glow()`.
* `woods=True`: dark green places of the pictures are woods for `cover()` (its kind 1), and nothing else of `cover()` stands where there are pictures.
* `keep_out=[[x, z, half], …]`: squares in which something better stands: no houses of the folder there.
* `detail`: 2 loads finer pictures from twice the distance. `wait=True`: every picture of a film waits until all is there.
* `stream_state()` → `{"ready": 72, "waiting": 3, "memory": 89.5}`: tiles, tiles that are still read, megabytes.

A ground model with `ground` above 8 (a photograph from space, metres per pixel) gets fields, tracks and rows of crops between its pixels, and its night picture becomes street lamps.

`stream_map(x, y, w, h, at_x, at_z, metres)` draws the same pictures as a map in `draw()` or on a `canvas`, north above: `at_x, at_z` lies in the middle, `metres` is how wide the map is. It answers `False` when no country is there.

The folder of a country is not packed when a game is exported, and the editor does not list its files: put it beside the finished program.

Finer pictures come in softly over the coarse ones, houses rise, and what stands far away thins out instead of jumping; finer tiles are read before the camera needs them. The models of `cover()` go from one version to the other in the same way.

## Mouse, gamepad, flight stick

* `mouse()`: `x y` in the units of the screen, `dx dy` since the last frame, `wheel`, `left right middle`.
* `mouse_lock(True)`: the pointer is hidden and held, `mouse()` gives `dx dy` without an end. In the editor Esc lets it go.
* `stick()`: `x y` (left stick), `rx ry`, `lt rt` (0 to 1), `raw` (every axis as the driver counts it, for flight sticks with a throttle); `None` when nothing is plugged in. Buttons are keys: `pressed("pad_a")`, of a flight stick `pressed("stick_1")`.
* `camera(x, y, z, tx, ty, tz, fov=60, up=(0, 1, 0))`: `up` leans the camera.
* `preload("a.glb", "b.png")` (or a list) reads models and pictures beside the game; `done, total = loading()` says how far it is. After that `spawn("a.glb")` finds them ready and the game does not stop.
* `world_origin(x, z)`: for worlds of hundreds of kilometres. Places far from zero are not exact on a graphics card, so such a game keeps its camera near zero and moves everything else; this tells the clouds, the smoke, the streamed ground and the shadows where zero lies now. In a fast vehicle set it to the place of the vehicle in every frame: then the cockpit stands still in the scene, and anti-aliasing, upscaling and the light of rooms can gather many frames of it.

## Scenes and prefabs

* `load_scene("level2")`, `scene_name()`; a prefab of an object and its children: Edit → Create prefab from selection, in a script `spawn_prefab("Enemy", x, y, z)`.

## Library

*Window → Library*: photographed materials, models and skies (CC0, polyhaven.com). A click applies a material to the selection, puts a model into the scene or takes a sky for the world; items can be dragged into
the scene too. What is used is copied into the project (`library/<id>`). The files are not in the repository and not in the installers: `get_assets.bat` / `get_assets.sh` or the button in the panel fetches all of
them, otherwise each one comes when it is used. A new item: `python3 tools/library.py add material wood some_id`.

## Plugins

The engine itself has what every game needs. The rest are plugins, which every project adds for itself: *Window → Plugins*. A plugin is **copied into the project**, so its scripts can be changed, it goes
along when the project moves, and the exported game needs nothing else. Its components are in *Add component* and in the menu *Object*.

| With the engine | |
|---|---|
| `controllers`, `cameras` | first and third person; following, orbiting and fixed cameras that fade into each other, shaking |
| `health`, `inventory`, `dialogue`, `spawner` | health and weapons, a bag with crafting, conversations and quests, waves of enemies |
| `interact` | doors, lifts, switches, plates, checkpoints, danger |
| `behaviour-trees` | decisions of characters |
| `ui`, `localization` | buttons, sliders and menus for mouse, touch, keys and gamepad; games in several languages |
| `weather` | time of day and weather |

*Online catalogue* asks GitHub, and only when it is pressed; every file is compared with the SHA-256 in the catalogue. Of the materials of a plugin only those that the game uses are loaded and exported.
Scripts of plugins run in the sandbox of all game scripts. A newer version replaces the old one; scripts that you have changed are kept in `plugins/<id>/changed`.

**A plugin of your own** is a folder, or a ZIP of it called `.vxplugin`:

```
plugin.json     {"id": "lanterns", "name": "Lanterns", "version": "1.0", "author": "…", "license": "MIT", "category": "world", "about": "…",
                 "requires": ["interact"], "scripts": ["lanterns.vx"],
                 "components": [{"name": "Lantern", "class": "Lantern", "about": "…", "set": {"light": "point", "model": "@/models/lantern.glb"}, "props": {"near": 5}}]}
scripts/        the files of "scripts"; not main.vx. All scripts of a game share their names, so use every_frame() and on() and few global names
models/ textures/ sounds/ …     "@/models/lantern.glb" is a file of the plugin
library.json    {"materials": {…}, "prefabs": {…}, "animators": {…}}, in the form of a project
LICENSE.txt     goes along into the exported game
```

`vxengine --plugin check folder`, `--plugin pack folder lanterns.vxplugin`, `--plugin add game.vxp lanterns.vxplugin` (or an id; with `--online` at the end also from the catalogue), `--plugin remove game.vxp lanterns`, `--plugin list [--online]`.
Categories: gameplay, player, camera, ai, level, world, interface, materials, tools. For the catalogue: put the folder into `plugins/`, run `python3 tools/plugins.py` and send a pull request.

## Blueprints and blocks

Two ways to make a game without writing code, both in the tab Graphs. *Blueprints* are nodes joined by wires, as in Unreal; *blocks* snap together, as in
Scratch. 122 nodes: events, movement, physics, sound, looks, 2D, variables, lists, maths, functions of your own, and waiting in the middle of a chain. While the
game runs, the wires that are used light up. Either compiles to an ordinary behaviour, the class `Graph_<Name>`, whose VX code can be read in the
editor; blocks can be turned into a blueprint. The format is `project.graphs[name]`, described in `src/app/visual.h`.

## Films

A project is a *game* or a *film* (`"kind": "game"` or `"film"` in the file), and only that half of the editor is loaded. A project from before is asked for it when it is opened; *File → Convert to film / Convert to game* changes it, and nothing is taken out of the file. A film has a timeline of its own:

- **Cameras** with position, turn, field of view, focus and blur of the lens; one can look at an object. The view of the stage stays free; what the camera sees is a small picture in its corner, and + there puts the camera where the view is. **Cuts** choose the camera, hard or as a travel from one to the next.
- **Keys** for objects (position, colour, light, …), cameras and the world. With the red dot on, whatever you move gets a key. The way to the next key: even, slow, jumping, bouncing …, or a curve you pull.
- **Clips** (animations of a model that blend into each other), **sounds**, **titles**, a **curtain** for fades. *Record physics* turns falling and rolling things into keys.
- **Render video**: MP4 with H.264, H.265 or AV1 (by the encoder of the card on Windows; else through ffmpeg), GIF, AVI, PNG pictures with a WAV; with ffmpeg on the PC or `ffmpeg.exe` beside the program also ProRes (.mov), VP9 (.webm) and FFV1 (.mkv). Frames in which nothing moves are made of fewer pictures. A frame is put together from 1–256 pictures inside of its shutter time: smooth edges, real motion blur and blur of the lens. Nothing is taken from other frames, so nothing smears.
- **Render mode**: *Classic* is the way above, like Cycles or the Movie Render Queue. *Real-time* draws as a running game does (temporal anti-aliasing, motion blur from the shutter angle, rays with their smoothing), every frame from the one before: many times faster. *Cinematic* gives it what a game has no time for: one and a half times the points along a side, two steps for a frame, rays for every pixel, eight to the sun, the shadow maps and shapes of the classic way; *as in the game* is exactly the picture of the viewport. At the beginning and behind a cut the light settles before a frame is kept. `--render classic|realtime|preview`, `render` of the MCP tool `film_video`.
- H.264, H.265 and AV1 are made by the graphics card (NVIDIA, AMD or Intel) when it has an encoder for them, otherwise by the processor. The line at the end of the export says which it was.
- **From Blender**: *New project → Film or animation → Blender animation*, a `.blend` file dropped on the list of projects, *File → Import Blender animation* in an open project, or `vxengine --animation scene.blend film.vxp`. The scene becomes one model with one animation; cameras (movement, lens, depth of field), cuts from markers, lamps, sun, background, length, frame rate and size come along. With Blender installed it works everything out, constraints, drivers and simulations of objects included; without it the file is read here, with the limits of the table above. When the `.blend` is saved again, the model follows and what was changed in the film stays.
- Without a window: `vxengine --film game.vxp "Film 1" out.mp4 [--size 1920x1080] [--samples 32] [--fps 30] [--codec h265] [--from s] [--to s] [--bitrate Mbit/s] [--key-frames s] [--sound-bitrate kbit/s] [--bits 10] [--encoding fast|normal|slow]`.
- **Rate control** (MP4): a constant quality, a bitrate or the size the file may have. Key frame interval, colour depth (8 or 10 bit for H.265 and AV1), encoding speed of the processor and the bitrate of the sound have their own rows.
- A frame is ready when more pictures change nothing one can see (measured on the card), so that `samples` is the most it takes. `--effort draft|fast|good|best|all` says how sure that has to be; `all` makes every picture.
- Once a part of the frame is quiet it is left alone, and only the parts that still change are worked out further, in squares of 16 pixels. So `samples` may be high: sky and even walls do not pay for it.
- `--gentle` (in the window: *Reduce load*) rests between the pictures: a quieter computer, about 60 % more time.
- A frame in which nothing at all is different from the one before is not made again. Clouds, rain, water, grass in the wind and moving things are differences.
- Before a long film (200 frames and more) a few frames from all over it are made and thrown away, only to measure them: the remaining time takes expensive scenes into account from the start.
- `.png` and `.jpg` write a picture for every frame. A long `.mp4` (more than 120 frames) is written in short parts, in the folder `name.parts` beside it; at the end they are put together without encoding anything again. When either is stopped or the computer breaks off, `--resume` (in the window: "Resume the interrupted render") goes on, as long as neither the project nor the choices have changed. `.wav` is only the sound.
- `--megabytes 50` makes a file of about that size. Several videos can wait in a list, and the computer can turn itself off afterwards.
- In games: `play_film(name, loop=False, start=0, camera=True)`, `stop_film()`, `film_time()`, `film_playing()`, and the hook `on_film_end(name)`.

Keys: Space plays, arrows go by a frame (Shift: ten), Ctrl+arrows from key to key, Home and End, K makes a key.

## Finished games

A game opens as one piece (PC): its picture, icon and name while it loads, then beside them the sign "made with Vexa" (the export can leave it out, a key or a click skips it), and with NVIDIA DLSS the names that
its licence asks for, while the picture of the game goes from coarse to sharp. The picture is the one of the project, which the editor takes when it saves, or another one that is chosen in the export (*Opening picture*), as the icon is. Exported Android games open the same way.

File → Export makes one file for Windows (`.exe`), Linux or Android (`.apk`), from any of these systems, with the name, icon and version of the game and without the editor.
The same from the command line: `vxengine --export windows|linux|android project.vxp [file]`. The key that signs the apps is made on the computer at the first export and stays
in the settings folder; keep a copy of it, because Android takes an update only with the same key.

The dialog shows where the file goes (*Destination*). *Raise the version with every export* counts the version and the build number up after each one that went well. Models that are the same in every byte are packed once. The hub shows copies of a project as one card; the others are in its menu under *Other copies*, and folders that begin with `_` or `.` are not listed.

On a phone the pictures of a game lie on the card in blocks (ASTC, a quarter of the room), and what the card does not hold is kept in files instead of the memory. A game
writes `log.txt` into `Android/data/<package>/files`: the graphics chip, how much memory it holds, how long a frame takes, errors. When a start did not come to an end (the
system closed the game, or the driver fell), the next one uses smaller pictures and simpler light, until the game has run for eight seconds.

A small game for a PC is one file. From 100 MB on (or when "Game folder" is chosen) it is a folder:

```
My Game.exe                    the player with the icon of the game
CREDITS.txt, LICENSE.txt …     such files of the project
Content/manifest.json          title, version, and every pack with its size and the fingerprint of what is in it
Content/game.vxpak             scenes, scripts and settings
Content/models_000.vxpak       meshes and animations
Content/textures_000.vxpak     pictures, also those that were inside of models
Content/sounds_000.vxpak
Engine/LICENCES.txt            licences of the engine and its parts
Engine/Upscalers/              FSR, XeSS, DLSS, when they were chosen
```

What several files have in common, such as a texture that ten models carry, lies there once. A pack holds at most 512 MB. When a game is exported again, packs in which nothing
has changed stay as they are: a new version of a game is only the packs that are new, usually `game.vxpak`. The game checks its packs when it starts and names the one that is missing
or was cut short. The folder is copied as a whole. A `.vxpak` is a ZIP; its pieces are named by the SHA-256 of what is in them.

"Maximum texture size" makes larger pictures smaller in the finished game, also those inside of `.glb` files; the project is not changed. On Android it is 2048 unless another size is chosen.

## Portable version

`Vexa-portable-x64.zip` needs no installation: unpack it anywhere, also on a USB stick. The file `portable.txt` beside the program makes it keep projects, settings and the key in
its own folder; delete that file and it behaves as an installed one.

## Android

`platform/android/build_apk.sh` makes the app: the editor in a layout for fingers (the scene fills the screen; menu, hierarchy, inspector, scripts, blueprints
and blocks slide in), with the example projects, the renderer on Vulkan and PhysX. One finger turns the view, two move it and zoom, a long press is the right
button. Files come in and out through the chooser of the system; the app asks for no permissions. It needs Android 8 and Vulkan 1.1. CI builds it
(artifact `vxengine-android`) and runs it in an emulator (`tests/engine/android.sh`).

VirtualExchange uses the library `libvxengine.so` through `platform/android/vxe_jni.cpp`: `vkAttach`, `vkFrame`, `vkDetach` draw with the new renderer on a
Surface; `surfaceCreated` and `frame` with the old one, for phones without Vulkan 1.1.

## Building it yourself

Windows: `build.bat` (Visual Studio 2022 or 2026 with C++; internet at the first build). The program is `out\VXEngine\vxengine.exe`.
Linux: `./build_pc.sh`. The same program is in the artifact `VXEngine-Windows` of GitHub Actions.

A change of a shader needs `python3 tools/build_shaders.py` (dxc from the Vulkan SDK; on Windows Direct3D 11 needs nothing more, elsewhere fxc.cpp runs in Wine; the result is in the repository, so nobody else needs them).

## Tests

| What | How |
|---|---|
| Pictures of a game on any API | `shot game.vx out 60 1280 720 60 vulkan 3` (API `vulkan`, `d3d12`, `d3d11` or `none`; quality 0…3); `VXE_GPU_DEBUG=1` turns on the checks of the driver |
| Physics, flat physics | `shot tests/engine/physics.vx - 300 0 0 0 none`, `shot tests/engine/flat.vx - 400 0 0 0 none` |
| Functions of the engine called with nonsense | `shot tests/engine/fuzz_api.vx - 600 720 1280 0 none 0 fuzz`, best in a build with ASan and UBSan |
| Every node of blueprints and blocks | `python3 tests/engine/graphs.py path/to/vxengine` |
| The app | `tests/engine/android.sh app.apk` with an emulator or a phone on `adb` |
