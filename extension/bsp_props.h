#ifndef _INCLUDE_BSPPEEK_BSP_PROPS_H_
#define _INCLUDE_BSPPEEK_BSP_PROPS_H_

#include <cstddef>
#include <vector>

namespace SourceMod
{
	class IGameConfig;
}

class ICollideable;

// Static prop collision.
// StaticPropTraceHull: resolves one prop's collision by model name (IVModelInfo -> vcollide_t) and sweeps an AABB against it via IPhysicsCollision.
// Exact, but fails on prop-combine model names.
// RtTraceHull: sweeps an AABB against the runtime props in a volume via IEngineTrace + IStaticPropMgr.
// Works on prop-combine maps.
namespace BSPProps
{
	// Rt*: the static-prop-manager (runtime) index; StaticPropTraceHull and RuntimePropOf: the sprp-lump index.

	// TraceHull's outHitType (BSPP_HIT_* in bsppeek/props.inc).
	enum
	{
		HIT_NONE,
		HIT_BRUSH, // world or brush-entity brush
		HIT_DISP,
		HIT_PROP, // static prop
	};

	// surfacedata_t's game fields (gamedata Keys). False (err filled) without them: SurfacePropData fails then.
	bool Init(SourceMod::IGameConfig *gc, char *err, size_t errLen);
	// modelinfo + physcollision resolved.
	bool Ready();
	// enginetrace + staticpropmgr resolved.
	bool SweepReady();
	// Drops the per-map caches (engine reloads collide on map change).
	void Clear();

	// Sweep an AABB [mins,maxs] from start to end against static prop `propIdx` (sprp index), at the prop's origin/angles.
	// Fills the trace outputs.
	//   return: -1 = unavailable (no interfaces / prop has no collide), 0 = no hit, 1 = hit (fraction < 1 or startSolid).
	// outStartSolid is set when the box began inside the prop's collision.
	// NOTE: by-name vcollide path. Does NOT work on prop-combine (autocombine) maps; a scaled prop clips its RuntimePropOf.
	int StaticPropTraceHull(int propIdx, const float start[3], const float end[3], const float mins[3], const float maxs[3], float &outFraction,
							float outEndPos[3], float outNormal[3], bool &outStartSolid);

	// Sweep an AABB [mins,maxs] from start to end against the runtime static props in the swept-hull AABB
	// (engine collideables, works on autocombine maps).
	// Each prop is clipped independently, so the box can contact several, the contact whose hull top (endpos.z + maxs.z) is nearest refZ wins.
	//   return: -1 = unavailable (enginetrace/staticpropmgr missing), 0 = no prop hit, 1 = hit.
	int RtTraceHull(const float start[3], const float end[3], const float mins[3], const float maxs[3], float refZ, float &outFraction,
					float outEndPos[3], float outNormal[3], bool &outStartSolid);

	// Unified world hull trace: sweep an AABB [mins,maxs] from start to end against the WHOLE collision world via IEngineTrace::TraceRay
	// world brushes, displacements, and static props always participate.
	// Brush-model entities (func_*) participate only when hitEntities is true (dynamic point entities are always excluded).
	// The result matches a real player-hull trace for the given contents `mask` (e.g. MASK_PLAYERSOLID).
	//
	//   outHitType: HIT_*.
	//   outSurfName: impact surface material name ("**studio**" for props, "**displacement**" for disps). May be null to skip.
	//   return: -1 = unavailable (enginetrace not resolved), 0 = no hit, 1 = hit (or startsolid).
	int TraceHull(const float start[3], const float end[3], const float mins[3], const float maxs[3], int mask, bool hitEntities, float &outFraction,
				  float outEndPos[3], float outNormal[3], bool &outStartSolid, bool &outAllSolid, int &outContents, int &outDispFlags,
				  float &outPlaneDist, int &outSurfaceProps, int &outSurfaceFlags, int &outHitType, char *outSurfName, int surfNameLen);

	// Surface physics properties (friction / elasticity / movement modifiers).
	// Resolved from the live IPhysicsSurfaceProps singleton in the already-loaded vphysics module.
	// The index is a PHYSICS surfaceprop-database index, the kind returned by TraceHull's surfaceProps and BSP_DispSurfaceProps.
	// NOT a texdata index (BSP_BoxBrushTexData / BSP_BrushSideTexData are).

	// True once the IPhysicsSurfaceProps interface resolved.
	bool SurfacePropsReady();
	// Number of entries in the surfaceprop database (0 if unavailable).
	int SurfacePropCount();
	// Name of surfaceprop[idx] (e.g. "concrete", "ice", "metal"). Returns length.
	int SurfacePropName(int idx, char *buf, int maxlen);
	// Database index for a surfaceprop name. -1 if unavailable / not found.
	int SurfacePropIndex(const char *name);
	// Full physics + movement params for surfaceprop[idx]. false if unavailable / OOB.
	//   friction/elasticity/density/thickness/dampening: surfacephysicsparams_t.
	//   maxSpeedFactor/jumpFactor: movement modifiers (surf ramps, jump pads).
	//   material: char material code, climbable: ladder-surface flag.
	bool SurfacePropData(int idx, float &friction, float &elasticity, float &density, float &thickness, float &dampening, float &maxSpeedFactor,
						 float &jumpFactor, int &material, bool &climbable);
	// The live surfacedata_t of surfaceprop[idx], as the player's m_pSurfaceData points to it. nullptr if unavailable / OOB.
	const void *SurfacePropAddress(int idx);

	// Runtime (post-combine) static props, via IStaticPropMgr + ICollideable (the BSP_RtStaticProp* natives).
	// These are the actual props the engine collides, indexed by the static-prop-manager index (same index RtAtRay returns).
	// Without the interfaces or for an invalid idx: false, -1 for an enum, 0 for flags, an empty name.
	int RtCount();
	bool RtBounds(int idx, float outMins[3], float outMaxs[3]); // world AABB
	bool RtOrigin(int idx, float out[3]);
	bool RtAngles(int idx, float out[3]);
	int RtSolid(int idx);                            // SolidType_t
	int RtSolidFlags(int idx);                       // FSOLID_* bitmask
	int RtModelName(int idx, char *buf, int maxlen); // returns length
	// Static-prop index hit by a ray from start to end, or -1 if the ray hits a brush / nothing. Identifies the prop under an aim.
	int RtAtRay(const float start[3], const float end[3]);

	// World-space collision triangles of c (9 floats each) as the engine traces it: nothing for SOLID_NONE;
	// for SOLID_VPHYSICS and SOLID_BSP its vcollide's first solid at the collision scale (nothing without one or the scale's offset);
	// a SOLID_BBOX's unrotated box; else (SOLID_OBB, SOLID_OBB_YAW) its OBB.
	void CollisionMesh(ICollideable *c, std::vector<float> &out);
	ICollideable *RtProp(int idx);
	// The runtime prop standing where sprp-lump prop lumpIdx stands, with its model; nullptr when combined away or unavailable.
	ICollideable *RuntimePropOf(int lumpIdx);

	// Runtime prop collision mesh, CollisionMesh's triangles, built on first access and cached.
	int RtTriCount(int idx);
	bool RtTri(int idx, int triIdx, float v0[3], float v1[3], float v2[3]);
	// Nearest collision triangle to pos across the props within maxDist.
	// Returns the distance (-1 if none), sets outPropIdx + the tri's plane normal + 3 world verts (-1 and zeros without one).
	float RtNearestTri(const float pos[3], float maxDist, int &outPropIdx, float outNormal[3], float v0[3], float v1[3], float v2[3]);

} // namespace BSPProps

#endif
