#ifndef _INCLUDE_BSPPEEK_BSP_LUMP_UTIL_H_
#define _INCLUDE_BSPPEEK_BSP_LUMP_UTIL_H_

#include "bsp_file.h"
#include "sm_host.h"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace BSPLumps
{
	// BSPFile::Read, logging a failure.
	inline bool ReadLump(FILE *f, const char *what, int64_t offset, int len, std::vector<uint8_t> &out)
	{
		if (BSPFile::Read(f, offset, len, out))
		{
			return true;
		}
		SMHost::LogError("The current map's %s (%d bytes at %lld) can't be read, its natives have no data: is the .bsp cut short?", what, len,
						 (long long)offset);
		return false;
	}

	// The i in [0, count) whose origin(i, out) is nearest pos within maxDist, -1 if none.
	// origin isn't an accessor: each call of one compares the map's name.
	template<typename Origin>
	int NearestOrigin(int count, const float pos[3], float maxDist, Origin origin)
	{
		int best = -1;
		float bestDist2 = maxDist * maxDist;
		for (int i = 0; i < count; ++i)
		{
			float o[3];
			origin(i, o);
			float dx = o[0] - pos[0];
			float dy = o[1] - pos[1];
			float dz = o[2] - pos[2];
			float d2 = dx * dx + dy * dy + dz * dz;
			if (d2 < bestDist2)
			{
				best = i;
				bestDist2 = d2;
			}
		}
		return best;
	}
} // namespace BSPLumps

#endif
