#include "sm_host.h"
#include "smsdk_ext.h"

#include <cstdarg>
#include <cstdio>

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

	void LogError(const char *fmt, ...)
	{
		char msg[1024];
		va_list ap;
		va_start(ap, fmt);
		std::vsnprintf(msg, sizeof(msg), fmt, ap);
		va_end(ap);
		smutils->LogError(myself, "%s", msg);
	}
} // namespace SMHost
