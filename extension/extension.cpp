#include "extension.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_lumps.h"
#include "bsp_overlay.h"
#include "bsp_props.h"
#include "engine_ifaces.h"
#include "bsp_seam.h"
#include <IGameHelpers.h>
#include <string>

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
		BSPProps::Clear();
		RETURN_META_VALUE(MRES_IGNORED, true);
	}

	// The map whose lumps failed to load: natives can run every tick, so one attempt per map.
	std::string g_failedLumps;

	// By name: a load between map end and the next map's OnMapInit holds the previous map.
	const char *CurrentMap()
	{
		const char *mapname = gamehelpers->GetCurrentMap();
		return mapname && mapname[0] ? mapname : nullptr;
	}
} // namespace

void EnsureLumpsLoaded()
{
	const char *mapname = CurrentMap();
	if (!mapname || BSPLumps::IsLoaded(mapname) || g_failedLumps == mapname)
	{
		return;
	}
	char bspPath[PLATFORM_MAX_PATH];
	smutils->BuildPath(Path_Game, bspPath, sizeof(bspPath), "maps/%s.bsp", mapname);
	char err[256] = {0};
	if (!BSPLumps::Load(mapname, bspPath, err, sizeof(err)))
	{
		smutils->LogError(myself, "Lump load failed for '%s': %s", mapname, err);
		g_failedLumps = mapname;
	}
}

void EnsureDispLoaded()
{
	EnsureLumpsLoaded();
	const char *mapname = CurrentMap();
	if (mapname && BSPLumps::IsLoaded(mapname) && !BSPDisp::IsLoaded(mapname))
	{
		BSPDisp::Load(mapname);
		if (BSPDisp::DiskCount() > 0)
		{
			smutils->LogMessage(myself, "Loaded %d displacements for map '%s'", BSPDisp::DiskCount(), mapname);
		}
	}
}

bool BSPPeek::SDK_OnLoad(char *error, size_t maxlen, bool late)
{
	IGameConfig *gameconf = nullptr;
	if (!gameconfs->LoadGameConfigFile("bsppeek.games", &gameconf, error, maxlen))
	{
		return false;
	}

	// Each subsystem is optional: what needs a missing one returns its "unavailable" value.
	char err[256] = {0};
	if (!BSPData::Init(gameconf, err, sizeof(err)))
	{
		smutils->LogError(myself, "Engine BSP data (brushes/leaves/nodes) disabled: %s", err);
	}
	err[0] = '\0';
	if (!BSPDisp::Init(gameconf, err, sizeof(err)))
	{
		smutils->LogError(myself, "Engine displacement reader disabled: %s", err);
	}
	err[0] = '\0';
	bool ifaces = EngineIfaces::Init(gameconf, err, sizeof(err));
	if (!ifaces)
	{
		smutils->LogError(myself, "Engine interfaces disabled (world and prop traces, seam tests, wall edges, overlay passes): %s", err);
	}
	err[0] = '\0';
	if (ifaces && !BSPProps::Init(gameconf, err, sizeof(err)))
	{
		smutils->LogError(myself, "Static-prop collision disabled: %s", err);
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
	return true;
}

void BSPPeek::SDK_OnUnload()
{
	SH_REMOVE_HOOK(IServerGameDLL, LevelInit, gamedll, SH_STATIC(OnLevelInit), false);
	BSPOverlay::OnUnload();
	BSPSeam::Clear();
	BSPData::Shutdown();
	BSPDisp::Shutdown();
	BSPLumps::Clear();
	BSPProps::Clear();
	EngineIfaces::Shutdown();
}

// Cleared here, not at map start: OnMapInit and entity spawn of the next map run before OnCoreMapStart. OnLevelInit clears again.
void BSPPeek::OnCoreMapEnd()
{
	BSPOverlay::OnMapEnd();
	BSPData::OnMapEnd();
	BSPSeam::Clear();
	BSPProps::Clear();
	// The disk loaders skip a map name they already hold, even if its .bsp changed.
	BSPDisp::Clear();
	BSPLumps::Clear();
	// So a map that failed to load is tried again.
	g_failedLumps.clear();
}

void BSPPeek::OnCoreMapStart(edict_t *pEdictList, int edictCount, int clientMax)
{
	const char *mapname = CurrentMap();
	if (!mapname)
	{
		return;
	}
	EnsureDispLoaded();
	char cacheDir[PLATFORM_MAX_PATH];
	smutils->BuildPath(Path_SM, cacheDir, sizeof(cacheDir), "data/bsppeek/overlay");
	BSPOverlay::OnMapStart(mapname, cacheDir);
}
