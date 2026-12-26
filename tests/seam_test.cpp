// The wall edges on a fake engine trace, and overlay passes with the seam tests faked.
#include "bsp_brush_geom.h"
#include "bsp_data.h"
#include "bsp_overlay.h"
#include "bsp_seam.h"
#include "bsp_seam_edges.h"
#include "bsp_util.h"
#include "engine_ifaces.h"
#include "fakes.h"
#include "sm_host.h"

#include "bspflags.h"
#include "const.h"
#include "mathlib/mathlib.h"
#include "engine/IEngineTrace.h"
#include "gametrace.h"

#include <chrono>
#include <cstring>
#include <filesystem>
#include <functional>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace
{
	struct Box
	{
		float mn[3], mx[3];
	};

	// Every other box a box brush, the rest with six sides, in one leaf.
	struct FakeMap
	{
		std::vector<uint8_t> bsp = std::vector<uint8_t>(1024);
		Bytes planes, sides, brushes, boxes, nodes, leafs, leafBrushes, models;

		FakeMap(const GameConfig &gc, const std::vector<Box> &all)
		{
			for (const Box &b : all)
			{
				for (int i = 0; i < 6; ++i)
				{
					float n[3] = {};
					n[i % 3] = i < 3 ? 1.0f : -1.0f;
					planes.Put<float>({n[0], n[1], n[2], i < 3 ? b.mx[i] : -b.mn[i - 3]}).Put<int32_t>({i % 3});
				}
			}
			for (size_t i = 0; i < all.size(); ++i)
			{
				const Box &b = all[i];
				leafBrushes.Put<uint16_t>({(uint16_t)i});
				if (i % 2)
				{
					brushes.Put<int32_t>({CONTENTS_SOLID}).Put<uint16_t>({0xFFFF, (uint16_t)(boxes.data.size() / 48)});
					boxes.Put<float>({b.mn[0], b.mn[1], b.mn[2], 0, b.mx[0], b.mx[1], b.mx[2], 0}).Pad(48 * (boxes.data.size() / 48 + 1));
					continue;
				}
				brushes.Put<int32_t>({CONTENTS_SOLID}).Put<uint16_t>({6, (uint16_t)(sides.data.size() / 8)});
				for (size_t p = i * 6; p < i * 6 + 6; ++p)
				{
					sides.Put<const char *>({&planes.data[p * 20]}).Put<uint32_t>({0});
				}
			}
			nodes.Put<const char *>({&planes.data[0]}).Put<int32_t>({-1, -1});
			leafs.Put<int32_t>({0, 0}).Put<uint16_t>({0, (uint16_t)all.size(), 0, 0});
			models.Put<float>({-4096, -4096, -4096, 4096, 4096, 4096, 0, 0, 0}).Pad(56);
			auto table = [&](const char *count, const char *ptr, size_t n, std::string &data)
			{
				int num = (int)n;
				const char *at = &data[0];
				std::memcpy(&bsp[gc.Off(count)], &num, 4);
				std::memcpy(&bsp[gc.Off(ptr)], &at, 4);
			};
			table("off_numplanes", "off_map_planes", all.size() * 6, planes.data);
			table("off_numbrushsides", "off_map_brushsides", sides.data.size() / 8, sides.data);
			table("off_numbrushes", "off_map_brushes", all.size(), brushes.data);
			table("off_numboxbrushes", "off_map_boxbrushes", boxes.data.size() / 48, boxes.data);
			table("off_numnodes", "off_map_nodes", 1, nodes.data);
			table("off_numleafs", "off_map_leafs", 1, leafs.data);
			table("off_numleafbrushes", "off_map_leafbrushes", all.size(), leafBrushes.data);
			table("off_numcmodels", "off_map_cmodels", 1, models.data);
			const char *root = &nodes.data[0];
			std::memcpy(&bsp[gc.Off("off_map_rootnode")], &root, 4);
		}
	};

	class FakeTrace : public IEngineTrace
	{
	public:
		int GetPointContents(const Vector &p, int mask, IHandleEntity **) override
		{
			return BSPGeom::PointContentsBrushes(p.Base()) & mask;
		}

		void TraceRay(const Ray_t &ray, unsigned int, ITraceFilter *, trace_t *tr) override
		{
			std::memset(static_cast<void *>(tr), 0, sizeof(*tr));
			tr->fraction = 1.0f;
			const Vector end = ray.m_Start + ray.m_Delta, mins = -ray.m_Extents;
			for (int b = 0; b < BSPData::BrushCount(); ++b)
			{
				float fraction, normal[3];
				bool startSolid;
				if (BSPGeom::BrushClipBox(b, ray.m_Start.Base(), end.Base(), mins.Base(), ray.m_Extents.Base(), fraction, normal, startSolid) != 1)
				{
					continue;
				}
				tr->startsolid |= startSolid;
				if (!startSolid && fraction < tr->fraction)
				{
					tr->fraction = fraction;
					tr->plane.normal.Init(normal[0], normal[1], normal[2]);
				}
			}
			tr->endpos = ray.m_Start + ray.m_StartOffset + ray.m_Delta * tr->fraction;
		}

		void EnumerateEntities(const Vector &, const Vector &, IEntityEnumerator *) override {}

		int GetPointContents_WorldOnly(const Vector &, int) override
		{
			return 0;
		}

		int GetPointContents_Collideable(ICollideable *, const Vector &) override
		{
			return 0;
		}

		void ClipRayToEntity(const Ray_t &, unsigned int, IHandleEntity *, trace_t *) override {}

		void ClipRayToCollideable(const Ray_t &, unsigned int, ICollideable *, trace_t *) override {}

		void SetupLeafAndEntityListRay(const Ray_t &, ITraceListData *) override {}

		void SetupLeafAndEntityListBox(const Vector &, const Vector &, ITraceListData *) override {}

		void TraceRayAgainstLeafAndEntityList(const Ray_t &, ITraceListData *, unsigned int, ITraceFilter *, trace_t *) override {}

		void SweepCollideable(ICollideable *, const Vector &, const Vector &, const QAngle &, unsigned int, ITraceFilter *, trace_t *) override {}

		void EnumerateEntities(const Ray_t &, bool, IEntityEnumerator *) override {}

		ICollideable *GetCollideable(IHandleEntity *) override
		{
			return nullptr;
		}

		int GetStatByIndex(int, bool) override
		{
			return 0;
		}

		void GetBrushesInAABB(const Vector &, const Vector &, CBrushQuery *, int, int) override {}

		CPhysCollide *GetCollidableFromDisplacementsInAABB(const Vector &, const Vector &) override
		{
			return nullptr;
		}

		int GetNumDisplacements() override
		{
			return 0;
		}

		void GetDisplacementMesh(int, virtualmeshlist_t *) override {}

		int GetBrushInfo(int, int *, BrushSideInfo_t *, int) override
		{
			return 0;
		}

		bool PointOutsideWorld(const Vector &) override
		{
			return false;
		}

		int GetLeafContainingPoint(const Vector &) override
		{
			return 0;
		}

		ITraceListData *AllocTraceListData() override
		{
			return nullptr;
		}

		void FreeTraceListData(ITraceListData *) override {}

		int GetSetDebugTraceCounter(int, DebugTraceCounterBehavior_t) override
		{
			return 0;
		}
	} g_trace;

	int g_tests = 0;
	float g_first[3];
	std::function<void()> g_onSideWall;

	void Tested(const float wall[3])
	{
		if (g_tests++ == 0)
		{
			std::copy(wall, wall + 3, g_first);
		}
	}
} // namespace

namespace EngineIfaces
{
	IVModelInfo *ModelInfo()
	{
		return nullptr;
	}

	IPhysicsCollision *PhysCollision()
	{
		return nullptr;
	}

	IEngineTrace *EngineTrace()
	{
		return &g_trace;
	}

	IStaticPropMgrServer *StaticPropMgr()
	{
		return nullptr;
	}

	const model_t *FindOrLoadModel(const char *)
	{
		return nullptr;
	}

	float CollisionScale(ICollideable *)
	{
		return 1.0f;
	}

	bool IsStaticProp(IHandleEntity *)
	{
		return false;
	}

	int BrushModelIndex(const model_t *)
	{
		return -1;
	}
} // namespace EngineIfaces

namespace SMHost
{
	int32_t EntityRef(IHandleEntity *)
	{
		return -1;
	}

	ICollideable *RefCollideable(int32_t)
	{
		return nullptr;
	}
} // namespace SMHost

namespace BSPSeam
{
	struct CatchSearch::State
	{
		int left = 3;
		bool caught = false;
	};

	// Pixelsurf on the x = 0 face from y 0 to 40.
	CatchSearch::CatchSearch(const float wall[3], const float *, float, const MoveValues &, bool head) : m_state(new State)
	{
		Tested(wall);
		m_state->caught = !head && wall[0] == 0.0f && wall[1] >= 0.0f && wall[1] <= 40.0f;
	}

	CatchSearch::~CatchSearch() = default;

	bool CatchSearch::Step()
	{
		return --m_state->left > 0;
	}

	void CatchSearch::NewFrame() {}

	bool CatchSearch::Caught() const
	{
		return m_state->left <= 1 && m_state->caught;
	}

	int CatchSearch::Result(float *, float *) const
	{
		return m_state->caught ? CATCH_STANDING : 0;
	}

	int TexturebugCatch(const float wall[3], const float *, float, const MoveValues &, float *)
	{
		return wall[0] == 0.0f && wall[1] == -8.0f ? CATCH_DUCKED : 0;
	}

	int PixelwalkCatch(const float wall[3], const float *, float, float *)
	{
		Tested(wall);
		return CATCH_STANDING;
	}

	int PixelwalkEnd(const float wall[3], const float *, const float *, float, float *)
	{
		Tested(wall);
		return CATCH_STANDING | CATCH_EXACT;
	}

	bool SideWallAt(const float wall[3], const float *, float)
	{
		if (wall[1] > 40.0f && g_onSideWall)
		{
			g_onSideWall();
		}
		return wall[1] > 40.0f;
	}
} // namespace BSPSeam

namespace
{
	using BSPSeam::EdgePoint;
	using BSPSeam::EdgePoints;

	const EdgePoints &Build(float spacing)
	{
		while (!BSPSeam::WallEdgePoints(spacing))
		{
			BSPSeam::EdgeBuildStep(BSPUtil::Deadline(1.0));
		}
		return *BSPSeam::WallEdgePoints(spacing);
	}

	void Edges(const EdgePoints &pts)
	{
		int seam = 0, ends = 0, ledge = 0;
		for (int i = 0; i < pts.Count(); ++i)
		{
			const EdgePoint &p = pts.At(i);
			const float mid[2] = {(p.a[0] + p.c[0]) * 0.5f, (p.a[1] + p.c[1]) * 0.5f};
			if (p.pos[2] != 64.0f)
			{
				// The floor's underside, over nothing.
				CHECK(p.pos[2] == -16.0f && p.Bits() == 0);
			}
			else if (p.Bits() & BSPSeam::EDGE_END)
			{
				++ends;
				CHECK(p.pos[0] < 100.0f && p.a[0] == p.pos[0] && p.a[1] == p.pos[1] && Near(std::hypot(p.c[0] - p.a[0], p.c[1] - p.a[1]), 1.0f));
				CHECK(p.c[0] >= 0.0f && p.c[0] <= 64.0f && std::fabs(p.c[1]) <= 128.0f);
			}
			else if (p.pos[0] < 100.0f)
			{
				// Flush faces: the upper box's bottom edge alone has the seam.
				++seam;
				CHECK(p.Bits() == BSPSeam::EDGE_CONTINUES && Near(mid[0], p.pos[0]) && Near(mid[1], p.pos[1]));
			}
			else if (p.Bits() & BSPSeam::EDGE_TOP)
			{
				++ledge;
				CHECK((p.Bits() & BSPSeam::EDGE_LEDGE) && !(p.Bits() & BSPSeam::EDGE_CONTINUES));
			}
		}
		// Every 16u round 64 x 256, both ends of its four edges, and round 64 x 128.
		CHECK(seam == 40 && ends == 8 && ledge == 24);
	}

	const BSPSeam::MoveValues kValues = {1.0f / 64.0f, 800, 12, 250, false};

	std::vector<int> Kinds()
	{
		std::vector<int> kinds;
		for (int i = 0; i < BSPOverlay::KindCount(); ++i)
		{
			kinds.push_back(BSPOverlay::KindsAt(i));
		}
		return kinds;
	}

	const EdgePoints &NextMap(const char *dir)
	{
		BSPOverlay::OnMapEnd();
		BSPSeam::ClearEdges();
		BSPOverlay::OnMapStart("test", dir);
		g_tests = 0;
		return Build(16.0f);
	}

	void Overlay()
	{
		const char *dir = "overlay";
		const fs::path mapDir = fs::path(dir) / "test";
		const EdgePoints &pts = NextMap(dir);
		std::vector<int> want;
		for (int i = 0; i < pts.Count(); ++i)
		{
			const EdgePoint &p = pts.At(i);
			int bits = p.Bits(), kinds = 0;
			if (bits & BSPSeam::EDGE_END)
			{
				kinds = BSPOverlay::KIND_PIXELWALK_EXACT;
			}
			else
			{
				bool face = p.pos[0] == 0.0f && p.pos[2] == 64.0f;
				kinds |= bits & BSPSeam::EDGE_TOP ? BSPOverlay::KIND_PIXELWALK : 0;
				// 56 from its neighbour at 40, over the side wall.
				kinds |= face && p.pos[1] > 0.0f && p.pos[1] < 60.0f ? BSPOverlay::KIND_PIXELSURF : 0;
				kinds |= face && p.pos[1] == -8.0f ? BSPOverlay::KIND_TEXTUREBUG : 0;
			}
			want.push_back(kinds);
		}

		const float origin[3] = {-10, -100, 64}, other[3] = {600, 0, 0};
		CHECK(BSPOverlay::Start(kValues, 16.0f, origin, true) == 0 && BSPOverlay::Step(0.0f) == pts.Count());
		CHECK(Kinds() == std::vector<int>(pts.Count(), -1));
		CHECK(BSPOverlay::Step(10.0f) == 0 && Kinds() == want);
		CHECK(g_first[0] == 0.0f && std::fabs(g_first[1] + 100.0f) <= 8.0f);
		int all = g_tests;
		CHECK(BSPOverlay::Start(kValues, 16.0f, other, false) == 0 && BSPOverlay::Step(10.0f) == 0 && Kinds() == want);
		fs::remove_all(dir);

		// Cut short by the map's end while y 40 is running: 56 has its kind from it, 72 is next.
		const EdgePoints &cutPts = NextMap(dir);
		const float beyond[3] = {-10, 100, 64};
		CHECK(BSPOverlay::Start(kValues, 16.0f, beyond, true) == 0);
		int sideWalls = 0;
		g_onSideWall = [&sideWalls]()
		{
			if (++sideWalls == 2)
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(600));
			}
		};
		CHECK(BSPOverlay::Step(0.5f) > 0 && sideWalls == 2);
		g_onSideWall = nullptr;
		std::vector<int> cut = Kinds();
		int at40 = -1, at56 = -1;
		for (int i = 0; i < cutPts.Count(); ++i)
		{
			const EdgePoint &p = cutPts.At(i);
			bool face = p.pos[0] == 0.0f && p.pos[2] == 64.0f && !(p.Bits() & BSPSeam::EDGE_END);
			at40 = face && p.pos[1] == 40.0f ? i : at40;
			at56 = face && p.pos[1] == 56.0f ? i : at56;
		}
		CHECK(at40 >= 0 && at56 >= 0 && cut[at40] == BSPOverlay::KIND_PIXELSURF && cut[at56] == BSPOverlay::KIND_PIXELSURF);
		NextMap(dir);
		CHECK(BSPOverlay::Start(kValues, 16.0f, origin, true) == 0);
		cut[at40] = -1;
		cut[at56] = 0;
		CHECK(Kinds() == cut);

		auto file = [&](const char *name, int hours)
		{
			fs::path path = mapDir / name;
			std::fclose(std::fopen(path.string().c_str(), "wb"));
			fs::last_write_time(path, fs::file_time_type::clock::now() - std::chrono::hours(hours));
			return path;
		};
		fs::path stale = file("00000000_00000000_00000000_00000000.bin", 24 * 40), used = file("00000000_00000001_00000000_00000000.bin", 24);
		fs::path crashed = file("a.bin.0.tmp", 2), writing = file("b.bin.0.tmp", 0), foreign = file("readme.txt", 24 * 40);
		CHECK(BSPOverlay::Step(10.0f) == 0 && Kinds() == want && g_tests < all);
		CHECK(!fs::exists(stale) && fs::exists(used) && !fs::exists(crashed) && fs::exists(writing) && fs::exists(foreign));

		NextMap(dir);
		CHECK(BSPOverlay::Start(kValues, 16.0f, nullptr, true) == 1 && Kinds() == want && g_tests == 0);

		BSPSeam::MoveValues queued = kValues;
		queued.surfFix = true;
		BSPOverlay::Queue(queued, 16.0f);
		BSPOverlay::Work(BSPUtil::Deadline(10.0));
		CHECK(g_tests > 0);
		NextMap(dir);
		CHECK(BSPOverlay::Start(queued, 16.0f, nullptr, true) == 1 && Kinds() == want);

		// Cut files aren't loaded.
		for (const fs::directory_entry &e : fs::directory_iterator(mapDir))
		{
			if (e.path().extension() == ".bin" && e.file_size() > 0)
			{
				fs::resize_file(e.path(), e.file_size() - 1);
			}
		}
		NextMap(dir);
		CHECK(BSPOverlay::Start(kValues, 16.0f, nullptr, true) == 0);
		BSPOverlay::OnMapEnd();
		BSPSeam::ClearEdges();
	}
} // namespace

void Seams(const char *gamedata, const char *self)
{
	GameConfig gc(gamedata);
	FakeMap map(gc, {{{-1024, -1024, -16}, {1024, 1024, 0}},
					 {{0, -128, 0}, {64, 128, 64}},
					 {{0, -128, 64}, {64, 128, 128}},
					 {{512, -64, 0}, {576, 64, 64}},
					 {{512.5f, -63.5f, 64}, {575.5f, 63.5f, 128}}});
	gc.bsp = map.bsp.data();
	char err[256];
	CHECK(BSPData::Init(&gc, err, sizeof(err)) && BSPData::Ready());
	Edges(Build(16.0f));
	BSPOverlay::OnLoad(self);
	Overlay();
	BSPData::Clear();
}
