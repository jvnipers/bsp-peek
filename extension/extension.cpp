#include "extension.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_lumps.h"
#include "bsp_overlay.h"
#include "bsp_props.h"
#include "engine_ifaces.h"
#include "bsp_seam.h"
#include <IGameHelpers.h>

BSPPeek g_BSPPeek;
SMEXT_LINK(&g_BSPPeek);

bool BSPPeek::SDK_OnLoad(char *error, size_t maxlen, bool late)
{
	IGameConfig *gameconf = nullptr;
	if (!gameconfs->LoadGameConfigFile("bsppeek.games", &gameconf, error, maxlen))
	{
		return false;
	}

	// Non-fatal: disk lumps, displacements and props work without g_BSPData.
	char dataErr[256] = {0};
	if (!BSPData::Init(gameconf, dataErr, sizeof(dataErr)))
	{
		smutils->LogError(myself, "Engine BSP data (brushes/leaves/nodes) disabled: %s", dataErr);
	}

	char dispEngErr[256] = {0};
	if (!BSPDisp::InitEngine(gameconf, dispEngErr, sizeof(dispEngErr)))
	{
		smutils->LogMessage(myself, "Engine displacement reader disabled: %s", dispEngErr);
	}
	else
	{
		smutils->LogMessage(myself, "Engine displacement reader initialized");
	}

	// Static-prop collision (IVModelInfo + IPhysicsCollision via gamedata addresses).
	// Non-fatal: stays disabled (BSP_StaticPropTraceHull, BSP_TraceHull -> -1) if the addresses aren't resolvable.
	char propErr[256] = {0};
	if (!EngineIfaces::Init(gameconf, propErr, sizeof(propErr)) || !BSPProps::Init(gameconf, propErr, sizeof(propErr)))
	{
		smutils->LogMessage(myself, "Static-prop collision disabled: %s", propErr);
	}
	else
	{
		smutils->LogMessage(myself, "Static-prop collision initialized");
	}

	BSPOverlay::Init(gameconf);
	gameconfs->CloseGameConfigFile(gameconf);

	sharesys->AddNatives(myself, g_CoreNatives);
	sharesys->AddNatives(myself, g_DataNatives);
	sharesys->AddNatives(myself, g_DispNatives);
	sharesys->AddNatives(myself, g_LumpNatives);
	sharesys->AddNatives(myself, g_PropNatives);
	sharesys->AddNatives(myself, g_SeamNatives);
	sharesys->RegisterLibrary(myself, "bsppeek");

	char self[PLATFORM_MAX_PATH];
	smutils->BuildPath(Path_SM, self, sizeof(self), "extensions/%s", myself->GetFilename());
	BSPOverlay::OnLoad(self);
	// A late load misses SourceMod's OnCoreMapStart for the running map.
	if (late)
	{
		OnCoreMapStart(nullptr, 0, 0);
	}

	void *base = BSPData::DebugGetBase();
	smutils->LogMessage(myself,
						"Loaded. g_BSPData base = %p  | offs: brushes %d/%d  planes %d/%d"
						"  leafs %d/%d",
						base, BSPData::DebugGetOff("numbrushes"), BSPData::DebugGetOff("map_brushes"), BSPData::DebugGetOff("numplanes"),
						BSPData::DebugGetOff("map_planes"), BSPData::DebugGetOff("numleafs"), BSPData::DebugGetOff("map_leafs"));
	return true;
}

void BSPPeek::SDK_OnUnload()
{
	BSPOverlay::OnUnload();
	BSPData::Shutdown();
	BSPDisp::Clear();
	BSPDisp::ShutdownEngine();
	BSPLumps::Shutdown();
	BSPProps::Shutdown();
	EngineIfaces::Shutdown();
}

void BSPPeek::SDK_OnAllLoaded() {}

bool BSPPeek::QueryRunning(char *error, size_t maxlen)
{
	return true;
}

// Cleared here, not at map start: OnMapInit and entity spawn of the next map run before OnCoreMapStart.
void BSPPeek::OnCoreMapEnd()
{
	BSPOverlay::OnMapEnd();
	BSPData::OnMapEnd();
	BSPSeam::OnMapEnd();
	BSPProps::OnMapClear();
	// The disk loaders skip a map name they already hold, even if its .bsp changed.
	BSPDisp::Clear();
	BSPLumps::Clear();
	ResetLoadFailures();
}

void BSPPeek::OnCoreMapStart(edict_t *pEdictList, int edictCount, int clientMax)
{
	const char *mapname = gamehelpers->GetCurrentMap();
	if (!mapname || !mapname[0])
	{
		return;
	}
	char bspPath[260];
	smutils->BuildPath(Path_Game, bspPath, sizeof(bspPath), "maps/%s.bsp", mapname);
	char err[256] = {0};
	if (BSPDisp::EnsureLoaded(mapname, bspPath, err, sizeof(err)))
	{
		smutils->LogMessage(myself, "Loaded %d displacements for map '%s'", BSPDisp::DiskCount(), mapname);
	}
	else
	{
		smutils->LogError(myself, "Displacement load failed: %s", err);
	}
	char lerr[256] = {0};
	if (!BSPLumps::LoadFromMap(mapname, bspPath, lerr, sizeof(lerr)))
	{
		smutils->LogError(myself, "Lump load failed: %s", lerr);
	}
	char cacheDir[260];
	smutils->BuildPath(Path_SM, cacheDir, sizeof(cacheDir), "data/bsppeek/overlay");
	BSPOverlay::OnMapStart(mapname, bspPath, cacheDir);
}
