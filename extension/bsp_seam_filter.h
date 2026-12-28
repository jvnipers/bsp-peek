#ifndef _INCLUDE_BSPPEEK_BSP_SEAM_FILTER_H_
#define _INCLUDE_BSPPEEK_BSP_SEAM_FILTER_H_

#include "bsp_collideable.h"
#include "bsp_trace.h"
#include "engine_ifaces.h"

#include "bspflags.h"
#include "const.h"
#include "mathlib/mathlib.h"
#include "engine/ICollideable.h"
#include "engine/IEngineTrace.h"
#include "iserverunknown.h"

#include <utility>
#include <vector>

namespace BSPSeam
{
	// CTraceFilterSimple with COLLISION_GROUP_PLAYER_MOVEMENT, minus players.
	// Groups: CCSGameRules::ShouldCollide and its base in CS:GO server.dll (CCSGameRules vtable slot 28).
	class MovementFilter : public ITraceFilter
	{
	public:
		bool ShouldHitEntity(IHandleEntity *ent, int) override
		{
			return EngineIfaces::IsStaticProp(ent) || Blocks(ent);
		}

		TraceType_t GetTraceType() const override
		{
			return TRACE_EVERYTHING;
		}

		// An entity that isn't a static prop: whether movement collides with it.
		static bool Blocks(IHandleEntity *ent)
		{
			ICollideable *c = static_cast<IServerUnknown *>(ent)->GetCollideable();
			if (!c || !BSPCollideable::Solid(c) || !BSPCollideable::Hittable(c))
			{
				return false;
			}
			switch (c->GetCollisionGroup())
			{
				case COLLISION_GROUP_DEBRIS:
				case COLLISION_GROUP_DEBRIS_TRIGGER:
				case COLLISION_GROUP_INTERACTIVE_DEBRIS:
				case COLLISION_GROUP_PLAYER:
				case COLLISION_GROUP_IN_VEHICLE:
				case COLLISION_GROUP_WEAPON:
				case COLLISION_GROUP_PROJECTILE:
				case COLLISION_GROUP_DOOR_BLOCKER:
				case COLLISION_GROUP_DISSOLVING:
				case COLLISION_GROUP_PUSHAWAY:
				case COLLISION_GROUP_VEHICLE_CLIP:
				case COLLISION_GROUP_DEBRIS_BLOCK_PROJECTILE:
					return false;
				default:
					return true;
			}
		}
	};

	// Against what blocks movement.
	inline void TraceMovement(const Ray_t &ray, CGameTrace &tr)
	{
		MovementFilter filter;
		BSPTrace::ClearTrace(tr);
		EngineIfaces::EngineTrace()->TraceRay(ray, MASK_PLAYERSOLID, &filter, &tr);
	}

	// The entities in mn..mx that movement collides with and keep(ent, collideable) accepts, in enumeration order.
	// Static props aside: GetAllStaticPropsInAABB lists those.
	template<typename Keep>
	std::vector<ICollideable *> MovementEntities(const Vector &mn, const Vector &mx, Keep keep)
	{
		class Enumerator : public IEntityEnumerator
		{
		public:
			explicit Enumerator(Keep &keep) : m_keep(keep) {}

			std::vector<ICollideable *> found;

			bool EnumEntity(IHandleEntity *ent) override
			{
				if (EngineIfaces::IsStaticProp(ent) || !MovementFilter::Blocks(ent))
				{
					return true;
				}
				ICollideable *c = static_cast<IServerUnknown *>(ent)->GetCollideable();
				if (m_keep(ent, c))
				{
					found.push_back(c);
				}
				return true;
			}

		private:
			Keep &m_keep;
		} e(keep);

		EngineIfaces::EngineTrace()->EnumerateEntities(mn, mx, &e);
		return std::move(e.found);
	}
} // namespace BSPSeam

#endif
