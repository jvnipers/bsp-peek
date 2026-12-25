#include "bsp_props.h"
#include "bsp_collideable.h"
#include "bsp_lumps.h"
#include "bsp_trace.h"
#include "engine_ifaces.h"
#include "bsp_util.h"

#include "bspflags.h"        // MASK_SOLID, MASK_PLAYERSOLID
#include "const.h"           // SolidType_t
#include "mathlib/mathlib.h" // Vector, QAngle, matrix3x4_t

#include "engine/ICollideable.h"
#include "engine/IEngineTrace.h"
#include "engine/IStaticPropMgr.h"
#include "engine/ivmodelinfo.h"
#include "gametrace.h" // CGameTrace (trace_t) -> pulls cmodel.h/CBaseTrace (Ray_t)
#include "tier1/utlvector.h"
#include "vphysics_interface.h"

#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using BSPTrace::ClearTrace;
using BSPTrace::HullHit;
using BSPTrace::InitBoxRay;
using BSPTrace::SetHit;
using BSPTrace::SetMiss;

namespace BSPProps
{
	namespace
	{
		// model path -> its FirstSolid (engine-owned, not freed here).
		// Props commonly share a model, so cache per name.
		// A cached nullptr means "resolved, no collide".
		std::unordered_map<std::string, CPhysCollide *> g_solidCache;

		// Runtime (post-combine) static-prop count, cached per map. -1 = uncomputed.
		int g_rtPropCount = -1;

		// ICollideable* -> static-prop-manager index, built lazily per map.
		// Used to turn a trace-hit collideable back into the canonical prop index.
		std::unordered_map<ICollideable *, int> g_collToIndex;
		bool g_collMapBuilt = false;

		// World-space collision triangles per prop idx (9 floats per tri), built lazily.
		std::unordered_map<int, std::vector<float>> g_meshCache;

		struct MeshBox
		{
			float mins[3], maxs[3];
			bool any;
		};

		std::vector<MeshBox> g_meshBoxes;

		CPhysCollide *PropSolid(int propIdx)
		{
			char name[256];
			if (BSPLumps::StaticPropModelName(propIdx, name, sizeof(name)) <= 0)
			{
				return nullptr;
			}
			auto [entry, added] = g_solidCache.try_emplace(name);
			if (added)
			{
				entry->second = BSPCollideable::FirstSolid(EngineIfaces::FindOrLoadModel(name));
			}
			return entry->second;
		}
	} // namespace

	bool Ready()
	{
		return EngineIfaces::ModelInfo() && EngineIfaces::PhysCollision();
	}

	bool SweepReady()
	{
		return EngineIfaces::EngineTrace() && EngineIfaces::StaticPropMgr();
	}

	void Clear()
	{
		g_solidCache.clear();
		g_rtPropCount = -1;
		g_collToIndex.clear();
		g_collMapBuilt = false;
		g_meshCache.clear();
		g_meshBoxes.clear();
	}

	namespace
	{
		bool ClipToProp(const Ray_t &ray, unsigned int mask, ICollideable *c, CGameTrace &tr)
		{
			ClearTrace(tr);
			EngineIfaces::EngineTrace()->ClipRayToCollideable(ray, mask, c, &tr);
			return tr.fraction < 1.0f || tr.startsolid;
		}

		// The runtime prop standing where sprp-lump prop lumpIdx stands, with its model; nullptr when combined away or unavailable.
		ICollideable *RuntimePropOf(int lumpIdx)
		{
			float o[3];
			char name[256];
			if (!SweepReady() || !EngineIfaces::ModelInfo() || !BSPLumps::StaticPropOrigin(lumpIdx, o)
				|| BSPLumps::StaticPropModelName(lumpIdx, name, sizeof(name)) <= 0)
			{
				return nullptr;
			}
			Vector at(o[0], o[1], o[2]), pad(0.1f, 0.1f, 0.1f);
			CUtlVector<ICollideable *> around;
			EngineIfaces::StaticPropMgr()->GetAllStaticPropsInAABB(at - pad, at + pad, &around);
			for (int i = 0; i < around.Count(); ++i)
			{
				ICollideable *c = around[i];
				const model_t *m = c ? c->GetCollisionModel() : nullptr;
				const char *mn = m ? EngineIfaces::ModelInfo()->GetModelName(m) : nullptr;
				if (mn && !std::strcmp(mn, name) && c->GetCollisionOrigin().DistToSqr(at) < 0.01f)
				{
					return c;
				}
			}
			return nullptr;
		}
	} // namespace

	int RtTraceHull(const float start[3], const float end[3], const float mins[3], const float maxs[3], float refZ, HullHit &out)
	{
		SetMiss(end, out);
		if (!SweepReady())
		{
			return -1;
		}

		// Swept-hull AABB: every static prop the moving box could touch.
		Vector boxMin, boxMax;
		for (int i = 0; i < 3; ++i)
		{
			float lo = (start[i] < end[i] ? start[i] : end[i]) + mins[i];
			float hi = (start[i] > end[i] ? start[i] : end[i]) + maxs[i];
			boxMin[i] = lo;
			boxMax[i] = hi;
		}

		CUtlVector<ICollideable *> props;
		EngineIfaces::StaticPropMgr()->GetAllStaticPropsInAABB(boxMin, boxMax, &props);
		if (props.Count() == 0)
		{
			return 0;
		}

		Ray_t ray;
		InitBoxRay(ray, start, end, mins, maxs);

		// Each prop is clipped independently, so the box can contact several.
		// Pick the contact whose hull top (endpos.z + maxs.z) is NEAREST refZ, not the lowest.
		float bestDelta = 1.0e30f;
		bool haveHit = false;
		for (int i = 0; i < props.Count(); ++i)
		{
			CGameTrace tr;
			if (!props[i] || !ClipToProp(ray, MASK_PLAYERSOLID, props[i], tr))
			{
				continue;
			}
			float surfaceZ = tr.endpos.z + maxs[2];
			float delta = surfaceZ - refZ;
			if (delta < 0.0f)
			{
				delta = -delta;
			}
			if (delta < bestDelta)
			{
				bestDelta = delta;
				haveHit = true;
				SetHit(tr, out);
			}
		}
		return haveHit ? 1 : 0;
	}

	int StaticPropTraceHull(int propIdx, const float start[3], const float end[3], const float mins[3], const float maxs[3], HullHit &out)
	{
		SetMiss(end, out);
		int solid = BSPLumps::StaticPropSolid(propIdx); // -1 for an invalid index
		if (solid >= 0 && solid != SOLID_VPHYSICS && solid != SOLID_BBOX)
		{
			return 0; // the engine makes any other type SOLID_NONE
		}

		// The engine scales the vcollide (CM_VCollideForModel) and has none for a box: clip the runtime prop.
		if (solid == SOLID_BBOX || BSPLumps::StaticPropScale(propIdx) != 1.0f)
		{
			ICollideable *c = RuntimePropOf(propIdx);
			if (!c)
			{
				return -1;
			}
			Ray_t ray;
			InitBoxRay(ray, start, end, mins, maxs);
			CGameTrace tr;
			if (!ClipToProp(ray, MASK_PLAYERSOLID, c, tr))
			{
				return 0;
			}
			SetHit(tr, out);
			return 1;
		}

		if (!Ready())
		{
			return -1;
		}
		CPhysCollide *solidModel = PropSolid(propIdx);
		if (!solidModel)
		{
			return -1;
		}

		float po[3], pa[3];
		if (!BSPLumps::StaticPropOrigin(propIdx, po) || !BSPLumps::StaticPropAngles(propIdx, pa))
		{
			return -1;
		}

		Vector vstart(start[0], start[1], start[2]);
		Vector vend(end[0], end[1], end[2]);
		Vector vmins(mins[0], mins[1], mins[2]);
		Vector vmaxs(maxs[0], maxs[1], maxs[2]);
		Vector vorg(po[0], po[1], po[2]);
		QAngle vang(pa[0], pa[1], pa[2]); // QAngle(pitch, yaw, roll)

		CGameTrace tr;
		ClearTrace(tr);
		EngineIfaces::PhysCollision()->TraceBox(vstart, vend, vmins, vmaxs, solidModel, vorg, vang, &tr);
		if (tr.fraction >= 1.0f && !tr.startsolid)
		{
			return 0;
		}
		SetHit(tr, out);
		return 1;
	}

	// Runtime (post-combine) static props, via IStaticPropMgr + ICollideable
	int RtCount()
	{
		if (!EngineIfaces::StaticPropMgr())
		{
			return 0;
		}
		if (g_rtPropCount < 0)
		{
			CUtlVector<ICollideable *> props;
			EngineIfaces::StaticPropMgr()->GetAllStaticProps(&props);
			g_rtPropCount = props.Count();
		}
		return g_rtPropCount;
	}

	ICollideable *RtProp(int idx)
	{
		if (!EngineIfaces::StaticPropMgr() || idx < 0 || idx >= RtCount())
		{
			return nullptr;
		}
		return EngineIfaces::StaticPropMgr()->GetStaticPropByIndex(idx);
	}

	namespace
	{
		void EnsureCollMap()
		{
			if (g_collMapBuilt)
			{
				return;
			}
			g_collToIndex.clear();
			int n = RtCount();
			for (int i = 0; i < n; ++i)
			{
				ICollideable *c = EngineIfaces::StaticPropMgr()->GetStaticPropByIndex(i);
				if (c)
				{
					g_collToIndex[c] = i;
				}
			}
			g_collMapBuilt = true;
		}
	} // namespace

	bool RtBounds(int idx, float outMins[3], float outMaxs[3])
	{
		ICollideable *c = RtProp(idx);
		if (!c)
		{
			return false;
		}
		Vector vmins, vmaxs;
		c->WorldSpaceSurroundingBounds(&vmins, &vmaxs);
		outMins[0] = vmins.x;
		outMins[1] = vmins.y;
		outMins[2] = vmins.z;
		outMaxs[0] = vmaxs.x;
		outMaxs[1] = vmaxs.y;
		outMaxs[2] = vmaxs.z;
		return true;
	}

	bool RtOrigin(int idx, float out[3])
	{
		ICollideable *c = RtProp(idx);
		if (!c)
		{
			return false;
		}
		const Vector &o = c->GetCollisionOrigin();
		out[0] = o.x;
		out[1] = o.y;
		out[2] = o.z;
		return true;
	}

	bool RtAngles(int idx, float out[3])
	{
		ICollideable *c = RtProp(idx);
		if (!c)
		{
			return false;
		}
		const QAngle &a = c->GetCollisionAngles();
		out[0] = a.x;
		out[1] = a.y;
		out[2] = a.z;
		return true;
	}

	int RtSolid(int idx)
	{
		ICollideable *c = RtProp(idx);
		return c ? (int)c->GetSolid() : -1;
	}

	int RtSolidFlags(int idx)
	{
		ICollideable *c = RtProp(idx);
		return c ? c->GetSolidFlags() : 0;
	}

	int RtModelName(int idx, char *buf, int maxlen)
	{
		if (!buf || maxlen <= 0)
		{
			return 0;
		}
		buf[0] = '\0';
		ICollideable *c = RtProp(idx);
		if (!c || !EngineIfaces::ModelInfo())
		{
			return 0;
		}
		const model_t *m = c->GetCollisionModel();
		if (!m)
		{
			return 0;
		}
		const char *name = EngineIfaces::ModelInfo()->GetModelName(m);
		if (!name)
		{
			return 0;
		}
		return BSPUtil::CopyString(buf, maxlen, name);
	}

	int RtAtRay(const float start[3], const float end[3])
	{
		if (!EngineIfaces::EngineTrace() || !EngineIfaces::StaticPropMgr())
		{
			return -1;
		}
		Ray_t ray;
		ray.Init(Vector(start[0], start[1], start[2]), Vector(end[0], end[1], end[2]));

		CGameTrace tr;
		BSPTrace::RayWorld(ray, tr);
		if (!(tr.fraction < 1.0f && BSPTrace::HitsStudio(tr)))
		{
			return -1; // hit a brush or nothing
		}

		// Identify the prop: clip the same ray against each prop near the hit point (trace.hitbox is NOT the staticpropmgr index).
		// Earliest contact wins.
		Vector hp(tr.endpos.x, tr.endpos.y, tr.endpos.z);
		Vector bmin(hp.x - 8.0f, hp.y - 8.0f, hp.z - 8.0f);
		Vector bmax(hp.x + 8.0f, hp.y + 8.0f, hp.z + 8.0f);
		CUtlVector<ICollideable *> cands;
		EngineIfaces::StaticPropMgr()->GetAllStaticPropsInAABB(bmin, bmax, &cands);
		ICollideable *best = nullptr;
		float bestFrac = 2.0f;
		for (int i = 0; i < cands.Count(); ++i)
		{
			CGameTrace ct;
			if (cands[i] && ClipToProp(ray, MASK_SOLID, cands[i], ct) && ct.fraction < bestFrac)
			{
				bestFrac = ct.fraction;
				best = cands[i];
			}
		}
		if (!best)
		{
			return -1;
		}

		EnsureCollMap();
		auto it = g_collToIndex.find(best);
		return (it != g_collToIndex.end()) ? it->second : -1;
	}

	namespace
	{
		// Build (and cache) prop idx's world-space collision triangles.
		// Returns nullptr only if the prop index is invalid, a prop with no geometry caches an empty list.
		const std::vector<float> *GetPropMesh(int idx)
		{
			auto it = g_meshCache.find(idx);
			if (it != g_meshCache.end())
			{
				return &it->second;
			}
			ICollideable *c = RtProp(idx);
			if (!c)
			{
				return nullptr;
			}
			auto &stored = g_meshCache[idx];
			BSPCollideable::Mesh(c, stored);
			return &stored;
		}

		const std::vector<MeshBox> &MeshBoxes()
		{
			if ((int)g_meshBoxes.size() != RtCount())
			{
				g_meshBoxes.assign(RtCount(), MeshBox {});
				for (int i = 0; i < RtCount(); ++i)
				{
					ICollideable *c = RtProp(i);
					g_meshBoxes[i].any = c && BSPCollideable::Bounds(c, g_meshBoxes[i].mins, g_meshBoxes[i].maxs);
				}
			}
			return g_meshBoxes;
		}
	} // namespace

	int RtTriCount(int idx)
	{
		const std::vector<float> *m = GetPropMesh(idx);
		return m ? (int)(m->size() / 9) : -1;
	}

	bool RtTri(int idx, int triIdx, float v0[3], float v1[3], float v2[3])
	{
		const std::vector<float> *m = GetPropMesh(idx);
		if (!m)
		{
			return false;
		}
		if (triIdx < 0 || (size_t)triIdx >= m->size() / 9)
		{
			return false;
		}
		const float *p = &(*m)[(size_t)triIdx * 9];
		v0[0] = p[0];
		v0[1] = p[1];
		v0[2] = p[2];
		v1[0] = p[3];
		v1[1] = p[4];
		v1[2] = p[5];
		v2[0] = p[6];
		v2[1] = p[7];
		v2[2] = p[8];
		return true;
	}

	float RtNearestTri(const float pos[3], float maxDist, int &outPropIdx, float outNormal[3], float v0[3], float v1[3], float v2[3])
	{
		outPropIdx = -1;
		for (float *v : {outNormal, v0, v1, v2})
		{
			v[0] = v[1] = v[2] = 0.0f;
		}
		if (!EngineIfaces::StaticPropMgr())
		{
			return -1.0f;
		}
		std::vector<std::pair<float, int>> boxes;
		for (int i = 0; i < (int)MeshBoxes().size(); ++i)
		{
			const MeshBox &box = MeshBoxes()[i];
			if (box.any)
			{
				boxes.push_back({BSPUtil::DistSqToBox(pos, box.mins, box.maxs), i});
			}
		}
		const BSPUtil::Vec3 p = {pos[0], pos[1], pos[2]};
		BSPUtil::NearestTri best(maxDist);
		BSPUtil::NearestFirst(boxes, best,
							  [&](int i)
							  {
								  const std::vector<float> *m = GetPropMesh(i);
								  for (size_t t = 0; m && t + 8 < m->size(); t += 9)
								  {
									  const float *q = &(*m)[t];
									  best.Offer(p, i, {q[0], q[1], q[2]}, {q[3], q[4], q[5]}, {q[6], q[7], q[8]});
								  }
							  });
		if (best.owner < 0)
		{
			return -1.0f;
		}
		outPropIdx = best.owner;
		const BSPUtil::Vec3 n = BSPUtil::TriNormal(best.v[0], best.v[1], best.v[2]);
		std::memcpy(outNormal, &n, sizeof(n));
		std::memcpy(v0, &best.v[0], sizeof(n));
		std::memcpy(v1, &best.v[1], sizeof(n));
		std::memcpy(v2, &best.v[2], sizeof(n));
		return std::sqrt(best.distSq);
	}

} // namespace BSPProps
