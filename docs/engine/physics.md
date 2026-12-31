# Physics and movement

3D physics is PhysX 5, flat physics Box2D 3.

**Contents:** [Bodies](#bodies) · [Pushing and touching](#pushing-and-touching) · [Rays](#rays) · [Joints](#joints) · [Cars](#cars) · [Ragdolls](#ragdolls) · [Breaking things](#breaking-things) · [Animations](#animations) · [The animator](#the-animator) ·
[Hands, heads and feet](#hands-heads-and-feet) · [Finding the way](#finding-the-way) · [Flat physics](#flat-physics)

## Bodies

| `body` | |
|---|---|
| `"none"` | no physics: only seen |
| `"static"` | stands still, others collide with it: ground, walls |
| `"dynamic"` | falls, rolls and is pushed |
| `"kinematic"` | is moved by the script and pushes others: lifts, doors |
| `"character"` | walks, climbs steps, never tips over: players and their enemies |

<!-- game -->
```python
def start():
    gravity(9.81)
    camera(0, 4, 12, 0, 2, 0)
    spawn("plane", 0, 0, 0, size=40)
    for i in range(6):
        spawn("cube", 0, 0.5 + i, 0, body="dynamic", mass=2, friction=0.8, color="orange")
    ball = spawn("sphere", -6, 2, 0, size=1, body="dynamic", mass=10, bounce=0.3, fast=True)
    ball.vx = 14
```

The shape for collisions follows from the object: a cube is a box, a sphere a ball. For models `collider` chooses `box`, `sphere`, `capsule`, `hull` (a tight skin without hollows) or `mesh` (every triangle; for things that stand still).

`mass`, `bounce`, `friction`, `damping`, `spin_damping`, `upright`, `fast` and `floats` are described in the [reference](reference.md#fields-of-objects).

## Pushing and touching

| | |
|---|---|
| `e.vx = 5` | sets the speed |
| `e.push(0, 5, 0)` | adds to the speed, whatever the mass is |
| `e.impulse(0, 5, 0)` | a hit; heavy things move less. `at=(x, y, z)` hits them at that place |
| `e.force(0, 5, 0)`, `e.twist(0, 5, 0)` | push and turn during one frame: call them in every frame |
| `explode(x, y, z, radius, speed)` | pushes everything away |

Who touches whom is told to behaviours: `on_collision_enter(self, other)`, `on_collision`, `on_collision_exit`. With `trigger=True` an object is a zone that stops nobody and reports `on_trigger_enter`, `on_trigger_stay` and `on_trigger_exit`.
Without a behaviour: `e.touching(other)`, `e.on_ground`.

## Rays

```python
hit = raycast(x, y, z, dx, dy, dz, max=100, ignore=player)
if hit:
    print(hit["entity"].name, hit["distance"], hit["x"], hit["ny"])
```

`radius=0.3` throws a ball instead of a thin line, `bodies_in(x, y, z, radius)` lists the bodies in a ball.

## Joints

```python
joint(door, kind="hinge", anchor=(1, 1, 0), axis=(0, 1, 0), limits=(0, 90))        # joined with the world
joint(a, b, kind="spring", length=2, stiffness=0.5)
joint(wagon, engine, length=3, breaks=5000)                                         # breaks at that force
```

| `kind` | |
|---|---|
| `distance` | a rope or rod |
| `fixed` | glued together |
| `hinge` | turns about `axis`: doors, wheels; `limits` in degrees, `motor` in degrees per second |
| `ball` | turns in every direction: a chain, a shoulder |
| `slider` | slides along `axis`: lifts, pistons; `limits` in metres |
| `spring` | pulls back to its length |

`unjoint(a, b)` removes it.

## Cars

```python
car = spawn("body.glb", 0, 1, 0, body="dynamic", mass=1200)
wheels = [spawn("wheel.glb", x, 0.4, z) for x in (-0.8, 0.8) for z in (1.4, -1.4)]
car.car(wheels, top_speed=50, drive="all")

def update(dt):
    p = pad()
    car.drive(-p["y"], p["x"], 1 if key("space") else 0)
```

`car.speed()` gives metres per second.

## Ragdolls

`e.ragdoll()` lets a figure fall, `e.get_up(fade=0.5)` brings it back to its animation. The capsules and how far the joints bend are read from the model and its animations. `strength` from 0 to 1 gives it muscles that pull towards the animation;
`push=(x, y, z), bone="Head"` hits it somewhere. Pushes, explosions, joints and water work on it. At most 100 at the same time.

## Breaking things

`e.shatter(pieces=12, at=None, force=3, life=0)` breaks an object into 2 to 64 solid pieces with closed faces, which fall as bodies of their own; it returns them and removes the object. `at` is where it was hit: the pieces are smaller there, as
with glass. `force` is how fast they fly apart, `life` after how many seconds they disappear (0: they stay). It works for all shapes and for models of up to 60 000 triangles.

## Animations

```python
hero.play("Run", fade=0.25, speed=1.2)
print(hero.animations())
sword.parent, sword.parent_bone = hero, "RightHand"        # goes with the hand
```

## The animator

An animator chooses the animation of a figure by itself: window *Animation → States*. A state is a clip, or several clips that blend by a number, such as walking at speed 1.5 and running at 5; their steps stay together. Transitions lead from
state to state, or from *any state*, when their conditions are true. Many figures can use the same animator; an object names it in `animator`.

| | |
|---|---|
| `speed` `up` `turn` `ground` | measured by itself: along the ground and upwards in m/s, degrees per second, 1 on the ground |
| `e.anim_set("tired", 0.7)` | a value of your own |
| `e.anim_set("jump")` | with the condition *once* the transition happens one time |
| `e.anim_state()`, `e.anim_go("Jump")` | where it is; go there at once |
| `e.play("Wave")`, `e.stop_anim()` | an animation instead of the animator; the animator takes over again |

## Hands, heads and feet

The pose can be bent afterwards, for models with bones:

- `e.reach("RightHand", target)`: a hand or foot goes to a place or follows an object; the two bones above it bend. `pole` is a place to which the elbow or knee points. `e.reach("RightHand", None)` lets go.
- `e.look_with("Head", target, limit=75)`: the head turns to it, the neck helps.
- `e.feet("LeftFoot", "RightFoot", height=0.5)`: the feet stand on stairs, stones and slopes, and the hips go down when they have to.

Changes come softly. What is attached to a bone goes with it.

## Finding the way

`navigation(x, z, width, depth)` looks at the still objects (`body="static"`) and the ground of an area and remembers where one can walk, also on several floors, up stairs and slopes.

<!-- game -->
```python
class Guard(Behaviour):
    goal = 1

    def on_arrive(self):
        self.goal = -self.goal
        self.entity.walk_to((8 * self.goal, 0, 5), speed=4)

def start():
    camera(0, 14, 14, 0, 0, 0)
    spawn("plane", 0, 0, 0, size=30)
    spawn("cube", 0, 1, 2, size=(1, 2, 12), body="static")         # a wall to walk round
    navigation(0, 0, 30, 30)
    guard = spawn("capsule", -8, 1, 5, body="character")
    guard.add(Guard())
    guard.walk_to((8, 0, 5), speed=4)
    print(len(find_path((-8, 0, 5), (8, 0, 5))), "corners")
```

- `walk_to(other)` follows an object. Figures go round each other and look for a new way when they get stuck. `on_arrive()` tells that the goal is reached.
- `navigation_changed(x, z, radius)` looks at a part again when a door has opened. After `load_scene()` call `navigation()` again.
- Moving bodies are not walls for it. The button *Walkable area* above the scene shows in blue where a figure of the usual size can walk.
- *Add component → Bot (guard)* gives an object the script `bot.vx`: it walks about, sees and hears its target, follows it, strikes, flees when badly hurt and goes home. The template *Night watch* is a small game made of it.

## Flat physics

`body2d()` makes a body in the units of the 2D screen, with `y` downwards. The game draws it as it likes:

<!-- game -->
```python
def start():
    global box
    screen(400)
    ground2d([(0, 600), (200, 600), (300, 560), (400, 600)])
    box = body2d(100, 300, 40, 40, bounce=0.2, tag="crate")
    hook = body2d(200, 100, 20, kind="static", shape="circle")
    joint2d(box, hook, kind="distance", length=250)

def update(dt):
    if box.on_ground() and pad()["a"]:
        box.impulse(0, -500)

def draw():
    rect(box.x - 20, box.y - 20, 40, 40, "orange")

def on_touch2d(a, b):                     # b is None for the ground
    if b is None:
        sfx("hit")
```

In games seen from above, `navigation2d(x, y, width, height)` looks once where one can go, and `find_path2d()` gives the way round static bodies and lines of `ground2d()`.
