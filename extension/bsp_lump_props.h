#ifndef _INCLUDE_BSPPEEK_BSP_LUMP_PROPS_H_
#define _INCLUDE_BSPPEEK_BSP_LUMP_PROPS_H_

#include "bsp_file.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

// The static props' parser, for bsp_lumps.cpp. Their accessors are in bsp_lumps.h.
namespace BSPLumps
{
	// Fields past the stable prefix are 0 on older lump versions whose stride doesn't cover them.
	struct StaticProp
	{
		float origin[3];
		float angles[3];
		uint16_t propType;  // index into StaticProps::names
		uint16_t firstLeaf; // index into StaticProps::leafs
		uint16_t leafCount;
		uint8_t solid; // SOLID_* (6 = VPHYSICS, 2 = BBOX, 0 = none)
		uint8_t flags;
		int32_t skin;
		float fadeMinDist;
		float fadeMaxDist;
		float lightingOrigin[3];
		float forcedFadeScale;
		int32_t flagsEx;
		float scale; // 1 before v11
	};

	struct StaticProps
	{
		int version = 0;
		std::vector<std::string> names; // dict (model paths)
		std::vector<uint16_t> leafs;    // flat leaf-index pool
		std::vector<StaticProp> props;
	};

	// Returns why the lump can't be parsed, else nullptr (ReadLump logs its own).
	const char *ParseStaticProps(FILE *f, const BSPFile::Header &header, StaticProps &out);

	// The current map's.
	const StaticProps &CurrentStaticProps();
	// BSPFile::Read, logging a failure.
	bool ReadLump(FILE *f, const char *what, int64_t offset, int len, std::vector<uint8_t> &out);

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
