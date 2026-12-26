#ifndef _INCLUDE_BSPPEEK_BSP_SEAM_MOVE_H_
#define _INCLUDE_BSPPEEK_BSP_SEAM_MOVE_H_

#include "bsp_seam.h"
#include "bsp_seam_filter.h"
#include "collide.h"

#include "gametrace.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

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

	// Trace lists, kept for the boxes the engine would set up the same: setting one up costs as much as 3 to 10 traces.
	class TraceLists
	{
	public:
		explicit TraceLists(IEngineTrace *engineTrace);
		~TraceLists();
		TraceLists(const TraceLists &) = delete;
		TraceLists &operator=(const TraceLists &) = delete;

		// The engine gave one.
		bool Valid() const
		{
			return !m_lists.empty();
		}

		// SetupLeafAndEntityListBox. Tracing it is as tracing the box's own list while the ray is inside the box.
		ITraceListData *Get(const Vector &mins, const Vector &maxs);

		// They hold entities, which can move or go away between frames.
		void Drop()
		{
			m_used = 0;
		}

	private:
		struct List
		{
			ITraceListData *data;
			collide::BoxRange range; // of the boxes it stands for
		};

		IEngineTrace *m_et;
		std::vector<List> m_lists;
		size_t m_used = 0, m_oldest = 0;
	};

	// The standing hull until Hull(true).
	struct MoveTrace
	{
		IEngineTrace *et;
		TraceLists lists;
		// The last list box and its list.
		Vector listMins, listMaxs;
		ITraceListData *list = nullptr;
		MovementFilter filter;
		Vector mins = HullMins(), maxs = HullMaxs();
		// gokz-momsurffix replaces TryPlayerMove (AirMove).
		bool surfFix;

		explicit MoveTrace(IEngineTrace *engineTrace, bool surfFix = false) : et(engineTrace), lists(engineTrace), surfFix(surfFix) {}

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
			if (InListBox(ray))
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
			SetList(Vector(mn[0], mn[1], mn[2]), Vector(mx[0], mx[1], mx[2]));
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
			SetList(lo + mins - pad, hi + maxs + pad);
			Run(from, to, tr);
		}

	private:
		void SetList(const Vector &boxMins, const Vector &boxMaxs)
		{
			listMins = boxMins;
			listMaxs = boxMaxs;
			list = lists.Get(boxMins, boxMaxs);
		}

		// ITraceListData::CanTraceRay for the box asked for: the list's own can be larger.
		bool InListBox(const Ray_t &ray) const
		{
			for (int k = 0; k < 3; ++k)
			{
				float end = ray.m_Start[k] + ray.m_Delta[k];
				float lo = (std::min)(ray.m_Start[k], end) - ray.m_Extents[k], hi = (std::max)(ray.m_Start[k], end) + ray.m_Extents[k];
				if (!(lo >= listMins[k] - 1.0f && hi <= listMaxs[k] + 1.0f))
				{
					return false;
				}
			}
			return true;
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
