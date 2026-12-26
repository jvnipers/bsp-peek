#ifndef _INCLUDE_BSPPEEK_COLLIDE_H_
#define _INCLUDE_BSPPEEK_COLLIDE_H_

#include <cstdint>
#include <vector>

// Bit-exact port of CS:GO engine.so 740 brush clipping and movement brush order, in its instruction order.
// Needs SSE float math (-mfpmath=sse): x87 keeps excess precision.
namespace collide
{
	constexpr float DIST_EPSILON = 0.03125f;
	// sv_stepsize's default: the seam tests and BSP_SeamOrder assume it.
	constexpr float STEP_SIZE = 18.0f;
	// The player's hull.
	constexpr float HULL_HALF = 16.0f, HULL_STANDING = 72.0f, HULL_DUCKED = 54.0f;
	// sqrt(3) * sv_maxvelocity's 3500: sv_maxvelocity clamps per axis, so the fastest a player moves.
	constexpr float SPEED_MAX = 6062.0f;

	struct Plane
	{
		float normal[3];
		float dist;
	};

	struct Side
	{
		const Plane *plane;
		uint8_t bevel;
	};

	// invDelta is 1.0f / delta, FLT_MAX for a zero component.
	struct Ray
	{
		float start[3];
		float end[3];
		float extents[3];
		float delta[3];
		float invDelta[3];
		bool isPoint;
	};

	// The engine's trace minus what nothing here reads (surface, contents).
	struct Trace
	{
		Plane plane;
		float fraction;
		float fractionLeftSolid;
		bool allSolid;
		bool startSolid;
	};

	// Ray_t::Init plus CM_BoxTraceAgainstLeafList's TraceInfo_t setup.
	Ray MakeRay(const float start[3], const float end[3], const float mins[3], const float maxs[3]);

	void ClearTrace(Trace &tr);

	// CM_ClipBoxToBrush<false>
	void ClipBoxToBrush(const Ray &ray, Trace &tr, const Side *sides, int numSides);

	// CM_ClipBoxToBrush<true>
	void ClipRayToBrush(const Ray &ray, Trace &tr, const Side *sides, int numSides);

	// IntersectRayWithBoxBrush
	void ClipBoxToBoxBrush(const Ray &ray, Trace &tr, const float mins[3], const float maxs[3]);

	// A negative child is leaf -1 - child.
	struct Node
	{
		const Plane *plane;
		int children[2];
	};

	struct Leaf
	{
		uint16_t firstLeafBrush;
		uint16_t numLeafBrushes;
	};

	struct Bsp
	{
		const Node *nodes;
		const Leaf *leafs;
		const uint16_t *leafBrushes;
		int numBrushes;
	};

	// SetupLeafAndEntityListBox's world brushes: player movement clips them in this order.
	void BuildTraceList(const Bsp &bsp, const float boxMins[3], const float boxMaxs[3], std::vector<uint16_t> &brushes);

	// List boxes: mins in minLo..minHi, maxs in maxLo..maxHi.
	struct BoxRange
	{
		float minLo[3], minHi[3], maxLo[3], maxHi[3];

		bool Holds(const float mins[3], const float maxs[3]) const;
	};

	// Narrows range to boxes whose list visits the leaves boxMins..boxMaxs's does, so in the same order: the box from minLo to maxHi is one.
	// Without boxMins..boxMaxs itself when a node's plane is too close to it to tell.
	void NarrowToSameLeaves(const Bsp &bsp, const float boxMins[3], const float boxMaxs[3], BoxRange &range);

	// SetupMovementBounds. Always the standing hull, even when ducked.
	void MovementListBox(const float origin[3], const float velocity[3], float maxspeed, float frametime, float stepsize, float boxMins[3],
						 float boxMaxs[3]);

	enum class SeamOrder : uint8_t
	{
		LowerFirst,
		UpperFirst,
		LowerMissing,
		UpperMissing,
		BothMissing,
	};

	struct SeamOrderQuery
	{
		float origin[3];
		float along[3];
		float alongMin, alongMax;
		float maxspeed, frametime, stepsize;
		float speedMax; // up to SPEED_MAX
		uint16_t lower, upper;
	};

	struct SeamOrderCell
	{
		float along;
		float speedMin, speedMax;
		SeamOrder order;
	};

	// Every order the movement list can put lower and upper in, over the query's positions and speeds.
	void SeamOrders(const Bsp &bsp, const SeamOrderQuery &query, std::vector<SeamOrderCell> &out);

	struct SeamOrderRanges
	{
		int orders = 0; // 1 << SeamOrder of each seen
		// Least and greatest speed with that order, -1 if never.
		float lowerFirst[2] = {-1.0f, -1.0f}, upperFirst[2] = {-1.0f, -1.0f};
	};

	SeamOrderRanges RangesOf(const std::vector<SeamOrderCell> &cells);
} // namespace collide

#endif
