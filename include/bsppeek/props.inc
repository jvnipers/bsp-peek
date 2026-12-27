#if !defined _bsppeek_included
    #include <bsppeek>
#endif
#if defined _bsppeek_props_included
    #endinput
#endif
#define _bsppeek_props_included

// Static props as the engine collides them, world hull traces and surface properties.

// ---------------------------------------------------------------------------
// Runtime static props
// The engine's props, after prop combine. propIdx is the static prop manager's index, not the lump's (bsppeek/lumps).
// ---------------------------------------------------------------------------

/** Number of runtime props. */
native int BSP_RtStaticPropCount();

/** World bounds of a prop. */
native bool BSP_RtStaticPropBounds(int propIdx, float mins[3], float maxs[3]);

/** World origin of a prop. */
native bool BSP_RtStaticPropOrigin(int propIdx, float origin[3]);

/** Angles of a prop. */
native bool BSP_RtStaticPropAngles(int propIdx, float angles[3]);

/** SOLID_* type of a prop. */
native int BSP_RtStaticPropSolid(int propIdx);

/** FSOLID_* bits of a prop. */
native int BSP_RtStaticPropSolidFlags(int propIdx);

/** Model path of a prop. */
native int BSP_RtStaticPropModelName(int propIdx, char[] buf, int maxlen);

/** Prop a ray from start to end hits. -1 if it hits something else first, or nothing. */
native int BSP_RtStaticPropAtRay(const float start[3], const float end[3]);

// ---------------------------------------------------------------------------
// Runtime prop collision mesh
// The triangles the engine traces a prop with, in world space, built on a prop's first use:
// - vphysics: the first solid of its collision model, at its collision scale. None without a collision model.
// - SOLID_BBOX: its unrotated box.
// - not solid: none.
// - anything else: its rotated box, 12 triangles.
// ---------------------------------------------------------------------------

/** Number of collision triangles of a prop. */
native int BSP_RtStaticPropTriCount(int propIdx);

/** Vertices of a collision triangle, triIdx in [0, BSP_RtStaticPropTriCount(propIdx)). */
native bool BSP_RtStaticPropTri(int propIdx, int triIdx, float v0[3], float v1[3], float v2[3]);

/**
 * Prop collision triangle nearest to a point.
 * For displacements: BSP_DispNearestTri.
 *
 * @param pos        Point to search from.
 * @param maxDist    Search radius, no limit if <= 0.
 * @param propIdx    The triangle's prop, -1 if none.
 * @param normal     Normal by the winding of v0, v1, v2. May face into the prop.
 * @param v0         First vertex, world space.
 * @param v1         Second vertex.
 * @param v2         Third vertex.
 * @return           Distance to the triangle, -1.0 if none.
 */
native float BSP_RtStaticPropNearestTri(const float pos[3], float maxDist = 0.0, int &propIdx = 0, float normal[3] = NULL_VECTOR,
                                        float v0[3] = NULL_VECTOR, float v1[3] = NULL_VECTOR, float v2[3] = NULL_VECTOR);

// ---------------------------------------------------------------------------
// Prop hull traces
// As a player (BSPP_MASK_PLAYERSOLID).
// ---------------------------------------------------------------------------

/**
 * Sweeps a box against the runtime props in its way. Works on prop-combine maps.
 * Each prop is clipped on its own, so the box can touch several: refZ picks one.
 *
 * @param start         Where the sweep starts.
 * @param end           Where it ends.
 * @param mins          Box mins, relative to start.
 * @param maxs          Box maxs, relative to start.
 * @param refZ          The contact whose box top (endpos z + maxs z) is nearest this height wins.
 * @param fraction      Part of the sweep done, 1.0 without a hit.
 * @param endpos        Where the sweep stopped.
 * @param normal        Normal of the plane hit.
 * @param startSolid    Whether the box starts inside a prop.
 * @return              1 on a hit or startSolid, 0 on a miss, -1 if unavailable.
 */
native int BSP_RtStaticPropTraceHull(const float start[3], const float end[3],
                                     const float mins[3], const float maxs[3], float refZ,
                                     float &fraction, float endpos[3], float normal[3],
                                     bool &startSolid);

/**
 * Sweeps a box against one prop of the lump, through its model's collision. Prefer BSP_RtStaticPropTraceHull.
 * The model is found by name, so it doesn't work for prop-combine models.
 * A scaled (lump v11) or SOLID_BBOX prop is traced through the runtime prop at its place with its model.
 *
 * @param propIdx       Prop index in the lump (as BSP_StaticPropOrigin), not the runtime one.
 * @param start         Where the sweep starts.
 * @param end           Where it ends.
 * @param mins          Box mins, relative to start.
 * @param maxs          Box maxs, relative to start.
 * @param fraction      Part of the sweep done, 1.0 without a hit.
 * @param endpos        Where the sweep stopped.
 * @param normal        Normal of the plane hit.
 * @param startSolid    Whether the box starts inside the prop.
 * @return              1 on a hit or startSolid, 0 on a miss or if the prop isn't solid.
 *                      -1 if unavailable: no collision model, unresolved interfaces,
 *                      or a scaled or SOLID_BBOX prop that prop combine merged.
 */
native int BSP_StaticPropTraceHull(int propIdx, const float start[3], const float end[3],
                                   const float mins[3], const float maxs[3],
                                   float &fraction, float endpos[3], float normal[3],
                                   bool &startSolid);

// ---------------------------------------------------------------------------
// World hull trace
// ---------------------------------------------------------------------------

// hitType of BSP_TraceHull.
#define BSPP_HIT_NONE  0
#define BSPP_HIT_BRUSH 1    // the world's or a brush entity's, a vphysics one's too
#define BSPP_HIT_DISP  2
#define BSPP_HIT_PROP  3    // static prop

/**
 * Sweeps a box against the whole world, on the path player collision takes (IEngineTrace::TraceRay).
 * It always hits world brushes, displacements and static props, and never studio model entities (players, NPCs, prop_*).
 *
 * planeDist is the engine's, so normal . point == planeDist holds on the surface of a world brush only:
 * - brush entity: the plane is in its model's space.
 * - displacement: an axial face on a negative axis has the wrong sign.
 * - static prop: the plane passes through endpos.
 *
 * @param start             Where the sweep starts.
 * @param end               Where it ends.
 * @param mins              Box mins, relative to start.
 * @param maxs              Box maxs, relative to start.
 * @param mask              Contents to hit, such as BSPP_MASK_PLAYERSOLID.
 * @param hitEntities       Whether to hit brush entities (func_*) too.
 * @param fraction          Part of the sweep done, 1.0 without a hit.
 * @param endpos            The box's origin where the sweep stopped.
 * @param normal            Normal of the plane hit.
 * @param startSolid        Whether the box starts inside something solid.
 * @param allSolid          Whether the whole sweep is inside something solid. The plane then means nothing.
 * @param contents          CONTENTS_* flags behind the surface hit.
 * @param dispFlags         DISPSURF_FLAG_* bits, nonzero on a displacement.
 * @param planeDist         Distance of the plane hit, see above.
 * @param surfacePropIdx    Surfaceprop index of the surface (see BSP_SurfacePropData).
 * @param surfaceFlags      SURF_* flags of the surface.
 * @param hitType           What was hit, BSPP_HIT_*.
 * @param surfaceName       Material name, "**studio**" for a prop, "**displacement**" for a displacement.
 * @param nameMaxlen        Size of surfaceName.
 * @return                  1 on a hit or startSolid, 0 on a miss, -1 if unavailable.
 */
native int BSP_TraceHull(const float start[3], const float end[3],
                         const float mins[3], const float maxs[3], int mask,
                         bool hitEntities,
                         float &fraction, float endpos[3], float normal[3],
                         bool &startSolid,
                         bool &allSolid = false, int &contents = 0,
                         int &dispFlags = 0, float &planeDist = 0.0,
                         int &surfacePropIdx = 0, int &surfaceFlags = 0,
                         int &hitType = 0, char[] surfaceName = "", int nameMaxlen = 0);

// ---------------------------------------------------------------------------
// Surface properties
// From vphysics' surfaceprop database.
// surfacePropIdx is an index in it, as BSP_TraceHull and BSP_DispSurfaceProps give, not a texdata index.
// ---------------------------------------------------------------------------

/** Whether the surfaceprop database was found. */
native bool BSP_SurfacePropsReady();

/** Number of surfaceprops. */
native int BSP_SurfacePropCount();

/** Name of a surfaceprop, such as "concrete" or "ice". */
native int BSP_SurfacePropName(int surfacePropIdx, char[] buf, int maxlen);

/** Index of a surfaceprop by name. -1 if unknown or unavailable. */
native int BSP_SurfacePropIndex(const char[] name);

/**
 * Reads a surfaceprop's physics and movement values.
 *
 * @param surfacePropIdx    Surfaceprop index.
 * @param friction          Friction coefficient.
 * @param elasticity        How much it bounces.
 * @param density           Density in kg/m^3.
 * @param thickness         Sheet thickness in inches, 0 if solid.
 * @param dampening         Velocity dampening.
 * @param maxSpeedFactor    Player max speed multiplier, 1.0 is normal.
 * @param jumpFactor        Player jump height multiplier, 1.0 is normal.
 * @param material          Material code (surfacegameprops_t).
 * @param climbable         Whether it's a ladder surface.
 * @return                  False if the index is invalid.
 */
native bool BSP_SurfacePropData(int surfacePropIdx, float &friction, float &elasticity,
                                float &density, float &thickness,
                                float &dampening, float &maxSpeedFactor,
                                float &jumpFactor, int &material,
                                bool &climbable);

/** Address of a surfaceprop's surfacedata_t, what a player's m_pSurfaceData points to. Address_Null if unavailable. */
native Address BSP_SurfacePropAddress(int surfacePropIdx);
