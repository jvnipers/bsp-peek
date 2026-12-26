// What runs without a server.
#include "bsp_brush_geom.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_file.h"
#include "bsp_lumps.h"
#include "bsp_util.h"
#include "collide.h"
#include "selftest.h"
#include "sm_host.h"

#include "smsdk_ext.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace
{
	int g_failed = 0, g_logged = 0;
	std::string g_lastLog;

#define CHECK(cond) \
	do \
	{ \
		if (!(cond)) \
		{ \
			++g_failed; \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

	bool Near(float a, float b, float eps = 1e-3f)
	{
		return std::fabs(a - b) <= eps;
	}

	const char kMapFile[] = "bsppeek_test.bsp";

	struct Bytes
	{
		std::string data;

		template<typename T>
		Bytes &Put(std::initializer_list<T> values)
		{
			for (T v : values)
			{
				data.append(reinterpret_cast<const char *>(&v), sizeof(v));
			}
			return *this;
		}

		Bytes &Pad(size_t size)
		{
			data.resize(size);
			return *this;
		}
	};

	struct MapLump
	{
		std::string data;
		int version = 0, uncompressed = 0;
	};

	void WriteMap(const std::map<int, MapLump> &lumps, size_t cut = SIZE_MAX)
	{
		std::string head("VBSP", 4), body;
		auto put = [&head](int v) { head.append(reinterpret_cast<const char *>(&v), 4); };
		put(21);
		for (int id = 0; id < BSPFile::kNumLumps; ++id)
		{
			auto it = lumps.find(id);
			MapLump l = it != lumps.end() ? it->second : MapLump();
			int at = BSPFile::kHeaderSize + (int)body.size();
			if (id == BSPFile::LUMP_GAME_LUMP && l.data.size() >= 20)
			{
				// Its directory holds absolute offsets.
				int data = at + 20;
				std::memcpy(&l.data[12], &data, 4);
			}
			for (int v : {at, (int)l.data.size(), l.version, l.uncompressed})
			{
				put(v);
			}
			body += l.data;
		}
		put(7);
		std::string file = (head + body).substr(0, cut);
		FILE *f = std::fopen(kMapFile, "wb");
		std::fwrite(file.data(), 1, file.size(), f);
		std::fclose(f);
		BSPLumps::Clear();
		BSPDisp::Clear();
		g_logged = 0;
	}

	// With its trailing NULs, which std::string(data) loses.
	template<size_t N>
	std::string Raw(const char (&data)[N])
	{
		return std::string(data, N - 1);
	}

	std::string Value(int ent, const char *key, int nth = 0)
	{
		char buf[64];
		BSPLumps::EntityKeyValue(ent, key, buf, sizeof(buf), nth);
		return buf;
	}

	void Entities()
	{
		WriteMap({{BSPFile::LUMP_ENTITIES,
				   {Raw("{\n\"classname\" \"worldspawn\"\n\"classname\" \"other\"\n}\n"
						"{\n\"classname\"\n\"func_brush\"\n// \"origin\" \"9 9 9\"\n\"origin\"\t\"1 2 3\"\n\"model\" \"*3\"\n\"OnUser1\" "
						"\"a\"\n\"onuser1\" \"b\"\n}\n"
						"{\n\"classname\" \"trigger_push\"\n\"pushdir\" \"0 90 0\"\n\"target\" \"des*\"\n}\n"
						"{\n\"classname\" \"info_target\"\n\"targetname\" \"Dest\"\n\"origin\" \"4 5 6\"\n}\n\0")}}});
		CHECK(BSPLumps::EntityRaw().back() == '\n');
		CHECK(BSPLumps::Loaded() && BSPLumps::FileVersion() == 21 && BSPLumps::MapRevision() == 7);
		CHECK(BSPLumps::EntityCount() == 4);
		char name[32];
		CHECK(BSPLumps::EntityClassname(0, name, sizeof(name)) == 10 && !std::strcmp(name, "worldspawn"));
		CHECK(BSPLumps::EntityClassname(1, name, 5) == 10 && !std::strcmp(name, "func"));
		float v[3];
		CHECK(BSPLumps::EntityOrigin(1, v) && v[0] == 1.0f && v[1] == 2.0f && v[2] == 3.0f);
		CHECK(!BSPLumps::EntityOrigin(0, v) && !BSPLumps::EntityOrigin(-1, v) && !BSPLumps::EntityOrigin(4, v));
		CHECK(BSPLumps::EntityModelIndex(1) == 3 && BSPLumps::EntityModelIndex(0) == -1);
		CHECK(Value(1, "ONUSER1") == "a" && Value(1, "OnUser1", 1) == "b" && Value(1, "OnUser1", 2).empty() && Value(9, "model").empty());
		CHECK(BSPLumps::FindEntityByKeyValue("classname", "func_brush", 0) == 1
			  && BSPLumps::FindEntityByKeyValue("classname", "func_brush", 2) == -1);
		CHECK(BSPLumps::TriggerPushVelocity(2, v) && Near(v[0], 0.0f) && Near(v[1], 100.0f) && !BSPLumps::TriggerPushVelocity(1, v));
		CHECK(BSPLumps::EntityTargetOrigin(2, v) && v[2] == 6.0f);
	}

	// An entity spawns with the last of a repeated key.
	void RepeatedKeys()
	{
		Bytes models;
		models.Put<float>({0, 0, 0, 1, 1, 1}).Pad(48).Put<float>({-8, -4, 0, 8, 4, 16}).Pad(96);
		WriteMap({{BSPFile::LUMP_MODELS, {models.data}},
				  {BSPFile::LUMP_ENTITIES,
				   {"{\n\"classname\" \"trigger_push\"\n\"model\" \"*0\"\n\"model\" \"*1\"\n\"origin\" \"9 9 9\"\n\"origin\" \"100 0 0\"\n"
					"\"angles\" \"0 0 0\"\n\"angles\" \"0 90 0\"\n\"speed\" \"50\"\n\"speed\" \"200\"\n\"target\" \"a\"\n\"target\" \"b\"\n}\n"
					"{\n\"targetname\" \"a\"\n\"origin\" \"1 1 1\"\n}\n{\n\"targetname\" \"b\"\n\"origin\" \"2 2 2\"\n}\n"}}});
		float v[3], mn[3], mx[3];
		CHECK(BSPLumps::EntityOrigin(0, v) && v[0] == 100.0f && BSPLumps::EntityModelIndex(0) == 1);
		CHECK(BSPLumps::EntityBrushBounds(0, mn, mx) && Near(mn[0], 96.0f) && Near(mx[0], 104.0f) && Near(mn[1], -8.0f) && mx[2] == 16.0f);
		CHECK(BSPLumps::TriggerPushVelocity(0, v) && Near(v[0], 200.0f) && BSPLumps::EntityTargetOrigin(0, v) && v[0] == 2.0f);
		CHECK(Value(0, "speed") == "50" && Value(0, "speed", 1) == "200");
	}

	void Records()
	{
		Bytes verts, edges, surfedges, faces, lights;
		verts.Put<float>({0, 0, 0, 64, 0, 0, 64, 64, 0, 0, 64, 0});
		edges.Put<uint16_t>({0, 0, 0, 1, 2, 1, 2, 3, 3, 0});
		surfedges.Put<int32_t>({1, -2, 3, 4});
		for (int first : {0, INT_MAX})
		{
			Bytes face;
			face.Put<int32_t>({0, first}).Put<int16_t>({4, 0, -1}).Pad(56);
			faces.data += face.data;
		}
		lights.Put<float>({1, 2, 3, 4, 5, 6, 0, 0, 1}).Put<int32_t>({11, 3}).Pad(88);
		WriteMap({{BSPFile::LUMP_VERTEXES, {verts.data}},
				  {BSPFile::LUMP_EDGES, {edges.data}},
				  {BSPFile::LUMP_SURFEDGES, {surfedges.data}},
				  {BSPFile::LUMP_FACES, {faces.data}},
				  {BSPFile::LUMP_WORLDLIGHTS_LDR, {lights.data}}});
		CHECK(BSPLumps::VertexCount() == 4 && BSPLumps::EdgeCount() == 5 && BSPLumps::FaceCount() == 2);
		CHECK(BSPLumps::SurfedgeVertex(0) == 0 && BSPLumps::SurfedgeVertex(1) == 1 && BSPLumps::SurfedgeVertex(4) == -1);
		float v[3];
		CHECK(BSPLumps::FaceCentroid(0, v) && v[0] == 32.0f && v[1] == 32.0f);
		CHECK(!BSPLumps::FaceCentroid(1, v) && !BSPLumps::FaceCentroid(2, v));
		// Version 0 has no shadow_cast_offset.
		CHECK(BSPLumps::WorldlightCount() == 1 && BSPLumps::WorldlightCluster(0) == 11 && BSPLumps::WorldlightType(0) == 3);
		CHECK(BSPLumps::WorldlightShadowCastOffset(0, v) && v[0] == 0.0f && !BSPLumps::WorldlightOrigin(1, v));
		Bytes leafs, leafFaces, water;
		for (int first : {0, 1, 2})
		{
			Bytes leaf;
			leaf.Pad(20).Put<uint16_t>({(uint16_t)first, 2}).Pad(32);
			leafs.data += leaf.data;
		}
		leafFaces.Put<uint16_t>({7, 8, 9});
		water.Put<float>({64, 0}).Put<int16_t>({3}).Pad(12).Put<float>({32, -32}).Put<int16_t>({4}).Pad(24);
		WriteMap({{BSPFile::LUMP_LEAFS, {leafs.data, 1}}, {BSPFile::LUMP_LEAFFACES, {leafFaces.data}}, {BSPFile::LUMP_LEAFWATERDATA, {water.data}}});
		const uint16_t *list;
		CHECK(BSPLumps::LeafFaces(1, list) == 2 && list[0] == 8 && list[1] == 9);
		CHECK(BSPLumps::LeafFaces(2, list) == 1 && list[0] == 9 && BSPLumps::LeafFaces(3, list) == -1);
		const float under[3] = {0, 0, 16}, deep[3] = {0, 0, 48}, dry[3] = {0, 0, 65};
		CHECK(BSPLumps::WaterSurfaceZAt(under) == 32.0f && BSPLumps::WaterSurfaceZAt(deep) == 64.0f
			  && BSPLumps::WaterSurfaceZAt(dry) == BSPUtil::kNoHit);
		CHECK(BSPLumps::TexInfoTexData(0) == -1 && BSPLumps::TexInfoFlags(0) == 0 && BSPLumps::CubemapSize(0) == -1);
	}

	// lead: some maps have an int before the props.
	std::string StaticProps(int version, int leafCount, bool lead = false)
	{
		Bytes b;
		b.Put<int32_t>({1, 0x73707270}).Put<uint16_t>({0, (uint16_t)version}).Put<int32_t>({0, 0});
		size_t start = b.data.size();
		b.Put<int32_t>({1});
		b.data += "models/a.mdl";
		b.Pad(start + 4 + 128).Put<int32_t>({leafCount}).Put<uint16_t>({5, 6}).Put<int32_t>({1});
		if (lead)
		{
			b.Put<int32_t>({-1});
		}
		size_t prop = b.data.size();
		b.Put<float>({1, 2, 3, 0, 90, 0}).Put<uint16_t>({0, 0, 2}).Put<uint8_t>({6, 0}).Pad(prop + 76);
		if (version >= 11)
		{
			b.Put<float>({2.5f});
		}
		int len = (int)(b.data.size() - start);
		std::memcpy(&b.data[16], &len, 4);
		return b.data;
	}

	void Props()
	{
		for (int layout = 0; layout < 4; ++layout)
		{
			int version = 10 + layout % 2;
			WriteMap({{BSPFile::LUMP_GAME_LUMP, {StaticProps(version, 2, layout >= 2)}}});
			CHECK(BSPLumps::StaticPropCount() == 1 && BSPLumps::StaticPropVersion() == version && g_logged == 0);
			char name[32];
			const uint16_t *leaves;
			float v[3];
			CHECK(BSPLumps::StaticPropModelName(0, name, sizeof(name)) == 12 && !std::strcmp(name, "models/a.mdl"));
			CHECK(BSPLumps::StaticPropLeaves(0, leaves) == 2 && leaves[1] == 6 && BSPLumps::StaticPropLeaves(1, leaves) == -1);
			CHECK(BSPLumps::StaticPropAngles(0, v) && v[1] == 90.0f && BSPLumps::StaticPropSolid(0) == 6);
			CHECK(BSPLumps::StaticPropScale(0) == (version == 11 ? 2.5f : 1.0f));
		}
		WriteMap({{BSPFile::LUMP_GAME_LUMP, {StaticProps(10, 100000)}}});
		CHECK(BSPLumps::Loaded() && BSPLumps::StaticPropCount() == 0 && g_logged == 1);
	}

	void BadFiles()
	{
		WriteMap({{BSPFile::LUMP_VERTEXES, {std::string(12, '\0'), 0, 24}}});
		CHECK(!BSPLumps::Loaded() && BSPLumps::VertexCount() == 0 && BSPLumps::FileVersion() == 0 && g_logged == 1);
		WriteMap({}, 100);
		CHECK(!BSPLumps::Loaded() && !BSPLumps::Loaded() && g_logged == 1);
		WriteMap({{BSPFile::LUMP_VERTEXES, {std::string(12, '\0')}}, {BSPFile::LUMP_FACES, {std::string(56, '\0')}}}, BSPFile::kHeaderSize + 20);
		CHECK(BSPLumps::Loaded() && BSPLumps::VertexCount() == 1 && BSPLumps::FaceCount() == 0 && g_logged == 1);
	}

	// A grid of flat displacements at different heights.
	void Displacements()
	{
		const int kGrid = 8;
		auto height = [](int x, int y) { return (float)((x * 7 + y * 3) % 5) * 16.0f; };
		Bytes info, dispVerts, verts, edges, surfedges, faces;
		edges.Put<uint16_t>({0, 0});
		for (int i = 0; i < kGrid * kGrid; ++i)
		{
			int col = i % kGrid, row = i / kGrid;
			float x = col * 128.0f, y = row * 128.0f, z = height(col, row);
			uint16_t v = (uint16_t)(i * 4);
			verts.Put<float>({x, y, z, x, y + 128, z, x + 128, y + 128, z, x + 128, y, z});
			for (int k = 0; k < 4; ++k)
			{
				edges.Put<uint16_t>({(uint16_t)(v + k), (uint16_t)(v + (k + 1) % 4)});
				surfedges.Put<int32_t>({1 + i * 4 + k});
			}
			Bytes face, d;
			face.Put<int32_t>({0, i * 4}).Put<int16_t>({4, 0, (int16_t)i}).Pad(56);
			faces.data += face.data;
			d.Put<float>({x, y, z}).Put<int32_t>({i * 25, 0, 2, 0, 0, 0}).Pad(36).Put<uint16_t>({(uint16_t)i}).Pad(176);
			info.data += d.data;
		}
		dispVerts.Pad(kGrid * kGrid * 25 * 20);
		WriteMap({{BSPFile::LUMP_VERTEXES, {verts.data}},
				  {BSPFile::LUMP_EDGES, {edges.data}},
				  {BSPFile::LUMP_SURFEDGES, {surfedges.data}},
				  {BSPFile::LUMP_FACES, {faces.data}},
				  {BSPFile::LUMP_DISPINFO, {info.data}},
				  {BSPFile::LUMP_DISP_VERTS, {dispVerts.data}}});
		CHECK(BSPDisp::DiskCount() == kGrid * kGrid);
		std::mt19937 rng(1);
		std::uniform_real_distribution<float> at(-200.0f, 1224.0f);
		for (int n = 0; n < 2000; ++n)
		{
			// Every other point is as near to several displacements.
			float p[3] = {at(rng), at(rng), at(rng) * 0.25f};
			if (n % 2)
			{
				p[0] = std::round(p[0] / 128.0f) * 128.0f;
				p[1] = std::round(p[1] / 128.0f) * 128.0f;
			}
			float maxDist = n % 3 ? 131072.0f : 60.0f, best = maxDist;
			int owner = -1;
			for (int i = 0; i < kGrid * kGrid; ++i)
			{
				float x = (i % kGrid) * 128.0f, y = (i / kGrid) * 128.0f, z = height(i % kGrid, i / kGrid);
				const float mn[3] = {x, y, z}, mx[3] = {x + 128.0f, y + 128.0f, z};
				float d = std::sqrt(BSPUtil::DistSqToBox(p, mn, mx));
				if (d < best)
				{
					best = d;
					owner = i;
				}
			}
			int idx;
			float normal[3], v0[3], v1[3], v2[3];
			float d = BSPDisp::NearestTri(p, maxDist, idx, normal, v0, v1, v2);
			CHECK(owner < 0 ? idx == -1 && d == -1.0f : idx == owner && Near(d, best) && normal[2] == 1.0f);
		}
		int idx;
		float normal[3];
		CHECK(BSPDisp::HeightAt(200.0f, 70.0f, idx, normal) == height(1, 0) && idx == 1);
		CHECK(BSPDisp::HeightAt(-1.0f, 70.0f, idx, normal) == BSPUtil::kNoHit && idx == -1);
		// Four meet at a corner, several triangles each.
		std::vector<float> zs;
		BSPDisp::HeightAtMulti(128.0f, 128.0f, zs);
		std::sort(zs.begin(), zs.end());
		std::vector<float> want = {height(0, 0), height(1, 0), height(0, 1), height(1, 1)};
		std::sort(want.begin(), want.end());
		want.erase(std::unique(want.begin(), want.end()), want.end());
		CHECK(zs == want);
	}

	// A box as six sides and as a box brush: both ways clip the same but for a few sweeps grazing a corner.
	void Clipping()
	{
		const float mn[3] = {-40, -24, -8}, mx[3] = {24, 56, 16}, hmn[3] = {-16, -16, 0}, hmx[3] = {16, 16, 72};
		collide::Plane planes[6];
		collide::Side sides[6];
		for (int i = 0; i < 6; ++i)
		{
			planes[i] = {{0, 0, 0}, i < 3 ? mx[i] : -mn[i - 3]};
			planes[i].normal[i % 3] = i < 3 ? 1.0f : -1.0f;
			sides[i] = {&planes[i], 0};
		}
		const float above[3] = {0, 0, 100}, below[3] = {0, 0, -100};
		collide::Ray fall = collide::MakeRay(above, below, hmn, hmx);
		collide::Trace tr;
		collide::ClearTrace(tr);
		collide::ClipBoxToBoxBrush(fall, tr, mn, mx);
		CHECK(Near(100.0f - 200.0f * tr.fraction, 16.0f + collide::DIST_EPSILON) && tr.plane.normal[2] == 1.0f && !tr.startSolid);

		std::mt19937 rng(2);
		std::uniform_real_distribution<float> at(-150.0f, 150.0f);
		int hits = 0, grazed = 0;
		for (int n = 0; n < 20000; ++n)
		{
			const float start[3] = {at(rng), at(rng), at(rng)}, end[3] = {at(rng), at(rng), at(rng)};
			collide::Ray ray = collide::MakeRay(start, end, hmn, hmx);
			collide::Trace a, b;
			collide::ClearTrace(a);
			collide::ClearTrace(b);
			collide::ClipBoxToBoxBrush(ray, a, mn, mx);
			collide::ClipBoxToBrush(ray, b, sides, 6);
			CHECK(a.startSolid == b.startSolid && a.allSolid == b.allSolid);
			if (!a.startSolid)
			{
				hits += a.fraction < 1.0f;
				grazed += !Near(a.fraction, b.fraction) || a.plane.normal[2] != b.plane.normal[2];
			}
		}
		CHECK(hits > 1000 && grazed < 20);

		// A point, past a bevel only a hull meets.
		collide::Plane cut = {{0, 0, 1}, 0};
		collide::Side beveled[7];
		std::copy(sides, sides + 6, beveled);
		beveled[6] = {&cut, 1};
		const float none[3] = {0, 0, 0};
		hits = grazed = 0;
		for (int n = 0; n < 20000; ++n)
		{
			const float start[3] = {at(rng), at(rng), at(rng)}, end[3] = {at(rng), at(rng), at(rng)};
			collide::Ray ray = collide::MakeRay(start, end, none, none);
			collide::Trace a, b;
			collide::ClearTrace(a);
			collide::ClearTrace(b);
			collide::ClipBoxToBoxBrush(ray, a, mn, mx);
			collide::ClipRayToBrush(ray, b, beveled, 7);
			CHECK(ray.isPoint && a.startSolid == b.startSolid && a.allSolid == b.allSolid);
			if (!a.startSolid)
			{
				hits += a.fraction < 1.0f;
				grazed += !Near(a.fraction, b.fraction);
			}
		}
		CHECK(hits > 500 && grazed < 20);
	}

	// Two leaves split at x = 0: brush 2 only in front, 1 in both.
	void BrushOrder()
	{
		const collide::Plane plane = {{1, 0, 0}, 0};
		const collide::Node node = {&plane, {-1, -2}};
		const collide::Leaf leafs[2] = {{0, 2}, {2, 1}};
		const uint16_t leafBrushes[3] = {2, 1, 1};
		const collide::Bsp bsp = {&node, leafs, leafBrushes, 3};
		std::vector<uint16_t> list;
		const float mn[3] = {10, 0, 0}, mx[3] = {20, 10, 10}, bmn[3] = {-20, 0, 0}, bmx[3] = {-10, 10, 10};
		collide::BuildTraceList(bsp, mn, mx, list);
		CHECK((list == std::vector<uint16_t> {2, 1}));
		collide::BuildTraceList(bsp, bmn, bmx, list);
		CHECK((list == std::vector<uint16_t> {1}));
		collide::BuildTraceList(bsp, bmn, mx, list);
		CHECK((list == std::vector<uint16_t> {1, 2}));

		collide::SeamOrderQuery q = {{0, 0, 0}, {1, 0, 0}, -100, 100, 250, 1.0f / 64.0f, collide::STEP_SIZE, 3500, 1, 2};
		std::vector<collide::SeamOrderCell> cells;
		collide::SeamOrders(bsp, q, cells);
		unsigned seen = 0;
		for (const collide::SeamOrderCell &c : cells)
		{
			seen |= 1u << (int)c.order;
			// The box's reach: the hull, movement's padding and the list's own unit.
			float reach = (c.speedMin + c.speedMax + 2.0f * q.maxspeed) * 0.5f * q.frametime + 18.0f;
			collide::SeamOrder want = c.along > reach    ? collide::SeamOrder::UpperFirst
									  : c.along < -reach ? collide::SeamOrder::UpperMissing
														 : collide::SeamOrder::LowerFirst;
			CHECK(c.order == want);
		}
		CHECK(seen
			  == ((1u << (int)collide::SeamOrder::LowerFirst) | (1u << (int)collide::SeamOrder::UpperFirst)
				  | (1u << (int)collide::SeamOrder::UpperMissing)));
	}

	// Planes on a grid give columns closer than a float apart.
	void OrderCells()
	{
		std::mt19937 rng(7);
		const int kNodes = 63;
		size_t cellCount = 0;
		for (int n = 0; n < 200; ++n)
		{
			std::vector<collide::Plane> planes(kNodes);
			std::vector<collide::Node> nodes(kNodes);
			std::vector<collide::Leaf> leafs(kNodes + 1);
			std::vector<uint16_t> leafBrushes;
			for (int i = 0; i < kNodes; ++i)
			{
				planes[i] = {{0, 0, 0}, (float)((int)(rng() % 33) - 16) * 8.0f};
				if (i % 5)
				{
					planes[i].normal[rng() % 3] = 1.0f;
				}
				else
				{
					planes[i].normal[0] = planes[i].normal[1] = std::sqrt(0.5f);
				}
				nodes[i].plane = &planes[i];
				for (int c = 0; c < 2; ++c)
				{
					int child = 2 * i + 1 + c;
					nodes[i].children[c] = child < kNodes ? child : -1 - (child - kNodes);
				}
			}
			for (collide::Leaf &leaf : leafs)
			{
				leaf = {(uint16_t)leafBrushes.size(), (uint16_t)(rng() % 3)};
				for (int k = 0; k < leaf.numLeafBrushes; ++k)
				{
					leafBrushes.push_back((uint16_t)(rng() % 3));
				}
			}
			const collide::Bsp bsp = {nodes.data(), leafs.data(), leafBrushes.data(), 3};
			auto on = [&rng]() { return (float)((int)(rng() % 9) - 4) * 16.0f; };
			collide::SeamOrderQuery q = {{on(), on(), on()}, {1, 0, 0}, -64, 64, 250, 1.0f / 64.0f, collide::STEP_SIZE, 3500, 1, 2};
			std::vector<collide::SeamOrderCell> cells;
			collide::SeamOrders(bsp, q, cells);
			cellCount += cells.size();
			for (const collide::SeamOrderCell &c : cells)
			{
				CHECK(c.speedMin <= c.speedMax);
			}
		}
		CHECK(cellCount > 1000);

		const collide::SeamOrderRanges none = collide::RangesOf({});
		CHECK(none.orders == 0 && none.lowerFirst[0] == -1.0f && none.upperFirst[1] == -1.0f);
		using collide::SeamOrder;
		const collide::SeamOrderRanges some =
			collide::RangesOf({{0, 100, 200, SeamOrder::LowerFirst}, {1, 0, 50, SeamOrder::LowerFirst}, {1, 50, 90, SeamOrder::BothMissing}});
		CHECK(some.orders == 0x11 && some.lowerFirst[0] == 0.0f && some.lowerFirst[1] == 200.0f && some.upperFirst[0] == -1.0f);
	}

	// Every box NarrowToSameLeaves lets through gets the list of the box it was made from.
	void SameLeaves()
	{
		// A random tree, each leaf with its own brush: the list is the leaves in visit order.
		std::mt19937 rng(3);
		std::uniform_real_distribution<float> at(-256.0f, 256.0f), unit(-1.0f, 1.0f), size(1.0f, 120.0f), grow(-24.0f, 24.0f);
		const int kNodes = 255;
		std::vector<collide::Plane> planes(kNodes);
		std::vector<collide::Node> nodes(kNodes);
		std::vector<collide::Leaf> leafs(kNodes + 1);
		std::vector<uint16_t> leafBrushes(kNodes + 1);
		for (int i = 0; i < kNodes; ++i)
		{
			float n[3] = {unit(rng), unit(rng), unit(rng)};
			if (i % 3)
			{
				n[0] = n[1] = n[2] = 0.0f;
				n[(i / 3) % 3] = i % 2 ? 1.0f : -1.0f;
			}
			float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
			planes[i] = {{n[0] / len, n[1] / len, n[2] / len}, at(rng)};
			nodes[i].plane = &planes[i];
			for (int c = 0; c < 2; ++c)
			{
				int child = 2 * i + 1 + c;
				nodes[i].children[c] = child < kNodes ? child : -1 - (child - kNodes);
			}
		}
		for (int i = 0; i <= kNodes; ++i)
		{
			leafs[i] = {(uint16_t)i, 1};
			leafBrushes[i] = (uint16_t)i;
		}
		const collide::Bsp bsp = {nodes.data(), leafs.data(), leafBrushes.data(), kNodes + 1};
		std::vector<uint16_t> want, got;
		int held = 0, others = 0;
		for (int n = 0; n < 2000; ++n)
		{
			float mn[3], mx[3];
			collide::BoxRange range;
			for (int k = 0; k < 3; ++k)
			{
				mn[k] = at(rng);
				mx[k] = mn[k] + size(rng);
				range.minLo[k] = mn[k] - 24.0f;
				range.minHi[k] = mn[k] + 24.0f;
				range.maxLo[k] = mx[k] - 24.0f;
				range.maxHi[k] = mx[k] + 24.0f;
			}
			collide::NarrowToSameLeaves(bsp, mn, mx, range);
			if (!range.Holds(mn, mx))
			{
				continue;
			}
			collide::BuildTraceList(bsp, mn, mx, want);
			collide::BuildTraceList(bsp, range.minLo, range.maxHi, got);
			CHECK(got == want);
			for (int t = 0; t < 50; ++t)
			{
				float bmn[3], bmx[3];
				for (int k = 0; k < 3; ++k)
				{
					bmn[k] = mn[k] + grow(rng) * 0.2f;
					bmx[k] = (std::max)(bmn[k], mx[k] + grow(rng) * 0.2f);
				}
				collide::BuildTraceList(bsp, bmn, bmx, got);
				if (range.Holds(bmn, bmx))
				{
					++held;
					CHECK(got == want);
				}
				others += got != want;
			}
		}
		CHECK(held > 1000 && others > 1000);
	}

	// Just the gamedata file's Keys.
	class GameConfig : public SourceMod::IGameConfig
	{
	public:
		std::map<std::string, std::string> keys;
		void *bsp = nullptr;

		explicit GameConfig(const char *file)
		{
			FILE *f = std::fopen(file, "rb");
			char line[512], key[128], value[64];
			while (f && std::fgets(line, sizeof(line), f))
			{
				if (std::sscanf(line, " \"%127[^\"]\" \"%63[^\"]\"", key, value) == 2)
				{
					keys[key] = value;
				}
			}
			if (f)
			{
				std::fclose(f);
			}
		}

		int Off(const char *key) const
		{
			return std::atoi(keys.at(key).c_str());
		}

		bool GetOffset(const char *, int *) override
		{
			return false;
		}

#if SMINTERFACE_GAMECONFIG_VERSION >= 7 // SourceMod 1.13
		const char *GetFile() override
		{
			return "";
		}
#endif

		SendProp *GetSendProp(const char *) override
		{
			return nullptr;
		}

		const char *GetKeyValue(const char *key) override
		{
			auto it = keys.find(key);
			return it != keys.end() ? it->second.c_str() : nullptr;
		}

		bool GetMemSig(const char *, void **) override
		{
			return false;
		}

		bool GetAddress(const char *, void **addr) override
		{
			*addr = bsp;
			return bsp != nullptr;
		}
	};

	// World: split at x = 0 into leaf 0 (x >= 0: a wedge, brush 0) and leaf 1 (a box brush, brush 1, and the wedge). Brush model 1: brush 2.
	void EngineData(const char *gamedata)
	{
		GameConfig gc(gamedata);
		CHECK(gc.keys.size() > 80);
		std::vector<uint8_t> bsp(1024);
		auto put = [](uint8_t *at, auto value) { std::memcpy(at, &value, sizeof(value)); };
		auto table = [&](const char *count, const char *ptr, int n, std::string &data)
		{
			put(&bsp[gc.Off(count)], n);
			put(&bsp[gc.Off(ptr)], &data[0]);
		};

		const float s = std::sqrt(0.5f);
		// The split; the wedge x 0..64, y 0..64, z 0..64 - x, its last side a bevel; brush 2's box.
		const float planeRows[][4] = {{1, 0, 0, 0},  {-1, 0, 0, 0},     {0, -1, 0, 0}, {0, 1, 0, 64},
									  {0, 0, -1, 0}, {s, 0, s, 64 * s}, {1, 0, 0, 64}, {0, 0, 1, 64}};
		Bytes planes, sides, brushes, boxes, nodes, leafs, leafBrushes, models;
		for (const auto &p : planeRows)
		{
			planes.Put<float>({p[0], p[1], p[2], p[3]}).Put<int32_t>({p[0] == 1.0f ? 0 : 5});
		}
		auto side = [&](int plane, uint8_t bevel)
		{ sides.Put<const char *>({&planes.data[plane * 20]}).Put<uint16_t>({(uint16_t)plane}).Put<uint8_t>({bevel, 0}); };
		for (int p : {1, 2, 3, 4, 5})
		{
			side(p, 0);
		}
		side(6, 1);
		side(7, 1);
		brushes.Put<int32_t>({1}).Put<uint16_t>({7, 0}).Put<int32_t>({0x10000}).Put<uint16_t>({0xFFFF, 0}).Put<int32_t>({1}).Put<uint16_t>({7, 0});
		boxes.Put<float>({-64, 0, 0, 0, -32, 64, 16, 0}).Put<uint16_t>({1, 2, 3, 4, 5, 0xFFFF}).Pad(48);
		nodes.Put<const char *>({&planes.data[0]}).Put<int32_t>({-1, -2}).Put<const char *>({&planes.data[0]}).Put<int32_t>({-3, -3});
		auto leaf = [&](int contents, int16_t cluster, uint16_t first, uint16_t n)
		{ leafs.Put<int32_t>({contents}).Put<int16_t>({cluster, 1}).Put<uint16_t>({first, n, 0, 0}); };
		leaf(1, 0, 0, 1);
		leaf(0x10001, 9, 1, 2);
		leaf(1, -1, 3, 1);
		leafBrushes.Put<uint16_t>({0, 1, 0, 2});
		for (int head : {0, 1})
		{
			models.Put<float>({-128, -128, -128, 128, 128, 128, 0, 0, 0}).Put<int32_t>({head}).Pad(56 * (head + 1));
		}
		// Ten clusters: 0 sees 9 only, past a zero run; the rest see nothing.
		Bytes vis;
		vis.Put<int32_t>({10});
		for (int c = 0; c < 10; ++c)
		{
			vis.Put<int32_t>({c ? 87 : 84, 0});
		}
		vis.Put<uint8_t>({0, 1, 2, 0, 2});

		table("off_numplanes", "off_map_planes", 8, planes.data);
		table("off_numbrushsides", "off_map_brushsides", 7, sides.data);
		table("off_numbrushes", "off_map_brushes", 3, brushes.data);
		table("off_numboxbrushes", "off_map_boxbrushes", 1, boxes.data);
		table("off_numnodes", "off_map_nodes", 2, nodes.data);
		table("off_numleafs", "off_map_leafs", 3, leafs.data);
		table("off_numleafbrushes", "off_map_leafbrushes", 4, leafBrushes.data);
		table("off_numcmodels", "off_map_cmodels", 2, models.data);
		table("off_numvisibility", "off_map_visibility", (int)vis.data.size(), vis.data);
		put(&bsp[gc.Off("off_map_rootnode")], &nodes.data[0]);
		std::strcpy(reinterpret_cast<char *>(&bsp[gc.Off("off_map_pathname")]), "maps/test.bsp");
		gc.bsp = bsp.data();

		char err[256];
		g_logged = 0;
		CHECK(BSPData::Init(&gc, err, sizeof(err)) && g_logged == 0);
		using namespace SelfTestBits;
		CHECK(BSPData::SelfTest() == (BRUSHES | TREE | BOXBRUSHES | VIS) && BSPData::Ready());
		char name[32];
		CHECK(BSPData::MapPathName(name, sizeof(name)) == 13 && !std::strcmp(name, "maps/test.bsp"));

		const float in[3] = {16, 32, 8}, left[3] = {-48, 32, 8}, over[3] = {48, 32, 32};
		CHECK(BSPData::LeafAtPoint(in) == 0 && BSPData::LeafAtPoint(left) == 1 && BSPData::PointContents(left) == 0x10001);
		CHECK(BSPData::ModelBrushes(0).size() == 2 && BSPData::ModelBrushes(1) == std::vector<int> {2} && BSPData::ModelBrushes(2).empty());
		CHECK(BSPData::BoxIndexForBrush(1) == 0 && BSPData::BoxIndexForBrush(0) == -1 && BSPData::BoxBrushOriginalBrush(0) == 1);
		float mn[3], mx[3];
		CHECK(BSPData::BrushBounds(0, mn, mx) && mn[0] == 0.0f && mx[0] == 64.0f && mx[2] == 64.0f);
		CHECK(BSPData::BrushBounds(1, mn, mx) && mn[0] == -64.0f && mx[2] == 16.0f && !BSPData::BrushBounds(3, mn, mx));
		CHECK(BSPData::LeafBounds(0, mn, mx) && mn[0] == 0.0f && BSPData::LeafBounds(1, mn, mx) && mx[0] == 0.0f && !BSPData::LeafBounds(2, mn, mx));
		CHECK(BSPData::BrushSidePlaneIndex(0, 4) == 5 && BSPData::BrushSideTexData(0, 4) == 5 && BSPData::BrushSideCount(1) == 0);
		int tex[6];
		CHECK(BSPData::BoxBrushTexData(0, tex) && tex[4] == 5 && tex[5] == -1);
		CHECK(BSPData::ClusterCount() == 10 && BSPData::ClustersVisible(0, 9) && !BSPData::ClustersVisible(0, 8) && !BSPData::ClustersVisible(1, 9));
		std::vector<int> found;
		const float lo[3] = {-1, 0, 0}, hi[3] = {1, 64, 1};
		BSPData::WorldBrushesInBox(lo, hi, 1, found);
		CHECK(found == std::vector<int> {0});
		const float wide[3] = {-40, 0, 0};
		BSPData::WorldBrushesInBox(wide, hi, 0x10001, found);
		CHECK((found == std::vector<int> {0, 1}));
		CHECK(BSPData::CollideBsp() && BSPData::CollideBsp()->numBrushes == 3);

		CHECK(BSPGeom::PointInBrush(0, in) && !BSPGeom::PointInBrush(0, over) && BSPGeom::PointInBrush(1, left));
		CHECK(BSPGeom::PointContentsBrushes(left) == 0x10000 && BSPGeom::PointContentsBrushes(over) == 0);
		float zMin, zMax;
		CHECK(BSPGeom::BrushColumnSpan(0, 16, 32, 0.1f, zMin, zMax) && zMin == 0.0f && Near(zMax, 48.0f));
		CHECK(BSPGeom::BrushColumnSpan(0, 16, 64.05f, 0.1f, zMin, zMax) && !BSPGeom::BrushColumnSpan(0, 16, 64.2f, 0.1f, zMin, zMax));
		CHECK(BSPGeom::BrushColumnSpan(1, -48, 32, 0.1f, zMin, zMax) && zMax == 16.0f);
		std::vector<float> w;
		CHECK(BSPGeom::BrushSideWinding(0, 4, w) == 4 && BSPGeom::BrushSideWinding(0, 1, w) == 3 && w.size() == 9);
		// Counter-clockwise from in front.
		const BSPUtil::Vec3 tri[3] = {{w[0], w[1], w[2]}, {w[3], w[4], w[5]}, {w[6], w[7], w[8]}};
		CHECK(Near(BSPUtil::TriNormal(tri[0], tri[1], tri[2]).y, -1.0f) && Near(w[1], 0.0f));
		CHECK(BSPGeom::BrushSideWinding(1, 0, w) == -1);
		std::vector<BSPGeom::Face> faces;
		BSPGeom::BrushFaces(0, faces);
		CHECK(faces.size() == 5);
		BSPGeom::BrushFaces(1, faces);
		CHECK(faces.size() == 4 && faces[0].normal[0] == -1.0f && faces[0].verts[0] == -64.0f);
		// Onto the slope: a hull's corner meets it higher than a point.
		const float top[3] = {16, 32, 164}, bottom[3] = {16, 32, -36}, none[3] = {0, 0, 0}, hmn[3] = {-16, -16, 0}, hmx[3] = {16, 16, 72};
		float fraction, normal[3];
		bool startSolid;
		CHECK(BSPGeom::BrushClipBox(0, top, bottom, none, none, fraction, normal, startSolid) == 1 && Near(164 - 200 * fraction, 48.0f, 0.1f)
			  && Near(normal[0], s) && !startSolid);
		CHECK(BSPGeom::BrushClipBox(0, top, bottom, hmn, hmx, fraction, normal, startSolid) == 1 && Near(164 - 200 * fraction, 64.0f, 0.1f));
		CHECK(BSPGeom::BrushClipBox(0, in, in, none, none, fraction, normal, startSolid) == 1 && startSolid);
		CHECK(BSPGeom::BrushClipBox(5, top, bottom, none, none, fraction, normal, startSolid) == -1 && fraction == 1.0f);

		// A table's missing key is logged, a layout's fails Init.
		BSPData::Clear();
		std::string rootKey = gc.keys["off_map_cmodels"];
		gc.keys.erase("off_map_cmodels");
		gc.keys["off_numdisplist"] = "x";
		CHECK(BSPData::Init(&gc, err, sizeof(err)) && g_logged == 1 && g_lastLog.find("off_map_cmodels") != std::string::npos
			  && g_lastLog.find("off_numdisplist") != std::string::npos);
		CHECK(BSPData::ModelBrushes(0).empty() && BSPData::BrushBounds(0, mn, mx));
		gc.keys["off_map_cmodels"] = rootKey;
		gc.keys.erase("cplane_dist");
		CHECK(!BSPData::Init(&gc, err, sizeof(err)) && std::strstr(err, "cplane_dist") && BSPData::SelfTest() == 0);
		BSPData::Clear();
	}
} // namespace

namespace SMHost
{
	const char *CurrentMap()
	{
		return "test";
	}

	void BspPath(const char *, char *buf, size_t maxlen)
	{
		std::snprintf(buf, maxlen, "%s", kMapFile);
	}

	void LogError(const char *fmt, ...)
	{
		char msg[1024];
		va_list ap;
		va_start(ap, fmt);
		std::vsnprintf(msg, sizeof(msg), fmt, ap);
		va_end(ap);
		g_lastLog = msg;
		++g_logged;
	}
} // namespace SMHost

// Argument: gamedata/bsppeek.games.txt.
int main(int argc, char **argv)
{
	Entities();
	RepeatedKeys();
	Records();
	Props();
	BadFiles();
	Displacements();
	Clipping();
	BrushOrder();
	OrderCells();
	SameLeaves();
	EngineData(argc > 1 ? argv[1] : "");
	std::printf("%d failed\n", g_failed);
	return g_failed ? 1 : 0;
}
