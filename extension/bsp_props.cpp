#include "bsp_props.h"
#include "bsp_lumps.h"
#include "engine_ifaces.h"
#include "bsp_util.h"
#include "gamedata_keys.h"

#include "bspflags.h"        // MASK_SOLID, MASK_PLAYERSOLID
#include "const.h"           // SolidType_t
#include "mathlib/mathlib.h" // Vector, QAngle, matrix3x4_t

#include "engine/ICollideable.h"
#include "engine/IEngineTrace.h"
#include "engine/IStaticPropMgr.h"
#include "engine/ivmodelinfo.h"
#include "gametrace.h" // CGameTrace (trace_t) -> pulls cmodel.h/CBaseTrace (Ray_t)
#include "iserverunknown.h"
#include "tier1/utlvector.h"
#include "vcollide.h"
#include "vphysics_interface.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace BSPProps
{
	namespace
	{
		// Byte offsets of surfacedata_t::game.* in the live struct (gamedata):
		// hl2sdk-csgo's header mislocates `game`. The physics block at +0x00 is right.
		int OFF_SD_MAXSPEED = -1;
		int OFF_SD_JUMP = -1;
		int OFF_SD_MATERIAL = -1;
		int OFF_SD_CLIMBABLE = -1;

		// model path -> vcollide_t* (engine-owned, not freed here).
		// Props commonly share a model, so cache per name.
		// A cached nullptr means "resolved, no collide".
		std::unordered_map<std::string, vcollide_t *> g_vcollideCache;

		// Runtime (post-combine) static-prop count, cached per map. -1 = uncomputed.
		int g_rtPropCount = -1;

		// ICollideable* -> static-prop-manager index, built lazily per map.
		// Used to turn a trace-hit collideable back into the canonical prop index.
		std::unordered_map<ICollideable *, int> g_collToIndex;
		bool g_collMapBuilt = false;

		// World-space collision triangles per prop idx (9 floats per tri), built lazily.
		std::unordered_map<int, std::vector<float>> g_meshCache;

		// World + static props only.
		// Under TRACE_EVERYTHING props always hit without going through ShouldHitEntity, so returning false there drops dynamic ents.
		class WorldPropsFilter : public ITraceFilter
		{
		public:
			bool ShouldHitEntity(IHandleEntity *, int) override
			{
				return false;
			}

			TraceType_t GetTraceType() const override
			{
				return TRACE_EVERYTHING;
			}
		};

		// World, static props, and brush-model entities (func_*). Studio-model entities (players, prop_*) are rejected.
		class BrushEntityFilter : public ITraceFilter
		{
		public:
			bool ShouldHitEntity(IHandleEntity *ent, int) override
			{
				// Static props normally skip the filter. Guarded anyway: they are not IServerUnknown.
				if (EngineIfaces::StaticPropMgr() && EngineIfaces::StaticPropMgr()->IsStaticProp(ent))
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

		vcollide_t *GetPropVCollide(int propIdx)
		{
			char name[256];
			if (BSPLumps::StaticPropModelName(propIdx, name, sizeof(name)) <= 0)
			{
				return nullptr;
			}
			auto it = g_vcollideCache.find(name);
			if (it != g_vcollideCache.end())
			{
				return it->second;
			}
			vcollide_t *vc = nullptr;
			const model_t *m = EngineIfaces::FindOrLoadModel(name);
			if (m == nullptr)
			{
				g_vcollideCache[name] = nullptr;
				return nullptr;
			}
			vc = EngineIfaces::ModelInfo()->GetVCollide(m);
			// solidCount is a 15-bit field, reject absurd values / null array so a bogus vcollide can't drive the trace loop off into garbage.
			// The engine traces the first solid only: without it there's no collision model.
			if (vc && (vc->solidCount == 0 || vc->solidCount > 64 || !vc->solids || !vc->solids[0]))
			{
				vc = nullptr;
			}
			g_vcollideCache[name] = vc;
			return vc;
		}

	} // namespace

	bool Init(IGameConfig *gc, char *err, size_t errLen)
	{
		return GameDataKeys::Read(gc,
								  {{"surfacedata_maxspeedfactor", &OFF_SD_MAXSPEED},
								   {"surfacedata_jumpfactor", &OFF_SD_JUMP},
								   {"surfacedata_material", &OFF_SD_MATERIAL},
								   {"surfacedata_climbable", &OFF_SD_CLIMBABLE}},
								  true, err, errLen);
	}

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
		g_vcollideCache.clear();
		g_rtPropCount = -1;
		g_collToIndex.clear();
		g_collMapBuilt = false;
		g_meshCache.clear();
	}

	bool SurfacePropsReady()
	{
		return EngineIfaces::SurfaceProps() != nullptr;
	}

	int SurfacePropCount()
	{
		IPhysicsSurfaceProps *sp = EngineIfaces::SurfaceProps();
		return sp ? sp->SurfacePropCount() : 0;
	}

	int SurfacePropName(int idx, char *buf, int maxlen)
	{
		if (!buf || maxlen <= 0)
		{
			return 0;
		}
		buf[0] = '\0';
		IPhysicsSurfaceProps *sp = EngineIfaces::SurfaceProps();
		if (!sp || idx < 0 || idx >= sp->SurfacePropCount())
		{
			return 0;
		}
		const char *name = sp->GetPropName(idx);
		if (!name)
		{
			return 0;
		}
		return BSPUtil::CopyString(buf, maxlen, name);
	}

	int SurfacePropIndex(const char *name)
	{
		IPhysicsSurfaceProps *sp = EngineIfaces::SurfaceProps();
		if (!sp || !name)
		{
			return -1;
		}
		return sp->GetSurfaceIndex(name);
	}

	bool SurfacePropData(int idx, float &friction, float &elasticity, float &density, float &thickness, float &dampening, float &maxSpeedFactor,
						 float &jumpFactor, int &material, bool &climbable)
	{
		friction = elasticity = density = thickness = dampening = 0.0f;
		maxSpeedFactor = jumpFactor = 0.0f;
		material = -1;
		climbable = false;
		IPhysicsSurfaceProps *sp = EngineIfaces::SurfaceProps();
		if (!sp || idx < 0 || idx >= sp->SurfacePropCount() || OFF_SD_MAXSPEED < 0 || OFF_SD_JUMP < 0 || OFF_SD_MATERIAL < 0 || OFF_SD_CLIMBABLE < 0)
		{
			return false;
		}
		surfacedata_t *d = sp->GetSurfaceData(idx);
		if (!d)
		{
			return false;
		}
		friction = d->physics.friction;
		elasticity = d->physics.elasticity;
		density = d->physics.density;
		thickness = d->physics.thickness;
		dampening = d->physics.dampening;
		// game.* via RE'd offsets, not the SDK struct (which mislocates `game`).
		const uint8_t *p = reinterpret_cast<const uint8_t *>(d);
		maxSpeedFactor = BSPUtil::ReadF32(p, OFF_SD_MAXSPEED);
		jumpFactor = BSPUtil::ReadF32(p, OFF_SD_JUMP);
		material = (int)BSPUtil::ReadU16(p, OFF_SD_MATERIAL);
		climbable = BSPUtil::ReadU8(p, OFF_SD_CLIMBABLE) != 0;
		return true;
	}

	const void *SurfacePropAddress(int idx)
	{
		IPhysicsSurfaceProps *sp = EngineIfaces::SurfaceProps();
		if (!sp || idx < 0 || idx >= sp->SurfacePropCount())
		{
			return nullptr;
		}
		return sp->GetSurfaceData(idx);
	}

	namespace
	{
		// A sweep's outputs before (or without) a hit: the whole move, no plane.
		void SetMiss(const float end[3], float &outFraction, float outEndPos[3], float outNormal[3])
		{
			outFraction = 1.0f;
			outEndPos[0] = end[0];
			outEndPos[1] = end[1];
			outEndPos[2] = end[2];
			outNormal[0] = outNormal[1] = outNormal[2] = 0.0f;
		}

		void InitBoxRay(Ray_t &ray, const float start[3], const float end[3], const float mins[3], const float maxs[3])
		{
			ray.Init(Vector(start[0], start[1], start[2]), Vector(end[0], end[1], end[2]), Vector(mins[0], mins[1], mins[2]),
					 Vector(maxs[0], maxs[1], maxs[2]));
		}

		// The trace hit an entity other than the world or a static prop.
		bool HitsEntity(const CGameTrace &tr)
		{
			IHandleEntity *ent = reinterpret_cast<IHandleEntity *>(tr.m_pEnt);
			return ent && ent->GetRefEHandle().GetEntryIndex() != 0
				   && !(EngineIfaces::StaticPropMgr() && EngineIfaces::StaticPropMgr()->IsStaticProp(ent));
		}

		void SetHit(const CGameTrace &tr, float &outFraction, float outEndPos[3], float outNormal[3])
		{
			outFraction = tr.fraction;
			outEndPos[0] = tr.endpos.x;
			outEndPos[1] = tr.endpos.y;
			outEndPos[2] = tr.endpos.z;
			outNormal[0] = tr.plane.normal.x;
			outNormal[1] = tr.plane.normal.y;
			outNormal[2] = tr.plane.normal.z;
		}
	} // namespace

	int RtTraceHull(const float start[3], const float end[3], const float mins[3], const float maxs[3], float refZ, float &outFraction,
					float outEndPos[3], float outNormal[3], bool &outStartSolid)
	{
		SetMiss(end, outFraction, outEndPos, outNormal);
		outStartSolid = false;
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
			ICollideable *c = props[i];
			if (!c)
			{
				continue;
			}
			CGameTrace tr;
			tr.fraction = 1.0f;
			tr.startsolid = false;
			tr.allsolid = false;
			EngineIfaces::EngineTrace()->ClipRayToCollideable(ray, MASK_PLAYERSOLID, c, &tr);
			if (tr.fraction >= 1.0f && !tr.startsolid)
			{
				continue; // this prop wasn't touched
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
				SetHit(tr, outFraction, outEndPos, outNormal);
				outStartSolid = tr.startsolid;
			}
		}
		return haveHit ? 1 : 0;
	}

	int TraceHull(const float start[3], const float end[3], const float mins[3], const float maxs[3], int mask, bool hitEntities, float &outFraction,
				  float outEndPos[3], float outNormal[3], bool &outStartSolid, bool &outAllSolid, int &outContents, int &outDispFlags,
				  float &outPlaneDist, int &outSurfaceProps, int &outSurfaceFlags, int &outHitType, char *outSurfName, int surfNameLen)
	{
		SetMiss(end, outFraction, outEndPos, outNormal);
		outStartSolid = false;
		outAllSolid = false;
		outContents = 0;
		outDispFlags = 0;
		outPlaneDist = 0.0f;
		outSurfaceProps = 0;
		outSurfaceFlags = 0;
		outHitType = HIT_NONE;
		if (outSurfName && surfNameLen > 0)
		{
			outSurfName[0] = '\0';
		}

		if (!EngineIfaces::EngineTrace())
		{
			return -1;
		}

		Ray_t ray;
		InitBoxRay(ray, start, end, mins, maxs);

		CGameTrace tr;
		tr.fraction = 1.0f;
		tr.startsolid = false;
		tr.allsolid = false;
		if (hitEntities)
		{
			BrushEntityFilter filter;
			EngineIfaces::EngineTrace()->TraceRay(ray, mask, &filter, &tr);
		}
		else
		{
			WorldPropsFilter filter;
			EngineIfaces::EngineTrace()->TraceRay(ray, mask, &filter, &tr);
		}

		SetHit(tr, outFraction, outEndPos, outNormal);
		outPlaneDist = tr.plane.dist;
		outStartSolid = tr.startsolid;
		outAllSolid = tr.allsolid;
		outContents = tr.contents;
		outDispFlags = tr.dispFlags;
		outSurfaceProps = tr.surface.surfaceProps;
		outSurfaceFlags = tr.surface.flags;

		bool hit = (tr.fraction < 1.0f) || tr.startsolid || tr.allsolid;
		if (hit)
		{
			if (tr.dispFlags != 0)
			{
				outHitType = HIT_DISP;
			}
			// Every vphysics hit names its surface "**studio**", a vphysics brush entity's too: by the entity hit,
			// which for a static prop is the world (entity 0).
			else if (tr.surface.name && std::strcmp(tr.surface.name, "**studio**") == 0 && !HitsEntity(tr))
			{
				outHitType = HIT_PROP;
			}
			else
			{
				outHitType = HIT_BRUSH;
			}
		}

		if (outSurfName && surfNameLen > 0)
		{
			BSPUtil::CopyString(outSurfName, surfNameLen, tr.surface.name ? tr.surface.name : "");
		}

		return hit ? 1 : 0;
	}

	int StaticPropTraceHull(int propIdx, const float start[3], const float end[3], const float mins[3], const float maxs[3], float &outFraction,
							float outEndPos[3], float outNormal[3], bool &outStartSolid)
	{
		SetMiss(end, outFraction, outEndPos, outNormal);
		outStartSolid = false;

		// The engine scales the vcollide (CM_VCollideForModel): clip the runtime prop.
		if (BSPLumps::StaticPropScale(propIdx) != 1.0f)
		{
			ICollideable *c = RuntimePropOf(propIdx);
			if (!c)
			{
				return -1;
			}
			Ray_t ray;
			InitBoxRay(ray, start, end, mins, maxs);
			CGameTrace tr;
			tr.fraction = 1.0f;
			tr.startsolid = false;
			tr.allsolid = false;
			EngineIfaces::EngineTrace()->ClipRayToCollideable(ray, MASK_PLAYERSOLID, c, &tr);
			outStartSolid = tr.startsolid;
			if (tr.fraction >= 1.0f && !tr.startsolid)
			{
				return 0;
			}
			SetHit(tr, outFraction, outEndPos, outNormal);
			return 1;
		}

		if (!Ready())
		{
			return -1;
		}
		vcollide_t *vc = GetPropVCollide(propIdx);
		if (!vc)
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
		tr.fraction = 1.0f;
		tr.startsolid = false;
		tr.allsolid = false;
		EngineIfaces::PhysCollision()->TraceBox(vstart, vend, vmins, vmaxs, vc->solids[0], vorg, vang, &tr);
		outStartSolid = tr.startsolid;
		if (tr.fraction >= 1.0f && !tr.startsolid)
		{
			return 0;
		}
		SetHit(tr, outFraction, outEndPos, outNormal);
		return 1;
	}

	// Runtime (post-combine) static props, via IStaticPropMgr + ICollideable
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

		// Trace world + static props to find where (and whether) a prop is hit.
		WorldPropsFilter filter;
		CGameTrace tr;
		tr.fraction = 1.0f;
		EngineIfaces::EngineTrace()->TraceRay(ray, MASK_SOLID, &filter, &tr);
		if (!(tr.fraction < 1.0f && tr.surface.name && std::strcmp(tr.surface.name, "**studio**") == 0))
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
			ICollideable *c = cands[i];
			if (!c)
			{
				continue;
			}
			CGameTrace ct;
			ct.fraction = 1.0f;
			EngineIfaces::EngineTrace()->ClipRayToCollideable(ray, MASK_SOLID, c, &ct);
			if ((ct.fraction < 1.0f || ct.startsolid) && ct.fraction < bestFrac)
			{
				bestFrac = ct.fraction;
				best = c;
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

	// Collision mesh (world-space triangles), via CreateDebugMesh

	namespace
	{
		void AppendTri(std::vector<float> &out, const Vector &a, const Vector &b, const Vector &c)
		{
			out.push_back(a.x);
			out.push_back(a.y);
			out.push_back(a.z);
			out.push_back(b.x);
			out.push_back(b.y);
			out.push_back(b.z);
			out.push_back(c.x);
			out.push_back(c.y);
			out.push_back(c.z);
		}
	} // namespace

	void CollisionMesh(ICollideable *c, std::vector<float> &mesh)
	{
		mesh.clear();
		SolidType_t solid = c->GetSolid();
		if (solid == SOLID_NONE)
		{
			return; // nothing collides with it
		}
		const matrix3x4_t &xform = c->CollisionToWorldTransform();
		const Vector &mn = c->OBBMins();
		const Vector &mx = c->OBBMaxs();
		Vector w[8];
		if (solid == SOLID_BBOX)
		{
			// An axis-aligned box at the origin, whatever the angles.
			const Vector &o = c->GetCollisionOrigin();
			for (int i = 0; i < 8; ++i)
			{
				w[i].Init(o.x + ((i & 1) ? mx.x : mn.x), o.y + ((i & 2) ? mx.y : mn.y), o.z + ((i & 4) ? mx.z : mn.z));
			}
		}
		else if (solid == SOLID_VPHYSICS || solid == SOLID_BSP)
		{
			// SOLID_OBB and SOLID_OBB_YAW are their OBB, whatever model they have.
			const model_t *model = c->GetCollisionModel();
			vcollide_t *vc = (model && EngineIfaces::ModelInfo()) ? EngineIfaces::ModelInfo()->GetVCollide(model) : nullptr;
			// Without its scale the mesh would be wrong for a scaled prop: none, as for no vcollide.
			float scale = vc ? EngineIfaces::CollisionScale(c) : NAN;
			if (vc && vc->solidCount > 0 && vc->solids && vc->solids[0] && EngineIfaces::PhysCollision() && !std::isnan(scale))
			{
				// The engine traces the first solid only; a scale of 0 or less means unscaled.
				if (scale <= 0.0f)
				{
					scale = 1.0f;
				}
				Vector *verts = nullptr;
				int n = EngineIfaces::PhysCollision()->CreateDebugMesh(vc->solids[0], &verts);
				for (int i = 0; verts && i + 2 < n; i += 3)
				{
					Vector a, b, cc;
					VectorTransform(verts[i] * scale, xform, a);
					VectorTransform(verts[i + 1] * scale, xform, b);
					VectorTransform(verts[i + 2] * scale, xform, cc);
					AppendTri(mesh, a, b, cc);
				}
				if (verts)
				{
					EngineIfaces::PhysCollision()->DestroyDebugMesh(n, verts);
				}
			}
			return;
		}
		else
		{
			for (int i = 0; i < 8; ++i)
			{
				Vector l((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z);
				VectorTransform(l, xform, w[i]);
			}
		}
		// Corner i has bit 0 = max x, bit 1 = max y, bit 2 = max z; wound outward.
		static const int f[12][3] = {{0, 3, 1}, {0, 2, 3}, {4, 5, 7}, {4, 7, 6}, {0, 1, 5}, {0, 5, 4},
									 {1, 3, 7}, {1, 7, 5}, {3, 2, 6}, {3, 6, 7}, {2, 0, 4}, {2, 4, 6}};
		for (int i = 0; i < 12; ++i)
		{
			AppendTri(mesh, w[f[i][0]], w[f[i][1]], w[f[i][2]]);
		}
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
			CollisionMesh(c, stored);
			return &stored;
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
		if (triIdx < 0 || (size_t)(triIdx + 1) * 9 > m->size())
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
		const BSPUtil::Vec3 pv = {pos[0], pos[1], pos[2]};
		Vector bmin(pos[0] - maxDist, pos[1] - maxDist, pos[2] - maxDist);
		Vector bmax(pos[0] + maxDist, pos[1] + maxDist, pos[2] + maxDist);
		CUtlVector<ICollideable *> cands;
		EngineIfaces::StaticPropMgr()->GetAllStaticPropsInAABB(bmin, bmax, &cands);
		if (cands.Count() == 0)
		{
			return -1.0f;
		}
		EnsureCollMap();

		float bestSq = maxDist * maxDist;
		const float *best = nullptr; // into g_meshCache, whose entries stay put as later props are added
		for (int ci = 0; ci < cands.Count(); ++ci)
		{
			auto it = g_collToIndex.find(cands[ci]);
			if (it == g_collToIndex.end())
			{
				continue;
			}
			const std::vector<float> *m = GetPropMesh(it->second);
			if (!m)
			{
				continue;
			}
			size_t triN = m->size() / 9;
			for (size_t t = 0; t < triN; ++t)
			{
				const float *q = &(*m)[t * 9];
				float d2 = BSPUtil::DistSqToTri(pv, {q[0], q[1], q[2]}, {q[3], q[4], q[5]}, {q[6], q[7], q[8]});
				if (d2 < bestSq)
				{
					bestSq = d2;
					best = q;
					outPropIdx = it->second;
				}
			}
		}
		if (!best)
		{
			return -1.0f;
		}
		for (int k = 0; k < 3; ++k)
		{
			v0[k] = best[k];
			v1[k] = best[3 + k];
			v2[k] = best[6 + k];
		}
		BSPUtil::Vec3 n = BSPUtil::TriNormal({v0[0], v0[1], v0[2]}, {v1[0], v1[1], v1[2]}, {v2[0], v2[1], v2[2]});
		outNormal[0] = n.x;
		outNormal[1] = n.y;
		outNormal[2] = n.z;
		return std::sqrt(bestSq);
	}

} // namespace BSPProps
