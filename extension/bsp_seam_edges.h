#ifndef _INCLUDE_BSPPEEK_BSP_SEAM_EDGES_H_
#define _INCLUDE_BSPPEEK_BSP_SEAM_EDGES_H_

#include "bsp_crc.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

namespace BSPSeam
{
	enum
	{
		EDGE_TOP = 1,       // else a bottom edge
		EDGE_CONTINUES = 2, // a face flush with this one goes on past the edge
		EDGE_NONWORLD = 4,  // that face is a displacement's, a prop's or an entity's
		EDGE_LEDGE = 8,     // why a top edge is listed: the face above set back 0.25 to 1u, or by more than float noise and under 1/64u;
							// or a displacement floor side or wall top end under a wall within 1u
		EDGE_END = 16,      // a covered top edge's end where no top edge on its line goes on past it, its cell 1u along it (PixelwalkEnd)
		EDGE_RAMP = 32,     // why a top edge is listed: a face leaning back, or a row inside a displacement one
		EDGE_RESUMES = 64,  // no face flush above the top edge, but a hull over it within 1u of the face's plane meets something
		EDGE_ROW = 128,     // a row inside a displacement or prop wall (a pixelwalk test too), its height where the point is
	};

	// As BSP_WallEdgePoints copies it out.
	struct EdgePoint
	{
		float pos[3];
		float normal[2];  // flat
		float edge;       // index
		float bits;       // EDGE_*, whole
		float a[2], c[2]; // the ends of the stretch of edge it stands for: touching stretches make one line

		int Bits() const
		{
			return (int)bits;
		}
	};

	constexpr int kEdgePointFloats = 11;
	static_assert(sizeof(EdgePoint) == kEdgePointFloats * sizeof(float), "a point is copied out as floats");

	// In chunks: growing one array of a big map's 500k points copies it for 15 ms.
	class EdgePoints
	{
	public:
		int Count() const
		{
			return m_count;
		}

		const EdgePoint &At(int i) const
		{
			return m_chunks[i / kChunk][i % kChunk];
		}

		void Add(const EdgePoint &point);

		uint32_t Crc() const
		{
			return m_crc.Value();
		}

	private:
		static constexpr int kChunk = 4096;
		std::vector<std::unique_ptr<EdgePoint[]>> m_chunks;
		int m_count = 0;
		BSPUtil::Crc m_crc;
	};

	// Edges of world brushes, static brush entities, displacements and props (docs/seams-in-depth.md has which).
	// The first call per map and spacing starts a build that EdgeBuildStep runs in steps (a spacing asked for during another's build waits its turn);
	// until it's done, nullptr. The points stay, at that address, until ClearEdges.
	const EdgePoints *WallEdgePoints(float spacing);
	// Runs the edge builds until the deadline; false when none is left.
	bool EdgeBuildStep(std::chrono::steady_clock::time_point until);
	// An edge build is running.
	bool EdgeBuilding();
	// At map end and again at LevelInit: a native can start a build in between.
	void ClearEdges();
} // namespace BSPSeam

#endif
