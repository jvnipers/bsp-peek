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

	// Pixelsurf brush pairs:
	// of the world's player-solid brushes whose XY bounds, grown 0.1u, hold samplePos, the first whose top (lower)
	// and the first whose bottom (upper) is within 0.1u of seamZ, a thinner brush by its nearer end. True when both are found.
	bool FindBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper);
	// The same over the box-optimized brushes: cboxbrush_t indices.
	bool FindBoxBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper);
	// FindBrushPairAtSeam + the leaf just below seamZ and each brush's position in its brush list (-1 absent).
	// True iff both are in it and the lower comes first (the engine tests it first).
	bool LeafBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper, int &outLeaf, int &outLowerPos, int &outUpperPos);

	// Sorted heights where the wall column changes:
	// brush edges, tops of faces leaning back the wall's way, displacement vertices, prop and entity bounds and collision mesh corners,
	// brush entities' brush edges, and where a ray into the wall meets another surface, entity or depth.
	void Candidates(const float wallPos[3], const float normal[3], float zMin, float zMax, std::vector<float> &out);
} // namespace BSPSeam

#endif
