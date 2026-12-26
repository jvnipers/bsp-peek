#include "bsp_data.h"
#include "bsp_util.h"
#include "collide.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

// BSPData's per-map caches, built from its table accessors.
namespace BSPData
{
	namespace
	{
		// Cache state (brush AABB + leaf AABB)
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

		std::vector<BrushCacheEntry> g_brushCache;
		bool g_brushCacheBuilt = false;
		std::vector<LeafCacheEntry> g_leafCache;
		// reuse same struct for node AABB
		std::vector<LeafCacheEntry> g_nodeCache;

		bool g_leafCacheBuilt = false; // gates both leaf + node caches

		std::unordered_map<int, std::vector<int>> g_modelBrushes;

		// brush index -> its cboxbrush_t index (-1 if not a box brush).
		// Lets the plane-accurate accessors fall back to the box AABB for box-optimized brushes,
		// whose cbrush_t sides are stripped / bevel-padded.
		// Rebuilt when the box count changes.
		std::vector<int> g_brushToBoxIdx;
		// cboxbrush_t index -> owning cbrush index (-1 if none).
		std::vector<int> g_boxToBrushIdx;
		int g_boxBrushAuthBuiltFor = -1; // box count these were built for

		// Rebuilt per map.
		std::vector<collide::Plane> g_collidePlanes;
		std::vector<collide::Node> g_collideNodes;
		std::vector<collide::Leaf> g_collideLeafs;
		std::vector<uint16_t> g_collideLeafBrushes;
		collide::Bsp g_collideBsp;
		bool g_collideBuilt = false;
		bool g_collideFailed = false;
	} // namespace

	void Clear()
	{
		g_brushCache.clear();
		g_brushCacheBuilt = false;
		g_leafCache.clear();
		g_nodeCache.clear();
		g_leafCacheBuilt = false;
		g_modelBrushes.clear();
		g_brushToBoxIdx.clear();
		g_boxToBrushIdx.clear();
		g_boxBrushAuthBuiltFor = -1;
		g_collideBuilt = false;
		g_collideFailed = false;
	}

	namespace
	{
		// Build the cbrush -> isBoxBrush / cboxbrush-index maps from the CBRUSH side.
		// A box-optimized cbrush is marked numsides == 0xFFFF and its firstbrushside field is repurposed as the cboxbrush_t index
		// (NOT a brushside index), that is the cbrush -> box link.
		// cboxbrush_t has no link back, so the box -> cbrush map is inverted here.
		void EnsureBoxBrushAuthSet()
		{
			int nbox = BoxBrushCount();
			if (g_boxBrushAuthBuiltFor == nbox)
			{
				return;
			}
			int nbrush = BrushCount();
			g_brushToBoxIdx.assign(nbrush, -1);
			g_boxToBrushIdx.assign(nbox, -1);
			for (int i = 0; i < nbrush; ++i)
			{
				int numSides, boxIdx, contents;
				if (BrushRaw(i, numSides, boxIdx, contents) && numSides == 0xFFFF && boxIdx < nbox)
				{
					g_brushToBoxIdx[i] = boxIdx;
					g_boxToBrushIdx[boxIdx] = i;
				}
			}
			g_boxBrushAuthBuiltFor = nbox;
		}
	} // namespace

	int BoxIndexForBrush(int brushIdx)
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

	bool IsBoxBrush(int brushIdx)
	{
		return BoxIndexForBrush(brushIdx) >= 0;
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

	const std::vector<int> &ModelBrushes(int model)
	{
		static const std::vector<int> none;
		float mins[3], maxs[3];
		if (!CModelBounds(model, mins, maxs))
		{
			return none;
		}
		auto [entry, added] = g_modelBrushes.try_emplace(model);
		std::vector<int> &out = entry->second;
		if (!added)
		{
			return out;
		}
		std::vector<char> seen((size_t)BrushCount()), nodeSeen((size_t)NodeCount());
		std::vector<int> stack = {CModelHeadnode(model)};
		while (!stack.empty())
		{
			int n = stack.back();
			stack.pop_back();
			// Each node once: a garbage tree can't loop.
			if (n >= (int)nodeSeen.size() || (n >= 0 && nodeSeen[n]++))
			{
				continue;
			}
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
		return out;
	}

	namespace
	{
		// Bounds + contents per brush, empty (= unbuilt) without brushes.
		void BuildBrushCache()
		{
			std::vector<BrushCacheEntry> &out = g_brushCache;
			int n = BrushCount();
			// Lists built for another brush count could index past n.
			g_modelBrushes.clear();
			out.assign(n, BrushCacheEntry {});
			for (int i = 0; i < n; ++i)
			{
				BrushCacheEntry &e = out[i];
				e.valid = BrushBounds(i, e.mins, e.maxs);
				e.contents = e.valid ? BrushContents(i) : 0;
				e.world = false;
			}
			for (int b : ModelBrushes(0))
			{
				out[b].world = true;
			}
			g_brushCacheBuilt = n > 0;
		}

		void EnsureBrushCache()
		{
			if (!g_brushCacheBuilt || (int)g_brushCache.size() != BrushCount())
			{
				BuildBrushCache();
			}
		}

		// Per-map leaf AABB cache via BSP tree descent.
		// cleaf_t has no bounds, and unioning leafbrush AABBs collapses to the huge world-hull filler brush most leaves reference.
		// Instead walk from root carrying the current AABB, split on axis-aligned node planes, write the box on leaf hit.
		// Oblique planes don't tighten, so leaf bounds are a superset of the true cell.
		void BuildLeafCache()
		{
			g_leafCache.clear();
			g_nodeCache.clear();
			g_leafCacheBuilt = false;
			int nleaf = LeafCount();
			int nnode = NodeCount();
			int rootNode = RootNode();
			if (nleaf <= 0 || nnode <= 0 || rootNode < 0)
			{
				return;
			}

			// Seed bounds from world cmodel (cmodel[0]).
			float world_mins[3], world_maxs[3];
			if (!CModelBounds(0, world_mins, world_maxs))
			{
				return;
			}

			g_leafCache.assign(nleaf, LeafCacheEntry {});
			g_nodeCache.assign(nnode, LeafCacheEntry {});

			struct Frame
			{
				int node;
				float mins[3];
				float maxs[3];
			};

			std::vector<Frame> stack;
			std::vector<char> nodeSeen((size_t)nnode);
			stack.reserve(64);
			Frame root;
			root.node = rootNode;
			std::memcpy(root.mins, world_mins, 12);
			std::memcpy(root.maxs, world_maxs, 12);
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
						std::memcpy(le.mins, f.mins, 12);
						std::memcpy(le.maxs, f.maxs, 12);
						le.valid = true;
					}
					continue;
				}
				// Each node once: a garbage tree can't loop.
				if (f.node >= nnode || nodeSeen[f.node]++)
				{
					continue;
				}

				// Record this node's AABB (the parent-propagated box at this split).
				LeafCacheEntry &ne = g_nodeCache[f.node];
				std::memcpy(ne.mins, f.mins, 12);
				std::memcpy(ne.maxs, f.maxs, 12);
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
					if (normal[ax] == 1.0f)
					{
						fr.mins[ax] = (std::max)(fr.mins[ax], dist);
						bk.maxs[ax] = (std::min)(bk.maxs[ax], dist);
					}
					else if (normal[ax] == -1.0f)
					{
						fr.maxs[ax] = (std::min)(fr.maxs[ax], -dist);
						bk.mins[ax] = (std::max)(bk.mins[ax], -dist);
					}
				}

				stack.push_back(fr);
				stack.push_back(bk);
			}

			g_leafCacheBuilt = true;
		}

		// A leaf's or node's box from the tree walk's cache, built on first use, independent of the brush cache.
		bool CachedBounds(const std::vector<LeafCacheEntry> &cache, int idx, float mins[3], float maxs[3])
		{
			if (!g_leafCacheBuilt)
			{
				BuildLeafCache();
			}
			if (!g_leafCacheBuilt || idx < 0 || (size_t)idx >= cache.size() || !cache[idx].valid)
			{
				return false;
			}
			std::memcpy(mins, cache[idx].mins, 12);
			std::memcpy(maxs, cache[idx].maxs, 12);
			return true;
		}
	} // namespace

	bool LeafBounds(int leafIdx, float mins[3], float maxs[3])
	{
		return CachedBounds(g_leafCache, leafIdx, mins, maxs);
	}

	bool NodeBounds(int nodeIdx, float mins[3], float maxs[3])
	{
		return CachedBounds(g_nodeCache, nodeIdx, mins, maxs);
	}

	void WorldBrushesInBox(const float mins[3], const float maxs[3], int contentsMask, std::vector<int> &out)
	{
		out.clear();
		EnsureBrushCache();
		for (int i = 0; i < (int)g_brushCache.size(); ++i)
		{
			const BrushCacheEntry &e = g_brushCache[i];
			if (e.valid && e.world && (e.contents & contentsMask) && BSPUtil::BoxesOverlap(e.mins, e.maxs, mins, maxs))
			{
				out.push_back(i);
			}
		}
	}

	namespace
	{
		const collide::Bsp *BuildCollideBsp()
		{
			int numNodes = NodeCount(), numLeafs = LeafCount();
			// collide's walks start at node 0.
			if (numNodes <= 0 || numLeafs <= 0 || RootNode() != 0)
			{
				return nullptr;
			}
			g_collidePlanes.assign(numNodes, collide::Plane {});
			g_collideNodes.assign(numNodes, collide::Node {});
			std::vector<char> parents((size_t)numNodes);
			for (int i = 0; i < numNodes; ++i)
			{
				collide::Plane &plane = g_collidePlanes[i];
				collide::Node &node = g_collideNodes[i];
				if (!NodePlane(i, plane.normal, plane.dist) || !NodeChildren(i, node.children[0], node.children[1]))
				{
					return nullptr;
				}
				// collide's walks index with these unchecked, and from node 0 they end only on a tree:
				// no node under two parents (a loop back into the walk needs one) and none under node 0's root.
				for (int child : node.children)
				{
					if (child >= numNodes || -1 - child >= numLeafs || child == 0 || (child > 0 && parents[child]++))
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
				if (n < 0 || g_collideLeafBrushes.size() + n > 65536
					|| std::any_of(brushes, brushes + n, [&](uint16_t b) { return b >= numBrushes; }))
				{
					return nullptr;
				}
				collide::Leaf &leaf = g_collideLeafs[i];
				leaf.firstLeafBrush = (uint16_t)g_collideLeafBrushes.size();
				leaf.numLeafBrushes = (uint16_t)n;
				g_collideLeafBrushes.insert(g_collideLeafBrushes.end(), brushes, brushes + n);
			}
			g_collideBsp = collide::Bsp {g_collideNodes.data(), g_collideLeafs.data(), g_collideLeafBrushes.data(), numBrushes};
			g_collideBuilt = true;
			return &g_collideBsp;
		}
	} // namespace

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

	void RebuildCache()
	{
		Clear();
		BuildBrushCache();
	}
} // namespace BSPData
