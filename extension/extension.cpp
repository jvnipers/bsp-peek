#include "extension.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_lumps.h"
#include "bsp_overlay.h"
#include "bsp_props.h"
#include "engine_ifaces.h"
#include "bsp_seam.h"
#include "bsp_util.h"
#include "sm_host.h"
#include "datacache/imdlcache.h"

BSPPeek g_BSPPeek;
SMEXT_LINK(&g_BSPPeek);

SH_DECL_HOOK6(IServerGameDLL, LevelInit, SH_NOATTRIB, false, bool, const char *, const char *, const char *, const char *, bool, bool);
SH_DECL_HOOK1_void(IServerGameDLL, Think, SH_NOATTRIB, false, bool);

namespace
{
	// Everything per map, the file data too (the disk loaders skip a map name they already hold, even if its .bsp changed),
	// and with it the one failed load attempt a map gets.
	void ClearMap()
	{
		BSPOverlay::OnMapEnd();
		BSPData::Clear();
		BSPSeam::Clear();
		BSPProps::Clear();
		BSPDisp::Clear();
		BSPLumps::Clear();
	}

	// Again: what a native built after OnCoreMapEnd (a plugin reload, an entity's removal) holds the old map,
	// whose name is still the current one until the next map's LevelInit.
	bool OnLevelInit(const char *, const char *, const char *, const char *, bool, bool)
	{
		ClearMap();
		RETURN_META_VALUE(MRES_IGNORED, true);
	}

	// Per host frame while hibernating, whose every tick sleeps sv_hibernate_ms: a hibernating server answers packets this late.
	constexpr double kThinkSeconds = 0.25;
	// Awake: well under a 128-tick frame (7.8 ms).
	constexpr double kBuildSeconds = 0.002;

	// The engine calls Think once per host frame, hibernating too; GameFrame (plugins' timers and frames) only when not.
	void OnThink(bool)
	{
		bool hibernating = EngineIfaces::Hibernating();
		if (!BSPSeam::EdgeBuilding() && !hibernating)
		{
			RETURN_META(MRES_IGNORED);
		}
		// Model data the traces read stays cached until EndLock, as a game frame's lock keeps it.
		IMDLCache *mdlcache = EngineIfaces::MdlCache();
		if (mdlcache)
		{
			mdlcache->BeginLock();
		}
		// The wall edge build first: passes need its points. Awake, a little a frame. One budget for both.
		auto until = BSPUtil::Deadline(kThinkSeconds);
		if (!BSPSeam::EdgeBuildStep(hibernating ? until : BSPUtil::Deadline(kBuildSeconds)) && hibernating)
		{
			BSPOverlay::Work(until);
		}
		if (mdlcache)
		{
			mdlcache->EndLock();
		}
		RETURN_META(MRES_IGNORED);
	}

	// SourceMod can't log yet when Metamod loads the extension.
	char g_factoryErr[256];
} // namespace

bool BSPPeek::SDK_OnMetamodLoad(ISmmAPI *ismm, char *error, size_t maxlen, bool late)
{
	g_factoryErr[0] = '\0';
	EngineIfaces::InitFactories(ismm, g_factoryErr, sizeof(g_factoryErr));
	return true;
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
	if (g_factoryErr[0])
	{
		smutils->LogError(myself,
						  "What needs these engine interfaces is disabled (traces, seam tests, wall edges, overlay passes, props; "
						  "without MDLCache, passes while hibernating run without the model cache's frame lock): %s",
						  g_factoryErr);
	}
	err[0] = '\0';
	if (!EngineIfaces::Init(gameconf, err, sizeof(err)))
	{
		smutils->LogError(
			myself, "What needs these gamedata parts is disabled (model lookups by name, scaled prop meshes, overlay passes while hibernating): %s",
			err);
	}
	err[0] = '\0';
	if (!BSPProps::Init(gameconf, err, sizeof(err)))
	{
		smutils->LogError(myself, "Surfaceprop game fields (BSP_SurfacePropData) disabled: %s", err);
	}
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
	SH_ADD_HOOK(IServerGameDLL, Think, gamedll, SH_STATIC(OnThink), false);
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
	SH_REMOVE_HOOK(IServerGameDLL, Think, gamedll, SH_STATIC(OnThink), false);
	ClearMap();
	BSPDisp::Shutdown();
	EngineIfaces::Shutdown();
}

// Cleared here, not at map start: OnMapInit and entity spawn of the next map run before OnCoreMapStart. OnLevelInit clears again.
void BSPPeek::OnCoreMapEnd()
{
	ClearMap();
}

void BSPPeek::OnCoreMapStart(edict_t *pEdictList, int edictCount, int clientMax)
{
	// By name: a load between map end and the next map's OnMapInit holds the previous map.
	const char *mapname = SMHost::CurrentMap();
	if (!mapname)
	{
		return;
	}
	// Not in the first native that needs them: a frame of play would wait for the disk.
	BSPLumps::Loaded();
	char cacheDir[PLATFORM_MAX_PATH];
	smutils->BuildPath(Path_SM, cacheDir, sizeof(cacheDir), "data/bsppeek/overlay");
	BSPOverlay::OnMapStart(mapname, cacheDir);
}
