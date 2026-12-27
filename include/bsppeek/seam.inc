#if !defined _bsppeek_included
    #include <bsppeek>
#endif
#if defined _bsppeek_seam_included
    #endinput
#endif
#define _bsppeek_seam_included

// Seam, texturebug and pixelwalk tests through movement's trace list, the wall edges to run them on, overlay passes, and brush order.
// The tests take sv_stepsize as 18. wallNorm and BSP_PixelwalkEnd's along are used flat and normalized:
// a native error unless finite and at least 0.001 long in x, y. wallPos, endPos, seamZ and edgeZ must be finite.

// Bits returned by BSP_SeamCatch, BSP_HeadSeamCatch, BSP_TexturebugCatch, BSP_PixelwalkCatch and BSP_PixelwalkEnd.
#define BSPP_CATCH_STANDING       1
#define BSPP_CATCH_DUCKED         2
#define BSPP_CATCH_WALL_NON_AXIAL 4     // the wall stopping the hull isn't axial (its normal is no axis)
#define BSPP_CATCH_EXACT          8     // for a setpos or teleport: BSP_PixelwalkCatch's hull stands only closer than a creep gets,
                                        // BSP_PixelwalkEnd tests only exactly on the face
#define BSPP_CATCH_WALK_IN        16    // BSP_SeamCatch: holds only with the feet exactly 1/32u up and the hull 1/32u off the wall,
                                        // a state no fall's tick starts in (most often a flat displacement's row);
                                        // a walk-in at that height reaches it

// Whether a seam at seamZ catches a player against the wall, by movement's own traces over a grid of arrivals:
// a tick falling from above it into the hover's start, then the hover. wallPos: on the face. wallNorm: the face's normal.
// speed: the vertical speeds the catches lie between,
// the grid speeds tested next to the slowest and fastest catching ones that didn't catch (0 and 6062 at the grid's ends; -1.0, -1.0 if none).
// start: origin and velocity of the first catch. surfFix: gokz-momsurffix runs (it replaces TryPlayerMove).
// Returns BSPP_CATCH_* bits, 0 none, -1 unavailable.
native int BSP_SeamCatch(const float wallPos[3], const float wallNorm[3], float seamZ, float tickInterval, float gravity,
                         float airaccelerate, float maxspeed, float speed[2], float start[6], bool surfFix = false);

// BSP_SeamCatch for a rising player's head.
native int BSP_HeadSeamCatch(const float wallPos[3], const float wallNorm[3], float seamZ, float tickInterval, float gravity,
                             float airaccelerate, float maxspeed, float speed[2], float start[6], bool surfFix = false);

// Sorted heights in zMin..zMax where the wall column changes (brush, displacement, prop collision mesh and brush entity edges,
// and where a ray into the wall meets another surface), and tops of brush faces leaning back the way the wall faces
// (ramps, walls leaning back), for BSP_SeamCatch and the other tests.
// It traces every unit from zMin to zMax: a native error unless zMin <= zMax, the span at most 2048 units and both finite. Within +-32768 only.
native int BSP_SeamCandidates(const float wallPos[3], const float wallNorm[3], float zMin, float zMax, float[] heights, int maxHeights);

// Whether a box brush's bottom edge at edgeZ gives a falling player a texturebug, by movement's own traces (brush order counts),
// from a start not within 2u of ground. Needs a box brush (the world's or an unturned brush entity's) whose bottom is at edgeZ
// on that face: a fall past it in a tick that started higher stops the same way. A prop's face (anything that collides through vphysics) gives none.
// Returns BSPP_CATCH_STANDING / BSPP_CATCH_DUCKED bits, 0 none, -1 unavailable. info: the brush's height, the smallest gap at the wall.
native int BSP_TexturebugCatch(const float wallPos[3], const float wallNorm[3], float edgeZ, float tickInterval, float gravity,
                               float maxspeed, float info[2]);

// Whether a hull pressed against a wall stands on a strip at edgeZ that it neither stands on nor lands on from 1u up 1u further out (a pixelwalk),
// by movement's own traces, against the face the hull meets 1u up (leaning back up to a ramp; a prop's too),
// 0.1u in front of wallPos to 1u behind: as close as a creep gets (0.9 ε off a prop's face), else only closer,
// exactly on an axial face or two float steps past where a prop's starts clear (BSPP_CATCH_EXACT).
// Feet at edgeZ + 1/32.
// Returns BSPP_CATCH_STANDING / BSPP_CATCH_DUCKED bits (| BSPP_CATCH_EXACT), 0 none, -1 unavailable.
// info: the strip's width (0 when exact), then the feet's height and origin x, y of the standing hull (the ducked one if only it stands).
native int BSP_PixelwalkCatch(const float wallPos[3], const float wallNorm[3], float edgeZ, float info[4]);

// Pixelwalk at the end of a covered top edge on an axial wall (a BSPP_EDGE_END point):
// a hull exactly on the face, slid from 17u off the end along the edge, held from one point and inside the cover from a later one,
// standing in between (landing from 2u up, a 2u rise moving) where the top isn't a floor 1u into the wall or 1u out.
// A prop's face gives none. along: from the end into the edge.
// Returns BSPP_CATCH_STANDING / BSPP_CATCH_DUCKED | BSPP_CATCH_EXACT, 0 none, -1 unavailable.
// info as BSP_PixelwalkCatch's: the strip's width, then the feet's height and origin x, y of its middle,
// the standing hull's (the ducked one's if only it stands).
native int BSP_PixelwalkEnd(const float endPos[3], const float wallNorm[3], const float along[3], float edgeZ, float info[4]);

// BSP_WallEdgePoints bits, the 7th float of a point.
#define BSPP_EDGE_TOP       1      // a face's top edge (a pixelwalk test), else its bottom edge
#define BSPP_EDGE_CONTINUES 2      // a face goes on past the edge, flush with this one (a pixelsurf test), else the wall ends there;
                                   // a bottom edge is probed 1u and 1/4u under it
#define BSPP_EDGE_NONWORLD  4      // with CONTINUES: the face past the edge is a displacement's, a prop's or an entity's
#define BSPP_EDGE_LEDGE     8      // why a top edge is listed: the face above set back 0.25 to 1u, or by more than float noise and
                                   // under 1/64u; or a displacement floor side or wall top end under a wall within 1u; never CONTINUES
#define BSPP_EDGE_END       16     // a covered top edge's end, where no top edge on its line goes on past it;
                                   // its stretch runs 1u from it along the edge (BSP_PixelwalkEnd)
#define BSPP_EDGE_RAMP      32     // why a top edge is listed: the top of a face leaning back, or a row inside a displacement one
#define BSPP_EDGE_RESUMES   64     // a top edge with no face flush above, where a hull over it within 1u of the face's plane meets
                                   // something (the plane starting again higher up, an overhang): a pixelsurf test
#define BSPP_EDGE_ROW       128    // a row inside a displacement or prop wall, the point's z the row's height there
                                   // (a displacement's needn't be level):
                                   // a pixelwalk test too
#define BSPP_EDGE_FLOATS    11

// Points about every `spacing` units along the horizontal edges of wall faces where a seam can be, for map-wide seam tests,
// from world brushes, the brushes of func_brush, func_wall, func_wall_toggle, func_conveyor, func_button, func_rot_button, func_breakable,
// func_door, func_door_rotating and func_movelinear entities that are solid, displacements and props.
// "Flush" is measured with a small box, which meets a vphysics model where movement does:
// - brushes: bottom edges unless a floor meets them; top edges unless a world brush's bottom edge is flush above at that height,
//   which has the seam;
// - vphysics brush entities collide 0.5u inside some faces: their edges are where movement meets them; a top edge moved down carries the seam
//   (bits TOP | CONTINUES when a face flush with it goes on above), a bottom edge moved up gets no CONTINUES;
// - displacements (from the engine's reader only: none while BSPP_SELFTEST_DISP is clear):
//   top edges with a face flush above, unless a world brush's bottom edge is on the same plane there;
//   rows inside a wall (ROW), within 0.3 of level, as bottom edges (the triangles above and below meet there), a row's end
//   facing along it (a hull meets the sheet edge-on); the sheet's bottom border as a bottom edge;
//   wall edges also facing back where a hull fits behind; and 2u of a wall the sheet meets, at each row and bottom border reaching it (ROW);
// - solid static props, prop_dynamic and prop_dynamic_override:
//   top edges of their collision mesh under a displacement, prop or entity (under a world brush a prop never hovers);
//   level rows inside a wall face, between coplanar triangles (ROW), and bottom edges of their wall faces, as bottom edges;
// - pixelwalks: LEDGE, RAMP and END points (see the bits).
// Edges under 1u long are left out.
// Built once per map: entities that move, toggle or go away later aren't followed.
// Per point BSPP_EDGE_FLOATS floats:
// x, y, z on the face, flat normal x, y, edge index (points of one edge are consecutive, its END points after all edges),
// BSPP_EDGE_* bits, then the ends (x, y, x, y) of the stretch of edge the point stands for: touching stretches make one line.
// The first call per map and spacing starts building them, a little each server frame (the engine's Think, hibernating too;
// a spacing asked for while another's build runs is built after it), and they stay for the map:
// until they're built it returns -2 (as BSP_OverlayStart), call again later. Copies up to maxPoints points from `first`:
// `points` must hold maxPoints * BSPP_EDGE_FLOATS floats (maxPoints 0 returns only the total). Returns the total.
// A native error for spacing under 1 or a negative first or maxPoints.
native int BSP_WallEdgePoints(float spacing, int first, float[] points, int maxPoints);

// Overlay passes:
// the seam tests at every BSP_WallEdgePoints point for one set of movement values ({tick interval, gravity, airaccelerate, maxspeed} and surfFix),
// as BSP_SeamCatch, BSP_HeadSeamCatch, BSP_TexturebugCatch, BSP_PixelwalkCatch and BSP_PixelwalkEnd give them by the point's bits
// (pixelsurf with CONTINUES, RESUMES or RAMP; head seam and texturebug on bottom edges and on top edges with CONTINUES;
// pixelwalk on top edges and rows),
// and a point that misses next to one that catches tested again up to 16u toward it where something that blocks movement stands at the edge.
// Entities count as they stand when tested, in a saved pass too.
// A pass runs in BSP_OverlayStep calls, and while the game server hibernates (the engine's flag) in the engine's Think,
// which runs once per frame, hibernating too.
// Passes run only for the values a plugin starts or queues. All plugins share one started pass.
// Passes stay for the map and are saved, when finished or at map end, under data/bsppeek/overlay/<map>, per version of the tests, spacing, values
// and edge points:
// a finished one's save deletes the map's files of other BSP versions, test versions and edge points unused for 30 days (a load marks a file used:
// servers on other builds can share the folder), and crashed saves' temporary files after an hour.
// BSP_OverlayStart and BSP_OverlayQueue raise a native error unless the values are finite, the tick interval is above 0, maxspeed isn't negative,
// (6062 + maxspeed) * tick interval is at most 512 units and the spacing at least 1, as do BSP_SeamCatch,
// BSP_HeadSeamCatch and BSP_TexturebugCatch for their values.
#define BSPP_OVERLAY_PIXELSURF         1
#define BSPP_OVERLAY_HEADSEAM          2
#define BSPP_OVERLAY_TEXTUREBUG        4
#define BSPP_OVERLAY_PIXELWALK         8
#define BSPP_OVERLAY_PIXELWALK_EXACT   16
#define BSPP_OVERLAY_PIXELSURF_WALK_IN 32    // a pixelsurf BSP_SeamCatch marks BSPP_CATCH_WALK_IN

// Starts the pass for these values, points nearest origin first (NULL_VECTOR: in point order; else it must be finite).
// With useCache this map's pass for them goes on, or is done, else a saved one is loaded, finished or not; without, it starts over.
// Returns 1 when done, 0 started, -1 without points or between maps, -2 while BSP_WallEdgePoints is building them (call again).
// After -1 or -2 no pass is started.
native int  BSP_OverlayStart(const float values[4], float spacing, const float origin[3], bool useCache, bool surfFix = false);

// The started pass's untested points nearest origin first. Returns the points left, -1 without a pass.
native int  BSP_OverlayNearest(const float origin[3]);

// Runs the pass for up to seconds (0 to 60, else a native error). Returns the points left, -1 without a pass.
native int  BSP_OverlayStep(float seconds);

// The pass's kinds per point (BSPP_OVERLAY_* bits, -1 untested), from `first`. Returns the total, -1 without a pass.
native int  BSP_OverlayKinds(int first, int[] kinds, int maxKinds);

// Values tested too on this map, after the started pass, while the server hibernates; saved for a later start.
// The queue empties at map end: queue again on each map.
native void BSP_OverlayQueue(const float values[4], float spacing, bool surfFix = false);

// Pixelsurf brush pairs. Of the world's player-solid brushes (BSPP_MASK_PLAYERSOLID) whose XY bounds, grown 0.1u, hold samplePos:
// lowerBrush the first whose top is within 0.1u of seamZ, upperBrush the first whose bottom is (-1 when not found);
// a brush too thin to tell counts by its nearer end.
// Returns true if both found.
native bool BSP_FindBrushPairAtSeam(const float samplePos[3], float seamZ, int &lowerBrush, int &upperBrush);

// BSP_FindBrushPairAtSeam over CSGO's box-optimized brushes: lowerBox/upperBox are BOX-table indices (use the BSP_BoxBrush* accessors).
native bool BSP_FindBoxBrushPairAtSeam(const float samplePos[3], float seamZ, int &lowerBox, int &upperBox);

// BSP_FindBrushPairAtSeam + the leaf-visit-order gate in one call.
// Resolves the lower/upper brushes at the seam, then samples the leaf just below seamZ and reports each brush's position in that leaf's brush list.
// CSGO inverts leaf-visit order vs TF2, so lowerPos < upperPos (engine visits the bottom brush first) is the pixelsurf-eligible ordering.
//   leafIdx = leaf sampled below the seam (-1 if lookup failed)
//   lowerPos/upperPos = brush position within that leaf (-1 if absent)
// Returns true iff both brushes found AND in the leaf AND lowerPos < upperPos.
native bool BSP_LeafBrushPairAtSeam(const float samplePos[3], float seamZ, int &lowerBrush, int &upperBrush,
                                    int &leafIdx, int &lowerPos, int &upperPos);

// Bits returned by BSP_SeamOrder.
#define BSPP_SEAM_LOWER_FIRST   1
#define BSPP_SEAM_UPPER_FIRST   2
#define BSPP_SEAM_LOWER_MISSING 4
#define BSPP_SEAM_UPPER_MISSING 8
#define BSPP_SEAM_BOTH_MISSING  16

// Every order player movement can test lowerBrush and upperBrush in (the first one wins a fraction-0 tie),
// for a standing-hull origin on origin + t * along, t in [alongMin, alongMax], at any speed up to speedMax.
// lowerFirst / upperFirst: speed range where that order occurs, -1.0 if never.
// Returns BSPP_SEAM_* bits, -1 when the collision tree is unreadable.
// tickInterval and maxspeed as BSP_SeamCatch's.
// A native error unless the brushes are two different brush indices, tickInterval > 0, maxspeed >= 0, speedMax 0 to 6062 (sqrt(3) * sv_maxvelocity),
// the list box's reach (speedMax + maxspeed) * tickInterval at most 256 units,
// alongMin <= alongMax with the sweep (alongMax - alongMin) * |along| at most 2048 units, and all of it finite.
native int BSP_SeamOrder(int lowerBrush, int upperBrush, const float origin[3], const float along[3],
                         float alongMin, float alongMax, float speedMax, float tickInterval, float maxspeed,
                         float lowerFirst[2], float upperFirst[2]);
