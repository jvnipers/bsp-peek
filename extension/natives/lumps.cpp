#include "natives.h"
#include "bsp_lumps.h"

// BSP file lump natives
cell_t N_BSPVersion(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::BSPVersion();
}

cell_t N_BSPRevision(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::BSPRevision();
}

cell_t N_LumpInfo(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	int ofs = 0, len = 0, ver = 0;
	bool ok = BSPLumps::LumpInfo(params[1], ofs, len, ver);
	*phys(pCtx, params[2]) = ofs;
	*phys(pCtx, params[3]) = len;
	*phys(pCtx, params[4]) = ver;
	return ok ? 1 : 0;
}

cell_t N_HasLighting(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::HasLighting() ? 1 : 0;
}

cell_t N_EntityRawLen(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::EntityRawLen();
}

cell_t N_EntityRawCopy(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	return string_native(pCtx, params, 1, 2, [&](char *buf, int maxlen) { BSPLumps::EntityRawCopy(buf, maxlen); });
}

cell_t N_EntityCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::EntityCount();
}

cell_t N_EntityClassname(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	return string_native(pCtx, params, 2, 3, [&](char *buf, int maxlen) { BSPLumps::EntityClassname(params[1], buf, maxlen); });
}

cell_t N_EntityOrigin(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float origin[3] = {0, 0, 0};
	bool ok = BSPLumps::EntityOrigin(params[1], origin);
	float3_to_cell(pCtx, params[2], origin);
	return ok ? 1 : 0;
}

cell_t N_EntityKeyValue(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	char *key = nullptr;
	pCtx->LocalToString(params[2], &key);
	return string_native(pCtx, params, 3, 4, [&](char *buf, int maxlen) { BSPLumps::EntityKeyValue(params[1], key, buf, maxlen, params[5]); });
}

cell_t N_EntityModelIndex(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::EntityModelIndex(params[1]);
}

cell_t N_TexInfoCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::TexInfoCount();
}

cell_t N_TexInfoFlags(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::TexInfoFlags(params[1]);
}

cell_t N_TexInfoTexData(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::TexInfoTexData(params[1]);
}

cell_t N_TexDataCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::TexDataCount();
}

cell_t N_TexDataMaterialName(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	return string_native(pCtx, params, 2, 3, [&](char *buf, int maxlen) { BSPLumps::TexDataMaterialName(params[1], buf, maxlen); });
}

cell_t N_TexDataReflectivity(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float refl[3] = {0, 0, 0};
	bool ok = BSPLumps::TexDataReflectivity(params[1], refl);
	float3_to_cell(pCtx, params[2], refl);
	return ok ? 1 : 0;
}

cell_t N_FaceVertex(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float v[3] = {0, 0, 0};
	bool ok = BSPLumps::FaceVertex(params[1], params[2], v);
	float3_to_cell(pCtx, params[3], v);
	return ok ? 1 : 0;
}

cell_t N_FaceCentroid(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float v[3] = {0, 0, 0};
	bool ok = BSPLumps::FaceCentroid(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_FaceMaterialName(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	return string_native(pCtx, params, 2, 3, [&](char *buf, int maxlen) { BSPLumps::FaceMaterialName(params[1], buf, maxlen); });
}

cell_t N_NearestCubemap(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float pos[3];
	cell_to_float3(pCtx, params[1], pos);
	return BSPLumps::NearestCubemap(pos);
}

cell_t N_FindEntityByKeyValue(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	char *key = nullptr, *value = nullptr;
	pCtx->LocalToString(params[1], &key);
	pCtx->LocalToString(params[2], &value);
	return BSPLumps::FindEntityByKeyValue(key, value, params[3]);
}

cell_t N_CubemapCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::CubemapCount();
}

cell_t N_CubemapOrigin(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float v[3] = {0, 0, 0};
	bool ok = BSPLumps::CubemapOrigin(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_CubemapSize(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::CubemapSize(params[1]);
}

cell_t N_EdgeCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::EdgeCount();
}

cell_t N_EdgeVertices(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	int v0 = -1, v1 = -1;
	bool ok = BSPLumps::EdgeVertices(params[1], v0, v1);
	*phys(pCtx, params[2]) = v0;
	*phys(pCtx, params[3]) = v1;
	return ok ? 1 : 0;
}

cell_t N_SurfedgeCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::SurfedgeCount();
}

cell_t N_Surfedge(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::Surfedge(params[1]);
}

cell_t N_SurfedgeVertex(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::SurfedgeVertex(params[1]);
}

cell_t N_VertexCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::VertexCount();
}

cell_t N_VertexPos(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float v[3] = {0, 0, 0};
	bool ok = BSPLumps::VertexPos(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_FaceCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::FaceCount();
}

cell_t N_FacePlaneNum(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::FacePlaneNum(params[1]);
}

cell_t N_FaceFirstEdge(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::FaceFirstEdge(params[1]);
}

cell_t N_FaceEdgeCount(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::FaceEdgeCount(params[1]);
}

cell_t N_FaceTexInfo(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::FaceTexInfo(params[1]);
}

cell_t N_FaceDispInfo(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::FaceDispInfo(params[1]);
}

cell_t N_FaceArea(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return sp_ftoc(BSPLumps::FaceArea(params[1]));
}

cell_t N_FaceLightStyles(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	uint8_t styles[4] = {255, 255, 255, 255};
	bool ok = BSPLumps::FaceLightStyles(params[1], styles);
	cell_t *out = phys(pCtx, params[2]);
	for (int i = 0; i < 4; ++i)
	{
		out[i] = styles[i];
	}
	return ok ? 1 : 0;
}

cell_t N_FaceOrigFace(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::FaceOrigFace(params[1]);
}

cell_t N_FaceLightOfs(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::FaceLightOfs(params[1]);
}

cell_t N_LeafFaceCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::LeafFaceCount();
}

cell_t N_LeafFaces(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	int max;
	if (!size_arg(pCtx, params[3], "max", max))
	{
		return 0;
	}
	cell_t *out = phys(pCtx, params[2]);
	return BSPLumps::LeafFaces(params[1],
							   [&](int i, int face)
							   {
								   if (i < max)
								   {
									   out[i] = face;
								   }
							   });
}

cell_t N_WorldlightCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::WorldlightCount();
}

cell_t N_WorldlightOrigin(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float v[3] = {0, 0, 0};
	bool ok = BSPLumps::WorldlightOrigin(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_WorldlightIntensity(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float v[3] = {0, 0, 0};
	bool ok = BSPLumps::WorldlightIntensity(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_WorldlightNormal(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float v[3] = {0, 0, 0};
	bool ok = BSPLumps::WorldlightNormal(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_WorldlightType(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::WorldlightType(params[1]);
}

cell_t N_WorldlightStyle(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::WorldlightStyle(params[1]);
}

cell_t N_WorldlightCluster(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::WorldlightCluster(params[1]);
}

cell_t N_WorldlightShadowCastOffset(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float v[3] = {0, 0, 0};
	bool ok = BSPLumps::WorldlightShadowCastOffset(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_WorldlightStopDot(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return sp_ftoc(BSPLumps::WorldlightStopDot(params[1]));
}

cell_t N_WorldlightStopDot2(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return sp_ftoc(BSPLumps::WorldlightStopDot2(params[1]));
}

cell_t N_WorldlightExponent(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return sp_ftoc(BSPLumps::WorldlightExponent(params[1]));
}

cell_t N_WorldlightRadius(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return sp_ftoc(BSPLumps::WorldlightRadius(params[1]));
}

cell_t N_WorldlightConstantAttn(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return sp_ftoc(BSPLumps::WorldlightConstantAttn(params[1]));
}

cell_t N_WorldlightLinearAttn(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return sp_ftoc(BSPLumps::WorldlightLinearAttn(params[1]));
}

cell_t N_WorldlightQuadraticAttn(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return sp_ftoc(BSPLumps::WorldlightQuadraticAttn(params[1]));
}

cell_t N_WorldlightFlags(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::WorldlightFlags(params[1]);
}

cell_t N_WorldlightTexInfo(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::WorldlightTexInfo(params[1]);
}

cell_t N_WorldlightOwner(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::WorldlightOwner(params[1]);
}

// Static props (sprp game lump)
cell_t N_StaticPropCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::StaticPropCount();
}

cell_t N_StaticPropVersion(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::StaticPropVersion();
}

cell_t N_StaticPropOrigin(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float v[3] = {0, 0, 0};
	bool ok = BSPLumps::StaticPropOrigin(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_StaticPropAngles(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float v[3] = {0, 0, 0};
	bool ok = BSPLumps::StaticPropAngles(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_StaticPropSolid(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::StaticPropSolid(params[1]);
}

cell_t N_StaticPropFlags(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::StaticPropFlags(params[1]);
}

cell_t N_StaticPropModelName(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	return string_native(pCtx, params, 2, 3, [&](char *buf, int maxlen) { BSPLumps::StaticPropModelName(params[1], buf, maxlen); });
}

cell_t N_StaticPropSkin(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::StaticPropSkin(params[1]);
}

cell_t N_StaticPropFadeDist(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float mn = 0.0f, mx = 0.0f;
	bool ok = BSPLumps::StaticPropFadeDist(params[1], mn, mx);
	*phys(pCtx, params[2]) = sp_ftoc(mn);
	*phys(pCtx, params[3]) = sp_ftoc(mx);
	return ok ? 1 : 0;
}

cell_t N_StaticPropForcedFadeScale(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return sp_ftoc(BSPLumps::StaticPropForcedFadeScale(params[1]));
}

cell_t N_StaticPropLightingOrigin(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float v[3] = {0, 0, 0};
	bool ok = BSPLumps::StaticPropLightingOrigin(params[1], v);
	float3_to_cell(pCtx, params[2], v);
	return ok ? 1 : 0;
}

cell_t N_StaticPropFlagsEx(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return BSPLumps::StaticPropFlagsEx(params[1]);
}

cell_t N_StaticPropLeaves(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	int max;
	if (!size_arg(pCtx, params[3], "max", max))
	{
		return 0;
	}
	cell_t *out = phys(pCtx, params[2]);
	return BSPLumps::StaticPropLeaves(params[1],
									  [&](int i, int leaf)
									  {
										  if (i < max)
										  {
											  out[i] = leaf;
										  }
									  });
}

cell_t N_StaticPropScale(IPluginContext *, const cell_t *params)
{
	EnsureLumpsLoaded();
	return sp_ftoc(BSPLumps::StaticPropScale(params[1]));
}

cell_t N_NearestStaticProp(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float pos[3];
	cell_to_float3(pCtx, params[1], pos);
	return BSPLumps::NearestStaticProp(pos, max_dist(params[2]));
}

// Leaf water data
cell_t N_LeafWaterCount(IPluginContext *, const cell_t *)
{
	EnsureLumpsLoaded();
	return BSPLumps::LeafWaterCount();
}

cell_t N_LeafWaterData(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float surfaceZ, minZ;
	int texinfo;
	bool ok = BSPLumps::LeafWaterData(params[1], surfaceZ, minZ, texinfo);
	*phys(pCtx, params[2]) = sp_ftoc(surfaceZ);
	*phys(pCtx, params[3]) = sp_ftoc(minZ);
	*phys(pCtx, params[4]) = texinfo;
	return ok ? 1 : 0;
}

cell_t N_WaterSurfaceZAt(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float pos[3];
	cell_to_float3(pCtx, params[1], pos);
	return sp_ftoc(BSPLumps::WaterSurfaceZAt(pos));
}

// Brush-entity / trigger helpers

cell_t N_EntityBrushBounds(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float mins[3], maxs[3];
	bool ok = BSPLumps::EntityBrushBounds(params[1], mins, maxs);
	float3_to_cell_ok(pCtx, params[2], mins, ok);
	float3_to_cell_ok(pCtx, params[3], maxs, ok);
	return ok ? 1 : 0;
}

cell_t N_TriggerPushVelocity(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float vel[3] = {0, 0, 0};
	bool ok = BSPLumps::TriggerPushVelocity(params[1], vel);
	float3_to_cell(pCtx, params[2], vel);
	return ok ? 1 : 0;
}

cell_t N_EntityTargetOrigin(IPluginContext *pCtx, const cell_t *params)
{
	EnsureLumpsLoaded();
	float origin[3] = {0, 0, 0};
	bool ok = BSPLumps::EntityTargetOrigin(params[1], origin);
	float3_to_cell(pCtx, params[2], origin);
	return ok ? 1 : 0;
}

extern const sp_nativeinfo_t g_LumpNatives[] = {
	// BSP file lump natives
	{"BSP_BSPVersion", N_BSPVersion},
	{"BSP_BSPRevision", N_BSPRevision},
	{"BSP_LumpInfo", N_LumpInfo},
	{"BSP_HasLighting", N_HasLighting},

	{"BSP_EntityRawLen", N_EntityRawLen},
	{"BSP_EntityRawCopy", N_EntityRawCopy},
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
	{"BSP_NearestCubemap", N_NearestCubemap},

	{"BSP_EdgeCount", N_EdgeCount},
	{"BSP_EdgeVertices", N_EdgeVertices},
	{"BSP_SurfedgeCount", N_SurfedgeCount},
	{"BSP_Surfedge", N_Surfedge},
	{"BSP_SurfedgeVertex", N_SurfedgeVertex},

	{"BSP_VertexCount", N_VertexCount},
	{"BSP_VertexPos", N_VertexPos},

	{"BSP_FaceVertex", N_FaceVertex},
	{"BSP_FaceCentroid", N_FaceCentroid},
	{"BSP_FaceMaterialName", N_FaceMaterialName},

	{"BSP_FaceCount", N_FaceCount},
	{"BSP_FacePlaneNum", N_FacePlaneNum},
	{"BSP_FaceFirstEdge", N_FaceFirstEdge},
	{"BSP_FaceEdgeCount", N_FaceEdgeCount},
	{"BSP_FaceTexInfo", N_FaceTexInfo},
	{"BSP_FaceDispInfo", N_FaceDispInfo},
	{"BSP_FaceArea", N_FaceArea},
	{"BSP_FaceLightStyles", N_FaceLightStyles},
	{"BSP_FaceOrigFace", N_FaceOrigFace},
	{"BSP_FaceLightOfs", N_FaceLightOfs},

	{"BSP_LeafFaceCount", N_LeafFaceCount},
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
