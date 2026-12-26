#ifndef _INCLUDE_BSPPEEK_BSP_TRACE_H_
#define _INCLUDE_BSPPEEK_BSP_TRACE_H_

class CGameTrace;
class IHandleEntity;
struct Ray_t;

namespace BSPTrace
{
	// TraceHull's hitType (BSPP_HIT_* in bsppeek/props.inc).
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

	void SetMiss(const float end[3], HullHit &out);
	void SetHit(const CGameTrace &tr, HullHit &out);
	void InitBoxRay(Ray_t &ray, const float start[3], const float end[3], const float mins[3], const float maxs[3]);
	void ClearTrace(CGameTrace &tr);

	// A vphysics model's hit: a static prop's, or a vphysics brush entity's.
	bool HitsStudio(const CGameTrace &tr);
	// The entity hit, nullptr for the world and static props (whose hits name the world).
	IHandleEntity *HitEntity(const CGameTrace &tr);

	// Unified world hull trace: sweep an AABB [mins,maxs] from start to end against the WHOLE collision world via IEngineTrace::TraceRay.
	// World brushes, displacements, and static props always participate.
	// Brush-model entities (func_*) participate only when hitEntities is true (dynamic point entities are always excluded).
	// The result matches a real player-hull trace for the given contents `mask` (e.g. MASK_PLAYERSOLID).
	//   return: -1 = unavailable (enginetrace not resolved), 0 = no hit, 1 = hit (or startsolid).
	int TraceHull(const float start[3], const float end[3], const float mins[3], const float maxs[3], int mask, bool hitEntities, WorldHit &out);

	// Against the world, and static props with props.
	void RayWorld(const Ray_t &ray, int mask, bool props, CGameTrace &tr);
} // namespace BSPTrace

#endif
