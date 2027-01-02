# Seam natives in depth

How each test decides, and how the map's edges are picked. To just use the natives: [Seam natives](seams.md).
The physics: [seams](https://docs.femboykz.com/movement/in-depth/seams), [getting stuck](https://docs.femboykz.com/movement/in-depth/stuck) and
[traces](https://docs.femboykz.com/movement/in-depth/traces) on the FKZ docs site.

ε is `DIST_EPSILON`, 1/32u. A head bounce is what the natives call a head seam (`BSP_HeadSeamCatch`, `BSPP_OVERLAY_HEADSEAM`).

Every test runs movement's own traces, through the trace list movement uses, so world brushes, displacements,
props and brush entities need no rules of their own, and test order comes from the engine.
With `surfFix` the seam tests run the traces gokz-momsurffix's `TryPlayerMove` would instead.

## Heights to test

`BSP_SeamCandidates` lists the heights where the wall column changes:

- tops and bottoms of the brushes the hull can touch;
- tops of brush faces leaning back the way the wall faces: a ramp the wall rises from, or the wall itself;
- displacement vertices;
- prop and entity bounds, and collision mesh corners;
- the brushes of brush entities, where the entity stands;
- wherever a ray into the wall meets another surface, entity or face, found down to neighbouring floats.

## Pixelsurf

`BSP_SeamCatch` puts a hull against the wall just above the height, over a grid of gaps, heights and speeds:

1. **Arrival:** first it runs the tick that arrives there: from one tick's travel above the seam, pressing into the wall,
   ending off the ground within 2ε above the seam.
2. **Hover:** then the tick at the seam. It counts when:
   - the first trace stops on a floor at fraction 0;
   - the second, level, neither starts solid nor hits a face leaning out over the hull;
   - the rest of the tick's moves keep the hull's height (a floor that isn't flat slides it up or down);
   - a 2u trace down from where the tick ends finds no ground.

A hover resets the velocity, so a one-tick hover counts. Stance bits come from the same grid.

- **Walk-in only** (`BSPP_CATCH_WALK_IN`): the arrival reaches the feet ε up with the hull ε off the wall, from any hull ε or
  further out, only because it is aimed there: a fall all but never ends a tick at that one height. [Walking in](https://docs.femboykz.com/movement/in-depth/getting-on#walking-in)
  does, and so do [planned hops](https://docs.femboykz.com/movement/in-depth/getting-on#exact-height).
  A seam that holds only from there gets this bit, most often a flat displacement's row.
- **Slanted walls** (`BSPP_CATCH_WALL_NON_AXIAL`): the wall stopping the hull isn't axial. With gokz-momsurffix such a hover
  lasts a tick or two ([MomSurfFix](https://docs.femboykz.com/movement/in-depth/momsurffix)).
- **Speed:** `speed` runs from the grid speed below the slowest that hovered to the one above the fastest,
  so it can include grid speeds between them that didn't. Test order changes with speed ([speed and test order](https://docs.femboykz.com/movement/in-depth/getting-on#speed)),
  so one height can be both a pixelsurf and a head bounce.
- **Push into the wall:** both seam tests scale the ducked hull's push by 0.34 (its maxspeed is 0.34 of itself),
  and by a quarter after a rise of 140 u/s or less, where `CategorizePosition` leaves surface friction at 0.25,
  before air acceleration's 30 u/s cap ([head bounce push](https://docs.femboykz.com/movement/in-depth/head-bounce#push)).

## Head bounce

`BSP_HeadSeamCatch` runs the same grid for a rising head, with the hull's top under the seam. It counts when:

- the first trace stops on a ceiling at fraction 0;
- the second, level, neither starts solid nor hits a surface facing up;
- a 2u rise from the start meets no ceiling: under an overhang the rise stops on a plain ceiling instead.

## Texturebug

`BSP_TexturebugCatch` tests the height as a box brush's bottom edge ([texturebug](https://docs.femboykz.com/movement/in-depth/texturebug)):

- **Where:** only where the bottom of a box brush, the world's or an unturned brush entity's, is at that height on that face.
  A fall past the edge in a tick that started higher, or past the box's top too, stops the same way, and would list the one
  seam at other heights. A prop's face gives none.
- **Hull:** the first float step off the face where it starts clear (more in a coordinate-stop band, [coordinate stop](https://docs.femboykz.com/movement/in-depth/stuck#coordinate-stop)),
  never starting within 2u of ground: the tick before would have landed it.
- **Tries:** the hull's top passing the edge this tick, at a few fall speeds and heights, pushing into the face across the window.
- **Counts when:** that move gets a floor at fraction 0 above the feet, the box's top. So brush order counts.
- **Returns** in `info` the brush's height (that top minus the edge) and the gap.

## Pixelwalk

`BSP_PixelwalkCatch` tests the height as a pixelwalk ([pixelwalk](https://docs.femboykz.com/movement/in-depth/pixelwalk)):

1. **The face:** found with a hull 1u above the feet (lower, a ramp rising into the wall is in the way),
   from 0.1u in front of the point to 1u behind it (a face further out holds a strip of its own),
   turned or leaning out at most about 2.6°, leaning back at most as far as a ramp.
   - A prop's face, which here means anything that collides through vphysics (`SOLID_VPHYSICS` brush entities too),
     is taken 1/32u behind where the hull meets it: a vphysics hit reports another plane.
   - A `SOLID_BSP` brush entity reports its model's plane, moved here by its origin.
2. **The hull:** its feet 1/32u above the height, the gap running from the hull's nearest edge to the face's plane
   (on a face leaning out, the top edge).
3. **Stands** where:
   - a zero-length trace doesn't start solid: a hull touching a cover, a face flush over the edge, is stuck, though the 2u trace hits;
   - the 2u trace down `CategorizePosition` runs meets a plane with normal z 0.7 or more;
   - from there, its on-ground trace, 20u (2u + the default step size), meets one within 0.1u.

   The quadrant traces `CategorizePosition` adds after a steep hit aren't run, and a spot that holds the hull only while
   stuck ([pixelwalk](https://docs.femboykz.com/movement/in-depth/pixelwalk), "Stuck on the floor") doesn't count.

4. **Counts** where 1u further out the hull neither stands nor lands from 1u up, if it stands at the closest gap movement
   can leave it at:

   | Face                             | Closest gap                                                                                                                                                                                                |
   | -------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
   | on an axis, standing straight up | the first float step off where the zero-length trace is clear: one, or more in a coordinate-stop band ([coordinate stop](https://docs.femboykz.com/movement/in-depth/stuck#coordinate-stop))               |
   | a prop's                         | 0.9 ε past the closest gap where it is clear, where a creep stops ([creeping](https://docs.femboykz.com/movement/in-depth/getting-on#creep))                                                               |
   | leaning back                     | past the first gap that stands: right outside it the face wins the 2u trace's fraction-0 tie                                                                                                               |
   | any other                        | two float steps of the coordinates past the closest gap where it is clear: closer, movement's traces disagree on what is inside ([wall hang](https://docs.femboykz.com/movement/in-depth/stuck#wall-hang)) |

   The strip's width in `info` is the widest gap the standing or ducked hull stands at (on a face leaning back, at the edge's height).

5. **Else exact** (`BSPP_CATCH_EXACT`, width 0): exactly on a face standing straight up on an axis, or on a prop's two float
   steps past where it is clear ([seam stand](https://docs.femboykz.com/movement/in-depth/stuck#seam-stand)). Against a face that goes on over the hull, a hull there is stuck,
   so this holds only past a cover's end. A drop from 2u up must land there (not on a prop's face), and a 2u rise must move:
   exactly on a face every move can stop at fraction 0.

`info` also gives where the standing hull's feet rest, the ducked one's where only it stands.

`BSP_PixelwalkEnd` tests an `END` point, the end of a covered top edge. A hull exactly on the face slides from 17u off the
end to 17u along the edge. Between where it starts to be held (on ground or stuck) and where it starts to be stuck in the
cover is a strip. It counts when a hull in the strip's middle stands, lands from 2u up and moves rising 2u, and the top isn't
a floor 1u into the wall or 1u out. A prop's face gives none.

## Wall edge points

`BSP_WallEdgePoints` lists points about every `spacing` units along the horizontal edges of wall faces, where a seam can be.
They come from world brushes (a box brush's from its bounds, which CS:GO keeps for it in place of sides), from the brushes
of solid `func_brush`, `func_wall`, `func_wall_toggle`, `func_conveyor`, `func_button`, `func_rot_button`, `func_breakable`,
`func_door`, `func_door_rotating` and `func_movelinear` entities where each is when the points are built (not again when
one moves, toggles or breaks), from displacements, and from the collision meshes of static props, `prop_dynamic` and
`prop_dynamic_override` at the prop's scale.

| Edge                                                    | Listed                                                                                                                                                                                                                                                                                                                                 |
| ------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| a brush face's bottom edge                              | unless the point 1u in front of it and 1u under the edge is solid: a floor, or a seam buried in other brushes. The edge is cut where a flush face on the same plane starts or ends along it, one that ends at the edge's height or crosses it (a pillar through a trim): a flush stretch can be a few units wide                       |
| a brush face's top edge                                 | unless a world brush starting at the edge carries the wall on above it, flush within 1/4u: that brush's bottom edge has the seam. Where nothing is flush above, a hull over the edge closing the last 1u to the face's plane can still meet something that holds it, the plane starting again higher up or an overhang (`RESUMES`)     |
| a displacement's top edge                               | a side of one triangle only, on a wall, where a face carries the wall on above it, unless a world brush's bottom edge is on the same plane there                                                                                                                                                                                       |
| a row inside a displacement wall                        | where the triangles above and below meet, within 0.3 of level, as a bottom edge, each point at the row's height there (`ROW`); and a row's end, facing along the row: a hull meets the sheet edge-on there                                                                                                                             |
| a displacement wall's bottom border                     | a side of one triangle only, within 0.3 of level, as a bottom edge: a head meets a thin sheet's underside                                                                                                                                                                                                                              |
| a wall a displacement wall meets                        | 2u of that wall at each row and bottom border reaching it (`ROW`)                                                                                                                                                                                                                                                                      |
| a prop's top edge                                       | under a displacement, prop or entity, never under a world brush, where a prop doesn't hover ([entities and props](https://docs.femboykz.com/movement/in-depth/seam-kinds#entities))                                                                                                                                                    |
| a row inside a prop's wall face                         | a level row between coplanar triangles, as a bottom edge (`ROW`)                                                                                                                                                                                                                                                                       |
| a prop wall face's bottom edge                          | as a bottom edge                                                                                                                                                                                                                                                                                                                       |
| a ledge, for pixelwalks                                 | a brush face's top edge where the face above is set back 0.25 to 1u, or by more than the vertices' float noise and under 1/64u; under a wall within 1u, a displacement floor's open side and a displacement wall top's end, where a hull straddling the sheet stands on its top (`LEDGE`)                                              |
| a ramp's top, for pixelwalks                            | the top edge of a brush, displacement or prop ramp (normal z 0.3 to 0.7) and of any face leaning back, props included and under a world brush too; a displacement's top whose triangle reaches out past it by more than float noise, as a sheet vbsp welded onto the wall above; every row inside a displacement leaning back (`RAMP`) |
| a covered top edge's end, for exact-position pixelwalks | the ends of a top edge, not a prop's, that a face covers flush above, where no top edge on the same line goes on past it (`END`)                                                                                                                                                                                                       |

- A displacement sheet collides on both sides: its wall edges are listed facing back too, where a standing hull fits behind it.
- A prop mesh's winding isn't reliable, and combined props hide faces inside others, so a face's front is the side a ray meets it from.
- A `SOLID_VPHYSICS` entity collides through the vcollide vbsp builds, with some sides 0.5u in ([entities and props](https://docs.femboykz.com/movement/in-depth/seam-kinds#entities)).
  Which ones isn't in the BSP, so each edge is measured with small box traces against that entity alone, and moved to where
  movement meets it. A top edge moved down carries the pixelsurf of a flush face above it; a bottom edge moved up is tested
  only for head bounces and texturebugs, its floor being lower.
- Edges under 1u long are left out. Displacements come from the engine's reader only: none while `BSPP_SELFTEST_DISP` is clear.
- Whether a face goes on flush past an edge is measured the same way, with a small box, which meets a vphysics model where
  movement does (a ray meets the brush); on a leaning wall, where the face would be at that height.
  Past a bottom edge it is measured 1u and 1/4u under it.
- Each point stands for a stretch of its edge, whose ends come with it: touching stretches make one line.

## Overlay passes

A pass runs the tests at every point for one set of movement values: tick interval, gravity, airaccelerate, maxspeed and `surfFix`.

1. **Points:** the first `BSP_WallEdgePoints` call per map and spacing starts building them from the engine's Think,
   up to 2 ms a frame while the server is awake and up to 0.25 s a frame while it hibernates.
   Until they are built, it and `BSP_OverlayStart` return -2.
2. **Order:** nearest the origin given to `BSP_OverlayStart` first. `BSP_OverlayNearest` moves the untested points nearest
   another origin to the front.
3. **Running:** `BSP_OverlayStep` runs the pass for as long as the plugin gives it. While the game server hibernates,
   by the engine's own flag, no game frame runs: BSP-Peek runs the pass from the engine's Think, then each set of values
   queued with `BSP_OverlayQueue`.
4. **Tests:** each point gets the tests its bits call for:

   | Point                            | Tests                                      |
   | -------------------------------- | ------------------------------------------ |
   | `END`                            | `BSP_PixelwalkEnd` only                    |
   | `TOP` or `ROW`                   | `BSP_PixelwalkCatch`                       |
   | `CONTINUES`, `RESUMES` or `RAMP` | `BSP_SeamCatch`                            |
   | a bottom edge, or `CONTINUES`    | `BSP_HeadSeamCatch`, `BSP_TexturebugCatch` |

5. **Side walls:** where the face goes on behind a side wall, a hull against a point can be inside that wall and miss what
   the next stretch on its edge catches. When a slice of a hull against the face starts solid at the edge (just above it for
   pixelsurfs and pixelwalks, just under it for the rest), those kinds are tested again with the point moved 8u, then 16u,
   toward that stretch, which the hull still covers. What a point catches this way counts for its own neighbours too.
   A pixelsurf also counts as a walk-in there, and a pixelwalk as an exact one.
6. **Saving:** a pass stays for the map and is saved under `data/bsppeek/overlay/<map>`, per version of the tests
   (`kVersion` in [`bsp_overlay.cpp`](../extension/bsp_overlay.cpp)), spacing, values and wall edge points,
   when it finishes or the map ends (never over a file that has more).
   `BSP_OverlayStart` with `useCache` loads it.
   Saving a finished pass deletes the map's files of other BSP versions, test versions and edge points that weren't used
   for 30 days (loading a file counts as use, so servers on other builds can share the folder), and temporary files
   a crashed save left, after an hour.
