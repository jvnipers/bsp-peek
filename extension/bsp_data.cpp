#include "bsp_data.h"
#include "bsp_util.h"
#include "collide.h"
#include "gamedata_keys.h"
#include "bspflags.h"
#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

using BSPUtil::ReadF32;
using BSPUtil::ReadI16;
using BSPUtil::ReadI32;
using BSPUtil::ReadPtr;
using BSPUtil::ReadU16;

namespace BSPData
{
	// Globals - base pointer + field offsets (resolved at Init from gamedata)
	static uint8_t *g_pBSPData = nullptr;

	// From gamedata at Init.
	// CCollisionBSPData
	static int OFF_NUMPLANES = -1;
	static int OFF_MAP_PLANES = -1;
	static int OFF_NUMBRUSHSIDES = -1;
	static int OFF_MAP_BRUSHSIDES = -1;
	static int OFF_NUMBRUSHES = -1;
	static int OFF_MAP_BRUSHES = -1;
	static int OFF_NUMLEAFBRUSHES = -1;
	static int OFF_MAP_LEAFBRUSHES = -1;
	static int OFF_NUMLEAFS = -1;
	static int OFF_MAP_LEAFS = -1;
	static int OFF_NUMNODES = -1;
	static int OFF_MAP_NODES = -1;
	static int OFF_MAP_ROOTNODE = -1;
	static int OFF_NUMBOXBRUSHES = -1;
	static int OFF_MAP_BOXBRUSHES = -1;
	static int SZ_CBOXBRUSH = -1;
	static int OFF_CBOXBRUSH_MINS = -1;
	static int OFF_CBOXBRUSH_MAXS = -1;
	static int OFF_CBOXBRUSH_SURFIDX = -1;
	static int OFF_NUMCMODELS = -1;
	static int OFF_MAP_CMODELS = -1;
	static int OFF_MAP_PATHNAME = -1;
	static int OFF_EMPTYLEAF = -1;
	static int OFF_SOLIDLEAF = -1;
	static int OFF_NUMVISIBILITY = -1;
	static int OFF_MAP_VISIBILITY = -1;
	static int OFF_NUMAREAS = -1;
	static int OFF_MAP_AREAS = -1;
	static int OFF_NUMAREAPORTALS = -1;
	static int OFF_MAP_AREAPORTALS = -1;

	// darea_t layout
	static int OFF_DAREA_NUMPORTALS = -1;
	static int OFF_DAREA_FIRSTPORTAL = -1;
	static int SZ_DAREA = -1;

	// dareaportal_t layout
	static int OFF_DAP_PORTALKEY = -1;
	static int OFF_DAP_OTHERAREA = -1;
	static int OFF_DAP_FIRSTCLIPVERT = -1;
	static int OFF_DAP_CLIPVERTS = -1;
	static int OFF_DAP_PLANENUM = -1;
	static int SZ_DAP = -1;

	// cbrush_t layout
	static int OFF_CBRUSH_CONTENTS = -1;
	static int OFF_CBRUSH_NUMSIDES = -1;
	static int OFF_CBRUSH_FIRSTBRUSHSIDE = -1;
	static int SZ_CBRUSH = -1;

	// cbrushside_t layout
	static int OFF_CBRUSHSIDE_PLANE = -1;
	static int OFF_CBRUSHSIDE_SURFIDX = -1;
	static int OFF_CBRUSHSIDE_BEVEL = -1;
	static int OFF_CBRUSHSIDE_THIN = -1;
	static int SZ_CBRUSHSIDE = -1;

	// cplane_t layout
	static int OFF_CPLANE_NORMAL = -1;
	static int OFF_CPLANE_DIST = -1;
	static int OFF_CPLANE_TYPE = -1;
	static int SZ_CPLANE = -1;

	// cleaf_t layout
	static int OFF_CLEAF_CONTENTS = -1;
	static int OFF_CLEAF_CLUSTER = -1;
	static int OFF_CLEAF_AREA_FLAGS = -1; // packed: area:9 flags:7 (short)
	static int OFF_CLEAF_FIRSTLEAFBRUSH = -1;
	static int OFF_CLEAF_NUMLEAFBRUSHES = -1;
	static int OFF_CLEAF_DISPLISTSTART = -1;
	static int OFF_CLEAF_DISPCOUNT = -1;
	static int SZ_CLEAF = -1;

	// cnode_t layout
	static int OFF_CNODE_PLANE = -1;
	static int OFF_CNODE_CHILDREN = -1;
	static int SZ_CNODE = -1;

	// cmodel_t layout
	static int OFF_CMODEL_MINS = -1;
	static int OFF_CMODEL_MAXS = -1;
	static int OFF_CMODEL_ORIGIN = -1;
	static int OFF_CMODEL_HEADNODE = -1;
	static int SZ_CMODEL = -1;

	// Cache state (brush AABB + leaf AABB)
	// A brush count past this means g_BSPData is garbage.
	constexpr int kMaxBrushes = 1000000;

	struct BrushCacheEntry
	{
		float mins[3];
		float maxs[3];
		int contents;
		bool valid;
		bool world;
	};

	struct LeafCacheEntry
	{
		float mins[3];
		float maxs[3];
		bool valid;
	};

	static std::vector<BrushCacheEntry> g_brushCache;
	static bool g_brushCacheBuilt = false;
	static std::vector<LeafCacheEntry> g_leafCache;
	// reuse same struct for node AABB
	static std::vector<LeafCacheEntry> g_nodeCache;

	static bool g_leafCacheBuilt = false; // gates both leaf + node caches

	// Guards both caches against the async worker.
	// Reads take the lock, the worker swaps under exclusive lock when done.
	static std::mutex g_brushCacheMutex;
	static std::atomic<bool> g_asyncBuildInProgress {false};
	// No async build from OnMapEnd to OnLevelInit: the engine frees the tables.
	static bool g_mapLive = true;
	// Joined by Shutdown() so the .so unloads without the worker outliving it.
	static std::thread g_asyncBuildThread;

	// brush index -> its cboxbrush_t index (-1 if not a box brush).
	// Lets the plane-accurate accessors fall back to the box AABB for box-optimized brushes,
	// whose cbrush_t sides are stripped / bevel-padded.
	// Main-thread only, rebuilt when the box count changes.
	static std::vector<int> g_brushToBoxIdx;
	// cboxbrush_t index -> owning cbrush index (-1 if none).
	static std::vector<int> g_boxToBrushIdx;
	static int g_boxBrushAuthBuiltFor = -1; // box count these were built for

	static void EnsureBoxBrushAuthSet();
	static int BoxIndexForBrush(int brushIdx);

	// Rebuilt per map. Main-thread only.
	static std::vector<collide::Plane> g_collidePlanes;
	static std::vector<collide::Node> g_collideNodes;
	static std::vector<collide::Leaf> g_collideLeafs;
	static std::vector<uint16_t> g_collideLeafBrushes;
	static collide::Bsp g_collideBsp;
	static bool g_collideBuilt = false;
	static bool g_collideFailed = false;
	static void BuildBrushCache();
	static bool EnsureBrushCache();
	static void BuildLeafCache();
	static void PopulateBrushCache(std::vector<BrushCacheEntry> &out);

	bool Init(IGameConfig *gameconf, char *error, size_t maxlen)
	{
		// Resolve g_BSPData base via Addresses chain.
		void *addr = nullptr;
		if (!gameconf->GetAddress("g_BSPData", &addr) || addr == nullptr)
		{
			snprintf(error, maxlen, "gamedata Address 'g_BSPData' did not resolve.");
			return false;
		}
		g_pBSPData = reinterpret_cast<uint8_t *>(addr);

		// The brush and plane tables and every struct layout are required; the rest disables what reads it.
		if (!GameDataKeys::Read(gameconf,
								{{"off_numplanes", &OFF_NUMPLANES},
								 {"off_map_planes", &OFF_MAP_PLANES},
								 {"off_numbrushsides", &OFF_NUMBRUSHSIDES},
								 {"off_map_brushsides", &OFF_MAP_BRUSHSIDES},
								 {"off_numbrushes", &OFF_NUMBRUSHES},
								 {"off_map_brushes", &OFF_MAP_BRUSHES},
								 {"off_map_pathname", &OFF_MAP_PATHNAME},
								 {"off_emptyleaf", &OFF_EMPTYLEAF},
								 {"off_solidleaf", &OFF_SOLIDLEAF},
								 {"cboxbrush_sizeof", &SZ_CBOXBRUSH},
								 {"cboxbrush_mins", &OFF_CBOXBRUSH_MINS},
								 {"cboxbrush_maxs", &OFF_CBOXBRUSH_MAXS},
								 {"cboxbrush_surfidx", &OFF_CBOXBRUSH_SURFIDX},
								 {"darea_numportals", &OFF_DAREA_NUMPORTALS},
								 {"darea_firstportal", &OFF_DAREA_FIRSTPORTAL},
								 {"darea_sizeof", &SZ_DAREA},
								 {"dareaportal_portalkey", &OFF_DAP_PORTALKEY},
								 {"dareaportal_otherarea", &OFF_DAP_OTHERAREA},
								 {"dareaportal_firstclipvert", &OFF_DAP_FIRSTCLIPVERT},
								 {"dareaportal_clipverts", &OFF_DAP_CLIPVERTS},
								 {"dareaportal_planenum", &OFF_DAP_PLANENUM},
								 {"dareaportal_sizeof", &SZ_DAP},
								 {"cbrush_contents", &OFF_CBRUSH_CONTENTS},
								 {"cbrush_numsides", &OFF_CBRUSH_NUMSIDES},
								 {"cbrush_firstbrushside", &OFF_CBRUSH_FIRSTBRUSHSIDE},
								 {"cbrush_sizeof", &SZ_CBRUSH},
								 {"cbrushside_plane", &OFF_CBRUSHSIDE_PLANE},
								 {"cbrushside_surfidx", &OFF_CBRUSHSIDE_SURFIDX},
								 {"cbrushside_bevel", &OFF_CBRUSHSIDE_BEVEL},
								 {"cbrushside_thin", &OFF_CBRUSHSIDE_THIN},
								 {"cbrushside_sizeof", &SZ_CBRUSHSIDE},
								 {"cplane_normal", &OFF_CPLANE_NORMAL},
								 {"cplane_dist", &OFF_CPLANE_DIST},
								 {"cplane_type", &OFF_CPLANE_TYPE},
								 {"cplane_sizeof", &SZ_CPLANE},
								 {"cleaf_contents", &OFF_CLEAF_CONTENTS},
								 {"cleaf_cluster", &OFF_CLEAF_CLUSTER},
								 {"cleaf_area_flags", &OFF_CLEAF_AREA_FLAGS},
								 {"cleaf_firstleafbrush", &OFF_CLEAF_FIRSTLEAFBRUSH},
								 {"cleaf_numleafbrushes", &OFF_CLEAF_NUMLEAFBRUSHES},
								 {"cleaf_displiststart", &OFF_CLEAF_DISPLISTSTART},
								 {"cleaf_dispcount", &OFF_CLEAF_DISPCOUNT},
								 {"cleaf_sizeof", &SZ_CLEAF},
								 {"cnode_plane", &OFF_CNODE_PLANE},
								 {"cnode_children", &OFF_CNODE_CHILDREN},
								 {"cnode_sizeof", &SZ_CNODE},
								 {"cmodel_mins", &OFF_CMODEL_MINS},
								 {"cmodel_maxs", &OFF_CMODEL_MAXS},
								 {"cmodel_origin", &OFF_CMODEL_ORIGIN},
								 {"cmodel_headnode", &OFF_CMODEL_HEADNODE},
								 {"cmodel_sizeof", &SZ_CMODEL}},
								true, error, maxlen))
		{
			g_pBSPData = nullptr;
			return false;
		}
		GameDataKeys::Read(gameconf,
						   {{"off_numleafbrushes", &OFF_NUMLEAFBRUSHES},
							{"off_map_leafbrushes", &OFF_MAP_LEAFBRUSHES},
							{"off_numleafs", &OFF_NUMLEAFS},
							{"off_map_leafs", &OFF_MAP_LEAFS},
							{"off_numnodes", &OFF_NUMNODES},
							{"off_map_nodes", &OFF_MAP_NODES},
							{"off_map_rootnode", &OFF_MAP_ROOTNODE},
							{"off_numboxbrushes", &OFF_NUMBOXBRUSHES},
							{"off_map_boxbrushes", &OFF_MAP_BOXBRUSHES},
							{"off_numcmodels", &OFF_NUMCMODELS},
							{"off_map_cmodels", &OFF_MAP_CMODELS},
							{"off_numvisibility", &OFF_NUMVISIBILITY},
							{"off_map_visibility", &OFF_MAP_VISIBILITY},
							{"off_numareas", &OFF_NUMAREAS},
							{"off_map_areas", &OFF_MAP_AREAS},
							{"off_numareaportals", &OFF_NUMAREAPORTALS},
							{"off_map_areaportals", &OFF_MAP_AREAPORTALS}},
						   false, error, maxlen);
		return true;
	}

	// The brush and leaf/node AABB caches. Caller holds g_brushCacheMutex.
	static void ClearAabbCaches()
	{
		g_brushCache.clear();
		g_brushCacheBuilt = false;
		g_leafCache.clear();
		g_nodeCache.clear();
		g_leafCacheBuilt = false;
	}

	void Shutdown()
	{
		OnMapEnd();
	}

	static void ClearMapCaches()
	{
		std::lock_guard<std::mutex> lk(g_brushCacheMutex);
		ClearAabbCaches();
		g_brushToBoxIdx.clear();
		g_boxToBrushIdx.clear();
		g_boxBrushAuthBuiltFor = -1;
		g_collideBuilt = false;
		g_collideFailed = false;
	}

	void OnMapEnd()
	{
		g_mapLive = false;
		if (g_asyncBuildThread.joinable())
		{
			g_asyncBuildThread.join();
		}
		ClearMapCaches();
	}

	void OnLevelInit()
	{
		ClearMapCaches();
		g_mapLive = true;
	}

	// Resolve element `idx` of an array whose base pointer lives at tableOff inside g_BSPData.
	// Gates null base, unconfigured offset, bad stride, and [0,count).
	static const uint8_t *TableEntry(int tableOff, int idx, int count, int stride)
	{
		if (!g_pBSPData || tableOff < 0 || stride <= 0 || idx < 0 || idx >= count)
		{
			return nullptr;
		}
		const uint8_t *table = reinterpret_cast<const uint8_t *>(ReadPtr(g_pBSPData, tableOff));
		if (!table)
		{
			return nullptr;
		}
		return table + (size_t)idx * stride;
	}

	// Read a cplane_t's normal + dist from its resolved pointer.
	static void ReadPlane(const uint8_t *plane, float normal[3], float &dist)
	{
		normal[0] = ReadF32(plane, OFF_CPLANE_NORMAL + 0);
		normal[1] = ReadF32(plane, OFF_CPLANE_NORMAL + 4);
		normal[2] = ReadF32(plane, OFF_CPLANE_NORMAL + 8);
		dist = ReadF32(plane, OFF_CPLANE_DIST);
	}

	static const uint8_t *brush_at(int idx)
	{
		return TableEntry(OFF_MAP_BRUSHES, idx, BrushCount(), SZ_CBRUSH);
	}

	static const uint8_t *brushside_at(int idx)
	{
		return TableEntry(OFF_MAP_BRUSHSIDES, idx, BrushSideTableCount(), SZ_CBRUSHSIDE);
	}

	// The cplane_t a brush side points at. nullptr for a null side or plane pointer.
	static const uint8_t *PlaneOf(const uint8_t *side)
	{
		return side ? reinterpret_cast<const uint8_t *>(ReadPtr(side, OFF_CBRUSHSIDE_PLANE)) : nullptr;
	}

	static const uint8_t *leaf_at(int idx)
	{
		return TableEntry(OFF_MAP_LEAFS, idx, LeafCount(), SZ_CLEAF);
	}

	static const uint8_t *node_at(int idx)
	{
		return TableEntry(OFF_MAP_NODES, idx, NodeCount(), SZ_CNODE);
	}

	static const uint8_t *plane_at(int idx)
	{
		return TableEntry(OFF_MAP_PLANES, idx, PlaneCount(), SZ_CPLANE);
	}

	static const uint8_t *cmodel_at(int idx)
	{
		return TableEntry(OFF_MAP_CMODELS, idx, CModelCount(), SZ_CMODEL);
	}

	// CSGO marks box-optimized brushes with numsides == 0xFFFF and strips their planar sides
	// (the real solid is in the cboxbrush_t table).
	// Reading that count verbatim would loop 65535 times over the shared brushside array.
	// Treat the sentinel (or any count past the global side table) as "no usable sides"
	// so callers fall back to the box table / brush AABB cache.
	static uint16_t BrushSideCount(const uint8_t *b)
	{
		uint16_t numsides = ReadU16(b, OFF_CBRUSH_NUMSIDES);
		int total = BrushSideTableCount();
		if (numsides == 0xFFFF || (total > 0 && (int)numsides > total))
		{
			return 0;
		}
		return numsides;
	}

	// Resolve brush `brushIdx`'s side `sideIdx` (0-based within the brush).
	static const uint8_t *brushside_for(int brushIdx, int sideIdx)
	{
		const uint8_t *b = brush_at(brushIdx);
		if (!b)
		{
			return nullptr;
		}
		uint16_t numsides = BrushSideCount(b);
		uint16_t first = ReadU16(b, OFF_CBRUSH_FIRSTBRUSHSIDE);
		if (sideIdx < 0 || sideIdx >= (int)numsides)
		{
			return nullptr;
		}
		return brushside_at((int)first + sideIdx);
	}

	static int ReadCount(int off)
	{
		return g_pBSPData && off >= 0 ? ReadI32(g_pBSPData, off) : 0;
	}

	int BrushCount()
	{
		return ReadCount(OFF_NUMBRUSHES);
	}

	int BrushSideTableCount()
	{
		return ReadCount(OFF_NUMBRUSHSIDES);
	}

	int PlaneCount()
	{
		return ReadCount(OFF_NUMPLANES);
	}

	int LeafBrushCount()
	{
		return ReadCount(OFF_NUMLEAFBRUSHES);
	}

	int LeafCount()
	{
		return ReadCount(OFF_NUMLEAFS);
	}

	int NodeCount()
	{
		return ReadCount(OFF_NUMNODES);
	}

	int BoxBrushCount()
	{
		return ReadCount(OFF_NUMBOXBRUSHES);
	}

	int CModelCount()
	{
		return ReadCount(OFF_NUMCMODELS);
	}

	int AreaCount()
	{
		return ReadCount(OFF_NUMAREAS);
	}

	int AreaPortalCount()
	{
		return ReadCount(OFF_NUMAREAPORTALS);
	}

	int ClusterCount()
	{
		if (!g_pBSPData || OFF_MAP_VISIBILITY < 0)
		{
			return 0;
		}
		const uint8_t *vis = reinterpret_cast<const uint8_t *>(ReadPtr(g_pBSPData, OFF_MAP_VISIBILITY));
		if (!vis)
		{
			return 0;
		}
		return ReadI32(vis, 0);
	}

	// Areas / area portals
	static const uint8_t *area_at(int idx)
	{
		return TableEntry(OFF_MAP_AREAS, idx, AreaCount(), SZ_DAREA);
	}

	static const uint8_t *areaportal_at(int idx)
	{
		return TableEntry(OFF_MAP_AREAPORTALS, idx, AreaPortalCount(), SZ_DAP);
	}

	bool AreaInfo(int areaIdx, int &numPortals, int &firstPortal)
	{
		const uint8_t *a = area_at(areaIdx);
		if (!a)
		{
			return false;
		}
		numPortals = ReadI32(a, OFF_DAREA_NUMPORTALS);
		firstPortal = ReadI32(a, OFF_DAREA_FIRSTPORTAL);
		return true;
	}

	bool AreaPortalInfo(int portalIdx, int &portalKey, int &otherArea, int &firstClipVert, int &clipVerts, int &planenum)
	{
		const uint8_t *p = areaportal_at(portalIdx);
		if (!p)
		{
			return false;
		}
		portalKey = (int)ReadU16(p, OFF_DAP_PORTALKEY);
		otherArea = (int)ReadU16(p, OFF_DAP_OTHERAREA);
		firstClipVert = (int)ReadU16(p, OFF_DAP_FIRSTCLIPVERT);
		clipVerts = (int)ReadU16(p, OFF_DAP_CLIPVERTS);
		planenum = ReadI32(p, OFF_DAP_PLANENUM);
		return true;
	}

	// Visibility (PVS)
	int VisRowDecompress(int cluster, uint8_t *outBuf, int maxBytes)
	{
		if (cluster < 0 || !outBuf || maxBytes <= 0 || !g_pBSPData || OFF_MAP_VISIBILITY < 0)
		{
			return 0;
		}
		const uint8_t *vis = reinterpret_cast<const uint8_t *>(ReadPtr(g_pBSPData, OFF_MAP_VISIBILITY));
		if (!vis)
		{
			return 0;
		}
		if (OFF_NUMVISIBILITY < 0)
		{
			return 0; // the blob's size bounds every read
		}
		int visBytes = ReadI32(g_pBSPData, OFF_NUMVISIBILITY);
		int nc = ReadI32(vis, 0);
		if (cluster >= nc || nc > 65536 || 4 + nc * 8 > visBytes) // MAX_MAP_CLUSTERS
		{
			return 0;
		}
		// dvis_t: { int numclusters; int bitofs[numclusters][2]; }
		// bitofs[cluster][0] = byte offset of PVS row from start of vis blob.
		int in = ReadI32(vis, 4 + cluster * 8 + 0);
		if (in < 0)
		{
			return 0;
		}
		int rowBytes = (nc + 7) >> 3;
		return BSPUtil::DecodeVisRow(vis, visBytes, in, outBuf, rowBytes < maxBytes ? rowBytes : maxBytes);
	}

	bool ClustersVisible(int c1, int c2)
	{
		if (c1 < 0 || c2 < 0)
		{
			return false;
		}
		int nc = ClusterCount();
		if (nc <= 0 || c1 >= nc || c2 >= nc)
		{
			return false;
		}
		if (c1 == c2)
		{
			return true;
		}
		// MAX_MAP_CLUSTERS = 65536 -> 8192 bytes max row.
		uint8_t row[8192];
		int got = VisRowDecompress(c1, row, (int)sizeof(row));
		int targetByte = c2 >> 3;
		if (got <= targetByte)
		{
			return false;
		}
		return (row[targetByte] & (1 << (c2 & 7))) != 0;
	}

	bool LeavesVisible(int leaf1, int leaf2)
	{
		int c1 = LeafCluster(leaf1);
		int c2 = LeafCluster(leaf2);
		return ClustersVisible(c1, c2);
	}

	// Misc accessors
	int MapPathName(char *buf, int maxlen)
	{
		if (!g_pBSPData || maxlen <= 0)
		{
			return 0;
		}
		return BSPUtil::CopyString(buf, maxlen, reinterpret_cast<const char *>(g_pBSPData + OFF_MAP_PATHNAME), 95);
	}

	int EmptyLeaf()
	{
		return g_pBSPData ? ReadI32(g_pBSPData, OFF_EMPTYLEAF) : -1;
	}

	int SolidLeaf()
	{
		return g_pBSPData ? ReadI32(g_pBSPData, OFF_SOLIDLEAF) : -1;
	}

	bool Ready()
	{
		return (SelfTest() & 0x3) == 0x3;
	}

	int SelfTest()
	{
		int mask = 0;
		if (!g_pBSPData)
		{
			return 0;
		}
		// Bit 0: base resolved + brush count + table look sane.
		int nb = BrushCount();
		if (nb > 0 && nb <= kMaxBrushes && OFF_MAP_BRUSHES >= 0 && ReadPtr(g_pBSPData, OFF_MAP_BRUSHES) != nullptr)
		{
			mask |= 0x1;
		}
		// Bit 1: leaf + node tables present.
		if (LeafCount() > 0 && NodeCount() > 0 && OFF_MAP_LEAFS >= 0 && OFF_MAP_NODES >= 0 && ReadPtr(g_pBSPData, OFF_MAP_LEAFS) != nullptr
			&& ReadPtr(g_pBSPData, OFF_MAP_NODES) != nullptr)
		{
			mask |= 0x2;
		}
		// Bit 2: cboxbrush_t SIMD table present.
		if (BoxBrushCount() > 0 && OFF_MAP_BOXBRUSHES >= 0 && ReadPtr(g_pBSPData, OFF_MAP_BOXBRUSHES) != nullptr)
		{
			mask |= 0x4;
		}
		// Bit 3: visibility blob present.
		if (ClusterCount() > 0)
		{
			mask |= 0x8;
		}
		return mask;
	}

	// Point queries
	int LeafAtPoint(const float pos[3])
	{
		// From the root: children[0] in front of the plane (dist >= 0), else children[1]. A negative child is leaf -1 - child.
		int idx = 0;
		for (int depth = 0; depth < 512; ++depth)
		{
			if (idx < 0)
			{
				return -1 - idx;
			}
			float n[3], d;
			int front, back;
			if (!NodePlane(idx, n, d) || !NodeChildren(idx, front, back))
			{
				return -1;
			}
			idx = pos[0] * n[0] + pos[1] * n[1] + pos[2] * n[2] - d >= 0.0f ? front : back;
		}
		return -1;
	}

	int PointContents(const float pos[3])
	{
		int leaf = LeafAtPoint(pos);
		if (leaf < 0)
		{
			return 0;
		}
		return LeafContents(leaf);
	}

	// Brush accessors
	int BrushContents(int brushIdx)
	{
		const uint8_t *b = brush_at(brushIdx);
		if (!b)
		{
			return 0;
		}
		return ReadI32(b, OFF_CBRUSH_CONTENTS);
	}

	bool BrushBounds(int brushIdx, float mins[3], float maxs[3])
	{
		const uint8_t *b = brush_at(brushIdx);
		if (!b)
		{
			return false;
		}
		uint16_t first = ReadU16(b, OFF_CBRUSH_FIRSTBRUSHSIDE);
		// Box brush: firstbrushside is the cboxbrush_t index. Read directly, this also runs on the async worker.
		if (ReadU16(b, OFF_CBRUSH_NUMSIDES) == 0xFFFF)
		{
			return BoxBrushBounds((int)first, mins, maxs);
		}
		uint16_t numsides = BrushSideCount(b);
		if (numsides == 0)
		{
			return false;
		}

		mins[0] = mins[1] = mins[2] = 1e30f;
		maxs[0] = maxs[1] = maxs[2] = -1e30f;

		for (uint16_t i = 0; i < numsides; ++i)
		{
			const uint8_t *plane = PlaneOf(brushside_at(first + i));
			if (!plane)
			{
				continue;
			}
			float n[3], d;
			ReadPlane(plane, n, d);
			float nx = n[0], ny = n[1], nz = n[2];
			// Exact axial planes only: vbsp bevels give every brush all six, and a near-axial slope's dist is not a bound.
			if (nx == 1.0f)
			{
				if (d > maxs[0])
				{
					maxs[0] = d;
				}
			}
			if (nx == -1.0f)
			{
				if (-d < mins[0])
				{
					mins[0] = -d;
				}
			}
			if (ny == 1.0f)
			{
				if (d > maxs[1])
				{
					maxs[1] = d;
				}
			}
			if (ny == -1.0f)
			{
				if (-d < mins[1])
				{
					mins[1] = -d;
				}
			}
			if (nz == 1.0f)
			{
				if (d > maxs[2])
				{
					maxs[2] = d;
				}
			}
			if (nz == -1.0f)
			{
				if (-d < mins[2])
				{
					mins[2] = -d;
				}
			}
		}
		for (int i = 0; i < 3; ++i)
		{
			if (mins[i] > maxs[i])
			{
				return false;
			}
		}
		return true;
	}

	bool IsBoxBrush(int brushIdx)
	{
		return BoxIndexForBrush(brushIdx) >= 0;
	}

	int BrushSideCount(int brushIdx)
	{
		const uint8_t *b = brush_at(brushIdx);
		if (!b)
		{
			return -1;
		}
		return (int)BrushSideCount(b);
	}

	// Raw cbrush_t header, UNCLAMPED. Diagnostic for brushes that read as sideless.
	// rawNumSides == 0xFFFF (65535) marks a CSGO box-optimized brush (real solid in the cboxbrush_t table).
	// A small count whose firstSide+count overruns BrushSideTableCount() means the cbrush offsets are wrong for this map.
	// Returns false if brushIdx invalid.
	bool BrushRaw(int brushIdx, int &rawNumSides, int &firstSide, int &contents)
	{
		const uint8_t *b = brush_at(brushIdx);
		if (!b)
		{
			return false;
		}
		rawNumSides = (int)ReadU16(b, OFF_CBRUSH_NUMSIDES);
		firstSide = (int)ReadU16(b, OFF_CBRUSH_FIRSTBRUSHSIDE);
		contents = ReadI32(b, OFF_CBRUSH_CONTENTS);
		return true;
	}

	bool BrushSidePlane(int brushIdx, int sideIdx, float normal[3], float &dist)
	{
		const uint8_t *plane = PlaneOf(brushside_for(brushIdx, sideIdx));
		if (!plane)
		{
			return false;
		}
		ReadPlane(plane, normal, dist);
		return true;
	}

	int BrushSideBevel(int brushIdx, int sideIdx)
	{
		const uint8_t *side = brushside_for(brushIdx, sideIdx);
		if (!side)
		{
			return -1;
		}
		return (int)*(side + OFF_CBRUSHSIDE_BEVEL); // byte read
	}

	int BrushSideThin(int brushIdx, int sideIdx)
	{
		const uint8_t *side = brushside_for(brushIdx, sideIdx);
		if (!side)
		{
			return -1;
		}
		return (int)*(side + OFF_CBRUSHSIDE_THIN);
	}

	int BrushSideTexData(int brushIdx, int sideIdx)
	{
		const uint8_t *side = brushside_for(brushIdx, sideIdx);
		if (!side)
		{
			return -1;
		}
		uint16_t surf = ReadU16(side, OFF_CBRUSHSIDE_SURFIDX);
		return surf == 0xFFFF ? -1 : (int)surf; // SURFACE_INDEX_INVALID
	}

	int BrushSidePlaneIndex(int brushIdx, int sideIdx)
	{
		const uint8_t *side = brushside_for(brushIdx, sideIdx);
		if (!side || !g_pBSPData || OFF_MAP_PLANES < 0 || SZ_CPLANE <= 0)
		{
			return -1;
		}
		const uint8_t *plane = PlaneOf(side);
		const uint8_t *base = reinterpret_cast<const uint8_t *>(ReadPtr(g_pBSPData, OFF_MAP_PLANES));
		if (!plane || !base || plane < base)
		{
			return -1;
		}
		auto delta = plane - base;
		if (delta % SZ_CPLANE != 0)
		{
			return -1; // pointer doesn't land on a map_planes entry
		}
		int idx = (int)(delta / SZ_CPLANE);
		if (idx < 0 || idx >= PlaneCount())
		{
			return -1;
		}
		return idx;
	}

	// Leaf accessors
	int LeafBrushes(int leafIdx, const uint16_t *&list)
	{
		const uint8_t *leaf = leaf_at(leafIdx);
		if (!leaf || OFF_MAP_LEAFBRUSHES < 0)
		{
			return -1;
		}
		const uint16_t *table = reinterpret_cast<const uint16_t *>(ReadPtr(g_pBSPData, OFF_MAP_LEAFBRUSHES));
		if (!table)
		{
			return -1;
		}
		uint16_t first = ReadU16(leaf, OFF_CLEAF_FIRSTLEAFBRUSH);
		uint16_t count = ReadU16(leaf, OFF_CLEAF_NUMLEAFBRUSHES);
		if ((int)first + (int)count > LeafBrushCount())
		{
			return -1;
		}
		list = table + first;
		return (int)count;
	}

	void ModelBrushes(int model, std::vector<int> &out)
	{
		const uint8_t *m = cmodel_at(model);
		if (!m)
		{
			return;
		}
		std::vector<char> seen((size_t)(std::max)(0, BrushCount()));
		std::vector<int> stack = {ReadI32(m, OFF_CMODEL_HEADNODE)};
		while (!stack.empty())
		{
			int n = stack.back();
			stack.pop_back();
			if (n < 0)
			{
				const uint16_t *list = nullptr;
				int k = LeafBrushes(-1 - n, list);
				for (int i = 0; i < k; ++i)
				{
					if (list[i] < seen.size() && !seen[list[i]])
					{
						seen[list[i]] = 1;
						out.push_back(list[i]);
					}
				}
				continue;
			}
			int l, r;
			if (NodeChildren(n, l, r))
			{
				stack.push_back(l);
				stack.push_back(r);
			}
		}
	}

	int LeafContents(int leafIdx)
	{
		const uint8_t *leaf = leaf_at(leafIdx);
		if (!leaf)
		{
			return 0;
		}
		return ReadI32(leaf, OFF_CLEAF_CONTENTS);
	}

	int LeafCluster(int leafIdx)
	{
		const uint8_t *leaf = leaf_at(leafIdx);
		if (!leaf)
		{
			return -1;
		}
		return (int)ReadI16(leaf, OFF_CLEAF_CLUSTER);
	}

	int LeafArea(int leafIdx)
	{
		const uint8_t *leaf = leaf_at(leafIdx);
		if (!leaf)
		{
			return -1;
		}
		uint16_t v = ReadU16(leaf, OFF_CLEAF_AREA_FLAGS);
		return (int)(v & 0x1FF); // low 9 bits = area
	}

	int LeafFlags(int leafIdx)
	{
		const uint8_t *leaf = leaf_at(leafIdx);
		if (!leaf)
		{
			return -1;
		}
		uint16_t v = ReadU16(leaf, OFF_CLEAF_AREA_FLAGS);
		return (int)((v >> 9) & 0x7F); // high 7 bits = flags
	}

	int LeafDispListStart(int leafIdx)
	{
		const uint8_t *leaf = leaf_at(leafIdx);
		if (!leaf)
		{
			return -1;
		}
		return (int)ReadU16(leaf, OFF_CLEAF_DISPLISTSTART);
	}

	int LeafDispCount(int leafIdx)
	{
		const uint8_t *leaf = leaf_at(leafIdx);
		if (!leaf)
		{
			return -1;
		}
		return (int)ReadU16(leaf, OFF_CLEAF_DISPCOUNT);
	}

	bool LeafBounds(int leafIdx, float mins[3], float maxs[3])
	{
		if (leafIdx < 0 || leafIdx >= LeafCount())
		{
			return false;
		}
		// Build leaf cache lazily under lock. Independent of brush cache:
		// walks BSP tree from root and splits AABB on axis-aligned planes.
		std::lock_guard<std::mutex> lk(g_brushCacheMutex);
		if (!g_leafCacheBuilt)
		{
			BuildLeafCache();
		}
		if (!g_leafCacheBuilt || (size_t)leafIdx >= g_leafCache.size())
		{
			return false;
		}
		const LeafCacheEntry &le = g_leafCache[leafIdx];
		if (!le.valid)
		{
			return false;
		}
		memcpy(mins, le.mins, 12);
		memcpy(maxs, le.maxs, 12);
		return true;
	}

	bool NodeBounds(int nodeIdx, float mins[3], float maxs[3])
	{
		if (nodeIdx < 0 || nodeIdx >= NodeCount())
		{
			return false;
		}
		std::lock_guard<std::mutex> lk(g_brushCacheMutex);
		if (!g_leafCacheBuilt)
		{
			BuildLeafCache();
		}
		if (!g_leafCacheBuilt || (size_t)nodeIdx >= g_nodeCache.size())
		{
			return false;
		}
		const LeafCacheEntry &ne = g_nodeCache[nodeIdx];
		if (!ne.valid)
		{
			return false;
		}
		memcpy(mins, ne.mins, 12);
		memcpy(maxs, ne.maxs, 12);
		return true;
	}

	// Node accessors (manual BSP walking)
	bool NodePlane(int nodeIdx, float normal[3], float &dist)
	{
		const uint8_t *node = node_at(nodeIdx);
		if (!node)
		{
			return false;
		}
		const uint8_t *plane = reinterpret_cast<const uint8_t *>(ReadPtr(node, OFF_CNODE_PLANE));
		if (!plane)
		{
			return false;
		}
		ReadPlane(plane, normal, dist);
		return true;
	}

	bool NodeChildren(int nodeIdx, int &leftChild, int &rightChild)
	{
		const uint8_t *node = node_at(nodeIdx);
		if (!node)
		{
			return false;
		}
		leftChild = ReadI32(node, OFF_CNODE_CHILDREN + 0);
		rightChild = ReadI32(node, OFF_CNODE_CHILDREN + 4);
		return true;
	}

	// Plane table access
	bool PlaneAt(int planeIdx, float normal[3], float &dist)
	{
		const uint8_t *plane = plane_at(planeIdx);
		if (!plane)
		{
			return false;
		}
		ReadPlane(plane, normal, dist);
		return true;
	}

	int PlaneType(int planeIdx)
	{
		const uint8_t *plane = plane_at(planeIdx);
		return plane ? (int)plane[OFF_CPLANE_TYPE] : -1;
	}

	// Submodel (cmodel_t) accessors.
	bool CModelBounds(int idx, float mins[3], float maxs[3])
	{
		const uint8_t *m = cmodel_at(idx);
		if (!m)
		{
			return false;
		}
		mins[0] = ReadF32(m, OFF_CMODEL_MINS + 0);
		mins[1] = ReadF32(m, OFF_CMODEL_MINS + 4);
		mins[2] = ReadF32(m, OFF_CMODEL_MINS + 8);
		maxs[0] = ReadF32(m, OFF_CMODEL_MAXS + 0);
		maxs[1] = ReadF32(m, OFF_CMODEL_MAXS + 4);
		maxs[2] = ReadF32(m, OFF_CMODEL_MAXS + 8);
		return true;
	}

	bool CModelOrigin(int idx, float origin[3])
	{
		const uint8_t *m = cmodel_at(idx);
		if (!m)
		{
			return false;
		}
		origin[0] = ReadF32(m, OFF_CMODEL_ORIGIN + 0);
		origin[1] = ReadF32(m, OFF_CMODEL_ORIGIN + 4);
		origin[2] = ReadF32(m, OFF_CMODEL_ORIGIN + 8);
		return true;
	}

	int CModelHeadnode(int idx)
	{
		const uint8_t *m = cmodel_at(idx);
		if (!m)
		{
			return -1;
		}
		return ReadI32(m, OFF_CMODEL_HEADNODE);
	}

	// Box brush (cboxbrush_t) accessors - SIMD-optimized axis-aligned brushes.
	static const uint8_t *boxbrush_at(int idx)
	{
		return TableEntry(OFF_MAP_BOXBRUSHES, idx, BoxBrushCount(), SZ_CBOXBRUSH);
	}

	bool BoxBrushBounds(int idx, float mins[3], float maxs[3])
	{
		const uint8_t *b = boxbrush_at(idx);
		if (!b)
		{
			return false;
		}
		mins[0] = ReadF32(b, OFF_CBOXBRUSH_MINS + 0);
		mins[1] = ReadF32(b, OFF_CBOXBRUSH_MINS + 4);
		mins[2] = ReadF32(b, OFF_CBOXBRUSH_MINS + 8);
		maxs[0] = ReadF32(b, OFF_CBOXBRUSH_MAXS + 0);
		maxs[1] = ReadF32(b, OFF_CBOXBRUSH_MAXS + 4);
		maxs[2] = ReadF32(b, OFF_CBOXBRUSH_MAXS + 8);
		return true;
	}

	int BoxBrushOriginalBrush(int idx)
	{
		if (idx < 0)
		{
			return -1;
		}
		EnsureBoxBrushAuthSet();
		if (idx >= (int)g_boxToBrushIdx.size())
		{
			return -1;
		}
		return g_boxToBrushIdx[idx];
	}

	bool BoxBrushSurfaceIndex(int idx, int outSurf[6])
	{
		const uint8_t *b = boxbrush_at(idx);
		if (!b)
		{
			return false;
		}
		for (int i = 0; i < 6; ++i)
		{
			uint16_t surf = ReadU16(b, OFF_CBOXBRUSH_SURFIDX + i * 2);
			outSurf[i] = surf == 0xFFFF ? -1 : (int)surf; // SURFACE_INDEX_INVALID
		}
		return true;
	}

	int BoxBrushContents(int idx)
	{
		int orig = BoxBrushOriginalBrush(idx);
		if (orig < 0)
		{
			return 0;
		}
		return BrushContents(orig);
	}

	// Build the cbrush -> isBoxBrush / cboxbrush-index maps from the CBRUSH side.
	// A box-optimized cbrush is marked numsides == 0xFFFF and its firstbrushside field is repurposed as the cboxbrush_t index
	// (NOT a brushside index), that is the cbrush -> box link.
	// cboxbrush_t has no link back, so the box -> cbrush map is inverted here.
	static void EnsureBoxBrushAuthSet()
	{
		int nbox = BoxBrushCount();
		if (g_boxBrushAuthBuiltFor == nbox)
		{
			return;
		}
		int nbrush = BrushCount();
		g_brushToBoxIdx.assign(nbrush > 0 ? nbrush : 0, -1);
		g_boxToBrushIdx.assign(nbox > 0 ? nbox : 0, -1);
		for (int i = 0; i < nbrush; ++i)
		{
			const uint8_t *b = brush_at(i);
			if (!b)
			{
				continue;
			}
			if (ReadU16(b, OFF_CBRUSH_NUMSIDES) != 0xFFFF)
			{
				continue; // not box-optimized
			}
			int boxIdx = (int)ReadU16(b, OFF_CBRUSH_FIRSTBRUSHSIDE);
			if (boxIdx >= 0 && boxIdx < nbox)
			{
				g_brushToBoxIdx[i] = boxIdx;
				g_boxToBrushIdx[boxIdx] = i;
			}
		}
		g_boxBrushAuthBuiltFor = nbox;
	}

	// cboxbrush_t index for a brush index, or -1 if the brush is not box-optimized.
	static int BoxIndexForBrush(int brushIdx)
	{
		if (brushIdx < 0)
		{
			return -1;
		}
		EnsureBoxBrushAuthSet();
		if (brushIdx >= (int)g_brushToBoxIdx.size())
		{
			return -1;
		}
		return g_brushToBoxIdx[brushIdx];
	}

	// Exact brush geometry / collision (plane-accurate)
	namespace
	{
		inline float DotV(const float a[3], const float b[3])
		{
			return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		}

		inline double DotD(const double a[3], const double b[3])
		{
			return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		}

		inline void CrossD(const double a[3], const double b[3], double o[3])
		{
			o[0] = a[1] * b[2] - a[2] * b[1];
			o[1] = a[2] * b[0] - a[0] * b[2];
			o[2] = a[0] * b[1] - a[1] * b[0];
		}

		inline void NormD(double a[3])
		{
			double l = std::sqrt(DotD(a, a));
			if (l > 1e-12)
			{
				a[0] /= l;
				a[1] /= l;
				a[2] /= l;
			}
		}

		// Resolve a brush's side count / first side + header pointer. nullptr if invalid.
		const uint8_t *brush_sides(int brushIdx, uint16_t &numsides, uint16_t &first)
		{
			const uint8_t *b = brush_at(brushIdx);
			if (!b)
			{
				return nullptr;
			}
			numsides = BrushSideCount(b);
			first = ReadU16(b, OFF_CBRUSH_FIRSTBRUSHSIDE);
			return b;
		}

		// Read side k's plane normal+dist (k is brush-relative). false if unresolved.
		bool side_plane(uint16_t first, int k, float n[3], float &d)
		{
			const uint8_t *plane = PlaneOf(brushside_at((int)first + k));
			if (!plane)
			{
				return false;
			}
			ReadPlane(plane, n, d);
			return true;
		}
	} // namespace

	bool PointInBrush(int brushIdx, const float pos[3])
	{
		// Box-optimized brushes have stripped/bevel-padded sides, so their planes are not usable.
		// Their solid IS the SIMD box AABB, test against that directly.
		int bi = BoxIndexForBrush(brushIdx);
		if (bi >= 0)
		{
			float mn[3], mx[3];
			if (!BoxBrushBounds(bi, mn, mx))
			{
				return false;
			}
			return pos[0] >= mn[0] && pos[0] <= mx[0] && pos[1] >= mn[1] && pos[1] <= mx[1] && pos[2] >= mn[2] && pos[2] <= mx[2];
		}
		uint16_t numsides, first;
		if (!brush_sides(brushIdx, numsides, first) || numsides == 0)
		{
			return false;
		}
		for (uint16_t i = 0; i < numsides; ++i)
		{
			float n[3], d;
			if (!side_plane(first, i, n, d))
			{
				return false;
			}
			if (DotV(n, pos) - d > 0.0f)
			{
				return false; // strictly in front of a side -> outside
			}
		}
		return true;
	}

	int PointContentsBrushes(const float pos[3])
	{
		int leaf = LeafAtPoint(pos);
		if (leaf < 0)
		{
			return 0;
		}
		const uint16_t *brushes = nullptr;
		int n = LeafBrushes(leaf, brushes);
		int contents = 0;
		for (int i = 0; i < n; ++i)
		{
			if (PointInBrush(brushes[i], pos))
			{
				contents |= BrushContents(brushes[i]);
			}
		}
		return contents;
	}

	bool BrushColumnSpan(int brushIdx, float x, float y, float &zMin, float &zMax)
	{
		// Box-optimized brush:
		// authoritative extent is the SIMD box AABB (an axis box is exactly its AABB), not the stripped cbrush_t planes.
		int bi = BoxIndexForBrush(brushIdx);
		if (bi >= 0)
		{
			float mn[3], mx[3];
			if (!BoxBrushBounds(bi, mn, mx))
			{
				return false;
			}
			// 0.1u XY slack mirrors FindBrushPairAtSeam's containment tolerance.
			if (x < mn[0] - 0.1f || x > mx[0] + 0.1f || y < mn[1] - 0.1f || y > mx[1] + 0.1f)
			{
				return false;
			}
			zMin = mn[2];
			zMax = mx[2];
			return true;
		}
		uint16_t numsides, first;
		if (!brush_sides(brushIdx, numsides, first) || numsides == 0)
		{
			return false;
		}
		// Line L(t) = (x, y, t).
		// Each side n.L <= d becomes n.z*t <= d - n.x*x - n.y*y.
		float lo = -1e30f, hi = 1e30f;
		for (uint16_t i = 0; i < numsides; ++i)
		{
			float n[3], d;
			if (!side_plane(first, i, n, d))
			{
				return false;
			}
			float rhs = d - n[0] * x - n[1] * y;
			if (n[2] > 1e-6f)
			{
				float t = rhs / n[2]; // upper bound
				if (t < hi)
				{
					hi = t;
				}
			}
			else if (n[2] < -1e-6f)
			{
				float t = rhs / n[2]; // lower bound (divide by negative flips)
				if (t > lo)
				{
					lo = t;
				}
			}
			else
			{
				// Vertical plane: column is outside the XY footprint if rhs < 0.
				// 0.1u slack matches FindBrushPairAtSeam's XY containment tolerance.
				if (rhs < -0.1f)
				{
					return false;
				}
			}
		}
		if (lo > hi)
		{
			return false;
		}
		zMin = lo;
		zMax = hi;
		return true;
	}

	bool BrushTopZAt(int brushIdx, float x, float y, float &z)
	{
		float lo, hi;
		if (!BrushColumnSpan(brushIdx, x, y, lo, hi))
		{
			return false;
		}
		z = hi;
		return true;
	}

	int BrushSideWinding(int brushIdx, int sideIdx, float *outVerts, int maxVerts)
	{
		if (!outVerts || maxVerts <= 0)
		{
			return 0;
		}
		uint16_t numsides, first;
		if (!brush_sides(brushIdx, numsides, first) || numsides == 0)
		{
			return 0;
		}
		if (sideIdx < 0 || sideIdx >= (int)numsides)
		{
			return 0;
		}

		float n[3], d;
		if (!side_plane(first, sideIdx, n, d))
		{
			return 0;
		}

		// Seed a huge quad on the side's plane, oriented by an axis least parallel to the normal,
		// then clip it down by every other side's half-space.
		// In double: a float resolves only ~1/64 unit at this radius.
		double seed[3] = {0, 0, 0};
		int least = 0;
		for (int k = 1; k < 3; ++k)
		{
			if (std::fabs(n[k]) < std::fabs(n[least]))
			{
				least = k;
			}
		}
		seed[least] = 1.0;
		const double nd[3] = {n[0], n[1], n[2]};
		double right[3], up[3];
		CrossD(seed, nd, right);
		NormD(right);
		CrossD(nd, right, up);
		NormD(up);

		const double R = 131072.0; // > 4 * MAX_COORD (32768) to span any CSGO map
		double center[3] = {nd[0] * d, nd[1] * d, nd[2] * d};

		struct V3
		{
			double v[3];
		};

		std::vector<V3> poly;
		poly.reserve(8);
		for (int s = 0; s < 4; ++s)
		{
			// corners: (-,-), (+,-), (+,+), (-,+) about center in (right, up)
			double sr = (s == 1 || s == 2) ? R : -R;
			double su = (s >= 2) ? R : -R;
			V3 p;
			for (int k = 0; k < 3; ++k)
			{
				p.v[k] = center[k] + right[k] * sr + up[k] * su;
			}
			poly.push_back(p);
		}

		// Clip by each other side: keep the part with normal.p - dist <= 0.
		for (uint16_t j = 0; j < numsides && !poly.empty(); ++j)
		{
			if (j == (uint16_t)sideIdx)
			{
				continue;
			}
			float nj[3], dj;
			if (!side_plane(first, j, nj, dj))
			{
				continue;
			}
			const double njd[3] = {nj[0], nj[1], nj[2]};
			std::vector<V3> out;
			out.reserve(poly.size() + 1);
			size_t cnt = poly.size();
			for (size_t a = 0; a < cnt; ++a)
			{
				const V3 &A = poly[a];
				const V3 &B = poly[(a + 1) % cnt];
				double da = DotD(njd, A.v) - dj;
				double db = DotD(njd, B.v) - dj;
				if (da <= 0.0)
				{
					out.push_back(A);
				}
				if ((da <= 0.0) != (db <= 0.0))
				{
					double t = da / (da - db);
					V3 p;
					for (int k = 0; k < 3; ++k)
					{
						p.v[k] = A.v[k] + t * (B.v[k] - A.v[k]);
					}
					out.push_back(p);
				}
			}
			poly.swap(out);
			if (poly.size() > 256) // pathological, bail to avoid runaway
			{
				break;
			}
		}

		for (size_t i = 0; i < poly.size() && (int)i < maxVerts; ++i)
		{
			outVerts[i * 3 + 0] = (float)poly[i].v[0];
			outVerts[i * 3 + 1] = (float)poly[i].v[1];
			outVerts[i * 3 + 2] = (float)poly[i].v[2];
		}
		return (int)poly.size();
	}

	int BrushClipBox(int brushIdx, const float start[3], const float end[3], const float mins[3], const float maxs[3], float &fraction,
					 float normal[3], bool &startSolid)
	{
		fraction = 1.0f;
		normal[0] = normal[1] = normal[2] = 0.0f;
		startSolid = false;

		collide::Ray ray = collide::MakeRay(start, end, mins, maxs);
		collide::Trace tr;
		collide::ClearTrace(tr);

		int bi = BoxIndexForBrush(brushIdx);
		if (bi >= 0)
		{
			float mn[3], mx[3];
			if (!BoxBrushBounds(bi, mn, mx))
			{
				return -1;
			}
			static const uint16_t noSurfaces[6] = {collide::NULL_SURFACE, collide::NULL_SURFACE, collide::NULL_SURFACE,
												   collide::NULL_SURFACE, collide::NULL_SURFACE, collide::NULL_SURFACE};
			collide::ClipBoxToBoxBrush(ray, tr, mn, mx, noSurfaces, 1);
		}
		else
		{
			uint16_t numsides, first;
			if (!brush_sides(brushIdx, numsides, first) || numsides == 0)
			{
				return -1;
			}
			std::vector<collide::Plane> planes(numsides);
			std::vector<collide::Side> sides(numsides);
			for (uint16_t i = 0; i < numsides; ++i)
			{
				if (!side_plane(first, i, planes[i].normal, planes[i].dist))
				{
					return -1;
				}
				sides[i].plane = &planes[i];
				sides[i].surfaceIndex = collide::NULL_SURFACE;
				sides[i].bevel = BrushSideBevel(brushIdx, i) == 1;
			}
			if (ray.isPoint)
			{
				collide::ClipRayToBrush(ray, tr, sides.data(), numsides, 1);
			}
			else
			{
				collide::ClipBoxToBrush(ray, tr, sides.data(), numsides, 1);
			}
		}

		startSolid = tr.startSolid;
		fraction = tr.fraction;
		if (startSolid)
		{
			return 1;
		}
		if (fraction < 1.0f)
		{
			normal[0] = tr.plane.normal[0];
			normal[1] = tr.plane.normal[1];
			normal[2] = tr.plane.normal[2];
			return 1;
		}
		return 0;
	}

	static const collide::Bsp *BuildCollideBsp();

	const collide::Bsp *CollideBsp()
	{
		if (g_collideBuilt)
		{
			return &g_collideBsp;
		}
		if (g_collideFailed)
		{
			return nullptr;
		}
		const collide::Bsp *bsp = BuildCollideBsp();
		g_collideFailed = bsp == nullptr;
		return bsp;
	}

	static const collide::Bsp *BuildCollideBsp()
	{
		int numNodes = NodeCount(), numLeafs = LeafCount();
		if (!g_pBSPData || numNodes <= 0 || numLeafs <= 0 || OFF_MAP_ROOTNODE < 0 || OFF_MAP_NODES < 0)
		{
			return nullptr;
		}
		// The movement walk starts at map_rootnode, the accessors index map_nodes.
		if (ReadPtr(g_pBSPData, OFF_MAP_ROOTNODE) != ReadPtr(g_pBSPData, OFF_MAP_NODES))
		{
			return nullptr;
		}
		g_collidePlanes.assign(numNodes, collide::Plane {});
		g_collideNodes.assign(numNodes, collide::Node {});
		for (int i = 0; i < numNodes; ++i)
		{
			collide::Plane &plane = g_collidePlanes[i];
			collide::Node &node = g_collideNodes[i];
			if (!NodePlane(i, plane.normal, plane.dist) || !NodeChildren(i, node.children[0], node.children[1]))
			{
				return nullptr;
			}
			// collide's walks index with these unchecked.
			for (int child : node.children)
			{
				if (child >= numNodes || -1 - child >= numLeafs)
				{
					return nullptr;
				}
			}
			node.plane = &plane;
		}
		int numBrushes = BrushCount();
		g_collideLeafs.assign(numLeafs, collide::Leaf {});
		g_collideLeafBrushes.clear();
		for (int i = 0; i < numLeafs; ++i)
		{
			const uint16_t *brushes = nullptr;
			int n = LeafBrushes(i, brushes);
			if (n < 0 || g_collideLeafBrushes.size() + n > 65536 || std::any_of(brushes, brushes + n, [&](uint16_t b) { return b >= numBrushes; }))
			{
				return nullptr;
			}
			collide::Leaf &leaf = g_collideLeafs[i];
			leaf.contents = LeafContents(i);
			leaf.firstLeafBrush = (uint16_t)g_collideLeafBrushes.size();
			leaf.numLeafBrushes = (uint16_t)n;
			g_collideLeafBrushes.insert(g_collideLeafBrushes.end(), brushes, brushes + n);
		}
		g_collideBsp = collide::Bsp {g_collideNodes.data(), g_collideLeafs.data(), g_collideLeafBrushes.data(), numBrushes, nullptr, nullptr, 0};
		g_collideBuilt = true;
		return &g_collideBsp;
	}

	void WorldBrushesInBox(const float mins[3], const float maxs[3], int contentsMask, std::vector<int> &out)
	{
		out.clear();
		std::lock_guard<std::mutex> lk(g_brushCacheMutex);
		EnsureBrushCache();
		for (int i = 0; i < (int)g_brushCache.size(); ++i)
		{
			const BrushCacheEntry &e = g_brushCache[i];
			if (e.valid && e.world && (e.contents & contentsMask) && e.mins[0] <= maxs[0] && e.maxs[0] >= mins[0] && e.mins[1] <= maxs[1]
				&& e.maxs[1] >= mins[1] && e.mins[2] <= maxs[2] && e.maxs[2] >= mins[2])
			{
				out.push_back(i);
			}
		}
	}

	int FindBrushWithContents(int startIdx, int contents)
	{
		int n = BrushCount();
		for (int i = startIdx < 0 ? 0 : startIdx; i < n; ++i)
		{
			if (BrushContents(i) & contents)
			{
				return i;
			}
		}
		return -1;
	}

	// "High-level" pixelsurf
	// A box whose XY holds the sample (0.1u slack) and whose top (bottom) is at seamZ is the lower (upper) one, the first of each.
	// True once both are found.
	static bool SeamPairMatch(const float mn[3], const float mx[3], const float samplePos[3], float seamZ, int i, int &outLower, int &outUpper)
	{
		if (samplePos[0] < mn[0] - 0.1f || samplePos[0] > mx[0] + 0.1f || samplePos[1] < mn[1] - 0.1f || samplePos[1] > mx[1] + 0.1f)
		{
			return false;
		}
		float top_diff = mx[2] - seamZ;
		if (top_diff > -0.1f && top_diff < 0.1f && outLower < 0)
		{
			outLower = i;
		}
		float bot_diff = mn[2] - seamZ;
		if (bot_diff > -0.1f && bot_diff < 0.1f && outUpper < 0)
		{
			outUpper = i;
		}
		return outLower >= 0 && outUpper >= 0;
	}

	bool FindBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper)
	{
		outLower = -1;
		outUpper = -1;
		std::lock_guard<std::mutex> lk(g_brushCacheMutex);
		if (!EnsureBrushCache())
		{
			return false;
		}
		for (int i = 0; i < (int)g_brushCache.size(); ++i)
		{
			const BrushCacheEntry &e = g_brushCache[i];
			// A non-solid brush flush with a solid one would hide it: the first match wins.
			if (e.valid && e.world && (e.contents & MASK_PLAYERSOLID) && SeamPairMatch(e.mins, e.maxs, samplePos, seamZ, i, outLower, outUpper))
			{
				return true;
			}
		}
		return false;
	}

	bool FindBoxBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper)
	{
		outLower = -1;
		outUpper = -1;
		EnsureBoxBrushAuthSet();
		std::lock_guard<std::mutex> lk(g_brushCacheMutex);
		if (!EnsureBrushCache())
		{
			return false;
		}
		for (int i = 0, nb = BoxBrushCount(); i < nb; ++i)
		{
			int brush = i < (int)g_boxToBrushIdx.size() ? g_boxToBrushIdx[i] : -1;
			float mn[3], mx[3];
			if (brush >= 0 && brush < (int)g_brushCache.size() && g_brushCache[brush].world && BoxBrushBounds(i, mn, mx)
				&& SeamPairMatch(mn, mx, samplePos, seamZ, i, outLower, outUpper))
			{
				return true;
			}
		}
		return false;
	}

	bool LeafBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper, int &outLeaf, int &outLowerPos, int &outUpperPos)
	{
		outLeaf = -1;
		outLowerPos = -1;
		outUpperPos = -1;
		// Resolve the brush pair (own lock taken inside FindBrushPairAtSeam).
		FindBrushPairAtSeam(samplePos, seamZ, outLower, outUpper);
		if (outLower < 0 || outUpper < 0)
		{
			return false;
		}

		// Sample the leaf just below the seam (inside the lower brush's extent).
		float leafSample[3] = {samplePos[0], samplePos[1], seamZ - 0.5f};
		outLeaf = LeafAtPoint(leafSample);
		if (outLeaf < 0)
		{
			return false;
		}

		// Find each brush's position in the leaf's ordered brush list.
		const uint16_t *brushes = nullptr;
		int n = LeafBrushes(outLeaf, brushes);
		if (n < 0)
		{
			return false;
		}
		for (int i = 0; i < n; ++i)
		{
			if (brushes[i] == outLower && outLowerPos < 0)
			{
				outLowerPos = i;
			}
			if (brushes[i] == outUpper && outUpperPos < 0)
			{
				outUpperPos = i;
			}
		}
		// Surfable ordering: both in this leaf, lower visited first.
		return (outLowerPos >= 0 && outUpperPos >= 0 && outLowerPos < outUpperPos);
	}

	// Populate a brush AABB cache: bounds + contents per brush.
	// Shared by the sync and async builders. Leaves `out` empty (= cache unbuilt) on bad counts.
	static void PopulateBrushCache(std::vector<BrushCacheEntry> &out)
	{
		out.clear();
		int n = BrushCount();
		if (n <= 0 || n > kMaxBrushes)
		{
			return;
		}
		out.resize(n);
		for (int i = 0; i < n; ++i)
		{
			BrushCacheEntry &e = out[i];
			e.valid = BrushBounds(i, e.mins, e.maxs);
			e.contents = e.valid ? BrushContents(i) : 0;
			e.world = false;
		}
		std::vector<int> world;
		ModelBrushes(0, world);
		for (int b : world)
		{
			out[b].world = true;
		}
	}

	static void BuildBrushCache()
	{
		PopulateBrushCache(g_brushCache);
		g_brushCacheBuilt = !g_brushCache.empty();
	}

	// Caller holds g_brushCacheMutex.
	static bool EnsureBrushCache()
	{
		if (!g_brushCacheBuilt || (int)g_brushCache.size() != BrushCount())
		{
			BuildBrushCache();
		}
		return g_brushCacheBuilt;
	}

	// Per-map leaf AABB cache via BSP tree descent.
	// cleaf_t has no bounds, and unioning leafbrush AABBs collapses to the huge world-hull filler brush most leaves reference.
	// Instead walk from root carrying the current AABB, split on axis-aligned node planes, write the box on leaf hit.
	// Oblique planes don't tighten, so leaf bounds are a superset of the true cell.
	static void BuildLeafCache()
	{
		g_leafCache.clear();
		g_nodeCache.clear();
		g_leafCacheBuilt = false;
		int nleaf = LeafCount();
		int nnode = NodeCount();
		if (nleaf <= 0 || nleaf > 200000 || nnode <= 0)
		{
			return;
		}

		// Seed bounds from world cmodel (cmodel[0]).
		float world_mins[3], world_maxs[3];
		if (!CModelBounds(0, world_mins, world_maxs))
		{
			return;
		}

		g_leafCache.resize(nleaf);
		for (LeafCacheEntry &le : g_leafCache)
		{
			le.valid = false;
			le.mins[0] = le.mins[1] = le.mins[2] = 1e30f;
			le.maxs[0] = le.maxs[1] = le.maxs[2] = -1e30f;
		}
		g_nodeCache.resize(nnode);
		for (LeafCacheEntry &ne : g_nodeCache)
		{
			ne.valid = false;
			ne.mins[0] = ne.mins[1] = ne.mins[2] = 1e30f;
			ne.maxs[0] = ne.maxs[1] = ne.maxs[2] = -1e30f;
		}

		struct Frame
		{
			int node;
			float mins[3];
			float maxs[3];
		};

		std::vector<Frame> stack;
		stack.reserve(64);
		Frame root;
		root.node = 0;
		memcpy(root.mins, world_mins, 12);
		memcpy(root.maxs, world_maxs, 12);
		stack.push_back(root);

		while (!stack.empty())
		{
			Frame f = stack.back();
			stack.pop_back();

			if (f.node < 0)
			{
				int leafIdx = -1 - f.node;
				if (leafIdx >= 0 && leafIdx < nleaf)
				{
					LeafCacheEntry &le = g_leafCache[leafIdx];
					memcpy(le.mins, f.mins, 12);
					memcpy(le.maxs, f.maxs, 12);
					le.valid = true;
				}
				continue;
			}
			if (f.node >= nnode)
			{
				continue;
			}

			// Record this node's AABB (the parent-propagated box at this split).
			LeafCacheEntry &ne = g_nodeCache[f.node];
			memcpy(ne.mins, f.mins, 12);
			memcpy(ne.maxs, f.maxs, 12);
			ne.valid = true;

			float normal[3], dist;
			if (!NodePlane(f.node, normal, dist))
			{
				continue;
			}
			int leftChild, rightChild;
			if (!NodeChildren(f.node, leftChild, rightChild))
			{
				continue;
			}

			Frame fr = f;
			fr.node = leftChild;
			Frame bk = f;
			bk.node = rightChild;

			// Tighten on axis-aligned splits.
			// Source PLANE_X/Y/Z always have positive-axis normals, but check sign defensively.
			// Exactly: a near-axial plane's dist is no bound far from the origin.
			for (int ax = 0; ax < 3; ++ax)
			{
				if (normal[ax] == 1.0f || normal[ax] == -1.0f)
				{
					if (normal[ax] > 0.0f)
					{
						if (fr.mins[ax] < dist)
						{
							fr.mins[ax] = dist;
						}
						if (bk.maxs[ax] > dist)
						{
							bk.maxs[ax] = dist;
						}
					}
					else
					{
						float d = -dist;
						if (fr.maxs[ax] > d)
						{
							fr.maxs[ax] = d;
						}
						if (bk.mins[ax] < d)
						{
							bk.mins[ax] = d;
						}
					}
					break;
				}
			}

			stack.push_back(fr);
			stack.push_back(bk);
		}

		g_leafCacheBuilt = true;
	}

	void RebuildCache()
	{
		std::lock_guard<std::mutex> lk(g_brushCacheMutex);
		ClearAabbCaches();
		BuildBrushCache();
	}

	// Off-main-thread cache build.
	// Readers see g_brushCacheBuilt=false until the worker swaps the fresh vector in.
	// A second call mid-build is a no-op.
	void RebuildCacheAsync()
	{
		if (!g_mapLive || g_asyncBuildInProgress.exchange(true))
		{
			return; // already building
		}

		// Join any prior worker that may have completed but not been joined yet.
		if (g_asyncBuildThread.joinable())
		{
			g_asyncBuildThread.join();
		}

		{
			std::lock_guard<std::mutex> lk(g_brushCacheMutex);
			ClearAabbCaches();
		}

		g_asyncBuildThread = std::thread(
			[]
			{
				// Build into a local vector first so readers see no partial state.
				std::vector<BrushCacheEntry> local;
				PopulateBrushCache(local);
				{
					std::lock_guard<std::mutex> lk(g_brushCacheMutex);
					g_brushCache.swap(local);
					g_brushCacheBuilt = !g_brushCache.empty();
				}
				g_asyncBuildInProgress.store(false);
			});
	}

	bool CacheIsBuilding()
	{
		return g_asyncBuildInProgress.load();
	}

} // namespace BSPData
