#ifndef _INCLUDE_BSPPEEK_NATIVES_H_
#define _INCLUDE_BSPPEEK_NATIVES_H_

#include "extension.h"
#include <sp_vm_api.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// A native error when negative; capped so a bogus size can't throw bad_alloc.
static inline bool SizeArg(IPluginContext *pCtx, cell_t n, const char *what, int &out)
{
	if (n < 0)
	{
		pCtx->ThrowNativeError("%s %d must not be negative", what, n);
		return false;
	}
	const int kMax = 1 << 24;
	out = n > kMax ? kMax : n;
	return true;
}

// For natives that gained arguments: a plugin built against an older include passes fewer,
// and reading past them would write through whatever is next on its stack. (A missing surfFix is false: SurfFixArg.)
// BSP_BrushSideWinding and BSP_SeamOrder slip through: their arguments changed, not the number.
static inline bool ArgCount(IPluginContext *pCtx, const cell_t *params, int n)
{
	if (params[0] >= n)
	{
		return true;
	}
	pCtx->ThrowNativeError("%d arguments, %d expected: the plugin was built against an older bsppeek.inc", params[0], n);
	return false;
}

static inline cell_t *Phys(IPluginContext *pCtx, cell_t addr)
{
	cell_t *p = nullptr;
	pCtx->LocalToPhysAddr(addr, &p);
	return p;
}

static inline void CellToFloat3(IPluginContext *pCtx, cell_t addr, float out[3])
{
	cell_t *src = Phys(pCtx, addr);
	out[0] = sp_ctof(src[0]);
	out[1] = sp_ctof(src[1]);
	out[2] = sp_ctof(src[2]);
}

// A native error unless finite.
static inline bool FiniteFloat(IPluginContext *pCtx, cell_t c, const char *what, float &out)
{
	out = sp_ctof(c);
	if (!std::isfinite(out))
	{
		pCtx->ThrowNativeError("%s %f must be finite", what, out);
		return false;
	}
	return true;
}

// CellToFloat3, a native error unless finite.
static inline bool FiniteFloat3(IPluginContext *pCtx, cell_t addr, const char *what, float out[3])
{
	CellToFloat3(pCtx, addr, out);
	if (!std::isfinite(out[0]) || !std::isfinite(out[1]) || !std::isfinite(out[2]))
	{
		pCtx->ThrowNativeError("%s (%f, %f, %f) must be finite", what, out[0], out[1], out[2]);
		return false;
	}
	return true;
}

// A swept box's start, end, mins and maxs from params[first..first + 3]: native errors unless finite.
static inline bool SweepArgs(IPluginContext *pCtx, const cell_t *params, int first, float start[3], float end[3], float mins[3], float maxs[3])
{
	return FiniteFloat3(pCtx, params[first], "start", start) && FiniteFloat3(pCtx, params[first + 1], "end", end)
		   && FiniteFloat3(pCtx, params[first + 2], "mins", mins) && FiniteFloat3(pCtx, params[first + 3], "maxs", maxs);
}

// Write a float[3] back to a plugin-supplied by-ref cell array.
static inline void Float3ToCell(IPluginContext *pCtx, cell_t addr, const float v[3])
{
	cell_t *out = Phys(pCtx, addr);
	if (out == pCtx->GetNullRef(SP_NULL_VECTOR))
	{
		return; // NULL_VECTOR
	}
	for (int i = 0; i < 3; ++i)
	{
		out[i] = sp_ftoc(v[i]);
	}
}

// Like Float3ToCell, but writes zeros when the producing call failed.
static inline void Float3ToCellOk(IPluginContext *pCtx, cell_t addr, const float v[3], bool ok)
{
	static const float zero[3] = {0.0f, 0.0f, 0.0f};
	Float3ToCell(pCtx, addr, ok ? v : zero);
}

// produce(buf, size) into a buffer of maxlen + 1 chars (maxlen 0 writes nothing),
// copied to the plugin's buf cut on a UTF-8 boundary.
// False after the native error for a negative maxlen, before produce runs.
template<typename Produce>
static inline bool StringOut(IPluginContext *pCtx, cell_t bufAddr, cell_t maxlenCell, const char *what, Produce produce)
{
	int maxlen;
	if (!SizeArg(pCtx, maxlenCell, what, maxlen))
	{
		return false;
	}
	// A char more than the buffer: SourceMod looks for the boundary only when what it's given doesn't fit.
	std::vector<char> tmp(maxlen + 1);
	tmp[0] = '\0';
	produce(tmp.data(), (int)tmp.size());
	if (maxlen > 0)
	{
		pCtx->StringToLocalUTF8(bufAddr, maxlen, tmp.data(), nullptr);
	}
	return true;
}

// A string native: returns the string's whole length, as produce returns it.
template<typename Produce>
static inline cell_t StringNative(IPluginContext *pCtx, const cell_t *params, int bufParam, int maxlenParam, Produce produce)
{
	cell_t total = 0;
	StringOut(pCtx, params[bufParam], params[maxlenParam], "maxlen", [&](char *buf, int size) { total = produce(buf, size); });
	return total;
}

// A bool native filling the float[3] at params[2] from get(params[1], out); zeros when it fails.
template<typename Get>
static inline cell_t Vec3Native(IPluginContext *pCtx, const cell_t *params, Get get)
{
	float v[3];
	bool ok = get(params[1], v);
	Float3ToCellOk(pCtx, params[2], v, ok);
	return ok ? 1 : 0;
}

// The same for mins and maxs at params[2] and params[3].
template<typename Get>
static inline cell_t BoundsNative(IPluginContext *pCtx, const cell_t *params, Get get)
{
	float mins[3], maxs[3];
	bool ok = get(params[1], mins, maxs);
	Float3ToCellOk(pCtx, params[2], mins, ok);
	Float3ToCellOk(pCtx, params[3], maxs, ok);
	return ok ? 1 : 0;
}

// A sweep's fraction, endpos, normal and startSolid into params[first..first + 3].
static inline void SweepOutputs(IPluginContext *pCtx, const cell_t *params, int first, float fraction, const float endpos[3], const float normal[3],
								bool startSolid)
{
	*Phys(pCtx, params[first]) = sp_ftoc(fraction);
	Float3ToCell(pCtx, params[first + 1], endpos);
	Float3ToCell(pCtx, params[first + 2], normal);
	*Phys(pCtx, params[first + 3]) = startSolid ? 1 : 0;
}

// Every array native returns the total, which can exceed max.
template<typename T, typename Conv>
static inline cell_t ArrayOut(IPluginContext *pCtx, cell_t addr, int max, const T *values, int total, Conv conv)
{
	cell_t *out = Phys(pCtx, addr);
	for (int i = 0; i < total && i < max; ++i)
	{
		out[i] = conv(values[i]);
	}
	return total;
}

// params: index, array, its size.
static inline cell_t ListNative(IPluginContext *pCtx, const cell_t *params, const char *what, int (*get)(int, const uint16_t *&))
{
	int max;
	if (!SizeArg(pCtx, params[3], what, max))
	{
		return 0;
	}
	const uint16_t *list = nullptr;
	int n = get(params[1], list);
	return n < 0 ? -1 : ArrayOut(pCtx, params[2], max, list, n, [](uint16_t v) { return (cell_t)v; });
}

static inline int PageCount(int total, int first, int max)
{
	return (std::min)(max, (std::max)(0, total - first));
}

static inline cell_t PlaneResult(IPluginContext *pCtx, cell_t normalAddr, cell_t distAddr, bool ok, const float normal[3], float dist)
{
	Float3ToCellOk(pCtx, normalAddr, normal, ok);
	*Phys(pCtx, distAddr) = sp_ftoc(ok ? dist : 0.0f);
	return ok ? 1 : 0;
}

// <= 0, NaN or past any map's diagonal (~113512): no limit.
static inline float MaxDist(cell_t c)
{
	const float kUnlimited = 131072.0f;
	float d = sp_ctof(c);
	return d > 0.0f && d < kUnlimited ? d : kUnlimited;
}

// params: pos, maxDist, then by reference the owner, normal and three vertices.
static inline cell_t NearestTriNative(IPluginContext *pCtx, const cell_t *params,
									  float (*find)(const float pos[3], float maxDist, int &owner, float normal[3], float v0[3], float v1[3],
													float v2[3]))
{
	float pos[3], out[4][3]; // normal, vertices
	if (!ArgCount(pCtx, params, 7) || !FiniteFloat3(pCtx, params[1], "pos", pos))
	{
		return 0;
	}
	int owner = -1;
	float dist = find(pos, MaxDist(params[2]), owner, out[0], out[1], out[2], out[3]);
	*Phys(pCtx, params[3]) = owner;
	for (int k = 0; k < 4; ++k)
	{
		Float3ToCell(pCtx, params[4 + k], out[k]);
	}
	return sp_ftoc(dist);
}

#endif
