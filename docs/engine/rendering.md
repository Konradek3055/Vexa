# The picture

The renderer is the same on Vulkan, Direct3D 12 and Direct3D 11, on PCs and phones. Everything on this page can be set in the window *World* of the editor, changed by a script while the game runs, and animated in films.

**Contents:** [Quality](#quality) · [Sky and time of the day](#sky-and-time-of-the-day) · [Weather](#weather) · [Look and lens](#look-and-lens) · [Anti-aliasing](#anti-aliasing) · [Upscaling](#upscaling) · [Frame generation](#frame-generation) ·
[Ray tracing](#ray-tracing) · [Mirrors](#mirrors) · [A settings menu for the player](#a-settings-menu-for-the-player) · [Saving time](#saving-time)

## Quality

| `quality(…)` | Meant for | What it adds |
|---|---|---|
| `"low"` | phones | sun with 2 cascades of shadows, 4 shadow maps for lamps |
| `"medium"` | tablets, older PCs | ambient occlusion, reflections, haze, softer shadows |
| `"high"` | PCs; the usual one there | larger shadow maps, more samples, bounced light without rays ([how](systems.md#afterglow-dynamic-lighting)), glowing things light their surroundings |
| `"ultra"` | cards with ray queries | ray tracing on the level *High*, finest shadows and haze |

What always belongs to the picture: a sun with soft shadows, hundreds of lamps, physically based materials lit by the sky, ambient occlusion (GTAO), reflections, haze with shafts of light, bloom, and the AgX or ACES tone curve.
Things that are outside of the view or completely behind walls are not drawn.

Large textures come in steps: a small version is there at once, finer ones when somebody is near enough to see them. When they take more than 40 % of the memory of the card, far ones give it back.

## Sky and time of the day

<!-- game -->
```python
def start():
    real_sky(clouds=0.4, dust=1)
    hour(18.5)                   # the sun of half past six in the evening
    auto_exposure(0.6)           # the picture adapts to the light as an eye does
    camera(0, 2, 8, 0, 2, 0)
```

- `real_sky()` works out the sky from the air of the earth and the place of the sun: blue at noon, orange in the evening, stars at night. Far things take the colour of the sky behind them. Clouds have a body between 1200 and 2700 metres, throw
  shadows on the ground, and one can fly through them.
- `sky_picture("place.hdr")` takes a panorama instead (`.hdr` up to 8192 pixels wide, or an ordinary picture twice as wide as high). It is the sky, the light on everything and what mirrors in paint and glass. Its sun is found and throws
  sharp shadows. With `ground=1.6`, the height of the camera that took it, the lower half becomes a real ground; an object with `shadow_catcher = True` shows only the shadows of the scene on it.
- `sky(top, bottom)` and `background(color)` are simple coloured skies. They look on the screen exactly as they were given.
- `fog()` lies between two distances, `haze()` is air in which light can be seen. Lamps light the haze, too.

## Weather

- `rain(0.6, wet=0.8)`: drops and rings; what soaks up water gets darker, everything shines more, puddles mirror. `wet()` is the ground after the rain.
- `weathering("snow", 0.7)`, also `dust` `sand` `moss` `ash` `frost`: a cover on everything that faces up, thick where a surface is flat, in patches where it slopes. It stays on an object that moves. `weathered = False` keeps one clean.

Both are everywhere under the sky: the engine does not know what stands under a roof.

## Look and lens

| | |
|---|---|
| `film("agx", contrast=1.2, saturation=1.2)` | the tone curve: how the brightness of the scene becomes colours of the screen |
| `look("cinema", 0.8)` | a colour grade: `cinema` `blockbuster` `golden` `nordic` `faded` `bleach` `noir` `night` `vivid`, or a 3D table of another program: `look("looks/mine.cube")` |
| `lens(flare, streaks, fringe, halation)` | reflections of lamps, the long lines of anamorphic lenses, coloured edges, the red glow of film |
| `depth_of_field(distance, blur)` `motion_blur(0.5)` | a lens and a shutter |
| `bloom` `vignette` `ambient_occlusion` `reflections` `exposure` | strength of single effects |

**The signature.** `signature(1)`, or *World → Vexa signature*, is the engine's own way with light; new projects begin with it, older ones stay as they were. It is no filter on top: it works on the light before the tone curve. The glow around what
shines keeps its colour and is deeper than the light itself, bright colours stay colours longer before they turn white, and shadows take a breath of the colour that the light around them lacks. A grey card stays grey. 0 is the neutral picture.

*World → Cinematic effects → Apply cinematic preset* sets all of it at once.

## Anti-aliasing

`smoothing(how, sharpness=0.6, level=0)`, or *World → Anti-aliasing* with the slider *AA level*:

| `how` | How it works | Good for |
|---|---|---|
| `"taa"` | gathers several frames | thin things, noise of light and rays; the usual one |
| `"tsr"` | gathers frames into a picture that is finer than the window | the sharpest of those that gather; needs more memory of the card |
| `"msaa"` | several points for the shapes in each pixel, the light worked out once | clean edges without any smear |
| `"ssaa"` | several points for everything in each pixel | the best picture, the slowest way |
| `"smaa"` | finds the edges in the finished picture | fast, stays as sharp as it was drawn |
| `"fxaa"` | the same, simpler | weak devices |
| `"off"` | every pixel as it was drawn | comparing |

`level` is 2, 4, 8 or 16. It means something else for each:

| | 2x … 16x | Without `level` |
|---|---|---|
| `"taa"` | how many frames, each a little aside, make up the picture. More is calmer, fewer smears less behind what moves | 16 |
| `"tsr"` | how many points are gathered for each pixel, in a picture up to twice as wide and high | 8 |
| `"msaa"` | how many points of the shapes a pixel has. Cards go up to 8, some phones to 4; 16 is 8 points in a picture 1.41 times as wide and high. What a card does not have becomes the next lower one | 4 |
| `"ssaa"` | how many points of the whole picture a pixel has; 16 is 4 times the width and the height, at most 7680 points wide | 4 |
| `"smaa"` `"fxaa"` | how far along an edge its ends are searched: more makes long, nearly level edges smoother | 8 |

With MSAA everything that is not a shape (holes in leaves, letters, panes) is smoothed as with SMAA. The upscalers of the next section smooth by themselves.

## Upscaling

`upscaling(by, size)` draws the scene with fewer points and makes it large again out of several frames. `size` is the part of the width and height: 0.67 is the usual *quality*, 0.5 *performance*. At 1 it only smooths, up to 2 it draws more points
than the window has.

| `by` | Made by | Works on |
|---|---|---|
| `"vexa"` | the engine | everything |
| `"dlss"` | NVIDIA | GeForce RTX, Direct3D 12; only in a Vexa that was [built with DLSS](../DLSS.md) |
| `"fsr"` | AMD, Arm | most cards with Direct3D 12; with Vulkan, also on phones of every make, as Arm ASR |
| `"xess"` | Intel | most cards, Direct3D 12 |
| `"gsr"` | Qualcomm | phones |

The libraries lie in the folder `upscalers` beside the program; the export adds them to a game (*FSR, XeSS: Include in the game*). What a computer does not have is replaced by the engine's own way.

## Frame generation

```python
most = most_frame_generation("dlss")      # 0: not here, 2: RTX 40, more: RTX 50
if most:
    frame_generation("dlss", times=most)
elif most_frame_generation("fsr"):
    frame_generation("fsr")
```

The libraries of AMD and NVIDIA make pictures between two frames of the game, from the depth and the motion of everything in them. Text and menus are drawn anew on top, so they stay sharp. `times` is how many pictures are shown for each frame of the game.

| | DLSS Frame Generation | FSR Frame Generation |
|---|---|---|
| Cards | GeForce RTX 40 (2x), RTX 50 (more; the library says how many) | most cards |
| Needs | Windows, Direct3D 12, a Vexa [built with DLSS](../DLSS.md), *Hardware-accelerated GPU scheduling* | Windows, Direct3D 12 |
| Pictures for each frame | 2 to the most of the card | 2 |

- `shown_fps()` counts the pictures in the window. The game itself still works at its own rate.
- Use it when the game already does 50 to 60 frames. It answers the hand a little later, because a frame has to wait for the picture before it.
- It works in the window of a game, not in the view of the editor. *File → Export → Frame generation* switches it on for a finished game without a line of script.

Measured with a GeForce RTX 4070 in a flight simulator at 1920 × 1080 with ray tracing: 44 pictures in a second without it, 77 with FSR, 75 with DLSS.

## Ray tracing

For cards with ray queries on Vulkan and Direct3D 12, also in phones: with `phone_quality("pc")` all of it is as on a PC, with the lighter settings of a phone fewer rays are sent. It is independent of the quality: `ray_tracing(level)`, the toolbar, or *Settings → Graphics*.

| Level | What rays do |
|---|---|
| `"off"` | nothing; shadow maps and the picture on the screen do the work |
| `"minimum"` | shadows of the sun: sharp where things touch, softer with the distance |
| `"medium"` | also reflections of what is not on the screen, shadows of the 4 most important lamps without a shadow map, light of rooms (it goes on from wall to wall) |
| `"high"` | also light that surfaces throw at each other, shadows of all lamps, 2 rays to the sun |
| `"ultra"` | a bounced ray for every pixel, 4 rays to the sun, reflections of rougher surfaces |
| `"path"` | path tracing: the light is followed over four surfaces from every pixel. For strong cards and films |

Every part has a switch of its own, whatever the level is: `ray_option("reflections", True)`. Without calling `ray_tracing()` it is *High* with the quality *Ultra*, otherwise off.

| Part | |
|---|---|
| `sun` `lamps` `reflections` `light` `rooms` | what the levels are made of |
| `haze` | shafts of light from the sun and lamps in the haze |
| `mirrors` | mirrors in mirrors |
| `glass` | glass and water mirror what is not on the screen |
| `corners` | ambient occlusion by rays |
| `soft_lamps` | soft shadows of all lamps |

The last five belong to no level. Figures that move by bones are seen by the rays, too, up to 250 000 points within 60 metres.

## Mirrors

Without ray tracing, smooth surfaces mirror what is on the screen, and beyond that a cube that shows the surroundings (from *Medium* on). For an exact mirror set `flat_mirror = True` on a plane or box: the scene is drawn a second time from
behind that surface, for ice, polished floors and glass fronts. One such surface at a time, the nearest; it costs about as much as the scene without its shadows.

## A settings menu for the player

```python
quality("high")
upscaling("dlss", 0.67)
smoothing("taa", level=16)
ray_tracing("medium")
fullscreen(True)
```

All of these work at any moment. `quality()`, `ray_tracing()` and `fullscreen()` without an argument say what is set. Keep the choice with `save_game("settings", {...})`.

## Saving time

From the cheapest change for the eye to the most visible one:

1. Upscaling at 0.67.
2. `shadows(True, size=…)` no larger than needed; a smaller size also makes shadows finer.
3. Ray tracing one level lower, or single parts off.
4. Quality one level lower.
5. Fewer lamps with shadows: `lamp.shadow = False`.
6. Frame generation, once the game does 50 frames.

*Window → Rendering statistics* shows how long each part of the picture takes.
