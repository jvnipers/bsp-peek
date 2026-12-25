#include "natives.h"
#include "bsp_props.h"
#include "bsp_surfprops.h"
#include "bsp_trace.h"
#include "bsp_util.h"
#include <cstdint>
#include <cstring>

// Runtime (post-combine) static props (BSPProps via IStaticPropMgr).
static cell_t N_RtStaticPropCount(IPluginContext *, const cell_t *)
{
	return BSPProps::RtCount();
}

static cell_t N_RtStaticPropBounds(IPluginContext *pCtx, const cell_t *params)
{
	return BoundsNative(pCtx, params, BSPProps::RtBounds);
}

static cell_t N_RtStaticPropOrigin(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPProps::RtOrigin);
}

static cell_t N_RtStaticPropAngles(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPProps::RtAngles);
}

static cell_t N_RtStaticPropSolid(IPluginContext *, const cell_t *params)
{
	return BSPProps::RtSolid(params[1]);
}

static cell_t N_RtStaticPropSolidFlags(IPluginContext *, const cell_t *params)
{
	return BSPProps::RtSolidFlags(params[1]);
}

static cell_t N_RtStaticPropModelName(IPluginContext *pCtx, const cell_t *params)
{
	return StringNative(pCtx, params, 2, 3, [&](char *buf, int maxlen) { return BSPProps::RtModelName(params[1], buf, maxlen); });
}

static cell_t N_RtStaticPropAtRay(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3];
	if (!FiniteFloat3(pCtx, params[1], "start", start) || !FiniteFloat3(pCtx, params[2], "end", end))
	{
		return 0;
	}
	return BSPProps::RtAtRay(start, end);
}

static cell_t N_RtStaticPropTriCount(IPluginContext *, const cell_t *params)
{
	return BSPProps::RtTriCount(params[1]);
}

static cell_t N_RtStaticPropTri(IPluginContext *pCtx, const cell_t *params)
{
	float v0[3], v1[3], v2[3];
	bool ok = BSPProps::RtTri(params[1], params[2], v0, v1, v2);
	Float3ToCellOk(pCtx, params[3], v0, ok);
	Float3ToCellOk(pCtx, params[4], v1, ok);
	Float3ToCellOk(pCtx, params[5], v2, ok);
	return ok ? 1 : 0;
}

static cell_t N_RtStaticPropNearestTri(IPluginContext *pCtx, const cell_t *params)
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

static cell_t N_RtStaticPropTraceHull(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3], mins[3], maxs[3], refZ;
	if (!SweepArgs(pCtx, params, 1, start, end, mins, maxs) || !FiniteFloat(pCtx, params[5], "refZ", refZ))
	{
		return 0;
	}
	BSPTrace::HullHit hit;
	int rc = BSPProps::RtTraceHull(start, end, mins, maxs, refZ, hit);
	SweepOutputs(pCtx, params, 6, hit.fraction, hit.endpos, hit.normal, hit.startSolid);
	return rc;
}

static cell_t N_StaticPropTraceHull(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3], mins[3], maxs[3];
	if (!SweepArgs(pCtx, params, 2, start, end, mins, maxs))
	{
		return 0;
	}
	BSPTrace::HullHit hit;
	int rc = BSPProps::StaticPropTraceHull(params[1], start, end, mins, maxs, hit);
	SweepOutputs(pCtx, params, 6, hit.fraction, hit.endpos, hit.normal, hit.startSolid);
	return rc;
}

static cell_t N_TraceHull(IPluginContext *pCtx, const cell_t *params)
{
	float start[3], end[3], mins[3], maxs[3];
	if (!SweepArgs(pCtx, params, 1, start, end, mins, maxs))
	{
		return 0;
	}
	BSPTrace::WorldHit hit;
	int rc = 0;
	if (!StringOut(pCtx, params[18], params[19], "nameMaxlen",
				   [&](char *name, int size)
				   {
					   rc = BSPTrace::TraceHull(start, end, mins, maxs, params[5], params[6] != 0, hit);
					   BSPUtil::CopyString(name, size, hit.surfaceName);
				   }))
	{
		return 0;
	}

	SweepOutputs(pCtx, params, 7, hit.fraction, hit.endpos, hit.normal, hit.startSolid);
	*Phys(pCtx, params[11]) = hit.allSolid ? 1 : 0;
	*Phys(pCtx, params[12]) = hit.contents;
	*Phys(pCtx, params[13]) = hit.dispFlags;
	*Phys(pCtx, params[14]) = sp_ftoc(hit.planeDist);
	*Phys(pCtx, params[15]) = hit.surfaceProps;
	*Phys(pCtx, params[16]) = hit.surfaceFlags;
	*Phys(pCtx, params[17]) = hit.hitType;
	return rc;
}

static cell_t N_SurfacePropsReady(IPluginContext *, const cell_t *)
{
	return BSPSurfProps::Ready() ? 1 : 0;
}

static cell_t N_SurfacePropCount(IPluginContext *, const cell_t *)
{
	return BSPSurfProps::Count();
}

static cell_t N_SurfacePropName(IPluginContext *pCtx, const cell_t *params)
{
	return StringNative(pCtx, params, 2, 3, [&](char *buf, int maxlen) { return BSPSurfProps::Name(params[1], buf, maxlen); });
}

static cell_t N_SurfacePropIndex(IPluginContext *pCtx, const cell_t *params)
{
	char *name = nullptr;
	pCtx->LocalToString(params[1], &name);
	return BSPSurfProps::Index(name);
}

static cell_t N_SurfacePropAddress(IPluginContext *pCtx, const cell_t *params)
{
	// Plugins built with SourceMod 1.13 have this pubvar and take an Address as an int64 through a hidden first argument.
	bool wide = pCtx->GetRuntime()->FindPubvarByName("__Int64_Address__", nullptr) == SP_ERROR_NONE;
	uintptr_t address = reinterpret_cast<uintptr_t>(BSPSurfProps::Address(params[wide ? 2 : 1]));
	if (wide)
	{
		int64_t value = (int64_t)address;
		std::memcpy(Phys(pCtx, params[1]), &value, sizeof(value));
	}
	return (cell_t)address;
}

static cell_t N_SurfacePropData(IPluginContext *pCtx, const cell_t *params)
{
	BSPSurfProps::Data d;
	bool ok = BSPSurfProps::Get(params[1], d);
	const float f[7] = {d.friction, d.elasticity, d.density, d.thickness, d.dampening, d.maxSpeedFactor, d.jumpFactor};
	for (int k = 0; k < 7; ++k)
	{
		*Phys(pCtx, params[2 + k]) = sp_ftoc(f[k]);
	}
	*Phys(pCtx, params[9]) = d.material;
	*Phys(pCtx, params[10]) = d.climbable ? 1 : 0;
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
