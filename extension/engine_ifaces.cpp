#include "engine_ifaces.h"

#include "engine/ICollideable.h"
#include "engine/IEngineTrace.h"
#include "engine/IStaticPropMgr.h"
#include "engine/ivmodelinfo.h"
#include "vphysics_interface.h"

#include <cstdio>
#include <cstdlib>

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

		int g_slotFindOrLoadModel = -1;
		int g_slotCollisionScale = -1;

		// The address is the variable's location: deref once.
		template<typename T>
		T *ResolveGlobal(IGameConfig *gc, const char *key)
		{
			void *addr = nullptr;
			if (gc->GetAddress(key, &addr) && addr)
			{
				return *reinterpret_cast<T **>(addr);
			}
			return nullptr;
		}
	} // namespace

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

	bool Init(IGameConfig *gc, char *err, size_t errLen)
	{
		Shutdown();
		if (!gc->GetOffset("IVModelInfo::FindOrLoadModel", &g_slotFindOrLoadModel)
			|| !gc->GetOffset("ICollideable::GetCollisionScale", &g_slotCollisionScale))
		{
			std::snprintf(err, errLen, "gamedata Offsets IVModelInfo::FindOrLoadModel / ICollideable::GetCollisionScale missing");
			return false;
		}
		g_modelinfo = ResolveGlobal<IVModelInfo>(gc, "modelinfo");
		g_physcollision = ResolveGlobal<IPhysicsCollision>(gc, "physcollision");
		g_enginetrace = ResolveGlobal<IEngineTrace>(gc, "enginetrace");
		g_staticpropmgr = ResolveGlobal<IStaticPropMgrServer>(gc, "staticpropmgr");
		SurfaceProps();
		return true;
	}

	void Shutdown()
	{
		g_modelinfo = nullptr;
		g_physcollision = nullptr;
		g_enginetrace = nullptr;
		g_staticpropmgr = nullptr;
		g_physprops = nullptr;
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
		if (!g_physprops)
		{
			g_physprops = reinterpret_cast<IPhysicsSurfaceProps *>(ModuleInterface("vphysics", VPHYSICS_SURFACEPROPS_INTERFACE_VERSION));
		}
		return g_physprops;
	}

	const model_t *FindOrLoadModel(const char *name)
	{
#ifdef _WIN32
		using Fn = const model_t *(__thiscall *)(IVModelInfo *, const char *);
#else
		using Fn = const model_t *(*)(IVModelInfo *, const char *);
#endif
		return (*reinterpret_cast<Fn **>(g_modelinfo))[g_slotFindOrLoadModel](g_modelinfo, name);
	}

	float CollisionScale(ICollideable *c)
	{
#ifdef _WIN32
		using Fn = float(__thiscall *)(ICollideable *);
#else
		using Fn = float (*)(ICollideable *);
#endif
		return (*reinterpret_cast<Fn **>(c))[g_slotCollisionScale](c);
	}

	int BrushModelIndex(const model_t *m)
	{
		const char *name = m && g_modelinfo ? g_modelinfo->GetModelName(m) : nullptr;
		return name && name[0] == '*' ? std::atoi(name + 1) : -1;
	}
} // namespace EngineIfaces
