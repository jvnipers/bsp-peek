#include "bsp_seam_brushes.h"
#include "bsp_seam_move.h"
#include "bsp_brush_geom.h"
#include "bsp_collideable.h"
#include "bsp_data.h"
#include "bsp_disp.h"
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
		// How far off a brush's footprint and its top or bottom a seam point still belongs to it.
		constexpr float kSeamSlack = 0.1f;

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
			BSPCollideable::Mesh(c, mesh);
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

		void AddBrushHeights(const PlacedBrush &pb, const float wallPos[3], const float normal[3], const float mn[3], const float mx[3],
							 std::vector<float> &zs)
		{
			const Vector &o = pb.origin;
			const float along[2] = {-normal[1], normal[0]};
			for (float off : {0.0f, -8.0f, 8.0f, -15.0f, 15.0f})
			{
				float top, bottom;
				float x = wallPos[0] - normal[0] * 0.25f + along[0] * off;
				float y = wallPos[1] - normal[1] * 0.25f + along[1] * off;
				if (BSPGeom::BrushColumnSpan(pb.brush, x - o.x, y - o.y, kSeamSlack, bottom, top))
				{
					zs.insert(zs.end(), {top + o.z, bottom + o.z});
				}
			}
			std::vector<BSPGeom::Face> faces;
			BSPGeom::BrushFaces(pb.brush, faces);
			for (const BSPGeom::Face &f : faces)
			{
				float zTop = -FLT_MAX;
				for (size_t i = 0; i + 2 < f.verts.size(); i += 3)
				{
					float x = f.verts[i] + o.x, y = f.verts[i + 1] + o.y, z = f.verts[i + 2] + o.z;
					zTop = (std::max)(zTop, z);
					// A thin or sloped brush's edges the column misses.
					if (x >= mn[0] && x <= mx[0] && y >= mn[1] && y <= mx[1])
					{
						zs.push_back(z);
					}
				}
				// Where the wall rises from a ramp, outside the column.
				const float *n = f.normal;
				if (f.verts.size() >= 9 && n[2] > 0.001f && n[2] < kFloorZ
					&& n[0] * normal[0] + n[1] * normal[1] >= 0.999f * std::sqrt(n[0] * n[0] + n[1] * n[1]))
				{
					zs.push_back(zTop);
				}
			}
		}

		struct WallSample
		{
			bool hit;
			const void *ent;
			const char *surface;
			float depth;

			bool operator==(const WallSample &o) const
			{
				return hit == o.hit && ent == o.ent && (surface == o.surface || (surface && o.surface && !std::strcmp(surface, o.surface)))
					   && std::fabs(depth - o.depth) < 0.01f;
			}
		};

		// Heights where a ray into the wall meets something else.
		void AddRayHeights(const float wallPos[3], const float normal[3], float zMin, float zMax, std::vector<float> &zs)
		{
			auto probe = [&](float z)
			{
				MovementFilter filter;
				Ray_t ray;
				ray.Init(Vector(wallPos[0] + normal[0] * 2.0f, wallPos[1] + normal[1] * 2.0f, z),
						 Vector(wallPos[0] - normal[0] * 2.0f, wallPos[1] - normal[1] * 2.0f, z));
				CGameTrace tr;
				tr.fraction = 1.0f;
				EngineIfaces::EngineTrace()->TraceRay(ray, MASK_PLAYERSOLID, &filter, &tr);
				return WallSample {tr.fraction < 1.0f, tr.m_pEnt, tr.surface.name, tr.endpos.x * normal[0] + tr.endpos.y * normal[1]};
			};
			WallSample last = probe(zMin);
			for (float z = zMin + 1.0f; z <= zMax; z += 1.0f)
			{
				WallSample now = probe(z);
				if (!(last == now))
				{
					float lo = z - 1.0f, hi = z;
					// Down to neighbouring floats: the scan tests the height as found.
					for (int i = 0; i < 40; ++i)
					{
						float mid = (lo + hi) * 0.5f;
						if (mid <= lo || mid >= hi)
						{
							break;
						}
						(last == probe(mid) ? lo : hi) = mid;
					}
					zs.push_back(hi);
				}
				last = now;
			}
		}
	} // namespace

	void Candidates(const float wallPos[3], const float normal[3], float zMin, float zMax, std::vector<float> &out)
	{
		// Past the map the 1-unit scan runs for ever (z + 1 == z from 2^24).
		zMin = (std::max)(zMin, -32768.0f);
		zMax = (std::min)(zMax, 32768.0f);
		std::vector<float> zs;
		const float mn[3] = {wallPos[0] - 24.0f, wallPos[1] - 24.0f, zMin};
		const float mx[3] = {wallPos[0] + 24.0f, wallPos[1] + 24.0f, zMax};
		if (BSPData::Ready())
		{
			std::vector<PlacedBrush> brushes;
			SolidBrushesInBox(mn, mx, brushes);
			for (const PlacedBrush &pb : brushes)
			{
				AddBrushHeights(pb, wallPos, normal, mn, mx, zs);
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
					if (props[i] && BSPCollideable::Solid(props[i]))
					{
						AddBounds(props[i], mn, mx, zs);
					}
				}
			}
			for (ICollideable *c : MovementEntities(boxMin, boxMax, [](IHandleEntity *, ICollideable *) { return true; }))
			{
				AddBounds(c, mn, mx, zs);
			}
			AddRayHeights(wallPos, normal, zMin, zMax, zs);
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
