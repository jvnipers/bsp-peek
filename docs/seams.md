# Seam natives

What the natives in [`seam.inc`](../include/bsppeek/seam.inc) tell you, and what they leave out.
Arguments and return values are in the `.inc`. What a pixelsurf or a head bounce _is_: the [FKZ movement docs](https://docs.femboykz.com/movement/).

| You want to know                          | Native                                   |
| ----------------------------------------- | ---------------------------------------- |
| which heights on a wall are worth testing | `BSP_SeamCandidates`                     |
| does a pixelsurf catch here?              | `BSP_SeamCatch`                          |
| does a head bounce?                       | `BSP_HeadSeamCatch`                      |
| does a texturebug?                        | `BSP_TexturebugCatch`                    |
| can you pixelwalk here?                   | `BSP_PixelwalkCatch`, `BSP_PixelwalkEnd` |
| where on the whole map are all of these?  | [`BSP_OverlayStart`](#the-whole-map)     |

Every test moves a hull with the engine's own movement traces, so the answer includes brush order, displacements, props and brush entities.
Pass `surfFix` to test with gokz-momsurffix's movement instead.

"Head seam" in the names means head bounce. ε is 1/32u, the distance the game keeps you off everything you hit.

## One wall

1. `BSP_SeamCandidates` gives the heights where the wall changes.
2. Call the tests you care about at each height.

### Pixelsurf and head bounce

Both try a grid of speeds, heights and distances to the wall. One tick that holds the hull's height is enough to count.

| You get back                | Means                                                                                                                         |
| --------------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| `speed`                     | the slowest and fastest that caught, rounded outward to the grid. Some in between may not catch                               |
| `BSPP_CATCH_STANDING`       | a standing hull catches. Without it, only a ducked one                                                                        |
| `BSPP_CATCH_WALL_NON_AXIAL` | a slanted wall. With gokz-momsurffix the hover lasts [a tick or two](https://docs.femboykz.com/movement/pixelsurf#momsurffix) |
| `BSPP_CATCH_WALK_IN`        | no fall catches here, only [walking in](https://docs.femboykz.com/movement/pixelsurf#walk-in-instead)                         |

- One height can be both a pixelsurf and a head bounce, at different speeds.
- An overhang isn't a head bounce: a plain ceiling doesn't count.

### Texturebug

Tests the height as the bottom edge of a box brush, the world's or an unrotated brush entity's. Props never count.
`info` gives the box's height and the distance to the wall it was tested at.

### Pixelwalk

Counts when a hull stands at the closest distance a player can get to the wall, and doesn't stand 1u further out.
`info` gives how wide the strip is and where the feet rest.

| Wall            | Closest distance tested                                                                                             |
| --------------- | ------------------------------------------------------------------------------------------------------------------- |
| facing ±X or ±Y | one float step (more [just past a power of two](https://docs.femboykz.com/movement/in-depth/stuck#coordinate-stop)) |
| a prop's        | 0.9 ε, as close as a [creep](https://docs.femboykz.com/movement/in-depth/getting-on#creep) gets                     |
| leaning back    | just past the first distance that stands                                                                            |
| any other       | two float steps                                                                                                     |

- **`BSPP_CATCH_EXACT`:** it only stands exactly on the wall's plane, or closer to a prop than a creep stops, so only a teleport gets there.
- **`BSP_PixelwalkEnd`** finds those at the end of an edge another brush covers.
- A spot that only holds you because you're stuck doesn't count.

## The whole map

An overlay pass runs the tests along every wall edge of the map, for one set of movement values.

1. `BSP_OverlayStart` picks the values and where to begin. It returns -2 while the edges are still being collected: call it again later.
2. `BSP_OverlayStep` each frame, with the time you can spare.
3. `BSP_OverlayKinds` reads what was found so far.

| Native               | For                                                     |
| -------------------- | ------------------------------------------------------- |
| `BSP_OverlayNearest` | testing the spots near a player next                    |
| `BSP_OverlayQueue`   | more sets of values, tested while the server hibernates |
| `BSP_WallEdgePoints` | the edges themselves, to run your own tests on          |

While the server hibernates no frames run, and BSP-Peek carries the pass on by itself.
Passes are saved in `data/bsppeek/overlay/<map>`, finished or not, and go on from there when you start with `useCache`.
Doors and breakables count as they stood when tested.
All plugins share one started pass: starting other values switches it for everyone.

### Wall edge points

Edges come from:

- world brushes and displacements
- `func_brush`, `func_wall`, `func_wall_toggle`, `func_conveyor`, `func_button`, `func_rot_button`, `func_breakable`, `func_door`, `func_door_rotating`,
  `func_movelinear`, if solid, where they stand when the edges are collected
- static props, `prop_dynamic` and `prop_dynamic_override`, at their scale

Each point has bits that say what kind of edge it is, and so which tests it gets:

| Bit         | What it says                                                          | Tests                                                    |
| ----------- | --------------------------------------------------------------------- | -------------------------------------------------------- |
| `TOP`       | a wall face ends here. Without it, one starts here (a bottom edge)    | pixelwalk; a bottom edge gets head bounce and texturebug |
| `CONTINUES` | the wall goes on flush past the edge: a seam                          | pixelsurf, head bounce, texturebug                       |
| `NONWORLD`  | with `CONTINUES`: what goes on is a displacement, a prop or an entity |                                                          |
| `RESUMES`   | nothing flush above, but something higher up can still hold you       | pixelsurf                                                |
| `ROW`       | a row, level or nearly, inside a displacement or a prop's wall        | pixelwalk                                                |
| `RAMP`      | the top of a steep ramp or a wall leaning back                        | pixelsurf                                                |
| `LEDGE`     | the wall above is set back a little                                   | pixelwalk                                                |
| `END`       | the end of a top edge that another brush covers                       | exact pixelwalk only                                     |

## More

[In depth](seams-in-depth.md) has every test step by step, and the rules for which edges are listed.

The natives are in [`natives/seam.cpp`](../extension/natives/seam.cpp), the tests in [`bsp_seam.cpp`](../extension/bsp_seam.cpp),
the heights in [`bsp_seam_heights.cpp`](../extension/bsp_seam_heights.cpp),
the brush pairs in [`bsp_seam_brushes.cpp`](../extension/bsp_seam_brushes.cpp),
the edges from [`bsp_seam_edges.cpp`](../extension/bsp_seam_edges.cpp) on and the passes in [`bsp_overlay.cpp`](../extension/bsp_overlay.cpp).
