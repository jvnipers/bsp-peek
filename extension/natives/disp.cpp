#include "natives.h"
#include "bsp_disp.h"

// Displacement queries (engine-first, disk fallback: the disk meshes need the lumps)
static cell_t N_DispHeightAt(IPluginContext *pCtx, const cell_t *params)
{
	float x, y;
	if (!ArgCount(pCtx, params, 4) || !FiniteFloat(pCtx, params[1], "x", x) || !FiniteFloat(pCtx, params[2], "y", y))
	{
		return 0;
	}
	int idx = -1;
	float normal[3];
	float z = BSPDisp::HeightAt(x, y, idx, normal);
	*Phys(pCtx, params[3]) = idx;
	Float3ToCell(pCtx, params[4], normal);
	return sp_ftoc(z);
}

static cell_t N_DispNearestTri(IPluginContext *pCtx, const cell_t *params)
{
	float pos[3], normal[3], v0[3], v1[3], v2[3];
	if (!ArgCount(pCtx, params, 7) || !FiniteFloat3(pCtx, params[1], "pos", pos))
	{
		return 0;
	}
	int idx = -1;
	float d = BSPDisp::NearestTri(pos, MaxDist(params[2]), idx, normal, v0, v1, v2);
	*Phys(pCtx, params[3]) = idx;
	Float3ToCell(pCtx, params[4], normal);
	Float3ToCell(pCtx, params[5], v0);
	Float3ToCell(pCtx, params[6], v1);
	Float3ToCell(pCtx, params[7], v2);
	return sp_ftoc(d);
}

static cell_t N_DispHeightAtMulti(IPluginContext *pCtx, const cell_t *params)
{
	int max;
	if (!SizeArg(pCtx, params[4], "maxHeights", max))
	{
		return 0;
	}
	float x, y;
	if (!FiniteFloat(pCtx, params[1], "x", x) || !FiniteFloat(pCtx, params[2], "y", y))
	{
		return 0;
	}
	std::vector<float> zs;
	BSPDisp::HeightAtMulti(x, y, zs);
	return ArrayOut(pCtx, params[3], max, zs.data(), (int)zs.size(), [](float z) { return sp_ftoc(z); });
}

// Displacement - engine accessors
static cell_t N_DispReady(IPluginContext *, const cell_t *)
{
	return BSPDisp::EngineReady() ? 1 : 0;
}

static cell_t N_DispCount(IPluginContext *, const cell_t *)
{
	return BSPDisp::EngineCount();
}

static cell_t N_DispBounds(IPluginContext *pCtx, const cell_t *params)
{
	return BoundsNative(pCtx, params, BSPDisp::EngineBounds);
}

static cell_t N_DispPower(IPluginContext *, const cell_t *params)
{
	return BSPDisp::EnginePower(params[1]);
}

static cell_t N_DispContents(IPluginContext *, const cell_t *params)
{
	return BSPDisp::EngineContents(params[1]);
}

static cell_t N_DispSurfaceProps(IPluginContext *pCtx, const cell_t *params)
{
	int props[5] = {-1, -1, -1, -1, -1};
	bool ok = BSPDisp::EngineSurfaceProps(params[1], props);
	cell_t *out = Phys(pCtx, params[2]);
	for (int i = 0; i < 4; ++i)
	{
		out[i] = props[i];
	}
	*Phys(pCtx, params[3]) = props[4];
	return ok ? 1 : 0;
}

static cell_t N_DispVertCount(IPluginContext *, const cell_t *params)
{
	return BSPDisp::EngineVertCount(params[1]);
}

static cell_t N_DispTriCount(IPluginContext *, const cell_t *params)
{
	return BSPDisp::EngineTriCount(params[1]);
}

static cell_t N_DispVert(IPluginContext *pCtx, const cell_t *params)
{
	float pos[3];
	bool ok = BSPDisp::EngineVert(params[1], params[2], pos);
	Float3ToCellOk(pCtx, params[3], pos, ok);
	return ok ? 1 : 0;
}

static cell_t N_DispTri(IPluginContext *pCtx, const cell_t *params)
{
	float v[3][3] = {};
	bool ok = BSPDisp::EngineTri(params[1], params[2], v[0], v[1], v[2]);
	for (int k = 0; k < 3; ++k)
	{
		Float3ToCellOk(pCtx, params[3 + k], v[k], ok);
	}
	return ok ? 1 : 0;
}

// Displacement - disk-only (explicit fallback access)
static cell_t N_DispDiskCount(IPluginContext *, const cell_t *)
{
	return BSPDisp::DiskCount();
}

static cell_t N_DispDiskBounds(IPluginContext *pCtx, const cell_t *params)
{
	return BoundsNative(pCtx, params, BSPDisp::DiskBounds);
}

extern const sp_nativeinfo_t g_DispNatives[] = {
	// Displacement - unified (engine-first, disk fallback)
	{"BSP_DispHeightAt", N_DispHeightAt},
	{"BSP_DispHeightAtMulti", N_DispHeightAtMulti},
	{"BSP_DispNearestTri", N_DispNearestTri},

	// Displacement - engine accessors
	{"BSP_DispReady", N_DispReady},
	{"BSP_DispCount", N_DispCount},
	{"BSP_DispBounds", N_DispBounds},
	{"BSP_DispPower", N_DispPower},
	{"BSP_DispContents", N_DispContents},
	{"BSP_DispSurfaceProps", N_DispSurfaceProps},
	{"BSP_DispVertCount", N_DispVertCount},
	{"BSP_DispTriCount", N_DispTriCount},
	{"BSP_DispVert", N_DispVert},
	{"BSP_DispTri", N_DispTri},

	// Displacement - disk-only
	{"BSP_DispDiskCount", N_DispDiskCount},
	{"BSP_DispDiskBounds", N_DispDiskBounds},

	{nullptr, nullptr},
};
