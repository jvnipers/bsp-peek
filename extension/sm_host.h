#ifndef _INCLUDE_BSPPEEK_SM_HOST_H_
#define _INCLUDE_BSPPEEK_SM_HOST_H_

#include <cstddef>
#include <cstdint>

class ICollideable;
class IHandleEntity;

// What the other layers need of SourceMod.
// Not smsdk_ext.h: bsp_lumps.cpp includes this, and through Metamod that header reaches the SDK's bspfile.h,
// whose global LUMP_* clash with BSPFile's.
namespace SMHost
{
	// The current map, null between maps; its .bsp's path into buf.
	const char *CurrentMap();
	void BspPath(const char *mapname, char *buf, size_t maxlen);
	// The game dir's steam.inf: "ServerVersion=N PatchVersion=X ProductName=Y" into buf (snprintf's return), serverVersion N (0 unreadable).
	int EngineBuild(char *buf, int maxlen, int &serverVersion);
	// The error log, as this extension's.
	void LogError(const char *fmt, ...);
	// An entity's reference that goes stale when it's removed, and its collideable while it lives.
	int32_t EntityRef(IHandleEntity *ent);
	ICollideable *RefCollideable(int32_t ref);
} // namespace SMHost

#endif
