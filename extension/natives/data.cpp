#include "natives.h"
#include "bsp_data.h"
#include "bsp_lumps.h"
#include "bspflags.h"

// Counts
cell_t N_BrushCount(IPluginContext *, const cell_t *)
{
	return BSPData::BrushCount();
}

cell_t N_BrushSideTableCount(IPluginContext *, const cell_t *)
{
	return BSPData::BrushSideTableCount();
}

cell_t N_LeafCount(IPluginContext *, const cell_t *)
{
	return BSPData::LeafCount();
}

cell_t N_NodeCount(IPluginContext *, const cell_t *)
{
	return BSPData::NodeCount();
}

cell_t N_PlaneCount(IPluginContext *, const cell_t *)
{
	return BSPData::PlaneCount();
}

cell_t N_BoxBrushCount(IPluginContext *, const cell_t *)
{
	return BSPData::BoxBrushCount();
}

cell_t N_CModelCount(IPluginContext *, const cell_t *)
{
	return BSPData::CModelCount();
}

cell_t N_AreaCount(IPluginContext *, const cell_t *)
{
	return BSPData::AreaCount();
}

cell_t N_AreaPortalCount(IPluginContext *, const cell_t *)
{
	return BSPData::AreaPortalCount();
}

cell_t N_ClusterCount(IPluginContext *, const cell_t *)
{
	return BSPData::ClusterCount();
}

// Visibility (PVS)
cell_t N_ClustersVisible(IPluginContext *, const cell_t *params)
{
	return BSPData::ClustersVisible(params[1], params[2]) ? 1 : 0;
}

cell_t N_LeavesVisible(IPluginContext *, const cell_t *params)
{
	return BSPData::LeavesVisible(params[1], params[2]) ? 1 : 0;
}

cell_t N_VisRowDecompress(IPluginContext *pCtx, const cell_t *params)
{
	int maxBytes;
	if (!size_arg(pCtx, params[3], "maxBytes", maxBytes))
	{
		return 0;
	}
	// MAX_MAP_CLUSTERS = 65536: 8192 bytes a row.
	uint8_t row[8192];
	int n = BSPData::VisRowDecompress(params[1], row, (int)sizeof(row));
	return array_out(pCtx, params[2], maxBytes, row, n, [](uint8_t b) { return (cell_t)b; });
}

// Areas / area portals
cell_t N_AreaInfo(IPluginContext *pCtx, const cell_t *params)
{
	int numPortals = 0, firstPortal = 0;
	bool ok = BSPData::AreaInfo(params[1], numPortals, firstPortal);
	*phys(pCtx, params[2]) = numPortals;
	*phys(pCtx, params[3]) = firstPortal;
	return ok ? 1 : 0;
}

cell_t N_AreaPortalInfo(IPluginContext *pCtx, const cell_t *params)
{
	int v[5] = {0, 0, 0, 0, 0}; // portalKey, otherArea, firstClipVert, clipVerts, planenum
	bool ok = BSPData::AreaPortalInfo(params[1], v[0], v[1], v[2], v[3], v[4]);
	for (int k = 0; k < 5; ++k)
	{
		*phys(pCtx, params[2 + k]) = v[k];
	}
	return ok ? 1 : 0;
}

// Misc
cell_t N_MapPathName(IPluginContext *pCtx, const cell_t *params)
{
	return string_native(pCtx, params, 1, 2, [](char *buf, int maxlen) { BSPData::MapPathName(buf, maxlen); });
}

cell_t N_EmptyLeaf(IPluginContext *, const cell_t *)
{
	return BSPData::EmptyLeaf();
}

cell_t N_SolidLeaf(IPluginContext *, const cell_t *)
{
	return BSPData::SolidLeaf();
}

// Point queries
cell_t N_LeafAtPoint(IPluginContext *pCtx, const cell_t *params)
{
	float p[3];
	cell_to_float3(pCtx, params[1], p);
	return BSPData::LeafAtPoint(p);
}

cell_t N_PointContents(IPluginContext *pCtx, const cell_t *params)
{
	float p[3];
	cell_to_float3(pCtx, params[1], p);
	return BSPData::PointContents(p);
}

// Brush accessors
cell_t N_BrushContents(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushContents(params[1]);
}

cell_t N_BrushBounds(IPluginContext *pCtx, const cell_t *params)
{
	float mins[3], maxs[3];
	bool ok = BSPData::BrushBounds(params[1], mins, maxs);
	float3_to_cell_ok(pCtx, params[2], mins, ok);
	float3_to_cell_ok(pCtx, params[3], maxs, ok);
	return ok ? 1 : 0;
}

cell_t N_IsBoxBrush(IPluginContext *, const cell_t *params)
{
	return BSPData::IsBoxBrush(params[1]) ? 1 : 0;
}

cell_t N_BrushSideCount(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushSideCount(params[1]);
}

cell_t N_BrushRaw(IPluginContext *pCtx, const cell_t *params)
{
	int rawNumSides = 0, firstSide = 0, contents = 0;
	bool ok = BSPData::BrushRaw(params[1], rawNumSides, firstSide, contents);
	*phys(pCtx, params[2]) = ok ? rawNumSides : -1;
	*phys(pCtx, params[3]) = ok ? firstSide : -1;
	*phys(pCtx, params[4]) = ok ? contents : 0;
	return ok ? 1 : 0;
}

cell_t N_BrushSidePlane(IPluginContext *pCtx, const cell_t *params)
{
	float normal[3] = {0, 0, 0};
	float dist = 0.0f;
	bool ok = BSPData::BrushSidePlane(params[1], params[2], normal, dist);
	float3_to_cell(pCtx, params[3], normal);
	*phys(pCtx, params[4]) = sp_ftoc(dist);
	return ok ? 1 : 0;
}

cell_t N_BrushSideBevel(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushSideBevel(params[1], params[2]);
}

cell_t N_BrushSideThin(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushSideThin(params[1], params[2]);
}

cell_t N_BrushSideTexData(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushSideTexData(params[1], params[2]);
}

cell_t N_BrushSidePlaneIndex(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushSidePlaneIndex(params[1], params[2]);
}

// cbrushside_t.surfaceIndex is already a texdata index.
cell_t N_BrushSideMaterial(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	return string_native(pCtx, params, 3, 4,
						 [&](char *buf, int maxlen)
						 {
							 int texData = BSPData::BrushSideTexData(params[1], params[2]);
							 if (texData >= 0)
							 {
								 BSPLumps::TexDataMaterialName(texData, buf, maxlen);
							 }
						 });
}

// Exact brush geometry / collision (plane-accurate)
cell_t N_PointInBrush(IPluginContext *pCtx, const cell_t *params)
{
	float p[3];
	cell_to_float3(pCtx, params[2], p);
	return BSPData::PointInBrush(params[1], p) ? 1 : 0;
}

cell_t N_PointContentsBrushes(IPluginContext *pCtx, const cell_t *params)
{
	float p[3];
	cell_to_float3(pCtx, params[1], p);
	return BSPData::PointContentsBrushes(p);
}

cell_t N_BrushColumnSpan(IPluginContext *pCtx, const cell_t *params)
{
	float zMin = 0.0f, zMax = 0.0f;
	bool ok = BSPData::BrushColumnSpan(params[1], sp_ctof(params[2]), sp_ctof(params[3]), zMin, zMax);
	*phys(pCtx, params[4]) = sp_ftoc(ok ? zMin : 0.0f);
	*phys(pCtx, params[5]) = sp_ftoc(ok ? zMax : 0.0f);
	return ok ? 1 : 0;
}

cell_t N_BrushTopZAt(IPluginContext *pCtx, const cell_t *params)
{
	float z = 0.0f;
	bool ok = BSPData::BrushTopZAt(params[1], sp_ctof(params[2]), sp_ctof(params[3]), z);
	*phys(pCtx, params[4]) = sp_ftoc(ok ? z : 0.0f);
	return ok ? 1 : 0;
}

cell_t N_BrushSideWinding(IPluginContext *pCtx, const cell_t *params)
{
	int maxVerts;
	if (!size_arg(pCtx, params[4], "maxVerts", maxVerts))
	{
		return 0;
	}
	const int kMaxVerts = 256;
	float verts[kMaxVerts * 3];
	int total = BSPData::BrushSideWinding(params[1], params[2], verts, kMaxVerts);
	cell_t *out = phys(pCtx, params[3]);
	// float[][3] starts with one indirection cell per row (absolute address since SM 1.11, relative before).
	bool direct = pCtx->GetRuntime()->UsesDirectArrays();
	for (int i = 0; i < total && i < maxVerts && i < kMaxVerts; ++i)
	{
		// If maxVerts exceeds the plugin's first dimension, cells past it are vert data, not row addresses.
		ucell_t rowAddr = direct ? (ucell_t)out[i] : (ucell_t)params[3] + i * sizeof(cell_t) + (ucell_t)out[i];
		cell_t *row = nullptr;
		if (pCtx->LocalToPhysAddr((cell_t)rowAddr, &row) != SP_ERROR_NONE)
		{
			return pCtx->ThrowNativeError("verts row %d is not a valid array row (maxVerts %d larger than verts?)", i, params[4]);
		}
		for (int k = 0; k < 3; ++k)
		{
			row[k] = sp_ftoc(verts[i * 3 + k]);
		}
	}
	return total;
}

cell_t N_BrushClipBox(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3], mins[3], maxs[3];
	cell_to_float3(pCtx, params[2], start);
	cell_to_float3(pCtx, params[3], end);
	cell_to_float3(pCtx, params[4], mins);
	cell_to_float3(pCtx, params[5], maxs);
	float frac = 1.0f, normal[3] = {0, 0, 0};
	bool startSolid = false;
	int rc = BSPData::BrushClipBox(params[1], start, end, mins, maxs, frac, normal, startSolid);
	*phys(pCtx, params[6]) = sp_ftoc(frac);
	float3_to_cell(pCtx, params[7], normal);
	*phys(pCtx, params[8]) = startSolid ? 1 : 0;
	return rc;
}

// Leaf accessors
cell_t N_LeafBrushes(IPluginContext *pCtx, const cell_t *params)
{
	int max;
	if (!size_arg(pCtx, params[3], "max", max))
	{
		return 0;
	}
	const uint16_t *list = nullptr;
	int n = BSPData::LeafBrushes(params[1], list);
	return n < 0 ? -1 : array_out(pCtx, params[2], max, list, n, [](uint16_t b) { return (cell_t)b; });
}

cell_t N_LeafContents(IPluginContext *, const cell_t *params)
{
	return BSPData::LeafContents(params[1]);
}

cell_t N_LeafCluster(IPluginContext *, const cell_t *params)
{
	return BSPData::LeafCluster(params[1]);
}

cell_t N_LeafArea(IPluginContext *, const cell_t *params)
{
	return BSPData::LeafArea(params[1]);
}

cell_t N_LeafFlags(IPluginContext *, const cell_t *params)
{
	return BSPData::LeafFlags(params[1]);
}

cell_t N_LeafDispListStart(IPluginContext *, const cell_t *params)
{
	return BSPData::LeafDispListStart(params[1]);
}

cell_t N_LeafDispCount(IPluginContext *, const cell_t *params)
{
	return BSPData::LeafDispCount(params[1]);
}

cell_t N_LeafBounds(IPluginContext *pCtx, const cell_t *params)
{
	float mins[3], maxs[3];
	bool ok = BSPData::LeafBounds(params[1], mins, maxs);
	float3_to_cell_ok(pCtx, params[2], mins, ok);
	float3_to_cell_ok(pCtx, params[3], maxs, ok);
	return ok ? 1 : 0;
}

// Node accessors (manual BSP walking)
cell_t N_NodePlane(IPluginContext *pCtx, const cell_t *params)
{
	float normal[3] = {0, 0, 0};
	float dist = 0.0f;
	bool ok = BSPData::NodePlane(params[1], normal, dist);
	float3_to_cell(pCtx, params[2], normal);
	*phys(pCtx, params[3]) = sp_ftoc(dist);
	return ok ? 1 : 0;
}

cell_t N_NodeChildren(IPluginContext *pCtx, const cell_t *params)
{
	int left = -1, right = -1;
	bool ok = BSPData::NodeChildren(params[1], left, right);
	*phys(pCtx, params[2]) = left;
	*phys(pCtx, params[3]) = right;
	return ok ? 1 : 0;
}

cell_t N_NodeBounds(IPluginContext *pCtx, const cell_t *params)
{
	float mins[3], maxs[3];
	bool ok = BSPData::NodeBounds(params[1], mins, maxs);
	float3_to_cell_ok(pCtx, params[2], mins, ok);
	float3_to_cell_ok(pCtx, params[3], maxs, ok);
	return ok ? 1 : 0;
}

// Plane table access
cell_t N_PlaneAt(IPluginContext *pCtx, const cell_t *params)
{
	float normal[3] = {0, 0, 0};
	float dist = 0.0f;
	bool ok = BSPData::PlaneAt(params[1], normal, dist);
	float3_to_cell(pCtx, params[2], normal);
	*phys(pCtx, params[3]) = sp_ftoc(dist);
	return ok ? 1 : 0;
}

cell_t N_PlaneType(IPluginContext *, const cell_t *params)
{
	return BSPData::PlaneType(params[1]);
}

// Box brush (cboxbrush_t) accessors
cell_t N_BoxBrushBounds(IPluginContext *pCtx, const cell_t *params)
{
	float mins[3], maxs[3];
	bool ok = BSPData::BoxBrushBounds(params[1], mins, maxs);
	float3_to_cell_ok(pCtx, params[2], mins, ok);
	float3_to_cell_ok(pCtx, params[3], maxs, ok);
	return ok ? 1 : 0;
}

cell_t N_BoxBrushOriginalBrush(IPluginContext *, const cell_t *params)
{
	return BSPData::BoxBrushOriginalBrush(params[1]);
}

cell_t N_BoxBrushSurfaceIndex(IPluginContext *pCtx, const cell_t *params)
{
	int surf[6] = {0};
	bool ok = BSPData::BoxBrushSurfaceIndex(params[1], surf);
	cell_t *out = phys(pCtx, params[2]);
	for (int i = 0; i < 6; ++i)
	{
		out[i] = ok ? surf[i] : 0;
	}
	return ok ? 1 : 0;
}

cell_t N_BoxBrushContents(IPluginContext *, const cell_t *params)
{
	return BSPData::BoxBrushContents(params[1]);
}

// Submodel (cmodel_t) accessors
cell_t N_CModelBounds(IPluginContext *pCtx, const cell_t *params)
{
	float mins[3], maxs[3];
	bool ok = BSPData::CModelBounds(params[1], mins, maxs);
	float3_to_cell_ok(pCtx, params[2], mins, ok);
	float3_to_cell_ok(pCtx, params[3], maxs, ok);
	return ok ? 1 : 0;
}

cell_t N_CModelOrigin(IPluginContext *pCtx, const cell_t *params)
{
	float origin[3] = {0, 0, 0};
	bool ok = BSPData::CModelOrigin(params[1], origin);
	float3_to_cell(pCtx, params[2], origin);
	return ok ? 1 : 0;
}

cell_t N_CModelHeadnode(IPluginContext *, const cell_t *params)
{
	return BSPData::CModelHeadnode(params[1]);
}

// "High-level" pixelsurf
cell_t N_FindBrushPairAtSeam(IPluginContext *pCtx, const cell_t *params)
{
	float p[3];
	cell_to_float3(pCtx, params[1], p);
	int lower = -1, upper = -1;
	bool ok = BSPData::FindBrushPairAtSeam(p, sp_ctof(params[2]), lower, upper);
	*phys(pCtx, params[3]) = lower;
	*phys(pCtx, params[4]) = upper;
	return ok ? 1 : 0;
}

cell_t N_FindBoxBrushPairAtSeam(IPluginContext *pCtx, const cell_t *params)
{
	float p[3];
	cell_to_float3(pCtx, params[1], p);
	int lower = -1, upper = -1;
	bool ok = BSPData::FindBoxBrushPairAtSeam(p, sp_ctof(params[2]), lower, upper);
	*phys(pCtx, params[3]) = lower;
	*phys(pCtx, params[4]) = upper;
	return ok ? 1 : 0;
}

cell_t N_LeafBrushPairAtSeam(IPluginContext *pCtx, const cell_t *params)
{
	float p[3];
	cell_to_float3(pCtx, params[1], p);
	int v[5] = {-1, -1, -1, -1, -1}; // lower, upper, leaf, lowerPos, upperPos
	bool ok = BSPData::LeafBrushPairAtSeam(p, sp_ctof(params[2]), v[0], v[1], v[2], v[3], v[4]);
	for (int k = 0; k < 5; ++k)
	{
		*phys(pCtx, params[3 + k]) = v[k];
	}
	return ok ? 1 : 0;
}

// Brush AABB cache management
cell_t N_RebuildCache(IPluginContext *, const cell_t *)
{
	BSPData::RebuildCache();
	return BSPData::BrushCount();
}

cell_t N_RebuildCacheAsync(IPluginContext *, const cell_t *)
{
	BSPData::RebuildCacheAsync();
	return BSPData::BrushCount();
}

cell_t N_CacheIsBuilding(IPluginContext *, const cell_t *)
{
	return BSPData::CacheIsBuilding() ? 1 : 0;
}

cell_t N_FindLadderBrush(IPluginContext *, const cell_t *params)
{
	return BSPData::FindBrushWithContents(params[1], CONTENTS_LADDER);
}

extern const sp_nativeinfo_t g_DataNatives[] = {
	// Misc
	{"BSP_MapPathName", N_MapPathName},
	{"BSP_EmptyLeaf", N_EmptyLeaf},
	{"BSP_SolidLeaf", N_SolidLeaf},

	// Counts
	{"BSP_BrushCount", N_BrushCount},
	{"BSP_BrushSideTableCount", N_BrushSideTableCount},
	{"BSP_LeafCount", N_LeafCount},
	{"BSP_NodeCount", N_NodeCount},
	{"BSP_PlaneCount", N_PlaneCount},
	{"BSP_BoxBrushCount", N_BoxBrushCount},
	{"BSP_CModelCount", N_CModelCount},
	{"BSP_AreaCount", N_AreaCount},
	{"BSP_AreaPortalCount", N_AreaPortalCount},
	{"BSP_ClusterCount", N_ClusterCount},

	// Visibility (PVS)
	{"BSP_ClustersVisible", N_ClustersVisible},
	{"BSP_LeavesVisible", N_LeavesVisible},
	{"BSP_VisRowDecompress", N_VisRowDecompress},

	// Areas / area portals
	{"BSP_AreaInfo", N_AreaInfo},
	{"BSP_AreaPortalInfo", N_AreaPortalInfo},

	// Point queries
	{"BSP_LeafAtPoint", N_LeafAtPoint},
	{"BSP_PointContents", N_PointContents},

	// Brush accessors
	{"BSP_BrushContents", N_BrushContents},
	{"BSP_BrushBounds", N_BrushBounds},
	{"BSP_IsBoxBrush", N_IsBoxBrush},
	{"BSP_BrushSideCount", N_BrushSideCount},
	{"BSP_BrushRaw", N_BrushRaw},
	{"BSP_BrushSidePlane", N_BrushSidePlane},
	{"BSP_BrushSideBevel", N_BrushSideBevel},
	{"BSP_BrushSideThin", N_BrushSideThin},
	{"BSP_BrushSideTexData", N_BrushSideTexData},
	{"BSP_BrushSidePlaneIndex", N_BrushSidePlaneIndex},
	{"BSP_BrushSideMaterial", N_BrushSideMaterial},

	// Exact brush geometry / collision (plane-accurate)
	{"BSP_PointInBrush", N_PointInBrush},
	{"BSP_PointContentsBrushes", N_PointContentsBrushes},
	{"BSP_BrushColumnSpan", N_BrushColumnSpan},
	{"BSP_BrushTopZAt", N_BrushTopZAt},
	{"BSP_BrushSideWinding", N_BrushSideWinding},
	{"BSP_BrushClipBox", N_BrushClipBox},

	// Leaf accessors
	{"BSP_LeafBrushes", N_LeafBrushes},
	{"BSP_LeafContents", N_LeafContents},
	{"BSP_LeafCluster", N_LeafCluster},
	{"BSP_LeafArea", N_LeafArea},
	{"BSP_LeafFlags", N_LeafFlags},
	{"BSP_LeafDispListStart", N_LeafDispListStart},
	{"BSP_LeafDispCount", N_LeafDispCount},
	{"BSP_LeafBounds", N_LeafBounds},

	// Node accessors
	{"BSP_NodePlane", N_NodePlane},
	{"BSP_NodeChildren", N_NodeChildren},
	{"BSP_NodeBounds", N_NodeBounds},

	// Plane access
	{"BSP_PlaneAt", N_PlaneAt},
	{"BSP_PlaneType", N_PlaneType},

	// Box brush (cboxbrush_t) accessors
	{"BSP_BoxBrushBounds", N_BoxBrushBounds},
	{"BSP_BoxBrushOriginalBrush", N_BoxBrushOriginalBrush},
	{"BSP_BoxBrushSurfaceIndex", N_BoxBrushSurfaceIndex},
	{"BSP_BoxBrushContents", N_BoxBrushContents},

	// Submodels (cmodel_t)
	{"BSP_CModelBounds", N_CModelBounds},
	{"BSP_CModelOrigin", N_CModelOrigin},
	{"BSP_CModelHeadnode", N_CModelHeadnode},

	// "pixelsurf"
	{"BSP_FindBrushPairAtSeam", N_FindBrushPairAtSeam},
	{"BSP_FindBoxBrushPairAtSeam", N_FindBoxBrushPairAtSeam},
	{"BSP_LeafBrushPairAtSeam", N_LeafBrushPairAtSeam},

	// Brush cache
	{"BSP_RebuildCache", N_RebuildCache},
	{"BSP_RebuildCacheAsync", N_RebuildCacheAsync},
	{"BSP_CacheIsBuilding", N_CacheIsBuilding},

	// Ladders
	{"BSP_FindLadderBrush", N_FindLadderBrush},

	{nullptr, nullptr},
};
