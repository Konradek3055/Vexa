# The project file `.vxp`

A project is one JSON file. Models, pictures and sounds lie beside it, or inside of it under `assets` (base64). It can be read, written and compared with any tool, and by AI programs.

```json
{
  "format": "vx-project", "version": 1, "name": "My game", "kind": "game",
  "settings": {"start_scene": "main", "screen_width": 360},
  "scenes": {
    "main": {
      "environment": {
        "real_sky": true, "clouds": 0.4, "sun": [-0.5, -1, -0.35], "sun_color": "#fff4e0", "sun_power": 1,
        "fog": null, "haze": 0.003, "shadows": true, "shadow_size": 25, "exposure": 1, "gravity": 20,
        "camera": {"pos": [0, 6, 12], "target": [0, 0, 0], "fov": 60}
      },
      "entities": [
        {"id": 2, "name": "Player", "shape": "capsule", "pos": [0, 1.5, 0], "rot": [0, 0, 0], "scale": [1, 2, 1],
         "color": "#42a5f5", "roughness": 0.3, "body": "dynamic", "tag": "", "parent": 0,
         "script": "Player, Health", "props": {"speed": 6}}
      ]
    }
  },
  "scripts": {"main.vx": "def start(): ...", "player.vx": "class Player(Behaviour): ..."},
  "assets": {}
}
```

| Part | |
|---|---|
| `kind` | `game` or `film` |
| `settings` | see below |
| `scenes` | their `environment` and `entities` |
| `scripts` | the text of every script by its file name |
| `graphs` | blueprints and blocks by their names; described in `src/app/visual.h` |
| `materials`, `prefabs`, `animators`, `films` | by their names |
| `assets` | files inside of the project: name → base64 |

## Settings

| Key | |
|---|---|
| `start_scene` | the scene with which the game starts |
| `screen_width` | units of the 2D screen |
| `internet` | hosts from which the game may [download](worlds.md#files-from-the-internet) |
| `leave_out` | files that an export leaves out |
| `upscaler`, `scene_size` | upscaling of the finished game |
| `frame_generation`, `frame_generation_times` | `off`, `auto`, `fsr` or `dlss`; pictures for each frame |

## Entities

`pos`, `rot` and `scale` are lists of three numbers, `parent` is the `id` of another entity (0: none), `script` names one or more behaviour classes, `props` are their fields. Everything else has the name of the
[field in scripts](reference.md#fields-of-objects): `mass`, `texture`, `emissive`, `light`, `trigger` …

## Environment

The names follow the functions of the [reference](reference.md#sky-light-and-weather):

| | |
|---|---|
| Sky | `real_sky` `dust` `clouds` `sky_top` `sky_bottom` `sky_picture` `sky_turn` `sky_power` `sky_sun` `sky_ground` `sky_ground_size` `sky_light` |
| Light | `sun` `sun_color` `sun_power` `sun_disc` `ambient` `local_light` `shadows` `shadow_size` |
| Air and weather | `fog` (`[color, near, far]` or `null`) `haze` `haze_falloff` `haze_level` `rain` `wet` `weathering` `weathering_amount` `weathering_scale` |
| Picture | `signature` `afterglow` (an object: `quality` `strength` `distance` `speed`) `exposure` `auto_exposure` `tone` `contrast` `saturation` `grain` `look` `look_power` `bloom` `bloom_threshold` `vignette` `ssao` `reflections` `surface_life` `flare` `streaks` `fringe` `halation` `focus` `focus_blur` `motion_blur` |
| Anti-aliasing | `smoothing` `smoothing_level` `sharpness` |
| Other | `gravity` `camera` `screen_width` |

What is missing has its usual value. Newer versions of the engine read older projects.
