// The wall edges on the fake engine, and overlay passes with the seam tests faked.
#include "bsp_data.h"
#include "bsp_overlay.h"
#include "bsp_seam.h"
#include "bsp_seam_edges.h"
#include "bsp_util.h"
#include "fakes.h"

#include <chrono>
#include <filesystem>
#include <functional>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace
{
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
				// Past the step's end.
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
			}
		};
		while (sideWalls < 2 && BSPOverlay::Step(1e-4f) > 0)
		{
		}
		CHECK(sideWalls == 2);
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
		std::string current = fs::directory_iterator(mapDir)->path().filename().string().substr(0, 18);
		fs::path stale = file("00000000_00000000_00000000_00000000.bin", 24 * 40), used = file("00000000_00000001_00000000_00000000.bin", 24);
		// This version's never go stale.
		fs::path kept = file((current + "00000000_00000000.bin").c_str(), 24 * 400);
		fs::path crashed = file("a.bin.0.tmp", 2), writing = file("b.bin.0.tmp", 0), foreign = file("readme.txt", 24 * 40);
		CHECK(BSPOverlay::Step(10.0f) == 0 && Kinds() == want && g_tests < all);
		CHECK(!fs::exists(stale) && fs::exists(used) && fs::exists(kept) && !fs::exists(crashed) && fs::exists(writing) && fs::exists(foreign));

		NextMap(dir);
		CHECK(BSPOverlay::Start(kValues, 16.0f, nullptr, true) == 1 && Kinds() == want && g_tests == 0);

		BSPSeam::MoveValues queued = kValues;
		queued.surfFix = true;
		BSPOverlay::Queue(queued, 16.0f);
		BSPOverlay::Work(BSPUtil::Deadline(10.0));
		CHECK(g_tests > 0);
		NextMap(dir);
		CHECK(BSPOverlay::Start(queued, 16.0f, nullptr, true) == 1 && Kinds() == want);

		// A done one started over, then left for other values, is finished again.
		BSPOverlay::Queue(queued, 16.0f);
		BSPOverlay::Work(BSPUtil::Deadline(10.0));
		CHECK(BSPOverlay::Start(queued, 16.0f, nullptr, false) == 0 && BSPOverlay::Start(kValues, 16.0f, nullptr, true) == 1);
		BSPOverlay::Work(BSPUtil::Deadline(10.0));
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

void Seams(const char *gamedata)
{
	GameConfig gc(gamedata);
	char err[256];
	{
		// Two tops meeting at y 10.03, their ends either side of a corner bucket's boundary: the top goes on.
		FakeMap split(gc, {{{0, -128, 0}, {64, 10.03124f, 64}}, {{0, 10.03125f, 0}, {64, 128, 64}}, {{0, -128, 64}, {64, 128, 128}}});
		gc.addresses["g_BSPData"] = split.bsp.data();
		CHECK(BSPData::Init(&gc, err, sizeof(err)) && BSPData::Ready());
		const EdgePoints &pts = Build(16.0f);
		int ends = 0;
		for (int i = 0; i < pts.Count(); ++i)
		{
			ends += (pts.At(i).Bits() & BSPSeam::EDGE_END) != 0;
			CHECK(!(pts.At(i).Bits() & BSPSeam::EDGE_END) || std::fabs(pts.At(i).pos[1]) == 128.0f);
		}
		CHECK(ends == 8);
		BSPSeam::ClearEdges();
		BSPData::Clear();
	}
	FakeMap map(gc, {{{-1024, -1024, -16}, {1024, 1024, 0}},
					 {{0, -128, 0}, {64, 128, 64}},
					 {{0, -128, 64}, {64, 128, 128}},
					 {{512, -64, 0}, {576, 64, 64}},
					 {{512.5f, -63.5f, 64}, {575.5f, 63.5f, 128}}});
	gc.addresses["g_BSPData"] = map.bsp.data();
	CHECK(BSPData::Init(&gc, err, sizeof(err)) && BSPData::Ready());
	Edges(Build(16.0f));
	Overlay();
	BSPData::Clear();
}
