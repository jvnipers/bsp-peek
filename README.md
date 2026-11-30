# BSP-Peek - SourceMod extension for BSP queries

Extension to expose engine-internal BSP/Collision data and disk-parsed BSP file lumps to SourceMod plugins.

Engine-internal:

- `CCollisionBSPData` (brushes, brush sides, box brushes, leaves, planes, nodes, submodels, areas, area portals)
- visibility / PVS (clusters, leaf visibility)
- `CDispCollTree` (displacements)
- static props (runtime VPhysics collision)
- world collision tracing (`BSP_TraceHull` - brushes + displacements + props)
- pixelsurf, head seam, texturebug and pixelwalk tests through movement's trace list (`BSP_SeamCatch`, `BSP_HeadSeamCatch`, `BSP_TexturebugCatch`, `BSP_PixelwalkCatch`, `BSP_PixelwalkEnd`),
  the heights to test on a wall (`BSP_SeamCandidates`), and the map's wall edges to run them on (`BSP_WallEdgePoints`)
- map-wide passes of those tests over the wall edges (`BSP_OverlayStart`), in steps and while the server hibernates, saved per map and movement values under `data/bsppeek/overlay`
- surface physics props / friction (`IPhysicsSurfaceProps`)

Disk-parsed BSP file lumps:

- entities
- texinfo
- texdata (material names, reflectivity)
- planes
- leaffaces
- leaf water
- worldlights
- static props
- brush models (bounds)
- vertexes
- faces
- edges, surfedges
- cubemaps
- header

Currently only supports CS:GO (x86)

MM:S 1.12+ SM 1.12+

For **Natives** see: [bsppeek.inc](/include/bsppeek.inc), which includes the topic files in [include/bsppeek/](/include/bsppeek/).

## Build

### Sources

Building the project requires:

- The repo to be cloned recursively (with submodules)
- SourceMod and Metamod:Source cloned at the repo root:

```bash
git clone --recursive https://github.com/jvnipers/bsp-peek
cd bsp-peek
git clone --recursive --depth 1 --branch 1.12-dev https://github.com/alliedmodders/sourcemod
git clone --depth 1 --branch 1.12-dev https://github.com/alliedmodders/metamod-source
```

### Docker

```bash
docker compose run --rm build
```

### Native

```bash
mkdir -p build && cd build
python ../configure.py --enable-optimize --targets=x86
ambuild
```

Required toolchain:

- **Windows**: Visual Studio Build Tools 2019+
- **Linux**: clang or gcc, with 32-bit libc and libstdc++ dev packages (`g++-multilib`, or `libc6-dev:i386 libstdc++-<ver>-dev:i386`)
- Both: Python 3.9+ and AMBuild 2.2+
