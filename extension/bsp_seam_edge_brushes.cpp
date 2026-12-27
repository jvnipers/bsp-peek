#include "bsp_seam_edge_builder.h"
#include "bsp_brush_geom.h"
#include "bsp_data.h"
#include "engine_ifaces.h"
#include "sm_host.h"

#include "bspflags.h"
#include "const.h"
#include "engine/ICollideable.h"
#include "engine/IEngineTrace.h"
#include "gametrace.h"
#include "iservernetworkable.h"
#include "iserverunknown.h"

#include <cstring>

namespace BSPSeam
{
	// Horizontal edges of brush b's wall faces, moved by xf (a brush entity's collision transform) when given.
	void EdgeBuilder::AddBrush(int b, const matrix3x4_t *xf)
	{
		std::vector<BSPGeom::Face> faces;
		BSPGeom::BrushFaces(b, faces);
		for (const BSPGeom::Face &f : faces)
		{
			if (f.verts.size() < 9)
			{
				continue;
			}
			Vector n(f.normal[0], f.normal[1], f.normal[2]);
			std::vector<Vector> w;
			for (size_t i = 0; i + 2 < f.verts.size(); i += 3)
			{
				w.emplace_back(f.verts[i], f.verts[i + 1], f.verts[i + 2]);
			}
			if (xf)
			{
				Vector t;
				for (Vector &q : w)
				{
					VectorTransform(q, *xf, t);
					q = t;
				}
				VectorRotate(Vector(n), *xf, n);
			}
			float len = std::sqrt(n.x * n.x + n.y * n.y);
			// A ramp: only its top edge, where a wall rising from it gives a pixelwalk.
			bool ramp = IsRamp(n.z);
			if ((!IsWall(n.z) && !ramp) || len < 0.5f)
			{
				continue;
			}
			float zMin = w[0].z, zMax = w[0].z;
			for (const Vector &q : w)
			{
				zMin = (std::min)(zMin, q.z);
				zMax = (std::max)(zMax, q.z);
			}
			if (zMax - zMin < 0.01f)
			{
				continue;
			}
			const float fn[2] = {n.x / len, n.y / len};
			if (!ramp)
			{
				float d = FaceDist(fn, n.z / len, w[0].x, w[0].y, w[0].z);
				m_wallFaces[FaceKey(fn, d)].push_back({zMin, zMax, {fn[0], fn[1]}, d, w});
			}
			for (size_t i = 0; i < w.size(); ++i)
			{
				Vector a = w[i], c = w[(i + 1) % w.size()];
				bool top = std::fabs(a.z - zMax) < 0.01f && std::fabs(c.z - zMax) < 0.01f;
				bool bottom = std::fabs(a.z - zMin) < 0.01f && std::fabs(c.z - zMin) < 0.01f;
				if (!top && (ramp || !bottom))
				{
					continue;
				}
				const float ea[2] = {a.x, a.y}, ec[2] = {c.x, c.y};
				AddEdge(ea, ec, top ? zMax : zMin, fn, n.z / len, (top ? EK_TOP : 0u) | (ramp ? EK_RAMP : 0u));
			}
		}
	}

	namespace
	{
		// vbsp builds a vphysics brush entity's vcollide with a side moved in 0.5u where it borders open space and the brush is 1.5u or
		// more thick along its normal (SDK 2013 ivp.cpp).
		// What borders open space isn't in the BSP: find where movement meets e, with box traces against that entity alone (rays meet the brush).
		void SettleEdge(IEngineTrace *et, IHandleEntity *ent, WallEdge &e)
		{
			const float h = 0.0625f;
			const Vector half(h, h, h), fn(e.fn[0], e.fn[1], 0.0f);
			// 0.5u in, or anything else (the brush's own face, other brushes of the entity): left as the brush has it.
			auto in = [](float depth) { return std::fabs(depth - 0.5f) < 0.05f ? 0.5f : 0.0f; };
			Vector mid((e.a[0] + e.c[0]) * 0.5f, (e.a[1] + e.c[1]) * 0.5f, e.Is(EK_TOP) ? e.z - 0.75f : e.z + 0.75f);
			Ray_t ray;
			CGameTrace tr;
			ray.Init(mid + fn * 2.0f, mid - fn * 2.0f, -half, half);
			BSPTrace::ClearTrace(tr);
			et->ClipRayToEntity(ray, MASK_PLAYERSOLID, ent, &tr);
			if (tr.fraction < 1.0f && !tr.startsolid)
			{
				// A box stops DIST_EPSILON off a face. A side moves 0.5u along its own normal: across, by k on a leaning face.
				float k = std::sqrt(1.0f + e.lean * e.lean), brush = -e.lean * (mid.z - e.z);
				float hit = (tr.endpos - mid).Dot(fn) - h * (std::fabs(fn.x) + std::fabs(fn.y)) - collide::DIST_EPSILON;
				float side = in((brush - hit) / k) * k;
				for (float *q : {e.a, e.c})
				{
					q[0] -= fn.x * side;
					q[1] -= fn.y * side;
				}
			}
			Vector q = mid - fn * 0.75f;
			float sign = e.Is(EK_TOP) ? 1.0f : -1.0f;
			ray.Init(Vector(q.x, q.y, e.z + sign), Vector(q.x, q.y, e.z - sign), -half, half);
			BSPTrace::ClearTrace(tr);
			et->ClipRayToEntity(ray, MASK_PLAYERSOLID, ent, &tr);
			if (tr.fraction < 1.0f && !tr.startsolid)
			{
				float dz = in(sign * (e.z - (tr.endpos.z - sign * (h + collide::DIST_EPSILON))));
				e.z -= sign * dz;
				e.shrunk = dz > 0.0f;
				// A leaning face is lean * dz across at the new height.
				for (float *v : {e.a, e.c})
				{
					v[0] += fn.x * e.lean * sign * dz;
					v[1] += fn.y * e.lean * sign * dz;
				}
			}
		}
	} // namespace

	std::vector<int32_t> SolidEntities(std::initializer_list<const char *> classes)
	{
		std::vector<int32_t> refs;
		float mn[3], mx[3];
		if (!BSPData::CModelBounds(0, mn, mx))
		{
			return refs;
		}
		auto ents =
			MovementEntities(Vector(mn[0], mn[1], mn[2]), Vector(mx[0], mx[1], mx[2]),
							 [classes](IHandleEntity *ent, ICollideable *)
							 {
								 IServerNetworkable *net = static_cast<IServerUnknown *>(ent)->GetNetworkable();
								 const char *cls = net ? net->GetClassName() : nullptr;
								 return cls && std::any_of(classes.begin(), classes.end(), [cls](const char *c) { return !std::strcmp(cls, c); });
							 });
		for (ICollideable *c : ents)
		{
			refs.push_back(SMHost::EntityRef(c->GetEntityHandle()));
		}
		return refs;
	}

	std::vector<int32_t> BrushEntities()
	{
		return SolidEntities({"func_brush", "func_wall", "func_wall_toggle", "func_conveyor", "func_button", "func_rot_button", "func_breakable",
							  "func_door", "func_door_rotating", "func_movelinear"});
	}

	void EdgeBuilder::StartEntity(ICollideable *c)
	{
		if (c->GetSolid() != SOLID_BSP && c->GetSolid() != SOLID_VPHYSICS)
		{
			return;
		}
		int model = EngineIfaces::BrushModelIndex(c->GetCollisionModel());
		if (model < 0)
		{
			return;
		}
		m_brushes = BSPData::ModelBrushes(model);
		// Taken from the back.
		std::reverse(m_brushes.begin(), m_brushes.end());
		m_edge = m_edges.size();
	}

	// Some of the last entity's brushes, or of its edges to settle; false when it's done.
	bool EdgeBuilder::EntityPart()
	{
		if (m_brushes.empty() && m_edge >= m_last)
		{
			return false;
		}
		ICollideable *c = SMHost::RefCollideable(m_ents[m_next - 1]);
		if (!c)
		{
			m_brushes.clear();
			m_last = 0;
			return false;
		}
		if (!m_brushes.empty())
		{
			matrix3x4_t xf;
			AngleMatrix(c->GetCollisionAngles(), c->GetCollisionOrigin(), xf);
			for (int n = 0; n < kPart && !m_brushes.empty(); ++n, m_brushes.pop_back())
			{
				if (BSPData::BrushContents(m_brushes.back()) & MASK_PLAYERSOLID)
				{
					AddBrush(m_brushes.back(), &xf);
				}
			}
			m_last = c->GetSolid() == SOLID_VPHYSICS ? m_edges.size() : 0;
			return true;
		}
		for (int n = 0; n < kPart && m_edge < m_last; ++n, ++m_edge)
		{
			SettleEdge(m_et, c->GetEntityHandle(), m_edges[m_edge]);
		}
		return true;
	}
} // namespace BSPSeam
