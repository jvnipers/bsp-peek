#ifndef _INCLUDE_BSPPEEK_NATIVES_H_
#define _INCLUDE_BSPPEEK_NATIVES_H_

#include "extension.h"
#include <sp_vm_api.h>
#include <cmath>
#include <vector>

// A native error when negative; capped so a bogus size can't throw bad_alloc.
static inline bool size_arg(IPluginContext *pCtx, cell_t n, const char *what, int &out)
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

static inline cell_t *phys(IPluginContext *pCtx, cell_t addr)
{
	cell_t *p = nullptr;
	pCtx->LocalToPhysAddr(addr, &p);
	return p;
}

static inline void cell_to_float3(IPluginContext *pCtx, cell_t addr, float out[3])
{
	cell_t *src = phys(pCtx, addr);
	out[0] = sp_ctof(src[0]);
	out[1] = sp_ctof(src[1]);
	out[2] = sp_ctof(src[2]);
}

// cell_to_float3, a native error unless finite.
static inline bool finite_float3(IPluginContext *pCtx, cell_t addr, const char *what, float out[3])
{
	cell_to_float3(pCtx, addr, out);
	if (!std::isfinite(out[0] + out[1] + out[2]))
	{
		pCtx->ThrowNativeError("%s (%f, %f, %f) must be finite", what, out[0], out[1], out[2]);
		return false;
	}
	return true;
}

// Write a float[3] back to a plugin-supplied by-ref cell array.
static inline void float3_to_cell(IPluginContext *pCtx, cell_t addr, const float v[3])
{
	cell_t *out = phys(pCtx, addr);
	if (out == pCtx->GetNullRef(SP_NULL_VECTOR))
	{
		return; // NULL_VECTOR
	}
	for (int i = 0; i < 3; ++i)
	{
		out[i] = sp_ftoc(v[i]);
	}
}

// Like float3_to_cell, but writes zeros when the producing call failed.
static inline void float3_to_cell_ok(IPluginContext *pCtx, cell_t addr, const float v[3], bool ok)
{
	static const float zero[3] = {0.0f, 0.0f, 0.0f};
	float3_to_cell(pCtx, addr, ok ? v : zero);
}

// Cuts on a UTF-8 boundary; returns the bytes written (producers' lengths overshoot on truncation).
template<typename Produce>
static inline cell_t string_native(IPluginContext *pCtx, const cell_t *params, int bufParam, int maxlenParam, Produce produce)
{
	int maxlen;
	if (!size_arg(pCtx, params[maxlenParam], "maxlen", maxlen) || maxlen == 0)
	{
		return 0;
	}
	std::vector<char> tmp(maxlen);
	tmp[0] = '\0';
	produce(tmp.data(), maxlen);
	size_t written = 0;
	pCtx->StringToLocalUTF8(params[bufParam], maxlen, tmp.data(), &written);
	return (cell_t)written;
}

// Every array native returns the total, which can exceed max.
template<typename T, typename Conv>
static inline cell_t array_out(IPluginContext *pCtx, cell_t addr, int max, const T *values, int total, Conv conv)
{
	cell_t *out = phys(pCtx, addr);
	for (int i = 0; i < total && i < max; ++i)
	{
		out[i] = conv(values[i]);
	}
	return total;
}

// <= 0, NaN or past any map's diagonal (~113512): no limit.
static inline float max_dist(cell_t c)
{
	const float kUnlimited = 131072.0f;
	float d = sp_ctof(c);
	return d > 0.0f && d < kUnlimited ? d : kUnlimited;
}

#endif
