#include "natives.h"
#include "bsp_disp.h"
#include "bsp_util.h"

// Displacement queries (engine-first, disk fallback)
cell_t N_DispHeightAt(IPluginContext *, const cell_t *params)
{
	EnsureDispLoaded();
	return sp_ftoc(BSPDisp::HeightAt(sp_ctof(params[1]), sp_ctof(params[2])));
}

cell_t N_DispHeightAtDebug(IPluginContext *pCtx, const cell_t *params)
{
	EnsureDispLoaded();
	int idx = -1;
	float z = BSPDisp::HeightAt(sp_ctof(params[1]), sp_ctof(params[2]), &idx);
	*phys(pCtx, params[3]) = idx;
	return sp_ftoc(z);
}

cell_t N_DispSurfaceNormalAt(IPluginContext *pCtx, const cell_t *params)
{
	EnsureDispLoaded();
	float normal[3];
	float z = BSPDisp::SurfaceNormalAt(sp_ctof(params[1]), sp_ctof(params[2]), normal);
	float3_to_cell(pCtx, params[3], normal);
	return sp_ftoc(z);
}

cell_t N_DispIsPointOnDisp(IPluginContext *, const cell_t *params)
{
	EnsureDispLoaded();
	return BSPDisp::HeightAt(sp_ctof(params[1]), sp_ctof(params[2])) > BSPUtil::kNoHit ? 1 : 0;
}

cell_t N_DispDistToSurface(IPluginContext *pCtx, const cell_t *params)
{
	EnsureDispLoaded();
	float pos[3];
	cell_to_float3(pCtx, params[1], pos);
	return sp_ftoc(BSPDisp::NearestTri(pos, max_dist(params[2]), nullptr, nullptr, nullptr, nullptr, nullptr));
}

cell_t N_DispTreeIndexAt(IPluginContext *pCtx, const cell_t *params)
{
	EnsureDispLoaded();
	float pos[3];
	cell_to_float3(pCtx, params[1], pos);
	int idx = -1;
	BSPDisp::NearestTri(pos, max_dist(params[2]), &idx, nullptr, nullptr, nullptr, nullptr);
	return idx;
}

cell_t N_DispNearestTri(IPluginContext *pCtx, const cell_t *params)
{
	EnsureDispLoaded();
	float pos[3], normal[3], v0[3], v1[3], v2[3];
	cell_to_float3(pCtx, params[1], pos);
	float d = BSPDisp::NearestTri(pos, max_dist(params[2]), nullptr, normal, v0, v1, v2);
	float3_to_cell(pCtx, params[3], normal);
	float3_to_cell(pCtx, params[4], v0);
	float3_to_cell(pCtx, params[5], v1);
	float3_to_cell(pCtx, params[6], v2);
	return sp_ftoc(d);
}

cell_t N_DispHeightAtMulti(IPluginContext *pCtx, const cell_t *params)
{
	EnsureDispLoaded();
	int max;
	if (!size_arg(pCtx, params[4], "maxResults", max))
	{
		return 0;
	}
	const int kMax = 256;
	float tmp[kMax];
	int total = BSPDisp::HeightAtMulti(sp_ctof(params[1]), sp_ctof(params[2]), tmp, kMax);
	array_out(pCtx, params[3], max, tmp, total < kMax ? total : kMax, [](float z) { return sp_ftoc(z); });
	return total;
}

// Displacement - engine accessors
cell_t N_DispReady(IPluginContext *, const cell_t *)
{
	return BSPDisp::EngineReady() ? 1 : 0;
}

cell_t N_DispCount(IPluginContext *, const cell_t *)
{
	return BSPDisp::EngineCount();
}

cell_t N_DispBounds(IPluginContext *pCtx, const cell_t *params)
{
	float mins[3], maxs[3];
	bool ok = BSPDisp::EngineBounds(params[1], mins, maxs);
	float3_to_cell_ok(pCtx, params[2], mins, ok);
	float3_to_cell_ok(pCtx, params[3], maxs, ok);
	return ok ? 1 : 0;
}

cell_t N_DispPower(IPluginContext *, const cell_t *params)
{
	return BSPDisp::EnginePower(params[1]);
}

cell_t N_DispContents(IPluginContext *, const cell_t *params)
{
	return BSPDisp::EngineContents(params[1]);
}

cell_t N_DispSurfaceProps(IPluginContext *pCtx, const cell_t *params)
{
	int props[5] = {0, 0, 0, 0, 0};
	bool ok = BSPDisp::EngineSurfaceProps(params[1], props);
	cell_t *out = phys(pCtx, params[2]);
	for (int i = 0; i < 4; ++i)
	{
		out[i] = props[i];
	}
	*phys(pCtx, params[3]) = props[4];
	return ok ? 1 : 0;
}

cell_t N_DispVertCount(IPluginContext *, const cell_t *params)
{
	return BSPDisp::EngineVertCount(params[1]);
}

cell_t N_DispTriCount(IPluginContext *, const cell_t *params)
{
	return BSPDisp::EngineTriCount(params[1]);
}

cell_t N_DispVert(IPluginContext *pCtx, const cell_t *params)
{
	float pos[3] = {0, 0, 0};
	bool ok = BSPDisp::EngineVert(params[1], params[2], pos);
	float3_to_cell(pCtx, params[3], pos);
	return ok ? 1 : 0;
}

// Displacement - disk-only (explicit fallback access)
cell_t N_DispDiskCount(IPluginContext *, const cell_t *)
{
	EnsureDispLoaded();
	return BSPDisp::DiskCount();
}

cell_t N_DispDiskBounds(IPluginContext *pCtx, const cell_t *params)
{
	EnsureDispLoaded();
	float mins[3], maxs[3];
	bool ok = BSPDisp::DiskBounds(params[1], mins, maxs);
	float3_to_cell_ok(pCtx, params[2], mins, ok);
	float3_to_cell_ok(pCtx, params[3], maxs, ok);
	return ok ? 1 : 0;
}

extern const sp_nativeinfo_t g_DispNatives[] = {
	// Displacement - unified (engine-first, disk fallback)
	{"BSP_DispHeightAt", N_DispHeightAt},
	{"BSP_DispHeightAtDebug", N_DispHeightAtDebug},
	{"BSP_DispSurfaceNormalAt", N_DispSurfaceNormalAt},
	{"BSP_DispIsPointOnDisp", N_DispIsPointOnDisp},
	{"BSP_DispHeightAtMulti", N_DispHeightAtMulti},
	{"BSP_DispDistToSurface", N_DispDistToSurface},
	{"BSP_DispNearestTri", N_DispNearestTri},
	{"BSP_DispTreeIndexAt", N_DispTreeIndexAt},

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

	// Displacement - disk-only
	{"BSP_DispDiskCount", N_DispDiskCount},
	{"BSP_DispDiskBounds", N_DispDiskBounds},

	{nullptr, nullptr},
};
