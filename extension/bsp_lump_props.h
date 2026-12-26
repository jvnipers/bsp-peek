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
} // namespace BSPLumps

#endif
