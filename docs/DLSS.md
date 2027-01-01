# NVIDIA DLSS in Vexa

Vexa is open source (MIT). The SDK of DLSS is not: it belongs to NVIDIA and has its own licence, so it is not in this repository and not in the packages that are
downloaded. Whoever wants DLSS adds it to their own build. Everything else works without it: the upscaling of the engine, FSR and XeSS.

## Adding it

1. Read the licence: <https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt>. Only an adult can accept it, or somebody whose parent or guardian agrees.
2. `tools\get_dlss.bat` asks whether you accept it and fetches the SDK (version 310.9.16) into `external\dlss`. Git ignores that folder; do not commit it.
3. `build.bat`. It says "With NVIDIA DLSS", and the list of qualities in the editor has the entry NVIDIA DLSS on a GeForce RTX card with Direct3D 12.

## In the packages that GitHub builds

The workflow of the installers leaves DLSS out until the owner of the repository accepts the licence for it: *Settings → Secrets and variables → Actions → Variables → New repository
variable*, name `DLSS_LICENCE`, value `accepted`. From the next build on the Windows installer has DLSS, and every game exported from it with *DLSS, FSR, XeSS: Include in the game* has it, too.

## What the licence asks for, and what the engine does about it

| The licence | Vexa |
|---|---|
| Say that DLSS is used, with the marks of NVIDIA, on the splash screen, in the about box and in the credits | The launcher and Help → About the program show it. A game that finds `nvngx_dlss.dll` beside it names NVIDIA DLSS and NVIDIA GeForce RTX in its opening, for four seconds, on a ribbon at the side, while its own picture goes from coarse to sharp (`platform/desktop/splash.h`); no setting and no key turns it off. Add a line to the credits of your game yourself |
| The marks as NVIDIA wants them | The licence means the names; they are plain, still text. Their logo must not be drawn again or get effects, so the engine does not carry it. When NVIDIA has given you the logo for your game, save it as `external\dlss\nvidia_logo.png` before `build.bat`: the opening then shows it beside the names, unchanged |
| A sample of how the marks are used goes to NVIDIA at least two weeks before the release, and they approve it; no answer in ten working days means no | Yours to do before you publish a game with DLSS: nvidia-rtx-license-questions@nvidia.com, with a video of the start of the game |
| Tell NVIDIA before a commercial release: <https://developer.nvidia.com/sw-notification> | Yours to do: name, publisher, SDK (DLSS Super Resolution), platform, date, a link. Free games and the open source engine are not a commercial release; when in doubt, ask nvidia-rtx-license-questions@nvidia.com |
| Pass the library on only inside a program, unchanged, under terms that protect NVIDIA as much as its own | The licence text goes along as `NVIDIA-DLSS-LICENSE.txt` |
| Not for the SDK itself to be put under an open source licence | It stays outside of the repository |

## Frame generation

`nvngx_dlssg.dll` of the same SDK makes pictures between the frames (`frame_generation("dlss", times=2)`, see [Frame generation](engine/rendering.md#frame-generation)). It needs a GeForce RTX 40 or newer, *Hardware-accelerated GPU
scheduling* switched on in Windows and Direct3D 12; how many pictures a card can add is asked of the library, not guessed from its name. Two things are not in the engine: NVIDIA Reflex, so the
latency is that of the queue of the engine, and the display metering of the RTX 50, so the engine itself spaces the pictures evenly. More than 2 for each frame has not been tried by the authors
on a real RTX 50.

This is a summary by the authors of Vexa, not legal advice; the text of NVIDIA counts.
