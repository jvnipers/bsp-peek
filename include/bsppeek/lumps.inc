#if !defined _bsppeek_included
    #include <bsppeek>
#endif
#if defined _bsppeek_lumps_included
    #endinput
#endif
#define _bsppeek_lumps_included

// BSP file lumps read from disk: entities, texinfo, faces, lights, static prop placements, water, brush entities.

// BSP file lump readers
// Disk-parsed (not live engine memory). Read at map start, kept for the map.

// BSP file header, 0 when the file didn't load.
native int   BSP_FileVersion();    // BSP format version
native int   BSP_MapRevision();
// Lump lumpId's fileofs/length/version. lumpId in [0, 64).
native bool  BSP_LumpInfo(int lumpId, int &fileofs, int &length, int &version);

// True if the map has baked lighting (LUMP_LIGHTING or LUMP_LIGHTING_HDR filelen > 0).
// Engine forces mat_fullbright=1 when both are empty.
native bool  BSP_HasLighting();

// Entities (LUMP_ENTITIES, raw KeyValues text)
// The raw entity text. Returns its length (maxlen 0: only that).
native int   BSP_EntityLump(char[] buf, int maxlen);
// Number of parsed entity blocks.
native int   BSP_EntityCount();
// "classname" key of entity entIdx, the first if it repeats (as the engine reads it). Returns its length.
native int   BSP_EntityClassname(int entIdx, char[] buf, int maxlen);
// Parsed "origin" key. false if missing.
native bool  BSP_EntityOrigin(int entIdx, float origin[3]);
// Value of key (case-insensitive) on entity entIdx. Returns its length, 0 if missing.
// Keys can repeat (outputs): nth picks among them in file order. The natives that read another key themselves take the last, as the engine does.
native int   BSP_EntityKeyValue(int entIdx, const char[] key, char[] buf, int maxlen, int nth = 0);
// Brush-model index of entity entIdx: if its "model" key is "*N", returns N (usable as the modelIdx of BSP_CModel*).
// Ties a moving brush ent (func_door, func_brush, triggers) to its collision submodel.
// -1 if no "model" key, a studio (.mdl) model, or entIdx out of range.
native int   BSP_EntityModelIndex(int entIdx);
// First entity index >= startIdx with a value under key equal to value, -1 if none: call again with result + 1 to iterate.
native int   BSP_FindEntityByKeyValue(const char[] key, const char[] value, int startIdx = 0);

// Texinfo / Texdata (LUMP_TEXINFO + LUMP_TEXDATA)
native int   BSP_TexInfoCount();
native int   BSP_TexInfoFlags(int texinfoIdx);      // SURF_* flags
native int   BSP_TexInfoTexData(int texinfoIdx);    // texdata index
native int   BSP_TexDataCount();
// Material name (e.g. "concrete/concrete_01"). Returns its length.
native int   BSP_TexDataMaterialName(int texdataIdx, char[] buf, int maxlen);
native bool  BSP_TexDataReflectivity(int texdataIdx, float refl[3]);

// Cubemaps (env_cubemap placements)
native int   BSP_CubemapCount();
// World-space origin (stored as int[3] in BSP, returned as float[3]).
native bool  BSP_CubemapOrigin(int cubemapIdx, float origin[3]);
// Raw size value. Resolution = 2^(size-1) px per face. 0 = default (engine uses 6 -> 32px).
native int   BSP_CubemapSize(int cubemapIdx);
// Index of the cubemap whose origin is nearest pos within maxDist (<= 0: no limit). -1 if none.
native int   BSP_NearestCubemap(const float pos[3], float maxDist = 0.0);

// Edges (LUMP_EDGES = 12, dedge_t = 4B: uint16 v[2])
native int   BSP_EdgeCount();
// The two vertex indices of edge edgeIdx.
native bool  BSP_EdgeVertices(int edgeIdx, int &v0, int &v1);

// Surfedges (LUMP_SURFEDGES = 13, signed int32 array)
// Positive = edge forward (v[0] -> v[1]), negative = edge backward.
native int   BSP_SurfedgeCount();
// Raw signed surfedge value. 0 if invalid (no surfedge uses edge 0: its sign could not be told).
native int   BSP_Surfedge(int surfedgeIdx);
// Resolves a surfedge to the "start" vertex of that directed edge.
// Accounts for sign - use this to enumerate face vertices in winding order:
//   for (int i = 0; i < BSP_FaceEdgeCount(f); i++)
//       vertIdx = BSP_SurfedgeVertex(BSP_FaceFirstEdge(f) + i);
// -1 if invalid or a bad edge reference.
native int   BSP_SurfedgeVertex(int surfedgeIdx);

// Vertexes (LUMP_VERTEXES = 3)
native int   BSP_VertexCount();
// World-space position of vertex vertIdx.
native bool  BSP_VertexPos(int vertIdx, float pos[3]);

// Faces (LUMP_FACES = 7, dface_t)
// Note: BSP faces are the renderer's split faces: the faces split from one editor face share their BSP_FaceOrigFace.
// Displacement faces have FaceDispInfo >= 0.
native int   BSP_FaceCount();
// Plane index into BSP plane table (see BSP_PlaneAt).
native int   BSP_FacePlaneIndex(int faceIdx);
// First index into the surfedge table (for edge/vertex reconstruction).
native int   BSP_FaceFirstEdge(int faceIdx);
// Number of surfedges (= polygon vertex count) for this face.
native int   BSP_FaceEdgeCount(int faceIdx);
// Texinfo index, -1 for skip/nodraw.
native int   BSP_FaceTexInfo(int faceIdx);
// Dispinfo index if this face is a displacement (the dispIdx of the BSP_Disp* natives), -1 otherwise.
native int   BSP_FaceDispInfo(int faceIdx);
// Precomputed face area in world units^2.
native float BSP_FaceArea(int faceIdx);
// Fills styles[4] with lightstyle indices (255 = unused slot).
native bool  BSP_FaceLightStyles(int faceIdx, int styles[4]);
// Original (pre-split) face index, into LUMP_ORIGINALFACES (which BSP-Peek doesn't read).
native int   BSP_FaceOrigFace(int faceIdx);
// Byte offset into the lighting lump (which BSP-Peek doesn't read) for this face's lightmap samples, -1 if none.
native int   BSP_FaceLightOfs(int faceIdx);
// Face vertex at polygon slot [0, BSP_FaceEdgeCount(faceIdx)): FirstEdge -> SurfedgeVertex -> VertexPos.
stock bool   BSP_FaceVertex(int faceIdx, int slot, float pos[3])
{
    if (slot < 0 || slot >= BSP_FaceEdgeCount(faceIdx))
    {
        pos[0] = pos[1] = pos[2] = 0.0;
        return false;
    }
    return BSP_VertexPos(BSP_SurfedgeVertex(BSP_FaceFirstEdge(faceIdx) + slot), pos);
}
// Average world-space position of the face's vertices.
native bool BSP_FaceCentroid(int faceIdx, float centroid[3]);
// Material name for this face: TexInfo -> TexData -> string. Returns its length, 0 for faces with no texdata (skip/nodraw/tool).
stock int   BSP_FaceMaterialName(int faceIdx, char[] buf, int maxlen)
{
    return BSP_TexDataMaterialName(BSP_TexInfoTexData(BSP_FaceTexInfo(faceIdx)), buf, maxlen);
}

// LeafFaces (LUMP_LEAFFACES, uint16 face index table)
// Leaf-face table size (the sum across all leaves; BSP_LeafFaces gives one leaf's).
native int   BSP_LeafFaceTableCount();
// This leaf's face indices, from the on-disk leaf lump. leafIdx as from BSP_LeafAtPoint. Returns the leaf's face count.
native int   BSP_LeafFaces(int leafIdx, int[] faces, int maxFaces);

// Worldlights (LDR preferred, HDR fallback)
native int   BSP_WorldlightCount();
native bool  BSP_WorldlightOrigin(int lightIdx, float origin[3]);
native bool  BSP_WorldlightIntensity(int lightIdx, float intensity[3]);
native bool  BSP_WorldlightNormal(int lightIdx, float normal[3]);
native int   BSP_WorldlightType(int lightIdx);       // emit_t: 0=surface 1=point 2=spotlight 3=skylight 4=quakelight 5=skyambient
native int   BSP_WorldlightStyle(int lightIdx);      // style index for animated lights
native int   BSP_WorldlightCluster(int lightIdx);    // PVS cluster
native bool  BSP_WorldlightShadowCastOffset(int lightIdx, float offset[3]);
native float BSP_WorldlightStopDot(int lightIdx);          // spotlight inner cone cos(angle)
native float BSP_WorldlightStopDot2(int lightIdx);         // spotlight outer cone cos(angle)
native float BSP_WorldlightExponent(int lightIdx);         // spotlight falloff exponent
native float BSP_WorldlightRadius(int lightIdx);           // max effective radius (0 = unlimited)
native float BSP_WorldlightConstantAttn(int lightIdx);     // attenuation: constant term
native float BSP_WorldlightLinearAttn(int lightIdx);       // attenuation: linear term
native float BSP_WorldlightQuadraticAttn(int lightIdx);    // attenuation: quadratic term
native int   BSP_WorldlightFlags(int lightIdx);            // DWL_FLAGS_* bitmask
native int   BSP_WorldlightTexInfo(int lightIdx);          // associated texinfo index for surface lights (0 otherwise)
native int   BSP_WorldlightOwner(int lightIdx);            // entity index owning this light (0 otherwise)

// Static props (sprp game lump in LUMP_GAME_LUMP)
// Parsed from the BSP file's version-stable StaticPropLump_t prefix.
// NOTE: this is the prop PLACEMENT (origin/angles/model), NOT its collision mesh.
// Static props collide via VPhysics (the model's .phy), which is not in the BSP.
// propIdx here is the sprp-lump index (the BSP_RtStaticProp* natives take the runtime one).

// Number of static props. 0 if none.
native int   BSP_StaticPropCount();
// sprp game-lump version (commonly 10 or 11). 0 if no static props.
native int   BSP_StaticPropVersion();
// World-space placement origin.
native bool  BSP_StaticPropOrigin(int propIdx, float origin[3]);
// Placement angles (pitch, yaw, roll).
native bool  BSP_StaticPropAngles(int propIdx, float angles[3]);
// SOLID_* collision type (6 = VPHYSICS, 2 = BBOX, 0 = not solid).
native int   BSP_StaticPropSolid(int propIdx);
// STATIC_PROP_FLAG_* bitmask.
native int   BSP_StaticPropFlags(int propIdx);
// Model path (e.g. "models/props/foo.mdl"). Returns its length.
native int   BSP_StaticPropModelName(int propIdx, char[] buf, int maxlen);
// Fields past the version-stable prefix. 0 (or zeros, the bool natives still true) when the sprp version predates the field
// (skin/fades v4, lighting origin v4-6, forced fade scale v5, flagsEx v10).
native int   BSP_StaticPropSkin(int propIdx);
native bool  BSP_StaticPropFadeDist(int propIdx, float &fadeMin, float &fadeMax);
native float BSP_StaticPropForcedFadeScale(int propIdx);
native bool  BSP_StaticPropLightingOrigin(int propIdx, float origin[3]);
native int   BSP_StaticPropFlagsEx(int propIdx);    // STATIC_PROP_FLAGS_EX_* bitmask
// Uniform scale (v11), 1.0 before.
native float BSP_StaticPropScale(int propIdx);
// BSP leaf indices this prop touches. Returns the prop's leaf count.
native int   BSP_StaticPropLeaves(int propIdx, int[] leaves, int maxLeaves);
// Index of the prop whose origin is nearest pos within maxDist (<= 0: no limit). -1 if none.
native int   BSP_NearestStaticProp(const float pos[3], float maxDist = 0.0);

// Leaf water data (LUMP_LEAFWATERDATA)
// One entry per body of water, gives its surface plane.
// Pair with BSP_PointContents & BSPP_CONTENTS_WATER to know when you're submerged, then this for "how high to surface".
native int   BSP_LeafWaterCount();
// surfaceZ = water top, minZ = bottom, surfaceTexInfo = texinfo index.
native bool  BSP_LeafWaterData(int waterIdx, float &surfaceZ, float &minZ, int &surfaceTexInfo);
// Z-band heuristic: surface Z of the water body whose [minZ,surfaceZ] contains pos.z (lowest qualifying).
// BSPP_NO_HEIGHT if none. No XY test (the lump has no XY bounds), so it can false-match separate pools at the same height.
// Confirm with BSP_PointContents when precision matters.
native float BSP_WaterSurfaceZAt(const float pos[3]);

// Brush-entity / trigger helpers
// Convenience over the entity accessors for the common routing cases (trigger volumes, movers, ladders).

// World AABB of a brush entity (any "model" == "*N" ent: triggers, func_door, func_brush, func_ladder...).
// Its model's bounds from the BSP file (unpadded, unlike BSP_CModelBounds), turned by "angles", at "origin".
// false if entIdx isn't a brush-model entity.
native bool  BSP_EntityBrushBounds(int entIdx, float mins[3], float maxs[3]);
// Applied push velocity of a trigger_push: AngleVectors(pushdir) * speed (a missing or 0 speed is 100, as in the engine).
// false if entIdx isn't a trigger_push.
native bool  BSP_TriggerPushVelocity(int entIdx, float vel[3]);
// Origin of the entity referenced by entIdx's "target" key (e.g. a trigger_teleport's info_teleport_destination).
// Targetname matched like the engine: case-insensitive, trailing '*' wildcard.
// false if no target / not found.
native bool  BSP_EntityTargetOrigin(int entIdx, float origin[3]);
