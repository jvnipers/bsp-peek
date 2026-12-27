#include "sm_host.h"
#include "smsdk_ext.h"
#include "iserverunknown.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace SMHost
{
	const char *CurrentMap()
	{
		const char *mapname = gamehelpers->GetCurrentMap();
		return mapname && mapname[0] ? mapname : nullptr;
	}

	void BspPath(const char *mapname, char *buf, size_t maxlen)
	{
		smutils->BuildPath(Path_Game, buf, maxlen, "maps/%s.bsp", mapname);
	}

	int EngineBuild(char *buf, int maxlen, int &serverVersion)
	{
		char path[PLATFORM_MAX_PATH];
		smutils->BuildPath(Path_Game, path, sizeof(path), "steam.inf");
		serverVersion = 0;
		char patch[64] = {0}, product[64] = {0};
		FILE *f = std::fopen(path, "rb");
		if (f)
		{
			char line[256];
			while (std::fgets(line, sizeof(line), f))
			{
				int v;
				if (std::sscanf(line, "ServerVersion=%d", &v) == 1)
				{
					serverVersion = v;
				}
				else if (!std::strncmp(line, "PatchVersion=", 13))
				{
					std::sscanf(line + 13, "%63[^\r\n]", patch);
				}
				else if (!std::strncmp(line, "ProductName=", 12))
				{
					std::sscanf(line + 12, "%63[^\r\n]", product);
				}
			}
			std::fclose(f);
		}
		return std::snprintf(buf, maxlen, "ServerVersion=%d PatchVersion=%s ProductName=%s", serverVersion, patch[0] ? patch : "?",
							 product[0] ? product : "?");
	}

	void LogError(const char *fmt, ...)
	{
		char msg[1024];
		va_list ap;
		va_start(ap, fmt);
		std::vsnprintf(msg, sizeof(msg), fmt, ap);
		va_end(ap);
		smutils->LogError(myself, "%s", msg);
	}

	int32_t EntityRef(IHandleEntity *ent)
	{
		return gamehelpers->EntityToReference(static_cast<IServerUnknown *>(ent)->GetBaseEntity());
	}

	ICollideable *RefCollideable(int32_t ref)
	{
		// CBaseEntity's first base is IServerUnknown, as SourceMod casts it.
		CBaseEntity *e = gamehelpers->ReferenceToEntity(ref);
		return e ? reinterpret_cast<IServerUnknown *>(e)->GetCollideable() : nullptr;
	}
} // namespace SMHost
