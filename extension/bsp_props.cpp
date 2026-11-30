#include "bsp_props.h"
#include "bsp_lumps.h"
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
#include "iserverunknown.h"
#include "tier1/utlvector.h"
#include "vcollide.h"
#include "vphysics_interface.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace BSPProps
{
	namespace
	{
		// hl2sdk-csgo's IVModelInfo is off from CS:GO 740's (a method missing after GetAnimBlock; on Linux the float GetVCollide
		// overloads sit near the end): GetModelType is wrong on Linux, FindOrLoadModel on both.
		bool IsBrushModel(const model_t *m)
		{
			const char *name = m ? EngineIfaces::ModelInfo()->GetModelName(m) : nullptr;
			return name && name[0] == '*';
		}

		// Byte offsets of surfacedata_t::game.* in the live struct.
		// The hl2sdk-csgo header mislocates `game` (CSGO's audio block is larger and surfacegameprops_t has two extra floats before `material`),
		// so the SDK struct reads maxSpeedFactor/jumpFactor as 0.
		// The physics block at +0x00 is correct. Overridable via gamedata (decimal).
		int OFF_SD_MAXSPEED = 0x50;
		int OFF_SD_JUMP = 0x54;
		int OFF_SD_MATERIAL = 0x60;
		int OFF_SD_CLIMBABLE = 0x62;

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
				if (!EngineIfaces::ModelInfo())
				{
					return false;
				}
				ICollideable *c = static_cast<IServerUnknown *>(ent)->GetCollideable();
				return c && IsBrushModel(c->GetCollisionModel());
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
			if (vc && (vc->solidCount == 0 || vc->solidCount > 64 || !vc->solids))
			{
				vc = nullptr;
			}
			g_vcollideCache[name] = vc;
			return vc;
		}

	} // namespace

	bool Init(IGameConfig *gc, char *err, size_t errLen)
	{
		// surfacedata_t::game.* offsets (see decl). Decimal in gamedata.
		OFF_SD_MAXSPEED = BSPUtil::GetKeyInt(gc, "surfacedata_maxspeedfactor", 0x50);
		OFF_SD_JUMP = BSPUtil::GetKeyInt(gc, "surfacedata_jumpfactor", 0x54);
		OFF_SD_MATERIAL = BSPUtil::GetKeyInt(gc, "surfacedata_material", 0x60);
		OFF_SD_CLIMBABLE = BSPUtil::GetKeyInt(gc, "surfacedata_climbable", 0x62);

		// Runtime prop-hull path (enginetrace + staticpropmgr) handles autocombine maps.
		// Vcollide path (modelinfo + physcollision) is the by-name fallback. Succeed if either pair resolved.
		if (!SweepReady() && !Ready())
		{
			std::snprintf(err, errLen,
						  "no interfaces resolved (modelinfo=%d physcollision=%d "
						  "enginetrace=%d staticpropmgr=%d)",
						  EngineIfaces::ModelInfo() != nullptr, EngineIfaces::PhysCollision() != nullptr, EngineIfaces::EngineTrace() != nullptr,
						  EngineIfaces::StaticPropMgr() != nullptr);
			return false;
		}
		return true;
	}

	bool Ready()
	{
		return EngineIfaces::ModelInfo() && EngineIfaces::PhysCollision();
	}

	bool SweepReady()
	{
		return EngineIfaces::EngineTrace() && EngineIfaces::StaticPropMgr();
	}

	int Debug(char *buf, size_t buflen)
	{
		if (!buf || buflen == 0)
		{
			return 0;
		}
		// One deref each: a valid interface ptr -> vtable ptr. Garbage here = bad sig.
		uintptr_t mi = reinterpret_cast<uintptr_t>(EngineIfaces::ModelInfo());
		uintptr_t pc = reinterpret_cast<uintptr_t>(EngineIfaces::PhysCollision());
		uintptr_t et = reinterpret_cast<uintptr_t>(EngineIfaces::EngineTrace());
		uintptr_t sp = reinterpret_cast<uintptr_t>(EngineIfaces::StaticPropMgr());
		uintptr_t etVt = et ? *reinterpret_cast<uintptr_t *>(et) : 0;
		uintptr_t spVt = sp ? *reinterpret_cast<uintptr_t *>(sp) : 0;
		uintptr_t pp = reinterpret_cast<uintptr_t>(EngineIfaces::SurfaceProps());
		return std::snprintf(buf, buflen,
							 "modelinfo=0x%zx physcollision=0x%zx | enginetrace=0x%zx vtbl=0x%zx | "
							 "staticpropmgr=0x%zx vtbl=0x%zx | physprops=0x%zx surfaces=%d | props=%d",
							 (size_t)mi, (size_t)pc, (size_t)et, (size_t)etVt, (size_t)sp, (size_t)spVt, (size_t)pp,
							 EngineIfaces::SurfaceProps() ? EngineIfaces::SurfaceProps()->SurfacePropCount() : 0, BSPLumps::StaticPropCount());
	}

	void OnMapClear()
	{
		g_vcollideCache.clear();
		g_rtPropCount = -1;
		g_collToIndex.clear();
		g_collMapBuilt = false;
		g_meshCache.clear();
	}

	void Shutdown()
	{
		g_vcollideCache.clear();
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
		material = 0;
		climbable = false;
		IPhysicsSurfaceProps *sp = EngineIfaces::SurfaceProps();
		if (!sp || idx < 0 || idx >= sp->SurfacePropCount())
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

	int SurfacePropDump(int idx, char *buf, size_t buflen)
	{
		if (!buf || buflen == 0)
		{
			return 0;
		}
		buf[0] = '\0';
		IPhysicsSurfaceProps *sp = EngineIfaces::SurfaceProps();
		if (!sp || idx < 0 || idx >= sp->SurfacePropCount())
		{
			return 0;
		}
		surfacedata_t *d = sp->GetSurfaceData(idx);
		if (!d)
		{
			return 0;
		}
		const uint8_t *p = reinterpret_cast<const uint8_t *>(d);
		const char *name = sp->GetPropName(idx);
		// 0xC0 bytes covers physics+audio+sounds+game+soundhandles on any layout.
		int off = std::snprintf(buf, buflen, "surfacedata_t[%d] '%s' (friction=+0):\n", idx, name ? name : "?");
		for (int o = 0; o + 4 <= 0xC0 && off < (int)buflen - 1; o += 4)
		{
			uint32_t u;
			float f;
			std::memcpy(&u, p + o, 4);
			std::memcpy(&f, p + o, 4);
			off += std::snprintf(buf + off, buflen - off, "  +0x%02X: %08X  f=%g\n", o, u, f);
		}
		return off;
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

	int HullSweep(const float start[3], const float end[3], const float mins[3], const float maxs[3], float refZ, float &outFraction,
				  float outEndPos[3], float outNormal[3], bool &outStartSolid)
	{
		SetMiss(end, outFraction, outEndPos, outNormal);
		outStartSolid = false;
		if (!SweepReady())
		{
			return -1;
		}

		Vector vstart(start[0], start[1], start[2]);
		Vector vend(end[0], end[1], end[2]);
		Vector vmins(mins[0], mins[1], mins[2]);
		Vector vmaxs(maxs[0], maxs[1], maxs[2]);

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
		ray.Init(vstart, vend, vmins, vmaxs);

		// Each prop is clipped independently, so the box can contact several.
		// Pick the contact whose surface (endpos.z + maxs.z) is NEAREST refZ, not the lowest.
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

	int WorldTraceHull(const float start[3], const float end[3], const float mins[3], const float maxs[3], int mask, bool hitEntities,
					   float &outFraction, float outEndPos[3], float outNormal[3], bool &outStartSolid, bool &outAllSolid, int &outContents,
					   int &outDispFlags, float &outPlaneDist, int &outSurfaceProps, int &outSurfaceFlags, int &outHitType, char *outSurfName,
					   int surfNameLen)
	{
		SetMiss(end, outFraction, outEndPos, outNormal);
		outStartSolid = false;
		outAllSolid = false;
		outContents = 0;
		outDispFlags = 0;
		outPlaneDist = 0.0f;
		outSurfaceProps = 0;
		outSurfaceFlags = 0;
		outHitType = 0;
		if (outSurfName && surfNameLen > 0)
		{
			outSurfName[0] = '\0';
		}

		if (!EngineIfaces::EngineTrace())
		{
			return -1;
		}

		Vector vstart(start[0], start[1], start[2]);
		Vector vend(end[0], end[1], end[2]);
		Vector vmins(mins[0], mins[1], mins[2]);
		Vector vmaxs(maxs[0], maxs[1], maxs[2]);
		Ray_t ray;
		ray.Init(vstart, vend, vmins, vmaxs);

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
				outHitType = 2; // displacement
			}
			else if (tr.surface.name && std::strcmp(tr.surface.name, "**studio**") == 0)
			{
				outHitType = 3; // static prop
			}
			else
			{
				outHitType = 1; // world brush or brush-model entity
			}
		}

		if (outSurfName && surfNameLen > 0)
		{
			BSPUtil::CopyString(outSurfName, surfNameLen, tr.surface.name ? tr.surface.name : "");
		}

		return hit ? 1 : 0;
	}

	int TraceHull(int propIdx, const float start[3], const float end[3], const float mins[3], const float maxs[3], float &outFraction,
				  float outEndPos[3], float outNormal[3], bool &outStartSolid)
	{
		SetMiss(end, outFraction, outEndPos, outNormal);
		outStartSolid = false;

		// The engine scales the vcollide (CM_VCollideForModel): clip the runtime prop, same index as the lump's.
		if (BSPLumps::StaticPropScale(propIdx) != 1.0f)
		{
			ICollideable *c = SweepReady() ? StaticProp(propIdx) : nullptr;
			if (!c)
			{
				return -1;
			}
			Ray_t ray;
			ray.Init(Vector(start[0], start[1], start[2]), Vector(end[0], end[1], end[2]), Vector(mins[0], mins[1], mins[2]),
					 Vector(maxs[0], maxs[1], maxs[2]));
			CGameTrace tr;
			tr.fraction = 1.0f;
			tr.startsolid = false;
			tr.allsolid = false;
			EngineIfaces::EngineTrace()->ClipRayToCollideable(ray, MASK_SOLID, c, &tr);
			outStartSolid = tr.startsolid;
			if (tr.fraction >= 1.0f)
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
		if (!vc || vc->solidCount == 0 || !vc->solids)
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

		// The engine traces the first solid only.
		if (!vc->solids[0])
		{
			return 0;
		}
		CGameTrace tr;
		tr.fraction = 1.0f;
		tr.startsolid = false;
		tr.allsolid = false;
		EngineIfaces::PhysCollision()->TraceBox(vstart, vend, vmins, vmaxs, vc->solids[0], vorg, vang, &tr);
		outStartSolid = tr.startsolid;
		if (tr.fraction >= 1.0f)
		{
			return 0;
		}
		SetHit(tr, outFraction, outEndPos, outNormal);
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

	namespace
	{
		ICollideable *RtProp(int idx)
		{
			if (!EngineIfaces::StaticPropMgr() || idx < 0 || idx >= RtCount())
			{
				return nullptr;
			}
			return EngineIfaces::StaticPropMgr()->GetStaticPropByIndex(idx);
		}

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
		return c ? c->GetSolidFlags() : -1;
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

	int PropAtRay(const float start[3], const float end[3])
	{
		if (!EngineIfaces::EngineTrace() || !EngineIfaces::StaticPropMgr())
		{
			return -1;
		}
		Vector vstart(start[0], start[1], start[2]);
		Vector vend(end[0], end[1], end[2]);
		Ray_t ray;
		ray.Init(vstart, vend);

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
			if (ct.fraction < bestFrac)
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

	int ProbeMesh(int idx, char *buf, size_t buflen)
	{
		if (!buf || buflen == 0)
		{
			return 0;
		}
		buf[0] = '\0';
		ICollideable *c = RtProp(idx);
		if (!c)
		{
			return std::snprintf(buf, buflen, "prop %d: no collideable (rtCount=%d)", idx, RtCount());
		}
		const model_t *m = c->GetCollisionModel();
		int solid = (int)c->GetSolid();
		const char *mdl = (m && EngineIfaces::ModelInfo()) ? EngineIfaces::ModelInfo()->GetModelName(m) : nullptr;
		vcollide_t *vc = (m && EngineIfaces::ModelInfo()) ? EngineIfaces::ModelInfo()->GetVCollide(m) : nullptr;
		int solidCount = vc ? (int)vc->solidCount : -1;
		// Run CreateDebugMesh on the first solid to confirm the full mesh pipeline.
		int vertCount = -1;
		if (vc && vc->solidCount > 0 && vc->solids && vc->solids[0] && EngineIfaces::PhysCollision())
		{
			Vector *verts = nullptr;
			vertCount = EngineIfaces::PhysCollision()->CreateDebugMesh(vc->solids[0], &verts);
			if (verts)
			{
				EngineIfaces::PhysCollision()->DestroyDebugMesh(vertCount, verts);
			}
		}
		return std::snprintf(buf, buflen,
							 "prop %d: model=%p solid=%d vcollide=%p solidCount=%d solid0verts=%d "
							 "tris=%d scale=%g model='%s'",
							 idx, (void *)m, solid, (void *)vc, solidCount, vertCount, vertCount > 0 ? vertCount / 3 : 0,
							 EngineIfaces::CollisionScale(c), mdl ? mdl : "");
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

		void BuildMesh(ICollideable *c, std::vector<float> &mesh)
		{
			mesh.clear();
			const matrix3x4_t &xform = c->CollisionToWorldTransform();
			SolidType_t solid = c->GetSolid();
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
			else
			{
				const model_t *model = c->GetCollisionModel();
				vcollide_t *vc = (model && EngineIfaces::ModelInfo()) ? EngineIfaces::ModelInfo()->GetVCollide(model) : nullptr;
				if (vc && vc->solidCount > 0 && vc->solids && vc->solids[0] && EngineIfaces::PhysCollision())
				{
					// The engine traces the first solid only; a scale of 0 or less means unscaled.
					float scale = EngineIfaces::CollisionScale(c);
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
					return;
				}
				if (solid == SOLID_VPHYSICS)
				{
					return;
				}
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
			BuildMesh(c, stored);
			return &stored;
		}

	} // namespace

	void CollisionMesh(ICollideable *c, std::vector<float> &out)
	{
		BuildMesh(c, out);
	}

	ICollideable *StaticProp(int idx)
	{
		return RtProp(idx);
	}

	int TriCount(int idx)
	{
		const std::vector<float> *m = GetPropMesh(idx);
		return m ? (int)(m->size() / 9) : 0;
	}

	bool Triangle(int idx, int triIdx, float v0[3], float v1[3], float v2[3])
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

	float NearestTri(const float pos[3], float maxDist, int &outPropIdx, float outNormal[3], float v0[3], float v1[3], float v2[3])
	{
		outPropIdx = -1;
		if (!EngineIfaces::StaticPropMgr() || !EngineIfaces::PhysCollision())
		{
			return -1.0f;
		}
		Vector p(pos[0], pos[1], pos[2]);
		const BSPUtil::Vec3 pv = {pos[0], pos[1], pos[2]};
		Vector bmin(p.x - maxDist, p.y - maxDist, p.z - maxDist);
		Vector bmax(p.x + maxDist, p.y + maxDist, p.z + maxDist);
		CUtlVector<ICollideable *> cands;
		EngineIfaces::StaticPropMgr()->GetAllStaticPropsInAABB(bmin, bmax, &cands);
		if (cands.Count() == 0)
		{
			return -1.0f;
		}
		EnsureCollMap();

		float bestSq = maxDist * maxDist;
		bool found = false;
		Vector ba, bb, bc;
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
				Vector a(q[0], q[1], q[2]), b(q[3], q[4], q[5]), c(q[6], q[7], q[8]);
				float d2 = BSPUtil::DistSqToTri(pv, {q[0], q[1], q[2]}, {q[3], q[4], q[5]}, {q[6], q[7], q[8]});
				if (d2 < bestSq)
				{
					bestSq = d2;
					found = true;
					outPropIdx = it->second;
					ba = a;
					bb = b;
					bc = c;
				}
			}
		}
		if (!found)
		{
			return -1.0f;
		}
		v0[0] = ba.x;
		v0[1] = ba.y;
		v0[2] = ba.z;
		v1[0] = bb.x;
		v1[1] = bb.y;
		v1[2] = bb.z;
		v2[0] = bc.x;
		v2[1] = bc.y;
		v2[2] = bc.z;
		Vector n = (bb - ba).Cross(bc - ba);
		float len = n.Length();
		if (len > 1e-6f)
		{
			outNormal[0] = n.x / len;
			outNormal[1] = n.y / len;
			outNormal[2] = n.z / len;
		}
		else
		{
			outNormal[0] = outNormal[1] = outNormal[2] = 0.0f;
		}
		return std::sqrt(bestSq);
	}

} // namespace BSPProps
