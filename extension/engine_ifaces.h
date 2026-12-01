#ifndef _INCLUDE_BSPPEEK_ENGINE_IFACES_H_
#define _INCLUDE_BSPPEEK_ENGINE_IFACES_H_

#include <cstddef>
#include <cstdint>

// Not smsdk_ext.h: bsp_lumps.cpp includes this, and through Metamod that header reaches the SDK's bspfile.h,
// whose global LUMP_* clash with BSPFile's.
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

// The engine's interfaces, calls hl2sdk-csgo's headers misplace, and what the other layers need of SourceMod.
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
	// The game dir's steam.inf: "ServerVersion=N PatchVersion=X ProductName=Y" into buf (snprintf's return), serverVersion N (0 unreadable).
	int EngineBuild(char *buf, int maxlen, int &serverVersion);
	// N of a brush model ("*N", cmodel N), -1 for another model, none or without modelinfo.
	int BrushModelIndex(const model_t *m);

	// An entity's reference that goes stale when it's removed (SourceMod's), and its collideable while it lives.
	int32_t EntityRef(IHandleEntity *ent);
	ICollideable *RefCollideable(int32_t ref);

	// The current map, null between maps; its .bsp's path into buf.
	const char *CurrentMap();
	void BspPath(const char *mapname, char *buf, size_t maxlen);
	// SourceMod's error log, as this extension's.
	void LogError(const char *fmt, ...);
} // namespace EngineIfaces

#endif
