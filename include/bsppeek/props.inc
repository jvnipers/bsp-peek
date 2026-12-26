#if !defined _bsppeek_included
    #include <bsppeek>
#endif
#if defined _bsppeek_props_included
    #endinput
#endif
#define _bsppeek_props_included

// Runtime static props, world hull traces and surface properties.

// Runtime (post-combine) static props via IStaticPropMgr, the actual props the engine collides
// (the sprp-lump accessors in bsppeek/lumps.inc are pre-combine).
// propIdx here is the static-prop-manager index (as BSP_RtStaticPropAtRay returns).
native int   BSP_RtStaticPropCount();
native bool  BSP_RtStaticPropBounds(int propIdx, float mins[3], float maxs[3]);    // world AABB
native bool  BSP_RtStaticPropOrigin(int propIdx, float origin[3]);
native bool  BSP_RtStaticPropAngles(int propIdx, float angles[3]);
native int   BSP_RtStaticPropSolid(int propIdx);         // SOLID_*
native int   BSP_RtStaticPropSolidFlags(int propIdx);    // FSOLID_* bitmask
native int   BSP_RtStaticPropModelName(int propIdx, char[] buf, int maxlen);
// Static-prop index hit by a ray from start to end (identifies the prop under an aim).
// -1 if the ray hits a brush / nothing.
native int   BSP_RtStaticPropAtRay(const float start[3], const float end[3]);

// Runtime prop collision mesh, world-space triangles, as the engine traces the prop:
// the first solid of its collision model at its collision scale (CreateDebugMesh, transformed to world);
// a SOLID_BBOX prop's unrotated box; none for a non-solid prop or a vphysics one without a collision model; else 12 OBB tris.
// Built + cached per prop on first access, works on prop-combine maps.
native int   BSP_RtStaticPropTriCount(int propIdx);
native bool  BSP_RtStaticPropTri(int propIdx, int triIdx, float v0[3], float v1[3], float v2[3]);
// Nearest collision triangle of a runtime static prop to pos, within maxDist (<= 0: no limit), as BSP_DispNearestTri for displacements.
// Returns the distance (-1.0 if none), and fills its prop (-1 if none),
// the normal of v0, v1, v2 by their winding (may face into the prop), and the 3 world-space verts.
native float BSP_RtStaticPropNearestTri(const float pos[3], float maxDist = 0.0, int &propIdx = 0, float normal[3] = NULL_VECTOR,
                                        float v0[3] = NULL_VECTOR, float v1[3] = NULL_VECTOR, float v2[3] = NULL_VECTOR);

// Sweep an AABB [mins,maxs] from start to end, as a player (BSPP_MASK_PLAYERSOLID),
// against sprp-lump static prop propIdx (as BSP_StaticPropOrigin, not the runtime index; at its origin/angles) via VPhysics,
// isolated to this prop by its model's vcollide.
// Fills fraction (1.0 = no hit), endpos, normal, startSolid.
// Returns: -1 = unavailable (interfaces unresolved or no collision model), 0 = no hit (or not solid), 1 = hit (or startSolid).
// By-name resolution, does NOT work for prop-combine (autocombine) models.
// A scaled prop (lump v11) or a SOLID_BBOX one is clipped through the engine's own runtime prop at its place with its model instead
// (needs the BSP_RtStaticPropTraceHull interfaces; -1 when prop combine merged it).
// Prefer BSP_RtStaticPropTraceHull, which uses the runtime props.
native int   BSP_StaticPropTraceHull(int propIdx, const float start[3], const float end[3],
                                     const float mins[3], const float maxs[3],
                                     float &fraction, float endpos[3], float normal[3],
                                     bool &startSolid);

// Sweep an AABB [mins,maxs] from start to end, as a player (BSPP_MASK_PLAYERSOLID), against the runtime static props in the swept volume
// (IEngineTrace::ClipRayToCollideable).
// Works on prop-combine maps.
// Each prop is clipped independently, so the box can contact several: the contact whose hull top (endpos.z + maxs.z) is nearest refZ wins.
// Fills fraction (1.0 = no hit), endpos, normal, startSolid. Returns: -1 = unavailable, 0 = no hit, 1 = hit (or startSolid).
native int   BSP_RtStaticPropTraceHull(const float start[3], const float end[3],
                                       const float mins[3], const float maxs[3], float refZ,
                                       float &fraction, float endpos[3], float normal[3],
                                       bool &startSolid);

// BSP_TraceHull's hitType.
#define BSPP_HIT_NONE  0
#define BSPP_HIT_BRUSH 1    // world or brush entity brush
#define BSPP_HIT_DISP  2
#define BSPP_HIT_PROP  3    // static prop (a vphysics brush entity is BSPP_HIT_BRUSH)

// Unified world hull trace.
// Sweeps an AABB [mins,maxs] against the WHOLE collision world via IEngineTrace::TraceRay (the player's collision path).
// World brushes, displacements, and static props always participate.
// Brush-model entities (func_*) participate only when hitEntities is true.
// Studio-model entities (players, NPCs, prop_*) are never hit.
//   mask         contents mask (e.g. BSPP_MASK_PLAYERSOLID)
//   fraction     1.0 = no contact, else fraction of the sweep completed
//   endpos       the hull's origin (as `start`) at the contact (or `end` if no hit)
//   normal       impact plane normal
//   startSolid   hull began inside solid
//   allSolid     entire sweep was inside solid (plane/normal not meaningful)
//   contents     CONTENTS_* on the far side of the surface hit
//   dispFlags    DISPSURF_FLAG_* (non-zero => hit a displacement surface)
//   planeDist    the engine's plane distance: normal.pos == planeDist on the surface for world brushes only;
//                a brush entity's is in its model space, an axial displacement face's has the wrong sign on a negative axis,
//                a static prop's plane passes through the hull's endpos
//   surfacePropIdx surfaceprop index of the hit surface (feed BSP_SurfaceProp*)
//   surfaceFlags SURF_* flags of the hit surface
//   hitType      BSPP_HIT_*
//   surfaceName  impact material name ("**studio**" props, "**displacement**" disps)
// Returns: -1 = unavailable (engine trace not resolved), 0 = no hit, 1 = hit (or startSolid).
native int     BSP_TraceHull(const float start[3], const float end[3],
                             const float mins[3], const float maxs[3], int mask,
                             bool   hitEntities,
                             float &fraction, float endpos[3], float normal[3],
                             bool &startSolid,
                             bool &allSolid = false, int &contents = 0,
                             int &dispFlags = 0, float &planeDist = 0.0,
                             int &surfacePropIdx = 0, int &surfaceFlags = 0,
                             int &hitType = 0, char[] surfaceName = "", int nameMaxlen = 0);

// Surface physics properties (friction / surfaceprop).
// Resolved from the live IPhysicsSurfaceProps singleton in loaded vphysics.
// surfacePropIdx is a PHYSICS surfaceprop-database index (as BSP_TraceHull's surfacePropIdx, BSP_DispSurfaceProps give).
// NOT a texdata index (BSP_BrushSideTexData / BSP_BoxBrushTexData / BSP_TexDataMaterialName differ).

// True once the IPhysicsSurfaceProps interface resolved (vphysics mapped).
native bool    BSP_SurfacePropsReady();
// Number of entries in the surfaceprop database.
native int     BSP_SurfacePropCount();
// Name of a surfaceprop (e.g. "concrete", "ice", "metal"). Returns its length.
native int     BSP_SurfacePropName(int surfacePropIdx, char[] buf, int maxlen);
// Database index for a surfaceprop name (e.g. "ice"). -1 if unavailable / unknown.
native int     BSP_SurfacePropIndex(const char[] name);
// Physics + movement params of a surfaceprop:
//   friction       Coulomb friction coefficient (the headline movement value)
//   elasticity     collision restitution
//   density        kg/m^3
//   thickness      sheet-material thickness (inches, 0 = solid)
//   dampening      velocity dampening
//   maxSpeedFactor player max-speed multiplier on this surface (1.0 = normal)
//   jumpFactor     player jump-height multiplier on this surface (1.0 = normal)
//   material       material code (surfacegameprops_t.material)
//   climbable      true if the surface is flagged as a ladder surface
native bool    BSP_SurfacePropData(int surfacePropIdx, float &friction, float &elasticity,
                                   float &density, float &thickness,
                                   float &dampening, float &maxSpeedFactor,
                                   float &jumpFactor, int &material,
                                   bool &climbable);
// Address of the live surfacedata_t of a surfaceprop, what a player's m_pSurfaceData points to.
// Address_Null if unavailable / invalid.
native Address BSP_SurfacePropAddress(int surfacePropIdx);
