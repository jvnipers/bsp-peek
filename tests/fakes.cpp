#include "fakes.h"
#include "bsp_brush_geom.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_file.h"
#include "bsp_lumps.h"
#include "collide.h"
#include "engine_ifaces.h"
#include "sm_host.h"

#include "bspflags.h"
#include "const.h"
#include "mathlib/mathlib.h"
#include "engine/IEngineTrace.h"
#include "gametrace.h"

#include <cstdarg>
#include <cstring>

int g_logged = 0;
std::string g_lastLog;
float g_nothingFrom = 1e9f;
IPhysicsSurfaceProps *g_surfaceProps = nullptr;

namespace
{
	const char kMapFile[] = "bsppeek_test.bsp";

	class FakeTrace : public IEngineTrace
	{
	public:
		int GetPointContents(const Vector &p, int mask, IHandleEntity **) override
		{
			return BSPGeom::PointContentsBrushes(p.Base()) & mask;
		}

		void TraceRay(const Ray_t &ray, unsigned int, ITraceFilter *, trace_t *tr) override
		{
			std::vector<uint16_t> all;
			for (int b = 0; b < BSPData::BrushCount(); ++b)
			{
				all.push_back((uint16_t)b);
			}
			Clip(ray, all, tr);
			if (ray.m_Start.z >= g_nothingFrom)
			{
				tr->fraction = 1.0f;
				tr->endpos = ray.m_Start + ray.m_StartOffset + ray.m_Delta;
			}
		}

		void EnumerateEntities(const Vector &, const Vector &, IEntityEnumerator *) override {}

		int GetPointContents_WorldOnly(const Vector &, int) override
		{
			return 0;
		}

		int GetPointContents_Collideable(ICollideable *, const Vector &) override
		{
			return 0;
		}

		void ClipRayToEntity(const Ray_t &, unsigned int, IHandleEntity *, trace_t *) override {}

		void ClipRayToCollideable(const Ray_t &, unsigned int, ICollideable *, trace_t *) override {}

		void SetupLeafAndEntityListRay(const Ray_t &, ITraceListData *) override {}

		void SetupLeafAndEntityListBox(const Vector &mins, const Vector &maxs, ITraceListData *list) override
		{
			collide::BuildTraceList(*BSPData::CollideBsp(), mins.Base(), maxs.Base(), *Brushes(list));
		}

		void TraceRayAgainstLeafAndEntityList(const Ray_t &ray, ITraceListData *list, unsigned int, ITraceFilter *, trace_t *tr) override
		{
			Clip(ray, *Brushes(list), tr);
		}

		void SweepCollideable(ICollideable *, const Vector &, const Vector &, const QAngle &, unsigned int, ITraceFilter *, trace_t *) override {}

		void EnumerateEntities(const Ray_t &, bool, IEntityEnumerator *) override {}

		ICollideable *GetCollideable(IHandleEntity *) override
		{
			return nullptr;
		}

		int GetStatByIndex(int, bool) override
		{
			return 0;
		}

		void GetBrushesInAABB(const Vector &, const Vector &, CBrushQuery *, int, int) override {}

		CPhysCollide *GetCollidableFromDisplacementsInAABB(const Vector &, const Vector &) override
		{
			return nullptr;
		}

		int GetNumDisplacements() override
		{
			return 0;
		}

		void GetDisplacementMesh(int, virtualmeshlist_t *) override {}

		int GetBrushInfo(int, int *, BrushSideInfo_t *, int) override
		{
			return 0;
		}

		bool PointOutsideWorld(const Vector &) override
		{
			return false;
		}

		int GetLeafContainingPoint(const Vector &) override
		{
			return 0;
		}

		ITraceListData *AllocTraceListData() override
		{
			return reinterpret_cast<ITraceListData *>(new std::vector<uint16_t>);
		}

		void FreeTraceListData(ITraceListData *list) override
		{
			delete Brushes(list);
		}

		int GetSetDebugTraceCounter(int, DebugTraceCounterBehavior_t) override
		{
			return 0;
		}

	private:
		static std::vector<uint16_t> *Brushes(ITraceListData *list)
		{
			return reinterpret_cast<std::vector<uint16_t> *>(list);
		}

		// In list order: the first brush wins a tie, as in the engine.
		static void Clip(const Ray_t &ray, const std::vector<uint16_t> &brushes, trace_t *tr)
		{
			std::memset(static_cast<void *>(tr), 0, sizeof(*tr));
			tr->fraction = 1.0f;
			const Vector end = ray.m_Start + ray.m_Delta, mins = -ray.m_Extents;
			for (int b : brushes)
			{
				float fraction, normal[3], mn[3], mx[3];
				bool startSolid;
				if (BSPGeom::BrushClipBox(b, ray.m_Start.Base(), end.Base(), mins.Base(), ray.m_Extents.Base(), fraction, normal, startSolid) != 1)
				{
					continue;
				}
				tr->startsolid |= startSolid;
				if (!startSolid && fraction < tr->fraction && BSPData::BrushBounds(b, mn, mx))
				{
					tr->fraction = fraction;
					tr->plane.normal.Init(normal[0], normal[1], normal[2]);
					for (int k = 0; k < 3; ++k)
					{
						tr->plane.dist = normal[k] > 0.0f ? mx[k] : (normal[k] < 0.0f ? -mn[k] : tr->plane.dist);
					}
				}
			}
			tr->endpos = ray.m_Start + ray.m_StartOffset + ray.m_Delta * tr->fraction;
		}
	} g_trace;
} // namespace

void WriteMap(const std::map<int, MapLump> &lumps, size_t cut)
{
	std::string head("VBSP", 4), body;
	auto put = [&head](int v) { head.append(reinterpret_cast<const char *>(&v), 4); };
	put(21);
	for (int id = 0; id < BSPFile::kNumLumps; ++id)
	{
		auto it = lumps.find(id);
		MapLump l = it != lumps.end() ? it->second : MapLump();
		int at = BSPFile::kHeaderSize + (int)body.size();
		if (id == BSPFile::LUMP_GAME_LUMP && l.data.size() >= 20)
		{
			// Its directory holds absolute offsets.
			int data = at + 20;
			std::memcpy(&l.data[12], &data, 4);
		}
		for (int v : {at, (int)l.data.size(), l.version, l.uncompressed})
		{
			put(v);
		}
		body += l.data;
	}
	put(7);
	std::string file = (head + body).substr(0, cut);
	FILE *f = std::fopen(kMapFile, "wb");
	std::fwrite(file.data(), 1, file.size(), f);
	std::fclose(f);
	BSPLumps::Clear();
	BSPDisp::Clear();
	g_logged = 0;
}

FakeMap::FakeMap(const GameConfig &gc, const std::vector<Box> &all, const float *cut)
{
	for (const Box &b : all)
	{
		for (int i = 0; i < 6; ++i)
		{
			float n[3] = {};
			n[i % 3] = i < 3 ? 1.0f : -1.0f;
			planes.Put<float>({n[0], n[1], n[2], i < 3 ? b.mx[i] : -b.mn[i - 3]}).Put<int32_t>({i % 3});
		}
	}
	if (cut)
	{
		planes.Put<float>({cut[0], cut[1], cut[2], cut[3]}).Put<int32_t>({3});
	}
	for (size_t i = 0; i < all.size(); ++i)
	{
		const Box &b = all[i];
		leafBrushes.Put<uint16_t>({(uint16_t)i});
		if (i % 2)
		{
			brushes.Put<int32_t>({CONTENTS_SOLID}).Put<uint16_t>({0xFFFF, (uint16_t)(boxes.data.size() / 48)});
			boxes.Put<float>({b.mn[0], b.mn[1], b.mn[2], 0, b.mx[0], b.mx[1], b.mx[2], 0}).Pad(48 * (boxes.data.size() / 48 + 1));
			continue;
		}
		const bool isCut = cut && i == 0;
		brushes.Put<int32_t>({CONTENTS_SOLID}).Put<uint16_t>({(uint16_t)(isCut ? 7 : 6), (uint16_t)(sides.data.size() / 8)});
		for (size_t p = i * 6; p < i * 6 + 6; ++p)
		{
			sides.Put<const char *>({&planes.data[p * 20]}).Put<uint32_t>({0});
		}
		if (isCut)
		{
			sides.Put<const char *>({&planes.data[all.size() * 6 * 20]}).Put<uint32_t>({0});
		}
	}
	nodes.Put<const char *>({&planes.data[0]}).Put<int32_t>({-1, -1});
	leafs.Put<int32_t>({0, 0}).Put<uint16_t>({0, (uint16_t)all.size(), 0, 0});
	models.Put<float>({-4096, -4096, -4096, 4096, 4096, 4096, 0, 0, 0}).Pad(56);
	auto table = [&](const char *count, const char *ptr, size_t n, std::string &data)
	{
		int num = (int)n;
		const char *at = &data[0];
		std::memcpy(&bsp[gc.Off(count)], &num, 4);
		std::memcpy(&bsp[gc.Off(ptr)], &at, 4);
	};
	table("off_numplanes", "off_map_planes", planes.data.size() / 20, planes.data);
	table("off_numbrushsides", "off_map_brushsides", sides.data.size() / 8, sides.data);
	table("off_numbrushes", "off_map_brushes", all.size(), brushes.data);
	table("off_numboxbrushes", "off_map_boxbrushes", boxes.data.size() / 48, boxes.data);
	table("off_numnodes", "off_map_nodes", 1, nodes.data);
	table("off_numleafs", "off_map_leafs", 1, leafs.data);
	table("off_numleafbrushes", "off_map_leafbrushes", all.size(), leafBrushes.data);
	table("off_numcmodels", "off_map_cmodels", 1, models.data);
	const char *root = &nodes.data[0];
	std::memcpy(&bsp[gc.Off("off_map_rootnode")], &root, 4);
}

namespace EngineIfaces
{
	IVModelInfo *ModelInfo()
	{
		return nullptr;
	}

	IPhysicsCollision *PhysCollision()
	{
		return nullptr;
	}

	IEngineTrace *EngineTrace()
	{
		return &g_trace;
	}

	IStaticPropMgrServer *StaticPropMgr()
	{
		return nullptr;
	}

	const model_t *FindOrLoadModel(const char *)
	{
		return nullptr;
	}

	IPhysicsSurfaceProps *SurfaceProps()
	{
		return g_surfaceProps;
	}

	float CollisionScale(ICollideable *)
	{
		return 1.0f;
	}

	bool IsStaticProp(IHandleEntity *)
	{
		return false;
	}

	int BrushModelIndex(const model_t *)
	{
		return -1;
	}
} // namespace EngineIfaces

namespace SMHost
{
	const char *CurrentMap()
	{
		return "test";
	}

	void BspPath(const char *, char *buf, size_t maxlen)
	{
		std::snprintf(buf, maxlen, "%s", kMapFile);
	}

	int EngineBuild(char *buf, int maxlen, int &serverVersion)
	{
		serverVersion = 1575;
		return std::snprintf(buf, maxlen, "ServerVersion=1575");
	}

	void LogError(const char *fmt, ...)
	{
		char msg[1024];
		va_list ap;
		va_start(ap, fmt);
		std::vsnprintf(msg, sizeof(msg), fmt, ap);
		va_end(ap);
		g_lastLog = msg;
		++g_logged;
	}

	int32_t EntityRef(IHandleEntity *)
	{
		return -1;
	}

	ICollideable *RefCollideable(int32_t)
	{
		return nullptr;
	}
} // namespace SMHost
