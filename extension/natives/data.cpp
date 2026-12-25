#include "natives.h"
#include "bsp_brush_geom.h"
#include "bsp_data.h"

// Counts
static cell_t N_BrushCount(IPluginContext *, const cell_t *)
{
	return BSPData::BrushCount();
}

static cell_t N_BrushSideTableCount(IPluginContext *, const cell_t *)
{
	return BSPData::BrushSideTableCount();
}

static cell_t N_LeafCount(IPluginContext *, const cell_t *)
{
	return BSPData::LeafCount();
}

static cell_t N_NodeCount(IPluginContext *, const cell_t *)
{
	return BSPData::NodeCount();
}

static cell_t N_PlaneCount(IPluginContext *, const cell_t *)
{
	return BSPData::PlaneCount();
}

static cell_t N_BoxBrushCount(IPluginContext *, const cell_t *)
{
	return BSPData::BoxBrushCount();
}

static cell_t N_CModelCount(IPluginContext *, const cell_t *)
{
	return BSPData::CModelCount();
}

static cell_t N_AreaCount(IPluginContext *, const cell_t *)
{
	return BSPData::AreaCount();
}

static cell_t N_AreaPortalCount(IPluginContext *, const cell_t *)
{
	return BSPData::AreaPortalCount();
}

static cell_t N_ClusterCount(IPluginContext *, const cell_t *)
{
	return BSPData::ClusterCount();
}

// Visibility (PVS)
static cell_t N_ClustersVisible(IPluginContext *, const cell_t *params)
{
	return BSPData::ClustersVisible(params[1], params[2]) ? 1 : 0;
}

static cell_t N_VisRowDecompress(IPluginContext *pCtx, const cell_t *params)
{
	int maxBytes;
	if (!SizeArg(pCtx, params[3], "maxBytes", maxBytes))
	{
		return 0;
	}
	// MAX_MAP_CLUSTERS = 65536: 8192 bytes a row.
	if (params[1] < 0 || params[1] >= BSPData::ClusterCount())
	{
		return -1;
	}
	uint8_t row[8192];
	int n = BSPData::VisRowDecompress(params[1], row, (int)sizeof(row));
	return ArrayOut(pCtx, params[2], maxBytes, row, n, [](uint8_t b) { return (cell_t)b; });
}

// Areas / area portals
static cell_t N_AreaInfo(IPluginContext *pCtx, const cell_t *params)
{
	int numPortals = -1, firstPortal = -1;
	bool ok = BSPData::AreaInfo(params[1], numPortals, firstPortal);
	*Phys(pCtx, params[2]) = numPortals;
	*Phys(pCtx, params[3]) = firstPortal;
	return ok ? 1 : 0;
}

static cell_t N_AreaPortalInfo(IPluginContext *pCtx, const cell_t *params)
{
	int v[5] = {-1, -1, -1, -1, -1}; // portalKey, otherArea, firstClipVert, clipVerts, planenum
	bool ok = BSPData::AreaPortalInfo(params[1], v[0], v[1], v[2], v[3], v[4]);
	for (int k = 0; k < 5; ++k)
	{
		*Phys(pCtx, params[2 + k]) = v[k];
	}
	return ok ? 1 : 0;
}

// Misc
static cell_t N_MapPathName(IPluginContext *pCtx, const cell_t *params)
{
	return StringNative(pCtx, params, 1, 2, [](char *buf, int maxlen) { return BSPData::MapPathName(buf, maxlen); });
}

static cell_t N_EmptyLeaf(IPluginContext *, const cell_t *)
{
	return BSPData::EmptyLeaf();
}

static cell_t N_SolidLeaf(IPluginContext *, const cell_t *)
{
	return BSPData::SolidLeaf();
}

// Point queries
static cell_t N_LeafAtPoint(IPluginContext *pCtx, const cell_t *params)
{
	float p[3];
	return FiniteFloat3(pCtx, params[1], "pos", p) ? BSPData::LeafAtPoint(p) : 0;
}

static cell_t N_PointContents(IPluginContext *pCtx, const cell_t *params)
{
	float p[3];
	return FiniteFloat3(pCtx, params[1], "pos", p) ? BSPData::PointContents(p) : 0;
}

// Brush accessors
static cell_t N_BrushContents(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushContents(params[1]);
}

static cell_t N_BrushBounds(IPluginContext *pCtx, const cell_t *params)
{
	return BoundsNative(pCtx, params, BSPData::BrushBounds);
}

static cell_t N_IsBoxBrush(IPluginContext *, const cell_t *params)
{
	return BSPData::IsBoxBrush(params[1]) ? 1 : 0;
}

static cell_t N_BrushSideCount(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushSideCount(params[1]);
}

static cell_t N_BrushRaw(IPluginContext *pCtx, const cell_t *params)
{
	int rawNumSides = 0, firstSide = 0, contents = 0;
	bool ok = BSPData::BrushRaw(params[1], rawNumSides, firstSide, contents);
	*Phys(pCtx, params[2]) = ok ? rawNumSides : -1;
	*Phys(pCtx, params[3]) = ok ? firstSide : -1;
	*Phys(pCtx, params[4]) = ok ? contents : 0;
	return ok ? 1 : 0;
}

static cell_t N_BrushSidePlane(IPluginContext *pCtx, const cell_t *params)
{
	float normal[3];
	float dist = 0.0f;
	bool ok = BSPData::BrushSidePlane(params[1], params[2], normal, dist);
	Float3ToCellOk(pCtx, params[3], normal, ok);
	*Phys(pCtx, params[4]) = sp_ftoc(dist);
	return ok ? 1 : 0;
}

static cell_t N_BrushSideBevel(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushSideBevel(params[1], params[2]);
}

static cell_t N_BrushSideThin(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushSideThin(params[1], params[2]);
}

static cell_t N_BrushSideTexData(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushSideTexData(params[1], params[2]);
}

static cell_t N_BrushSidePlaneIndex(IPluginContext *, const cell_t *params)
{
	return BSPData::BrushSidePlaneIndex(params[1], params[2]);
}

// Exact brush geometry / collision (plane-accurate)
static cell_t N_PointInBrush(IPluginContext *pCtx, const cell_t *params)
{
	float p[3];
	return FiniteFloat3(pCtx, params[2], "pos", p) && BSPGeom::PointInBrush(params[1], p) ? 1 : 0;
}

static cell_t N_PointContentsBrushes(IPluginContext *pCtx, const cell_t *params)
{
	float p[3];
	return FiniteFloat3(pCtx, params[1], "pos", p) ? BSPGeom::PointContentsBrushes(p) : 0;
}

static cell_t N_BrushColumnSpan(IPluginContext *pCtx, const cell_t *params)
{
	float x, y, zMin = 0.0f, zMax = 0.0f;
	if (!FiniteFloat(pCtx, params[2], "x", x) || !FiniteFloat(pCtx, params[3], "y", y))
	{
		return 0;
	}
	// BSP_BrushColumnSpan's documented 0.1u past a vertical side.
	bool ok = BSPGeom::BrushColumnSpan(params[1], x, y, 0.1f, zMin, zMax);
	*Phys(pCtx, params[4]) = sp_ftoc(ok ? zMin : 0.0f);
	*Phys(pCtx, params[5]) = sp_ftoc(ok ? zMax : 0.0f);
	return ok ? 1 : 0;
}

static cell_t N_BrushSideWinding(IPluginContext *pCtx, const cell_t *params)
{
	int maxVerts;
	if (!SizeArg(pCtx, params[4], "maxVerts", maxVerts))
	{
		return 0;
	}
	std::vector<float> verts;
	int total = BSPGeom::BrushSideWinding(params[1], params[2], verts);
	cell_t *out = Phys(pCtx, params[3]);
	for (int i = 0; i < total * 3 && i < maxVerts * 3; ++i)
	{
		out[i] = sp_ftoc(verts[i]);
	}
	return total;
}

static cell_t N_BrushClipBox(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3], mins[3], maxs[3];
	if (!ArgCount(pCtx, params, 9) || !SweepArgs(pCtx, params, 2, start, end, mins, maxs))
	{
		return 0;
	}
	float frac = 1.0f, normal[3] = {0, 0, 0};
	bool startSolid = false;
	int rc = BSPGeom::BrushClipBox(params[1], start, end, mins, maxs, frac, normal, startSolid);
	float endpos[3];
	for (int k = 0; k < 3; ++k)
	{
		endpos[k] = start[k] + (end[k] - start[k]) * frac;
	}
	SweepOutputs(pCtx, params, 6, frac, endpos, normal, startSolid);
	return rc;
}

// Leaf accessors
static cell_t N_LeafBrushes(IPluginContext *pCtx, const cell_t *params)
{
	int max;
	if (!SizeArg(pCtx, params[3], "maxBrushes", max))
	{
		return 0;
	}
	const uint16_t *list = nullptr;
	int n = BSPData::LeafBrushes(params[1], list);
	return n < 0 ? -1 : ArrayOut(pCtx, params[2], max, list, n, [](uint16_t b) { return (cell_t)b; });
}

static cell_t N_LeafDisps(IPluginContext *pCtx, const cell_t *params)
{
	int max;
	if (!SizeArg(pCtx, params[3], "maxDisps", max))
	{
		return 0;
	}
	const uint16_t *list = nullptr;
	int n = BSPData::LeafDisps(params[1], list);
	return n < 0 ? -1 : ArrayOut(pCtx, params[2], max, list, n, [](uint16_t d) { return (cell_t)d; });
}

static cell_t N_LeafContents(IPluginContext *, const cell_t *params)
{
	return BSPData::LeafContents(params[1]);
}

static cell_t N_LeafCluster(IPluginContext *, const cell_t *params)
{
	return BSPData::LeafCluster(params[1]);
}

static cell_t N_LeafArea(IPluginContext *, const cell_t *params)
{
	return BSPData::LeafArea(params[1]);
}

static cell_t N_LeafFlags(IPluginContext *, const cell_t *params)
{
	return BSPData::LeafFlags(params[1]);
}

static cell_t N_LeafBounds(IPluginContext *pCtx, const cell_t *params)
{
	return BoundsNative(pCtx, params, BSPData::LeafBounds);
}

// Node accessors (manual BSP walking)
static cell_t N_NodePlane(IPluginContext *pCtx, const cell_t *params)
{
	float normal[3];
	float dist = 0.0f;
	bool ok = BSPData::NodePlane(params[1], normal, dist);
	Float3ToCellOk(pCtx, params[2], normal, ok);
	*Phys(pCtx, params[3]) = sp_ftoc(dist);
	return ok ? 1 : 0;
}

static cell_t N_NodeChildren(IPluginContext *pCtx, const cell_t *params)
{
	int left = -1, right = -1;
	bool ok = BSPData::NodeChildren(params[1], left, right);
	*Phys(pCtx, params[2]) = left;
	*Phys(pCtx, params[3]) = right;
	return ok ? 1 : 0;
}

static cell_t N_NodeBounds(IPluginContext *pCtx, const cell_t *params)
{
	return BoundsNative(pCtx, params, BSPData::NodeBounds);
}

// Plane table access
static cell_t N_PlaneAt(IPluginContext *pCtx, const cell_t *params)
{
	float normal[3];
	float dist = 0.0f;
	bool ok = BSPData::PlaneAt(params[1], normal, dist);
	Float3ToCellOk(pCtx, params[2], normal, ok);
	*Phys(pCtx, params[3]) = sp_ftoc(dist);
	return ok ? 1 : 0;
}

static cell_t N_PlaneType(IPluginContext *, const cell_t *params)
{
	return BSPData::PlaneType(params[1]);
}

// Box brush (cboxbrush_t) accessors
static cell_t N_BoxBrushBounds(IPluginContext *pCtx, const cell_t *params)
{
	return BoundsNative(pCtx, params, BSPData::BoxBrushBounds);
}

static cell_t N_BoxBrushOriginalBrush(IPluginContext *, const cell_t *params)
{
	return BSPData::BoxBrushOriginalBrush(params[1]);
}

static cell_t N_BoxBrushTexData(IPluginContext *pCtx, const cell_t *params)
{
	int surf[6];
	bool ok = BSPData::BoxBrushTexData(params[1], surf);
	cell_t *out = Phys(pCtx, params[2]);
	for (int i = 0; i < 6; ++i)
	{
		out[i] = ok ? surf[i] : -1;
	}
	return ok ? 1 : 0;
}

// Submodel (cmodel_t) accessors
static cell_t N_CModelBounds(IPluginContext *pCtx, const cell_t *params)
{
	return BoundsNative(pCtx, params, BSPData::CModelBounds);
}

static cell_t N_CModelOrigin(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPData::CModelOrigin);
}

static cell_t N_CModelHeadnode(IPluginContext *, const cell_t *params)
{
	return BSPData::CModelHeadnode(params[1]);
}

// Brush AABB cache management
static cell_t N_RebuildCache(IPluginContext *, const cell_t *)
{
	BSPData::RebuildCache();
	return BSPData::BrushCount();
}

static cell_t N_FindBrushWithContents(IPluginContext *, const cell_t *params)
{
	return BSPData::FindBrushWithContents(params[2], params[1]);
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

	// Exact brush geometry / collision (plane-accurate)
	{"BSP_PointInBrush", N_PointInBrush},
	{"BSP_PointContentsBrushes", N_PointContentsBrushes},
	{"BSP_BrushColumnSpan", N_BrushColumnSpan},
	{"BSP_BrushSideWinding", N_BrushSideWinding},
	{"BSP_BrushClipBox", N_BrushClipBox},

	// Leaf accessors
	{"BSP_LeafBrushes", N_LeafBrushes},
	{"BSP_LeafContents", N_LeafContents},
	{"BSP_LeafCluster", N_LeafCluster},
	{"BSP_LeafArea", N_LeafArea},
	{"BSP_LeafFlags", N_LeafFlags},
	{"BSP_LeafDisps", N_LeafDisps},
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
	{"BSP_BoxBrushTexData", N_BoxBrushTexData},

	// Submodels (cmodel_t)
	{"BSP_CModelBounds", N_CModelBounds},
	{"BSP_CModelOrigin", N_CModelOrigin},
	{"BSP_CModelHeadnode", N_CModelHeadnode},

	// Brush cache
	{"BSP_RebuildCache", N_RebuildCache},

	{"BSP_FindBrushWithContents", N_FindBrushWithContents},

	{nullptr, nullptr},
};
