#ifndef _INCLUDE_BSPPEEK_BSP_DATA_H_
#define _INCLUDE_BSPPEEK_BSP_DATA_H_

#include <cstddef>
#include <cstdint>
#include <vector>

namespace SourceMod
{
	class IGameConfig;
}

namespace collide
{
	struct Bsp;
}

// BSP collision data accessor (CCollisionBSPData).
// Reads brush/leaf/plane/node tables directly from engine memory via gamedata offsets.
namespace BSPData
{
	bool Init(SourceMod::IGameConfig *gameconf, char *error, size_t maxlen);
	// The per-map caches: at map end, again at LevelInit (a native can rebuild them in between) and at unload.
	void Clear();

	int MapPathName(char *buf, int maxlen); // maxlen > 0
	int EmptyLeaf();
	int SolidLeaf();

	// The SelfTestBits (selftest.h) of the tables that read sane. 0 = base unresolved or g_BSPData points at garbage (post-update sig break).
	int SelfTest();
	// The brush, leaf and node tables are readable (SelfTest bits 0 and 1).
	bool Ready();

	// Counts
	int BrushCount();
	int BrushSideTableCount();
	int PlaneCount();
	int LeafCount();
	int NodeCount();
	int BoxBrushCount();
	int CModelCount();     // Submodels (func_brush etc.)
	int AreaCount();       // Area-portal groupings (engine `numareas`).
	int AreaPortalCount(); // dareaportal_t count.
	// Cluster count from dvis_t header. 0 if no vis data.
	int ClusterCount();

	// Visibility (PVS)
	// MAX_MAP_CLUSTERS: past it the vis blob is garbage.
	constexpr int kMaxClusters = 65536;
	constexpr int kVisRowBytes = kMaxClusters / 8;
	// True if cluster c1 can see c2. Auto-true when c1==c2.
	// False if either index invalid or no vis data.
	bool ClustersVisible(int c1, int c2);
	// Decompress cluster's PVS row into outBuf. Returns bytes written.
	// Output is (numclusters+7)/8 bytes (or maxBytes, whichever smaller).
	int VisRowDecompress(int cluster, uint8_t *outBuf, int maxBytes);

	// Read numportals + firstportal for area. false if invalid.
	bool AreaInfo(int areaIdx, int &numPortals, int &firstPortal);

	// Read all dareaportal_t fields. false if invalid.
	bool AreaPortalInfo(int portalIdx, int &portalKey, int &otherArea, int &firstClipVert, int &clipVerts, int &planenum);

	// map_rootnode as a map_nodes index, where every walk of the world tree starts:
	// 0 without its gamedata key (the world's headnode), -1 when it isn't a node.
	int RootNode();

	// Point queries
	// O(log N) BSP node-walk via `map_nodes`. Returns leaf index, -1 on failure.
	int LeafAtPoint(const float pos[3]);
	// LeafAtPoint + LeafContents: a point outside the map is in a solid leaf. 0 when the tree is unreadable.
	int PointContents(const float pos[3]);

	// Brush accessors
	int BrushContents(int brushIdx);
	bool BrushBounds(int brushIdx, float mins[3], float maxs[3]);
	// Box-optimized (numsides 0xFFFF): its solid is a cboxbrush_t, its sides stripped.
	bool IsBoxBrush(int brushIdx);
	// Its cboxbrush_t index, -1 if the brush is not box-optimized.
	int BoxIndexForBrush(int brushIdx);
	int BrushSideCount(int brushIdx);
	// Raw cbrush_t header (unclamped). rawNumSides==0xFFFF marks a box-optimized brush.
	bool BrushRaw(int brushIdx, int &rawNumSides, int &firstSide, int &contents);
	// Read one side's plane normal + signed distance.
	bool BrushSidePlane(int brushIdx, int sideIdx, float normal[3], float &dist);
	// Bevel plane? (0=no, 1=yes, -1=invalid).
	int BrushSideBevel(int brushIdx, int sideIdx);
	// Thin side? (0=no, 1=yes, -1=invalid).
	int BrushSideThin(int brushIdx, int sideIdx);
	// cbrushside_t::surfaceIndex, a TEXDATA index. -1 if invalid or the side has none.
	int BrushSideTexData(int brushIdx, int sideIdx);
	// Plane table index for this side. -1 if invalid or the pointer doesn't land on a map_planes entry.
	int BrushSidePlaneIndex(int brushIdx, int sideIdx);

	// Without displacements, which don't change the brush order. nullptr when the tables are unreadable.
	const collide::Bsp *CollideBsp();

	// Leaf accessors
	// A leaf's brushes in BSP visit order (first SOLID hit wins), the engine's own list. -1 for an invalid leaf.
	int LeafBrushes(int leafIdx, const uint16_t *&list);
	// The displacements (engine tree indices) touching a leaf, the engine's map_dispList run. -1 for an invalid leaf.
	int LeafDisps(int leafIdx, const uint16_t *&list);
	// Brushes of brush model `model` (0 the world), each once. Cached.
	const std::vector<int> &ModelBrushes(int model);
	// Contents flags (CONTENTS_SOLID etc) at cleaf_t+0. 0 if invalid.
	int LeafContents(int leafIdx);
	// PVS cluster index at cleaf_t+4 (short). -1 if invalid.
	int LeafCluster(int leafIdx);
	// Area portal grouping (low 9 bits of cleaf_t+6 short). -1 if invalid.
	int LeafArea(int leafIdx);
	// Leaf flags (high 7 bits of cleaf_t+6 short). 0 if invalid.
	int LeafFlags(int leafIdx);
	// Leaf AABB via BSP tree-walk. Builds leaf cache lazily on first call.
	// World tree only: submodel leaves/nodes return false.
	bool LeafBounds(int leafIdx, float mins[3], float maxs[3]);

	// Node accessors (manual BSP walking)
	// Splitting plane of node[idx]. false on invalid idx.
	bool NodePlane(int nodeIdx, float normal[3], float &dist);
	// Children of node[idx]. Negative child = leaf via `leafIdx = -1 - child`.
	bool NodeChildren(int nodeIdx, int &leftChild, int &rightChild);
	// Node AABB via BSP tree-walk (same cache as LeafBounds).
	bool NodeBounds(int nodeIdx, float mins[3], float maxs[3]);

	// Plane table access
	bool PlaneAt(int planeIdx, float normal[3], float &dist);
	// PLANE_X(0)/Y(1)/Z(2)/ANYX(3)/ANYY(4)/ANYZ(5). -1 if invalid.
	int PlaneType(int planeIdx);

	// Box brush (cboxbrush_t) accessors. SIMD-optimized axis-aligned brushes.
	bool BoxBrushBounds(int idx, float mins[3], float maxs[3]);
	// Original cbrush_t index this box brush was derived from. -1 if invalid.
	int BoxBrushOriginalBrush(int idx);
	// Per-face TEXDATA indices (-X,-Y,-Z,+X,+Y,+Z), -1 for a face without one. false if invalid.
	bool BoxBrushTexData(int idx, int outSurf[6]);

	// Submodel (cmodel_t) accessors. Used for func_brush, doors, breakables etc.
	// Bounds are model-local, padded 1 unit per side by the engine.
	bool CModelBounds(int idx, float mins[3], float maxs[3]);
	bool CModelOrigin(int idx, float origin[3]);
	// Root BSP node for this submodel's collision tree. -1 if invalid.
	int CModelHeadnode(int idx);

	// World brushes (no brush entity's) with any of contentsMask whose AABB touches [mins, maxs], in brush order.
	void WorldBrushesInBox(const float mins[3], const float maxs[3], int contentsMask, std::vector<int> &out);

	// First brush >= startIdx with any of these contents bits, -1 if none.
	int FindBrushWithContents(int contents, int startIdx);

	// Drops the caches and builds the brush AABB cache again now (the others are built by their first reader).
	void RebuildCache();

} // namespace BSPData

#endif
