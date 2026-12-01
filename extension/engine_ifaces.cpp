#include "engine_ifaces.h"
#include "smsdk_ext.h"

#include "engine/ICollideable.h"
#include "engine/IEngineTrace.h"
#include "engine/IStaticPropMgr.h"
#include "engine/ivmodelinfo.h"
#include "datacache/imdlcache.h"
#include "iserverunknown.h"
#include "vphysics_interface.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace EngineIfaces
{
	namespace
	{
		IVModelInfo *g_modelinfo = nullptr;
		IPhysicsCollision *g_physcollision = nullptr;
		IEngineTrace *g_enginetrace = nullptr;
		IStaticPropMgrServer *g_staticpropmgr = nullptr;
		IPhysicsSurfaceProps *g_physprops = nullptr;
		IMDLCache *g_mdlcache = nullptr;
		const uint8_t *g_hibernating = nullptr;

		int g_slotFindOrLoadModel = -1;
		int g_slotCollisionScale = -1;

		// No factory Metamod hands out reaches datacache: its CreateInterface, mapped before the game DLL loads.
		void *ModuleInterface(const char *module, const char *name)
		{
			typedef void *(*CreateInterfaceFn)(const char *name, int *returnCode);
			CreateInterfaceFn fn = nullptr;
			char file[64];
#ifdef _WIN32
			snprintf(file, sizeof(file), "%s.dll", module);
			HMODULE mod = GetModuleHandleA(file);
			if (mod)
			{
				fn = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(mod, "CreateInterface"));
			}
#else
			// RTLD_NOLOAD: only a module already mapped; dlclose balances the refcount bump.
			snprintf(file, sizeof(file), "%s.so", module);
			void *mod = dlopen(file, RTLD_NOW | RTLD_NOLOAD);
			if (mod)
			{
				fn = reinterpret_cast<CreateInterfaceFn>(dlsym(mod, "CreateInterface"));
				dlclose(mod);
			}
#endif
			return fn ? fn(name, nullptr) : nullptr;
		}

		// "a, b": the names whose part is missing.
		std::string Missing(std::initializer_list<std::pair<const char *, bool>> parts)
		{
			std::string missing;
			for (const auto &part : parts)
			{
				if (!part.second)
				{
					missing += missing.empty() ? part.first : std::string(", ") + part.first;
				}
			}
			return missing;
		}
	} // namespace

	bool InitFactories(SourceMM::ISmmAPI *ismm, char *err, size_t errLen)
	{
		CreateInterfaceFn engine = ismm->GetEngineFactory(), physics = ismm->GetPhysicsFactory();
		g_modelinfo = static_cast<IVModelInfo *>(ismm->VInterfaceMatch(engine, VMODELINFO_SERVER_INTERFACE_VERSION));
		g_enginetrace = static_cast<IEngineTrace *>(ismm->VInterfaceMatch(engine, INTERFACEVERSION_ENGINETRACE_SERVER));
		g_staticpropmgr = static_cast<IStaticPropMgrServer *>(ismm->VInterfaceMatch(engine, INTERFACEVERSION_STATICPROPMGR_SERVER));
		g_physcollision = static_cast<IPhysicsCollision *>(ismm->VInterfaceMatch(physics, VPHYSICS_COLLISION_INTERFACE_VERSION));
		g_physprops = static_cast<IPhysicsSurfaceProps *>(ismm->VInterfaceMatch(physics, VPHYSICS_SURFACEPROPS_INTERFACE_VERSION));
		g_mdlcache = static_cast<IMDLCache *>(ModuleInterface("datacache", MDLCACHE_INTERFACE_VERSION));
		std::string missing = Missing({{VMODELINFO_SERVER_INTERFACE_VERSION, g_modelinfo != nullptr},
									   {INTERFACEVERSION_ENGINETRACE_SERVER, g_enginetrace != nullptr},
									   {INTERFACEVERSION_STATICPROPMGR_SERVER, g_staticpropmgr != nullptr},
									   {VPHYSICS_COLLISION_INTERFACE_VERSION, g_physcollision != nullptr},
									   {VPHYSICS_SURFACEPROPS_INTERFACE_VERSION, g_physprops != nullptr},
									   {MDLCACHE_INTERFACE_VERSION, g_mdlcache != nullptr}});
		std::snprintf(err, errLen, "%s", missing.c_str());
		return missing.empty();
	}

	bool Init(SourceMod::IGameConfig *gc, char *err, size_t errLen)
	{
		void *sv = nullptr;
		int offset = 0;
		if (gc->GetAddress("sv", &sv) && sv && gc->GetOffset("sv_hibernating", &offset))
		{
			g_hibernating = static_cast<const uint8_t *>(sv) + offset;
		}
		if (!gc->GetOffset("IVModelInfo::FindOrLoadModel", &g_slotFindOrLoadModel))
		{
			g_slotFindOrLoadModel = -1;
		}
		if (!gc->GetOffset("ICollideable::GetCollisionScale", &g_slotCollisionScale))
		{
			g_slotCollisionScale = -1;
		}
		std::string missing = Missing({{"Offset IVModelInfo::FindOrLoadModel", g_slotFindOrLoadModel >= 0},
									   {"Offset ICollideable::GetCollisionScale", g_slotCollisionScale >= 0},
									   {"Address sv or Offset sv_hibernating", g_hibernating != nullptr}});
		std::snprintf(err, errLen, "%s", missing.c_str());
		return missing.empty();
	}

	void Shutdown()
	{
		g_modelinfo = nullptr;
		g_physcollision = nullptr;
		g_enginetrace = nullptr;
		g_staticpropmgr = nullptr;
		g_physprops = nullptr;
		g_mdlcache = nullptr;
		g_hibernating = nullptr;
		g_slotFindOrLoadModel = -1;
		g_slotCollisionScale = -1;
	}

	IMDLCache *MdlCache()
	{
		return g_mdlcache;
	}

	bool Hibernating()
	{
		return g_hibernating && *g_hibernating;
	}

	IVModelInfo *ModelInfo()
	{
		return g_modelinfo;
	}

	IPhysicsCollision *PhysCollision()
	{
		return g_physcollision;
	}

	IEngineTrace *EngineTrace()
	{
		return g_enginetrace;
	}

	IStaticPropMgrServer *StaticPropMgr()
	{
		return g_staticpropmgr;
	}

	IPhysicsSurfaceProps *SurfaceProps()
	{
		return g_physprops;
	}

	const model_t *FindOrLoadModel(const char *name)
	{
		if (!g_modelinfo || g_slotFindOrLoadModel < 0)
		{
			return nullptr;
		}
#ifdef _WIN32
		using Fn = const model_t *(__thiscall *)(IVModelInfo *, const char *);
#else
		using Fn = const model_t *(*)(IVModelInfo *, const char *);
#endif
		return (*reinterpret_cast<Fn **>(g_modelinfo))[g_slotFindOrLoadModel](g_modelinfo, name);
	}

	float CollisionScale(ICollideable *c)
	{
		if (g_slotCollisionScale < 0)
		{
			return NAN;
		}
#ifdef _WIN32
		using Fn = float(__thiscall *)(ICollideable *);
#else
		using Fn = float (*)(ICollideable *);
#endif
		return (*reinterpret_cast<Fn **>(c))[g_slotCollisionScale](c);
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

	int BrushModelIndex(const model_t *m)
	{
		const char *name = m && g_modelinfo ? g_modelinfo->GetModelName(m) : nullptr;
		return name && name[0] == '*' ? std::atoi(name + 1) : -1;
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
} // namespace EngineIfaces
