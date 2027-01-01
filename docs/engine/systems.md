# Afterglow, Megalith, Continuum, Undertow

Four parts of VX Engine are its own work from the ground up and have names of their own. They are at work in every project; nothing has to be switched on by its name.

## Afterglow: dynamic lighting

Lamps, things that glow, light that bounces and ray tracing are one system. A strip that glows is a line of light and lights the room as one; every lamp can throw shadows, sharp where
something touches the ground and soft far away from it. With a card that traces rays, shadows, mirrors and bounced light are exact.

Without rays, on a PC with the quality *High* or *Ultra*, Afterglow remembers the light around the camera: what has been seen lies in two boxes of cells, 32 metres wide with cells of half a metre and 128 metres wide with cells of two. Light that
bounces asks the picture on the screen first and then this memory. So a sunlit wall behind the camera lights the room in front of it, light goes on from wall to wall, and no sky shines through a roof. It takes about 0.4 ms on a GeForce RTX 4070. What
it cannot do: openings smaller than a cell let little light through, and light needs a part of a second to follow when something changes.

**The light is in the air, too.** Every cell with nothing in it knows the light that passes through it from all sides. Haze, smoke, rain and drops show that light: the air is bright beside a window and dark in a room without one, and a shaft
of sun stands out. Without Afterglow haze knows only the sky, also under a roof.

**Everything that shines is a light.** Sparks, fireflies, magic, a lantern as small as a thumb or a hundred of them: what glows lights the walls, the ground and the air around it, without a lamp in the scene and without a shadow map. Particles count when
they are described with `add=True`. Up to 63 such lights at a time, those that matter most where the camera is; particles close together are one. Liquids that glow belong to them: a stream of lava lights its cave. What stands in between is asked of the memory, so their light does not go through walls.

**What the sun brings along.** Light that went through coloured glass is coloured: a stained window paints the floor, the steps and whoever stands there, and its shafts in the haze have its colour. A ball or a bottle of glass gathers the light behind it.
Liquids throw a shadow of their own: water a light one with bright lines where its surface gathers the sun, honey a golden one, milk a dark one. The farther behind the glass, the softer the picture, as the sun is a disc. It works with rays and without, from
the quality *Medium* on, for the 26 metres in front of the camera. Objects need `glass=` or a colour that is see-through; `shadow=False` takes one out of it.

For a window that looks real: a `texture` with streaks and bubbles, for the light shows every unevenness of the glass, and a little `roughness`. 0.02 is clear, hand-made glass is about 0.05, and frosted glass (0.3) leaves one soft patch without a pattern.
Of a model the roughness of its own material counts. Small panes of many colours mix to a pale light some metres away; what should stay red on the floor needs panes as wide as a hand or more.

Shapes for the rays are kept as long as nothing in them moves, so that figures and machines at rest cost nothing.

**Settings.** Afterglow has a quality of its own, apart from that of the picture, in *World → Afterglow* or `afterglow("high", strength=1, distance=1, speed=0.5)`:

| Quality | Cells | For |
|---|---|---|
| `"auto"` | by the quality of the picture: none on Low and Medium, High on High, Ultra on Ultra | the usual one |
| `"off"` | – | flat light, the fastest |
| `"low"` | 75 cm, one bounced ray for nine pixels: light that bounces | small cards, strong phones |
| `"medium"` | 50 cm, one for four pixels: and light in the air | |
| `"high"` | 50 cm, two rays from every cell: and everything that shines is a light | PCs |
| `"ultra"` | 40 cm, three rays from every cell, one for every pixel | strong cards, pictures |

`strength` is how bright light is after it bounced, `distance` how far it is remembered (0.5 for rooms, 2 for wide land; the cells grow with it), `speed` how quickly it follows what changes. *Settings → Graphics → Afterglow* is for the editor alone.

**Together with rays.** With ray tracing the memory is filled by rays, so it is right behind every corner, and the rays of the picture take from it what light falls on the surface that they hit. Every bounce after the first costs nothing that way.
It takes about 0.05 ms on a GeForce RTX 4070. Path tracing uses it for what comes after its last bounce.

Script: `afterglow()`, `ray_tracing()`, `reflections()`, `ambient_occlusion()`, `sky_light()`, objects with `light=` or `emissive=`. More: [The picture](rendering.md), [lights](models.md#lights).

## Megalith: adaptive geometry

Models go in as they are. In the background Megalith makes up to three simpler versions of every mesh, the largest first and on several cores, and takes for each object and each frame
one whose difference stays about a pixel, or less on "Ultra". What stands behind something large is found on the processor before anything is drawn, and is left out.
Nothing is guessed from the frame before, so nothing appears late. There is nothing to call.

## Continuum: world streaming

A ground of hundreds of kilometres from pictures and heights in a folder, with houses, woods and street lamps, read beside the game while the camera moves, and a country filled
with models from one small picture. The zero of the world can go along with the player, so that numbers stay exact far from home.

It reads ahead: what the camera will reach within four seconds is fetched before it is needed, the nearest gets its place first, and what lies behind the camera waits. `stream_state()["coarse"]` says how much of the ground still shows a coarser picture.

Script: `stream_world()`, `cover()`, `world_origin()`, `stream_state()`. More: [Large worlds](worlds.md).

## Undertow: liquids

Water, oil, honey, milk, lava and what you make up yourself, worked out drop by drop. It falls, splashes, fills what is hollow, runs down and round corners, carries what floats and pushes what stands in its way. Use it for a bucket, a pool, a tank that
breaks, a flooded cellar, a stream of lava. For a lake or the sea there is the shape [`water`](worlds.md#water): a sea has too many drops.

```python
liquid_detail(apart=.06, most=40000)                 # how far drops are apart, in metres, and how many there may be
liquid_fill("water", 0, 1, 0, 1.4, 1.5, 1.4)         # a block of it: where its middle is, and how large
def update(dt):
    liquid_pour("honey", 2, 2, 0, flow=8, wide=.1)   # in every frame: 8 litres in a second through an opening 10 cm wide
```

| Function | |
|---|---|
| `liquid_fill(liquid, x, y, z, width, height, depth)` | a block of it. Returns the litres |
| `liquid_pour(liquid, x, y, z, flow=5, dx=0, dy=-1, dz=0, speed=1, wide=0.1)` | a stream in this frame: litres in a second, its direction, metres in a second, how wide the opening is |
| `liquid_drain(x, y, z, width, height, depth, liquid=None)` | takes away what is in a box. Returns the litres |
| `liquid_amount(x, y, z, width, height, depth, liquid=None)` | how many litres are in a box: is the bucket full? |
| `liquid_detail(apart=0.07, most=40000)` | finer drops show more and cost more; another distance begins anew |
| `liquid(name, density, thick, cling, pull, color, clear, milky, rough, metal, glow, foam)` | a liquid of your own, or another look for one that is there |

There are `water` `oil` `honey` `milk` `lava` `mercury` `blood` `slime`. They share one space: oil comes up through water, and what is heavier than a liquid sinks in it. A liquid of your own:

```python
liquid("paint", density=1300, thick=.35, color="#2040ff", clear=.02, milky=1)
liquid("potion", color="#ff30c0", clear=.4, glow=.6, foam=0)
```

| | |
|---|---|
| `density` | kilograms in a cubic metre: water has 1000 |
| `thick` `cling` `pull` | 0 runs like water, 1 hardly at all; how much it holds on to walls; how much its drops hold together |
| `color` `clear` | what light becomes after so many metres in it |
| `milky` | 0 light goes straight through, 1 it is thrown about, as in milk and paint |
| `rough` `metal` `glow` | as of objects. What glows more than 1 grows a dark skin where it meets the air, as lava does |
| `foam` | how white it becomes where it is torn apart |

**What moves through it.** A character, a car or a crate that goes through a liquid drives a wave before it and leaves a hollow and whirls behind it; the liquid sticks to its sides, goes along with it and holds it back. What is lighter floats and is carried by a stream,
and someone who stands in a strong one is pushed along: give a character its `mass` (75 if you leave it out). A current never turns him round and takes at most two thirds of his speed.

**Any frame rate.** A liquid goes at its own pace of 60 steps in a second and is shown between two of them, so that it is smooth with 144 frames in a second and costs no more than with 60.

**Without a script.** An object with the field `liquid` is a tank: its box is full of it when the game starts. With `flow`, litres in a second, it is a tap that pours out of its lower side. In the editor: *Add component → Liquid*.

**What it meets.** Everything with a body: boxes, models with the collider `mesh`, terrain, doors that move. Walls should not be thinner than half the distance between drops. Dynamic bodies are pushed and carried by themselves, without `floats`.

**What it costs.** The processor works it out on many cores beside the game, which has it one frame later: 30 000 drops take 3 to 4 ms of that time on an i7-13700F and 1 to 2 ms of the game itself. A liquid that has come to rest sleeps and costs nothing. Phones get larger drops and at most 10 000.

**In mirrors.** With ray tracing, mirrors and glass show liquids too, up to 30 metres away and a little coarser than the camera sees them. The surface of a liquid itself mirrors what is on the screen and, beyond it, what stands around the camera.

