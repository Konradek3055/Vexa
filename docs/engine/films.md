# Films

A project can be a film instead of a game: *New project → Film or animation*, or *File → Convert to film*. The editor then has a timeline. A film is made with the same scenes, models, lights and scripts as a game.

**Contents:** [Timeline](#timeline) · [From Blender](#from-blender) · [Rendering](#rendering) · [Rendering without a window](#rendering-without-a-window) · [Films inside of games](#films-inside-of-games)

## Timeline

| Track | |
|---|---|
| Cameras | place, direction, field of view, focus and blur of the lens; one can look at an object. **+** in the small picture of the camera puts it where the view is |
| Cuts | which camera is seen, hard or as a travel from one to the next |
| Keys | places, colours, lights, everything of objects, cameras and the world. With the red dot on, whatever you move gets a key. The way to the next one is even, slow, jumping, bouncing …, or a curve you draw |
| Clips | animations of a model that blend into each other |
| Sounds, titles, curtain | sound files, text, fades |

*Record physics* turns falling and rolling things into keys.

`Space` plays, the arrows go by a frame (Shift: ten), `Ctrl` and the arrows from key to key, `Home` and `End`, `K` makes a key.

## From Blender

*New project → Film or animation → Blender animation*, a `.blend` file dropped on the list of projects, *File → Import Blender animation*, or `vxengine --animation scene.blend film.vxp`.

The scene becomes one model with one animation. Cameras with their movement, lens and depth of field, cuts from markers, lamps, sun, background, length, frame rate and size come along. With Blender installed it works out everything, also
constraints, drivers and simulations of objects; without it the file is read here, with the limits listed in [Models and materials](models.md#importing-models). When the `.blend` is saved again, the model follows and what was changed in
the film stays.

## Rendering

*Render video* writes:

| Format | Made by |
|---|---|
| MP4 with H.264, H.265 or AV1 | the encoder of the graphics card (NVIDIA, AMD, Intel), else the processor |
| GIF, AVI, PNG or JPG pictures with a WAV | the engine |
| ProRes (`.mov`), VP9 (`.webm`), FFV1 (`.mkv`) | ffmpeg on the PC, or `ffmpeg.exe` beside the program |

| Render mode | |
|---|---|
| *Classic* | every frame is put together from 1 to 256 pictures inside of its shutter time: smooth edges, real motion blur and blur of the lens. Nothing is taken from other frames, so nothing smears |
| *Real-time* | draws as a running game does, many times faster. *Cinematic* gives it what a game has no time for: more points, rays for every pixel; *as in the game* is exactly the picture of the viewport |

- **Rate control**: a constant quality, a bitrate, or the size the file may have. Key frame interval, colour depth (8 or 10 bit for H.265 and AV1), encoding speed and the bitrate of the sound have their own rows.
- **Ray tracing** has the same levels and parts as in a [game](rendering.md#ray-tracing). Path tracing wants 64 pictures for a frame or more.
- A frame is ready when more pictures change nothing one can see, so *samples* is only the most it takes. Quiet parts of a frame are left alone while others are worked out further, and a frame in which nothing is different from the one before is
  not made again.
- *Reduce load* rests between the pictures: a quieter computer, about 60 % more time.
- A long MP4 is written in short parts and put together at the end. When the program or the computer stops, *Resume the interrupted render* goes on, as long as project and choices have not changed.
- Several videos can wait in a list, and the computer can turn itself off afterwards.

## Rendering without a window

```
vxengine --film film.vxp "Film 1" out.mp4 --size 3840x2160 --fps 60 --samples 64 --codec h265 --bits 10 --rays high
```

| Switch | |
|---|---|
| `--size 1920x1080`, `--fps 30`, `--samples 32` | size, frame rate, the most pictures for a frame |
| `--from s`, `--to s` | only a part |
| `--render classic\|realtime\|preview` | the render mode |
| `--rays LEVEL`, `--ray-options haze,mirrors` | ray tracing and its parts |
| `--codec h264\|h265\|av1`, `--bits 10`, `--encoding fast\|normal\|slow` | the encoder |
| `--bitrate Mbit/s`, `--megabytes 50`, `--key-frames s`, `--sound-bitrate kbit/s` | the size of the file |
| `--effort draft\|fast\|good\|best\|all` | how sure it has to be that a frame is ready; `all` makes every picture |
| `--gentle`, `--resume` | less load; go on with an interrupted film |

The ending of the file chooses the format; `.png` and `.jpg` write a picture for every frame, `.wav` only the sound.

## Films inside of games

```python
def start():
    play_film("Intro")

def on_film_end(name):
    if name == "Intro":
        load_scene("level 1")
```

`play_film(name, loop=False, start=0, camera=True)`; with `camera=False` the game keeps its own camera, for doors, machines and other movements made on the timeline.
