#include "bsp_collideable.h"
#include "engine_ifaces.h"

#include "const.h"
#include "mathlib/mathlib.h"
#include "engine/ICollideable.h"
#include "engine/ivmodelinfo.h"
#include "vcollide.h"
#include "vphysics_interface.h"

#include <cmath>
#include <unordered_map>
#include <vector>

namespace BSPCollideable
{
	bool Solid(ICollideable *c)
	{
		return c->GetSolid() != SOLID_NONE && !(c->GetSolidFlags() & FSOLID_NOT_SOLID);
	}

	CPhysCollide *FirstSolid(const model_t *m)
	{
		IVModelInfo *modelinfo = EngineIfaces::ModelInfo();
		vcollide_t *vc = m && modelinfo ? modelinfo->GetVCollide(m) : nullptr;
		return vc && vc->solidCount > 0 && vc->solids ? vc->solids[0] : nullptr;
	}

	namespace
	{
		std::unordered_map<const model_t *, bool> g_hittable;

		// nullptr without the scale's offset too: a scaled shape would be wrong.
		CPhysCollide *ScaledSolid(ICollideable *c, float &scale)
		{
			CPhysCollide *solid = EngineIfaces::PhysCollision() ? FirstSolid(c->GetCollisionModel()) : nullptr;
			scale = solid ? EngineIfaces::CollisionScale(c) : NAN;
			// A scale of 0 or less means unscaled.
			scale = scale <= 0.0f ? 1.0f : scale;
			return std::isnan(scale) ? nullptr : solid;
		}

		// Corner i has bit 0 = max x, bit 1 = max y, bit 2 = max z.
		void BoxCorners(ICollideable *c, Vector w[8])
		{
			const Vector &mn = c->OBBMins(), &mx = c->OBBMaxs();
			for (int i = 0; i < 8; ++i)
			{
				Vector l((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z);
				if (c->GetSolid() == SOLID_BBOX)
				{
					// An axis-aligned box at the origin, whatever the angles.
					w[i] = c->GetCollisionOrigin() + l;
				}
				else
				{
					VectorTransform(l, c->CollisionToWorldTransform(), w[i]);
				}
			}
		}

		void AppendTri(std::vector<float> &out, const Vector &a, const Vector &b, const Vector &c)
		{
			out.insert(out.end(), {a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z});
		}
	} // namespace

	bool Hittable(ICollideable *c)
	{
		const model_t *m = c->GetCollisionModel();
		if (!m || c->GetSolid() != SOLID_VPHYSICS || (c->GetSolidFlags() & (FSOLID_CUSTOMRAYTEST | FSOLID_CUSTOMBOXTEST)))
		{
			return true;
		}
		auto [it, added] = g_hittable.try_emplace(m);
		if (added)
		{
			// A brush model is traced as brushes then.
			it->second = EngineIfaces::BrushModelIndex(m) >= 0 || FirstSolid(m);
		}
		return it->second;
	}

	void Clear()
	{
		g_hittable.clear();
	}

	void Mesh(ICollideable *c, std::vector<float> &mesh)
	{
		mesh.clear();
		SolidType_t solid = c->GetSolid();
		if (solid == SOLID_NONE)
		{
			return; // nothing collides with it
		}
		if (solid == SOLID_VPHYSICS || solid == SOLID_BSP)
		{
			float scale;
			if (CPhysCollide *solidModel = ScaledSolid(c, scale))
			{
				const matrix3x4_t &xform = c->CollisionToWorldTransform();
				Vector *verts = nullptr;
				int n = EngineIfaces::PhysCollision()->CreateDebugMesh(solidModel, &verts);
				for (int i = 0; verts && i + 2 < n; i += 3)
				{
					Vector a, b, cc;
					VectorTransform(verts[i] * scale, xform, a);
					VectorTransform(verts[i + 1] * scale, xform, b);
					VectorTransform(verts[i + 2] * scale, xform, cc);
					AppendTri(mesh, a, b, cc);
				}
				if (verts)
				{
					EngineIfaces::PhysCollision()->DestroyDebugMesh(n, verts);
				}
			}
			return;
		}
		// SOLID_OBB and SOLID_OBB_YAW too, whatever model they have.
		Vector w[8];
		BoxCorners(c, w);
		// Wound outward.
		static const int f[12][3] = {{0, 3, 1}, {0, 2, 3}, {4, 5, 7}, {4, 7, 6}, {0, 1, 5}, {0, 5, 4},
									 {1, 3, 7}, {1, 7, 5}, {3, 2, 6}, {3, 6, 7}, {2, 0, 4}, {2, 4, 6}};
		for (int i = 0; i < 12; ++i)
		{
			AppendTri(mesh, w[f[i][0]], w[f[i][1]], w[f[i][2]]);
		}
	}

	bool Bounds(ICollideable *c, float mins[3], float maxs[3])
	{
		SolidType_t solid = c->GetSolid();
		if (solid == SOLID_NONE)
		{
			return false;
		}
		Vector lo, hi;
		if (solid == SOLID_VPHYSICS || solid == SOLID_BSP)
		{
			float scale;
			CPhysCollide *solidModel = ScaledSolid(c, scale);
			if (!solidModel)
			{
				return false;
			}
			EngineIfaces::PhysCollision()->CollideGetAABB(&lo, &hi, solidModel, vec3_origin, vec3_angle);
			TransformAABB(c->CollisionToWorldTransform(), lo * scale, hi * scale, lo, hi);
		}
		else
		{
			Vector w[8];
			BoxCorners(c, w);
			ClearBounds(lo, hi);
			for (const Vector &p : w)
			{
				AddPointToBounds(p, lo, hi);
			}
		}
		for (int k = 0; k < 3; ++k)
		{
			mins[k] = lo[k];
			maxs[k] = hi[k];
		}
		return true;
	}
} // namespace BSPCollideable
