#include "natives.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_lumps.h"
#include "bsp_props.h"
#include "selftest.h"
#include <cstdio>
#include <cstring>

static cell_t N_SelfTest(IPluginContext *, const cell_t *)
{
	int mask = BSPData::SelfTest();
	if (BSPDisp::EngineResolved())
	{
		mask |= SelfTestBits::DISP;
	}
	if (BSPProps::Ready() && BSPProps::SweepReady())
	{
		mask |= SelfTestBits::PROPS;
	}
	if (BSPLumps::Loaded())
	{
		mask |= SelfTestBits::LUMPS;
	}
	return mask;
}

// The game dir's steam.inf: "ServerVersion=N PatchVersion=X ProductName=Y" into buf (snprintf's return), serverVersion N (0 unreadable).
static int EngineBuild(char *buf, int maxlen, int &serverVersion)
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

static cell_t N_EngineBuild(IPluginContext *pCtx, const cell_t *params)
{
	if (!ArgCount(pCtx, params, 3))
	{
		return 0;
	}
	int serverVersion = 0;
	cell_t len = StringNative(pCtx, params, 1, 2, [&](char *buf, int maxlen) { return EngineBuild(buf, maxlen, serverVersion); });
	*Phys(pCtx, params[3]) = serverVersion;
	return len;
}

extern const sp_nativeinfo_t g_CoreNatives[] = {
	// Misc
	{"BSP_SelfTest", N_SelfTest},
	{"BSP_EngineBuild", N_EngineBuild},

	{nullptr, nullptr},
};
