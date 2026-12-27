#if !defined _bsppeek_included
    #include <bsppeek>
#endif
#if defined _bsppeek_data_included
    #endinput
#endif
#define _bsppeek_data_included

// The engine's collision BSP (CCollisionBSPData): brushes, leaves, nodes, planes, visibility, areas, submodels.

// ---------------------------------------------------------------------------
// Map and counts
// ---------------------------------------------------------------------------

/** The engine's internal map path. */
native int  BSP_MapPathName(char[] buf, int maxlen);

/** Number of brushes (cbrush_t). */
native int  BSP_BrushCount();

/** Size of the whole brush side table (cbrushside_t). One brush's sides: BSP_BrushSideCount. */
native int  BSP_BrushSideTableCount();

/** Number of leaves. */
native int  BSP_LeafCount();

/** Number of nodes. */
native int  BSP_NodeCount();

/** Number of planes. */
native int  BSP_PlaneCount();

/** Number of box brushes (cboxbrush_t, CS:GO's SIMD table). */
native int  BSP_BoxBrushCount();

/** Number of submodels (func_brush, doors, breakables...), the world included. */
native int  BSP_CModelCount();

/** Number of areas (darea_t). */
native int  BSP_AreaCount();

/** Number of area portals (dareaportal_t). */
native int  BSP_AreaPortalCount();

/** Number of PVS clusters, 0 without vis data. */
native int  BSP_ClusterCount();

// ---------------------------------------------------------------------------
// Visibility (PVS)
// ---------------------------------------------------------------------------

/** Whether cluster1 can see cluster2. A valid cluster always sees itself. */
native bool BSP_ClustersVisible(int cluster1, int cluster2);

/** Whether the first leaf's cluster can see the second's. */
stock bool  BSP_LeavesVisible(int leafIdx1, int leafIdx2)
{
    return BSP_ClustersVisible(BSP_LeafCluster(leafIdx1), BSP_LeafCluster(leafIdx2));
}

/**
 * Decompresses a cluster's PVS row. Bit c is set if the cluster can see cluster c.
 *
 * @param cluster     Cluster index.
 * @param row         Filled with the bits, one byte (8 clusters) per cell.
 * @param maxBytes    Size of row.
 * @return            The row's length in bytes, (BSP_ClusterCount() + 7) / 8. -1 if the cluster is invalid.
 */
native int  BSP_VisRowDecompress(int cluster, int[] row, int maxBytes);

// ---------------------------------------------------------------------------
// Areas
// ---------------------------------------------------------------------------

/**
 * Reads an area (darea_t), a connected region bounded by func_areaportals. The default area is 0.
 *
 * @param areaIdx        Area index.
 * @param numPortals     Number of area portals.
 * @param firstPortal    Index of the first one (see BSP_AreaPortalInfo).
 * @return               False if the index is invalid.
 */
native bool BSP_AreaInfo(int areaIdx, int &numPortals, int &firstPortal);

/**
 * Reads an area portal (dareaportal_t). There is one per side, so a door has two.
 *
 * @param portalIdx        Area portal index.
 * @param portalKey        The portal's key.
 * @param otherArea        Area on the far side.
 * @param firstClipVert    First vertex of its outline in LUMP_CLIPPORTALVERTS, which BSP-Peek doesn't read.
 * @param clipVerts        Number of those vertices.
 * @param planeIdx         Its plane (see BSP_PlaneAt).
 * @return                 False if the index is invalid.
 */
native bool BSP_AreaPortalInfo(int portalIdx, int &portalKey, int &otherArea,
                               int &firstClipVert, int &clipVerts, int &planeIdx);

// ---------------------------------------------------------------------------
// Points
// ---------------------------------------------------------------------------

/** The leaf at a point, by walking the tree. -1 on failure. */
native int  BSP_LeafAtPoint(const float pos[3]);

/**
 * Contents of the leaf at a point: solid, water, playerclip...
 * Outside the map that is a solid leaf's. For thin clip or trigger brushes use BSP_PointContentsBrushes.
 */
native int  BSP_PointContents(const float pos[3]);

/**
 * Contents of every brush that holds the point.
 * More precise than BSP_PointContents where a thin brush shares a mostly empty leaf.
 * 0 outside the map or when no brush holds the point.
 */
native int  BSP_PointContentsBrushes(const float pos[3]);

/** Whether a ladder brush holds the point. */
stock bool  BSP_IsLadder(const float pos[3])
{
    return (BSP_PointContentsBrushes(pos) & BSPP_CONTENTS_LADDER) != 0;
}

// ---------------------------------------------------------------------------
// Brushes
// ---------------------------------------------------------------------------

/** Contents flags of a brush. */
native int  BSP_BrushContents(int brushIdx);

/** Bounds of a brush. */
native bool BSP_BrushBounds(int brushIdx, float mins[3], float maxs[3]);

/** Whether a brush is box-optimized: its solid is a cboxbrush_t (see BSP_BoxBrushBounds) and it has no sides. */
native bool BSP_IsBoxBrush(int brushIdx);

/**
 * Next brush with any of these contents.
 *
 * @param contents    CONTENTS_* bits to look for.
 * @param startIdx    First brush index to check. Pass the last result + 1 to go on.
 * @return            Brush index, -1 when none remain.
 */
native int  BSP_FindBrushWithContents(int contents, int startIdx = 0);

/**
 * BSP_FindBrushWithContents for ladder brushes.
 * For func_ladder entities use BSP_FindEntityByKeyValue and BSP_EntityBrushBounds.
 */
stock int   BSP_FindLadderBrush(int startIdx = 0)
{
    return BSP_FindBrushWithContents(BSPP_CONTENTS_LADDER, startIdx);
}

/**
 * Reads the raw cbrush_t header, unclamped. For diagnostics.
 *
 * @param brushIdx       Brush index.
 * @param rawNumSides    Number of sides, 0xFFFF for a box-optimized brush.
 *                       A small count that overruns the side table means wrong offsets.
 * @param firstSide      First side in the side table.
 * @param contents       Contents flags.
 * @return               False if the index is invalid.
 */
native bool BSP_BrushRaw(int brushIdx, int &rawNumSides, int &firstSide, int &contents);

// ---------------------------------------------------------------------------
// Brush sides
// sideIdx is in [0, BSP_BrushSideCount(brushIdx)). A box-optimized brush has no sides, so every sideIdx is invalid.
// ---------------------------------------------------------------------------

/** Number of sides of a brush, 0 for a box-optimized one. */
native int  BSP_BrushSideCount(int brushIdx);

/** A side's plane: its normal and signed distance. */
native bool BSP_BrushSidePlane(int brushIdx, int sideIdx, float normal[3], float &dist);

/** A side's index in the plane table (see BSP_PlaneAt). -1 too if its plane pointer isn't an entry of the table. */
native int  BSP_BrushSidePlaneIndex(int brushIdx, int sideIdx);

/** Whether a side is a bevel plane: 0 no, 1 yes, -1 invalid. */
native int  BSP_BrushSideBevel(int brushIdx, int sideIdx);

/** Whether a side is thin: 0 no, 1 yes, -1 invalid. */
native int  BSP_BrushSideThin(int brushIdx, int sideIdx);

/** A side's texdata index (see BSP_TexDataMaterialName). -1 too if it has none. */
native int  BSP_BrushSideTexData(int brushIdx, int sideIdx);

/** A side's material name. Returns 0 too if it has none. */
stock int   BSP_BrushSideMaterial(int brushIdx, int sideIdx, char[] buf, int maxlen)
{
    return BSP_TexDataMaterialName(BSP_BrushSideTexData(brushIdx, sideIdx), buf, maxlen);
}

/**
 * World-space polygon of a side, counter-clockwise seen from in front of it.
 *
 * @param brushIdx    Brush index.
 * @param sideIdx     Side index.
 * @param verts       Filled with x, y, z per vertex. Must hold maxVerts * 3 floats.
 * @param maxVerts    Most vertices to write.
 * @return            The polygon's vertex count, 0 if degenerate, -1 if invalid.
 */
native int  BSP_BrushSideWinding(int brushIdx, int sideIdx, float[] verts, int maxVerts);

// ---------------------------------------------------------------------------
// Brush geometry and collision
// Solved from the brush's planes, so exact where its bounds aren't.
// ---------------------------------------------------------------------------

/** Whether a point is inside or on a brush. */
native bool BSP_PointInBrush(int brushIdx, const float pos[3]);

/**
 * Exact bottom and top of a brush at x, y.
 *
 * @param brushIdx    Brush index.
 * @param x           World x.
 * @param y           World y.
 * @param zMin        The brush's bottom there.
 * @param zMax        The brush's top there.
 * @return            False if the column misses the brush.
 *                    Up to 0.1u past a vertical side still counts as inside, so a seam point on its face does.
 */
native bool BSP_BrushColumnSpan(int brushIdx, float x, float y, float &zMin, float &zMax);

/** BSP_BrushColumnSpan's top alone. */
stock bool  BSP_BrushTopZAt(int brushIdx, float x, float y, float &z)
{
    float zMin;
    return BSP_BrushColumnSpan(brushIdx, x, y, zMin, z);
}

/**
 * Sweeps a box against one brush, with the same result as a player hull trace against it.
 * A port of the engine's CM_ClipBoxToBrush and IntersectRayWithBoxBrush (DIST_EPSILON 1/32).
 *
 * @param brushIdx      Brush index.
 * @param start         Where the sweep starts.
 * @param end           Where it ends.
 * @param mins          Box mins, relative to start. Equal to maxs for a point trace, which skips bevel sides.
 * @param maxs          Box maxs, relative to start.
 * @param fraction      Part of the sweep done, 1.0 without a hit.
 * @param endpos        Where the sweep stopped.
 * @param normal        Normal of the plane hit.
 * @param startSolid    Whether the box starts inside the brush.
 * @return              1 on a hit or startSolid, 0 on a miss, -1 if the brush is invalid.
 */
native int  BSP_BrushClipBox(int brushIdx, const float start[3], const float end[3],
                             const float mins[3], const float maxs[3],
                             float &fraction, float endpos[3], float normal[3], bool &startSolid);

// ---------------------------------------------------------------------------
// Box brushes (cboxbrush_t)
// Axis-aligned brushes in a table of their own. boxIdx is in [0, BSP_BoxBrushCount()).
// ---------------------------------------------------------------------------

/** Bounds of a box brush. */
native bool BSP_BoxBrushBounds(int boxIdx, float mins[3], float maxs[3]);

/** Index of the brush a box brush was made from. */
native int  BSP_BoxBrushOriginalBrush(int boxIdx);

/**
 * Texdata indices of a box brush's faces. These aren't surfaceprop indices.
 *
 * @param boxIdx     Box brush index.
 * @param texData    Filled in the order -X, -Y, -Z, +X, +Y, +Z. -1 for a face without one.
 * @return           False if the index is invalid.
 */
native bool BSP_BoxBrushTexData(int boxIdx, int texData[6]);

/** Contents flags of a box brush. */
stock int   BSP_BoxBrushContents(int boxIdx)
{
    return BSP_BrushContents(BSP_BoxBrushOriginalBrush(boxIdx));
}

// ---------------------------------------------------------------------------
// Leaves
// ---------------------------------------------------------------------------

/** The void leaf's index. */
native int  BSP_EmptyLeaf();

/** The fully solid leaf's index. */
native int  BSP_SolidLeaf();

/** Contents flags of a leaf. */
native int  BSP_LeafContents(int leafIdx);

/** PVS cluster of a leaf. */
native int  BSP_LeafCluster(int leafIdx);

/** Area of a leaf (the low 9 bits of the short it shares with the flags). */
native int  BSP_LeafArea(int leafIdx);

/** Flags of a leaf (the high 7 bits of the short it shares with the area). */
native int  BSP_LeafFlags(int leafIdx);

/**
 * Bounds of a leaf in the world's tree. Can be bigger than the leaf: slanted planes don't cut them.
 * False too for a leaf of a brush entity's submodel.
 */
native bool BSP_LeafBounds(int leafIdx, float mins[3], float maxs[3]);

/**
 * Brushes in a leaf, in the order the engine visits them: the first solid hit wins.
 *
 * @param leafIdx       Leaf index.
 * @param brushes       Filled with brush indices.
 * @param maxBrushes    Size of brushes.
 * @return              Number of brushes in the leaf, -1 if the index is invalid.
 */
native int  BSP_LeafBrushes(int leafIdx, int[] brushes, int maxBrushes);

/**
 * Displacements touching a leaf.
 *
 * @param leafIdx     Leaf index.
 * @param disps       Filled with displacement indices (the dispIdx of the BSP_Disp natives).
 * @param maxDisps    Size of disps.
 * @return            Number of displacements touching the leaf, -1 if the index is invalid.
 */
native int  BSP_LeafDisps(int leafIdx, int[] disps, int maxDisps);

// ---------------------------------------------------------------------------
// Nodes
// For walking the tree yourself. BSP_LeafAtPoint usually does.
// ---------------------------------------------------------------------------

/** Plane that splits a node. */
native bool BSP_NodePlane(int nodeIdx, float normal[3], float &dist);

/** Children of a node. A negative child is a leaf: leafIdx = -1 - child. */
native bool BSP_NodeChildren(int nodeIdx, int &leftChild, int &rightChild);

/**
 * Bounds of a node in the world's tree. Can be bigger than the node: slanted planes don't cut them.
 * False too for a node of a brush entity's submodel.
 */
native bool BSP_NodeBounds(int nodeIdx, float mins[3], float maxs[3]);

// ---------------------------------------------------------------------------
// Planes
// planeIdx is in [0, BSP_PlaneCount()).
// ---------------------------------------------------------------------------

/** A plane's normal and distance. */
native bool BSP_PlaneAt(int planeIdx, float normal[3], float &dist);

/** A plane's type: PLANE_X 0, PLANE_Y 1, PLANE_Z 2, PLANE_ANYX 3, PLANE_ANYY 4, PLANE_ANYZ 5. */
native int  BSP_PlaneType(int planeIdx);

// ---------------------------------------------------------------------------
// Submodels (cmodel_t)
// The brush models of func_brush, doors, breakables... modelIdx is in [0, BSP_CModelCount()), 0 the world.
// ---------------------------------------------------------------------------

/** Bounds of a submodel in its own space, padded 1u per side by the engine. */
native bool BSP_CModelBounds(int modelIdx, float mins[3], float maxs[3]);

/** Origin of a submodel. */
native bool BSP_CModelOrigin(int modelIdx, float origin[3]);

/** Root node of a submodel's collision tree. */
native int  BSP_CModelHeadnode(int modelIdx);

// ---------------------------------------------------------------------------
// Caches
// ---------------------------------------------------------------------------

/**
 * Drops BSP-Peek's caches of the engine's BSP data.
 * The brush bounds are rebuilt at once, in one pass over the brushes. The others are rebuilt when next read.
 *
 * @return    Number of brushes, 0 if the BSP data can't be read.
 */
native int  BSP_RebuildCache();
