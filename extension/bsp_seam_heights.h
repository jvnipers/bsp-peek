#ifndef _INCLUDE_BSPPEEK_BSP_SEAM_HEIGHTS_H_
#define _INCLUDE_BSPPEEK_BSP_SEAM_HEIGHTS_H_

#include <vector>

namespace BSPSeam
{
	// Sorted heights where the wall column changes:
	// brush edges, tops of faces leaning back the wall's way, displacement vertices, prop and entity bounds and collision mesh corners,
	// brush entities' brush edges, and where a ray into the wall meets another surface, entity or depth.
	void Candidates(const float wallPos[3], const float normal[3], float zMin, float zMax, std::vector<float> &out);
} // namespace BSPSeam

#endif
