#ifndef _INCLUDE_BSPPEEK_BSP_SEAM_H_
#define _INCLUDE_BSPPEEK_BSP_SEAM_H_

#include "bsp_crc.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

// Main thread only. Wall normals and `along` are unit horizontal vectors (the natives normalize what plugins pass).
namespace BSPSeam
{
	// How far off a brush's footprint and its top or bottom a seam point still belongs to it.
	constexpr float kSeamSlack = 0.1f;

	struct MoveValues
	{
		float frametime, gravity, airaccelerate, maxspeed;
		bool surfFix; // gokz-momsurffix runs, replacing TryPlayerMove

		bool operator==(const MoveValues &o) const
		{
			return frametime == o.frametime && gravity == o.gravity && airaccelerate == o.airaccelerate && maxspeed == o.maxspeed
				   && surfFix == o.surfFix;
		}
	};

	enum
	{
		CATCH_STANDING = 1,
		CATCH_DUCKED = 2,
		CATCH_WALL_NON_AXIAL = 4, // the wall stopping the hull isn't axial
		CATCH_EXACT = 8,          // pixelwalk for a setpos or teleport:
								  // PixelwalkCatch's hull stands only closer than a creep gets, PixelwalkEnd tests only on the face
		CATCH_WALK_IN = 16,       // pixelsurf: holds only with the feet exactly 1/32u up and the hull 1/32u off the wall,
								  // a state no fall's tick starts in (most often a flat displacement's row); a walk-in at that height reaches it
	};

	// Runs movement's traces, through its trace list, over a grid of arrivals at the wall:
	// a catch is a floor at fraction 0 with the hull's height kept through the tick's bumps and no ground under it after them,
	// reached by a tick arriving from one tick's fall above.
	// head: the hull rises into the seam; a catch is a ceiling at fraction 0.
	// -1 unavailable, else CATCH_* bits. outSpeed: the vertical speeds the catches lie between,
	// the grid speeds next to the slowest and fastest catching ones (0 and SPEED_MAX past the grid's ends; -1, -1 without one);
	// outStart: origin and velocity of the first catch.
	int Catch(const float wallPos[3], const float normal[3], float seamZ, const MoveValues &values, bool head, float outSpeed[2], float outStart[6]);

	// Catch in steps: its whole grid can take 50 ms.
	class CatchSearch
	{
	public:
		CatchSearch(const float wallPos[3], const float normal[3], float seamZ, const MoveValues &values, bool head);
		~CatchSearch();
		// False once the grid is done.
		bool Step();
		// A catch other than a walk-in is found: the rest of the grid only adds stances and speeds.
		bool Caught() const;
		int Result(float outSpeed[2], float outStart[6]) const;

	private:
		struct State;
		std::unique_ptr<State> m_state; // null: unavailable
	};

	// Texturebug at a box brush's bottom edge:
	// a hull the first clear float step off the face, its top passing the edge, gets the box's top at fraction 0.
	// Movement's trace list, so brush order counts; no start within 2u of ground; not on a prop's face.
	// -1 unavailable, else CATCH_STANDING / CATCH_DUCKED; outInfo: height, gap.
	// airaccelerate and surfFix aren't used.
	int TexturebugCatch(const float wallPos[3], const float normal[3], float edgeZ, const MoveValues &values, float outInfo[2]);

	// Pixelwalk at a top edge:
	// a hull against the face 1u up (0.1u in front of wallPos to 1u behind, leaning back up to a ramp, a prop's too),
	// feet at edgeZ + 1/32, stands where 1u further out it neither stands nor lands from 1u up:
	// as close as a creep gets (0.9 ε off a prop's face), else only closer,
	// exactly on an axial face or two float steps past where a prop's starts clear (CATCH_EXACT).
	// -1 unavailable, else CATCH_STANDING / CATCH_DUCKED (| CATCH_EXACT);
	// outInfo: the strip's width, the feet's height, the origin's x and y (the standing hull's, else the ducked one's).
	int PixelwalkCatch(const float wallPos[3], const float normal[3], float edgeZ, float outInfo[4]);

	// Pixelwalk at the end of a covered top edge: a hull exactly on the face, slid from 17u off the end to 17u along the edge,
	// held (ground or stuck) from one point and stuck in the cover from a later one: the strip between; not on a prop's face.
	// along: into the edge.
	// -1 unavailable, else CATCH_STANDING / CATCH_DUCKED | CATCH_EXACT;
	// outInfo as PixelwalkCatch's: the strip's width, the feet's height, its middle's origin x and y,
	// the standing hull's (else the ducked one's).
	int PixelwalkEnd(const float endPos[3], const float normal[3], const float along[2], float edgeZ, float outInfo[4]);

	enum
	{
		EDGE_TOP = 1,       // else a bottom edge
		EDGE_CONTINUES = 2, // a face flush with this one goes on past the edge
		EDGE_NONWORLD = 4,  // that face is a displacement's, a prop's or an entity's
		EDGE_LEDGE = 8,     // why a top edge is listed: the face above set back 0.25 to 1u, or by more than float noise and under 1/64u;
							// or a displacement floor side or wall top end under a wall within 1u
		EDGE_END = 16,      // a covered top edge's end where no top edge on its line goes on past it, its cell 1u along it (PixelwalkEnd)
		EDGE_RAMP = 32,     // why a top edge is listed: a face leaning back, or a level row inside a displacement one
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

	constexpr int EDGE_POINT_FLOATS = 11;
	static_assert(sizeof(EdgePoint) == EDGE_POINT_FLOATS * sizeof(float), "a point is copied out as floats");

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

	// Edges of world brushes, static brush entities, displacements and props (bsppeek/seam.inc has which).
	// The first call per map and spacing starts a build that EdgeBuildStep runs in steps (a spacing asked for during another's build waits its turn);
	// until it's done, nullptr. The points stay, at that address, until Clear.
	const EdgePoints *WallEdgePoints(float spacing);
	// Runs the edge builds until the deadline; false when none is left.
	bool EdgeBuildStep(std::chrono::steady_clock::time_point until);
	// An edge build is running.
	bool EdgeBuilding();
	// At map end and again at LevelInit: a native can start a build in between.
	void Clear();

	// Pixelsurf brush pairs:
	// of the world's player-solid brushes whose XY bounds, grown 0.1u, hold samplePos, the first whose top (lower)
	// and the first whose bottom (upper) is within 0.1u of seamZ, a thinner brush by its nearer end. True when both are found.
	bool FindBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper);
	// The same over the box-optimized brushes: cboxbrush_t indices.
	bool FindBoxBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper);
	// FindBrushPairAtSeam + the leaf just below seamZ and each brush's position in its brush list (-1 absent).
	// True iff both are in it and the lower comes first (the engine tests it first).
	bool LeafBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper, int &outLeaf, int &outLowerPos, int &outUpperPos);

	// A one-unit slice of a hull against the face from z up starts solid on what blocks movement: a side wall is there.
	bool SideWallAt(const float wallPos[3], const float normal[3], float z);

	// Sorted heights where the wall column changes:
	// brush edges, tops of faces leaning back the wall's way, displacement vertices, prop and entity bounds and collision mesh corners,
	// brush entities' brush edges, and where a ray into the wall meets another surface, entity or depth.
	void Candidates(const float wallPos[3], const float normal[3], float zMin, float zMax, std::vector<float> &out);
} // namespace BSPSeam

#endif
