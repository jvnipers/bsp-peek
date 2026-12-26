#ifndef _INCLUDE_BSPPEEK_BSP_SURFPROPS_H_
#define _INCLUDE_BSPPEEK_BSP_SURFPROPS_H_

#include <cstddef>

namespace SourceMod
{
	class IGameConfig;
}

// Surface physics properties from the live IPhysicsSurfaceProps, by its own index (as in BSPTrace::TraceHull's surfaceProps), not a texdata one.
namespace BSPSurfProps
{
	struct Data
	{
		float friction, elasticity, density, thickness, dampening;
		float maxSpeedFactor, jumpFactor;
		int material; // char code
		bool climbable;
	};

	// surfacedata_t's game fields (gamedata Keys). False (err filled) without them: Get fails then.
	bool Init(SourceMod::IGameConfig *gc, char *err, size_t errLen);

	bool Ready();
	int Count();
	int Name(int idx, char *buf, int maxlen); // returns its length; maxlen > 0
	int Index(const char *name);              // -1 if not found
	// False (zeros, material -1) if unavailable.
	bool Get(int idx, Data &out);
	// The live surfacedata_t, as the player's m_pSurfaceData points to it.
	const void *Address(int idx);
} // namespace BSPSurfProps

#endif
