#include "bsp_seam_heights.h"
#include "bsp_seam_brushes.h"
#include "bsp_seam_move.h"
#include "bsp_brush_geom.h"
#include "bsp_collideable.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "engine_ifaces.h"

#include "bspflags.h"
#include "const.h"
#include "mathlib/mathlib.h"
#include "engine/ICollideable.h"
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
			Vector normal, end;

			bool operator==(const WallSample &o) const
			{
				return hit == o.hit && ent == o.ent && (surface == o.surface || (surface && o.surface && !std::strcmp(surface, o.surface)))
					   && normal.DistToSqr(o.normal) < 1e-4f && std::fabs(DotProduct(normal, o.end - end)) < 0.01f;
			}
		};

		// Heights where a ray into the wall meets something else.
		void AddRayHeights(const float wallPos[3], const float normal[3], float zMin, float zMax, std::vector<float> &zs)
		{
			auto probe = [&](float z)
			{
				Ray_t ray;
				ray.Init(Vector(wallPos[0] + normal[0] * 2.0f, wallPos[1] + normal[1] * 2.0f, z),
						 Vector(wallPos[0] - normal[0] * 2.0f, wallPos[1] - normal[1] * 2.0f, z));
				CGameTrace tr;
				TraceMovement(ray, tr);
				// A ray starting solid can carry the plane of a brush it met before.
				const bool face = tr.fraction > 0.0f && tr.fraction < 1.0f;
				return WallSample {tr.fraction < 1.0f, tr.m_pEnt, tr.surface.name, face ? tr.plane.normal : vec3_origin, tr.endpos};
			};
			WallSample last = probe(zMin);
			for (float from = zMin, z; from < zMax; from = z)
			{
				z = (std::min)(from + 1.0f, zMax);
				WallSample now = probe(z);
				if (!(last == now))
				{
					float lo = from, hi = z;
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
