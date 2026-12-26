#if defined _bsppeek_included
    #endinput
#endif
#define _bsppeek_included

// BSP-Peek: the engine's collision BSP (bsppeek/data), seam, texturebug and pixelwalk tests (bsppeek/seam), displacements (bsppeek/disp),
// the BSP file's lumps (bsppeek/lumps), and runtime static props, world traces and surface properties (bsppeek/props).
// Without REQUIRE_EXTENSIONS natives are optional. Calling one while the ext isn't loaded throws, so check BSPPeek_Available() first.

// Source-engine CONTENTS_* constants commonly checked:
#define BSPP_CONTENTS_SOLID       0x1
#define BSPP_CONTENTS_WINDOW      0x2
#define BSPP_CONTENTS_GRATE       0x8
#define BSPP_CONTENTS_WATER       0x20
#define BSPP_CONTENTS_TEAM1       0x800
#define BSPP_CONTENTS_TEAM2       0x1000
#define BSPP_CONTENTS_MOVEABLE    0x4000
#define BSPP_CONTENTS_PLAYERCLIP  0x10000
#define BSPP_CONTENTS_MONSTERCLIP 0x20000
#define BSPP_CONTENTS_MONSTER     0x2000000
#define BSPP_CONTENTS_LADDER      0x20000000
// Engine MASK_PLAYERSOLID.
#define BSPP_MASK_PLAYERSOLID     (BSPP_CONTENTS_SOLID | BSPP_CONTENTS_WINDOW | BSPP_CONTENTS_GRATE | BSPP_CONTENTS_MOVEABLE | BSPP_CONTENTS_PLAYERCLIP | BSPP_CONTENTS_MONSTER)
// Per-team variants: the player mask can also carry TEAM1 (Terrorists) or TEAM2 (CTs).
#define BSPP_MASK_PLAYERSOLID_T   (BSPP_MASK_PLAYERSOLID | BSPP_CONTENTS_TEAM1)
#define BSPP_MASK_PLAYERSOLID_CT  (BSPP_MASK_PLAYERSOLID | BSPP_CONTENTS_TEAM2)

// Bits returned by BSP_SelfTest.
#define BSPP_SELFTEST_BRUSHES     0x01    // BSPData base + brush, side and plane tables sane
#define BSPP_SELFTEST_TREE        0x02    // node, leaf, leaf brush and submodel tables sane
#define BSPP_SELFTEST_BOXBRUSHES  0x04    // cboxbrush_t SIMD table sane
#define BSPP_SELFTEST_VIS         0x08    // visibility blob sane
#define BSPP_SELFTEST_DISP        0x10    // displacement engine reader
#define BSPP_SELFTEST_PROPS       0x20    // the static-prop natives' engine interfaces (surfaceprops: BSP_SurfacePropsReady;
                                          // a missing gamedata offset they use is logged at load)
#define BSPP_SELFTEST_LUMPS       0x40    // disk BSP lumps loaded

// Health check: BSPP_SELFTEST_* bits of the subsystems that resolved + sanity-checked OK.
// A clear bit on a loaded map means a signature or offset broke, not that the map has no such data.
// No BSPP_SELFTEST_BRUSHES when g_BSPData is unresolved or pointing at garbage.
native int BSP_SelfTest();

// Engine build / patch version from the game dir's steam.inf: "ServerVersion=N PatchVersion=X ProductName=Y" into buf,
// returning its length; serverVersion N (0 if unreadable).
// steam.inf bumps every update, so diff it against known-good build (with BSP_SelfTest) when a signature breaks.
native int BSP_EngineBuild(char[] buf, int maxlen, int &serverVersion = 0);

// Conventions:
// - Given an invalid index, or without the data it reads: a bool native returns false, its float and bool outputs 0 and false,
//   its int outputs -1 (bitmasks 0); an int native returns -1 for an index, count or enum, 0 for a bitmask (contents, flags);
//   a float native 0.0 (BSP_StaticPropScale 1.0). Heights and distances say otherwise where they do. Table counts are 0 without data.
//   Traces return -1 when unavailable, 0 for no hit, and then fill their outputs as for a miss (fraction 1.0, endpos the end).
// - Searches return -1 for "nothing found", and their maxDist <= 0 means no limit.
// - Natives filling an array copy up to its given size and return how many values there are, which can be more.
// - Natives filling a string copy up to maxlen - 1 bytes (cut on a UTF-8 boundary) and return the string's whole length,
//   which can be more: maxlen 0 returns only the length. Given an invalid index they write "" and return 0.
// - A negative buffer or array size is a native error, as is a non-finite position, coordinate, height or box.

// Returned for "no height" (BSP_DispHeightAt and its kin, BSP_WaterSurfaceZAt).
#define BSPP_NO_HEIGHT -1.0e30

#include <bsppeek/data>
#include <bsppeek/seam>
#include <bsppeek/disp>
#include <bsppeek/lumps>
#include <bsppeek/props>

stock bool BSPPeek_Available()
{
    return LibraryExists("bsppeek");
}

public Extension __ext_bsppeek = {
    name = "BSP-Peek",
    file = "bsppeek.ext",
#if defined AUTOLOAD_EXTENSIONS
    autoload = 1,
#else
    autoload = 0,
#endif
#if defined REQUIRE_EXTENSIONS
    required = 1,
#else
    required = 0,
#endif
};

#if !defined REQUIRE_EXTENSIONS

public void __ext_bsppeek_SetNTVOptional()
{
    MarkNativeAsOptional("BSP_SelfTest");
    MarkNativeAsOptional("BSP_EngineBuild");
    MarkNativeAsOptional("BSP_MapPathName");
    MarkNativeAsOptional("BSP_EmptyLeaf");
    MarkNativeAsOptional("BSP_SolidLeaf");
    MarkNativeAsOptional("BSP_BrushCount");
    MarkNativeAsOptional("BSP_BrushSideTableCount");
    MarkNativeAsOptional("BSP_LeafCount");
    MarkNativeAsOptional("BSP_NodeCount");
    MarkNativeAsOptional("BSP_PlaneCount");
    MarkNativeAsOptional("BSP_BoxBrushCount");
    MarkNativeAsOptional("BSP_CModelCount");
    MarkNativeAsOptional("BSP_AreaCount");
    MarkNativeAsOptional("BSP_AreaPortalCount");
    MarkNativeAsOptional("BSP_ClusterCount");
    MarkNativeAsOptional("BSP_ClustersVisible");
    MarkNativeAsOptional("BSP_VisRowDecompress");
    MarkNativeAsOptional("BSP_AreaInfo");
    MarkNativeAsOptional("BSP_AreaPortalInfo");
    MarkNativeAsOptional("BSP_LeafAtPoint");
    MarkNativeAsOptional("BSP_PointContents");
    MarkNativeAsOptional("BSP_BrushContents");
    MarkNativeAsOptional("BSP_BrushBounds");
    MarkNativeAsOptional("BSP_IsBoxBrush");
    MarkNativeAsOptional("BSP_BrushSideCount");
    MarkNativeAsOptional("BSP_BrushRaw");
    MarkNativeAsOptional("BSP_BrushSidePlane");
    MarkNativeAsOptional("BSP_BrushSideBevel");
    MarkNativeAsOptional("BSP_BrushSideThin");
    MarkNativeAsOptional("BSP_BrushSideTexData");
    MarkNativeAsOptional("BSP_BrushSidePlaneIndex");
    MarkNativeAsOptional("BSP_PointInBrush");
    MarkNativeAsOptional("BSP_PointContentsBrushes");
    MarkNativeAsOptional("BSP_BrushColumnSpan");
    MarkNativeAsOptional("BSP_BrushSideWinding");
    MarkNativeAsOptional("BSP_BrushClipBox");
    MarkNativeAsOptional("BSP_LeafBrushes");
    MarkNativeAsOptional("BSP_LeafContents");
    MarkNativeAsOptional("BSP_LeafCluster");
    MarkNativeAsOptional("BSP_LeafArea");
    MarkNativeAsOptional("BSP_LeafFlags");
    MarkNativeAsOptional("BSP_LeafDisps");
    MarkNativeAsOptional("BSP_LeafBounds");
    MarkNativeAsOptional("BSP_NodePlane");
    MarkNativeAsOptional("BSP_NodeChildren");
    MarkNativeAsOptional("BSP_NodeBounds");
    MarkNativeAsOptional("BSP_PlaneAt");
    MarkNativeAsOptional("BSP_PlaneType");
    MarkNativeAsOptional("BSP_BoxBrushBounds");
    MarkNativeAsOptional("BSP_BoxBrushOriginalBrush");
    MarkNativeAsOptional("BSP_BoxBrushTexData");
    MarkNativeAsOptional("BSP_CModelBounds");
    MarkNativeAsOptional("BSP_CModelOrigin");
    MarkNativeAsOptional("BSP_CModelHeadnode");
    MarkNativeAsOptional("BSP_FindBrushPairAtSeam");
    MarkNativeAsOptional("BSP_FindBoxBrushPairAtSeam");
    MarkNativeAsOptional("BSP_LeafBrushPairAtSeam");
    MarkNativeAsOptional("BSP_RebuildCache");
    MarkNativeAsOptional("BSP_FindBrushWithContents");
    MarkNativeAsOptional("BSP_SeamCatch");
    MarkNativeAsOptional("BSP_HeadSeamCatch");
    MarkNativeAsOptional("BSP_SeamCandidates");
    MarkNativeAsOptional("BSP_TexturebugCatch");
    MarkNativeAsOptional("BSP_PixelwalkCatch");
    MarkNativeAsOptional("BSP_PixelwalkEnd");
    MarkNativeAsOptional("BSP_WallEdgePoints");
    MarkNativeAsOptional("BSP_OverlayStart");
    MarkNativeAsOptional("BSP_OverlayStep");
    MarkNativeAsOptional("BSP_OverlayKinds");
    MarkNativeAsOptional("BSP_OverlayQueue");
    MarkNativeAsOptional("BSP_OverlayNearest");
    MarkNativeAsOptional("BSP_SeamOrder");
    MarkNativeAsOptional("BSP_DispHeightAt");
    MarkNativeAsOptional("BSP_DispHeightAtMulti");
    MarkNativeAsOptional("BSP_DispNearestTri");
    MarkNativeAsOptional("BSP_DispReady");
    MarkNativeAsOptional("BSP_DispCount");
    MarkNativeAsOptional("BSP_DispBounds");
    MarkNativeAsOptional("BSP_DispPower");
    MarkNativeAsOptional("BSP_DispContents");
    MarkNativeAsOptional("BSP_DispSurfaceProps");
    MarkNativeAsOptional("BSP_DispVertCount");
    MarkNativeAsOptional("BSP_DispTriCount");
    MarkNativeAsOptional("BSP_DispVert");
    MarkNativeAsOptional("BSP_DispTri");
    MarkNativeAsOptional("BSP_DispDiskCount");
    MarkNativeAsOptional("BSP_DispDiskBounds");
    MarkNativeAsOptional("BSP_FileVersion");
    MarkNativeAsOptional("BSP_MapRevision");
    MarkNativeAsOptional("BSP_LumpInfo");
    MarkNativeAsOptional("BSP_HasLighting");
    MarkNativeAsOptional("BSP_EntityLump");
    MarkNativeAsOptional("BSP_EntityCount");
    MarkNativeAsOptional("BSP_EntityClassname");
    MarkNativeAsOptional("BSP_EntityOrigin");
    MarkNativeAsOptional("BSP_EntityKeyValue");
    MarkNativeAsOptional("BSP_EntityModelIndex");
    MarkNativeAsOptional("BSP_FindEntityByKeyValue");
    MarkNativeAsOptional("BSP_TexInfoCount");
    MarkNativeAsOptional("BSP_TexInfoFlags");
    MarkNativeAsOptional("BSP_TexInfoTexData");
    MarkNativeAsOptional("BSP_TexDataCount");
    MarkNativeAsOptional("BSP_TexDataMaterialName");
    MarkNativeAsOptional("BSP_TexDataReflectivity");
    MarkNativeAsOptional("BSP_CubemapCount");
    MarkNativeAsOptional("BSP_CubemapOrigin");
    MarkNativeAsOptional("BSP_CubemapSize");
    MarkNativeAsOptional("BSP_FaceCentroid");
    MarkNativeAsOptional("BSP_NearestCubemap");
    MarkNativeAsOptional("BSP_EdgeCount");
    MarkNativeAsOptional("BSP_EdgeVertices");
    MarkNativeAsOptional("BSP_SurfedgeCount");
    MarkNativeAsOptional("BSP_Surfedge");
    MarkNativeAsOptional("BSP_SurfedgeVertex");
    MarkNativeAsOptional("BSP_VertexCount");
    MarkNativeAsOptional("BSP_VertexPos");
    MarkNativeAsOptional("BSP_FaceCount");
    MarkNativeAsOptional("BSP_FacePlaneIndex");
    MarkNativeAsOptional("BSP_FaceFirstEdge");
    MarkNativeAsOptional("BSP_FaceEdgeCount");
    MarkNativeAsOptional("BSP_FaceTexInfo");
    MarkNativeAsOptional("BSP_FaceDispInfo");
    MarkNativeAsOptional("BSP_FaceArea");
    MarkNativeAsOptional("BSP_FaceLightStyles");
    MarkNativeAsOptional("BSP_FaceOrigFace");
    MarkNativeAsOptional("BSP_FaceLightOfs");
    MarkNativeAsOptional("BSP_LeafFaceTableCount");
    MarkNativeAsOptional("BSP_LeafFaces");
    MarkNativeAsOptional("BSP_WorldlightCount");
    MarkNativeAsOptional("BSP_WorldlightOrigin");
    MarkNativeAsOptional("BSP_WorldlightIntensity");
    MarkNativeAsOptional("BSP_WorldlightNormal");
    MarkNativeAsOptional("BSP_WorldlightType");
    MarkNativeAsOptional("BSP_WorldlightStyle");
    MarkNativeAsOptional("BSP_WorldlightCluster");
    MarkNativeAsOptional("BSP_WorldlightShadowCastOffset");
    MarkNativeAsOptional("BSP_WorldlightStopDot");
    MarkNativeAsOptional("BSP_WorldlightStopDot2");
    MarkNativeAsOptional("BSP_WorldlightExponent");
    MarkNativeAsOptional("BSP_WorldlightRadius");
    MarkNativeAsOptional("BSP_WorldlightConstantAttn");
    MarkNativeAsOptional("BSP_WorldlightLinearAttn");
    MarkNativeAsOptional("BSP_WorldlightQuadraticAttn");
    MarkNativeAsOptional("BSP_WorldlightFlags");
    MarkNativeAsOptional("BSP_WorldlightTexInfo");
    MarkNativeAsOptional("BSP_WorldlightOwner");
    MarkNativeAsOptional("BSP_StaticPropCount");
    MarkNativeAsOptional("BSP_StaticPropVersion");
    MarkNativeAsOptional("BSP_StaticPropOrigin");
    MarkNativeAsOptional("BSP_StaticPropAngles");
    MarkNativeAsOptional("BSP_StaticPropSolid");
    MarkNativeAsOptional("BSP_StaticPropFlags");
    MarkNativeAsOptional("BSP_StaticPropModelName");
    MarkNativeAsOptional("BSP_StaticPropSkin");
    MarkNativeAsOptional("BSP_StaticPropFadeDist");
    MarkNativeAsOptional("BSP_StaticPropForcedFadeScale");
    MarkNativeAsOptional("BSP_StaticPropLightingOrigin");
    MarkNativeAsOptional("BSP_StaticPropFlagsEx");
    MarkNativeAsOptional("BSP_StaticPropScale");
    MarkNativeAsOptional("BSP_StaticPropLeaves");
    MarkNativeAsOptional("BSP_NearestStaticProp");
    MarkNativeAsOptional("BSP_LeafWaterCount");
    MarkNativeAsOptional("BSP_LeafWaterData");
    MarkNativeAsOptional("BSP_WaterSurfaceZAt");
    MarkNativeAsOptional("BSP_EntityBrushBounds");
    MarkNativeAsOptional("BSP_TriggerPushVelocity");
    MarkNativeAsOptional("BSP_EntityTargetOrigin");
    MarkNativeAsOptional("BSP_RtStaticPropCount");
    MarkNativeAsOptional("BSP_RtStaticPropBounds");
    MarkNativeAsOptional("BSP_RtStaticPropOrigin");
    MarkNativeAsOptional("BSP_RtStaticPropAngles");
    MarkNativeAsOptional("BSP_RtStaticPropSolid");
    MarkNativeAsOptional("BSP_RtStaticPropSolidFlags");
    MarkNativeAsOptional("BSP_RtStaticPropModelName");
    MarkNativeAsOptional("BSP_RtStaticPropAtRay");
    MarkNativeAsOptional("BSP_RtStaticPropTriCount");
    MarkNativeAsOptional("BSP_RtStaticPropTri");
    MarkNativeAsOptional("BSP_RtStaticPropNearestTri");
    MarkNativeAsOptional("BSP_StaticPropTraceHull");
    MarkNativeAsOptional("BSP_RtStaticPropTraceHull");
    MarkNativeAsOptional("BSP_TraceHull");
    MarkNativeAsOptional("BSP_SurfacePropsReady");
    MarkNativeAsOptional("BSP_SurfacePropCount");
    MarkNativeAsOptional("BSP_SurfacePropName");
    MarkNativeAsOptional("BSP_SurfacePropIndex");
    MarkNativeAsOptional("BSP_SurfacePropData");
    MarkNativeAsOptional("BSP_SurfacePropAddress");
}
#endif
