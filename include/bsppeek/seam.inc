#if !defined _bsppeek_included
    #include <bsppeek>
#endif
#if defined _bsppeek_seam_included
    #endinput
#endif
#define _bsppeek_seam_included

// Seam, texturebug and pixelwalk tests, the wall edges to run them on, and whole-map passes.
// docs/seams.md is the guide, docs/seams-in-depth.md has how each test decides.
//
// The tests move a hull with the engine's own movement traces, so they need no rules for brush order,
// displacements, props or brush entities. They take sv_stepsize as 18.
//
// Shared arguments:
// - wallPos: a point on the wall's face.
// - wallNorm: the face's normal. Used flat and normalized, as is BSP_PixelwalkEnd's along:
//   a native error if it is shorter than 0.001 in x, y.
// - surfFix: whether gokz-momsurffix runs, which replaces TryPlayerMove.
// - Movement values: tick interval, gravity, airaccelerate and maxspeed.
//   A native error unless all are finite, the tick interval is above 0,
//   maxspeed isn't negative and (6062 + maxspeed) * tick interval is at most 512 units.

// ---------------------------------------------------------------------------
// Tests at one height
// ---------------------------------------------------------------------------

// Bits the tests return.
#define BSPP_CATCH_STANDING       1     // a standing hull catches
#define BSPP_CATCH_DUCKED         2     // a ducked hull catches
#define BSPP_CATCH_WALL_NON_AXIAL 4     // the wall stopping the hull doesn't face along an axis
#define BSPP_CATCH_EXACT          8     // pixelwalk only a setpos or teleport gets to
#define BSPP_CATCH_WALK_IN        16    // pixelsurf that needs one exact height: feet 1/32u up, hull 1/32u off the wall

/**
 * Heights on a wall worth testing: where its column changes, and the tops of brush faces leaning back.
 * Traces every unit from zMin to zMax.
 *
 * @param wallPos       Point on the wall.
 * @param wallNorm      The wall's normal.
 * @param zMin          Lowest height. Nothing under -32768 is searched.
 * @param zMax          Highest height. Nothing over 32768 is searched.
 * @param heights       Filled with world z values, lowest first.
 * @param maxHeights    Size of heights.
 * @return              Number of heights.
 * @error               zMin above zMax, or more than 2048 units between them.
 */
native int BSP_SeamCandidates(const float wallPos[3], const float wallNorm[3], float zMin, float zMax, float[] heights, int maxHeights);

/**
 * Whether a seam catches a falling player (a pixelsurf), over a grid of speeds, heights and distances to the wall.
 *
 * @param wallPos          Point on the wall.
 * @param wallNorm         The wall's normal.
 * @param seamZ            Height of the seam.
 * @param tickInterval     Tick interval in seconds.
 * @param gravity          Gravity.
 * @param airaccelerate    Air acceleration.
 * @param maxspeed         Max speed.
 * @param speed            Vertical speeds the catches lie between: the grid speeds just below the slowest catch and
 *                         just above the fastest (0 and 6062 at the grid's ends). -1.0, -1.0 if none.
 * @param start            Origin and velocity of the first catch.
 * @param surfFix          Whether gokz-momsurffix runs.
 * @return                 BSPP_CATCH_* bits, 0 if it doesn't catch, -1 if unavailable.
 * @error                  Invalid movement values.
 */
native int BSP_SeamCatch(const float wallPos[3], const float wallNorm[3], float seamZ, float tickInterval, float gravity,
                         float airaccelerate, float maxspeed, float speed[2], float start[6], bool surfFix = false);

/**
 * Whether a seam catches a rising player's head (a head bounce).
 * Arguments, return value and errors as BSP_SeamCatch.
 */
native int BSP_HeadSeamCatch(const float wallPos[3], const float wallNorm[3], float seamZ, float tickInterval, float gravity,
                             float airaccelerate, float maxspeed, float speed[2], float start[6], bool surfFix = false);

/**
 * Whether a box brush's bottom edge gives a falling player a texturebug. Never from a start within 2u of ground.
 * Needs a box brush, the world's or an unturned brush entity's, whose bottom is at edgeZ on that face.
 * Props and other vphysics models give none.
 *
 * @param wallPos         Point on the wall.
 * @param wallNorm        The wall's normal.
 * @param edgeZ           Height of the bottom edge.
 * @param tickInterval    Tick interval in seconds.
 * @param gravity         Gravity.
 * @param maxspeed        Max speed.
 * @param info            The brush's height, then the smallest gap to the wall.
 * @return                BSPP_CATCH_STANDING and BSPP_CATCH_DUCKED bits, 0 if none, -1 if unavailable.
 * @error                 Invalid movement values.
 */
native int BSP_TexturebugCatch(const float wallPos[3], const float wallNorm[3], float edgeZ, float tickInterval, float gravity,
                               float maxspeed, float info[2]);

/**
 * Whether a hull pressed against a wall stands on an edge that holds nothing 1u further out (a pixelwalk).
 *
 * @param wallPos     Point on the wall. The face is looked for from 0.1u in front of it to 1u behind.
 * @param wallNorm    The wall's normal.
 * @param edgeZ       Height of the edge.
 * @param info        Width of the strip that holds (0 with BSPP_CATCH_EXACT),
 *                    then the feet height and origin x, y of the standing hull. The ducked hull's if only it stands.
 * @return            BSPP_CATCH_STANDING and BSPP_CATCH_DUCKED bits,
 *                    with BSPP_CATCH_EXACT if it only stands closer than a player can get.
 *                    0 if none, -1 if unavailable.
 */
native int BSP_PixelwalkCatch(const float wallPos[3], const float wallNorm[3], float edgeZ, float info[4]);

/**
 * Whether a hull exactly on the face stands at the end of a covered top edge (a BSPP_EDGE_END point).
 * For axial walls. A prop's face gives none.
 *
 * @param endPos      The edge's end.
 * @param wallNorm    The wall's normal.
 * @param along       Direction from the end into the edge.
 * @param edgeZ       Height of the edge.
 * @param info        Width of the strip that holds, then the feet height and origin x, y of the standing hull in its middle.
 *                    The ducked hull's if only it stands.
 * @return            BSPP_CATCH_STANDING and BSPP_CATCH_DUCKED bits with BSPP_CATCH_EXACT, 0 if none, -1 if unavailable.
 */
native int BSP_PixelwalkEnd(const float endPos[3], const float wallNorm[3], const float along[3], float edgeZ, float info[4]);

// ---------------------------------------------------------------------------
// Wall edges of the map
// ---------------------------------------------------------------------------

// Bits of a BSP_WallEdgePoints point. docs/seams.md has which tests each calls for.
#define BSPP_EDGE_TOP       1      // a face's top edge, else a bottom edge
#define BSPP_EDGE_CONTINUES 2      // the wall goes on flush past the edge, else it ends there
#define BSPP_EDGE_NONWORLD  4      // with CONTINUES: what goes on is a displacement, a prop or an entity
#define BSPP_EDGE_LEDGE     8      // top edge listed because the wall above is set back a little, never with CONTINUES
#define BSPP_EDGE_END       16     // end of a covered top edge, for BSP_PixelwalkEnd. Its stretch runs 1u into the edge
#define BSPP_EDGE_RAMP      32     // top edge listed because its face leans back, or a row inside a displacement that does
#define BSPP_EDGE_RESUMES   64     // top edge with nothing flush above, but something higher up can still hold a hull
#define BSPP_EDGE_ROW       128    // row inside a displacement or prop wall. z is the row's height at the point

// Floats per point.
#define BSPP_EDGE_FLOATS    11

/**
 * Points along the horizontal edges of the map's walls where a seam can be.
 * From world brushes, displacements, solid props and solid brush entities. docs/seams-in-depth.md lists which edges.
 *
 * A point is BSPP_EDGE_FLOATS floats:
 * - 0 to 2: x, y, z on the face.
 * - 3, 4: the face's flat normal, x and y.
 * - 5: edge index. Points of one edge are consecutive, but END points come after all edges.
 * - 6: BSPP_EDGE_* bits.
 * - 7 to 10: both ends (x, y, x, y) of the stretch of edge the point stands for. Touching stretches make one line.
 *
 * The first call per map and spacing starts building the points, a little each server frame, hibernating too.
 * One spacing is built at a time. The points then stay for the map: entities that move or break later aren't followed.
 * Edges under 1u long are left out, and displacements while BSPP_SELFTEST_DISP is clear.
 *
 * @param spacing      Distance between points, about.
 * @param first        First point to copy.
 * @param points       Filled with the points. Must hold maxPoints * BSPP_EDGE_FLOATS floats.
 * @param maxPoints    Most points to copy, 0 for the total alone.
 * @return             Total number of points, -2 while they are being built: call again later.
 * @error              spacing under 1, or a negative first.
 */
native int BSP_WallEdgePoints(float spacing, int first, float[] points, int maxPoints);

// ---------------------------------------------------------------------------
// Overlay passes
// A pass runs the tests at every wall edge point, for one set of movement values:
// 1. BSP_OverlayStart picks the values and where to begin.
// 2. BSP_OverlayStep runs it, for as long as you give it. While the server hibernates it goes on by itself.
// 3. BSP_OverlayKinds reads what was found so far.
//
// - All plugins share one started pass: starting other values switches it for everyone.
// - Passes stay for the map, and are saved under data/bsppeek/overlay/<map> when finished or at map end.
// - Entities count as they stood when tested, in a saved pass too.
// ---------------------------------------------------------------------------

// What a pass found at a point.
#define BSPP_OVERLAY_PIXELSURF         1
#define BSPP_OVERLAY_HEADSEAM          2
#define BSPP_OVERLAY_TEXTUREBUG        4
#define BSPP_OVERLAY_PIXELWALK         8
#define BSPP_OVERLAY_PIXELWALK_EXACT   16
#define BSPP_OVERLAY_PIXELSURF_WALK_IN 32    // a pixelsurf with BSPP_CATCH_WALK_IN

/**
 * Starts the pass for a set of movement values, or goes on with it.
 *
 * @param values      Tick interval, gravity, airaccelerate, maxspeed.
 * @param spacing     Spacing of the points, as BSP_WallEdgePoints.
 * @param origin      Points nearest to it are tested first. NULL_VECTOR for point order.
 * @param useCache    True goes on with this map's pass for the values, or a saved one. False starts over.
 * @param surfFix     Whether gokz-momsurffix runs.
 * @return            1 if the pass is already done, 0 if started, -1 without points or between maps,
 *                    -2 while the points are being built: call again later. After -1 or -2 no pass is started.
 * @error             Invalid movement values, or spacing under 1.
 */
native int BSP_OverlayStart(const float values[4], float spacing, const float origin[3], bool useCache, bool surfFix = false);

/** Moves the untested points nearest to origin to the front. Returns the points left, -1 without a pass. */
native int BSP_OverlayNearest(const float origin[3]);

/**
 * Runs the pass.
 *
 * @param seconds    Longest time to run.
 * @return           Points left, -1 without a pass.
 * @error            seconds not in 0 to 60.
 */
native int BSP_OverlayStep(float seconds);

/**
 * What the pass found, in the order of BSP_WallEdgePoints.
 *
 * @param first       First point to copy.
 * @param kinds       Filled with BSPP_OVERLAY_* bits per point, -1 if untested.
 * @param maxKinds    Size of kinds.
 * @return            Total number of points, -1 without a pass.
 * @error             A negative first.
 */
native int BSP_OverlayKinds(int first, int[] kinds, int maxKinds);

/**
 * Queues another set of movement values, tested after the started pass while the server hibernates.
 * The result is saved for a later BSP_OverlayStart. The queue empties at map end, so queue again on each map.
 *
 * @param values     Tick interval, gravity, airaccelerate, maxspeed.
 * @param spacing    Spacing of the points, as BSP_WallEdgePoints.
 * @param surfFix    Whether gokz-momsurffix runs.
 * @error            Invalid movement values, or spacing under 1.
 */
native void BSP_OverlayQueue(const float values[4], float spacing, bool surfFix = false);

// ---------------------------------------------------------------------------
// Brushes at a seam
// ---------------------------------------------------------------------------

/**
 * Finds the two brushes that meet at a seam, among the world's player-solid ones (BSPP_MASK_PLAYERSOLID).
 * Goes by their bounds: x, y within 0.1u of samplePos, top or bottom within 0.1u of seamZ.
 * A brush too thin to tell counts by its nearer end.
 *
 * @param samplePos     Point at the seam.
 * @param seamZ         Height of the seam.
 * @param lowerBrush    First brush with its top there, -1 if none.
 * @param upperBrush    First brush with its bottom there, -1 if none.
 * @return              True if both were found.
 */
native bool BSP_FindBrushPairAtSeam(const float samplePos[3], float seamZ, int &lowerBrush, int &upperBrush);

/** BSP_FindBrushPairAtSeam among box brushes. Gives box indices, for the BSP_BoxBrush natives. */
native bool BSP_FindBoxBrushPairAtSeam(const float samplePos[3], float seamZ, int &lowerBox, int &upperBox);

/**
 * BSP_FindBrushPairAtSeam, and whether the leaf just below the seam lists the lower brush first.
 * That order can pixelsurf: CS:GO visits a leaf's brushes the other way round from TF2.
 *
 * @param samplePos     Point at the seam.
 * @param seamZ         Height of the seam.
 * @param lowerBrush    First brush with its top there, -1 if none.
 * @param upperBrush    First brush with its bottom there, -1 if none.
 * @param leafIdx       Leaf just below the seam, -1 if not found.
 * @param lowerPos      The lower brush's place in the leaf's list, -1 if it isn't there.
 * @param upperPos      The upper brush's place in the leaf's list, -1 if it isn't there.
 * @return              True if both are in the leaf and lowerPos < upperPos.
 */
native bool BSP_LeafBrushPairAtSeam(const float samplePos[3], float seamZ, int &lowerBrush, int &upperBrush,
                                    int &leafIdx, int &lowerPos, int &upperPos);

// Bits BSP_SeamOrder returns.
#define BSPP_SEAM_LOWER_FIRST   1
#define BSPP_SEAM_UPPER_FIRST   2
#define BSPP_SEAM_LOWER_MISSING 4
#define BSPP_SEAM_UPPER_MISSING 8
#define BSPP_SEAM_BOTH_MISSING  16

/**
 * Every order player movement can test two brushes in. The first one wins a tie at fraction 0.
 * Covers a standing hull at origin + t * along, for every t from alongMin to alongMax and every speed up to speedMax.
 *
 * @param lowerBrush      Lower brush.
 * @param upperBrush      Upper brush.
 * @param origin          Hull origin at t = 0.
 * @param along           Direction t moves the origin in.
 * @param alongMin        Smallest t.
 * @param alongMax        Largest t.
 * @param speedMax        Highest speed, 0 to 6062 (sqrt(3) * sv_maxvelocity).
 * @param tickInterval    Tick interval in seconds.
 * @param maxspeed        Max speed.
 * @param lowerFirst      Lowest and highest speed that tests the lower brush first, -1.0 if none does.
 * @param upperFirst      Lowest and highest speed that tests the upper brush first, -1.0 if none does.
 * @return                BSPP_SEAM_* bits, -1 if the collision tree can't be read.
 * @error                 Brushes that are the same or invalid, tickInterval not above 0, a negative maxspeed,
 *                        speedMax out of range, alongMin above alongMax, more than 2048 units between their origins,
 *                        or (speedMax + maxspeed) * tickInterval over 256 units.
 */
native int BSP_SeamOrder(int lowerBrush, int upperBrush, const float origin[3], const float along[3],
                         float alongMin, float alongMax, float speedMax, float tickInterval, float maxspeed,
                         float lowerFirst[2], float upperFirst[2]);
