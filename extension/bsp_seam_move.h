#ifndef _INCLUDE_BSPPEEK_BSP_SEAM_MOVE_H_
#define _INCLUDE_BSPPEEK_BSP_SEAM_MOVE_H_

#include "bsp_seam.h"
#include "bsp_seam_filter.h"
#include "collide.h"

#include "gametrace.h"

#include <cmath>

// Player movement as the seam tests run it: its traces and its air move.
namespace BSPSeam
{
	// Standable ground's least normal z.
	constexpr float kFloorZ = 0.7f;

	inline Vector HullMins()
	{
		return Vector(-collide::HULL_HALF, -collide::HULL_HALF, 0.0f);
	}

	inline Vector HullMaxs(float height = collide::HULL_STANDING)
	{
		return Vector(collide::HULL_HALF, collide::HULL_HALF, height);
	}

	// n: flat and unit.
	inline float HullReach(const float n[2])
	{
		return collide::HULL_HALF * (std::fabs(n[0]) + std::fabs(n[1]));
	}

	// Owns its trace list (null if the engine gave none). The standing hull until Hull(true).
	struct MoveTrace
	{
		IEngineTrace *et;
		ITraceListData *list;
		MovementFilter filter;
		Vector mins = HullMins(), maxs = HullMaxs();
		// gokz-momsurffix replaces TryPlayerMove (AirMove).
		bool surfFix;

		explicit MoveTrace(IEngineTrace *engineTrace, bool surfFix = false)
			: et(engineTrace), list(engineTrace->AllocTraceListData()), surfFix(surfFix)
		{
		}

		MoveTrace(const MoveTrace &) = delete;
		MoveTrace &operator=(const MoveTrace &) = delete;

		~MoveTrace()
		{
			if (list)
			{
				et->FreeTraceListData(list);
			}
		}

		void Hull(bool ducked)
		{
			maxs.z = ducked ? collide::HULL_DUCKED : collide::HULL_STANDING;
		}

		// boxMins, boxMaxs: another box than the hull's.
		void Run(const Vector &from, const Vector &to, CGameTrace &tr, const Vector *boxMins = nullptr, const Vector *boxMaxs = nullptr)
		{
			Ray_t ray;
			ray.Init(from, to, boxMins ? *boxMins : mins, boxMaxs ? *boxMaxs : maxs);
			tr.fraction = 1.0f;
			tr.startsolid = false;
			tr.allsolid = false;
			if (list->CanTraceRay(ray))
			{
				et->TraceRayAgainstLeafAndEntityList(ray, list, MASK_PLAYERSOLID, &filter, &tr);
			}
			else
			{
				et->TraceRay(ray, MASK_PLAYERSOLID, &filter, &tr);
			}
		}

		void RunUnlisted(const Vector &from, const Vector &to, CGameTrace &tr)
		{
			Ray_t ray;
			ray.Init(from, to, mins, maxs);
			et->TraceRay(ray, MASK_PLAYERSOLID, &filter, &tr);
		}

		// The list movement sets up for a tick from origin at vel (MovementListBox).
		void ListForMove(const Vector &origin, const float vel[3], float maxspeed, float frametime)
		{
			const float o[3] = {origin.x, origin.y, origin.z};
			float mn[3], mx[3];
			collide::MovementListBox(o, vel, maxspeed, frametime, collide::STEP_SIZE, mn, mx);
			et->SetupLeafAndEntityListBox(Vector(mn[0], mn[1], mn[2]), Vector(mx[0], mx[1], mx[2]), list);
		}

		// Run with the list box around the sweep, padded as movement pads it, reaching extraDown lower too.
		void RunListed(const Vector &from, const Vector &to, CGameTrace &tr, float extraDown = 0.0f)
		{
			// Movement pads its list box (MovementListBox): a brush only touching the hull's box is in it.
			const Vector pad(collide::STEP_SIZE, collide::STEP_SIZE, collide::STEP_SIZE);
			Vector lo, hi;
			VectorMin(from, to, lo);
			VectorMax(from, to, hi);
			lo.z -= extraDown;
			et->SetupLeafAndEntityListBox(lo + mins - pad, hi + maxs + pad, list);
			Run(from, to, tr);
		}
	};

	// CategorizePosition's ground.
	inline bool IsFloor(const CGameTrace &tr)
	{
		return !tr.startsolid && tr.fraction < 1.0f && tr.plane.normal.z >= kFloorZ;
	}

	// The push into the wall AirAccelerate adds this tick: 30 u/s at most, the hull's step at a time.
	float WallAdd(const MoveTrace &mt, const Vector &vel, const float normal[3], const MoveValues &values, float halfG);

	// The tick's TryPlayerMove in the air, gokz-momsurffix's with mt.surfFix. False if it starts solid.
	bool AirMove(MoveTrace &mt, Vector &origin, Vector &vel, float frametime);
} // namespace BSPSeam

#endif
