#include "extension.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_lumps.h"
#include "bsp_overlay.h"
#include "bsp_props.h"
#include "engine_ifaces.h"
#include "bsp_seam.h"
#include <IGameHelpers.h>
#include <cstring>

BSPPeek g_BSPPeek;
SMEXT_LINK(&g_BSPPeek);

SH_DECL_HOOK6(IServerGameDLL, LevelInit, SH_NOATTRIB, false, bool, const char *, const char *, const char *, const char *, bool, bool);

namespace
{
	// Drops what a native built from the old map after OnCoreMapEnd (a plugin reload, an entity's removal).
	bool OnLevelInit(const char *, const char *, const char *, const char *, bool, bool)
	{
		BSPData::OnLevelInit();
		BSPSeam::Clear();
		BSPProps::OnMapClear();
		RETURN_META_VALUE(MRES_IGNORED, true);
	}

	char g_failedLumps[128] = {0};
	char g_failedDisp[128] = {0};

	// One load attempt per map and loader: natives can run every tick. The map name when this call loaded it, else nullptr.
	const char *LoadOncePerMap(const char *what, char (&failedMap)[128], bool (*isLoaded)(const char *),
							   bool (*load)(const char *, const char *, char *, size_t))
	{
		// By name: a load between map end and the next map's OnMapInit holds the previous map.
		const char *mapname = gamehelpers->GetCurrentMap();
		if (!mapname || !mapname[0] || isLoaded(mapname))
		{
			return nullptr;
		}
		if (std::strcmp(failedMap, mapname) == 0)
		{
			return nullptr;
		}
		char bspPath[260];
		smutils->BuildPath(Path_Game, bspPath, sizeof(bspPath), "maps/%s.bsp", mapname);
		char err[256] = {0};
		if (!load(mapname, bspPath, err, sizeof(err)))
		{
			smutils->LogError(myself, "%s load failed for '%s': %s", what, mapname, err);
			std::strncpy(failedMap, mapname, sizeof(failedMap) - 1);
			return nullptr;
		}
		return mapname;
	}
} // namespace

void EnsureLumpsLoaded()
{
	LoadOncePerMap("Lump", g_failedLumps, BSPLumps::IsLoaded, BSPLumps::LoadFromMap);
}

void EnsureDispLoaded()
{
	const char *mapname = LoadOncePerMap("Displacement", g_failedDisp, BSPDisp::IsLoaded, BSPDisp::EnsureLoaded);
	if (mapname && BSPDisp::DiskCount() > 0)
	{
		smutils->LogMessage(myself, "Loaded %d displacements for map '%s'", BSPDisp::DiskCount(), mapname);
	}
}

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
		smutils->LogError(myself, "Engine displacement reader disabled: %s", dispEngErr);
	}
	else
	{
		smutils->LogMessage(myself, "Engine displacement reader initialized");
	}

	// Non-fatal: what needs the engine's interfaces returns -1 (unavailable).
	char ifaceErr[256] = {0};
	if (!EngineIfaces::Init(gameconf, ifaceErr, sizeof(ifaceErr)))
	{
		smutils->LogError(myself, "Engine interfaces disabled (world and prop traces, seam tests, wall edges, overlay passes): %s", ifaceErr);
	}
	else if (!BSPProps::Init(gameconf, ifaceErr, sizeof(ifaceErr)))
	{
		smutils->LogError(myself, "Static-prop collision disabled: %s", ifaceErr);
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
	SH_ADD_HOOK(IServerGameDLL, LevelInit, gamedll, SH_STATIC(OnLevelInit), false);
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
	SH_REMOVE_HOOK(IServerGameDLL, LevelInit, gamedll, SH_STATIC(OnLevelInit), false);
	BSPOverlay::OnUnload();
	BSPData::Shutdown();
	BSPDisp::Clear();
	BSPDisp::ShutdownEngine();
	BSPLumps::Shutdown();
	BSPProps::Shutdown();
	EngineIfaces::Shutdown();
}

// Cleared here, not at map start: OnMapInit and entity spawn of the next map run before OnCoreMapStart. OnLevelInit clears again.
void BSPPeek::OnCoreMapEnd()
{
	BSPOverlay::OnMapEnd();
	BSPData::OnMapEnd();
	BSPSeam::Clear();
	BSPProps::OnMapClear();
	// The disk loaders skip a map name they already hold, even if its .bsp changed.
	BSPDisp::Clear();
	BSPLumps::Clear();
	// So a map that failed to load is tried again.
	g_failedLumps[0] = '\0';
	g_failedDisp[0] = '\0';
}

void BSPPeek::OnCoreMapStart(edict_t *pEdictList, int edictCount, int clientMax)
{
	const char *mapname = gamehelpers->GetCurrentMap();
	if (!mapname || !mapname[0])
	{
		return;
	}
	EnsureDispLoaded();
	EnsureLumpsLoaded();
	char bspPath[260];
	smutils->BuildPath(Path_Game, bspPath, sizeof(bspPath), "maps/%s.bsp", mapname);
	char cacheDir[260];
	smutils->BuildPath(Path_SM, cacheDir, sizeof(cacheDir), "data/bsppeek/overlay");
	BSPOverlay::OnMapStart(mapname, bspPath, cacheDir);
}
