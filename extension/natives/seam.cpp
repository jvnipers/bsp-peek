#include "natives.h"
#include "bsp_seam.h"
#include "bsp_seam_brushes.h"
#include "bsp_seam_edges.h"
#include "bsp_seam_heights.h"
#include "bsp_overlay.h"
#include "bsp_data.h"
#include "collide.h"
#include <cmath>
#include <vector>

// A NaN never matches an overlay pass: each start would add one.
static bool ValidValues(IPluginContext *pCtx, const BSPSeam::MoveValues &v)
{
	// Enough for CS:GO's longest tick interval, 1/20.48: the engine's walk for a list box doesn't check its queue of 1024 nodes.
	const float kMaxReach = 512.0f;
	bool ok = v.frametime > 0.0f && std::isfinite(v.gravity) && std::isfinite(v.airaccelerate) && v.maxspeed >= 0.0f
			  && (collide::kSpeedMax + v.maxspeed) * v.frametime <= kMaxReach;
	if (!ok)
	{
		pCtx->ThrowNativeError("tickInterval %f must be above 0, maxspeed %f not negative, (%.0f + maxspeed) * tickInterval at most %.0f, "
							   "gravity %f and airaccelerate %f finite",
							   v.frametime, v.maxspeed, collide::kSpeedMax, kMaxReach, v.gravity, v.airaccelerate);
	}
	return ok;
}

// Unit horizontal, z dropped; a native error unless finite and at least 0.001 long flat.
static bool FlatUnit(IPluginContext *pCtx, cell_t addr, const char *what, float out[3])
{
	CellToFloat3(pCtx, addr, out);
	float len = std::hypot(out[0], out[1]);
	if (!(len >= 0.001f) || !std::isfinite(len))
	{
		pCtx->ThrowNativeError("%s (%f, %f) must be finite and not vertical", what, out[0], out[1]);
		return false;
	}
	out[0] /= len;
	out[1] /= len;
	out[2] = 0.0f;
	return true;
}

// The trailing surfFix argument, which a plugin built against the 2.0 include doesn't pass.
static bool SurfFixArg(const cell_t *params, int param)
{
	return params[0] >= param && params[param] != 0;
}

// The values array, spacing and surfFix param of an overlay pass: native errors unless valid.
static bool PassArgs(IPluginContext *pCtx, const cell_t *params, int surfFixParam, BSPSeam::MoveValues &values, float &spacing)
{
	spacing = sp_ctof(params[2]);
	if (!(spacing >= 1.0f))
	{
		pCtx->ThrowNativeError("spacing %f must be at least 1", spacing);
		return false;
	}
	cell_t *v = Phys(pCtx, params[1]);
	values = {sp_ctof(v[0]), sp_ctof(v[1]), sp_ctof(v[2]), sp_ctof(v[3]), SurfFixArg(params, surfFixParam)};
	return ValidValues(pCtx, values);
}

template<size_t N>
static void FloatsToCells(IPluginContext *pCtx, cell_t addr, const float (&v)[N])
{
	cell_t *out = Phys(pCtx, addr);
	for (size_t i = 0; i < N; ++i)
	{
		out[i] = sp_ftoc(v[i]);
	}
}

static cell_t SeamCatch(IPluginContext *pCtx, const cell_t *params, bool head)
{
	float wall[3], normal[3], speed[2], start[6], seamZ;
	const BSPSeam::MoveValues values = {sp_ctof(params[4]), sp_ctof(params[5]), sp_ctof(params[6]), sp_ctof(params[7]), SurfFixArg(params, 10)};
	if (!ValidValues(pCtx, values))
	{
		return 0;
	}
	if (!FiniteFloat3(pCtx, params[1], "wallPos", wall) || !FlatUnit(pCtx, params[2], "wallNorm", normal)
		|| !FiniteFloat(pCtx, params[3], "seamZ", seamZ))
	{
		return 0;
	}
	int r = BSPSeam::Catch(wall, normal, seamZ, values, head, speed, start);
	FloatsToCells(pCtx, params[8], speed);
	FloatsToCells(pCtx, params[9], start);
	return r;
}

static cell_t N_SeamCatch(IPluginContext *pCtx, const cell_t *params)
{
	return SeamCatch(pCtx, params, false);
}

static cell_t N_HeadSeamCatch(IPluginContext *pCtx, const cell_t *params)
{
	return SeamCatch(pCtx, params, true);
}

static cell_t N_TexturebugCatch(IPluginContext *pCtx, const cell_t *params)
{
	float wall[3], normal[3], info[2], edgeZ;
	const BSPSeam::MoveValues values = {sp_ctof(params[4]), sp_ctof(params[5]), 0.0f, sp_ctof(params[6]), false};
	if (!ValidValues(pCtx, values))
	{
		return 0;
	}
	if (!FiniteFloat3(pCtx, params[1], "wallPos", wall) || !FlatUnit(pCtx, params[2], "wallNorm", normal)
		|| !FiniteFloat(pCtx, params[3], "edgeZ", edgeZ))
	{
		return 0;
	}
	int r = BSPSeam::TexturebugCatch(wall, normal, edgeZ, values, info);
	FloatsToCells(pCtx, params[7], info);
	return r;
}

static cell_t N_PixelwalkCatch(IPluginContext *pCtx, const cell_t *params)
{
	float wall[3], normal[3], info[4], edgeZ;
	if (!FiniteFloat3(pCtx, params[1], "wallPos", wall) || !FlatUnit(pCtx, params[2], "wallNorm", normal)
		|| !FiniteFloat(pCtx, params[3], "edgeZ", edgeZ))
	{
		return 0;
	}
	int r = BSPSeam::PixelwalkCatch(wall, normal, edgeZ, info);
	FloatsToCells(pCtx, params[4], info);
	return r;
}

static cell_t N_PixelwalkEnd(IPluginContext *pCtx, const cell_t *params)
{
	float end[3], normal[3], along[3], info[4], edgeZ;
	if (!FiniteFloat3(pCtx, params[1], "endPos", end) || !FlatUnit(pCtx, params[2], "wallNorm", normal) || !FlatUnit(pCtx, params[3], "along", along)
		|| !FiniteFloat(pCtx, params[4], "edgeZ", edgeZ))
	{
		return 0;
	}
	int r = BSPSeam::PixelwalkEnd(end, normal, along, edgeZ, info);
	FloatsToCells(pCtx, params[5], info);
	return r;
}

static cell_t N_SeamCandidates(IPluginContext *pCtx, const cell_t *params)
{
	float wall[3], normal[3];
	if (!FiniteFloat3(pCtx, params[1], "wallPos", wall) || !FlatUnit(pCtx, params[2], "wallNorm", normal))
	{
		return 0;
	}
	float zMin = sp_ctof(params[3]), zMax = sp_ctof(params[4]);
	// The scan traces every unit in between.
	if (!(zMin <= zMax && zMax - zMin <= 2048.0f))
	{
		return pCtx->ThrowNativeError("zMin %f must not be above zMax %f, the span at most 2048 units, both finite", zMin, zMax);
	}
	int max;
	if (!SizeArg(pCtx, params[6], "maxHeights", max))
	{
		return 0;
	}
	std::vector<float> zs;
	BSPSeam::Candidates(wall, normal, zMin, zMax, zs);
	return ArrayOut(pCtx, params[5], max, zs.data(), (int)zs.size(), [](float z) { return sp_ftoc(z); });
}

static cell_t N_WallEdgePoints(IPluginContext *pCtx, const cell_t *params)
{
	float spacing = sp_ctof(params[1]);
	int first = params[2], maxOut;
	if (!(spacing >= 1.0f) || first < 0)
	{
		return pCtx->ThrowNativeError("spacing %f must be at least 1, first %d not negative", spacing, first);
	}
	if (!SizeArg(pCtx, params[4], "maxPoints", maxOut))
	{
		return 0;
	}
	const BSPSeam::EdgePoints *pts = BSPSeam::WallEdgePoints(spacing);
	if (!pts)
	{
		return -2;
	}
	int total = pts->Count();
	int n = PageCount(total, first, maxOut);
	cell_t *out = Phys(pCtx, params[3]);
	for (int i = 0; i < n; i++)
	{
		const float *row = reinterpret_cast<const float *>(&pts->At(first + i));
		for (int c = 0; c < BSPSeam::kEdgePointFloats; c++)
		{
			*out++ = sp_ftoc(row[c]);
		}
	}
	return total;
}

static cell_t N_OverlayStart(IPluginContext *pCtx, const cell_t *params)
{
	BSPSeam::MoveValues values;
	float origin[3], spacing;
	if (!PassArgs(pCtx, params, 5, values, spacing))
	{
		return 0;
	}
	bool hasOrigin = Phys(pCtx, params[3]) != pCtx->GetNullRef(SP_NULL_VECTOR);
	if (hasOrigin && !FiniteFloat3(pCtx, params[3], "origin", origin))
	{
		return 0;
	}
	return BSPOverlay::Start(values, spacing, hasOrigin ? origin : nullptr, params[4] != 0);
}

static cell_t N_OverlayStep(IPluginContext *pCtx, const cell_t *params)
{
	float seconds = sp_ctof(params[1]);
	if (!(seconds >= 0.0f && seconds <= 60.0f))
	{
		return pCtx->ThrowNativeError("seconds %f must be 0 to 60", seconds);
	}
	return BSPOverlay::Step(seconds);
}

static cell_t N_OverlayKinds(IPluginContext *pCtx, const cell_t *params)
{
	int first = params[1], maxOut;
	if (first < 0)
	{
		return pCtx->ThrowNativeError("first %d must not be negative", first);
	}
	if (!SizeArg(pCtx, params[3], "maxKinds", maxOut))
	{
		return 0;
	}
	int total = BSPOverlay::KindCount();
	int n = PageCount(total, first, maxOut);
	cell_t *out = Phys(pCtx, params[2]);
	for (int k = 0; k < n; ++k)
	{
		out[k] = BSPOverlay::KindsAt(first + k);
	}
	return total;
}

static cell_t N_OverlayQueue(IPluginContext *pCtx, const cell_t *params)
{
	BSPSeam::MoveValues values;
	float spacing;
	if (PassArgs(pCtx, params, 3, values, spacing))
	{
		BSPOverlay::Queue(values, spacing);
	}
	return 0;
}

static cell_t N_OverlayNearest(IPluginContext *pCtx, const cell_t *params)
{
	float origin[3];
	return FiniteFloat3(pCtx, params[1], "origin", origin) ? BSPOverlay::Nearest(origin) : 0;
}

static cell_t N_SeamOrder(IPluginContext *pCtx, const cell_t *params)
{
	int lower = params[1], upper = params[2];
	if (lower < 0 || upper < 0 || lower == upper)
	{
		return pCtx->ThrowNativeError("lowerBrush %d and upperBrush %d must be two different brush indices", lower, upper);
	}
	collide::SeamOrderQuery q;
	q.lower = (uint16_t)lower;
	q.upper = (uint16_t)upper;
	if (!FiniteFloat3(pCtx, params[3], "origin", q.origin) || !FiniteFloat3(pCtx, params[4], "along", q.along))
	{
		return 0;
	}
	q.alongMin = sp_ctof(params[5]);
	q.alongMax = sp_ctof(params[6]);
	q.speedMax = sp_ctof(params[7]);
	q.frametime = sp_ctof(params[8]);
	q.maxspeed = sp_ctof(params[9]);
	q.stepsize = collide::kStepSize;
	// The work grows with the planes the swept list boxes straddle, pairwise: bound the sweep and the list box's reach.
	const float kMaxSweep = 2048.0f, kMaxReach = 256.0f;
	float sweep = (q.alongMax - q.alongMin) * std::sqrt(q.along[0] * q.along[0] + q.along[1] * q.along[1] + q.along[2] * q.along[2]);
	float reach = (q.speedMax + q.maxspeed) * q.frametime;
	if (!(q.frametime > 0.0f) || !(q.maxspeed >= 0.0f) || !(q.speedMax >= 0.0f && q.speedMax <= collide::kSpeedMax) || !(reach <= kMaxReach)
		|| !(q.alongMin <= q.alongMax) || !(sweep <= kMaxSweep))
	{
		return pCtx->ThrowNativeError("tickInterval %f must be above 0, maxspeed %f not negative, speedMax %f 0 to %.0f, "
									  "(speedMax + maxspeed) * tickInterval %f at most %.0f, alongMin %f not above alongMax %f, "
									  "the sweep %f units at most %.0f, all finite",
									  q.frametime, q.maxspeed, q.speedMax, collide::kSpeedMax, reach, kMaxReach, q.alongMin, q.alongMax, sweep,
									  kMaxSweep);
	}
	int brushes = BSPData::BrushCount();
	const collide::Bsp *bsp = brushes > 0 ? BSPData::CollideBsp() : nullptr;
	collide::SeamOrderRanges ranges;
	if (!bsp)
	{
		FloatsToCells(pCtx, params[10], ranges.lowerFirst);
		FloatsToCells(pCtx, params[11], ranges.upperFirst);
		return -1;
	}
	if (lower >= brushes || upper >= brushes)
	{
		return pCtx->ThrowNativeError("lowerBrush %d and upperBrush %d must be brush indices (0 to %d)", lower, upper, brushes - 1);
	}
	std::vector<collide::SeamOrderCell> cells;
	collide::SeamOrders(*bsp, q, cells);
	ranges = collide::RangesOf(cells);
	FloatsToCells(pCtx, params[10], ranges.lowerFirst);
	FloatsToCells(pCtx, params[11], ranges.upperFirst);
	return ranges.orders;
}

// Pixelsurf brush pairs
static cell_t PairAtSeam(IPluginContext *pCtx, const cell_t *params, bool (*find)(const float samplePos[3], float seamZ, int &lower, int &upper))
{
	float p[3], seamZ;
	if (!FiniteFloat3(pCtx, params[1], "samplePos", p) || !FiniteFloat(pCtx, params[2], "seamZ", seamZ))
	{
		return 0;
	}
	int lower = -1, upper = -1;
	bool ok = find(p, seamZ, lower, upper);
	*Phys(pCtx, params[3]) = lower;
	*Phys(pCtx, params[4]) = upper;
	return ok ? 1 : 0;
}

static cell_t N_FindBrushPairAtSeam(IPluginContext *pCtx, const cell_t *params)
{
	return PairAtSeam(pCtx, params, BSPSeam::FindBrushPairAtSeam);
}

static cell_t N_FindBoxBrushPairAtSeam(IPluginContext *pCtx, const cell_t *params)
{
	return PairAtSeam(pCtx, params, BSPSeam::FindBoxBrushPairAtSeam);
}

static cell_t N_LeafBrushPairAtSeam(IPluginContext *pCtx, const cell_t *params)
{
	float p[3], seamZ;
	if (!FiniteFloat3(pCtx, params[1], "samplePos", p) || !FiniteFloat(pCtx, params[2], "seamZ", seamZ))
	{
		return 0;
	}
	int v[5] = {-1, -1, -1, -1, -1}; // lower, upper, leaf, lowerPos, upperPos
	bool ok = BSPSeam::LeafBrushPairAtSeam(p, seamZ, v[0], v[1], v[2], v[3], v[4]);
	for (int k = 0; k < 5; ++k)
	{
		*Phys(pCtx, params[3 + k]) = v[k];
	}
	return ok ? 1 : 0;
}

extern const sp_nativeinfo_t g_SeamNatives[] = {
	{"BSP_SeamCatch", N_SeamCatch},
	{"BSP_HeadSeamCatch", N_HeadSeamCatch},
	{"BSP_SeamCandidates", N_SeamCandidates},
	{"BSP_TexturebugCatch", N_TexturebugCatch},
	{"BSP_PixelwalkCatch", N_PixelwalkCatch},
	{"BSP_PixelwalkEnd", N_PixelwalkEnd},
	{"BSP_WallEdgePoints", N_WallEdgePoints},
	{"BSP_OverlayStart", N_OverlayStart},
	{"BSP_OverlayStep", N_OverlayStep},
	{"BSP_OverlayKinds", N_OverlayKinds},
	{"BSP_OverlayQueue", N_OverlayQueue},
	{"BSP_OverlayNearest", N_OverlayNearest},
	{"BSP_SeamOrder", N_SeamOrder},
	{"BSP_FindBrushPairAtSeam", N_FindBrushPairAtSeam},
	{"BSP_FindBoxBrushPairAtSeam", N_FindBoxBrushPairAtSeam},
	{"BSP_LeafBrushPairAtSeam", N_LeafBrushPairAtSeam},

	{nullptr, nullptr},
};
