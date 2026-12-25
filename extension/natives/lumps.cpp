#include "natives.h"
#include "bsp_lumps.h"

// BSP file lump natives
static cell_t N_FileVersion(IPluginContext *, const cell_t *)
{
	return BSPLumps::FileVersion();
}

static cell_t N_MapRevision(IPluginContext *, const cell_t *)
{
	return BSPLumps::MapRevision();
}

static cell_t N_LumpInfo(IPluginContext *pCtx, const cell_t *params)
{
	int ofs = -1, len = -1, ver = -1;
	bool ok = BSPLumps::LumpInfo(params[1], ofs, len, ver);
	*Phys(pCtx, params[2]) = ofs;
	*Phys(pCtx, params[3]) = len;
	*Phys(pCtx, params[4]) = ver;
	return ok ? 1 : 0;
}

static cell_t N_HasLighting(IPluginContext *, const cell_t *)
{
	return BSPLumps::HasLighting() ? 1 : 0;
}

static cell_t N_EntityLump(IPluginContext *pCtx, const cell_t *params)
{
	return StringNative(pCtx, params, 1, 2, [&](char *buf, int maxlen) { return BSPLumps::EntityRawCopy(buf, maxlen); });
}

static cell_t N_EntityCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::EntityCount();
}

static cell_t N_EntityClassname(IPluginContext *pCtx, const cell_t *params)
{
	return StringNative(pCtx, params, 2, 3, [&](char *buf, int maxlen) { return BSPLumps::EntityClassname(params[1], buf, maxlen); });
}

static cell_t N_EntityOrigin(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::EntityOrigin);
}

static cell_t N_EntityKeyValue(IPluginContext *pCtx, const cell_t *params)
{
	char *key = nullptr;
	pCtx->LocalToString(params[2], &key);
	return StringNative(pCtx, params, 3, 4, [&](char *buf, int maxlen) { return BSPLumps::EntityKeyValue(params[1], key, buf, maxlen, params[5]); });
}

static cell_t N_EntityModelIndex(IPluginContext *, const cell_t *params)
{
	return BSPLumps::EntityModelIndex(params[1]);
}

static cell_t N_TexInfoCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::TexInfoCount();
}

static cell_t N_TexInfoFlags(IPluginContext *, const cell_t *params)
{
	return BSPLumps::TexInfoFlags(params[1]);
}

static cell_t N_TexInfoTexData(IPluginContext *, const cell_t *params)
{
	return BSPLumps::TexInfoTexData(params[1]);
}

static cell_t N_TexDataCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::TexDataCount();
}

static cell_t N_TexDataMaterialName(IPluginContext *pCtx, const cell_t *params)
{
	return StringNative(pCtx, params, 2, 3, [&](char *buf, int maxlen) { return BSPLumps::TexDataMaterialName(params[1], buf, maxlen); });
}

static cell_t N_TexDataReflectivity(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::TexDataReflectivity);
}

static cell_t N_FaceCentroid(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::FaceCentroid);
}

static cell_t N_NearestCubemap(IPluginContext *pCtx, const cell_t *params)
{
	float pos[3];
	return ArgCount(pCtx, params, 2) && FiniteFloat3(pCtx, params[1], "pos", pos) ? BSPLumps::NearestCubemap(pos, MaxDist(params[2])) : -1;
}

static cell_t N_FindEntityByKeyValue(IPluginContext *pCtx, const cell_t *params)
{
	char *key = nullptr, *value = nullptr;
	pCtx->LocalToString(params[1], &key);
	pCtx->LocalToString(params[2], &value);
	return BSPLumps::FindEntityByKeyValue(key, value, params[3]);
}

static cell_t N_CubemapCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::CubemapCount();
}

static cell_t N_CubemapOrigin(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::CubemapOrigin);
}

static cell_t N_CubemapSize(IPluginContext *, const cell_t *params)
{
	return BSPLumps::CubemapSize(params[1]);
}

static cell_t N_EdgeCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::EdgeCount();
}

static cell_t N_EdgeVertices(IPluginContext *pCtx, const cell_t *params)
{
	int v0 = -1, v1 = -1;
	bool ok = BSPLumps::EdgeVertices(params[1], v0, v1);
	*Phys(pCtx, params[2]) = v0;
	*Phys(pCtx, params[3]) = v1;
	return ok ? 1 : 0;
}

static cell_t N_SurfedgeCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::SurfedgeCount();
}

static cell_t N_Surfedge(IPluginContext *, const cell_t *params)
{
	return BSPLumps::Surfedge(params[1]);
}

static cell_t N_SurfedgeVertex(IPluginContext *, const cell_t *params)
{
	return BSPLumps::SurfedgeVertex(params[1]);
}

static cell_t N_VertexCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::VertexCount();
}

static cell_t N_VertexPos(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::VertexPos);
}

static cell_t N_FaceCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::FaceCount();
}

static cell_t N_FacePlaneIndex(IPluginContext *, const cell_t *params)
{
	return BSPLumps::FacePlaneIndex(params[1]);
}

static cell_t N_FaceFirstEdge(IPluginContext *, const cell_t *params)
{
	return BSPLumps::FaceFirstEdge(params[1]);
}

static cell_t N_FaceEdgeCount(IPluginContext *, const cell_t *params)
{
	return BSPLumps::FaceEdgeCount(params[1]);
}

static cell_t N_FaceTexInfo(IPluginContext *, const cell_t *params)
{
	return BSPLumps::FaceTexInfo(params[1]);
}

static cell_t N_FaceDispInfo(IPluginContext *, const cell_t *params)
{
	return BSPLumps::FaceDispInfo(params[1]);
}

static cell_t N_FaceArea(IPluginContext *, const cell_t *params)
{
	return sp_ftoc(BSPLumps::FaceArea(params[1]));
}

static cell_t N_FaceLightStyles(IPluginContext *pCtx, const cell_t *params)
{
	uint8_t styles[4] = {255, 255, 255, 255};
	bool ok = BSPLumps::FaceLightStyles(params[1], styles);
	cell_t *out = Phys(pCtx, params[2]);
	for (int i = 0; i < 4; ++i)
	{
		out[i] = ok ? styles[i] : -1;
	}
	return ok ? 1 : 0;
}

static cell_t N_FaceOrigFace(IPluginContext *, const cell_t *params)
{
	return BSPLumps::FaceOrigFace(params[1]);
}

static cell_t N_FaceLightOfs(IPluginContext *, const cell_t *params)
{
	return BSPLumps::FaceLightOfs(params[1]);
}

static cell_t N_LeafFaceTableCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::LeafFaceTableCount();
}

static cell_t N_LeafFaces(IPluginContext *pCtx, const cell_t *params)
{
	int max;
	if (!SizeArg(pCtx, params[3], "maxFaces", max))
	{
		return 0;
	}
	const uint16_t *list = nullptr;
	int n = BSPLumps::LeafFaces(params[1], list);
	return n < 0 ? -1 : ArrayOut(pCtx, params[2], max, list, n, [](uint16_t f) { return (cell_t)f; });
}

static cell_t N_WorldlightCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::WorldlightCount();
}

static cell_t N_WorldlightOrigin(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::WorldlightOrigin);
}

static cell_t N_WorldlightIntensity(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::WorldlightIntensity);
}

static cell_t N_WorldlightNormal(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::WorldlightNormal);
}

static cell_t N_WorldlightType(IPluginContext *, const cell_t *params)
{
	return BSPLumps::WorldlightType(params[1]);
}

static cell_t N_WorldlightStyle(IPluginContext *, const cell_t *params)
{
	return BSPLumps::WorldlightStyle(params[1]);
}

static cell_t N_WorldlightCluster(IPluginContext *, const cell_t *params)
{
	return BSPLumps::WorldlightCluster(params[1]);
}

static cell_t N_WorldlightShadowCastOffset(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::WorldlightShadowCastOffset);
}

static cell_t N_WorldlightStopDot(IPluginContext *, const cell_t *params)
{
	return sp_ftoc(BSPLumps::WorldlightStopDot(params[1]));
}

static cell_t N_WorldlightStopDot2(IPluginContext *, const cell_t *params)
{
	return sp_ftoc(BSPLumps::WorldlightStopDot2(params[1]));
}

static cell_t N_WorldlightExponent(IPluginContext *, const cell_t *params)
{
	return sp_ftoc(BSPLumps::WorldlightExponent(params[1]));
}

static cell_t N_WorldlightRadius(IPluginContext *, const cell_t *params)
{
	return sp_ftoc(BSPLumps::WorldlightRadius(params[1]));
}

static cell_t N_WorldlightConstantAttn(IPluginContext *, const cell_t *params)
{
	return sp_ftoc(BSPLumps::WorldlightConstantAttn(params[1]));
}

static cell_t N_WorldlightLinearAttn(IPluginContext *, const cell_t *params)
{
	return sp_ftoc(BSPLumps::WorldlightLinearAttn(params[1]));
}

static cell_t N_WorldlightQuadraticAttn(IPluginContext *, const cell_t *params)
{
	return sp_ftoc(BSPLumps::WorldlightQuadraticAttn(params[1]));
}

static cell_t N_WorldlightFlags(IPluginContext *, const cell_t *params)
{
	return BSPLumps::WorldlightFlags(params[1]);
}

static cell_t N_WorldlightTexInfo(IPluginContext *, const cell_t *params)
{
	return BSPLumps::WorldlightTexInfo(params[1]);
}

static cell_t N_WorldlightOwner(IPluginContext *, const cell_t *params)
{
	return BSPLumps::WorldlightOwner(params[1]);
}

// Static props (sprp game lump)
static cell_t N_StaticPropCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::StaticPropCount();
}

static cell_t N_StaticPropVersion(IPluginContext *, const cell_t *)
{
	return BSPLumps::StaticPropVersion();
}

static cell_t N_StaticPropOrigin(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::StaticPropOrigin);
}

static cell_t N_StaticPropAngles(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::StaticPropAngles);
}

static cell_t N_StaticPropSolid(IPluginContext *, const cell_t *params)
{
	return BSPLumps::StaticPropSolid(params[1]);
}

static cell_t N_StaticPropFlags(IPluginContext *, const cell_t *params)
{
	return BSPLumps::StaticPropFlags(params[1]);
}

static cell_t N_StaticPropModelName(IPluginContext *pCtx, const cell_t *params)
{
	return StringNative(pCtx, params, 2, 3, [&](char *buf, int maxlen) { return BSPLumps::StaticPropModelName(params[1], buf, maxlen); });
}

static cell_t N_StaticPropSkin(IPluginContext *, const cell_t *params)
{
	return BSPLumps::StaticPropSkin(params[1]);
}

static cell_t N_StaticPropFadeDist(IPluginContext *pCtx, const cell_t *params)
{
	float mn = 0.0f, mx = 0.0f;
	bool ok = BSPLumps::StaticPropFadeDist(params[1], mn, mx);
	*Phys(pCtx, params[2]) = sp_ftoc(mn);
	*Phys(pCtx, params[3]) = sp_ftoc(mx);
	return ok ? 1 : 0;
}

static cell_t N_StaticPropForcedFadeScale(IPluginContext *, const cell_t *params)
{
	return sp_ftoc(BSPLumps::StaticPropForcedFadeScale(params[1]));
}

static cell_t N_StaticPropLightingOrigin(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::StaticPropLightingOrigin);
}

static cell_t N_StaticPropFlagsEx(IPluginContext *, const cell_t *params)
{
	return BSPLumps::StaticPropFlagsEx(params[1]);
}

static cell_t N_StaticPropLeaves(IPluginContext *pCtx, const cell_t *params)
{
	int max;
	if (!SizeArg(pCtx, params[3], "maxLeaves", max))
	{
		return 0;
	}
	const uint16_t *list = nullptr;
	int n = BSPLumps::StaticPropLeaves(params[1], list);
	return n < 0 ? -1 : ArrayOut(pCtx, params[2], max, list, n, [](uint16_t l) { return (cell_t)l; });
}

static cell_t N_StaticPropScale(IPluginContext *, const cell_t *params)
{
	return sp_ftoc(BSPLumps::StaticPropScale(params[1]));
}

static cell_t N_NearestStaticProp(IPluginContext *pCtx, const cell_t *params)
{
	float pos[3];
	return FiniteFloat3(pCtx, params[1], "pos", pos) ? BSPLumps::NearestStaticProp(pos, MaxDist(params[2])) : -1;
}

// Leaf water data
static cell_t N_LeafWaterCount(IPluginContext *, const cell_t *)
{
	return BSPLumps::LeafWaterCount();
}

static cell_t N_LeafWaterData(IPluginContext *pCtx, const cell_t *params)
{
	float surfaceZ, minZ;
	int texinfo;
	bool ok = BSPLumps::LeafWaterData(params[1], surfaceZ, minZ, texinfo);
	*Phys(pCtx, params[2]) = sp_ftoc(surfaceZ);
	*Phys(pCtx, params[3]) = sp_ftoc(minZ);
	*Phys(pCtx, params[4]) = texinfo;
	return ok ? 1 : 0;
}

static cell_t N_WaterSurfaceZAt(IPluginContext *pCtx, const cell_t *params)
{
	float pos[3];
	return FiniteFloat3(pCtx, params[1], "pos", pos) ? sp_ftoc(BSPLumps::WaterSurfaceZAt(pos)) : 0;
}

// Brush-entity / trigger helpers

static cell_t N_EntityBrushBounds(IPluginContext *pCtx, const cell_t *params)
{
	return BoundsNative(pCtx, params, BSPLumps::EntityBrushBounds);
}

static cell_t N_TriggerPushVelocity(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::TriggerPushVelocity);
}

static cell_t N_EntityTargetOrigin(IPluginContext *pCtx, const cell_t *params)
{
	return Vec3Native(pCtx, params, BSPLumps::EntityTargetOrigin);
}

extern const sp_nativeinfo_t g_LumpNatives[] = {
	// BSP file lump natives
	{"BSP_FileVersion", N_FileVersion},
	{"BSP_MapRevision", N_MapRevision},
	{"BSP_LumpInfo", N_LumpInfo},
	{"BSP_HasLighting", N_HasLighting},

	{"BSP_EntityLump", N_EntityLump},
	{"BSP_EntityCount", N_EntityCount},
	{"BSP_EntityClassname", N_EntityClassname},
	{"BSP_EntityOrigin", N_EntityOrigin},
	{"BSP_EntityKeyValue", N_EntityKeyValue},
	{"BSP_EntityModelIndex", N_EntityModelIndex},
	{"BSP_FindEntityByKeyValue", N_FindEntityByKeyValue},

	{"BSP_TexInfoCount", N_TexInfoCount},
	{"BSP_TexInfoFlags", N_TexInfoFlags},
	{"BSP_TexInfoTexData", N_TexInfoTexData},
	{"BSP_TexDataCount", N_TexDataCount},
	{"BSP_TexDataMaterialName", N_TexDataMaterialName},
	{"BSP_TexDataReflectivity", N_TexDataReflectivity},

	{"BSP_CubemapCount", N_CubemapCount},
	{"BSP_CubemapOrigin", N_CubemapOrigin},
	{"BSP_CubemapSize", N_CubemapSize},
	{"BSP_FaceCentroid", N_FaceCentroid},
	{"BSP_NearestCubemap", N_NearestCubemap},

	{"BSP_EdgeCount", N_EdgeCount},
	{"BSP_EdgeVertices", N_EdgeVertices},
	{"BSP_SurfedgeCount", N_SurfedgeCount},
	{"BSP_Surfedge", N_Surfedge},
	{"BSP_SurfedgeVertex", N_SurfedgeVertex},

	{"BSP_VertexCount", N_VertexCount},
	{"BSP_VertexPos", N_VertexPos},

	{"BSP_FaceCount", N_FaceCount},
	{"BSP_FacePlaneIndex", N_FacePlaneIndex},
	{"BSP_FaceFirstEdge", N_FaceFirstEdge},
	{"BSP_FaceEdgeCount", N_FaceEdgeCount},
	{"BSP_FaceTexInfo", N_FaceTexInfo},
	{"BSP_FaceDispInfo", N_FaceDispInfo},
	{"BSP_FaceArea", N_FaceArea},
	{"BSP_FaceLightStyles", N_FaceLightStyles},
	{"BSP_FaceOrigFace", N_FaceOrigFace},
	{"BSP_FaceLightOfs", N_FaceLightOfs},

	{"BSP_LeafFaceTableCount", N_LeafFaceTableCount},
	{"BSP_LeafFaces", N_LeafFaces},

	{"BSP_WorldlightCount", N_WorldlightCount},
	{"BSP_WorldlightOrigin", N_WorldlightOrigin},
	{"BSP_WorldlightIntensity", N_WorldlightIntensity},
	{"BSP_WorldlightNormal", N_WorldlightNormal},
	{"BSP_WorldlightType", N_WorldlightType},
	{"BSP_WorldlightStyle", N_WorldlightStyle},
	{"BSP_WorldlightCluster", N_WorldlightCluster},
	{"BSP_WorldlightShadowCastOffset", N_WorldlightShadowCastOffset},
	{"BSP_WorldlightStopDot", N_WorldlightStopDot},
	{"BSP_WorldlightStopDot2", N_WorldlightStopDot2},
	{"BSP_WorldlightExponent", N_WorldlightExponent},
	{"BSP_WorldlightRadius", N_WorldlightRadius},
	{"BSP_WorldlightConstantAttn", N_WorldlightConstantAttn},
	{"BSP_WorldlightLinearAttn", N_WorldlightLinearAttn},
	{"BSP_WorldlightQuadraticAttn", N_WorldlightQuadraticAttn},
	{"BSP_WorldlightFlags", N_WorldlightFlags},
	{"BSP_WorldlightTexInfo", N_WorldlightTexInfo},
	{"BSP_WorldlightOwner", N_WorldlightOwner},

	{"BSP_StaticPropCount", N_StaticPropCount},
	{"BSP_StaticPropVersion", N_StaticPropVersion},
	{"BSP_StaticPropOrigin", N_StaticPropOrigin},
	{"BSP_StaticPropAngles", N_StaticPropAngles},
	{"BSP_StaticPropSolid", N_StaticPropSolid},
	{"BSP_StaticPropFlags", N_StaticPropFlags},
	{"BSP_StaticPropModelName", N_StaticPropModelName},
	{"BSP_StaticPropSkin", N_StaticPropSkin},
	{"BSP_StaticPropFadeDist", N_StaticPropFadeDist},
	{"BSP_StaticPropForcedFadeScale", N_StaticPropForcedFadeScale},
	{"BSP_StaticPropLightingOrigin", N_StaticPropLightingOrigin},
	{"BSP_StaticPropFlagsEx", N_StaticPropFlagsEx},
	{"BSP_StaticPropScale", N_StaticPropScale},
	{"BSP_StaticPropLeaves", N_StaticPropLeaves},
	{"BSP_NearestStaticProp", N_NearestStaticProp},

	// Leaf water data
	{"BSP_LeafWaterCount", N_LeafWaterCount},
	{"BSP_LeafWaterData", N_LeafWaterData},
	{"BSP_WaterSurfaceZAt", N_WaterSurfaceZAt},

	// Brush-entity / trigger helpers
	{"BSP_EntityBrushBounds", N_EntityBrushBounds},
	{"BSP_TriggerPushVelocity", N_TriggerPushVelocity},
	{"BSP_EntityTargetOrigin", N_EntityTargetOrigin},

	{nullptr, nullptr},
};
