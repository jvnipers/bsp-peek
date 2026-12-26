#ifndef _INCLUDE_BSPPEEK_SELFTEST_H_
#define _INCLUDE_BSPPEEK_SELFTEST_H_

// BSP_SelfTest's bits (BSPP_SELFTEST_* in bsppeek.inc): BSPData's tables, then the other subsystems.
namespace SelfTestBits
{
	enum : int
	{
		BRUSHES = 0x01, // g_BSPData resolved, the brush, side and plane tables sane
		TREE = 0x02,    // node, leaf, leaf brush and model tables sane, the root a node
		// These three also on a map that has none.
		BOXBRUSHES = 0x04,
		VIS = 0x08,
		DISP = 0x10,
		PROPS = 0x20, // the static-prop natives' engine interfaces
		LUMPS = 0x40,
	};
} // namespace SelfTestBits

#endif
