# Exporting games

*File → Export* makes a finished game for Windows (`.exe`), Linux or Android (`.apk`), on any of these systems, without the editor in it. From the command line:

```
vxengine --export windows|linux|android project.vxp [file] [--development|--release] [--certificate fingerprint]
```

**Contents:** [Settings](#settings) · [Development and release](#development-and-release) · [Signing](#signing) · [One file or a folder](#one-file-or-a-folder) · [The opening](#the-opening) · [Android](#android) · [What is not packed](#what-is-not-packed)

## Settings

| Setting | |
|---|---|
| Name, version, icon | *Raise the version with every export* counts it up after each export that went well |
| Opening picture | what is seen while the game loads |
| Maximum texture size | makes larger pictures smaller in the finished game, also those inside of `.glb` files; the project is not changed. Android: 2048 unless something else is chosen |
| Build | *Release* for players, *Development* for whoever makes the game: see below |
| Start in full screen | |
| Signature (Windows) | the certificate that signs the program |
| Files for (Android) | an `.apk` to install, an `.aab` for Google Play, or both |
| Graphics on the phone (Android) | *Light*, *Advanced* or the same as on a PC; a script can change it with `phone_quality()` |
| Files | one file, a folder, or by the size of the game |
| Upscaling (Windows) | what the game starts with; a script can change it with `upscaling()` |
| Frame generation (Windows) | off, automatic for the graphics card, FSR or NVIDIA DLSS: [Frame generation](rendering.md#frame-generation) |
| Include upscaler libraries (Windows) | FSR and XeSS, and DLSS when Vexa was [built with it](../DLSS.md); about 170 MB |

## Development and release

A **release** contains the game and nothing else. A **development** build is named *My Game Development* and shows in the game what it is busy with:

| PC | Phone | |
|---|---|---|
| Ctrl+F1 | three fingers | the next page: frame rate, the slowest 1 %, times of the processor and the graphics card, draw calls and triangles, with the last 240 frames as a graph; every pass of the card; the log; nothing |
| Ctrl+F2 | | records every frame for ten seconds into a table (`frames … .csv`) |
| Ctrl+F3 | four fingers | writes a report with all numbers, the last script error and the log |

The files lie in the folder `Development` beside the game, or with its saves when that folder cannot be written; on a phone in `Android/data/<package>/files/development`. `log.txt` is always written. When the program falls on Windows, a memory dump
(`crash … .dmp`) stays there, for Visual Studio or WinDbg. A script asks with `development()`, for shortcuts that players should not have.

Beside every finished game lies `My Game.build.json`: version, kind, the engine, the time, the SHA-256 of the file and who signed it. Keep it, do not publish it.

## Signing

*Settings → Signing* holds the keys. What is chosen there is used for every export until it is changed.

**Android.** An app has to be signed. Without a choice the editor makes an RSA key at the first export. A key of your own comes from a file: `.p12`, `.pfx`, `.jks` or `.keystore` (of Android Studio or `keytool`, in the form that is usual since 2017) or `.pem`. The
password is used once and not saved. *Save a copy* writes the key to another place. A key that is replaced stays in the settings folder under another name.

**Windows.** A certificate for code signing (`.pfx`, `.p12`) goes into the certificate store of your Windows user, and Windows signs with SHA-256 and the time of a public time server. The editor does not see the key. *Create test certificate* makes
one that only your own computer knows: Windows still warns other people. A certificate that Windows trusts is bought from a certificate authority. Without one a game is exported unsigned.

Nothing secret is written into the project, the game or a log.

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

- The app is signed with [your key](#signing). **Keep a copy of it:** Android takes an update only with the same key.
- **Google Play** takes an app bundle (`.aab`). It is checked with Google's `bundletool`. Up to 120 MB of files lie in the app itself, more go into a pack that is installed together with it (at most 1 GB). Google signs what people get; a key from a version before 0.6
  is no RSA key, then the editor makes another one only for sending (`upload_key.json`).
- It needs Android 8 and Vulkan 1.1.
- Pictures lie on the card in blocks (ASTC, a quarter of the room). What the card does not hold is kept in files instead of the memory.
- A game writes `log.txt` into `Android/data/<package>/files`: the graphics chip, memory, the time of a frame, errors. When a start did not come to an end, the next one uses smaller pictures and simpler light until the game has run for eight
  seconds.
- `on_phone()` tells a script where it runs; `use_pad(True)` shows a stick and buttons.

## What is not packed

- Files named in the settings of the project: `"leave_out": ["models/old.glb"]`.
- Materials of plugins that the game does not use.
- The folder of [`stream_world()`](worlds.md#a-country-larger-than-the-memory). Put it beside the finished program.
