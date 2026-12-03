#include "natives.h"
#include "bsp_seam.h"
#include "bsp_overlay.h"
#include "bsp_data.h"
#include "collide.h"
#include <algorithm>
#include <cmath>
#include <vector>

// v[0] the tick interval, then the other movement values. A NaN never matches an overlay pass: each start would add one.
static bool ValidValues(IPluginContext *pCtx, const float *v, int n)
{
	bool ok = v[0] > 0.0f;
	for (int k = 0; k < n; ++k)
	{
		ok = ok && std::isfinite(v[k]);
	}
	if (!ok)
	{
		pCtx->ThrowNativeError("tickInterval %f must be above 0 and the movement values finite", v[0]);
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

// The values array, spacing and surfFix param of an overlay pass: native errors unless valid.
static bool PassArgs(IPluginContext *pCtx, const cell_t *params, int surfFixParam, float values[BSPOverlay::kValues], float &spacing)
{
	if (!ArgCount(pCtx, params, surfFixParam))
	{
		return false;
	}
	spacing = sp_ctof(params[2]);
	if (!(spacing >= 1.0f))
	{
		pCtx->ThrowNativeError("spacing %f must be at least 1", spacing);
		return false;
	}
	cell_t *v = Phys(pCtx, params[1]);
	for (int k = 0; k < 4; ++k)
	{
		values[k] = sp_ctof(v[k]);
	}
	values[4] = params[surfFixParam] ? 1.0f : 0.0f;
	return ValidValues(pCtx, values, 4);
}

static cell_t SeamCatch(IPluginContext *pCtx, const cell_t *params, bool head)
{
	float wall[3], normal[3], speed[2], start[6], seamZ;
	const float values[4] = {sp_ctof(params[4]), sp_ctof(params[5]), sp_ctof(params[6]), sp_ctof(params[7])};
	if (!ArgCount(pCtx, params, 10) || !ValidValues(pCtx, values, 4))
	{
		return 0;
	}
	if (!FiniteFloat3(pCtx, params[1], "wallPos", wall) || !FlatUnit(pCtx, params[2], "wallNorm", normal)
		|| !FiniteFloat(pCtx, params[3], "seamZ", seamZ))
	{
		return 0;
	}
	int r = BSPSeam::Catch(wall, normal, seamZ, values[0], values[1], values[2], values[3], speed, start, head, params[10] != 0);
	cell_t *out = Phys(pCtx, params[8]);
	out[0] = sp_ftoc(speed[0]);
	out[1] = sp_ftoc(speed[1]);
	out = Phys(pCtx, params[9]);
	for (int i = 0; i < 6; i++)
	{
		out[i] = sp_ftoc(start[i]);
	}
	return r;
}

cell_t N_SeamCatch(IPluginContext *pCtx, const cell_t *params)
{
	return SeamCatch(pCtx, params, false);
}

cell_t N_HeadSeamCatch(IPluginContext *pCtx, const cell_t *params)
{
	return SeamCatch(pCtx, params, true);
}

cell_t N_TexturebugCatch(IPluginContext *pCtx, const cell_t *params)
{
	float wall[3], normal[3], info[2], edgeZ;
	const float values[3] = {sp_ctof(params[4]), sp_ctof(params[5]), sp_ctof(params[6])};
	if (!ValidValues(pCtx, values, 3))
	{
		return 0;
	}
	if (!FiniteFloat3(pCtx, params[1], "wallPos", wall) || !FlatUnit(pCtx, params[2], "wallNorm", normal)
		|| !FiniteFloat(pCtx, params[3], "edgeZ", edgeZ))
	{
		return 0;
	}
	int r = BSPSeam::TexturebugCatch(wall, normal, edgeZ, values[0], values[1], values[2], info);
	cell_t *out = Phys(pCtx, params[7]);
	out[0] = sp_ftoc(info[0]);
	out[1] = sp_ftoc(info[1]);
	return r;
}

cell_t N_PixelwalkCatch(IPluginContext *pCtx, const cell_t *params)
{
	float wall[3], normal[3], info[4], edgeZ;
	if (!FiniteFloat3(pCtx, params[1], "wallPos", wall) || !FlatUnit(pCtx, params[2], "wallNorm", normal)
		|| !FiniteFloat(pCtx, params[3], "edgeZ", edgeZ))
	{
		return 0;
	}
	int r = BSPSeam::PixelwalkCatch(wall, normal, edgeZ, info);
	cell_t *out = Phys(pCtx, params[4]);
	for (int k = 0; k < 4; ++k)
	{
		out[k] = sp_ftoc(info[k]);
	}
	return r;
}

cell_t N_PixelwalkEnd(IPluginContext *pCtx, const cell_t *params)
{
	float end[3], normal[3], along[3], info[4], edgeZ;
	if (!FiniteFloat3(pCtx, params[1], "endPos", end) || !FlatUnit(pCtx, params[2], "wallNorm", normal) || !FlatUnit(pCtx, params[3], "along", along)
		|| !FiniteFloat(pCtx, params[4], "edgeZ", edgeZ))
	{
		return 0;
	}
	int r = BSPSeam::PixelwalkEnd(end, normal, along, edgeZ, info);
	cell_t *out = Phys(pCtx, params[5]);
	for (int k = 0; k < 4; ++k)
	{
		out[k] = sp_ftoc(info[k]);
	}
	return r;
}

cell_t N_SeamCandidates(IPluginContext *pCtx, const cell_t *params)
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

cell_t N_WallEdgePoints(IPluginContext *pCtx, const cell_t *params)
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
	const std::vector<float> *pts = BSPSeam::WallEdgePoints(spacing);
	if (!pts)
	{
		return -2;
	}
	int total = (int)(pts->size() / BSPSeam::EDGE_POINT_FLOATS);
	int n = (std::min)(maxOut, (std::max)(0, total - first));
	cell_t *out = Phys(pCtx, params[3]);
	for (int i = 0; i < n * BSPSeam::EDGE_POINT_FLOATS; i++)
	{
		out[i] = sp_ftoc((*pts)[(size_t)first * BSPSeam::EDGE_POINT_FLOATS + i]);
	}
	return total;
}

cell_t N_OverlayStart(IPluginContext *pCtx, const cell_t *params)
{
	float values[BSPOverlay::kValues], origin[3], spacing;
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

cell_t N_OverlayStep(IPluginContext *pCtx, const cell_t *params)
{
	float seconds = sp_ctof(params[1]);
	if (!(seconds >= 0.0f && seconds <= 60.0f))
	{
		return pCtx->ThrowNativeError("seconds %f must be 0 to 60", seconds);
	}
	return BSPOverlay::Step(seconds);
}

cell_t N_OverlayKinds(IPluginContext *pCtx, const cell_t *params)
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
	const std::vector<int> *kinds = BSPOverlay::Kinds();
	if (!kinds)
	{
		return -1;
	}
	int total = (int)kinds->size();
	int n = (std::min)(maxOut, (std::max)(0, total - first));
	cell_t *out = Phys(pCtx, params[2]);
	for (int k = 0; k < n; ++k)
	{
		out[k] = (*kinds)[(size_t)first + k];
	}
	return total;
}

cell_t N_OverlayQueue(IPluginContext *pCtx, const cell_t *params)
{
	float values[BSPOverlay::kValues], spacing;
	if (PassArgs(pCtx, params, 3, values, spacing))
	{
		BSPOverlay::Queue(values, spacing);
	}
	return 0;
}

cell_t N_OverlayNearest(IPluginContext *pCtx, const cell_t *params)
{
	float origin[3];
	return FiniteFloat3(pCtx, params[1], "origin", origin) ? BSPOverlay::Nearest(origin) : 0;
}

cell_t N_SeamOrder(IPluginContext *pCtx, const cell_t *params)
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
	q.stepsize = collide::STEP_SIZE;
	// The work grows with the planes the swept list boxes straddle, pairwise: bound the sweep and the list box's reach.
	const float kMaxSweep = 2048.0f, kMaxReach = 256.0f;
	float sweep = (q.alongMax - q.alongMin) * std::sqrt(q.along[0] * q.along[0] + q.along[1] * q.along[1] + q.along[2] * q.along[2]);
	float reach = (q.speedMax + q.maxspeed) * q.frametime;
	if (!(q.frametime > 0.0f) || !(q.maxspeed >= 0.0f) || !(q.speedMax >= 0.0f && q.speedMax <= collide::SPEED_MAX) || !(reach <= kMaxReach)
		|| !(q.alongMin <= q.alongMax) || !(sweep <= kMaxSweep))
	{
		return pCtx->ThrowNativeError("tickInterval %f must be above 0, maxspeed %f not negative, speedMax %f 0 to %.0f, "
									  "(speedMax + maxspeed) * tickInterval %f at most %.0f, alongMin %f not above alongMax %f, "
									  "the sweep %f units at most %.0f, all finite",
									  q.frametime, q.maxspeed, q.speedMax, collide::SPEED_MAX, reach, kMaxReach, q.alongMin, q.alongMax, sweep,
									  kMaxSweep);
	}
	int brushes = BSPData::BrushCount();
	const collide::Bsp *bsp = brushes > 0 ? BSPData::CollideBsp() : nullptr;
	if (!bsp)
	{
		return -1;
	}
	if (lower >= brushes || upper >= brushes)
	{
		return pCtx->ThrowNativeError("lowerBrush %d and upperBrush %d must be brush indices (0 to %d)", lower, upper, brushes - 1);
	}
	std::vector<collide::SeamOrderCell> cells;
	collide::SeamOrders(*bsp, q, cells);

	int mask = 0;
	float lo[2] = {-1.0f, -1.0f}, hi[2] = {-1.0f, -1.0f};
	for (const collide::SeamOrderCell &c : cells)
	{
		mask |= 1 << (int)c.order;
		int k = c.order == collide::SeamOrder::LowerFirst ? 0 : c.order == collide::SeamOrder::UpperFirst ? 1 : -1;
		if (k >= 0)
		{
			lo[k] = lo[k] < 0.0f ? c.speedMin : std::fmin(lo[k], c.speedMin);
			hi[k] = std::fmax(hi[k], c.speedMax);
		}
	}
	for (int k = 0; k < 2; ++k)
	{
		cell_t *out = Phys(pCtx, params[10 + k]);
		out[0] = sp_ftoc(lo[k]);
		out[1] = sp_ftoc(hi[k]);
	}
	return mask;
}

// Pixelsurf brush pairs
cell_t N_FindBrushPairAtSeam(IPluginContext *pCtx, const cell_t *params)
{
	float p[3], seamZ;
	if (!FiniteFloat3(pCtx, params[1], "samplePos", p) || !FiniteFloat(pCtx, params[2], "seamZ", seamZ))
	{
		return 0;
	}
	int lower = -1, upper = -1;
	bool ok = BSPSeam::FindBrushPairAtSeam(p, seamZ, lower, upper);
	*Phys(pCtx, params[3]) = lower;
	*Phys(pCtx, params[4]) = upper;
	return ok ? 1 : 0;
}

cell_t N_FindBoxBrushPairAtSeam(IPluginContext *pCtx, const cell_t *params)
{
	float p[3], seamZ;
	if (!FiniteFloat3(pCtx, params[1], "samplePos", p) || !FiniteFloat(pCtx, params[2], "seamZ", seamZ))
	{
		return 0;
	}
	int lower = -1, upper = -1;
	bool ok = BSPSeam::FindBoxBrushPairAtSeam(p, seamZ, lower, upper);
	*Phys(pCtx, params[3]) = lower;
	*Phys(pCtx, params[4]) = upper;
	return ok ? 1 : 0;
}

cell_t N_LeafBrushPairAtSeam(IPluginContext *pCtx, const cell_t *params)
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
