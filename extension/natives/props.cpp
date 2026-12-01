#include "natives.h"
#include "bsp_props.h"
#include <vector>

// Runtime (post-combine) static props (BSPProps via IStaticPropMgr).
cell_t N_RtStaticPropCount(IPluginContext *, const cell_t *)
{
	return BSPProps::RtCount();
}

cell_t N_RtStaticPropBounds(IPluginContext *pCtx, const cell_t *params)
{
	float mins[3], maxs[3];
	bool ok = BSPProps::RtBounds(params[1], mins, maxs);
	float3_to_cell_ok(pCtx, params[2], mins, ok);
	float3_to_cell_ok(pCtx, params[3], maxs, ok);
	return ok ? 1 : 0;
}

cell_t N_RtStaticPropOrigin(IPluginContext *pCtx, const cell_t *params)
{
	float v[3] = {0, 0, 0};
	bool ok = BSPProps::RtOrigin(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_RtStaticPropAngles(IPluginContext *pCtx, const cell_t *params)
{
	float v[3] = {0, 0, 0};
	bool ok = BSPProps::RtAngles(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_RtStaticPropSolid(IPluginContext *, const cell_t *params)
{
	return BSPProps::RtSolid(params[1]);
}

cell_t N_RtStaticPropSolidFlags(IPluginContext *, const cell_t *params)
{
	return BSPProps::RtSolidFlags(params[1]);
}

cell_t N_RtStaticPropModelName(IPluginContext *pCtx, const cell_t *params)
{
	return string_native(pCtx, params, 2, 3, [&](char *buf, int maxlen) { BSPProps::RtModelName(params[1], buf, maxlen); });
}

cell_t N_RtStaticPropAtRay(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3];
	cell_to_float3(pCtx, params[1], start);
	cell_to_float3(pCtx, params[2], end);
	return BSPProps::PropAtRay(start, end);
}

cell_t N_RtStaticPropTriCount(IPluginContext *, const cell_t *params)
{
	return BSPProps::TriCount(params[1]);
}

cell_t N_RtStaticPropTri(IPluginContext *pCtx, const cell_t *params)
{
	float v0[3] = {0, 0, 0}, v1[3] = {0, 0, 0}, v2[3] = {0, 0, 0};
	bool ok = BSPProps::Triangle(params[1], params[2], v0, v1, v2);
	float3_to_cell(pCtx, params[3], v0);
	float3_to_cell(pCtx, params[4], v1);
	float3_to_cell(pCtx, params[5], v2);
	return ok ? 1 : 0;
}

cell_t N_RtStaticPropNearestTri(IPluginContext *pCtx, const cell_t *params)
{
	float pos[3];
	cell_to_float3(pCtx, params[1], pos);
	int propIdx = -1;
	float normal[3] = {0, 0, 0}, v0[3] = {0, 0, 0}, v1[3] = {0, 0, 0}, v2[3] = {0, 0, 0};
	float dist = BSPProps::NearestTri(pos, max_dist(params[2]), propIdx, normal, v0, v1, v2);
	*phys(pCtx, params[3]) = propIdx;
	float3_to_cell(pCtx, params[4], normal);
	float3_to_cell(pCtx, params[5], v0);
	float3_to_cell(pCtx, params[6], v1);
	float3_to_cell(pCtx, params[7], v2);
	return sp_ftoc(dist);
}

cell_t N_RtStaticPropHullSweep(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3], mins[3], maxs[3];
	cell_to_float3(pCtx, params[1], start);
	cell_to_float3(pCtx, params[2], end);
	cell_to_float3(pCtx, params[3], mins);
	cell_to_float3(pCtx, params[4], maxs);
	float refZ = sp_ctof(params[5]);
	float frac = 1.0f, endpos[3] = {0, 0, 0}, normal[3] = {0, 0, 0};
	bool startSolid = false;
	int rc = BSPProps::HullSweep(start, end, mins, maxs, refZ, frac, endpos, normal, startSolid);
	*phys(pCtx, params[6]) = sp_ftoc(frac);
	float3_to_cell(pCtx, params[7], endpos);
	float3_to_cell(pCtx, params[8], normal);
	*phys(pCtx, params[9]) = startSolid ? 1 : 0;
	return rc;
}

cell_t N_StaticPropTraceHull(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float start[3], end[3], mins[3], maxs[3];
	cell_to_float3(pCtx, params[2], start);
	cell_to_float3(pCtx, params[3], end);
	cell_to_float3(pCtx, params[4], mins);
	cell_to_float3(pCtx, params[5], maxs);
	float frac = 1.0f, endpos[3] = {0, 0, 0}, normal[3] = {0, 0, 0};
	bool startSolid = false;
	int rc = BSPProps::StaticPropTraceHull(params[1], start, end, mins, maxs, frac, endpos, normal, startSolid);
	*phys(pCtx, params[6]) = sp_ftoc(frac);
	float3_to_cell(pCtx, params[7], endpos);
	float3_to_cell(pCtx, params[8], normal);
	*phys(pCtx, params[9]) = startSolid ? 1 : 0;
	return rc;
}

cell_t N_TraceHull(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3], mins[3], maxs[3];
	cell_to_float3(pCtx, params[1], start);
	cell_to_float3(pCtx, params[2], end);
	cell_to_float3(pCtx, params[3], mins);
	cell_to_float3(pCtx, params[4], maxs);
	int mask = params[5];
	bool hitEntities = params[6] != 0;

	float frac = 1.0f, endpos[3] = {0, 0, 0}, normal[3] = {0, 0, 0};
	float planeDist = 0.0f;
	bool startSolid = false, allSolid = false;
	int contents = 0, dispFlags = 0, surfProps = 0, surfFlags = 0, hitType = 0;

	int nameLen;
	if (!size_arg(pCtx, params[19], "nameLen", nameLen))
	{
		return 0;
	}
	std::vector<char> nameBuf(nameLen > 0 ? nameLen : 1);
	nameBuf[0] = '\0';

	int rc = BSPProps::TraceHull(start, end, mins, maxs, mask, hitEntities, frac, endpos, normal, startSolid, allSolid, contents, dispFlags,
								 planeDist, surfProps, surfFlags, hitType, nameBuf.data(), nameLen);

	*phys(pCtx, params[7]) = sp_ftoc(frac);
	float3_to_cell(pCtx, params[8], endpos);
	float3_to_cell(pCtx, params[9], normal);
	*phys(pCtx, params[10]) = startSolid ? 1 : 0;
	*phys(pCtx, params[11]) = allSolid ? 1 : 0;
	*phys(pCtx, params[12]) = contents;
	*phys(pCtx, params[13]) = dispFlags;
	*phys(pCtx, params[14]) = sp_ftoc(planeDist);
	*phys(pCtx, params[15]) = surfProps;
	*phys(pCtx, params[16]) = surfFlags;
	*phys(pCtx, params[17]) = hitType;
	if (nameLen > 0)
	{
		pCtx->StringToLocalUTF8(params[18], nameLen, nameBuf.data(), nullptr);
	}

	return rc;
}

cell_t N_SurfacePropsReady(IPluginContext *, const cell_t *)
{
	return BSPProps::SurfacePropsReady() ? 1 : 0;
}

cell_t N_SurfacePropCount(IPluginContext *, const cell_t *)
{
	return BSPProps::SurfacePropCount();
}

cell_t N_SurfacePropName(IPluginContext *pCtx, const cell_t *params)
{
	return string_native(pCtx, params, 2, 3, [&](char *buf, int maxlen) { BSPProps::SurfacePropName(params[1], buf, maxlen); });
}

cell_t N_SurfacePropIndex(IPluginContext *pCtx, const cell_t *params)
{
	char *name = nullptr;
	pCtx->LocalToString(params[1], &name);
	return BSPProps::SurfacePropIndex(name);
}

cell_t N_SurfacePropAddress(IPluginContext *, const cell_t *params)
{
	return static_cast<cell_t>(reinterpret_cast<uintptr_t>(BSPProps::SurfacePropAddress(params[1])));
}

cell_t N_SurfacePropData(IPluginContext *pCtx, const cell_t *params)
{
	float friction, elasticity, density, thickness, dampening, maxSpeed, jump;
	int material;
	bool climbable;
	bool ok = BSPProps::SurfacePropData(params[1], friction, elasticity, density, thickness, dampening, maxSpeed, jump, material, climbable);
	const float f[7] = {friction, elasticity, density, thickness, dampening, maxSpeed, jump};
	for (int k = 0; k < 7; ++k)
	{
		*phys(pCtx, params[2 + k]) = sp_ftoc(f[k]);
	}
	*phys(pCtx, params[9]) = material;
	*phys(pCtx, params[10]) = climbable ? 1 : 0;
	return ok ? 1 : 0;
}

extern const sp_nativeinfo_t g_PropNatives[] = {
	// Runtime (post-combine) static props (engine)
	{"BSP_RtStaticPropCount", N_RtStaticPropCount},
	{"BSP_RtStaticPropBounds", N_RtStaticPropBounds},
	{"BSP_RtStaticPropOrigin", N_RtStaticPropOrigin},
	{"BSP_RtStaticPropAngles", N_RtStaticPropAngles},
	{"BSP_RtStaticPropSolid", N_RtStaticPropSolid},
	{"BSP_RtStaticPropSolidFlags", N_RtStaticPropSolidFlags},
	{"BSP_RtStaticPropModelName", N_RtStaticPropModelName},
	{"BSP_RtStaticPropAtRay", N_RtStaticPropAtRay},
	{"BSP_RtStaticPropTriCount", N_RtStaticPropTriCount},
	{"BSP_RtStaticPropTri", N_RtStaticPropTri},
	{"BSP_RtStaticPropNearestTri", N_RtStaticPropNearestTri},

	// Prop collision queries (engine)
	{"BSP_StaticPropTraceHull", N_StaticPropTraceHull},
	{"BSP_RtStaticPropHullSweep", N_RtStaticPropHullSweep},

	// World trace
	{"BSP_TraceHull", N_TraceHull},

	// Surface physics properties (friction / surfaceprop)
	{"BSP_SurfacePropsReady", N_SurfacePropsReady},
	{"BSP_SurfacePropCount", N_SurfacePropCount},
	{"BSP_SurfacePropName", N_SurfacePropName},
	{"BSP_SurfacePropIndex", N_SurfacePropIndex},
	{"BSP_SurfacePropData", N_SurfacePropData},
	{"BSP_SurfacePropAddress", N_SurfacePropAddress},

	{nullptr, nullptr},
};
