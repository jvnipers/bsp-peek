#ifndef _INCLUDE_BSPPEEK_BSP_COLLIDEABLE_H_
#define _INCLUDE_BSPPEEK_BSP_COLLIDEABLE_H_

#include <vector>

class CPhysCollide;
class ICollideable;
struct model_t;

// A static prop's or an entity's collision shape.
namespace BSPCollideable
{
	bool Solid(ICollideable *c);
	// False for a SOLID_VPHYSICS model without a .phy: no trace hits it, but the engine searches the disk for the file on each.
	bool Hittable(ICollideable *c);
	// The engine traces a vcollide's first solid only. nullptr without modelinfo, a model or a solid.
	CPhysCollide *FirstSolid(const model_t *m);
	// World-space collision triangles of c (9 floats each) as the engine traces it: nothing for SOLID_NONE;
	// for SOLID_VPHYSICS and SOLID_BSP its vcollide's first solid at the collision scale (nothing without one or the scale's offset);
	// a SOLID_BBOX's unrotated box; else (SOLID_OBB, SOLID_OBB_YAW) its OBB.
	void Mesh(ICollideable *c, std::vector<float> &out);
	// Around Mesh's triangles, without building them. False without any.
	bool Bounds(ICollideable *c, float mins[3], float maxs[3]);
	void Clear();
} // namespace BSPCollideable

#endif
