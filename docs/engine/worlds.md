# Large worlds

**Contents:** [Terrain](#terrain) · [Water](#water) · [A country from one picture](#a-country-from-one-picture) · [A country larger than the memory](#a-country-larger-than-the-memory) · [Far from zero](#far-from-zero) · [Files from the internet](#files-from-the-internet)

## Terrain

<!-- game -->
```python
def start():
    global ground
    real_sky()
    ground = terrain(size=240, height=30, seed=7, island=True, detail=257)
    spawn("water", 0, 0, 0, size=1400, waves=0.4, wave_length=11)
    y = ground.height_at(10, 5)
    camera(10, y + 2, 5, 0, y, -20)
    ground.raise_ground(0, -10, 8, 3)                  # a hill of 3 metres, while the game runs
    ground.paint_ground(0, -10, 6, "rock")
```

| Parameter | |
|---|---|
| `size`, `height` | width in metres (4 to 8000), height of the highest hills; `height=0` is flat ground |
| `seed`, `rough` | the same number gives the same hills; how rugged they are |
| `island`, `sea` | falls to the sea on all sides; the height of the water |
| `detail` | points along a side, 33 to 513 |
| `grass`, `grass_height`, `grass_color` | how thick, high and green the grass is |
| `layers` | four surfaces: `["grass", "rock", "dirt", "sand"]` |

In the editor: *Object → Terrain*, with brushes that raise, lower, smooth, flatten and paint. Bodies collide with what the brushes and scripts change. `ground_height(x, z)` finds the highest terrain at a place, `e.normal_at(x, z)` the slope.

## Water

`spawn("water", x, y, z, size, waves, wave_length, wave_dir, foam, clear)`; `clear` is how many metres deep one can see. `water_height(x, z)` gives the surface with its waves.

**Waves that things make.** Within 32 metres of the camera whatever moves through the surface stirs it: a boat has a bow wave and a wake with foam, a stone makes rings, and waves come together and go through each other. Bodies do it by themselves;
an object that a script moves gets `wake=1`, and `wake=0` leaves the water calm. `ripple(x, z, radius=0.5, strength=0.15, foam=0)` presses on the water at a place: rain, oars, a helicopter above it. What floats is rocked by these waves, and
`water_height()` contains them. At the shore the sea runs up in bands of foam, more the higher `waves` are.

**What it mirrors.** Everything that is on the screen, however far, and beside the screen what stands around the camera; with ray tracing from *High* on a ray finds that exactly. `clear` counts from the surface down, so that one sees the ground of a shallow pool at a low
angle as well. Small waves are finer the nearer the camera is; a pool (`waves` below 0.1) lies calmer than a lake.

Dynamic bodies float: `floats=1` lies half in the water, `0` sinks, `e.in_water` says how much is under water. A character swims. Shallow water draws a net of sunlight on the ground.

Water that is poured, spills and fills a bucket: [Undertow](systems.md#undertow-liquids).

## A country from one picture

`cover()` fills a country with models. One pixel of a grey, lossless picture is one tile of the ground:

```python
cover("land.png", x, z, 128,
      {1: ["wood_a.glb", "wood_b.glb"], 2: "village.glb"},      # near models by kind
      {1: "wood_far.glb"},                                      # far ones
      heights=[0, 12], detail=1000, reach=6000)
```

- `x, z` is the north-west corner, 128 the width of a tile in metres. The models are as wide as a tile and stand on its middle.
- Bits 0–2 of a pixel say what stands there (0: nothing), bits 3–4 how often it is turned by 90°, bits 5–7 which of `heights` the ground has.
- Nearer than `detail` metres the first models are drawn, up to `reach` the second ones. A kind without a far model ends at `detail`.
- Nothing of this is an object of the scene, so a million tiles cost nothing until the camera comes near. `cover(None)` takes it all away.

## A country larger than the memory

`stream_world("land")` shows a folder of small files as one ground, with the houses that stand on it. They are read beside the game, the nearest first; a coarse picture is shown until the finer ones are there, and what the camera has left is given
back. A game with a hundred gigabytes of ground needs a few hundred megabytes of memory. It answers `False` when there is no such folder.

| File | What is in it |
|---|---|
| `land/map.json` | `{"x": 0, "z": 0, "width": 200000, "height": 100000, "tile": 2048, "levels": 5, "points": 1024, "border": 16}`: the north-west corner, the size in metres, metres of one of the finest pictures, the number of levels, pixels along a side, and how many of them are a border that also shows a little of the neighbours. `"blank": 255`: white parts lie outside of the country |
| `land/g0/12_34.jpg` | the finest picture of column 12 from the west and row 34 from the north. `g1` has pictures of twice the width and height, `g2` of four times … Any may be missing |
| `land/h/12_34.vxb` | the houses on `g0/12_34`: `VXB1`, their number as uint32, then for each uint8 corners, uint8 roof (0 flat, 1 pitched), uint16 height in decimetres, and two uint16 for each corner: decimetres to the east and south of the corner of the tile. Little-endian |

| Parameter | |
|---|---|
| `reach`, `detail` | how far the ground is seen; 2 loads finer pictures from twice the distance |
| `houses`, `walls`, `windows`, `wall_size` | how far houses are seen; the picture of their walls, of their lit windows, metres it covers |
| `towers`, `tower_windows` | other walls for houses higher than 42 metres |
| `woods=True` | dark green places of the pictures are woods for `cover()` (its kind 1) |
| `lamps=True` | at night lamps shine along the streets, found in the pictures; `cover_glow()` is their strength |
| `keep_out=[[x, z, half], …]` | squares without houses of the folder, because something better stands there |
| `wait=True` | every picture of a film waits until all is there |

`stream_map(x, y, w, h, at_x, at_z, metres)` draws the same pictures as a map, north above. `ground_look("grass.jpg", size=3)` is a photograph of the ground from a step away; it lies on everything with the field `ground` when one comes near, and a
ground model with `ground` above 8 (a photograph from space) gets fields, tracks and rows of crops between its pixels.

The folder of a country is not packed when a game is exported: put it beside the finished program.

## Far from zero

Places far from zero are not exact on a graphics card. A game with a world of hundreds of kilometres keeps its camera near zero and moves everything else. `world_origin(x, z)` tells the clouds, smoke, shadows and the streamed ground where zero lies now.
In a fast vehicle set it to the place of the vehicle in every frame: then the cockpit stands still in the scene, and anti-aliasing and light can gather many frames of it.

## Files from the internet

A game may bring in pictures, sounds and data while it runs, for example a map that is too large for an app. The project names the hosts; everything else is refused:

```json
"settings": {"internet": ["example.com"]}
```

```python
if download_state()["here"]:
    download("https://example.com/map/3_4.jpg", "map/3_4.jpg")       # in the background, four at a time
if downloaded("map/3_4.jpg"):
    sprite("map/3_4.jpg", 0, 0, 200, 200)                            # now it is a file of the project
```

- Only `https`, no other port, only names that end in `jpg` `jpeg` `png` `webp` `hdr` `ogg` `mp3` `wav` `json` `txt` `csv` `bin` `glb`, at most 64 MB a file.
- `download_state()` tells what waits, what is done, what failed and why. `download_stop()` forgets what waits.
- `download_buildings(url, "map/h/town.txt", west, north, tile)` takes a ZIP file with CityGML (LoD1), as surveys give it away, and turns it into the houses of `stream_world()`. `west` and `north` are the corner of tile 0_0 in the coordinates
  of the survey. The `.txt` is a mark that is written when all tiles are there.
- An exported Android game asks for the right to use the internet only when its project names hosts.
