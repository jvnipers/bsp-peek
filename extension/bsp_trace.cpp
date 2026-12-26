#include "bsp_trace.h"
#include "engine_ifaces.h"

#include "bspflags.h"
#include "const.h" // SolidType_t, for ICollideable.h
#include "mathlib/mathlib.h"
#include "engine/ICollideable.h"
#include "engine/IEngineTrace.h"
#include "gametrace.h"
#include "iserverunknown.h"

#include <cstring>

namespace BSPTrace
{
	namespace
	{
		// Under TRACE_EVERYTHING static props still hit: they don't go through ShouldHitEntity.
		class NoEntityFilter : public ITraceFilter
		{
		public:
			explicit NoEntityFilter(TraceType_t type) : m_type(type) {}

			bool ShouldHitEntity(IHandleEntity *, int) override
			{
				return false;
			}

			TraceType_t GetTraceType() const override
			{
				return m_type;
			}

		private:
			TraceType_t m_type;
		};

		// World, static props, and brush-model entities (func_*). Studio-model entities (players, prop_*) are rejected.
		class BrushEntityFilter : public ITraceFilter
		{
		public:
			bool ShouldHitEntity(IHandleEntity *ent, int) override
			{
				// Static props normally skip the filter. Guarded anyway: they are not IServerUnknown.
				if (EngineIfaces::IsStaticProp(ent))
				{
					return true;
				}
				ICollideable *c = static_cast<IServerUnknown *>(ent)->GetCollideable();
				return c && EngineIfaces::BrushModelIndex(c->GetCollisionModel()) >= 0;
			}

			TraceType_t GetTraceType() const override
			{
				return TRACE_EVERYTHING;
			}
		};
	} // namespace

	void ClearTrace(CGameTrace &tr)
	{
		tr.fraction = 1.0f;
		tr.startsolid = false;
		tr.allsolid = false;
	}

	void SetMiss(const float end[3], HullHit &out)
	{
		out = {1.0f, {end[0], end[1], end[2]}, {0.0f, 0.0f, 0.0f}, false};
	}

	void SetHit(const CGameTrace &tr, HullHit &out)
	{
		out = {tr.fraction, {tr.endpos.x, tr.endpos.y, tr.endpos.z}, {tr.plane.normal.x, tr.plane.normal.y, tr.plane.normal.z}, tr.startsolid};
	}

	void InitBoxRay(Ray_t &ray, const float start[3], const float end[3], const float mins[3], const float maxs[3])
	{
		ray.Init(Vector(start[0], start[1], start[2]), Vector(end[0], end[1], end[2]), Vector(mins[0], mins[1], mins[2]),
				 Vector(maxs[0], maxs[1], maxs[2]));
	}

	bool HitsStudio(const CGameTrace &tr)
	{
		return tr.surface.name && std::strcmp(tr.surface.name, "**studio**") == 0;
	}

	IHandleEntity *HitEntity(const CGameTrace &tr)
	{
		IHandleEntity *ent = reinterpret_cast<IHandleEntity *>(tr.m_pEnt);
		return ent && ent->GetRefEHandle().GetEntryIndex() != 0 && !EngineIfaces::IsStaticProp(ent) ? ent : nullptr;
	}

	int TraceHull(const float start[3], const float end[3], const float mins[3], const float maxs[3], int mask, bool hitEntities, WorldHit &out)
	{
		out = WorldHit {};
		SetMiss(end, out);
		out.hitType = HIT_NONE;
		out.surfaceName = "";
		if (!EngineIfaces::EngineTrace())
		{
			return -1;
		}

		Ray_t ray;
		InitBoxRay(ray, start, end, mins, maxs);

		CGameTrace tr;
		ClearTrace(tr);
		if (hitEntities)
		{
			BrushEntityFilter filter;
			EngineIfaces::EngineTrace()->TraceRay(ray, mask, &filter, &tr);
		}
		else
		{
			NoEntityFilter filter(TRACE_EVERYTHING);
			EngineIfaces::EngineTrace()->TraceRay(ray, mask, &filter, &tr);
		}

		SetHit(tr, out);
		out.planeDist = tr.plane.dist;
		out.allSolid = tr.allsolid;
		out.contents = tr.contents;
		out.dispFlags = tr.dispFlags;
		out.surfaceProps = tr.surface.surfaceProps;
		out.surfaceFlags = tr.surface.flags;
		if (tr.surface.name)
		{
			out.surfaceName = tr.surface.name;
		}

		if (!(tr.fraction < 1.0f || tr.startsolid || tr.allsolid))
		{
			return 0;
		}
		if (tr.dispFlags != 0)
		{
			out.hitType = HIT_DISP;
		}
		else if (HitsStudio(tr) && !HitEntity(tr))
		{
			out.hitType = HIT_PROP;
		}
		else
		{
			out.hitType = HIT_BRUSH;
		}
		return 1;
	}

	void RayWorld(const Ray_t &ray, int mask, bool props, CGameTrace &tr)
	{
		NoEntityFilter filter(props ? TRACE_EVERYTHING : TRACE_WORLD_ONLY);
		ClearTrace(tr);
		EngineIfaces::EngineTrace()->TraceRay(ray, mask, &filter, &tr);
	}
} // namespace BSPTrace
