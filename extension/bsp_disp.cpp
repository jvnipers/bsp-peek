#include "bsp_disp.h"
#include "bsp_file.h"
#include "bsp_lumps.h"
#include "bsp_util.h"
#include "gamedata_keys.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using BSPUtil::BoxesOverlap;
using BSPUtil::DistSqToTri;
using BSPUtil::kNoHit;
using BSPUtil::ReadF32;
using BSPUtil::ReadI32;
using BSPUtil::ReadPtr;
using BSPUtil::ReadU16;
using BSPUtil::TriHeightZXY;
using BSPUtil::Vec3;

namespace BSPDisp
{
	// ENGINE - reads CDispCollTree array from engine process memory
	namespace engine
	{
		// Address-of-globals.
		// The engine rewrites these slots each map load (CMod_LoadDispInfo), so deref at access time.
		// Caching the value at init is a use-after-free once the old map's tree arrays are freed.
		int *g_pTreeCount = nullptr;
		uint8_t **g_ppTreeArrayBase = nullptr;

		int SZ_DISPCOLL_TREE = -1;
		int OFF_TREE_MINS = -1;
		int OFF_TREE_MAXS = -1;
		int OFF_TREE_POWER = -1;
		int OFF_TREE_VERTS_PTR = -1;
		int OFF_TREE_VERTS_CNT = -1;
		int OFF_TREE_TRIS_PTR = -1;
		int OFF_TREE_TRIS_CNT = -1;
		int OFF_TREE_CONTENTS = -1;
		int OFF_TREE_SURFPROPS = -1; // m_nSurfaceProps[4], then $surfacepropalpha
		int SZ_DISPCOLL_TRI = -1;
		int OFF_TRI_INDICES = -1;
		int OFF_TRI_NORMAL = -1; // Vector m_vecNormal within CDispCollTri
		int SZ_VERT = -1;
		constexpr uint16_t TRI_VERT_MASK = 0x1FF; // index_t::uiVert is 9 bits

		// Past MAX_MAP_DISPINFO many times over the global is garbage.
		bool CountSane(int n)
		{
			return n >= 0 && n <= 65536;
		}

		uint8_t *TreeArrayBase()
		{
			return g_ppTreeArrayBase ? *g_ppTreeArrayBase : nullptr;
		}

		// True if the tree has plausible struct fields. Guards against stale memory.
		bool IsTreeSane(const uint8_t *tree)
		{
			int power = ReadI32(tree, OFF_TREE_POWER);
			if (power < 2 || power > 4)
			{
				return false;
			}
			// power 4: 289 verts, 512 tris.
			int vertsCnt = ReadI32(tree, OFF_TREE_VERTS_CNT);
			int trisCnt = ReadI32(tree, OFF_TREE_TRIS_CNT);
			if (vertsCnt <= 0 || vertsCnt > 512 || trisCnt <= 0 || trisCnt > 1024)
			{
				return false;
			}
			// No upper bound: 32-bit srcds on a 64-bit kernel maps memory up to 4 GB.
			uintptr_t vp = reinterpret_cast<uintptr_t>(ReadPtr(tree, OFF_TREE_VERTS_PTR));
			uintptr_t tp = reinterpret_cast<uintptr_t>(ReadPtr(tree, OFF_TREE_TRIS_PTR));
			return vp >= 0x10000 && tp >= 0x10000;
		}

		// nullptr when the reader is down, idx out of range or the tree implausible.
		const uint8_t *TreeAt(int idx)
		{
			const uint8_t *tree = EngineReady() && idx >= 0 && idx < EngineCount() ? TreeArrayBase() + (size_t)idx * SZ_DISPCOLL_TREE : nullptr;
			return tree && IsTreeSane(tree) ? tree : nullptr;
		}

		void ReadTreeAABB(const uint8_t *tree, float mn[3], float mx[3])
		{
			BSPUtil::ReadFloat3(tree, OFF_TREE_MINS, mn);
			BSPUtil::ReadFloat3(tree, OFF_TREE_MAXS, mx);
		}

		// fn(triRec, v0, v1, v2) for every triangle whose indices are in range.
		template<typename F>
		void ForEachTreeTriangle(const uint8_t *tree, F &&fn)
		{
			const uint8_t *vertsPtr = (const uint8_t *)ReadPtr(tree, OFF_TREE_VERTS_PTR);
			int vertsCnt = ReadI32(tree, OFF_TREE_VERTS_CNT);
			const uint8_t *trisPtr = (const uint8_t *)ReadPtr(tree, OFF_TREE_TRIS_PTR);
			int trisCnt = ReadI32(tree, OFF_TREE_TRIS_CNT);
			for (int t = 0; t < trisCnt; t++)
			{
				const uint8_t *triRec = trisPtr + (size_t)t * SZ_DISPCOLL_TRI;
				uint16_t i0 = ReadU16(triRec, OFF_TRI_INDICES + 0) & TRI_VERT_MASK;
				uint16_t i1 = ReadU16(triRec, OFF_TRI_INDICES + 2) & TRI_VERT_MASK;
				uint16_t i2 = ReadU16(triRec, OFF_TRI_INDICES + 4) & TRI_VERT_MASK;
				if (i0 >= vertsCnt || i1 >= vertsCnt || i2 >= vertsCnt)
				{
					continue;
				}
				Vec3 v0, v1, v2;
				std::memcpy(&v0, vertsPtr + (size_t)i0 * SZ_VERT, sizeof(Vec3));
				std::memcpy(&v1, vertsPtr + (size_t)i1 * SZ_VERT, sizeof(Vec3));
				std::memcpy(&v2, vertsPtr + (size_t)i2 * SZ_VERT, sizeof(Vec3));
				fn(triRec, v0, v1, v2);
			}
		}
	} // namespace engine

	// DISK - triangle meshes built from BSPLumps' lumps
	namespace disk
	{
		constexpr int kSizeofDispInfo = 176;
		constexpr int kSizeofDispVert = 20;
		constexpr int kDispOfs_startPos = 0;
		constexpr int kDispOfs_dispVertStart = 12;
		constexpr int kDispOfs_power = 20;
		constexpr int kDispOfs_mapFace = 36;

		// No triangles and an inverted box: an entry that didn't parse.
		struct Displacement
		{
			float mins[3] = {1e30f, 1e30f, 1e30f};
			float maxs[3] = {-1e30f, -1e30f, -1e30f};
			std::vector<Vec3> tris; // 3 a triangle
		};

		std::vector<Displacement> g_disps;
		// The map BSPLumps held when g_disps was built.
		std::string g_builtFor;

		Vec3 ReadVec3(const uint8_t *p)
		{
			Vec3 v;
			std::memcpy(&v, p, sizeof(v));
			return v;
		}

		// The face's 4 corners, starting at the one nearest startPos (builddisp.cpp).
		bool BaseQuadCorners(int faceIdx, const Vec3 &startPos, Vec3 out[4])
		{
			const std::vector<uint8_t> &faces = BSPLumps::Lump(BSPFile::LUMP_FACES);
			const std::vector<uint8_t> &surfedges = BSPLumps::Lump(BSPFile::LUMP_SURFEDGES);
			const std::vector<uint8_t> &edges = BSPLumps::Lump(BSPFile::LUMP_EDGES);
			const std::vector<uint8_t> &verts = BSPLumps::Lump(BSPFile::LUMP_VERTEXES);
			// Divided, not multiplied: size_t is 32 bits on x86.
			if (faceIdx < 0 || (size_t)faceIdx >= faces.size() / BSPFile::kSizeofFace)
			{
				return false;
			}
			const uint8_t *face = faces.data() + (size_t)faceIdx * BSPFile::kSizeofFace;
			int firstedge = ReadI32(face, BSPFile::kFace_FirstEdge);
			int numedges = BSPUtil::ReadI16(face, BSPFile::kFace_NumEdges);
			if (numedges != 4 || firstedge < 0 || (size_t)firstedge + numedges > surfedges.size() / BSPFile::kSizeofSurfedge)
			{
				return false;
			}
			Vec3 quad[4];
			for (int i = 0; i < 4; i++)
			{
				int se = ReadI32(surfedges.data(), (firstedge + i) * BSPFile::kSizeofSurfedge);
				uint32_t e = (uint32_t)(se < 0 ? -(int64_t)se : se);
				if (e >= edges.size() / BSPFile::kSizeofEdge)
				{
					return false;
				}
				uint16_t v = ReadU16(edges.data(), (int)e * BSPFile::kSizeofEdge + (se < 0 ? 2 : 0));
				if (v >= verts.size() / BSPFile::kSizeofVertex)
				{
					return false;
				}
				quad[i] = ReadVec3(verts.data() + (size_t)v * BSPFile::kSizeofVertex);
			}
			int best = 0;
			float bestDistSq = 1e30f;
			for (int i = 0; i < 4; i++)
			{
				float dx = quad[i].x - startPos.x, dy = quad[i].y - startPos.y, dz = quad[i].z - startPos.z;
				float d = dx * dx + dy * dy + dz * dz;
				if (d < bestDistSq)
				{
					bestDistSq = d;
					best = i;
				}
			}
			for (int i = 0; i < 4; i++)
			{
				out[i] = quad[(best + i) & 3];
			}
			return true;
		}

		Vec3 BaseAt(const Vec3 c[4], float u, float v)
		{
			float mu = 1.0f - u, mv = 1.0f - v;
			return {
				mu * mv * c[0].x + u * mv * c[1].x + u * v * c[2].x + mu * v * c[3].x,
				mu * mv * c[0].y + u * mv * c[1].y + u * v * c[2].y + mu * v * c[3].y,
				mu * mv * c[0].z + u * mv * c[1].z + u * v * c[2].z + mu * v * c[3].z,
			};
		}

		void BuildMesh(const Vec3 corners[4], int power, int dispVertStart, Displacement &out)
		{
			const std::vector<uint8_t> &dispVerts = BSPLumps::Lump(BSPFile::LUMP_DISP_VERTS);
			int side = (1 << power) + 1;
			int numVerts = side * side;
			if (dispVertStart < 0 || (size_t)dispVertStart + numVerts > dispVerts.size() / kSizeofDispVert)
			{
				return;
			}
			std::vector<Vec3> grid(numVerts);
			for (int row = 0; row < side; row++)
			{
				for (int col = 0; col < side; col++)
				{
					// builddisp.cpp GenerateDispSurf: row runs corner 0 -> 1, col runs corner 0 -> 3.
					Vec3 base = BaseAt(corners, (float)row / (float)(side - 1), (float)col / (float)(side - 1));
					const uint8_t *dv = dispVerts.data() + (size_t)(dispVertStart + row * side + col) * kSizeofDispVert;
					Vec3 dir = ReadVec3(dv);
					float dist = ReadF32(dv, 12);
					grid[row * side + col] = {base.x + dir.x * dist, base.y + dir.y * dist, base.z + dir.z * dist};
				}
			}
			int cells = side - 1;
			out.tris.reserve((size_t)cells * cells * 6);
			for (int r = 0; r < cells; r++)
			{
				for (int c = 0; c < cells; c++)
				{
					int ndx = r * side + c;
					const Vec3 &v00 = grid[ndx], &v01 = grid[ndx + 1], &v10 = grid[ndx + side], &v11 = grid[ndx + side + 1];
					if (ndx % 2 == 1)
					{
						out.tris.insert(out.tris.end(), {v00, v10, v01, v01, v10, v11});
					}
					else
					{
						out.tris.insert(out.tris.end(), {v00, v10, v11, v00, v11, v01});
					}
				}
			}
			for (const Vec3 &v : out.tris)
			{
				const float p[3] = {v.x, v.y, v.z};
				for (int k = 0; k < 3; ++k)
				{
					out.mins[k] = (std::min)(out.mins[k], p[k]);
					out.maxs[k] = (std::max)(out.maxs[k], p[k]);
				}
			}
		}

		// The meshes of the map BSPLumps holds, built on first use.
		const std::vector<Displacement> &Disps()
		{
			const char *map = BSPLumps::LoadedMap();
			if (!map)
			{
				g_disps.clear();
				g_builtFor.clear();
				return g_disps;
			}
			if (g_builtFor == map)
			{
				return g_disps;
			}
			g_builtFor = map;
			const std::vector<uint8_t> &info = BSPLumps::Lump(BSPFile::LUMP_DISPINFO);
			g_disps.assign(info.size() / kSizeofDispInfo, Displacement {});
			for (size_t i = 0; i < g_disps.size(); i++)
			{
				const uint8_t *di = info.data() + i * kSizeofDispInfo;
				int power = ReadI32(di, kDispOfs_power);
				Vec3 corners[4];
				if (power >= 2 && power <= 4 && BaseQuadCorners(ReadU16(di, kDispOfs_mapFace), ReadVec3(di + kDispOfs_startPos), corners))
				{
					BuildMesh(corners, power, ReadI32(di, kDispOfs_dispVertStart), g_disps[i]);
				}
			}
			return g_disps;
		}
	} // namespace disk

	namespace
	{
		// rec: the engine's CDispCollTri, nullptr for a disk triangle.
		struct Tri
		{
			int disp;
			const Vec3 *v; // 3
			const uint8_t *rec;
		};

		// The engine's stored normal; for a disk triangle (v2 - v0) x (v1 - v0) normalized, as CDispCollTri::CalcPlane.
		Vec3 NormalOf(const Tri &t)
		{
			if (!t.rec)
			{
				return BSPUtil::TriNormal(t.v[0], t.v[2], t.v[1]);
			}
			Vec3 n;
			std::memcpy(&n, t.rec + engine::OFF_TRI_NORMAL, sizeof(n));
			return n;
		}

		// The engine's displacements when ready, else the disk meshes.
		template<typename F>
		void ForEachTri(const float mn[3], const float mx[3], F &&fn)
		{
			if (EngineReady())
			{
				for (int i = 0, n = EngineCount(); i < n; i++)
				{
					const uint8_t *tree = engine::TreeAt(i);
					if (!tree)
					{
						continue;
					}
					float tmn[3], tmx[3];
					engine::ReadTreeAABB(tree, tmn, tmx);
					if (!BoxesOverlap(mn, mx, tmn, tmx))
					{
						continue;
					}
					engine::ForEachTreeTriangle(tree,
												[&](const uint8_t *rec, const Vec3 &v0, const Vec3 &v1, const Vec3 &v2)
												{
													const Vec3 v[3] = {v0, v1, v2};
													fn(Tri {i, v, rec});
												});
				}
				return;
			}
			const std::vector<disk::Displacement> &disps = disk::Disps();
			for (size_t i = 0; i < disps.size(); i++)
			{
				const disk::Displacement &d = disps[i];
				if (!BoxesOverlap(mn, mx, d.mins, d.maxs))
				{
					continue;
				}
				for (size_t t = 0; t + 2 < d.tris.size(); t += 3)
				{
					fn(Tri {(int)i, &d.tris[t], nullptr});
				}
			}
		}

		template<typename F>
		void ForEachHeightAt(float x, float y, F &&fn)
		{
			const float mn[3] = {x, y, -1e30f}, mx[3] = {x, y, 1e30f};
			ForEachTri(mn, mx,
					   [&](const Tri &t)
					   {
						   const Vec3 *v = t.v;
						   if (x < (std::min)({v[0].x, v[1].x, v[2].x}) || x > (std::max)({v[0].x, v[1].x, v[2].x})
							   || y < (std::min)({v[0].y, v[1].y, v[2].y}) || y > (std::max)({v[0].y, v[1].y, v[2].y}))
						   {
							   return;
						   }
						   float z = TriHeightZXY(v[0], v[1], v[2], x, y);
						   if (!std::isnan(z))
						   {
							   fn(t, z);
						   }
					   });
		}

		void Put(float out[3], const Vec3 &v)
		{
			out[0] = v.x;
			out[1] = v.y;
			out[2] = v.z;
		}
	} // namespace

	// API - lifecycle
	bool Init(IGameConfig *gc, char *err, size_t errLen)
	{
		void *count = nullptr, *trees = nullptr;
		if (!gc->GetAddress("g_DispCollTreeCount", &count) || !count || !gc->GetAddress("g_pDispCollTrees", &trees) || !trees)
		{
			std::snprintf(err, errLen, "gamedata Address 'g_DispCollTreeCount' or 'g_pDispCollTrees' did not resolve");
			return false;
		}
		using namespace engine;
		if (!GameDataKeys::Read(gc,
								{{"dispcoll_tree_sizeof", &SZ_DISPCOLL_TREE},
								 {"dispcoll_tree_mins", &OFF_TREE_MINS},
								 {"dispcoll_tree_maxs", &OFF_TREE_MAXS},
								 {"dispcoll_tree_power", &OFF_TREE_POWER},
								 {"dispcoll_tree_verts_ptr", &OFF_TREE_VERTS_PTR},
								 {"dispcoll_tree_verts_cnt", &OFF_TREE_VERTS_CNT},
								 {"dispcoll_tree_tris_ptr", &OFF_TREE_TRIS_PTR},
								 {"dispcoll_tree_tris_cnt", &OFF_TREE_TRIS_CNT},
								 {"dispcoll_tree_contents", &OFF_TREE_CONTENTS},
								 {"dispcoll_tree_surfprops", &OFF_TREE_SURFPROPS},
								 {"dispcoll_tri_sizeof", &SZ_DISPCOLL_TRI},
								 {"dispcoll_tri_indices", &OFF_TRI_INDICES},
								 {"dispcoll_tri_normal", &OFF_TRI_NORMAL},
								 {"dispcoll_vert_stride", &SZ_VERT}},
								true, err, errLen))
		{
			return false;
		}
		if (SZ_DISPCOLL_TREE <= 0 || SZ_DISPCOLL_TRI <= 0 || SZ_VERT <= 0)
		{
			std::snprintf(err, errLen, "gamedata CDispCollTree sizes must be above 0");
			return false;
		}
		g_pTreeCount = reinterpret_cast<int *>(count);
		g_ppTreeArrayBase = reinterpret_cast<uint8_t **>(trees);
		return true;
	}

	void Shutdown()
	{
		engine::g_pTreeCount = nullptr;
		engine::g_ppTreeArrayBase = nullptr;
		Clear();
	}

	void Clear()
	{
		disk::g_disps.clear();
		disk::g_builtFor.clear();
	}

	// API - Engine queries
	bool EngineReady()
	{
		return engine::g_pTreeCount && engine::TreeArrayBase() && EngineCount() > 0;
	}

	bool EngineResolved()
	{
		return engine::g_pTreeCount && engine::CountSane(*engine::g_pTreeCount) && (*engine::g_pTreeCount == 0 || engine::TreeArrayBase());
	}

	int EngineCount()
	{
		int n = engine::g_pTreeCount ? *engine::g_pTreeCount : 0;
		return engine::CountSane(n) ? n : 0;
	}

	bool EngineBounds(int idx, float mins[3], float maxs[3])
	{
		const uint8_t *tree = engine::TreeAt(idx);
		if (!tree)
		{
			return false;
		}
		engine::ReadTreeAABB(tree, mins, maxs);
		return true;
	}

	int EnginePower(int idx)
	{
		const uint8_t *tree = engine::TreeAt(idx);
		return tree ? ReadI32(tree, engine::OFF_TREE_POWER) : -1;
	}

	int EngineContents(int idx)
	{
		const uint8_t *tree = engine::TreeAt(idx);
		return tree ? ReadI32(tree, engine::OFF_TREE_CONTENTS) : 0;
	}

	bool EngineSurfaceProps(int idx, int props[5])
	{
		const uint8_t *tree = engine::TreeAt(idx);
		if (!tree)
		{
			return false;
		}
		// [4] = $surfacepropalpha. The engine leaves it uninitialized unless the material sets it.
		for (int i = 0; i < 5; i++)
		{
			props[i] = BSPUtil::ReadI16(tree, engine::OFF_TREE_SURFPROPS + i * 2);
		}
		return true;
	}

	int EngineVertCount(int idx)
	{
		const uint8_t *tree = engine::TreeAt(idx);
		return tree ? ReadI32(tree, engine::OFF_TREE_VERTS_CNT) : -1;
	}

	int EngineTriCount(int idx)
	{
		const uint8_t *tree = engine::TreeAt(idx);
		return tree ? ReadI32(tree, engine::OFF_TREE_TRIS_CNT) : -1;
	}

	bool EngineTriangles(int idx, std::vector<float> &out, std::vector<int> *verts)
	{
		out.clear();
		if (verts)
		{
			verts->clear();
		}
		const uint8_t *tree = engine::TreeAt(idx);
		if (!tree)
		{
			return false;
		}
		engine::ForEachTreeTriangle(tree,
									[&](const uint8_t *triRec, const Vec3 &v0, const Vec3 &v1, const Vec3 &v2)
									{
										const Vec3 v[3] = {v0, v1, v2};
										Vec3 n = NormalOf(Tri {idx, v, triRec});
										out.insert(out.end(), {v0.x, v0.y, v0.z, v1.x, v1.y, v1.z, v2.x, v2.y, v2.z, n.x, n.y, n.z});
										if (verts)
										{
											for (int k = 0; k < 3; ++k)
											{
												verts->push_back(ReadU16(triRec, engine::OFF_TRI_INDICES + 2 * k) & engine::TRI_VERT_MASK);
											}
										}
									});
		return true;
	}

	bool EngineTri(int idx, int triIdx, float v0[3], float v1[3], float v2[3])
	{
		const uint8_t *tree = engine::TreeAt(idx);
		if (!tree || triIdx < 0 || triIdx >= ReadI32(tree, engine::OFF_TREE_TRIS_CNT))
		{
			return false;
		}
		const uint8_t *rec = (const uint8_t *)ReadPtr(tree, engine::OFF_TREE_TRIS_PTR) + (size_t)triIdx * engine::SZ_DISPCOLL_TRI;
		const uint8_t *verts = (const uint8_t *)ReadPtr(tree, engine::OFF_TREE_VERTS_PTR);
		int vertsCnt = ReadI32(tree, engine::OFF_TREE_VERTS_CNT);
		float *out[3] = {v0, v1, v2};
		for (int k = 0; k < 3; ++k)
		{
			int vi = ReadU16(rec, engine::OFF_TRI_INDICES + 2 * k) & engine::TRI_VERT_MASK;
			if (vi >= vertsCnt)
			{
				return false;
			}
			std::memcpy(out[k], verts + (size_t)vi * engine::SZ_VERT, sizeof(float) * 3);
		}
		return true;
	}

	bool EngineVert(int idx, int vertIdx, float pos[3])
	{
		const uint8_t *tree = engine::TreeAt(idx);
		if (!tree || vertIdx < 0 || vertIdx >= ReadI32(tree, engine::OFF_TREE_VERTS_CNT))
		{
			return false;
		}
		Vec3 v;
		std::memcpy(&v, (const uint8_t *)ReadPtr(tree, engine::OFF_TREE_VERTS_PTR) + (size_t)vertIdx * engine::SZ_VERT, sizeof(Vec3));
		Put(pos, v);
		return true;
	}

	// API - Disk
	int DiskCount()
	{
		return (int)disk::Disps().size();
	}

	bool DiskBounds(int idx, float mins[3], float maxs[3])
	{
		const std::vector<disk::Displacement> &disps = disk::Disps();
		if (idx < 0 || (size_t)idx >= disps.size() || disps[idx].tris.empty())
		{
			return false;
		}
		std::memcpy(mins, disps[idx].mins, 12);
		std::memcpy(maxs, disps[idx].maxs, 12);
		return true;
	}

	// API - Unified (engine-first, disk fallback)
	float HeightAt(float x, float y, int &outIdx, float normal[3])
	{
		float best = kNoHit;
		outIdx = -1;
		Vec3 n = {0.0f, 0.0f, 0.0f};
		ForEachHeightAt(x, y,
						[&](const Tri &t, float z)
						{
							if (z > best)
							{
								best = z;
								outIdx = t.disp;
								n = NormalOf(t);
							}
						});
		Put(normal, n);
		return best;
	}

	void HeightAtMulti(float x, float y, std::vector<float> &out)
	{
		out.clear();
		// Triangles sharing an edge or corner at (x, y) repeat its height.
		auto known = [&](float z) { return std::any_of(out.begin(), out.end(), [z](float o) { return std::fabs(o - z) < 0.01f; }); };
		ForEachHeightAt(x, y,
						[&](const Tri &, float z)
						{
							if (!known(z))
							{
								out.push_back(z);
							}
						});
	}

	float NearestTri(const float pos[3], float maxDist, int &outIdx, float normal[3], float v0[3], float v1[3], float v2[3])
	{
		const Vec3 p = {pos[0], pos[1], pos[2]};
		const float mn[3] = {pos[0] - maxDist, pos[1] - maxDist, pos[2] - maxDist};
		const float mx[3] = {pos[0] + maxDist, pos[1] + maxDist, pos[2] + maxDist};
		float bestSq = maxDist * maxDist;
		bool found = false;
		Vec3 bv[3] = {}, bn = {};
		outIdx = -1;
		ForEachTri(mn, mx,
				   [&](const Tri &t)
				   {
					   float dsq = DistSqToTri(p, t.v[0], t.v[1], t.v[2]);
					   if (dsq < bestSq)
					   {
						   bestSq = dsq;
						   found = true;
						   outIdx = t.disp;
						   std::copy(t.v, t.v + 3, bv);
						   bn = NormalOf(t);
					   }
				   });
		Put(normal, bn);
		Put(v0, bv[0]);
		Put(v1, bv[1]);
		Put(v2, bv[2]);
		return found ? std::sqrt(bestSq) : -1.0f;
	}

	void VertexZsInBox(const float mins[3], const float maxs[3], std::vector<float> &out)
	{
		ForEachTri(mins, maxs,
				   [&](const Tri &t)
				   {
					   const Vec3 *v = t.v;
					   // A triangle reaching over the box: a row passing through it can have its corners far out.
					   if ((std::max)({v[0].x, v[1].x, v[2].x}) < mins[0] || (std::min)({v[0].x, v[1].x, v[2].x}) > maxs[0]
						   || (std::max)({v[0].y, v[1].y, v[2].y}) < mins[1] || (std::min)({v[0].y, v[1].y, v[2].y}) > maxs[1])
					   {
						   return;
					   }
					   for (int k = 0; k < 3; ++k)
					   {
						   if (v[k].z >= mins[2] && v[k].z <= maxs[2])
						   {
							   out.push_back(v[k].z);
						   }
					   }
				   });
	}
} // namespace BSPDisp
