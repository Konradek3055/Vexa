# The editor

One editor for PC and phone. It opens projects (`.vxp`), scripts (`.vx`) and Blender files (`.blend`).

**Contents:** [Windows](#windows) · [Scene](#scene) · [Several objects](#several-objects) · [Importing](#importing) · [Running a game](#running-a-game) · [Blueprints and blocks](#blueprints-and-blocks) · [Library](#library) · [Plugins](#plugins) ·
[Shortcuts](#shortcuts) · [Settings](#settings) · [Languages](#languages) · [On a phone](#on-a-phone) · [Command line](#command-line)

## Windows

| Where | Window | What it is for |
|---|---|---|
| Left | *Hierarchy* | All objects of the scene. Drag one onto another to attach it; **+** adds a new one |
| Middle | *Scene*, *Game* | The scene from any side; the picture of the game's camera |
| | *Scripts*, *Graphs* | The code editor with suggestions; blueprints and blocks |
| Right | *Inspector* | Everything about the selected object: place, look, light, body, behaviours with their fields. *Add component* adds more |
| | *World* | Sky, sun, fog, weather, picture, anti-aliasing, materials of the project |
| Bottom | *Project*, *Library*, *Console*, *Animation* | Files, free materials and models, messages and errors, states of an [animator](physics.md#the-animator) |

`Ctrl+K` finds everything: actions, settings, files, objects of every scene, functions, classes and lines of scripts. *Window → Reset window layout* puts everything back in its place. The small sun above the scene sets
the time of the day and the weather.

A project is a *game* or a *film*, and only that half of the editor is loaded. *File → Convert to film* and *Convert to game* change it; nothing is removed from the file.

## Scene

| Action | |
|---|---|
| Right mouse button and move | look around; with `W A S D` and `Q E` fly, Shift is faster, the wheel changes the speed |
| Alt and left mouse button, middle button, wheel | orbit, pan, zoom |
| `F` | shows the selected object |
| `Ctrl+1` … `Ctrl+9`, `1` … `9` | remembers a view, goes back to it |
| `W` `E` `R` `T` | move, rotate, scale, all handles at once |
| Ctrl while dragging | snaps to the grid (or stops snapping) |
| Alt while dragging | drags a copy |
| Shift and the middle of the arrows | slides the object over whatever is under the pointer |

The rings rotate about their axis and show the angle, the white one rotates about the view. The ball of axes in the corner turns the view.

*Edit → Validate scene* finds missing files and scripts, objects inside of each other, things that will fall for ever, and films that move what is gone.

## Several objects

- Shift or Ctrl and a click, a frame drawn in an empty place, or `Ctrl+A`. They move, rotate and scale together, and a change in the Inspector applies to all of them.
- `Ctrl+C`, `Ctrl+X` and `Ctrl+V` also work between scenes and projects; materials come along.
- `Ctrl+G` makes a group, `Ctrl+Shift+G` takes it apart, `End` puts things on the ground, `L` locks them (clicks go through), `H` hides them.
- *Edit → Arrange objects* (`Alt+A`): align, equal gaps, copies in a row, a grid, a circle or mirrored, copies scattered on the ground or painted with a brush, one look for all, names for many.

## Importing

Drag files onto the window, or use *File → Import asset*. Models, pictures, sounds, scripts, Blender files and packages of Unity are read: [Models and materials](models.md#importing-models).

Drag a file from the *Project* window onto the scene: a model becomes an object, a picture the texture of the object under the pointer, a sound its 3D sound, a script its behaviour, a prefab a copy.

A **prefab** is an object with its children that is kept as a template: *Edit → Create prefab from selection*. In scripts: `spawn_prefab("Enemy", x, y, z)`.

## Running a game

`Ctrl+P` starts and stops the game. *Pause* and *Step* go on frame by frame. While it runs, Hierarchy and Inspector show the live objects; changes made then are gone after *Stop*. Errors in scripts appear in the Console
with file and line; a click opens the place.

## Blueprints and blocks

Two ways to make a game without writing code, both in the tab *Graphs*:

- **Blueprints** are nodes joined by wires.
- **Blocks** snap into each other.

Both have more than 120 nodes: events, movement, physics, sound, looks, 2D, variables, lists, maths, finding the way, functions of your own, and waiting in the middle of a chain. While the game runs, the wires that are used
light up. Each graph becomes an ordinary behaviour, `Graph_<Name>`, whose VX code can be read in the editor; blocks can be turned into a blueprint.

## Library

*Window → Library* has photographed materials, models and skies (CC0, from Poly Haven). A click applies a material to the selection, puts a model into the scene or takes a sky for the world. What is used is copied into the
project. The files are fetched when they are needed, or in packs at the first start and in *Settings → Asset library*, or all at once with the button in the window, `get_assets.bat` (Windows) or `./get_assets.sh all` (Linux).

## Plugins

The engine has what every game needs; the rest are plugins that a project adds for itself: *Window → Plugins*. A plugin is **copied into the project**. Its scripts can be changed, it moves with the project, and the finished
game needs nothing else. Its components appear in *Add component* and in the menu *Object*.

| Comes with the engine | |
|---|---|
| `controllers`, `cameras` | first and third person; following, orbiting and fixed cameras that fade into each other, shaking |
| `health`, `inventory`, `dialogue`, `spawner` | health and weapons, a bag with crafting, conversations and quests, waves of enemies |
| `interact` | doors, lifts, switches, plates, checkpoints, danger |
| `behaviour-trees` | decisions of characters |
| `ui`, `localization` | buttons, sliders and menus for mouse, touch, keys and gamepad; games in several languages |
| `weather` | time of day and weather |

*Online catalogue* asks GitHub, only when it is pressed, and compares every file with its SHA-256. Scripts of plugins run in the same sandbox as all scripts of a game. When a plugin is updated, scripts that you have changed are kept in
`plugins/<id>/changed`.

### A plugin of your own

A folder, or a ZIP of it with the ending `.vxplugin`:

```
plugin.json       {"id": "lanterns", "name": "Lanterns", "version": "1.0", "author": "…", "license": "MIT", "category": "world", "about": "…",
                   "requires": ["interact"], "scripts": ["lanterns.vx"],
                   "components": [{"name": "Lantern", "class": "Lantern", "about": "…", "set": {"light": "point", "model": "@/models/lantern.glb"}, "props": {"near": 5}}]}
scripts/          the files of "scripts", but no main.vx
models/ …         "@/models/lantern.glb" is a file of the plugin
library.json      {"materials": {…}, "prefabs": {…}, "animators": {…}}, in the form of a project
LICENSE.txt       goes along into the exported game
```

All scripts of a game share their global names, so use few of them, and `every_frame()`, `every_draw()` and `on()` instead of `update()` and `draw()`.

| Command | |
|---|---|
| `vxengine --plugin check folder` | looks for mistakes |
| `vxengine --plugin pack folder lanterns.vxplugin` | makes one file |
| `vxengine --plugin add game.vxp lanterns.vxplugin` | adds a file, a folder or an id; `--online` also asks the catalogue |
| `vxengine --plugin remove game.vxp lanterns`, `--plugin list [--online]` | removes; lists |

Categories: gameplay, player, camera, ai, level, world, interface, materials, tools. For the catalogue put the folder into `plugins/`, run `python3 tools/plugins.py` and send a pull request.

## Shortcuts

| | |
|---|---|
| `Ctrl+N` `Ctrl+O` `Ctrl+S` | new project, open, save |
| `Ctrl+Z` `Ctrl+Y` | undo, redo |
| `Ctrl+K` | search everywhere |
| `Ctrl+P` or `F5` | run or stop the game |
| `F12` | save a picture of the scene |
| `Ctrl+D` `F2` `Delete` | duplicate, rename, delete |
| `Ctrl+Space` | suggestions in the code editor |
| Numpad `1` `3` `7` | front, side, top view |
| `Ctrl+,` | settings |

Every one can be changed: *Settings → Keyboard and mouse*.

## Settings

*Edit → Settings* has the language, the size and colour of the interface, automatic copies, quality, upscaler, limits of the frame rate, mouse, snapping, code editor, shortcuts, updates, Blender and AI programs.

They are kept in `vxengine_settings.json` in the folder of the user (Windows: `%APPDATA%\VX Engine`), so that a new version keeps them. The portable version (`Vexa-portable-x64.zip`, with the file `portable.txt` beside the program)
keeps everything in its own folder.

While something is not saved, a copy of the project goes to `.vx/<project>.autosave.vxp` every few minutes. If the program ended badly, the editor offers it at the next start.

## Languages

The interface speaks English, German, Spanish, French, Polish and Ukrainian. A new language needs no code: `python3 tools/strings.py --todo it` prints the texts to translate; the finished file goes into `assets/vx/lang` and
appears in the list. A variant of a language has `"base": "pl"` and only the texts that differ.

## On a phone

The Android app is the same editor with a layout for fingers: the scene fills the screen, Hierarchy, Inspector, World and Arrange share one sheet, the menu is a sheet of tiles. One finger rotates the view, two fingers move and zoom, a long
press is the right mouse button. The app needs Android 8 and Vulkan 1.1 and asks for no permissions. A scene that does not change is not drawn again, so the phone stays cool.

`vxengine --phone` shows this layout on a PC.

## Command line

| Command | |
|---|---|
| `vxengine [project.vxp]` | the editor |
| `vxengine --play project.vxp` | a game in a window |
| `vxengine --test project.vxp --frames 300 --shot test.png --keys right,space` | a game without a window, with keys held, and a picture at the end |
| `vxengine --export windows\|linux\|android project.vxp [file]` | [finished games](exporting.md) |
| `vxengine --film project.vxp "Film 1" out.mp4` | [films](films.md#rendering-without-a-window) |
| `vxengine --animation scene.blend film.vxp` | a Blender animation becomes a film |
| `vxengine --mcp [folder]`, `vxengine --api [project.vxp]` | [for AI programs](../MCP.md) |
| `--d3d12` `--d3d11` `--vulkan` | which graphics interface to use. By itself: Direct3D 12, then Vulkan, then Direct3D 11 on Windows, Vulkan elsewhere |
