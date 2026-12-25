#if !defined _bsppeek_included
    #include <bsppeek>
#endif
#if defined _bsppeek_disp_included
    #endinput
#endif
#define _bsppeek_disp_included

// Displacement surfaces: engine collision trees, BSP file fallback.

// Displacements
// Primary path: reads the CDispCollTree array from engine memory (canonical post-stitching verts).
// Fallback: meshes built from the BSP file's lumps (DISPINFO/DISP_VERTS/FACES) on first use.
// Unified queries use the engine reader when BSP_DispReady(), else fall back to disk automatically.
// dispIdx is a displacement's engine tree index, which is also its disk index.

// - Unified queries (engine-first, disk fallback) -

// Highest world-space Z at (x, y) across all displacements that contain the XY query point,
// that displacement in dispIdx and its triangle's plane normal, out of the surface (down on a ceiling displacement).
// Returns BSPP_NO_HEIGHT (dispIdx -1, a zero normal) if none.
native float BSP_DispHeightAt(float x, float y, int &dispIdx = 0, float normal[3] = NULL_VECTOR);

// True if a displacement triangle contains (x, y).
stock bool   BSP_IsOnDisp(float x, float y)
{
    return BSP_DispHeightAt(x, y) != BSPP_NO_HEIGHT;
}

// Every distinct Z at (x,y) (not just the highest). Useful for stacked disps (e.g., underground shell + ground surface).
native int   BSP_DispHeightAtMulti(float x, float y, float[] heights, int maxHeights);

// Nearest displacement triangle to pos within maxDist (<= 0: no limit), as BSP_RtStaticPropNearestTri for props.
// Returns the distance (-1.0 if none), and fills its displacement (-1 if none), the tri's plane normal and 3 world-space verts.
// Reveals the true collision-mesh orientation at a seam (the hull-contact normal is coarse). Works on near-vertical disp walls.
native float BSP_DispNearestTri(const float pos[3], float maxDist = 0.0, int &dispIdx = 0, float normal[3] = NULL_VECTOR,
                                float v0[3] = NULL_VECTOR, float v1[3] = NULL_VECTOR, float v2[3] = NULL_VECTOR);

// - Engine accessors (no fallback, check BSP_DispReady first) -

// True once engine globals have been resolved AND tree count > 0.
native bool  BSP_DispReady();

// Number of CDispCollTree entries (canonical engine count).
native int   BSP_DispCount();

// Engine AABB for disp tree[dispIdx].
native bool  BSP_DispBounds(int dispIdx, float mins[3], float maxs[3]);

// m_nPower from engine tree[dispIdx].
native int   BSP_DispPower(int dispIdx);

// m_nContents from engine tree[dispIdx] (CONTENTS_* flags).
native int   BSP_DispContents(int dispIdx);

// Physics surfaceprop indices of engine tree[dispIdx]: $surfaceprop..$surfaceprop4.
// alphaProp = $surfacepropalpha: garbage unless the material sets it.
native bool  BSP_DispSurfaceProps(int dispIdx, int props[4], int &alphaProp = 0);

// Vertex/triangle counts from engine tree[dispIdx].
native int   BSP_DispVertCount(int dispIdx);
native int   BSP_DispTriCount(int dispIdx);

// One vertex position from engine tree's m_aVerts buffer.
native bool  BSP_DispVert(int dispIdx, int vertIdx, float pos[3]);
// One collision triangle's 3 world-space vertices, triIdx in [0, BSP_DispTriCount(dispIdx)) (as BSP_RtStaticPropTri for props).
native bool  BSP_DispTri(int dispIdx, int triIdx, float v0[3], float v1[3], float v2[3]);

// - Disk-only explicit access -
// Disk-parsed disp data, separate from engine reader.
// Unparsed entries keep their slot (BSP_DispDiskBounds returns false).

native int   BSP_DispDiskCount();
native bool  BSP_DispDiskBounds(int dispIdx, float mins[3], float maxs[3]);
