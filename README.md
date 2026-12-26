# BSP-Peek - SourceMod extension for BSP queries

Gives SourceMod plugins the engine's collision data and the map file's lumps,
plus pixelsurf, head bounce, texturebug and pixelwalk tests run through movement's own traces.

CS:GO (x86) only. Needs Metamod:Source 1.12+ and SourceMod 1.12+.

## Install

From the [latest release](https://github.com/jvnipers/bsp-peek/releases/latest), unzip
`bsp-peek-<linux|windows>--sm-<1.12|1.13>.zip` (the server's OS and SourceMod version) into the server's `csgo/` folder.
To build it yourself, see [BUILDING.md](/BUILDING.md).

Recompile plugins built against a 1.x or 2.0 include.

## What it gives

Natives are in [bsppeek.inc](/include/bsppeek.inc), which includes one file per topic:

| Include                                 | From         | Covers                                                                                                                                |
| --------------------------------------- | ------------ | ------------------------------------------------------------------------------------------------------------------------------------- |
| [data.inc](/include/bsppeek/data.inc)   | engine       | `CCollisionBSPData`: brushes, sides, box brushes, leaves, nodes, planes, submodels, areas, portals; visibility and PVS                |
| [disp.inc](/include/bsppeek/disp.inc)   | engine, file | displacements (`CDispCollTree`, the file as fallback)                                                                                 |
| [props.inc](/include/bsppeek/props.inc) | engine       | static props' runtime collision, world hull traces (`BSP_TraceHull`: brushes, displacements, props), surface properties               |
| [seam.inc](/include/bsppeek/seam.inc)   | engine       | seam tests, the heights to test on a wall, the map's wall edges, overlay passes saved under `data/bsppeek/overlay`                    |
| [lumps.inc](/include/bsppeek/lumps.inc) | file         | entities, texinfo, texdata, faces, edges, vertexes, leaf faces, leaf water, worldlights, static props, brush models, cubemaps, header |

How the seam tests and overlay passes work: [docs/seams.md](/docs/seams.md).
