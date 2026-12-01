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
	return BoundsNative(pCtx, params, BSPProps::RtBounds);
}

cell_t N_RtStaticPropOrigin(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPProps::RtOrigin);
}

cell_t N_RtStaticPropAngles(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPProps::RtAngles);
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
	return StringNative(pCtx, params, 2, 3, [&](char *buf, int maxlen) { return BSPProps::RtModelName(params[1], buf, maxlen); });
}

cell_t N_RtStaticPropAtRay(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3];
	if (!FiniteFloat3(pCtx, params[1], "start", start) || !FiniteFloat3(pCtx, params[2], "end", end))
	{
		return 0;
	}
	return BSPProps::RtAtRay(start, end);
}

cell_t N_RtStaticPropTriCount(IPluginContext *, const cell_t *params)
{
	return BSPProps::RtTriCount(params[1]);
}

cell_t N_RtStaticPropTri(IPluginContext *pCtx, const cell_t *params)
{
	float v0[3], v1[3], v2[3];
	bool ok = BSPProps::RtTri(params[1], params[2], v0, v1, v2);
	Float3ToCellOk(pCtx, params[3], v0, ok);
	Float3ToCellOk(pCtx, params[4], v1, ok);
	Float3ToCellOk(pCtx, params[5], v2, ok);
	return ok ? 1 : 0;
}

cell_t N_RtStaticPropNearestTri(IPluginContext *pCtx, const cell_t *params)
{
	float pos[3];
	if (!FiniteFloat3(pCtx, params[1], "pos", pos))
	{
		return 0;
	}
	int propIdx = -1;
	float normal[3] = {0, 0, 0}, v0[3] = {0, 0, 0}, v1[3] = {0, 0, 0}, v2[3] = {0, 0, 0};
	float dist = BSPProps::RtNearestTri(pos, MaxDist(params[2]), propIdx, normal, v0, v1, v2);
	*Phys(pCtx, params[3]) = propIdx;
	Float3ToCell(pCtx, params[4], normal);
	Float3ToCell(pCtx, params[5], v0);
	Float3ToCell(pCtx, params[6], v1);
	Float3ToCell(pCtx, params[7], v2);
	return sp_ftoc(dist);
}

cell_t N_RtStaticPropTraceHull(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3], mins[3], maxs[3], refZ;
	if (!SweepArgs(pCtx, params, 1, start, end, mins, maxs) || !FiniteFloat(pCtx, params[5], "refZ", refZ))
	{
		return 0;
	}
	float frac = 1.0f, endpos[3] = {0, 0, 0}, normal[3] = {0, 0, 0};
	bool startSolid = false;
	int rc = BSPProps::RtTraceHull(start, end, mins, maxs, refZ, frac, endpos, normal, startSolid);
	SweepOutputs(pCtx, params, 6, frac, endpos, normal, startSolid);
	return rc;
}

cell_t N_StaticPropTraceHull(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3], mins[3], maxs[3];
	if (!SweepArgs(pCtx, params, 2, start, end, mins, maxs))
	{
		return 0;
	}
	float frac = 1.0f, endpos[3] = {0, 0, 0}, normal[3] = {0, 0, 0};
	bool startSolid = false;
	int rc = BSPProps::StaticPropTraceHull(params[1], start, end, mins, maxs, frac, endpos, normal, startSolid);
	SweepOutputs(pCtx, params, 6, frac, endpos, normal, startSolid);
	return rc;
}

cell_t N_TraceHull(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3], mins[3], maxs[3];
	if (!SweepArgs(pCtx, params, 1, start, end, mins, maxs))
	{
		return 0;
	}
	int mask = params[5];
	bool hitEntities = params[6] != 0;

	float frac = 1.0f, endpos[3] = {0, 0, 0}, normal[3] = {0, 0, 0};
	float planeDist = 0.0f;
	bool startSolid = false, allSolid = false;
	int contents = 0, dispFlags = 0, surfProps = 0, surfFlags = 0, hitType = 0;

	int rc = 0;
	if (!StringOut(pCtx, params[18], params[19], "nameMaxlen",
				   [&](char *name, int size)
				   {
					   rc = BSPProps::TraceHull(start, end, mins, maxs, mask, hitEntities, frac, endpos, normal, startSolid, allSolid, contents,
												dispFlags, planeDist, surfProps, surfFlags, hitType, name, size);
				   }))
	{
		return 0;
	}

	SweepOutputs(pCtx, params, 7, frac, endpos, normal, startSolid);
	*Phys(pCtx, params[11]) = allSolid ? 1 : 0;
	*Phys(pCtx, params[12]) = contents;
	*Phys(pCtx, params[13]) = dispFlags;
	*Phys(pCtx, params[14]) = sp_ftoc(planeDist);
	*Phys(pCtx, params[15]) = surfProps;
	*Phys(pCtx, params[16]) = surfFlags;
	*Phys(pCtx, params[17]) = hitType;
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
	return StringNative(pCtx, params, 2, 3, [&](char *buf, int maxlen) { return BSPProps::SurfacePropName(params[1], buf, maxlen); });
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
		*Phys(pCtx, params[2 + k]) = sp_ftoc(f[k]);
	}
	*Phys(pCtx, params[9]) = material;
	*Phys(pCtx, params[10]) = climbable ? 1 : 0;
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
	{"BSP_RtStaticPropTraceHull", N_RtStaticPropTraceHull},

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
