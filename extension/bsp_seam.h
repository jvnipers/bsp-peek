#ifndef _INCLUDE_BSPPEEK_BSP_SEAM_H_
#define _INCLUDE_BSPPEEK_BSP_SEAM_H_

#include <memory>

// Main thread only. Wall normals and `along` are unit horizontal vectors (the natives normalize what plugins pass).
namespace BSPSeam
{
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
								  // most often a flat displacement's row.
								  // A walk-in at that height reaches it, and a fall that ends a tick exactly there
	};

	// Runs movement's traces, through its trace list, over a grid of arrivals at the wall:
	// a catch is a floor at fraction 0 with the hull's height kept through the tick's bumps and no ground under it after them,
	// reached by a tick arriving from one tick's fall above.
	// head: the hull rises into the seam; a catch is a ceiling at fraction 0.
	// -1 unavailable, else CATCH_* bits. outSpeed: the vertical speeds the catches lie between,
	// the grid speeds next to the slowest and fastest catching ones (0 and kSpeedMax past the grid's ends; -1, -1 without one);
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
		// Before the first Step of a later frame: entities may have moved or gone.
		void NewFrame();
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

	// A one-unit slice of a hull against the face from z up starts solid on what blocks movement: a side wall is there.
	bool SideWallAt(const float wallPos[3], const float normal[3], float z);
} // namespace BSPSeam

#endif
