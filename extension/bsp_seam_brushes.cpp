#include "bsp_seam.h"
#include "bsp_seam_brushes.h"
#include "bsp_seam_move.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_props.h"
#include "bsp_util.h"
#include "engine_ifaces.h"

#include "bspflags.h"
#include "const.h"
#include "mathlib/mathlib.h"
#include "engine/ICollideable.h"
#include "engine/IEngineTrace.h"
#include "engine/IStaticPropMgr.h"
#include "gametrace.h"
#include "tier1/utlvector.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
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

	namespace
	{
		// Heights where c's collision changes inside the box mn..mx: its bounds (a vcollide's box stands 0.25 off its surface),
		// its collision mesh's corners, and a brush entity's brushes' tops and bottoms at its origin.
		void AddBounds(ICollideable *c, const float mn[3], const float mx[3], std::vector<float> &zs)
		{
			// World-space boxes of model-space ones: a turned entity's box turns with it.
			const matrix3x4_t &xf = c->CollisionToWorldTransform();
			Vector lo, hi;
			TransformAABB(xf, c->OBBMins(), c->OBBMaxs(), lo, hi);
			zs.insert(zs.end(), {hi.z, hi.z - 0.25f, lo.z, lo.z + 0.25f});
			int model = EngineIfaces::BrushModelIndex(c->GetCollisionModel());
			if (c->GetSolid() == SOLID_BSP && model >= 0)
			{
				for (int b : BSPData::ModelBrushes(model))
				{
					float bmn[3], bmx[3];
					if (!BSPData::BrushBounds(b, bmn, bmx) || !(BSPData::BrushContents(b) & MASK_PLAYERSOLID))
					{
						continue;
					}
					TransformAABB(xf, Vector(bmn[0], bmn[1], bmn[2]), Vector(bmx[0], bmx[1], bmx[2]), lo, hi);
					if (lo.x <= mx[0] && hi.x >= mn[0] && lo.y <= mx[1] && hi.y >= mn[1])
					{
						zs.insert(zs.end(), {lo.z, hi.z});
					}
				}
				return;
			}
			std::vector<float> mesh;
			BSPProps::CollisionMesh(c, mesh);
			// Corners of triangles reaching over the box.
			for (size_t t = 0; t + 8 < mesh.size(); t += 9)
			{
				const float *v = &mesh[t];
				if ((std::max)({v[0], v[3], v[6]}) < mn[0] || (std::min)({v[0], v[3], v[6]}) > mx[0] || (std::max)({v[1], v[4], v[7]}) < mn[1]
					|| (std::min)({v[1], v[4], v[7]}) > mx[1])
				{
					continue;
				}
				zs.insert(zs.end(), {v[2], v[5], v[8]});
			}
		}
	} // namespace

	void Candidates(const float wallPos[3], const float normal[3], float zMin, float zMax, std::vector<float> &out)
	{
		// Past the map the 1-unit scan below runs for ever (z + 1 == z from 2^24).
		zMin = (std::max)(zMin, -32768.0f);
		zMax = (std::min)(zMax, 32768.0f);
		std::vector<float> zs;
		float along[2] = {-normal[1], normal[0]};
		float mn[3] = {wallPos[0] - 24.0f, wallPos[1] - 24.0f, zMin};
		float mx[3] = {wallPos[0] + 24.0f, wallPos[1] + 24.0f, zMax};
		if (BSPData::Ready())
		{
			std::vector<PlacedBrush> brushes;
			SolidBrushesInBox(mn, mx, brushes);
			std::vector<float> v;
			for (const PlacedBrush &pb : brushes)
			{
				int b = pb.brush;
				const Vector &o = pb.origin;
				for (float off : {0.0f, -8.0f, 8.0f, -15.0f, 15.0f})
				{
					float top, bottom;
					float x = wallPos[0] - normal[0] * 0.25f + along[0] * off;
					float y = wallPos[1] - normal[1] * 0.25f + along[1] * off;
					if (BSPData::BrushColumnSpan(b, x - o.x, y - o.y, kSeamSlack, bottom, top))
					{
						zs.push_back(top + o.z);
						zs.push_back(bottom + o.z);
					}
				}
				// A box brush has no sides: its corners are its bounds'.
				float bmn[3], bmx[3];
				if (BSPData::IsBoxBrush(b) && BSPData::BrushBounds(b, bmn, bmx))
				{
					for (int c = 0; c < 4; ++c)
					{
						float x = ((c & 1) ? bmx[0] : bmn[0]) + o.x, y = ((c & 2) ? bmx[1] : bmn[1]) + o.y;
						if (x >= mn[0] && x <= mx[0] && y >= mn[1] && y <= mx[1])
						{
							zs.push_back(bmn[2] + o.z);
							zs.push_back(bmx[2] + o.z);
							break;
						}
					}
				}
				for (int s = 0, sides = BSPData::BrushSideCount(b); s < sides; ++s)
				{
					float n[3], d;
					if (BSPData::BrushSideBevel(b, s) || !BSPData::BrushSidePlane(b, s, n, d))
					{
						continue;
					}
					int nv = BSPData::BrushSideWinding(b, s, v);
					for (int i = 0; i < nv; ++i)
					{
						for (int k = 0; k < 3; ++k)
						{
							v[3 * i + k] += o[k];
						}
					}
					// Its corners in the box: a thin or sloped brush's edges the column misses.
					for (int i = 0; i < nv; ++i)
					{
						if (v[3 * i] >= mn[0] && v[3 * i] <= mx[0] && v[3 * i + 1] >= mn[1] && v[3 * i + 1] <= mx[1])
						{
							zs.push_back(v[3 * i + 2]);
						}
					}
					// The top of a face leaning back the way the wall faces: where the wall rises from a ramp, outside the column.
					if (n[2] <= 0.001f || n[2] >= kFloorZ || n[0] * normal[0] + n[1] * normal[1] < 0.999f * std::sqrt(n[0] * n[0] + n[1] * n[1]))
					{
						continue;
					}
					float zTop = -FLT_MAX;
					for (int i = 0; i < nv; ++i)
					{
						zTop = (std::max)(zTop, v[3 * i + 2]);
					}
					if (nv >= 3)
					{
						zs.push_back(zTop);
					}
				}
			}
		}
		BSPDisp::VertexZsInBox(mn, mx, zs);

		if (EngineIfaces::EngineTrace())
		{
			Vector boxMin(mn[0], mn[1], mn[2]), boxMax(mx[0], mx[1], mx[2]);
			if (EngineIfaces::StaticPropMgr())
			{
				CUtlVector<ICollideable *> props;
				EngineIfaces::StaticPropMgr()->GetAllStaticPropsInAABB(boxMin, boxMax, &props);
				for (int i = 0; i < props.Count(); ++i)
				{
					if (props[i])
					{
						AddBounds(props[i], mn, mx, zs);
					}
				}
			}
			for (ICollideable *c : MovementEntities(boxMin, boxMax, [](IHandleEntity *, ICollideable *) { return true; }))
			{
				AddBounds(c, mn, mx, zs);
			}

			MovementFilter filter;
			Vector from(wallPos[0] + normal[0] * 2.0f, wallPos[1] + normal[1] * 2.0f, 0.0f);
			Vector to(wallPos[0] - normal[0] * 2.0f, wallPos[1] - normal[1] * 2.0f, 0.0f);

			struct Sample
			{
				bool hit;
				const void *ent;
				const char *surface;
				float depth;
			};

			auto probe = [&](float z)
			{
				from.z = to.z = z;
				Ray_t ray;
				ray.Init(from, to);
				CGameTrace tr;
				tr.fraction = 1.0f;
				EngineIfaces::EngineTrace()->TraceRay(ray, MASK_PLAYERSOLID, &filter, &tr);
				return Sample {tr.fraction < 1.0f, tr.m_pEnt, tr.surface.name, tr.endpos.x * normal[0] + tr.endpos.y * normal[1]};
			};
			auto same = [](const Sample &a, const Sample &b)
			{
				return a.hit == b.hit && a.ent == b.ent && (a.surface == b.surface || (a.surface && b.surface && !std::strcmp(a.surface, b.surface)))
					   && std::fabs(a.depth - b.depth) < 0.01f;
			};
			Sample last = probe(zMin);
			for (float z = zMin + 1.0f; z <= zMax; z += 1.0f)
			{
				Sample now = probe(z);
				if (!same(last, now))
				{
					float lo = z - 1.0f, hi = z;
					Sample low = last;
					// Down to neighbouring floats: the scan tests the height as found.
					for (int i = 0; i < 40; ++i)
					{
						float mid = (lo + hi) * 0.5f;
						if (mid <= lo || mid >= hi)
						{
							break;
						}
						if (same(low, probe(mid)))
						{
							lo = mid;
						}
						else
						{
							hi = mid;
						}
					}
					zs.push_back(hi);
				}
				last = now;
			}
		}

		std::sort(zs.begin(), zs.end());
		out.clear();
		for (float z : zs)
		{
			if (z < zMin || z > zMax || (!out.empty() && z - out.back() < 0.01f))
			{
				continue;
			}
			out.push_back(z);
		}
	}
} // namespace BSPSeam
