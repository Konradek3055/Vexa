# Script reference of VX Engine

Every function, method and field that a game script can use. The code editor of Vexa suggests the same names. `tests/docs.py` compares this page with the engine, so nothing is missing and nothing is invented.

**Contents:** [Conventions](#conventions) · [Hooks](#hooks) · [Objects](#objects) · [Methods of objects](#methods-of-objects) · [Fields of objects](#fields-of-objects) · [Camera](#camera) · [Sky, light and weather](#sky-light-and-weather) ·
[Picture](#picture) · [Rays, upscaling and frame rate](#rays-upscaling-and-frame-rate) · [Effects and particles](#effects-and-particles) · [Terrain, water and large worlds](#terrain-water-and-large-worlds) · [Physics](#physics) ·
[Finding the way](#finding-the-way) · [Physics in 2D](#physics-in-2d) · [Drawing in 2D](#drawing-in-2d) · [Input](#input) · [Sound](#sound) · [Time and events](#time-and-events) · [Scenes and saved games](#scenes-and-saved-games) ·
[Films](#films) · [Files from the internet](#files-from-the-internet) · [The application](#the-application)

## Conventions

- The signature shows the usual values: `spawn(shape="cube", x=0, …)`. Every parameter can be given by its name.
- Lengths are metres, angles degrees, times seconds, masses kilograms. Y points up. In 2D the units are those of [`screen()`](#drawing-in-2d) and y points down.
- A **colour** is `"#rrggbb"`, `"#rrggbbaa"`, `"#rgb"`, `(r, g, b)` or `(r, g, b, a)` with parts from 0 to 1 (or 0 to 255), or a name: `white` `black` `red` `green` `blue` `yellow` `orange` `purple` `pink` `gray` `cyan` `brown` `lime`
  `teal` `navy` `gold` `silver` `sky` `grass` `sand` `water` `dark` `light`.
- A **place** is `(x, y, z)`, a list, a `Vec3` or an object.
- A **file** is named by its path in the project: `"models/car.glb"`. Scripts cannot read anything outside of the project.
- Wrong arguments raise an exception. Numbers outside of the useful range are brought back into it.

## Hooks

Functions with these names are called by the engine. In `main.vx`:

| Hook | When |
|---|---|
| `start()` | once, before the first frame |
| `update(dt)` | in every frame; `dt` is the time since the last one |
| `draw()` | in every frame after `update`, for everything in 2D |
| `on_scene(name)` | a scene has been loaded with `load_scene()` |
| `on_message(name, value)` | somebody called `broadcast()` |
| `on_touch2d(a, b)` | two flat bodies touch; `b` is `None` for the ground |
| `on_film_end(name)` | a film of `play_film()` has ended |

In a class derived from `Behaviour`, for the object `self.entity`:

| Hook | When |
|---|---|
| `start(self)`, `update(self, dt)` | as above, for this object |
| `on_message(self, name, value)` | `broadcast()` |
| `on_collision_enter(self, other)`, `on_collision(self, other)`, `on_collision_exit(self, other)` | the first moment, every frame and the end of a touch |
| `on_trigger_enter(self, other)`, `on_trigger_stay(self, other)`, `on_trigger_exit(self, other)` | the same for a zone with `trigger=True` |
| `on_arrive(self)` | `walk_to()` has reached its goal |

The order inside of a frame: timers and tweens, `every_frame` functions, `update()` of `main.vx`, `update()` of the behaviours, films, walking, physics and its events, then the picture: 3D, `every_draw` functions, `draw()`.

## Objects

| Function | |
|---|---|
| `spawn(shape="cube", x=0, y=0, z=0, size=1, color="white", body="none", **fields)` | makes an object and returns it. `shape`: `cube` `sphere` `plane` `cylinder` `cone` `pyramid` `disc` `torus` `capsule` `water` `decal` `light`, an effect (`smoke`, `fire`, …) or a model (`"car.glb"`). `size` is a number or `(width, height, depth)`. Further names become [fields](#fields-of-objects): `spawn("cube", mass=5, tag="crate")`. At most 20000 objects |
| `spawn_prefab(name, x=0, y=0, z=0)` | a copy of a prefab of the project, with its children and behaviours |
| `find(name)` | the first object with that `name`, or `None` |
| `with_tag(tag)` | a list of all objects with that `tag` |
| `entities()` | a list of all objects |
| `clear_scene()` | removes everything, flat bodies too |
| `mark(hit, size=0.3, texture=None, color="#15120f")` | a decal where `raycast()` met something: holes, dirt, paint. Of more than 256 the oldest disappear |
| `preload("a.glb", "b.png", …)` | reads models and pictures beside the running game, so that `spawn()` finds them ready |
| `loading()` | `(done, total)` of `preload()` |

## Methods of objects

`e` stands for any object.

| Method | |
|---|---|
| `e.destroy()` | removes the object at the end of the frame |
| `e.exists()` | `False` after `destroy()` |
| `e.add(behaviour)` | gives the object a behaviour: `e.add(Enemy())`. Returns it |
| `e.behaviour("Health")` | the behaviour of that class (or of one derived from it), or `None` |
| `e.set_material("Rust")` | a material of the project |
| `e.size()` | `(width, height, depth)` in metres |
| **Place and direction** | |
| `e.look_at(other)` or `e.look_at(x, y, z)` | turns its front there |
| `e.forward()`, `e.right()` | the directions as `(x, y, z)` of length 1 |
| `e.distance(other)` or `e.distance(x, y, z)` | metres to it |
| **Physics** | |
| `e.push(vx, vy, vz)` | adds to the speed, whatever the mass is |
| `e.impulse(x, y, z, at=None)` | a hit; heavy things move less. `at`: the place in the world |
| `e.force(x, y, z)`, `e.twist(x, y, z)` | push and turn during this frame; call them in every frame |
| `e.touching(other)` | does it touch `other`? Without an argument: a list of what it touches |
| `e.speed()` | metres per second; of a car along its direction, negative backwards |
| `e.car(wheels, power, top_speed, brakes, steer, spring, damping, travel, grip, drive="rear")` | makes a car of a body and a list of wheel objects; `drive`: `rear`, `front` or `all` |
| `e.drive(throttle=0, steer=0, brake=0)` | drives it: −1 to 1, −1 to 1, 0 to 1 |
| `e.shatter(pieces=12, at=None, force=3, life=0)` | breaks it into 2 to 64 solid pieces and returns them |
| **Animation** | |
| `e.play(name, fade=0.25, speed=1, loop=True, restart=False)` | plays an animation of the model |
| `e.stop_anim()` | ends it; an animator takes over again |
| `e.animations()`, `e.anim_time()`, `e.anim_done()` | names of the animations; seconds since the start; has it ended? |
| `e.anim_state()` | the state of its [animator](physics.md#the-animator) |
| `e.anim_set(name, value=True)`, `e.anim_get(name)` | values that lead the animator |
| `e.anim_go(state, fade=0.2)` | goes to a state at once |
| `e.bones()`, `e.bone(name)` | names of the bones; the place of one in the world |
| `e.reach(bone, target, weight=1, pole=None, speed=5)` | a hand or foot follows a place or an object; target `None` lets go |
| `e.look_with(bone, target, weight=1, limit=75, speed=5)` | the head turns to it |
| `e.feet("left foot", "right foot", height=0.5)` | feet stand on uneven ground; `e.feet()` turns it off |
| `e.ragdoll(strength=0, push=None, bone=None)` | lets a figure fall; `strength` 0 to 1 are its muscles |
| `e.get_up(fade=0.5)`, `e.is_ragdoll()` | back to the animation; is it lying? |
| **Walking** | |
| `e.walk_to(goal, speed=3, stop=0.3, turn=True)` | walks round obstacles to a place or follows an object (`stop` is then 1.2). `False`: there is no way |
| `e.stop_walking()`, `e.is_walking()` | |
| **Sound** | |
| `e.play_sound(name, volume=1, pitch=1, loop=False, range=25)` | a sound at the place of the object; returns its number |
| **Terrain** (what `terrain()` returned) | |
| `e.height_at(x, z)`, `e.normal_at(x, z)` | height and slope of the ground there |
| `e.raise_ground(x, z, radius, metres)`, `e.flatten_ground(x, z, radius, height)` | hills, holes and flat places, while the game runs |
| `e.smooth_ground(x, z, radius)`, `e.paint_ground(x, z, radius, layer)` | softens; paints with one of the layers, by its number or name |

## Fields of objects

Fields can be read and written at any time: `e.y += 1`. Names of your own are allowed, too: `e.health = 100`.
A field that nobody has set reads as the usual value below. Those that depend on the shape or the model (`shadow`, `collider`, `roughness`, `metal`, `coat`, `flakes`, `velvet`, `light_through`, `glass`, `bend`, `upright`, `light_color`,
`pattern_color`, `effect_color` and the fields of water) can be read only after they have been set.

| Field | Usual | |
|---|---|---|
| **Place** | | |
| `x` `y` `z` | 0 | position |
| `rx` `ry` `rz` | 0 | rotation in degrees |
| `sx` `sy` `sz` | 1 | size along the axes |
| `parent`, `parent_bone` | – | the object it hangs on; its place is then relative to it. A bone of its model |
| `name`, `tag` | `""` | for `find()` and `with_tag()` |
| **Look** | | |
| `visible`, `shadow`, `lit` | `True` | is it drawn, does it throw a shadow, does light fall on it |
| `color` | white | tints the texture as well; the fourth part is the opacity |
| `model` | – | file of a model instead of the shape |
| `material` | – | the name of its material; change it with `e.set_material()` |
| `texture`, `normal_map`, `height_map`, `surface_map` | – | pictures: colour, bumps, height, and occlusion, roughness, metal in one (red, green, blue) |
| `uv_scale`, `uv_size` | 1, 0 | how often the picture repeats, or how many metres it covers |
| `relief` | 0.5 | depth of a `height_map`, 0 to 1 |
| `roughness`, `metal` | 0.6, 0 | 0 is a mirror, 1 is dull; 1 is metal |
| `emissive`, `glow` | 0, 1 | its own light; how strongly the glowing parts of a model shine |
| `coat`, `flakes`, `velvet`, `light_through` | 0 | varnish, metal flakes in paint, cloth, leaves and skin: 0 to 1 |
| `glass`, `bend` | 0, 1.5 | how much light goes through it; 1 thin pane, 1.33 water, 1.5 glass, 2.4 diamond |
| `pattern`, `pattern_color`, `pattern_scale` | – | `checker` `grid` `noise` `stripes` `bricks` `wood` `tiles` `stone` `concrete` `metal` |
| `flat_mirror` | `False` | a plane that mirrors the scene exactly |
| `shadow_catcher` | `False` | shows only the shadows on it |
| `weathered` | `True` | `False`: `weathering()` leaves it clean |
| `ground` | 0 | metres of one pixel, for ground models with aerial photographs |
| **Light** | | |
| `light` | – | `point` or `spot` |
| `light_color`, `intensity`, `range`, `spot_angle` | `color`, 1, 10, 35 | |
| **Body** | | |
| `body` | `none` | `dynamic` falls, `static` stands, `kinematic` is moved by the script, `character` walks |
| `collider` | from the shape | `box` `sphere` `capsule` `hull` `mesh` `none` |
| `vx` `vy` `vz`, `spin_x` `spin_y` `spin_z` | 0 | speed; spin in degrees per second |
| `mass`, `gravity`, `bounce`, `friction` | 1, 1, 0, 0.6 | `gravity` is a factor |
| `damping`, `spin_damping` | 0, 0.05 | how quickly movement dies away |
| `upright` | `False` | does not tip over (characters never do) |
| `fast` | `False` | does not fly through thin walls |
| `trigger` | `False` | a zone: it reports, but stops nobody |
| `floats` | 1 | 0 sinks, 1 lies half in the water |
| `on_ground`, `in_water` | – | set by the engine: does it stand; how much is under water, 0 to 1 |
| **Water** (`spawn("water")`) | | |
| `waves`, `wave_length`, `wave_dir` | 0.25, 9, 35 | height, length and direction |
| `foam`, `clear` | 0.8, 4 | foam at the shore; how many metres deep one can see |
| `wake` (of any object) | 1 for bodies, else 0 | how strongly it stirs the water that it moves through |
| `liquid`, `flow` | –, 0 | the object is full of this liquid at the start; with `flow`, litres in a second, it pours out of its lower side |
| **Effect** | | |
| `effect` | – | `smoke` `steam` `fire` `dust` `burnout` `sparks` `embers` `explosion` `impact` |
| `effect_amount`, `effect_size`, `effect_speed`, `effect_color`, `effect_start` | 1, 1, 1, –, 0 | 0 is off; `effect_start`: seconds until it begins |
| **Animation** | | |
| `animation`, `animator` | – | an animation that plays from the beginning; an animator of the project |
| `anim` | – | set by the engine: what is playing |

## Camera

| Function | |
|---|---|
| `camera(x, y, z, tx, ty, tz, fov=60, up=(0, 1, 0))` | stands at `x, y, z` and looks at `tx, ty, tz`; `up` leans it |
| `camera_follow(e, distance=8, height=4, smooth=6, rotate=True, fov=60)` | follows an object; `rotate=False` keeps its direction, `camera_follow(None)` ends it |
| `camera_view()` | a dictionary with `x` `y` `z` `dir` `right` `up` `fov` |

## Sky, light and weather

| Function | |
|---|---|
| `real_sky(clouds=0.35, dust=1)` | the sky of the earth for the place of the sun, with clouds one can fly through |
| `hour(time=12, highest=60)` | puts the sun where it stands at that time: 6 rises, 18 sets; `highest`: how high it stands at noon |
| `sun(dx=-0.4, dy=-1, dz=-0.3, color="#fff7e6", power=1)` | the direction in which its light flies, colour and strength |
| `sun_disc(on=True)` | shows the disc in the sky |
| `sky(top, bottom)`, `background(color)` | a simple sky of two colours, or one |
| `sky_picture(file, turn=0, power=1, ground=0, size=40, sun=True)` | a panorama (`.hdr` or a picture twice as wide as high) as the sky and the light; `ground`: the height at which it was taken |
| `ambient(color)`, `sky_light(strength=1)` | light in the shadows; how much light the sky gives |
| `signature(strength=1)` | the engine's own way with light, 0–2; 0 is the neutral picture. New projects have 1 |
| `afterglow(quality, strength=1, distance=1, speed=0.5)` | light that bounces, with rays and without: `auto` `off` `low` `medium` `high` `ultra`; [what they mean](systems.md#afterglow-dynamic-lighting). Returns the quality |
| `phone_quality(tier)` | what a phone draws: `light`, `advanced` (bounced light, finer) or `pc` (all that a PC draws: it gets hot, ask the player first). Returns it; changes nothing on a PC |
| `development()` | `True` in the editor and in a game that was exported as a development build |
| `clouds(amount=0.5)` | 0 to 1 |
| `fog(color, near=30, far=120)`, `fog(None)` | fog between two distances; none |
| `haze(density=0.01, falloff=0.15, level=0, far=False)` | air with shafts of light; `falloff`: thinner with the height above `level`; `far=True` also for what is kilometres away, and, where it is thick, for the sky |
| `rain(strength=0.6, wet=0.8)`, `wet(amount=0.8)` | drops, rings and puddles; the drops come towards a camera that moves; the wet ground alone |
| `weathering(kind="snow", amount=0.6, scale=1)` | a cover of `snow` `dust` `sand` `moss` `ash` `frost` on everything that faces up, `none` removes it |
| `shadows(on=True, size=25)` | shadows of the sun; `size`: how far around the camera they are fine, 5 to 200 metres |

## Picture

| Function | |
|---|---|
| `quality(level)` | `low` `medium` `high` `ultra`; without an argument it says what is set |
| `exposure(value=1)`, `auto_exposure(strength=0.6)` | brightness; how much the picture adapts to the light, 0 to 1 |
| `film(curve="agx", contrast=1.2, saturation=1.2, grain=0)` | how light becomes colours: `agx` or `aces` |
| `look(name, strength=1)` | a colour grade: `cinema` `blockbuster` `golden` `nordic` `faded` `bleach` `noir` `night` `vivid`, or a table `"looks/mine.cube"`; `look()` removes it |
| `lens(flare=0, streaks=0, fringe=0, halation=0)` | reflections in the lens, long streaks, coloured edges, a red glow; each 0 to 1 |
| `bloom(strength=0.6, threshold=0.85)`, `vignette(strength=0.4)` | glow around bright things; dark corners |
| `ambient_occlusion(strength=0.6)`, `reflections(strength=1)` | shadows in corners; mirrors in smooth surfaces |
| `depth_of_field(distance=5, blur=0.5)`, `motion_blur(strength=0.5)` | what is sharp, and how much the rest blurs; 0.5 is the shutter of a film |
| `smoothing(how="taa", sharpness=0.6, level=0)` | anti-aliasing: `taa` `tsr` `msaa` `smaa` `fxaa` `ssaa` `off`; `level` is 2, 4, 8 or 16, 0 the usual one. See [Anti-aliasing](rendering.md#anti-aliasing) |

## Rays, upscaling and frame rate

| Function | |
|---|---|
| `ray_tracing(level)` | `off` `minimum` `medium` `high` `ultra` `path`, on cards with ray queries. Without an argument it says what is set |
| `ray_option(name, on=True)` | one part, whatever the level is: `sun` `lamps` `reflections` `light` `rooms` `haze` `mirrors` `glass` `corners` `soft_lamps`; `"auto"` leaves it to the level |
| `upscaling(by, size=1)` | draws fewer points and enlarges them: `vexa` `dlss` `fsr` `xess` `gsr`; `size` 0.33 to 2 |
| `frame_generation(by, times=2)` | pictures between the frames: `fsr` `dlss` `off`. Returns how many pictures are shown for each frame; 1: it does not work here |
| `most_frame_generation(by)` | the most that this graphics card can do with it, 0: nothing |
| `shown_fps()` | pictures in a second in the window, with the generated ones |

## Effects and particles

| Function | |
|---|---|
| `burst(effect, x, y, z, size=1, amount=1, speed=1, seconds=0.3, color=None)` | smoke, fire or an explosion once, without an object. The names are those of the field `effect` |
| `particle_effect(name, rate=50, count=0, life=(1, 2), shape="point", speed=(1, 2), gravity=0, turbulence=0, collide=False, size=0.1, color="white", …)` | an effect of your own, for `spawn()`, the field `effect` and `burst()`. See [Effects of your own](models.md#effects-of-your-own) |
| `emit(x, y, z, count=20, color, color2, speed=4, life=0.8, size=0.25, gravity=0.3, spread=1, dx=0, dy=1, dz=0)` | simple particles from `color` to `color2`; `spread=0` flies in the direction `dx, dy, dz` |

## Terrain, water and large worlds

| Function | |
|---|---|
| `terrain(size=200, height=25, seed=1, rough=0.4, island=False, detail=129, sea=None, grass=1, grass_height=0.45, grass_color=None, layers=None)` | hills from a number; `height=0` is flat. At most 16 in a game |
| `ground_height(x, z, default=0)` | the height of the highest terrain there |
| `ripple(x, z, radius=0.5, strength=0.15, foam=0)` | presses on the water at a place: rings run away from there |
| `liquid_fill(liquid, x, y, z, width=1, height=1, depth=1)`, `liquid_pour(liquid, x, y, z, flow=5, dx=0, dy=-1, dz=0, speed=1, wide=0.1)` | a block of water, oil, honey, milk, lava …, drop by drop; a stream in this frame, in litres a second. See [Undertow](systems.md#undertow-liquids) |
| `liquid_amount(x, y, z, width=1, height=1, depth=1, liquid=None)`, `liquid_drain(…)` | the litres in a box; takes them away |
| `liquid(name, density=1000, thick=0.02, color, clear=4, milky=0, glow=0, foam=1, …)`, `liquid_detail(apart=0.07, most=40000)` | a liquid of your own; how fine the drops are and how many there may be |
| `water_height(x, z)` | the surface of the water with its waves, or `None` |
| `ground_look(texture, size=3)` | a photograph of the ground from a step away, for models with the field `ground` |
| `cover(picture, x, z, tile=128, near, far, heights=[0], detail=1000, reach=6000, shadow=True)` | fills a country with models, a tile for each pixel of a picture. See [Large worlds](worlds.md#a-country-from-one-picture) |
| `cover_glow(strength=1)` | the lit windows and street lamps of `cover()` and `stream_world()` |
| `stream_world(folder, y=0, reach=60000, detail=1, houses=6000, walls, windows, towers, tower_windows, wall_size=12, woods=False, lamps=False, shadow=True, light=1, color=None, keep_out=[], wait=False)` | a ground larger than the memory, with houses. `False`: there is no such folder |
| `stream_state()` | `{"ready", "waiting", "memory", "coarse"}`: tiles, tiles that are read, megabytes, and how many of the finest tiles show a coarser picture for now |
| `stream_map(x, y, w, h, at_x, at_z, metres=20000)` | the same ground as a map in 2D |
| `world_origin(x, z)` | where zero lies in a world of hundreds of kilometres |

## Physics

| Function | |
|---|---|
| `gravity(g=20)` | the pull downwards; 9.81 is that of the earth |
| `raycast(x, y, z, dx, dy, dz, max=100, ignore=None, radius=0)` | the first thing in that direction: `{"entity", "distance", "x", "y", "z", "nx", "ny", "nz"}` or `None`. `radius` throws a ball |
| `bodies_in(x, y, z, radius=5)` | a list of the bodies in a ball |
| `explode(x, y, z, radius=6, speed=12)` | pushes everything away |
| `joint(a, b=None, length=None, stiffness=1, kind="distance", anchor=None, axis=(0, 1, 0), limits=None, motor=0, force=0, damping=0, breaks=0)` | joins two bodies, or one with the world: `distance` `fixed` `hinge` `ball` `slider` `spring`. `breaks`: the force at which it breaks |
| `unjoint(a=None, b=None)` | removes the joints between two objects, of one, or all |
| `physics_stats()` | `{"bodies", "awake", "joints", "ms"}` |

## Finding the way

| Function | |
|---|---|
| `navigation(x=0, z=0, width=50, depth=50, cell=0.5, radius=0.4, height=1.8, step=0.45, slope=45, top=200, bottom=-200)` | looks where one can walk and returns the number of places; without arguments the area of everything that stands still |
| `navigation_changed(x, z, radius=3)` | a door has opened: looks at that part again |
| `navigation_ready()` | has `navigation()` been called? |
| `find_path(start, goal, partly=False)` | the corners of the way as `(x, y, z)`, `[]` if there is none |
| `nearest_place(at, reach=4)` | the nearest place to stand on, or `None` |

## Physics in 2D

Flat bodies live in the units of the 2D screen. Fields of a body `b`: `x` `y` `angle` `vx` `vy` `spin` `w` `h` `tag` `alive`.

| Function | |
|---|---|
| `body2d(x, y, w=20, h=20, kind="dynamic", shape="box", angle=0, bounce=0, friction=0.6, density=1, sensor=False, upright=False, fast=False, damping=0, tag="")` | `shape`: `box` `circle` `capsule` `triangle`; `kind`: `dynamic` `static` `kinematic` |
| `ground2d(points, closed=False, friction=0.6)` | a line of ground through points |
| `joint2d(a, b=None, kind="hinge", x, y, length, stiffness=0, motor=0, force=100, limits=None, axis=0)` | `hinge` `distance` `weld` `slider`; without `b` joined to the background |
| `raycast2d(x, y, x2, y2)` | `{"body", "x", "y", "nx", "ny", "distance"}` or `None`; `body` is `None` for the ground |
| `gravity2d(x=0, y=900)`, `clear2d()` | the pull; removes everything flat |
| `navigation2d(x, y, width, height, cell=16, radius=12)`, `find_path2d(x, y, x2, y2, partly=False)` | the way in games seen from above, as a list of `(x, y)` |
| `b.impulse(x, y)`, `b.force(x, y)` | a hit; a push during this frame |
| `b.on_ground()`, `b.touching()`, `b.destroy()` | |

## Drawing in 2D

Everything here draws over the scene and is called in `draw()`.

| Function | |
|---|---|
| `screen(width=360)` | how many units the screen is wide; the height follows from its shape |
| `width()`, `height()` | the size in these units |
| `rect(x, y, w, h, color, round=0)` | `round`: the radius of the corners, or four of them: left top, right top, right bottom, left bottom |
| `circle(x, y, r=10, color="white")`, `line(x1, y1, x2, y2, color="white", width=2)` | |
| `tri(x1, y1, x2, y2, x3, y3, color)`, `poly(points, color)` | a triangle; any polygon, also hollow ones |
| `text(text, x, y, size=20, color="white", align="left")` | `align`: `left` `center` `right`. Returns the width |
| `text_width(text, size=20)` | the width without drawing |
| `sprite(image, x, y, w, h, rot=0, cols=1, rows=1, frame=0, flip=False, flip_y=False, center=False, color="white", area=None, round=0)` | a picture, or one frame of a sheet with `cols` × `rows` frames; `area=(left, top, right, bottom)`, 0 to 1, is a part of it |
| `image_size(image)`, `pixel_art(image, on=True)` | `(width, height)`; hard pixels instead of soft ones |
| `label(name, text, x=14, y=14, size=20, color="white")` | a text that stays until it is changed; an empty one removes it |
| `canvas(name, width=512, height=512)`, `canvas()` | draws onto a picture that objects can wear: `e.texture = "canvas:name"`; back to the screen |

## Input

| Function | |
|---|---|
| `key(name)` | is it held down? Names: `a`–`z` `0`–`9` `f1`–`f12` `left` `right` `up` `down` `space` `enter` `escape` `shift` `ctrl` `alt` `tab` `backspace` `delete` `insert` `home` `end` `pageup` `pagedown` `comma` `period` `slash` `semicolon` `minus` `equal` `[` `]` |
| `pressed(name)`, `released(name)` | only in the frame in which it happens |
| `mouse()` | `{"x", "y", "dx", "dy", "wheel", "left", "right", "middle"}` |
| `mouse_lock(on)` | hides and holds the pointer; `mouse()` then gives only movement |
| `stick()` | a gamepad or flight stick: `{"x", "y", "rx", "ry", "lt", "rt", "raw"}`, or `None`. Its buttons are keys: `pad_a` `pad_b` `pad_x` `pad_y` `pad_lb` `pad_rb` `pad_back` `pad_start` `pad_ls` `pad_rs` `pad_up` `pad_down` `pad_left` `pad_right`, `stick_1` … |
| `use_pad(on=True, buttons=2)`, `pad()` | a stick and buttons on the screen of a phone; `pad()` gives `{"x", "y", "a", "b", "left", "right", "up", "down"}` from fingers, keys and gamepad together |
| `taps()` | places where a finger or the mouse has just come down: `[(x, y), …]` |
| `touches(ids=False)` | all fingers; with `ids=True` `(x, y, number)`, and a finger keeps its number |

## Sound

| Function | |
|---|---|
| `play_sound(name, volume=1, pitch=1, pan=0, loop=False, muffle=0)` | plays a file (`.ogg` `.mp3` `.wav` `.flac`) and returns its number; `pan` −1 left to 1 right, `muffle` 0 to 1 as behind a wall |
| `change_sound(id, volume=1, pitch=1, pan=0, muffle=0)` | of one that is playing |
| `stop_sound(id)`, `sound_playing(id)` | |
| `play_music(name, volume=0.7, loop=True)`, `stop_music()` | one piece at a time |
| `volume(value=0.9)` | of everything, 0 to 1 |
| `sfx(name)` | ready effects: `coin` `match` `jump` `hit` `bump` `boom` `pew` `power` `level` `combo` `win` `lose` `nope` |
| `tone(freq=440, duration=0.2)`, `music(seed=1, quality=0.8)` | a tone; music that the engine composes itself |

## Time and events

| Function | |
|---|---|
| `time()`, `frame_number()` | seconds and frames since the start of the game |
| `after(seconds, fn)`, `every(seconds, fn)`, `cancel(timer)` | calls `fn()` once, or again and again; ends it |
| `tween(obj, field, to, duration=0.5, ease="smooth", done=None)` | moves a number of an object to a value: `smooth` `linear` `in` `out` `bounce` `elastic` |
| `every_frame(fn)`, `every_draw(fn)`, `not_every(fn)` | calls `fn(dt)` before `update()`, `fn()` before `draw()`; ends it. For modules that need no line in `main.vx` |
| `broadcast(name, value=None)` | calls `on_message` of every behaviour and of `main.vx` |
| `game_speed(speed)` | 0.3 is slow motion, 0 a pause in which only drawing goes on; without an argument it says what is set |

`on`, `off` and `send` of the language work here, too: [Only in VX](../language/guide.md#only-in-vx).

## Scenes and saved games

| Function | |
|---|---|
| `load_scene(name)`, `scene_name()` | opens another scene after this frame; the global names of the scripts stay |
| `save_game(name, data)` | numbers, text, lists, dictionaries, sets, `Vec3` and objects; up to 200 saves of 16 MB |
| `load_game(name, default=None)`, `saved_games()`, `delete_game(name)` | `saved_games()` lists the latest first |
| `scene_state()`, `restore_scene(state)` | all objects with their fields and behaviours; puts them back |

## Films

| Function | |
|---|---|
| `play_film(name, loop=False, start=0, camera=True)` | plays a film of the project in the game and returns its length; `camera=False` leaves the camera to the game |
| `stop_film()`, `film_time()`, `film_playing()` | the last two are `None` when nothing plays |

## Files from the internet

Only from hosts that the project names: [Files from the internet](worlds.md#files-from-the-internet).

| Function | |
|---|---|
| `download(url, path)` | brings a file into the folder of the game, in the background. `False`: this device has no internet for games |
| `downloaded(path)`, `downloaded_text(path)` | is it there; the text of a `.txt`, `.json` or `.csv`, or `None` |
| `download_state()` | `{"here", "waiting", "done", "failed", "bytes", "error"}` |
| `download_stop()` | forgets what still waits |
| `download_buildings(url, mark, west, north, tile=2048)` | a ZIP file with CityGML becomes houses for `stream_world()` |

## The application

| Function | |
|---|---|
| `fullscreen(on)` | the whole screen or a window; without an argument it says which |
| `escape_quits(on=True)` | `False`: the key `escape` belongs to the game, for its menu |
| `quit_game()` | ends the game |
| `on_phone()` | does it run on a phone? |
