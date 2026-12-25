#if !defined _bsppeek_included
    #include <bsppeek>
#endif
#if defined _bsppeek_data_included
    #endinput
#endif
#define _bsppeek_data_included

// The engine's collision BSP (CCollisionBSPData): brushes, leaves, nodes, planes, visibility, areas, submodels.

// Engine's internal map path string. Returns its length.
native int  BSP_MapPathName(char[] buf, int maxlen);

// Counts
native int  BSP_BrushCount();
native int  BSP_BrushSideTableCount();    // cbrushside_t table (BSP_BrushSideCount is one brush's)
native int  BSP_LeafCount();
native int  BSP_NodeCount();
native int  BSP_PlaneCount();
native int  BSP_BoxBrushCount();      // CSGO SIMD box-brush table (cboxbrush_t)
native int  BSP_CModelCount();        // Submodels (func_brush, doors, breakables, etc.)
native int  BSP_AreaCount();          // darea_t count (area-portal groupings)
native int  BSP_AreaPortalCount();    // dareaportal_t count
native int  BSP_ClusterCount();       // PVS cluster count (from dvis_t header, 0 if no vis data)

// Visibility (PVS) - compressed per-cluster bit-vectors.
// True if cluster1 can see cluster2. Auto-true when they're the same. False if either is invalid.
native bool BSP_ClustersVisible(int cluster1, int cluster2);
// BSP_ClustersVisible of the leaves' clusters.
stock bool  BSP_LeavesVisible(int leafIdx1, int leafIdx2)
{
    return BSP_ClustersVisible(BSP_LeafCluster(leafIdx1), BSP_LeafCluster(leafIdx2));
}
// Decompress cluster's PVS row into row as a bit-vector, a byte per cell, up to maxBytes.
// Returns the row's length, (BSP_ClusterCount()+7)/8 bytes. Bit c2 set iff cluster can see c2.
native int  BSP_VisRowDecompress(int cluster, int[] row, int maxBytes);

// Areas (darea_t) - area-portal grouping.
// Each area is a connected region bounded by func_areaportals. Default area = 0.
// Reads numportals + firstportal (index into map_areaportals).
native bool BSP_AreaInfo(int areaIdx, int &numPortals, int &firstPortal);

// Area portals (dareaportal_t) - one per portal-side. Two portals per door.
// Reads all dareaportal_t fields. otherArea = area on the far side. planeIdx = its plane (see BSP_PlaneAt).
// firstClipVert/clipVerts: its outline's run in LUMP_CLIPPORTALVERTS, which BSP-Peek doesn't read.
native bool BSP_AreaPortalInfo(int portalIdx, int &portalKey, int &otherArea,
                               int &firstClipVert, int &clipVerts, int &planeIdx);

// Point queries
// O(log N) BSP node-walk. -1 on failure.
native int  BSP_LeafAtPoint(const float pos[3]);

// One-call "what's at this point?" (in solid? water? playerclip?).
// Walks BSP to leaf, returns leaf's contents flags (outside the map: a solid leaf's). 0 when the tree is unreadable.
native int  BSP_PointContents(const float pos[3]);

// Brush accessors
native int  BSP_BrushContents(int brushIdx);
native bool BSP_BrushBounds(int brushIdx, float mins[3], float maxs[3]);
// Box-optimized brush (numsides 0xFFFF): its solid a cboxbrush_t, its sides stripped.
native bool BSP_IsBoxBrush(int brushIdx);
// Side count, 0 for a box-optimized brush.
native int  BSP_BrushSideCount(int brushIdx);
// Raw cbrush_t header, UNCLAMPED (diagnostic). rawNumSides==0xFFFF (65535) => box-optimized brush (solid in cboxbrush_t).
// A small count that overruns the side table => wrong offsets.
native bool BSP_BrushRaw(int brushIdx, int &rawNumSides, int &firstSide, int &contents);
// One side's plane normal + signed distance. sideIdx in [0, BSP_BrushSideCount(brushIdx)).
native bool BSP_BrushSidePlane(int brushIdx, int sideIdx, float normal[3], float &dist);
// Is this side a bevel plane? (0=no, 1=yes, -1=invalid).
native int  BSP_BrushSideBevel(int brushIdx, int sideIdx);
// Is this a thin side? (0=no, 1=yes, -1=invalid).
native int  BSP_BrushSideThin(int brushIdx, int sideIdx);
// TEXDATA index for this side (see BSP_TexDataMaterialName). -1 if invalid or none.
native int  BSP_BrushSideTexData(int brushIdx, int sideIdx);
// Plane-table index for this side (see BSP_PlaneAt).
// -1 if invalid or the side's plane pointer doesn't land on a map_planes entry.
native int  BSP_BrushSidePlaneIndex(int brushIdx, int sideIdx);
// Material name for this side (BSP_BrushSideTexData's). Returns its length, 0 if none or invalid.
stock int   BSP_BrushSideMaterial(int brushIdx, int sideIdx, char[] buf, int maxlen)
{
    return BSP_TexDataMaterialName(BSP_BrushSideTexData(brushIdx, sideIdx), buf, maxlen);
}

// Exact brush geometry / collision (plane-accurate).
// A cbrush_t is a convex polytope = intersection of its sides' half-spaces.
// Solving it directly avoids the derived-AABB blind spot of BSP_FindBrushPairAtSeam.

// True if pos is inside (or on) brushIdx (every side: normal·pos <= dist).
native bool BSP_PointInBrush(int brushIdx, const float pos[3]);

// Brush-accurate contents at pos: walks to the leaf, then ORs the contents of every leaf-brush that actually contains pos.
// More precise than leaf-aggregate BSP_PointContents for thin clip/trigger brushes sharing a mostly-empty leaf.
// 0 if outside the map / no brush contains pos.
native int  BSP_PointContentsBrushes(const float pos[3]);

// Vertical extent of brushIdx at column (x, y), by clipping the line (x,y,t) against every brush plane:
// the exact brush bottom and top Z at an XY point (the seam candidate). false if the column misses the brush footprint,
// counting 0.1u past a vertical side as inside (a seam point on its face, as the seam pairs take it).
native bool BSP_BrushColumnSpan(int brushIdx, float x, float y, float &zMin, float &zMax);
// BSP_BrushColumnSpan returning only the top (zMax).
stock bool  BSP_BrushTopZAt(int brushIdx, float x, float y, float &z)
{
    float zMin;
    return BSP_BrushColumnSpan(brushIdx, x, y, zMin, z);
}

// World-space polygon of brush side sideIdx, counter-clockwise seen from in front of the side, 3 floats a vert (x, y, z).
// Writes up to maxVerts verts: verts must hold maxVerts * 3 floats. Returns the polygon's vert count, 0 if degenerate, -1 if invalid.
// A box-optimized brush has no sides (BSP_BrushSideCount 0, every sideIdx invalid): use BSP_BoxBrushBounds for those.
native int BSP_BrushSideWinding(int brushIdx, int sideIdx, float[] verts, int maxVerts);

// Sweep an AABB [mins,maxs] (relative to its center) from start to end against brushIdx.
// Port of the engine's CM_ClipBoxToBrush / IntersectRayWithBoxBrush (DIST_EPSILON = 1/32),
// so the result matches a real player-hull trace against this one brush.
// mins == maxs is a point trace, bevel sides skipped.
// Fills fraction (1.0 = no hit), endpos (start + fraction * (end - start)), hit plane normal, startSolid.
// Returns -1 = invalid brush, 0 = no contact, 1 = contact (or startSolid).
native int BSP_BrushClipBox(int brushIdx, const float start[3], const float end[3],
                            const float mins[3], const float maxs[3],
                            float &fraction, float endpos[3], float normal[3], bool &startSolid);

// True if the brush-accurate contents at pos include CONTENTS_LADDER.
stock bool BSP_IsLadder(const float pos[3])
{
    return (BSP_PointContentsBrushes(pos) & BSPP_CONTENTS_LADDER) != 0;
}

// Leaf accessors
// Brushes belonging to a leaf in BSP visit order (first SOLID hit wins). Returns the leaf's brush count.
native int  BSP_LeafBrushes(int leafIdx, int[] brushes, int maxBrushes);

native int  BSP_LeafContents(int leafIdx);
native int  BSP_LeafCluster(int leafIdx);    // PVS cluster index
native int  BSP_LeafArea(int leafIdx);       // area portal grouping (low 9 bits)
native int  BSP_LeafFlags(int leafIdx);      // misc flags (high 7 bits of the same short)
// Displacements touching this leaf (BSP_Disp* dispIdx). Returns the leaf's displacement count.
native int  BSP_LeafDisps(int leafIdx, int[] disps, int maxDisps);
// Leaf AABB via BSP tree-walk (splits parent box on axis-aligned planes). Lazy-built.
// World tree only: brush-entity submodel leaves/nodes return false (also BSP_NodeBounds).
native bool BSP_LeafBounds(int leafIdx, float mins[3], float maxs[3]);

// Sentinel leaf indices. EmptyLeaf = void leaf, SolidLeaf = fully-solid leaf.
native int  BSP_EmptyLeaf();
native int  BSP_SolidLeaf();

// Node accessors (manual BSP walking, LeafAtPoint usually suffices)
native bool BSP_NodePlane(int nodeIdx, float normal[3], float &dist);
// Negative child encodes a leaf via `leafIdx = -1 - child`.
native bool BSP_NodeChildren(int nodeIdx, int &leftChild, int &rightChild);
// Node AABB via BSP tree-walk (same cache as LeafBounds).
native bool BSP_NodeBounds(int nodeIdx, float mins[3], float maxs[3]);

// Plane table access
// planeIdx in [0, BSP_PlaneCount())
native bool BSP_PlaneAt(int planeIdx, float normal[3], float &dist);
// PLANE_X(0)/Y(1)/Z(2)/ANYX(3)/ANYY(4)/ANYZ(5).
native int  BSP_PlaneType(int planeIdx);

// Box brush (cboxbrush_t) - SIMD-optimized axis-aligned brushes.
// boxIdx in [0, BSP_BoxBrushCount()).
native bool BSP_BoxBrushBounds(int boxIdx, float mins[3], float maxs[3]);
// Original cbrush_t index this box brush was derived from.
native int  BSP_BoxBrushOriginalBrush(int boxIdx);
// Per-face TEXDATA indices: texData[6] = {-X,-Y,-Z,+X,+Y,+Z}, -1 for a face without one (as BSP_BrushSideTexData).
// Not a physics surfaceprop index.
native bool BSP_BoxBrushTexData(int boxIdx, int texData[6]);
// Contents flags of the box's original brush.
stock int   BSP_BoxBrushContents(int boxIdx)
{
    return BSP_BrushContents(BSP_BoxBrushOriginalBrush(boxIdx));
}

// Submodels (cmodel_t) - for func_brush, doors, breakables etc.
// modelIdx in [0, BSP_CModelCount()). modelIdx 0 is the world model.
// Bounds are model-local, padded 1 unit per side by the engine.
native bool BSP_CModelBounds(int modelIdx, float mins[3], float maxs[3]);
native bool BSP_CModelOrigin(int modelIdx, float origin[3]);
// Root BSP node for this submodel's collision tree.
native int  BSP_CModelHeadnode(int modelIdx);

// Next brush index >= startIdx with any of these CONTENTS_* bits, -1 when none remain: call again with result + 1 to iterate.
native int  BSP_FindBrushWithContents(int contents, int startIdx = 0);

// BSP_FindBrushWithContents for ladders. (func_ladder entities: BSP_FindEntityByKeyValue + BSP_EntityBrushBounds.)
stock int   BSP_FindLadderBrush(int startIdx = 0)
{
    return BSP_FindBrushWithContents(BSPP_CONTENTS_LADDER, startIdx);
}

// Caches
// Drops BSP-Peek's caches of the engine's BSP data and builds the brush AABB cache again now (one pass over the brushes);
// the others are built by their first reader.
// Returns the brush count (0 = ext unable to read BSP data).
native int BSP_RebuildCache();
