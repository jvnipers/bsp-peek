#if !defined _bsppeek_included
    #include <bsppeek>
#endif
#if defined _bsppeek_disp_included
    #endinput
#endif
#define _bsppeek_disp_included

// Displacements.
// dispIdx is the index in the engine's collision tree array, which is also the index in the BSP file.

// ---------------------------------------------------------------------------
// Queries
// From the engine's collision trees when BSP_DispReady(), else from meshes built from the BSP file.
// ---------------------------------------------------------------------------

/**
 * Highest displacement surface at x, y.
 *
 * @param x          World x.
 * @param y          World y.
 * @param dispIdx    The displacement, -1 if none.
 * @param normal     Normal of its triangle, out of the surface (down on a ceiling). Zero if none.
 * @return           World z, BSPP_NO_HEIGHT if none.
 */
native float BSP_DispHeightAt(float x, float y, int &dispIdx = 0, float normal[3] = NULL_VECTOR);

/** Whether any displacement covers x, y. */
stock bool BSP_IsOnDisp(float x, float y)
{
    return BSP_DispHeightAt(x, y) != BSPP_NO_HEIGHT;
}

/**
 * Every distinct displacement height at x, y, for stacked displacements.
 *
 * @param x             World x.
 * @param y             World y.
 * @param heights       Filled with world z values.
 * @param maxHeights    Size of heights.
 * @return              Number of heights.
 */
native int BSP_DispHeightAtMulti(float x, float y, float[] heights, int maxHeights);

/**
 * Displacement triangle nearest to a point. Works on near-vertical walls too.
 * Gives the collision mesh's real orientation at a seam, where a hull trace's normal is coarse.
 * For props: BSP_RtStaticPropNearestTri.
 *
 * @param pos        Point to search from.
 * @param maxDist    Search radius, no limit if <= 0.
 * @param dispIdx    The triangle's displacement, -1 if none.
 * @param normal     The triangle's plane normal.
 * @param v0         First vertex, world space.
 * @param v1         Second vertex.
 * @param v2         Third vertex.
 * @return           Distance to the triangle, -1.0 if none.
 */
native float BSP_DispNearestTri(const float pos[3], float maxDist = 0.0, int &dispIdx = 0, float normal[3] = NULL_VECTOR,
                                float v0[3] = NULL_VECTOR, float v1[3] = NULL_VECTOR, float v2[3] = NULL_VECTOR);

// ---------------------------------------------------------------------------
// Engine data (CDispCollTree)
// No fallback to the file: check BSP_DispReady() first.
// ---------------------------------------------------------------------------

/** Whether the engine's displacement trees were found and the map has any. */
native bool BSP_DispReady();

/** Number of displacements. */
native int BSP_DispCount();

/** Bounds of a displacement. */
native bool BSP_DispBounds(int dispIdx, float mins[3], float maxs[3]);

/** Power of a displacement (m_nPower). */
native int BSP_DispPower(int dispIdx);

/** Contents flags of a displacement. */
native int BSP_DispContents(int dispIdx);

/**
 * Surfaceprop indices of a displacement's material (see BSP_SurfacePropData).
 *
 * @param dispIdx      Displacement index.
 * @param props        $surfaceprop to $surfaceprop4.
 * @param alphaProp    $surfacepropalpha. Garbage unless the material sets it.
 * @return             False if the index is invalid.
 */
native bool BSP_DispSurfaceProps(int dispIdx, int props[4], int &alphaProp = 0);

/** Number of vertices of a displacement. */
native int BSP_DispVertCount(int dispIdx);

/** Number of collision triangles of a displacement. */
native int BSP_DispTriCount(int dispIdx);

/** World position of a vertex, vertIdx in [0, BSP_DispVertCount(dispIdx)). */
native bool BSP_DispVert(int dispIdx, int vertIdx, float pos[3]);

/** World-space vertices of a collision triangle, triIdx in [0, BSP_DispTriCount(dispIdx)). */
native bool BSP_DispTri(int dispIdx, int triIdx, float v0[3], float v1[3], float v2[3]);

// ---------------------------------------------------------------------------
// File data
// The meshes built from the BSP file, whether or not the engine's are available.
// ---------------------------------------------------------------------------

/** Number of displacements in the BSP file, those that couldn't be parsed included. */
native int BSP_DispDiskCount();

/** Bounds of a displacement from the BSP file. False too if it couldn't be parsed. */
native bool BSP_DispDiskBounds(int dispIdx, float mins[3], float maxs[3]);
