// Without the SDK, so on Windows too.
#include "collide.h"
#include "test.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

namespace
{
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

		collide::SeamOrderQuery q = {{0, 0, 0}, {1, 0, 0}, -100, 100, 250, 1.0f / 64.0f, collide::kStepSize, 3500, 1, 2};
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
			collide::SeamOrderQuery q = {{on(), on(), on()}, {1, 0, 0}, -64, 64, 250, 1.0f / 64.0f, collide::kStepSize, 3500, 1, 2};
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

	// The same from every compiler. No std distributions: they differ between standard libraries.
	void SameBits()
	{
		uint32_t hash = 2166136261u;
		auto add = [&hash](const void *p, size_t n)
		{
			for (size_t i = 0; i < n; ++i)
			{
				hash = (hash ^ static_cast<const uint8_t *>(p)[i]) * 16777619u;
			}
		};
		std::mt19937 rng(11);
		auto at = [&rng](int range) { return (float)((int)(rng() % (unsigned)(range * 32)) - range * 16) / 16.0f; };
		for (int n = 0; n < 20000; ++n)
		{
			collide::Plane planes[8];
			collide::Side sides[8];
			for (int i = 0; i < 8; ++i)
			{
				planes[i] = {{0, 0, 0}, 8.0f + at(8)};
				planes[i].normal[i % 3] = i < 3 ? 1.0f : -1.0f;
				if (i >= 6)
				{
					float x = at(1), y = at(1), z = 1.5f, len = std::sqrt(x * x + y * y + z * z);
					planes[i] = {{x / len, y / len, z / len}, 8.0f + at(8)};
				}
				sides[i] = {&planes[i], (uint8_t)(i == 7)};
			}
			float start[3], end[3], mn[3], mx[3];
			for (int k = 0; k < 3; ++k)
			{
				start[k] = at(100) / 3.0f;
				end[k] = at(100) / 3.0f;
				mn[k] = -planes[k + 3].dist;
				mx[k] = planes[k].dist;
			}
			const float hmn[3] = {-16, -16, 0}, hmx[3] = {16, 16, 72}, none[3] = {0, 0, 0};
			for (int hull = 0; hull < 2; ++hull)
			{
				collide::Ray ray = collide::MakeRay(start, end, hull ? hmn : none, hull ? hmx : none);
				collide::Trace tr;
				collide::ClearTrace(tr);
				hull ? collide::ClipBoxToBrush(ray, tr, sides, 8) : collide::ClipRayToBrush(ray, tr, sides, 8);
				collide::ClipBoxToBoxBrush(ray, tr, mn, mx);
				add(&tr.plane, sizeof(tr.plane));
				add(&tr.fraction, sizeof(float));
				add(&tr.fractionLeftSolid, sizeof(float));
				const uint8_t solid[2] = {tr.allSolid, tr.startSolid};
				add(solid, sizeof(solid));
			}
			float boxMins[3], boxMaxs[3];
			collide::MovementListBox(start, end, 250.0f, 1.0f / 64.0f, collide::kStepSize, boxMins, boxMaxs);
			add(boxMins, sizeof(boxMins));
			add(boxMaxs, sizeof(boxMaxs));
		}
		if (hash != 0x8432754Du)
		{
			std::printf("hash 0x%08Xu\n", hash);
		}
		CHECK(hash == 0x8432754Du);
	}
} // namespace

int main()
{
	Clipping();
	BrushOrder();
	OrderCells();
	SameLeaves();
	SameBits();
	std::printf("%d failed\n", g_failed);
	return g_failed ? 1 : 0;
}
