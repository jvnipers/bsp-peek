#if !defined _bsppeek_included
    #include <bsppeek>
#endif
#if defined _bsppeek_lumps_included
    #endinput
#endif
#define _bsppeek_lumps_included

// The BSP file's lumps: entities, textures, faces, lights, static prop placements, water.
// Read from disk at map start and kept for the map, so not the engine's live data.

// ---------------------------------------------------------------------------
// File header
// ---------------------------------------------------------------------------

/** BSP format version, 0 if the file didn't load. */
native int BSP_FileVersion();

/** Map revision, 0 if the file didn't load. */
native int BSP_MapRevision();

/**
 * Reads a lump's header entry.
 *
 * @param lumpId     Lump number, 0 to 63.
 * @param fileofs    Offset in the file.
 * @param length     Length in bytes.
 * @param version    Lump version.
 * @return           False if the number is invalid.
 */
native bool BSP_LumpInfo(int lumpId, int &fileofs, int &length, int &version);

/** Whether the map has baked lighting, LDR or HDR. Without any, the engine forces mat_fullbright 1. */
native bool BSP_HasLighting();

// ---------------------------------------------------------------------------
// Entities (LUMP_ENTITIES)
// entIdx is an index in the entity lump, not an edict.
// ---------------------------------------------------------------------------

/** The whole entity lump as text. */
native int BSP_EntityLump(char[] buf, int maxlen);

/** Number of entities. */
native int BSP_EntityCount();

/** An entity's classname. If the key repeats, the first one, as the engine reads it. */
native int BSP_EntityClassname(int entIdx, char[] buf, int maxlen);

/** An entity's "origin" key. False too if it has none. */
native bool BSP_EntityOrigin(int entIdx, float origin[3]);

/**
 * An entity's value for a key.
 * The natives that read a key themselves take the last one if it repeats, as the engine does (BSP_EntityClassname aside).
 *
 * @param entIdx    Entity index.
 * @param key       Key name, case-insensitive.
 * @param buf       Filled with the value.
 * @param maxlen    Size of buf.
 * @param nth       Which one if the key repeats (outputs do), in file order from 0.
 * @return          Length of the value, 0 if missing.
 */
native int BSP_EntityKeyValue(int entIdx, const char[] key, char[] buf, int maxlen, int nth = 0);

/**
 * Submodel of a brush entity (door, func_brush, trigger...): N of its "*N" model key, for the BSP_CModel natives.
 * -1 too without a "model" key or with a studio model.
 */
native int BSP_EntityModelIndex(int entIdx);

/**
 * Next entity with a key set to a value.
 *
 * @param key         Key name.
 * @param value       Value to look for.
 * @param startIdx    First entity index to check. Pass the last result + 1 to go on.
 * @return            Entity index, -1 when none remain.
 */
native int BSP_FindEntityByKeyValue(const char[] key, const char[] value, int startIdx = 0);

/**
 * World bounds of a brush entity (trigger, door, func_brush, func_ladder...), turned by its "angles".
 * Unlike BSP_CModelBounds they aren't padded.
 * False too if the entity has no brush model.
 */
native bool BSP_EntityBrushBounds(int entIdx, float mins[3], float maxs[3]);

/**
 * Velocity a trigger_push gives: its direction times its speed.
 * A missing or 0 speed is 100, as in the engine.
 * False too if the entity isn't a trigger_push.
 */
native bool BSP_TriggerPushVelocity(int entIdx, float vel[3]);

/**
 * Origin of the entity named by an entity's "target" key, such as a trigger_teleport's destination.
 * Names match as in the engine: case-insensitive, with a trailing '*' wildcard.
 * False too without a target or a match.
 */
native bool BSP_EntityTargetOrigin(int entIdx, float origin[3]);

// ---------------------------------------------------------------------------
// Textures (LUMP_TEXINFO, LUMP_TEXDATA)
// ---------------------------------------------------------------------------

/** Number of texinfos. */
native int BSP_TexInfoCount();

/** SURF_* flags of a texinfo. */
native int BSP_TexInfoFlags(int texinfoIdx);

/** Texdata index of a texinfo. */
native int BSP_TexInfoTexData(int texinfoIdx);

/** Number of texdatas. */
native int BSP_TexDataCount();

/** Material name of a texdata, such as "concrete/concrete_01". */
native int BSP_TexDataMaterialName(int texdataIdx, char[] buf, int maxlen);

/** Reflectivity of a texdata. */
native bool BSP_TexDataReflectivity(int texdataIdx, float refl[3]);

// ---------------------------------------------------------------------------
// Cubemaps
// ---------------------------------------------------------------------------

/** Number of env_cubemap placements. */
native int BSP_CubemapCount();

/** World origin of a cubemap. */
native bool BSP_CubemapOrigin(int cubemapIdx, float origin[3]);

/** Raw size of a cubemap: a face is 2^(size - 1) px wide. 0 is the default, which the engine takes as 6 (32 px). */
native int BSP_CubemapSize(int cubemapIdx);

/** Cubemap nearest to a point within maxDist (no limit if <= 0). -1 if none. */
native int BSP_NearestCubemap(const float pos[3], float maxDist = 0.0);

// ---------------------------------------------------------------------------
// Edges and vertices (LUMP_EDGES, LUMP_SURFEDGES, LUMP_VERTEXES)
// ---------------------------------------------------------------------------

/** Number of edges. */
native int BSP_EdgeCount();

/** Vertex indices of an edge. */
native bool BSP_EdgeVertices(int edgeIdx, int &v0, int &v1);

/** Number of surfedges. */
native int BSP_SurfedgeCount();

/**
 * Raw value of a surfedge: an edge index, negative if the edge runs backward (v1 to v0).
 * 0 if invalid. No surfedge uses edge 0, whose sign couldn't be told.
 */
native int BSP_Surfedge(int surfedgeIdx);

/**
 * Vertex a surfedge starts at, its direction taken into account.
 * Use it to go around a face in winding order (or BSP_FaceVertex for the positions):
 *
 *     for (int i = 0; i < BSP_FaceEdgeCount(face); i++)
 *         vertIdx = BSP_SurfedgeVertex(BSP_FaceFirstEdge(face) + i);
 *
 * -1 too on a bad edge reference.
 */
native int BSP_SurfedgeVertex(int surfedgeIdx);

/** Number of vertices. */
native int BSP_VertexCount();

/** World position of a vertex. */
native bool BSP_VertexPos(int vertIdx, float pos[3]);

// ---------------------------------------------------------------------------
// Faces (LUMP_FACES)
// The renderer's split faces. Those split from one editor face share their BSP_FaceOrigFace.
// ---------------------------------------------------------------------------

/** Number of faces. */
native int BSP_FaceCount();

/** Plane index of a face (see BSP_PlaneAt). */
native int BSP_FacePlaneIndex(int faceIdx);

/** First surfedge of a face. */
native int BSP_FaceFirstEdge(int faceIdx);

/** Number of surfedges of a face, which is also its vertex count. */
native int BSP_FaceEdgeCount(int faceIdx);

/** Texinfo index of a face. -1 too for skip and nodraw. */
native int BSP_FaceTexInfo(int faceIdx);

/** Displacement index of a face (the dispIdx of the BSP_Disp natives). -1 too if it isn't a displacement. */
native int BSP_FaceDispInfo(int faceIdx);

/** Area of a face in square units, as stored in the file. */
native float BSP_FaceArea(int faceIdx);

/** Lightstyle indices of a face, 255 for an unused slot. */
native bool BSP_FaceLightStyles(int faceIdx, int styles[4]);

/** Index of the face this one was split from, in LUMP_ORIGINALFACES, which BSP-Peek doesn't read. */
native int BSP_FaceOrigFace(int faceIdx);

/** Byte offset of a face's lightmap in the lighting lump, which BSP-Peek doesn't read. -1 too if it has none. */
native int BSP_FaceLightOfs(int faceIdx);

/** World position of a face's vertex, slot in [0, BSP_FaceEdgeCount(faceIdx)). */
stock bool BSP_FaceVertex(int faceIdx, int slot, float pos[3])
{
    if (slot < 0 || slot >= BSP_FaceEdgeCount(faceIdx))
    {
        pos[0] = pos[1] = pos[2] = 0.0;
        return false;
    }
    return BSP_VertexPos(BSP_SurfedgeVertex(BSP_FaceFirstEdge(faceIdx) + slot), pos);
}

/** Average of a face's vertices. */
native bool BSP_FaceCentroid(int faceIdx, float centroid[3]);

/** Material name of a face. Returns 0 too for a face without texdata (skip, nodraw, tool). */
stock int BSP_FaceMaterialName(int faceIdx, char[] buf, int maxlen)
{
    return BSP_TexDataMaterialName(BSP_TexInfoTexData(BSP_FaceTexInfo(faceIdx)), buf, maxlen);
}

/** Size of the whole leaf face table (LUMP_LEAFFACES). One leaf's faces: BSP_LeafFaces. */
native int BSP_LeafFaceTableCount();

/**
 * Faces of a leaf.
 *
 * @param leafIdx     Leaf index, as from BSP_LeafAtPoint.
 * @param faces       Filled with face indices.
 * @param maxFaces    Size of faces.
 * @return            Number of faces of the leaf, -1 if the index is invalid.
 */
native int BSP_LeafFaces(int leafIdx, int[] faces, int maxFaces);

// ---------------------------------------------------------------------------
// Worldlights
// The LDR ones, HDR if the map has no LDR ones.
// ---------------------------------------------------------------------------

/** Number of worldlights. */
native int BSP_WorldlightCount();

/** Origin of a light. */
native bool BSP_WorldlightOrigin(int lightIdx, float origin[3]);

/** Intensity of a light. */
native bool BSP_WorldlightIntensity(int lightIdx, float intensity[3]);

/** Normal of a light. */
native bool BSP_WorldlightNormal(int lightIdx, float normal[3]);

/** Type of a light: 0 surface, 1 point, 2 spotlight, 3 skylight, 4 quakelight, 5 skyambient. */
native int BSP_WorldlightType(int lightIdx);

/** Style of an animated light. */
native int BSP_WorldlightStyle(int lightIdx);

/** PVS cluster of a light. */
native int BSP_WorldlightCluster(int lightIdx);

/** Shadow cast offset of a light. */
native bool BSP_WorldlightShadowCastOffset(int lightIdx, float offset[3]);

/** Cosine of a spotlight's inner cone angle. */
native float BSP_WorldlightStopDot(int lightIdx);

/** Cosine of a spotlight's outer cone angle. */
native float BSP_WorldlightStopDot2(int lightIdx);

/** Falloff exponent of a spotlight. */
native float BSP_WorldlightExponent(int lightIdx);

/** Largest radius a light reaches, 0 for no limit. */
native float BSP_WorldlightRadius(int lightIdx);

/** Constant attenuation of a light. */
native float BSP_WorldlightConstantAttn(int lightIdx);

/** Linear attenuation of a light. */
native float BSP_WorldlightLinearAttn(int lightIdx);

/** Quadratic attenuation of a light. */
native float BSP_WorldlightQuadraticAttn(int lightIdx);

/** DWL_FLAGS_* bits of a light. */
native int BSP_WorldlightFlags(int lightIdx);

/** Texinfo index of a surface light, 0 for the others. */
native int BSP_WorldlightTexInfo(int lightIdx);

/** Index of the entity that owns a light, 0 if none does. */
native int BSP_WorldlightOwner(int lightIdx);

// ---------------------------------------------------------------------------
// Static props (the sprp game lump)
// Where props are placed, not their collision, which comes from the model.
// propIdx is the lump's index. The BSP_RtStaticProp natives (bsppeek/props) take another one, the engine's.
// ---------------------------------------------------------------------------

/** Number of static props. */
native int BSP_StaticPropCount();

/** Version of the static prop lump, commonly 10 or 11. 0 without static props. */
native int BSP_StaticPropVersion();

/** World origin of a prop. */
native bool BSP_StaticPropOrigin(int propIdx, float origin[3]);

/** Angles of a prop. */
native bool BSP_StaticPropAngles(int propIdx, float angles[3]);

/** SOLID_* type of a prop: 6 vphysics, 2 box, 0 not solid. */
native int BSP_StaticPropSolid(int propIdx);

/** STATIC_PROP_FLAG_* bits of a prop. */
native int BSP_StaticPropFlags(int propIdx);

/** Model path of a prop, such as "models/props/foo.mdl". */
native int BSP_StaticPropModelName(int propIdx, char[] buf, int maxlen);

/**
 * BSP leaves a prop touches.
 *
 * @param propIdx      Prop index.
 * @param leaves       Filled with leaf indices.
 * @param maxLeaves    Size of leaves.
 * @return             Number of leaves the prop touches, -1 if the index is invalid.
 */
native int BSP_StaticPropLeaves(int propIdx, int[] leaves, int maxLeaves);

/** Prop whose origin is nearest to a point within maxDist (no limit if <= 0). -1 if none. */
native int BSP_NearestStaticProp(const float pos[3], float maxDist = 0.0);

// The fields below aren't in every lump version. Where missing they read 0, and the bool natives still return true.

/** Skin of a prop (lump v4 on). */
native int BSP_StaticPropSkin(int propIdx);

/** Fade distances of a prop (lump v4 on). */
native bool BSP_StaticPropFadeDist(int propIdx, float &fadeMin, float &fadeMax);

/** Forced fade scale of a prop (lump v5 on). */
native float BSP_StaticPropForcedFadeScale(int propIdx);

/** Lighting origin of a prop (added somewhere in lump v4 to v6). */
native bool BSP_StaticPropLightingOrigin(int propIdx, float origin[3]);

/** STATIC_PROP_FLAGS_EX_* bits of a prop (lump v10 on). */
native int BSP_StaticPropFlagsEx(int propIdx);

/** Uniform scale of a prop (lump v11), 1.0 where missing or for an invalid index. */
native float BSP_StaticPropScale(int propIdx);

// ---------------------------------------------------------------------------
// Water (LUMP_LEAFWATERDATA)
// One entry per body of water.
// ---------------------------------------------------------------------------

/** Number of bodies of water. */
native int BSP_LeafWaterCount();

/**
 * Reads a body of water.
 *
 * @param waterIdx          Water index.
 * @param surfaceZ          Its top.
 * @param minZ              Its bottom.
 * @param surfaceTexInfo    Texinfo index of its surface.
 * @return                  False if the index is invalid.
 */
native bool BSP_LeafWaterData(int waterIdx, float &surfaceZ, float &minZ, int &surfaceTexInfo);

/**
 * Surface height of the water at a point's height, the lowest if several fit.
 * The lump has no x, y bounds, so this can match another pool at the same height:
 * check BSP_PointContents for BSPP_CONTENTS_WATER to know the point is in water.
 *
 * @param pos    Point to test. Only its z counts.
 * @return       World z, BSPP_NO_HEIGHT if none.
 */
native float BSP_WaterSurfaceZAt(const float pos[3]);
