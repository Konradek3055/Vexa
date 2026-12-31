# Scripting

Scripts of games are written in [VX](../language/guide.md) and run in its sandbox: no files, no network, no access to the system, and limits for instructions and memory. Games of strangers are safe to start.
The parts of the standard library that need no rights are there: `math`, `random`, `json`, `re`, `dataclasses`, `itertools`, `collections`, `asyncio` and [many more](../language/library.md#in-every-profile).

Every function is listed in the [script reference](reference.md).

**Contents:** [How scripts start](#how-scripts-start) · [Behaviours](#behaviours) · [Events and messages](#events-and-messages) · [Timers and tweens](#timers-and-tweens) · [Input](#input) · [Drawing in 2D](#drawing-in-2d) ·
[Screens inside of the scene](#screens-inside-of-the-scene) · [Sound](#sound) · [Scenes](#scenes) · [Saved games](#saved-games) · [Pause, full screen, quitting](#pause-full-screen-quitting) · [Speed](#speed)

## How scripts start

All `.vx` files of a project share their global names. When a game starts:

1. every script except `main.vx` is run, which defines classes and functions;
2. the objects of the start scene are made, with their behaviours;
3. `main.vx` is run;
4. its function `start()` is called, and from then on `update(dt)` and `draw()` in every frame.

`main.vx` is optional: a game can consist of behaviours alone.

## Behaviours

A behaviour is a class for an object. The Inspector shows its class fields, and every object can have values of its own.

<!-- game -->
```python
class Patrol(Behaviour):
    distance = 4                         # fields: can be changed in the Inspector
    speed = 2

    def start(self):
        self.home = self.entity.x
        self.direction = 1

    def update(self, dt):
        e = self.entity
        e.x += self.direction * self.speed * dt
        if abs(e.x - self.home) > self.distance:
            self.direction = -self.direction
            e.x = self.home + self.distance * (1 if e.x > self.home else -1)

def start():
    camera(0, 5, 12, 0, 0, 0)
    for i in range(3):
        guard = spawn("capsule", i * 3 - 3, 1, 0, color="blue")
        guard.add(Patrol())
        guard.behaviour("Patrol").speed = 1 + i
```

- An object may have several behaviours. In the file of a project they stand in one line: `"script": "Health, Inventory"`.
- `self.entity` is the object. `e.behaviour("Health")` gives another behaviour of the same object, or `None`.
- Objects can have fields of your own: `e.health = 100`.

## Events and messages

Physics calls methods of behaviours by their name:

```python
class Coin(Behaviour):
    def on_trigger_enter(self, other):          # the object needs trigger=True
        if other.tag == "player":
            broadcast("coin", self.entity)
            self.entity.destroy()
```

`broadcast(name, value)` calls `on_message(name, value)` of every behaviour and of `main.vx`. For anything else use the events of the language: `@on("name")` and `send("name", value)`.

All hooks are listed in the [reference](reference.md#hooks).

## Timers and tweens

<!-- game -->
```python
def start():
    global door
    door = spawn("cube", 0, 1, 0, size=(1, 2, 0.1))
    after(0.2, open_door)                       # once
    blink = every(0.1, lambda: setattr(door, "emissive", 1 - door.emissive))
    after(0.5, lambda: cancel(blink))

def open_door():
    tween(door, "ry", 90, duration=0.4, ease="bounce", done=lambda: sfx("bump"))
```

`ease` is `smooth`, `linear`, `in`, `out`, `bounce` or `elastic`. For values that follow a moving goal use [`motion.Smooth`](../language/library.md#motion).

## Input

| Function | For |
|---|---|
| `pad()` | the simplest: arrow keys, `W A S D`, gamepad and the stick on the screen of a phone in one. `use_pad(True)` shows that stick |
| `key("space")`, `pressed("e")`, `released("e")` | single keys; `pressed` only in the frame in which it goes down |
| `mouse()`, `mouse_lock(True)` | pointer, wheel, buttons; a held pointer for looking around |
| `stick()` | gamepads and flight sticks with all their axes. Buttons are keys: `pressed("pad_a")`, `pressed("stick_1")` |
| `taps()`, `touches(ids=True)` | fingers. A finger keeps its number until it is lifted, so a lever stays in the hand that took it |

Looking around with the mouse and walking with the keys:

<!-- game -->
```python
from math import sin, cos, radians

turn, tilt = 0.0, 0.0

def start():
    global me
    spawn("plane", 0, 0, 0, size=100, color="sand")
    me = spawn("capsule", 0, 1, 0, body="character", visible=False)
    mouse_lock(True)

def update(dt):
    global turn, tilt
    m, p = mouse(), pad()
    turn -= m["dx"] * 0.3
    tilt = clamp(tilt - m["dy"] * 0.3, -85, 85)
    a, b = radians(turn), radians(tilt)
    ahead, side = (sin(a), -cos(a)), (cos(a), sin(a))
    me.vx = (ahead[0] * -p["y"] + side[0] * p["x"]) * 5
    me.vz = (ahead[1] * -p["y"] + side[1] * p["x"]) * 5
    camera(me.x, me.y + 0.7, me.z, me.x + sin(a) * cos(b), me.y + 0.7 + sin(b), me.z - cos(a) * cos(b), fov=70)
```

The plugin `controllers` has finished first and third person controls.

## Drawing in 2D

`draw()` is called after everything else and draws over the scene. `screen(360)` sets how many units the screen is wide; all sizes are in these units, so a game looks the same on every display. `y` points down.

```python
def start():
    screen(640)

def draw():
    rect(20, 20, 200, 24, "#00000080", round=12)
    rect(22, 22, 196 * health / 100, 20, "red", round=10)
    text(f"{score}", width() - 20, 18, 28, "gold", align="right")
    sprite("hero.png", 100, 200, 64, 64, cols=8, frame=int(time() * 12))
```

- `poly(points, color)` fills any polygon, also hollow ones and stars.
- `sprite()` draws a picture, a frame of a sheet (`cols`, `rows`, `frame`), a part of it (`area`), flipped, rotated or with round corners. `pixel_art("hero.png")` keeps hard pixels.
- `label("score", f"Score {n}")` shows a text until it is changed and needs no `draw()`.
- `from turtle import *` brings the turtles of Python onto the screen.

Flat games with physics: [Physics in 2D](physics.md#flat-physics).

## Screens inside of the scene

`canvas("radar", 512, 512)` sends the 2D functions that follow onto a picture instead of the screen; `canvas()` goes back. Objects wear that picture as a texture:

<!-- game -->
```python
def start():
    global monitor
    camera(0, 1, 2, 0, 1, 0)
    monitor = spawn("cube", 0, 1, 0, size=(1.6, 0.9, 0.05), emissive=1)
    monitor.texture = "canvas:monitor"

def draw():
    canvas("monitor", 640, 360)
    rect(0, 0, width(), height(), "#04121c")
    text(f"{time():.1f} s", width() / 2, 140, 60, "lime", align="center")
    canvas()
```

What is not drawn again stays as it was, so several displays can take turns. A game can have 64 canvases of up to 2048 × 2048.

## Sound

```python
play_music("music/theme.ogg", volume=0.5)
sfx("coin")                                          # ready effects, no file needed

engine = play_sound("engine.ogg", loop=True)         # keeps its number …
change_sound(engine, volume=0.6, pitch=1.3)          # … so that it can be changed while it plays

lamp.play_sound("hum.ogg", loop=True, range=8)       # at the place of an object, in 3D
```

`.ogg`, `.mp3`, `.wav` and `.flac` are read. `muffle` from 0 to 1 takes the high notes away, for sounds behind a wall. Up to 64 sounds play at once; when there are more, the oldest short one ends and loops stay. When everything
together gets too loud, a limiter turns it down for a moment.

## Scenes

`load_scene("level 2")` opens another scene after the current frame. Objects, bodies, joints, timers of objects and labels of the old scene disappear; global names of the scripts stay. Afterwards `on_scene(name)` is called.
`scene_name()` tells where the game is.

## Saved games

```python
save_game("slot 1", {"level": 3, "coins": 120, "scene": scene_state()})

data = load_game("slot 1", {"level": 1, "coins": 0})
if "scene" in data:
    restore_scene(data["scene"])
```

- `save_game(name, data)` keeps numbers, text, `True`, `False`, `None`, lists, dictionaries, sets, `Vec3` and objects of the scene. A tuple comes back as a list. A save is written completely or not at all; a game may have 200 of up to 16 MB.
- `scene_state()` describes all objects with their fields and those of their behaviours; `restore_scene()` puts everything back, also in another scene. Timers, tweens, flat bodies and global names are not part of it.
- The files lie in `%APPDATA%\VX Games\<package>` (Windows), `~/.local/share/vxgames` (Linux) or the storage of the app (Android). A script gives a name, never a path.

## Pause, full screen, quitting

| | |
|---|---|
| `game_speed(0)` | a pause: only `draw()` and `every_draw()` go on. `0.3` is slow motion |
| `escape_quits(False)` | the key `escape` belongs to the game, for its menu; `quit_game()` ends it |
| `fullscreen(True)` | the whole screen; `fullscreen()` says which it is. A phone always uses the whole screen |

## Speed

- `preload("a.glb", "b.png")` reads files beside the running game; `done, total = loading()` says how far it is. After that `spawn("a.glb")` does not make the game stop.
- `with_tag()` goes over all objects. Keep a list of your own when it is needed several times in a frame.
- Equal objects are drawn together. A thousand trees of one model cost far less than a hundred different ones.
- *Window → Rendering statistics* shows the time of every part of the picture and the number of draw calls and triangles.
