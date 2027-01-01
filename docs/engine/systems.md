# Afterglow, Megalith, Continuum

Three parts of VX Engine are its own work from the ground up and have names of their own. They are at work in every project; nothing has to be switched on by its name.

## Afterglow: dynamic lighting

Lamps, things that glow, light that bounces and ray tracing are one system. A strip that glows is a line of light and lights the room as one; every lamp can throw shadows, sharp where
something touches the ground and soft far away from it. With a card that traces rays, shadows, mirrors and bounced light are exact; without one the same scene is lit with maps and with what is on the screen.
Shapes for the rays are kept as long as nothing in them moves, so that figures and machines at rest cost nothing.

Script: `ray_tracing()`, `reflections()`, `ambient_occlusion()`, `sky_light()`, objects with `light=` or `emissive=`. More: [The picture](rendering.md), [lights](models.md#lights).

## Megalith: adaptive geometry

Models go in as they are. In the background Megalith makes up to three simpler versions of every mesh, the largest first and on several cores, and takes for each object and each frame
one whose difference stays about a pixel, or less on "Ultra". What stands behind something large is found on the processor before anything is drawn, and is left out.
Nothing is guessed from the frame before, so nothing appears late. There is nothing to call.

## Continuum: world streaming

A ground of hundreds of kilometres from pictures and heights in a folder, with houses, woods and street lamps, read beside the game while the camera moves, and a country filled
with models from one small picture. The zero of the world can go along with the player, so that numbers stay exact far from home.

Script: `stream_world()`, `cover()`, `world_origin()`, `stream_state()`. More: [Large worlds](worlds.md).
