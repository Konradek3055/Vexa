# Getting started with VX Engine

VX Engine makes 2D and 3D games, films and tools for Windows, Linux and Android. Games are written in [VX](../language/getting-started.md), or built without code from
[blueprints and blocks](editor.md#blueprints-and-blocks). This page leads to a first game in about a quarter of an hour.

## Install and start

Install Vexa ([how](../language/getting-started.md#install)) and start *VX Engine*. The launcher shows your projects, templates and lessons:

- **New project** asks for a game or a film and a template.
  *Worlds → Courtyard II* is the showcase as a project: a film of light, water, physics and weather, a menu of settings on Esc, and water to wade in. It fetches 73 MB from the free library when you create it.
- **Learn** has two guided lessons, a first game and a first film. A card over the editor says what to do next and marks the place.

A project is one file, `name.vxp`. Models, pictures and sounds lie beside it in its folder.

## A first game: catch the coins

Make a new 3D game, open the tab *Scripts*, replace the text of `main.vx` with this and press *Play* (`Ctrl+P` or `F5`):

<!-- game -->
```python
from random import uniform

score = 0

def start():
    global player
    real_sky(clouds=0.3)                       # sky, sun and clouds
    hour(16)                                   # late afternoon
    shadows(True, size=30)
    spawn("plane", 0, 0, 0, size=300, color="grass", roughness=0.95)
    player = spawn("capsule", 0, 1, 0, size=(0.9, 1.8, 0.9), color="orange", body="character", name="Player")
    for i in range(12):
        coin(uniform(-12, 12), uniform(-12, 12))
    camera_follow(player, distance=9, height=6, rotate=False)
    use_pad(True, buttons=1)                   # a stick on the screen of a phone

def coin(x, z):
    c = spawn("cylinder", x, 1, z, size=(0.9, 0.12, 0.9), rx=90, color="gold", metal=1, roughness=0.25, tag="coin")
    return c

def update(dt):
    global score
    p = pad()                                  # keys, gamepad and fingers in one
    player.vx = p["x"] * 6
    player.vz = p["y"] * 6
    if p["a"] and player.on_ground:
        player.vy = 8
    for c in with_tag("coin"):
        c.ry += 180 * dt
        if c.distance(player) < 1.1:
            score += 1
            sfx("coin")
            emit(c.x, c.y, c.z, count=20, color="gold", speed=3)
            c.destroy()

def draw():
    text(f"Coins: {score} / 12", 12, 12, 20)
    if score == 12:
        text("You win!", width() / 2, height() / 2, 40, "gold", align="center")
```

Move with the arrow keys or `W A S D`, jump with the space bar.

What happens here:

| | |
|---|---|
| `start()` | runs once and builds the scene. `spawn()` makes an object and returns it |
| `update(dt)` | runs in every frame; `dt` is the time since the last one, so `180 * dt` is 180 degrees in a second on every computer |
| `draw()` | draws text and pictures over the scene |
| `body="character"` | the physics engine moves the object: it stands on the ground, climbs steps and does not fall over |

## The same with the scene editor

Large games are not built in `start()`. Put the ground, houses and lamps into the scene with the mouse, and give objects a **behaviour**: a class in a script file that belongs to an object.

1. *Object → Cube*, then drag it by the arrows to its place.
2. *+ Script* in the window *Project*, call it `lift.vx`:

   ```python
   class Lift(Behaviour):
       height = 4                  # shows up in the Inspector and can be changed for every lift
       seconds = 3

       def start(self):
           self.bottom = self.entity.y

       def update(self, dt):
           wave = (1 - cos(time() * 2 * pi / self.seconds)) / 2
           self.entity.y = self.bottom + wave * self.height

   from math import cos, pi
   ```

3. Select the cube, press *Add component* in the Inspector and choose *Lift*. Set its body to *kinematic*, so that it carries the player.

## A first game in 2D

The 2D functions need no scene. `screen(360)` makes the screen 360 units wide, whatever the size of the window:

<!-- game -->
```python
def start():
    global ball
    screen(360)
    background("dark")
    ground2d([(0, 560), (120, 600), (240, 600), (360, 560)])
    ball = body2d(180, 80, 40, shape="circle", bounce=0.7)

def update(dt):
    for x, y in taps():
        ball.impulse((ball.x - x) * 4, -400)

def on_touch2d(a, b):
    sfx("bump")

def draw():
    poly([(0, 560), (120, 600), (240, 600), (360, 560), (360, 900), (0, 900)], "teal")
    circle(ball.x, ball.y, 20, "yellow")
    text("Tap beside the ball", 180, 30, 18, align="center")
```

## Share it

*File → Export* makes a program for Windows or Linux or an app for Android, on any of these systems: [Exporting games](exporting.md).

## Where to go next

| Page | What it covers |
|---|---|
| [Editor](editor.md) | Windows, tools, shortcuts, blueprints and blocks, plugins, library |
| [Scripting](scripting.md) | Behaviours, events, timers, scenes, saved games, input, sound |
| [Script reference](reference.md) | Every function, method and field |
| [Models and materials](models.md) | Importing, surfaces, glass, lights, smoke and fire |
| [Picture](rendering.md) | Quality, sky, weather, anti-aliasing, upscaling, frame generation, ray tracing |
| [Large worlds](worlds.md) | Terrain, water, whole countries, downloads |
| [Physics and movement](physics.md) | Bodies, joints, cars, ragdolls, animators, finding the way, flat physics |
| [Films](films.md) | Timeline, cameras, rendering |
| [Exporting games](exporting.md) | Windows, Linux, Android |
| [Project file](project-format.md) | The format `.vxp` |
| [AI programs](../MCP.md) | Claude Code, Codex, Cursor and others build games with the engine |
| [Architecture](architecture.md) | How the engine is made, how to build and test it |
