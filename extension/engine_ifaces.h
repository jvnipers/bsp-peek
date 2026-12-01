#ifndef _INCLUDE_BSPPEEK_ENGINE_IFACES_H_
#define _INCLUDE_BSPPEEK_ENGINE_IFACES_H_

#include "smsdk_ext.h"

class ICollideable;
class IEngineTrace;
class IPhysicsCollision;
class IPhysicsSurfaceProps;
class IStaticPropMgrServer;
class IVModelInfo;
struct model_t;

// The server module's engine interfaces (gamedata addresses), and calls hl2sdk-csgo's headers misplace.
namespace EngineIfaces
{
	// False (err filled) without the gamedata vtable offsets; an unresolved address leaves its getter null.
	bool Init(IGameConfig *gc, char *err, size_t errLen);
	void Shutdown();

	IVModelInfo *ModelInfo();
	IPhysicsCollision *PhysCollision();
	IEngineTrace *EngineTrace();
	IStaticPropMgrServer *StaticPropMgr();
	// vphysics' live singleton, resolved on first use if vphysics wasn't mapped at Init.
	IPhysicsSurfaceProps *SurfaceProps();

	// An interface from an already loaded module's CreateInterface ("vphysics", "datacache"), else null.
	void *ModuleInterface(const char *module, const char *name);

	// IVModelInfo::FindOrLoadModel (gamedata Offsets).
	const model_t *FindOrLoadModel(const char *name);
	// ICollideable::GetCollisionScale (gamedata Offsets).
	float CollisionScale(ICollideable *c);
	// N of a brush model ("*N", cmodel N), -1 for another model, none or without modelinfo.
	int BrushModelIndex(const model_t *m);
} // namespace EngineIfaces

#endif
