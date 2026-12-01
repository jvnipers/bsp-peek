#include "natives.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_lumps.h"
#include "bsp_props.h"
#include "engine_ifaces.h"
#include "selftest.h"

cell_t N_SelfTest(IPluginContext *, const cell_t *)
{
	int mask = BSPData::SelfTest();
	if (BSPDisp::EngineReady())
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

cell_t N_EngineBuild(IPluginContext *pCtx, const cell_t *params)
{
	if (!ArgCount(pCtx, params, 3))
	{
		return 0;
	}
	int serverVersion = 0;
	cell_t len = StringNative(pCtx, params, 1, 2, [&](char *buf, int maxlen) { return EngineIfaces::EngineBuild(buf, maxlen, serverVersion); });
	*Phys(pCtx, params[3]) = serverVersion;
	return len;
}

extern const sp_nativeinfo_t g_CoreNatives[] = {
	// Misc
	{"BSP_SelfTest", N_SelfTest},
	{"BSP_EngineBuild", N_EngineBuild},

	{nullptr, nullptr},
};
