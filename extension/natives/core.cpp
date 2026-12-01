#include "natives.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_lumps.h"
#include "bsp_props.h"
#include <cstdio>
#include <cstring>

// Aggregate health check across all subsystems.
// Distinguishes "map has no data" from "a signature broke after an update".
//   bits 0..3 : BSPData (see BSPData::SelfTest)
//   bit 4 (0x10): displacement engine reader ready
//   bit 5 (0x20): static-prop engine interfaces resolved
//   bit 6 (0x40): disk BSP lumps loaded for the current map
cell_t N_SelfTest(IPluginContext *, const cell_t *)
{
	int mask = BSPData::SelfTest();
	if (BSPDisp::EngineReady())
	{
		mask |= 0x10;
	}
	if (BSPProps::Ready() || BSPProps::SweepReady())
	{
		mask |= 0x20;
	}
	EnsureLumpsLoaded();
	if (BSPLumps::Loaded())
	{
		mask |= 0x40;
	}
	return mask;
}

// Engine build / patch version from the game dir's steam.inf (plain text, no engine interface).
// Returns ServerVersion (0 if unreadable), writes a summary into buf.
cell_t N_EngineBuild(IPluginContext *pCtx, const cell_t *params)
{
	char path[PLATFORM_MAX_PATH];
	smutils->BuildPath(Path_Game, path, sizeof(path), "steam.inf");
	int serverVersion = 0;
	char patch[64] = {0};
	char product[64] = {0};
	FILE *f = fopen(path, "rb");
	if (f)
	{
		char line[256];
		while (fgets(line, sizeof(line), f))
		{
			int v;
			if (sscanf(line, "ServerVersion=%d", &v) == 1)
			{
				serverVersion = v;
			}
			else if (!strncmp(line, "PatchVersion=", 13))
			{
				sscanf(line + 13, "%63[^\r\n]", patch);
			}
			else if (!strncmp(line, "ProductName=", 12))
			{
				sscanf(line + 12, "%63[^\r\n]", product);
			}
		}
		fclose(f);
	}
	string_native(pCtx, params, 1, 2,
				  [&](char *buf, int maxlen)
				  {
					  snprintf(buf, maxlen, "ServerVersion=%d PatchVersion=%s ProductName=%s", serverVersion, patch[0] ? patch : "?",
							   product[0] ? product : "?");
				  });
	return serverVersion;
}

extern const sp_nativeinfo_t g_CoreNatives[] = {
	// Misc
	{"BSP_SelfTest", N_SelfTest},
	{"BSP_EngineBuild", N_EngineBuild},

	{nullptr, nullptr},
};
