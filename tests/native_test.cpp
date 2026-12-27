// The natives as a plugin calls them, on the fake engine and the modules under them.
#include "bsp_data.h"
#include "bsp_file.h"
#include "bsp_overlay.h"
#include "bsp_seam_edges.h"
#include "bsp_surfprops.h"
#include "bsp_util.h"
#include "plugin.h"
#include "selftest.h"

#include "bspflags.h"
#include "mathlib/mathlib.h"
#include "vphysics_interface.h"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace
{
	const cell_t kNaN = sp_ftoc(NAN);

	cell_t F(float v)
	{
		return sp_ftoc(v);
	}

	bool Has(const Plugin &p, const char *text)
	{
		return p.error.find(text) != std::string::npos;
	}

	// The seam a falling hull holds on, at z 64 of the x = 0 wall. Brush 1 is a box brush.
	const std::vector<Box> kSeam = {{{0, -128, 0}, {64, 128, 64}}, {{0, -128, 64}, {64, 128, 128}}};

	// Natives that gained arguments: a plugin built before passes one fewer. (Without surfFix: Seams and Overlay.)
	void OlderPlugins()
	{
		const struct
		{
			const char *name;
			int args;
		} natives[] = {{"BSP_EngineBuild", 3},    {"BSP_BrushClipBox", 9},   {"BSP_DispHeightAt", 4},
					   {"BSP_DispNearestTri", 7}, {"BSP_EntityKeyValue", 5}, {"BSP_NearestCubemap", 2}};

		for (const auto &n : natives)
		{
			Plugin p;
			p.Call(n.name, std::vector<cell_t>(n.args - 1, p.Out(16)));
			CHECK(Has(p, "older bsppeek.inc"));
		}
	}

	void Strings()
	{
		// "a", then two characters of two bytes.
		WriteMap({{BSPFile::LUMP_ENTITIES,
				   {"{\n\"classname\" \"a\xC3\xA9\xC3\xA9\"\n\"OnUser1\" \"x\"\n\"OnUser1\" \"yy\"\n\"origin\" \"1 2 3\"\n}\n{\n\"classname\" "
					"\"b\"\n}\n"}}});
		Plugin p;
		cell_t buf = p.Out(4);
		const char *cut[] = {nullptr, "", "a", "a", "a\xC3\xA9", "a\xC3\xA9", "a\xC3\xA9\xC3\xA9"};
		for (int max = 1; max <= 6; ++max)
		{
			CHECK(p.Call("BSP_EntityClassname", {0, buf, max}) == 5 && !std::strcmp(p.Text(buf), cut[max]));
		}
		cell_t untouched = p.Out();
		CHECK(p.Call("BSP_EntityClassname", {0, untouched, 0}) == 5 && p.Int(untouched) == Plugin::kUnset);
		CHECK(p.Call("BSP_EntityClassname", {9, buf, 16}) == 0 && !*p.Text(buf) && p.error.empty());
		p.Call("BSP_EntityClassname", {0, buf, -1});
		CHECK(Has(p, "maxlen -1"));

		cell_t key = p.String("onuser1");
		CHECK(p.Call("BSP_EntityKeyValue", {0, key, buf, 16, 0}) == 1 && !std::strcmp(p.Text(buf), "x"));
		CHECK(p.Call("BSP_EntityKeyValue", {0, key, buf, 16, 1}) == 2 && !std::strcmp(p.Text(buf), "yy"));
		CHECK(p.Call("BSP_EntityKeyValue", {0, key, buf, 16, 2}) == 0 && p.Call("BSP_EntityKeyValue", {0, key, buf, 16, -1}) == 0);
		CHECK(p.Call("BSP_FindEntityByKeyValue", {p.String("classname"), p.String("b"), 0}) == 1);

		cell_t origin = p.Out(3);
		CHECK(p.Call("BSP_EntityOrigin", {0, origin}) == 1 && p.Float(origin, 2) == 3.0f);
		CHECK(p.Call("BSP_EntityOrigin", {1, origin}) == 0 && p.Float(origin, 0) == 0.0f && p.Float(origin, 2) == 0.0f);

		cell_t version = p.Out();
		CHECK(p.Call("BSP_EngineBuild", {buf, 16, version}) == 18 && p.Int(version) == 1575 && std::strlen(p.Text(buf)) == 15);
	}

	void Data()
	{
		Plugin p;
		CHECK(p.Call("BSP_SelfTest", {})
			  == (SelfTestBits::BRUSHES | SelfTestBits::TREE | SelfTestBits::BOXBRUSHES | SelfTestBits::VIS | SelfTestBits::LUMPS));
		CHECK(p.Call("BSP_BrushCount", {}) == 2 && p.Call("BSP_RebuildCache", {}) == 2);

		// The whole count, whatever fits.
		cell_t list = p.Out();
		CHECK(p.Call("BSP_LeafBrushes", {0, list, 1}) == 2 && p.Int(list) == 0);
		CHECK(p.Call("BSP_LeafBrushes", {9, list, 1}) == -1 && p.Call("BSP_LeafBrushes", {0, list, 0}) == 2);
		p.Call("BSP_LeafBrushes", {0, list, -1});
		CHECK(Has(p, "maxBrushes -1"));

		cell_t mins = p.Out(3), maxs = p.Out(3);
		CHECK(p.Call("BSP_BrushBounds", {1, mins, maxs}) == 1 && p.Float(mins, 2) == 64.0f && p.Float(maxs, 1) == 128.0f);
		CHECK(p.Call("BSP_BrushBounds", {2, mins, maxs}) == 0 && p.Float(mins, 2) == 0.0f && p.Float(maxs, 1) == 0.0f);
		cell_t normal = p.Out(3), dist = p.Out();
		CHECK(p.Call("BSP_BrushSidePlane", {0, 3, normal, dist}) == 1 && p.Float(normal, 0) == -1.0f && p.Float(dist) == 0.0f);
		CHECK(p.Call("BSP_BrushSidePlane", {1, 0, normal, dist}) == 0 && p.Float(normal, 0) == 0.0f);
		cell_t raw[3] = {p.Out(), p.Out(), p.Out()};
		CHECK(p.Call("BSP_BrushRaw", {1, raw[0], raw[1], raw[2]}) == 1 && p.Int(raw[0]) == 0xFFFF && p.Int(raw[2]) == CONTENTS_SOLID);
		CHECK(p.Call("BSP_BrushRaw", {2, raw[0], raw[1], raw[2]}) == 0 && p.Int(raw[0]) == -1 && p.Int(raw[1]) == -1 && p.Int(raw[2]) == 0);

		// One vertex of the four, three floats.
		cell_t verts = p.Out(3);
		CHECK(p.Call("BSP_BrushSideWinding", {0, 0, verts, 1}) == 4 && p.Float(verts) == 64.0f
			  && p.Call("BSP_BrushSideWinding", {1, 0, verts, 1}) == -1);

		cell_t in = p.Floats({32, 0, 32}), nan = p.Cells({F(0), kNaN, F(0)});
		CHECK(p.Call("BSP_PointInBrush", {0, in}) == 1 && p.Call("BSP_PointInBrush", {1, in}) == 0);
		CHECK(p.Call("BSP_PointContentsBrushes", {in}) == CONTENTS_SOLID && p.error.empty());
		p.Call("BSP_LeafAtPoint", {nan});
		CHECK(Has(p, "pos") && Has(p, "must be finite"));

		// From 100u over the top onto it.
		cell_t from = p.Floats({32, 0, 228}), to = p.Floats({32, 0, 28}), hmn = p.Floats({-16, -16, 0}), hmx = p.Floats({16, 16, 72});
		cell_t fraction = p.Out(), end = p.Out(3), solid = p.Out();
		CHECK(p.Call("BSP_BrushClipBox", {1, from, to, hmn, hmx, fraction, end, normal, solid}) == 1);
		CHECK(Near(p.Float(end, 2), 128 + 1 / 32.0f) && Near(p.Float(fraction), 0.5f) && p.Float(normal, 2) == 1.0f && p.Int(solid) == 0);

		std::vector<cell_t> trace = {from, to, hmn, hmx, MASK_PLAYERSOLID, 0, fraction, end, normal, solid};
		cell_t more[7];
		for (cell_t &out : more)
		{
			trace.push_back(out = p.Out());
		}
		cell_t name = p.Out(4);
		trace.insert(trace.end(), {name, 16});
		CHECK(p.Call("BSP_TraceHull", trace) == 1 && Near(p.Float(end, 2), 128 + 1 / 32.0f) && p.Float(more[3]) == 128.0f && p.Int(more[6]) == 1);
		CHECK(!*p.Text(name));
		trace[2] = nan;
		p.Call("BSP_TraceHull", trace);
		CHECK(Has(p, "mins"));

		cell_t row = p.Out(2);
		CHECK(p.Call("BSP_VisRowDecompress", {0, row, 2}) == -1 && p.Call("BSP_ClustersVisible", {0, 0}) == 0);
		cell_t disp = p.Out();
		CHECK(p.Float(p.Cells({p.Call("BSP_DispHeightAt", {F(0), F(0), disp, normal})})) == BSPUtil::kNoHit && p.Int(disp) == -1);
		// Its optional outputs left out.
		CHECK(p.Float(p.Cells({p.Call("BSP_DispNearestTri", {in, F(0), disp, 0, 0, 0, 0})})) == -1.0f && p.Int(disp) == -1);
	}

	void SeamOrderWithoutData()
	{
		Plugin p;
		cell_t origin = p.Floats({-16, 0, 64}), along = p.Floats({0, 1, 0}), lower = p.Out(2), upper = p.Out(2);
		CHECK(p.Call("BSP_SeamOrder", {0, 1, origin, along, F(-8), F(8), F(3500), F(1 / 64.0f), F(250), lower, upper}) == -1);
		CHECK(p.Float(lower) == -1.0f && p.Float(lower, 1) == -1.0f && p.Float(upper) == -1.0f && p.Float(upper, 1) == -1.0f);
	}

	void Seams()
	{
		Plugin p;
		cell_t wall = p.Floats({0, 0, 64}), west = p.Floats({-2, 0, 5}), up = p.Floats({0, 0, 1}), speed = p.Out(2), start = p.Out(6);
		std::vector<cell_t> args = {wall, west, F(64), F(1 / 64.0f), F(800), F(12), F(250), speed, start, 0};
		CHECK(p.Call("BSP_SeamCatch", args) == 3 && p.Float(speed, 1) == 6062.0f && p.Float(start, 2) > 64.0f && p.error.empty());
		CHECK(p.Call("BSP_HeadSeamCatch", args) == 0 && p.Float(speed) == -1.0f);
		const std::vector<cell_t> noSurfFix(args.begin(), args.end() - 1);
		CHECK(p.Call("BSP_SeamCatch", noSurfFix) == 3 && p.error.empty() && p.Call("BSP_HeadSeamCatch", noSurfFix) == 0 && p.error.empty());

		const struct
		{
			int arg;
			cell_t value;
			const char *error;
		} bad[] = {{0, up, ""},          {1, up, "wallNorm"},    {2, kNaN, "seamZ"},         {3, F(0), "tickInterval"}, {3, kNaN, "tickInterval"},
				   {4, kNaN, "gravity"}, {6, F(-1), "maxspeed"}, {6, F(1e6f), "at most 512"}};

		for (const auto &b : bad)
		{
			std::vector<cell_t> with = args;
			with[b.arg] = b.value;
			p.Call("BSP_SeamCatch", with);
			CHECK(*b.error ? Has(p, b.error) : p.error.empty());
		}

		cell_t heights = p.Out(2);
		CHECK(p.Call("BSP_SeamCandidates", {wall, west, F(-10), F(200), heights, 2}) == 3 && p.Float(heights, 1) == 64.0f);
		for (cell_t top : {F(3000), F(-20), kNaN})
		{
			p.Call("BSP_SeamCandidates", {wall, west, F(-10), top, heights, 2});
			CHECK(Has(p, "zMax"));
		}

		cell_t info = p.Out(4);
		CHECK(p.Call("BSP_TexturebugCatch", {wall, west, F(64), F(1 / 64.0f), F(800), F(250), info}) == 0 && p.error.empty());
		CHECK(p.Call("BSP_PixelwalkCatch", {wall, west, F(64), info}) == 0 && p.Call("BSP_PixelwalkEnd", {wall, west, up, F(64), info}) == 0);
		CHECK(Has(p, "along"));

		cell_t v[5];
		for (cell_t &out : v)
		{
			out = p.Out();
		}
		CHECK(p.Call("BSP_LeafBrushPairAtSeam", {wall, F(64), v[0], v[1], v[2], v[3], v[4]}) == 1 && p.Int(v[1]) == 1 && p.Int(v[4]) == 1);
		CHECK(p.Call("BSP_FindBoxBrushPairAtSeam", {wall, F(64), v[0], v[1]}) == 0 && p.Int(v[0]) == -1 && p.Int(v[1]) == 0);

		cell_t origin = p.Floats({-16, 0, 64}), along = p.Floats({0, 1, 0}), lower = p.Out(2), upper = p.Out(2);
		std::vector<cell_t> order = {0, 1, origin, along, F(-8), F(8), F(3500), F(1 / 64.0f), F(250), lower, upper};
		CHECK(p.Call("BSP_SeamOrder", order) == 1 && p.Float(lower) == 0.0f && Near(p.Float(lower, 1), 3500, 1) && p.Float(upper) == -1.0f);
		order[1] = 0;
		p.Call("BSP_SeamOrder", order);
		CHECK(Has(p, "two different"));
		order[1] = 2;
		p.Call("BSP_SeamOrder", order);
		CHECK(Has(p, "0 to 1"));
		order[1] = 1;
		order[6] = kNaN;
		p.Call("BSP_SeamOrder", order);
		CHECK(Has(p, "speedMax"));
	}

	void Overlay()
	{
		Plugin p;
		const int kRow = BSPSeam::kEdgePointFloats;
		cell_t values = p.Floats({1 / 64.0f, 800, 12, 250}), at = p.Floats({0, 0, 64}), all = p.Out(256 * kRow), last = p.Out(kRow);
		CHECK(p.Call("BSP_OverlayStart", {values, F(64), at, 1, 0}) == -1 && p.Call("BSP_OverlayKinds", {0, all, 1}) == -1);
		BSPOverlay::OnMapStart("test", "overlay");
		CHECK(p.Call("BSP_WallEdgePoints", {F(64), 0, all, 256}) == -2 && p.Call("BSP_OverlayStart", {values, F(64), at, 1, 0}) == -2);
		while (BSPSeam::EdgeBuildStep(BSPUtil::Deadline(1.0)))
		{
		}
		int total = p.Call("BSP_WallEdgePoints", {F(64), 0, all, 256});
		CHECK(total > 8 && total <= 256 && p.Int(all, total * kRow) == Plugin::kUnset);
		// From the last on: one, though more would fit.
		CHECK(p.Call("BSP_WallEdgePoints", {F(64), total - 1, last, 5}) == total
			  && !std::memcmp(p.Text(last), &p.Int(all, (total - 1) * kRow), kRow * 4));
		CHECK(p.Call("BSP_WallEdgePoints", {F(64), total + 9, last, 5}) == total);
		for (const std::vector<cell_t> &bad :
			 {std::vector<cell_t> {F(0.5f), 0, last, 1}, {kNaN, 0, last, 1}, {F(64), -1, last, 1}, {F(64), 0, last, -1}})
		{
			p.Call("BSP_WallEdgePoints", bad);
			CHECK(!p.error.empty());
		}

		cell_t kinds = p.Out(256), nan = p.Cells({F(1 / 64.0f), kNaN, F(12), F(250)});
		CHECK(p.Call("BSP_OverlayStart", {values, F(64), Plugin::kNullVector, 0, 0}) == 0 && p.error.empty());
		CHECK(p.Call("BSP_OverlayNearest", {at}) == total && p.Call("BSP_OverlayStep", {F(0)}) == total);
		CHECK(p.Call("BSP_OverlayKinds", {0, kinds, 256}) == total && p.Int(kinds) == -1 && p.Int(kinds, total) == Plugin::kUnset);
		int left = total;
		for (int n = 0; n < 100 && left > 0; ++n)
		{
			left = p.Call("BSP_OverlayStep", {F(1)});
		}
		CHECK(left == 0 && p.Call("BSP_OverlayKinds", {0, kinds, 256}) == total);
		int caught = 0;
		for (int i = 0; i < total; ++i)
		{
			caught += p.Int(kinds, i) == BSPOverlay::KIND_PIXELSURF && p.Float(all, i * kRow + 2) == 64.0f;
		}
		CHECK(caught > 0);
		// Without surfFix: the same pass.
		CHECK(p.Call("BSP_OverlayStart", {values, F(64), Plugin::kNullVector, 1}) == 1 && p.error.empty());
		p.Call("BSP_OverlayQueue", {values, F(64)});
		CHECK(p.error.empty());
		p.Call("BSP_OverlayStep", {F(61)});
		CHECK(Has(p, "0 to 60"));
		p.Call("BSP_OverlayStart", {values, F(64), nan, 0, 0});
		CHECK(Has(p, "origin"));
		p.Call("BSP_OverlayQueue", {nan, F(64), 0});
		CHECK(Has(p, "gravity"));
		p.Call("BSP_OverlayQueue", {values, F(0), 0});
		CHECK(Has(p, "spacing"));
		BSPOverlay::OnMapEnd();
		BSPSeam::ClearEdges();
	}

	class FakeSurfaceProps : public IPhysicsSurfaceProps
	{
	public:
		surfacedata_t data = {};

		int SurfacePropCount() const override
		{
			return 1;
		}

		int GetSurfaceIndex(const char *name) const override
		{
			return std::strcmp(name, "ice") ? -1 : 0;
		}

		surfacedata_t *GetSurfaceData(int) override
		{
			return &data;
		}

		const char *GetPropName(int) const override
		{
			return "ice";
		}

		// clang-format off
		UNUSED(int, ParseSurfaceData(const char *, const char *))
		UNUSED(void, GetPhysicsProperties(int, float *, float *, float *, float *) const)
		UNUSED(const char *, GetString(unsigned short) const)
		UNUSED(void, SetWorldMaterialIndexTable(int *, int))
		UNUSED(void, GetPhysicsParameters(int, surfacephysicsparams_t *) const)
		// clang-format on
	};

	void SurfaceProps(GameConfig &gc)
	{
		Plugin p;
		cell_t buf = p.Out(4), ice = p.String("ice");
		std::vector<cell_t> args = {0};
		for (int i = 0; i < 9; ++i)
		{
			args.push_back(p.Out());
		}
		CHECK(p.Call("BSP_SurfacePropsReady", {}) == 0 && p.Call("BSP_SurfacePropIndex", {ice}) == -1 && p.Call("BSP_SurfacePropAddress", {0}) == 0);
		CHECK(p.Call("BSP_SurfacePropData", args) == 0 && p.Int(args[8]) == -1 && p.Float(args[1]) == 0.0f);

		FakeSurfaceProps props;
		g_surfaceProps = &props;
		char err[256];
		CHECK(BSPSurfProps::Init(&gc, err, sizeof(err)));
		props.data.physics.friction = 0.25f;
		auto put = [&](const char *key, auto value) { std::memcpy(reinterpret_cast<char *>(&props.data) + gc.Off(key), &value, sizeof(value)); };
		put("surfacedata_maxspeedfactor", 0.5f);
		put("surfacedata_jumpfactor", 1.5f);
		put("surfacedata_material", (uint16_t)'Q');
		put("surfacedata_climbable", (uint8_t)1);
		CHECK(p.Call("BSP_SurfacePropCount", {}) == 1 && p.Call("BSP_SurfacePropIndex", {ice}) == 0);
		CHECK(p.Call("BSP_SurfacePropName", {0, buf, 16}) == 3 && !std::strcmp(p.Text(buf), "ice")
			  && p.Call("BSP_SurfacePropName", {1, buf, 16}) == 0);
		CHECK(p.Call("BSP_SurfacePropData", args) == 1 && p.Float(args[1]) == 0.25f && p.Float(args[6]) == 0.5f && p.Float(args[7]) == 1.5f);
		CHECK(p.Int(args[8]) == 'Q' && p.Int(args[9]) == 1);
		cell_t address = (cell_t) reinterpret_cast<uintptr_t>(&props.data);
		CHECK(p.Call("BSP_SurfacePropAddress", {0}) == address && p.Call("BSP_SurfacePropAddress", {1}) == 0);
		// SourceMod 1.13's 64-bit Address comes back through a hidden first argument.
		Plugin wide;
		wide.WideAddress();
		cell_t out = wide.Out(2);
		wide.Call("BSP_SurfacePropAddress", {out, 0});
		CHECK(wide.Int(out) == address && wide.Int(out, 1) == 0);
		g_surfaceProps = nullptr;
	}
} // namespace

// Argument: gamedata/bsppeek.games.txt.
int main(int argc, char **argv)
{
	GameConfig gc(argc > 1 ? argv[1] : "");
	OlderPlugins();
	Strings();
	SeamOrderWithoutData();
	FakeMap map(gc, kSeam);
	gc.addresses["g_BSPData"] = map.bsp.data();
	char err[256];
	CHECK(BSPData::Init(&gc, err, sizeof(err)) && BSPData::Ready());
	Data();
	Seams();
	Overlay();
	SurfaceProps(gc);
	std::printf("%d failed\n", g_failed);
	return g_failed ? 1 : 0;
}
