// The seam tests themselves, on the fake engine's box brushes: collide's clipping, in the trace list's order.
#include "bsp_data.h"
#include "bsp_seam.h"
#include "bsp_seam_brushes.h"
#include "bsp_seam_heights.h"
#include "collide.h"
#include "fakes.h"

#include <vector>

namespace
{
	using namespace BSPSeam;

	const float kWest[3] = {-1, 0, 0}, kNorth[3] = {0, 1, 0};
	const Box kLower = {{0, -128, 0}, {64, 128, 64}}, kUpper = {{0, -128, 64}, {64, 128, 128}};
	// Away from the wall, for its place in the brush order.
	const Box kFar = {{900, 900, 0}, {964, 964, 64}};

	MoveValues Values(bool surfFix = false)
	{
		return {1.0f / 64.0f, 800, 12, 250, surfFix};
	}

	struct World
	{
		FakeMap map;

		World(GameConfig &gc, const std::vector<Box> &boxes, const float *cut = nullptr) : map(gc, boxes, cut)
		{
			BSPData::Clear();
			gc.addresses["g_BSPData"] = map.bsp.data();
			char err[256];
			CHECK(BSPData::Init(&gc, err, sizeof(err)) && BSPData::Ready());
		}
	};

	int SeamAt(float z, bool head, bool surfFix = false, float *speed = nullptr, float *start = nullptr)
	{
		const float wall[3] = {0, 0, z};
		float s[2], o[6];
		return Catch(wall, kWest, z, Values(surfFix), head, speed ? speed : s, start ? start : o);
	}

	// A falling hull needs the lower brush first, a rising one the upper.
	void Order(GameConfig &gc)
	{
		const int both = CATCH_STANDING | CATCH_DUCKED;
		float speed[2], start[6];
		{
			World w(gc, {kLower, kUpper});
			for (bool surfFix : {false, true})
			{
				CHECK(SeamAt(64, false, surfFix, speed, start) == both && SeamAt(64, true, surfFix) == 0);
				CHECK(speed[0] == 0.0f && speed[1] == collide::kSpeedMax);
				// 16u and up to 2 epsilon off the wall, the feet as far over the seam.
				CHECK(start[0] <= -16.0f && start[0] >= -16.0625f && start[2] > 64.0f && start[2] <= 64.0625f && start[5] < 0.0f);
			}
			CHECK(SeamAt(32, false) == 0 && SeamAt(32, true) == 0);
		}
		// The upper one a box brush, whose ties go to z: a six-sided one's wall side comes before its bottom.
		World w(gc, {kFar, kUpper, kLower});
		CHECK(SeamAt(64, false) == 0 && SeamAt(64, true, false, speed, start) == both);
		CHECK(start[2] + collide::kHullStanding < 64.0f && start[2] + collide::kHullStanding >= 63.9375f && start[5] > 0.0f);
		// The top of the wall holds nothing, and a hull lands on it.
		CHECK(SeamAt(128, false) == 0);
	}

	void Texturebug(GameConfig &gc)
	{
		const float wall[3] = {0, 0, 64}, diagonal[3] = {-0.6f, 0.8f, 0};
		float info[2];
		{
			// Odd ones are box brushes.
			World w(gc, {kFar, kUpper});
			CHECK(TexturebugCatch(wall, kWest, 64, Values(), info) == (CATCH_STANDING | CATCH_DUCKED));
			CHECK(info[0] == 64.0f && info[1] > 0.0f && info[1] < 0.001f);
			CHECK(TexturebugCatch(wall, kWest, 96, Values(), info) == 0 && TexturebugCatch(wall, diagonal, 64, Values(), info) == 0);
		}
		World w(gc, {kUpper, kFar});
		CHECK(TexturebugCatch(wall, kWest, 64, Values(), info) == 0);
	}

	void Pixelwalk(GameConfig &gc)
	{
		const float wall[3] = {0, 0, 64};
		float info[4];
		{
			World w(gc, {kLower, {{0.5f, -128, 64}, {64, 128, 128}}});
			CHECK(PixelwalkCatch(wall, kWest, 64, info) == (CATCH_STANDING | CATCH_DUCKED));
			CHECK(Near(info[0], 0.5f, 0.05f) && Near(info[1], 64 + collide::DIST_EPSILON) && Near(info[2], -15.5f) && info[3] == 0.0f);
		}
		{
			// A floor.
			World w(gc, {{{-256, -128, 0}, {64, 128, 64}}, {{0.5f, -128, 64}, {64, 128, 128}}});
			CHECK(PixelwalkCatch(wall, kWest, 64, info) == 0);
		}
		const float end[3] = {0, 0, 64};
		{
			// The flush cover starts 4u along the edge, one set back 0.5u before it: a strip that wide.
			World w(gc, {{{0, 0, 0}, {64, 128, 64}}, {{0, 4, 64}, {64, 128, 128}}, {{0.5f, 0, 64}, {64, 4, 128}}});
			CHECK(PixelwalkEnd(end, kWest, kNorth, 64, info) == (CATCH_STANDING | CATCH_DUCKED | CATCH_EXACT));
			CHECK(Near(info[0], 4.0f, 0.1f) && info[2] == -16.0f && Near(info[3], -14.0f, 0.1f));
		}
		{
			// Without it the top is a floor further into the wall.
			World w(gc, {{{0, 0, 0}, {64, 128, 64}}, {{0, 4, 64}, {64, 128, 128}}});
			CHECK(PixelwalkEnd(end, kWest, kNorth, 64, info) == 0);
		}
		World w(gc, {{{0, 0, 0}, {64, 128, 64}}, {{0, 0, 64}, {64, 128, 128}}});
		CHECK(PixelwalkEnd(end, kWest, kNorth, 64, info) == 0);
	}

	void Pairs(GameConfig &gc)
	{
		const float at[3] = {0, 0, 64};
		int lower, upper, leaf, lowerPos, upperPos;
		{
			World w(gc, {kLower, kUpper});
			CHECK(LeafBrushPairAtSeam(at, 64, lower, upper, leaf, lowerPos, upperPos) && lower == 0 && upper == 1 && lowerPos == 0 && upperPos == 1);
			CHECK(!FindBoxBrushPairAtSeam(at, 64, lower, upper) && lower == -1 && upper == 0);
			CHECK(!FindBrushPairAtSeam(at, 32, lower, upper) && lower == -1 && upper == -1);
		}
		World w(gc, {kFar, kUpper, kFar, kLower});
		CHECK(!LeafBrushPairAtSeam(at, 64, lower, upper, leaf, lowerPos, upperPos) && lower == 3 && upper == 1 && lowerPos == 3 && upperPos == 1);
		CHECK(FindBoxBrushPairAtSeam(at, 64, lower, upper) && lower == 1 && upper == 0);
	}

	void Heights(GameConfig &gc)
	{
		World w(gc, {kLower, kUpper});
		const float wall[3] = {0, 0, 0};
		std::vector<float> zs;
		Candidates(wall, kWest, -10, 200, zs);
		CHECK((zs == std::vector<float> {0, 64, 128}));
		// What only the rays find, in the last part of a unit too.
		for (float z : {29.25f, 30.25f, 30.5f})
		{
			g_nothingFrom = z;
			Candidates(wall, kWest, 20, 30.5f, zs);
			CHECK((zs == std::vector<float> {z}));
		}
		g_nothingFrom = 1e9f;
		Candidates(wall, kWest, 20, 20, zs);
		CHECK(zs.empty());

		// Up to 34: the leaning brush's column ends at 34.9.
		const float plane[4] = {-0.9961947f, 0, 0.0871557f, 0}, on[3] = {2.7996f, 0, 32};
		World lean(gc, {{{0, -128, 0}, {64, 128, 128}}}, plane);
		Candidates(on, plane, 12, 34, zs);
		CHECK(zs.empty());
		g_nothingFrom = 29.25f;
		Candidates(on, plane, 12, 34, zs);
		CHECK((zs == std::vector<float> {29.25f}));
		g_nothingFrom = 1e9f;

		// The faces cross at 30, where neither brush has an edge.
		const float out[4] = {plane[0], plane[1], plane[2], 2.614671f}, cross[3] = {0, 0, 30};
		World bend(gc, {{{-16, -128, 0}, {64, 128, 128}}, {{0, -128, 0}, {64, 128, 128}}}, out);
		Candidates(cross, kWest, 12, 32, zs);
		CHECK(zs.size() == 1 && Near(zs[0], 30.0f, 0.01f));
	}
} // namespace

// Argument: gamedata/bsppeek.games.txt.
int main(int argc, char **argv)
{
	GameConfig gc(argc > 1 ? argv[1] : "");
	Order(gc);
	Texturebug(gc);
	Pixelwalk(gc);
	Pairs(gc);
	Heights(gc);
	std::printf("%d failed\n", g_failed);
	return g_failed ? 1 : 0;
}
