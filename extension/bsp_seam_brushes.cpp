#include "bsp_seam_brushes.h"
#include "bsp_seam_filter.h"
#include "bsp_data.h"
#include "bsp_util.h"
#include "engine_ifaces.h"

#include "bspflags.h"
#include "const.h"
#include "mathlib/mathlib.h"
#include "engine/ICollideable.h"

#include <cmath>
#include <vector>

namespace BSPSeam
{
	void SolidBrushesInBox(const float mn[3], const float mx[3], std::vector<PlacedBrush> &out)
	{
		out.clear();
		std::vector<int> brushes;
		BSPData::WorldBrushesInBox(mn, mx, MASK_PLAYERSOLID, brushes);
		for (int b : brushes)
		{
			out.push_back({b, Vector(0.0f, 0.0f, 0.0f)});
		}
		if (!EngineIfaces::EngineTrace())
		{
			return;
		}
		auto brushEntities = MovementEntities(Vector(mn[0], mn[1], mn[2]), Vector(mx[0], mx[1], mx[2]),
											  [](IHandleEntity *, ICollideable *c) { return c->GetSolid() == SOLID_BSP; });
		for (ICollideable *c : brushEntities)
		{
			int model = EngineIfaces::BrushModelIndex(c->GetCollisionModel());
			const QAngle &a = c->GetCollisionAngles();
			if (model < 0 || a.x != 0.0f || a.y != 0.0f || a.z != 0.0f)
			{
				continue;
			}
			const Vector &o = c->GetCollisionOrigin();
			for (int b : BSPData::ModelBrushes(model))
			{
				float bmn[3], bmx[3];
				if (!(BSPData::BrushContents(b) & MASK_PLAYERSOLID) || !BSPData::BrushBounds(b, bmn, bmx))
				{
					continue;
				}
				for (int k = 0; k < 3; ++k)
				{
					bmn[k] += o[k];
					bmx[k] += o[k];
				}
				if (BSPUtil::BoxesOverlap(bmn, bmx, mn, mx))
				{
					out.push_back({b, o});
				}
			}
		}
	}

	namespace
	{
		// A box whose XY holds the sample and whose top (bottom) is at seamZ, within kSeamSlack, is the lower (upper) one, the first of each.
		// True once both are found.
		bool SeamPairMatch(const float mn[3], const float mx[3], const float samplePos[3], float seamZ, int i, int &outLower, int &outUpper)
		{
			if (samplePos[0] < mn[0] - kSeamSlack || samplePos[0] > mx[0] + kSeamSlack || samplePos[1] < mn[1] - kSeamSlack
				|| samplePos[1] > mx[1] + kSeamSlack)
			{
				return false;
			}
			float top = std::fabs(mx[2] - seamZ), bottom = std::fabs(mn[2] - seamZ);
			bool lower = top < kSeamSlack, upper = bottom < kSeamSlack;
			if (lower && upper)
			{
				// A thin brush: its nearer end only, or it would pair with itself.
				lower = top <= bottom;
				upper = !lower;
			}
			if (lower && outLower < 0)
			{
				outLower = i;
			}
			if (upper && outUpper < 0)
			{
				outUpper = i;
			}
			return outLower >= 0 && outUpper >= 0;
		}

		// The world's player-solid brushes that can match, in brush order: a box a little wider than the match, which rounds differently.
		void SeamPairBrushes(const float samplePos[3], float seamZ, std::vector<int> &out)
		{
			const float pad = 2.0f * kSeamSlack;
			const float mn[3] = {samplePos[0] - pad, samplePos[1] - pad, seamZ - pad}, mx[3] = {samplePos[0] + pad, samplePos[1] + pad, seamZ + pad};
			BSPData::WorldBrushesInBox(mn, mx, MASK_PLAYERSOLID, out);
		}
	} // namespace

	bool FindBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper)
	{
		outLower = outUpper = -1;
		std::vector<int> brushes;
		SeamPairBrushes(samplePos, seamZ, brushes);
		for (int b : brushes)
		{
			float mn[3], mx[3];
			if (BSPData::BrushBounds(b, mn, mx) && SeamPairMatch(mn, mx, samplePos, seamZ, b, outLower, outUpper))
			{
				return true;
			}
		}
		return false;
	}

	bool FindBoxBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper)
	{
		outLower = outUpper = -1;
		std::vector<int> brushes;
		SeamPairBrushes(samplePos, seamZ, brushes);
		for (int b : brushes)
		{
			int box = BSPData::BoxIndexForBrush(b);
			float mn[3], mx[3];
			if (box >= 0 && BSPData::BoxBrushBounds(box, mn, mx) && SeamPairMatch(mn, mx, samplePos, seamZ, box, outLower, outUpper))
			{
				return true;
			}
		}
		return false;
	}

	bool LeafBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper, int &outLeaf, int &outLowerPos, int &outUpperPos)
	{
		outLeaf = outLowerPos = outUpperPos = -1;
		if (!FindBrushPairAtSeam(samplePos, seamZ, outLower, outUpper))
		{
			return false;
		}
		// The leaf just below the seam, inside the lower brush.
		float leafSample[3] = {samplePos[0], samplePos[1], seamZ - 0.5f};
		outLeaf = BSPData::LeafAtPoint(leafSample);
		const uint16_t *brushes = nullptr;
		int n = BSPData::LeafBrushes(outLeaf, brushes);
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
		return outLowerPos >= 0 && outUpperPos >= 0 && outLowerPos < outUpperPos;
	}
} // namespace BSPSeam
