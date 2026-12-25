#ifndef _INCLUDE_BSPPEEK_ENGINE_IFACES_H_
#define _INCLUDE_BSPPEEK_ENGINE_IFACES_H_

#include <cstddef>
#include <cstdint>

namespace SourceMod
{
	class IGameConfig;
}

namespace SourceMM
{
	class ISmmAPI;
}

class ICollideable;
class IEngineTrace;
class IHandleEntity;
class IMDLCache;
class IPhysicsCollision;
class IPhysicsSurfaceProps;
class IStaticPropMgrServer;
class IVModelInfo;
struct model_t;

// The engine's interfaces and calls hl2sdk-csgo's headers misplace.
namespace EngineIfaces
{
	// The interfaces from the engine and physics factories, and datacache's. False with err listing the missing ones.
	bool InitFactories(SourceMM::ISmmAPI *ismm, char *err, size_t errLen);
	// The gamedata parts (vtable offsets, the game server's hibernation flag), each on its own. False with err listing the missing ones.
	bool Init(SourceMod::IGameConfig *gc, char *err, size_t errLen);
	void Shutdown();

	IVModelInfo *ModelInfo();
	IPhysicsCollision *PhysCollision();
	IEngineTrace *EngineTrace();
	IStaticPropMgrServer *StaticPropMgr();
	IPhysicsSurfaceProps *SurfaceProps();
	// datacache's model cache, null if not loaded.
	IMDLCache *MdlCache();
	// CBaseServer::m_bHibernating of the game server, false without gamedata "sv" and "sv_hibernating".
	bool Hibernating();

	// IVModelInfo::FindOrLoadModel (gamedata Offsets), nullptr without modelinfo or the offset.
	const model_t *FindOrLoadModel(const char *name);
	// ICollideable::GetCollisionScale (gamedata Offsets), NaN without the offset.
	float CollisionScale(ICollideable *c);
	bool IsStaticProp(IHandleEntity *ent);
	// N of a brush model ("*N", cmodel N), -1 for another model, none or without modelinfo.
	int BrushModelIndex(const model_t *m);

	// An entity's reference that goes stale when it's removed (SourceMod's), and its collideable while it lives.
	int32_t EntityRef(IHandleEntity *ent);
	ICollideable *RefCollideable(int32_t ref);
} // namespace EngineIfaces

#endif
