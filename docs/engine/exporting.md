# Exporting games

*File → Export* makes a finished game for Windows (`.exe`), Linux or Android (`.apk`), on any of these systems, without the editor in it. From the command line:

```
vxengine --export windows|linux|android project.vxp [file]
```

**Contents:** [Settings](#settings) · [One file or a folder](#one-file-or-a-folder) · [The opening](#the-opening) · [Android](#android) · [What is not packed](#what-is-not-packed)

## Settings

| Setting | |
|---|---|
| Name, version, icon | *Raise the version with every export* counts it up after each export that went well |
| Opening picture | what is seen while the game loads |
| Maximum texture size | makes larger pictures smaller in the finished game, also those inside of `.glb` files; the project is not changed. Android: 2048 unless something else is chosen |
| Start in full screen | |
| Files | one file, a folder, or by the size of the game |
| Upscaling (Windows) | what the game starts with; a script can change it with `upscaling()` |
| Frame generation (Windows) | off, automatic for the graphics card, FSR or NVIDIA DLSS: [Frame generation](rendering.md#frame-generation) |
| Include upscaler libraries (Windows) | FSR and XeSS, and DLSS when Vexa was [built with it](../DLSS.md); about 170 MB |

## One file or a folder

A small game for a PC is one file. From 100 MB on it is a folder, which is copied as a whole:

```
My Game.exe                    the player with the icon of the game
CREDITS.txt, LICENSE.txt …     such files of the project
Content/manifest.json          title, version, and every pack with its size and the fingerprint of what is in it
Content/game.vxpak             scenes, scripts and settings
Content/models_000.vxpak       meshes and animations
Content/textures_000.vxpak     pictures, also those that were inside of models
Content/sounds_000.vxpak
Engine/LICENCES.txt            licences of the engine and its parts
Engine/Upscalers/              the libraries for upscaling and frame generation
```

What several files have in common, such as a texture that ten models carry, lies there once. A pack holds at most 512 MB. When a game is exported again, packs in which nothing has changed stay as they are, so a new version is usually only
`game.vxpak`. The game checks its packs at the start and names one that is missing or cut short. A `.vxpak` is a ZIP; its pieces are named by the SHA-256 of what is in them.

## The opening

A game opens with its picture, icon and name while it loads, then beside them the sign "made with Vexa". The export can leave that sign out, and a key or a click skips it. A game with NVIDIA DLSS also shows the names that its
[licence](../DLSS.md) asks for.

## Android

- The app is signed with a key that is made on your computer at the first export and stays in the settings folder. **Keep a copy of it:** Android takes an update only with the same key.
- It needs Android 8 and Vulkan 1.1.
- Pictures lie on the card in blocks (ASTC, a quarter of the room). What the card does not hold is kept in files instead of the memory.
- A game writes `log.txt` into `Android/data/<package>/files`: the graphics chip, memory, the time of a frame, errors. When a start did not come to an end, the next one uses smaller pictures and simpler light until the game has run for eight
  seconds.
- `on_phone()` tells a script where it runs; `use_pad(True)` shows a stick and buttons.

## What is not packed

- Files named in the settings of the project: `"leave_out": ["models/old.glb"]`.
- Materials of plugins that the game does not use.
- The folder of [`stream_world()`](worlds.md#a-country-larger-than-the-memory). Put it beside the finished program.
