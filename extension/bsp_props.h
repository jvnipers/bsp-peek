#ifndef _INCLUDE_BSPPEEK_BSP_PROPS_H_
#define _INCLUDE_BSPPEEK_BSP_PROPS_H_

#include <vector>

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

	// A miss: fraction 1, endpos the move's end, no plane.
	struct HullHit
	{
		float fraction;
		float endpos[3];
		float normal[3];
		bool startSolid;
	};

	struct WorldHit : HullHit
	{
		bool allSolid;
		int contents, dispFlags;
		float planeDist;
		int surfaceProps, surfaceFlags;
		int hitType;             // HIT_*
		const char *surfaceName; // the engine's: "**studio**" for props, "**displacement**" for disps, "" without one
	};

	// modelinfo + physcollision resolved.
	bool Ready();
	// enginetrace + staticpropmgr resolved.
	bool SweepReady();
	// Drops the per-map caches (engine reloads collide on map change).
	void Clear();

	// Sweep an AABB [mins,maxs] from start to end against static prop `propIdx` (sprp index), at the prop's origin/angles.
	//   return: -1 = unavailable (no interfaces / prop has no collide), 0 = no hit (or not solid), 1 = hit (fraction < 1 or startSolid).
	// NOTE: by-name vcollide path. Does NOT work on prop-combine (autocombine) maps; a scaled or SOLID_BBOX prop clips its RuntimePropOf.
	int StaticPropTraceHull(int propIdx, const float start[3], const float end[3], const float mins[3], const float maxs[3], HullHit &out);

	// Sweep an AABB [mins,maxs] from start to end against the runtime static props in the swept-hull AABB
	// (engine collideables, works on autocombine maps).
	// Each prop is clipped independently, so the box can contact several, the contact whose hull top (endpos.z + maxs.z) is nearest refZ wins.
	//   return: -1 = unavailable (enginetrace/staticpropmgr missing), 0 = no prop hit, 1 = hit.
	int RtTraceHull(const float start[3], const float end[3], const float mins[3], const float maxs[3], float refZ, HullHit &out);

	// Unified world hull trace: sweep an AABB [mins,maxs] from start to end against the WHOLE collision world via IEngineTrace::TraceRay
	// world brushes, displacements, and static props always participate.
	// Brush-model entities (func_*) participate only when hitEntities is true (dynamic point entities are always excluded).
	// The result matches a real player-hull trace for the given contents `mask` (e.g. MASK_PLAYERSOLID).
	//   return: -1 = unavailable (enginetrace not resolved), 0 = no hit, 1 = hit (or startsolid).
	int TraceHull(const float start[3], const float end[3], const float mins[3], const float maxs[3], int mask, bool hitEntities, WorldHit &out);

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
