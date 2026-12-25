#ifndef _INCLUDE_BSPPEEK_BSP_SEAM_BRUSHES_H_
#define _INCLUDE_BSPPEEK_BSP_SEAM_BRUSHES_H_

#include "mathlib/mathlib.h"

#include <vector>

namespace BSPSeam
{
	// A brush entity's brushes are in model space: placed at its collision origin.
	struct PlacedBrush
	{
		int brush;
		Vector origin;
	};

	// Player-solid brushes touching mn..mx: the world's and unturned solid brush entities' (Candidates uses turned ones' bounds).
	void SolidBrushesInBox(const float mn[3], const float mx[3], std::vector<PlacedBrush> &out);
} // namespace BSPSeam

#endif
