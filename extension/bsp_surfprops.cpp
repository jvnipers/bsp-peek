#include "bsp_surfprops.h"
#include "bsp_util.h"
#include "engine_ifaces.h"
#include "gamedata_keys.h"

#include "vphysics_interface.h"

#include <cstdint>

namespace BSPSurfProps
{
	namespace
	{
		// Byte offsets of surfacedata_t::game.* in the live struct (gamedata):
		// hl2sdk-csgo's header mislocates `game`. The physics block at +0x00 is right.
		int OFF_SD_MAXSPEED = -1;
		int OFF_SD_JUMP = -1;
		int OFF_SD_MATERIAL = -1;
		int OFF_SD_CLIMBABLE = -1;

		surfacedata_t *DataAt(int idx)
		{
			IPhysicsSurfaceProps *sp = EngineIfaces::SurfaceProps();
			return sp && idx >= 0 && idx < sp->SurfacePropCount() ? sp->GetSurfaceData(idx) : nullptr;
		}
	} // namespace

	bool Init(IGameConfig *gc, char *err, size_t errLen)
	{
		return GameDataKeys::Read(gc,
								  {{"surfacedata_maxspeedfactor", &OFF_SD_MAXSPEED},
								   {"surfacedata_jumpfactor", &OFF_SD_JUMP},
								   {"surfacedata_material", &OFF_SD_MATERIAL},
								   {"surfacedata_climbable", &OFF_SD_CLIMBABLE}},
								  true, err, errLen);
	}

	bool Ready()
	{
		return EngineIfaces::SurfaceProps() != nullptr;
	}

	int Count()
	{
		IPhysicsSurfaceProps *sp = EngineIfaces::SurfaceProps();
		return sp ? sp->SurfacePropCount() : 0;
	}

	int Name(int idx, char *buf, int maxlen)
	{
		if (!buf || maxlen <= 0)
		{
			return 0;
		}
		buf[0] = '\0';
		if (idx < 0 || idx >= Count())
		{
			return 0;
		}
		const char *name = EngineIfaces::SurfaceProps()->GetPropName(idx);
		return name ? BSPUtil::CopyString(buf, maxlen, name) : 0;
	}

	int Index(const char *name)
	{
		IPhysicsSurfaceProps *sp = EngineIfaces::SurfaceProps();
		return sp && name ? sp->GetSurfaceIndex(name) : -1;
	}

	bool Get(int idx, Data &out)
	{
		out = Data {};
		out.material = -1;
		surfacedata_t *d = DataAt(idx);
		if (!d || OFF_SD_MAXSPEED < 0 || OFF_SD_JUMP < 0 || OFF_SD_MATERIAL < 0 || OFF_SD_CLIMBABLE < 0)
		{
			return false;
		}
		out.friction = d->physics.friction;
		out.elasticity = d->physics.elasticity;
		out.density = d->physics.density;
		out.thickness = d->physics.thickness;
		out.dampening = d->physics.dampening;
		const uint8_t *p = reinterpret_cast<const uint8_t *>(d);
		out.maxSpeedFactor = BSPUtil::ReadF32(p, OFF_SD_MAXSPEED);
		out.jumpFactor = BSPUtil::ReadF32(p, OFF_SD_JUMP);
		out.material = (int)BSPUtil::ReadU16(p, OFF_SD_MATERIAL);
		out.climbable = BSPUtil::ReadU8(p, OFF_SD_CLIMBABLE) != 0;
		return true;
	}

	const void *Address(int idx)
	{
		return DataAt(idx);
	}
} // namespace BSPSurfProps
