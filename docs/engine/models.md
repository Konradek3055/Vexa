# Models and materials

**Contents:** [Importing models](#importing-models) · [Surfaces](#surfaces) · [Glass](#glass) · [Materials of the project](#materials-of-the-project) · [Lights](#lights) · [Smoke, fire and sparks](#smoke-fire-and-sparks) · [Decals](#decals)

## Importing models

Drag a file onto the editor or use *File → Import asset*. glTF (`.glb`, `.gltf`) and `.obj` are used directly; everything else becomes a `.glb` in the project.

| File | What comes along |
|---|---|
| `.glb` `.gltf` | meshes, PBR materials, textures, skeletons, animations, colours of vertices, a second set of texture coordinates, `KHR_texture_transform`, clearcoat, sheen, transmission, volume, ior |
| `.obj` with `.mtl` | meshes and simple materials |
| `.blend` | with Blender installed everything that Blender exports. Without it, also on phones: meshes with the modifiers Mirror, Subdivision Surface, Array, Solidify, Weld and Armature, shape keys as they stand, materials with pictures, skeletons, actions and NLA strips. What is left out is named in the Console |
| `.fbx` | meshes, materials, pictures, bones, all animations; no blend shapes |
| `.stl` `.ply` | the mesh; Z up becomes Y up |
| `.usd` `.usda` `.usdc` `.usdz` `.abc` `.dae` | only through an installed Blender; `.dae` only up to Blender 4 |
| `.unitypackage` `.unity` `.prefab` | prefabs as models with their materials (Built-in, URP, HDRP), scenes with models, lights, camera and simple bodies, sounds, pictures. Scripts, shaders, particles, terrains and animators stay in Unity |
| Unreal | `.uasset` can only be read by Unreal: export the asset there as `.fbx` or `.glb` |

- Blender is not a part of Vexa. When it is installed, it is started in the background, and programs hidden in `.blend` files do not run. *Settings → General → Blender* names another one.
- A model remembers the file it came from. Save that file again in the other program and the model in the project follows by itself.
- Pictures may be up to 8192 pixels on a side (Android 4096); larger ones are made smaller.
- Procedural colours of Blender have to be baked into pictures first.
- Far away a mesh is drawn with fewer triangles by itself. Nothing has to be prepared.

<!-- game -->
```python
def start():
    sun(-0.5, -1, -0.4, power=2)
    camera(0, 2, 6, 0, 1, 0)
    # fox = spawn("models/fox.glb", 0, 0, 0)
    # fox.play("Run")
    stone = spawn("sphere", 0, 1, 0, size=2, texture="rock", normal_map="rock", roughness=0.9)
```

## Surfaces

| Field | |
|---|---|
| `color`, `texture` | the colour; the colour tints the texture |
| `roughness`, `metal` | 0 a mirror to 1 dull; 0 no metal to 1 metal |
| `normal_map` | small bumps |
| `height_map` | white is high. The surface gets real depth: stones hide the joints behind them and throw shadows on each other. `relief` 0 to 1 says how much |
| `surface_map` | ambient occlusion in red, roughness in green, metal in blue (ORM or ARM, as Poly Haven and glTF have it). `roughness` and `metal` then multiply it |
| `uv_scale`, `uv_size` | how often the picture repeats, or how many metres it covers. With `uv_size` bricks have the same size on every wall |
| `emissive` | its own light. Glowing things light what is around them, from the quality *High* on; a long thing is a line of light, like a neon tube |
| `coat` | varnish: paint of cars, lacquer |
| `flakes` | tiny mirrors in metallic paint, best under a `coat` |
| `velvet` | cloth |
| `light_through` | leaves, skin, wax: they glow with the light behind them |
| `pattern` | without a picture: `checker` `grid` `noise` `stripes` `bricks` `wood` `tiles` `stone` `concrete` `metal`, with `pattern_color` and `pattern_scale` |

The engine paints a number of surfaces itself. Their names can be used as `texture` and as `normal_map` without any file: `grass` `rock` `dirt` `sand` `snow` `gravel` `moss` `bricks` `planks` `concrete` `metal` `tiles` `fabric` `bark`.

Boxes have slightly round, worn edges, and pictures without a normal map get a little relief. *World → Surface variation* says how much; 0 turns it off.

## Glass

`glass` from 0 to 1 is how much light goes straight through a body, `bend` how much it is bent: 1 a thin pane, 1.31 ice, 1.33 water, 1.5 glass, 2.4 diamond. The colour tints what is seen through it, `roughness` frosts it.

With ray tracing light goes in and out of the body as in a real one, panes throw tinted shadows and lenses bright spots. Without it the picture behind is bent. A colour with a lower fourth part, `(1, 1, 1, 0.3)`, is the simple, cheap way.

## Materials of the project

*World → Materials* keeps materials that many objects share: `spawn("cube", material="Rust")`, `e.set_material("Rust")`. A change shows on every object that wears it.

## Lights

```python
lamp = spawn("light", 0, 3, 0, color="#ffd9a0", intensity=2, range=10)
torch = spawn("light", 0, 2, 5, light="spot", spot_angle=40, rx=20, intensity=6, range=25)
```

Any object can be a lamp: `e.light = "point"`. A light that is attached to something (`lamp.parent = car`) moves with it. `glow` says how strongly the glowing parts of a model shine: 0 by day, 1 at night for windows and lamps.

## Smoke, fire and sparks

```python
spawn("fire", 0, 0, 0, effect_size=2)                   # burns until it is removed
burst("explosion", x, y, z, size=1.5)                   # once, without an object
car.effect = "burnout"                                  # any object can give off something
car.effect_amount = 1 if sliding else 0
```

| Goes on | `smoke` `steam` `fire` `dust` `burnout` (tyres) `sparks` `embers` |
|---|---|
| Happens once | `explosion` `impact` (something heavy hits the ground) |

The pictures come from the simulation of a gas. Sun, lamps and sky shine on the smoke, it throws shadows on the ground and on itself, and fire lights its surroundings. In films the amount and the size can be animated. For simple particles there is
`emit()`.

## Decals

The shape `decal` puts its texture on whatever lies in its box, from above along its Y axis, lit like everything else: dirt, paint, signs, holes. In a script:

```python
hit = raycast(x, y, z, dx, dy, dz)
if hit:
    mark(hit, size=0.3, texture="hole.png")
```
