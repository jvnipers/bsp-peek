#include "bsp_lumps.h"
#include "bsp_file.h"
#include "bsp_lump_props.h"
#include "bsp_util.h"
#include "sm_host.h"

#include "mathlib/mathlib.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

using BSPUtil::ReadF32;
using BSPUtil::ReadFloat3;
using BSPUtil::ReadI16;
using BSPUtil::ReadI32;
using BSPUtil::ReadU16;
using BSPUtil::ReadU8;
using namespace BSPFile;

namespace BSPLumps
{

	namespace
	{
		constexpr int kSizeofVertex = 12;
		constexpr int kSizeofEdge = 4;
		constexpr int kSizeofSurfedge = 4;
		// dface_t
		constexpr int kSizeofFace = 56;
		constexpr int kFace_PlaneNum = 0;  // uint16
		constexpr int kFace_FirstEdge = 4; // int32
		constexpr int kFace_NumEdges = 8;  // int16
		constexpr int kFace_TexInfo = 10;  // int16
		constexpr int kFace_DispInfo = 12; // int16
		constexpr int kFace_Styles = 16;   // uint8[4]
		constexpr int kFace_LightOfs = 20; // int32
		constexpr int kFace_Area = 24;     // float
		constexpr int kFace_OrigFace = 44; // int32

		// dleaf_t = 32B (lump v1) or 56B (v0). The fields read here share offsets.
		constexpr int kSizeofLeaf = 32;
		constexpr int kSizeofLeafV0 = 56;
		constexpr int kLeaf_FirstLeafFace = 20; // uint16
		constexpr int kLeaf_NumLeafFaces = 22;  // uint16

		// dleafwaterdata_t: float surfaceZ + float minZ + short surfaceTexInfoID.
		// Natural size 10, but 4-byte alignment pads sizeof to 12 (the stride vbsp wrote).
		constexpr int kSizeofLeafWater = 12;
		constexpr int kLeafWater_SurfaceZ = 0; // float
		constexpr int kLeafWater_MinZ = 4;     // float
		constexpr int kLeafWater_TexInfo = 8;  // short

		// dmodel_t = 48B. Unpadded: the engine's cmodel_t adds 1.
		constexpr int kSizeofModel = 48;
		constexpr int kModel_Mins = 0;
		constexpr int kModel_Maxs = 12;

		// dcubemapsample_t = 16B: int origin[3] + unsigned char size + 3B padding
		constexpr int kSizeofCubemap = 16;
		constexpr int kCubemap_Origin = 0; // int32[3]
		constexpr int kCubemap_Size = 12;  // uint8

		// texinfo_t: textureVecs[2][4]=32B + lightmapVecs[2][4]=32B + flags=4B + texdata=4B = 72B
		constexpr int kSizeofTexInfo = 72;
		constexpr int kTexInfo_Flags = 64;
		constexpr int kTexInfo_TexData = 68;

		// dtexdata_t: reflectivity[3]=12B + nameStringTableID=4 + width=4 + height=4
		//             + view_width=4 + view_height=4 = 32B
		constexpr int kSizeofTexData = 32;
		constexpr int kTexData_Reflectivity = 0;
		constexpr int kTexData_NameStringTableID = 12;

		// dworldlight_t (CSGO): origin[3]=12 + intensity[3]=12 + normal[3]=12
		//   + shadow_cast_offset[3]=12 + cluster=4 + type=4 + style=4
		//   + stopdot=4 + stopdot2=4 + exponent=4 + radius=4 + constant_attn=4
		//   + linear_attn=4 + quadratic_attn=4 + flags=4 + texinfo=4 + owner=4
		//   = 100 bytes. Actual size varies by SDK. CSGO is 100.
		constexpr int kSizeofWorldlight = 100;
		constexpr int kSizeofWorldlightV0 = 88; // lump version 0: no shadow_cast_offset
		constexpr int kWL_Origin = 0;
		constexpr int kWL_Intensity = 12;
		constexpr int kWL_Normal = 24;
		constexpr int kWL_ShadowOffset = 36;
		constexpr int kWL_Cluster = 48;
		constexpr int kWL_Type = 52;
		constexpr int kWL_Style = 56;
		constexpr int kWL_StopDot = 60;
		constexpr int kWL_StopDot2 = 64;
		constexpr int kWL_Exponent = 68;
		constexpr int kWL_Radius = 72;
		constexpr int kWL_ConstantAttn = 76;
		constexpr int kWL_LinearAttn = 80;
		constexpr int kWL_QuadraticAttn = 84;
		constexpr int kWL_Flags = 88;
		constexpr int kWL_TexInfo = 92;
		constexpr int kWL_Owner = 96;

		struct Entity
		{
			// File order, duplicates kept (outputs repeat their key).
			std::vector<std::pair<std::string, std::string>> kv;
			std::string classname;
			bool hasOrigin;
			float origin[3];
		};

		struct State
		{
			bool loaded = false;
			std::string loadedMap;
			BSPFile::Header header = {};
			int64_t fileSize = 0;

			std::string entityRaw;
			std::vector<Entity> entities;

			// The lumps read raw, by lump id (see kRawLumps).
			std::vector<uint8_t> lump[kNumLumps];
			std::vector<uint8_t> worldlights; // LDR or HDR (LDR preferred), widened to the v1 record

			StaticProps staticProps;
			// The map whose file failed to load: one attempt per map, natives can run every tick.
			std::string failedMap;
		};

		State s_state;
		// s_state holding the current map's lumps, loaded on first use.
		State &G();

		bool IEquals(const char *a, const char *b)
		{
			while (*a && *b && std::tolower((unsigned char)*a) == std::tolower((unsigned char)*b))
			{
				++a;
				++b;
			}
			return *a == '\0' && *b == '\0';
		}

		void ParseEntities(const std::string &src, std::vector<Entity> &out)
		{
			out.clear();
			size_t i = 0;
			// As the engine's MapEntity_ParseToken.
			auto skipSpace = [&]()
			{
				while (i < src.size())
				{
					if ((unsigned char)src[i] <= ' ')
					{
						++i;
					}
					else if (src.compare(i, 2, "//") == 0)
					{
						i = (std::min)(src.find('\n', i), src.size());
					}
					else
					{
						break;
					}
				}
			};
			while (i < src.size())
			{
				while (i < src.size() && src[i] != '{')
				{
					++i;
				}
				if (i >= src.size())
				{
					break;
				}
				++i; // skip '{'
				Entity e;
				e.hasOrigin = false;
				e.origin[0] = e.origin[1] = e.origin[2] = 0;
				while (i < src.size() && src[i] != '}')
				{
					skipSpace();
					if (i < src.size() && src[i] == '}')
					{
						break;
					}
					if (i >= src.size() || src[i] != '"')
					{
						break;
					}
					++i;
					size_t kStart = i;
					while (i < src.size() && src[i] != '"')
					{
						++i;
					}
					if (i >= src.size())
					{
						break;
					}
					std::string key(src, kStart, i - kStart);
					++i; // closing "
					skipSpace();
					if (i >= src.size() || src[i] != '"')
					{
						break;
					}
					++i;
					size_t vStart = i;
					while (i < src.size() && src[i] != '"')
					{
						++i;
					}
					if (i >= src.size())
					{
						break;
					}
					std::string val(src, vStart, i - vStart);
					++i;
					if (IEquals(key.c_str(), "classname"))
					{
						// The first, as the engine reads it.
						if (e.classname.empty())
						{
							e.classname = val;
						}
					}
					else if (IEquals(key.c_str(), "origin"))
					{
						float x = 0, y = 0, z = 0;
						if (std::sscanf(val.c_str(), "%f %f %f", &x, &y, &z) >= 3)
						{
							e.origin[0] = x;
							e.origin[1] = y;
							e.origin[2] = z;
							e.hasOrigin = true;
						}
					}
					e.kv.emplace_back(std::move(key), std::move(val));
				}
				if (i < src.size())
				{
					++i; // skip '}'
				}
				out.push_back(std::move(e));
			}
		}

		// The last value under key: an entity spawns with each of its keys applied in turn.
		const std::string *SpawnValue(const Entity &e, const char *key)
		{
			for (auto p = e.kv.rbegin(); p != e.kv.rend(); ++p)
			{
				if (IEquals(p->first.c_str(), key))
				{
					return &p->second;
				}
			}
			return nullptr;
		}

		void SpawnFloats(const Entity &e, const char *key, float &x, float &y, float &z)
		{
			if (const std::string *v = SpawnValue(e, key))
			{
				std::sscanf(v->c_str(), "%f %f %f", &x, &y, &z);
			}
		}

		// nth value stored under key (0 = first). nullptr if the entity has fewer.
		const std::string *FindValue(const Entity &e, const char *key, int nth)
		{
			for (const auto &p : e.kv)
			{
				if (IEquals(p.first.c_str(), key) && nth-- == 0)
				{
					return &p.second;
				}
			}
			return nullptr;
		}
	} // namespace

	bool ReadLump(FILE *f, const char *what, int64_t offset, int len, std::vector<uint8_t> &out)
	{
		if (BSPFile::Read(f, offset, len, out))
		{
			return true;
		}
		SMHost::LogError("The current map's %s (%d bytes at %lld) can't be read, its natives have no data: is the .bsp cut short?", what, len,
						 (long long)offset);
		return false;
	}

	namespace
	{
		void ReadEntities(FILE *f)
		{
			std::vector<uint8_t> raw;
			BSPFile::Lump ents = s_state.header.LumpAt(LUMP_ENTITIES);
			if (ReadLump(f, "entity lump", ents.fileofs, ents.filelen, raw))
			{
				s_state.entityRaw.assign((const char *)raw.data(), raw.size());
				// Strip trailing null byte if present.
				while (!s_state.entityRaw.empty() && s_state.entityRaw.back() == '\0')
				{
					s_state.entityRaw.pop_back();
				}
				ParseEntities(s_state.entityRaw, s_state.entities);
			}
		}

		void ReadWorldlights(FILE *f)
		{
			// Worldlights: prefer LDR (most maps), fall back to HDR if no LDR.
			BSPFile::Lump wl = s_state.header.LumpAt(LUMP_WORLDLIGHTS_LDR);
			if (wl.filelen <= 0)
			{
				wl = s_state.header.LumpAt(LUMP_WORLDLIGHTS_HDR);
			}
			ReadLump(f, "worldlight lump", wl.fileofs, wl.filelen, s_state.worldlights);
			if (wl.version == 0)
			{
				// v0 lacks shadow_cast_offset (88B). Widen with that field zeroed, as the engine does.
				std::vector<uint8_t> wide(s_state.worldlights.size() / kSizeofWorldlightV0 * kSizeofWorldlight, 0);
				for (size_t i = 0; i < wide.size() / kSizeofWorldlight; ++i)
				{
					const uint8_t *src = s_state.worldlights.data() + i * kSizeofWorldlightV0;
					uint8_t *dst = wide.data() + i * kSizeofWorldlight;
					std::memcpy(dst, src, kWL_ShadowOffset);
					std::memcpy(dst + kWL_Cluster, src + kWL_ShadowOffset, kSizeofWorldlightV0 - kWL_ShadowOffset);
				}
				s_state.worldlights.swap(wide);
			}
		}
	} // namespace

	void Clear()
	{
		s_state = State();
	}

	bool Loaded()
	{
		return G().loaded;
	}

	const std::vector<uint8_t> &Lump(int id)
	{
		static const std::vector<uint8_t> none;
		return id >= 0 && id < kNumLumps ? G().lump[id] : none;
	}

	const BSPFile::Header *Header()
	{
		State &s = G();
		return s.loaded ? &s.header : nullptr;
	}

	int64_t FileSize()
	{
		State &s = G();
		return s.loaded ? s.fileSize : -1;
	}

	const StaticProps &CurrentStaticProps()
	{
		return G().staticProps;
	}

	const std::string &EntityRaw()
	{
		return G().entityRaw;
	}

	const char *LoadedMap()
	{
		State &s = G();
		return s.loaded ? s.loadedMap.c_str() : nullptr;
	}

	namespace
	{
		bool LoadFile(const char *mapname, const char *bspPath, char *err, size_t errLen)
		{
			Clear();

			FILE *f = std::fopen(bspPath, "rb");
			if (!f)
			{
				std::snprintf(err, errLen, "BSPLumps: fopen('%s') failed", bspPath);
				return false;
			}

			BSPFile::Header hdr;
			if (!BSPFile::ReadHeader(f, hdr))
			{
				std::snprintf(err, errLen, "BSPLumps: short read on header");
				std::fclose(f);
				return false;
			}

			int32_t ident = hdr.Ident();
			if (ident != BSPFile::kIdent)
			{
				std::snprintf(err, errLen, "BSPLumps: bad ident 0x%X (want VBSP)", ident);
				std::fclose(f);
				return false;
			}
			s_state.header = hdr;
			s_state.fileSize = BSPFile::Size(f);

			static const int kRawLumps[] = {
				LUMP_MODELS,
				LUMP_LEAFWATERDATA,
				LUMP_CUBEMAPS,
				LUMP_VERTEXES,
				LUMP_EDGES,
				LUMP_SURFEDGES,
				LUMP_FACES,
				LUMP_TEXINFO,
				LUMP_TEXDATA,
				LUMP_TEXDATA_STRING_TABLE,
				LUMP_TEXDATA_STRING_DATA,
				LUMP_LEAFS,
				LUMP_LEAFFACES,
				LUMP_DISPINFO,
				LUMP_DISP_VERTS,
			};
			// LZMA-compressed lumps would parse as garbage.
			auto compressed = [&](int id)
			{
				if (hdr.LumpAt(id).uncompressedLen == 0)
				{
					return false;
				}
				std::snprintf(err, errLen, "BSPLumps: '%s' has LZMA-compressed lumps (lump %d), which are not supported", bspPath, id);
				return true;
			};
			bool lzma = std::any_of(std::begin(kRawLumps), std::end(kRawLumps), compressed);
			for (int id : {LUMP_ENTITIES, LUMP_WORLDLIGHTS_LDR, LUMP_WORLDLIGHTS_HDR, LUMP_GAME_LUMP})
			{
				lzma = lzma || compressed(id);
			}
			if (lzma)
			{
				std::fclose(f);
				Clear();
				return false;
			}
			for (int id : kRawLumps)
			{
				BSPFile::Lump l = hdr.LumpAt(id);
				char what[16];
				std::snprintf(what, sizeof(what), "lump %d", id);
				ReadLump(f, what, l.fileofs, l.filelen, s_state.lump[id]);
			}

			ReadEntities(f);
			ReadWorldlights(f);

			if (const char *why = ParseStaticProps(f, hdr, s_state.staticProps))
			{
				SMHost::LogError("The current map's static props can't be parsed (%s), their natives have no data", why);
				s_state.staticProps = StaticProps();
			}

			std::fclose(f);

			s_state.loadedMap = mapname;
			s_state.loaded = true;
			return true;
		}

		// By name: a load between map end and the next map's LevelInit holds the previous map, which LevelInit drops again.
		State &G()
		{
			const char *mapname = SMHost::CurrentMap();
			if (!mapname || (s_state.loaded && s_state.loadedMap == mapname) || s_state.failedMap == mapname)
			{
				return s_state;
			}
			char bspPath[512];
			SMHost::BspPath(mapname, bspPath, sizeof(bspPath));
			char err[256] = {0};
			if (!LoadFile(mapname, bspPath, err, sizeof(err)))
			{
				SMHost::LogError("Lump load failed for '%s': %s", mapname, err);
				s_state.failedMap = mapname;
			}
			return s_state;
		}

		// Everything in State is empty or 0 while no file is loaded.
		int Count(const std::vector<uint8_t> &lump, int stride)
		{
			return (int)(lump.size() / stride);
		}

		const uint8_t *Record(const std::vector<uint8_t> &lump, int stride, int idx)
		{
			return idx >= 0 && idx < Count(lump, stride) ? lump.data() + (size_t)idx * stride : nullptr;
		}

		int Count(int id, int stride)
		{
			return Count(G().lump[id], stride);
		}

		const uint8_t *Record(int id, int stride, int idx)
		{
			return Record(G().lump[id], stride, idx);
		}

		bool Float3At(const uint8_t *record, int off, float out[3])
		{
			if (record)
			{
				ReadFloat3(record, off, out);
			}
			return record != nullptr;
		}

		const Entity *EntityAt(int idx)
		{
			const std::vector<Entity> &entities = G().entities;
			return idx >= 0 && idx < (int)entities.size() ? &entities[idx] : nullptr;
		}
	} // namespace

	int FileVersion()
	{
		return G().header.Version();
	}

	int MapRevision()
	{
		return G().header.Revision();
	}

	bool LumpInfo(int lumpId, int &outOffset, int &outLength, int &outVersion)
	{
		State &s = G();
		if (!s.loaded || lumpId < 0 || lumpId >= BSPFile::kNumLumps)
		{
			return false;
		}
		BSPFile::Lump l = s.header.LumpAt(lumpId);
		outOffset = l.fileofs;
		outLength = l.filelen;
		outVersion = l.version;
		return true;
	}

	bool HasLighting()
	{
		const BSPFile::Header &h = G().header;
		return h.LumpAt(LUMP_LIGHTING).filelen > 0 || h.LumpAt(LUMP_LIGHTING_HDR).filelen > 0;
	}

	// Entities
	int EntityRawCopy(char *buf, int maxlen)
	{
		const std::string &raw = G().entityRaw;
		return BSPUtil::CopyString(buf, maxlen, raw.data(), raw.size());
	}

	int EntityCount()
	{
		return (int)G().entities.size();
	}

	int EntityClassname(int idx, char *buf, int maxlen)
	{
		const Entity *e = EntityAt(idx);
		return e ? BSPUtil::CopyString(buf, maxlen, e->classname.data(), e->classname.size()) : BSPUtil::CopyString(buf, maxlen, "");
	}

	bool EntityOrigin(int idx, float out[3])
	{
		const Entity *e = EntityAt(idx);
		if (!e || !e->hasOrigin)
		{
			return false;
		}
		std::copy(e->origin, e->origin + 3, out);
		return true;
	}

	int EntityKeyValue(int idx, const char *key, char *buf, int maxlen, int nth)
	{
		const Entity *e = EntityAt(idx);
		const std::string *v = e && nth >= 0 ? FindValue(*e, key, nth) : nullptr;
		return v ? BSPUtil::CopyString(buf, maxlen, v->data(), v->size()) : BSPUtil::CopyString(buf, maxlen, "");
	}

	int EntityModelIndex(int idx)
	{
		const Entity *e = EntityAt(idx);
		const std::string *pv = e ? SpawnValue(*e, "model") : nullptr;
		if (!pv)
		{
			return -1;
		}
		const std::string &v = *pv;
		// Brush models are "*N", studio props are "models/....mdl".
		if (v.size() < 2 || v[0] != '*')
		{
			return -1;
		}
		char *end = nullptr;
		long n = std::strtol(v.c_str() + 1, &end, 10);
		if (end == v.c_str() + 1 || n < 0)
		{
			return -1;
		}
		return (int)n;
	}

	bool EntityBrushBounds(int idx, float mins[3], float maxs[3])
	{
		const uint8_t *m = Record(LUMP_MODELS, kSizeofModel, EntityModelIndex(idx));
		if (!m)
		{
			return false;
		}
		Vector lo(ReadF32(m, kModel_Mins), ReadF32(m, kModel_Mins + 4), ReadF32(m, kModel_Mins + 8));
		Vector hi(ReadF32(m, kModel_Maxs), ReadF32(m, kModel_Maxs + 4), ReadF32(m, kModel_Maxs + 8));
		float org[3] = {0.0f, 0.0f, 0.0f};
		EntityOrigin(idx, org);
		QAngle ang(0.0f, 0.0f, 0.0f);
		SpawnFloats(*EntityAt(idx), "angles", ang.x, ang.y, ang.z);
		if (ang.x != 0.0f || ang.y != 0.0f || ang.z != 0.0f)
		{
			matrix3x4_t xf;
			AngleMatrix(ang, Vector(org[0], org[1], org[2]), xf);
			TransformAABB(xf, Vector(lo), Vector(hi), lo, hi);
			org[0] = org[1] = org[2] = 0.0f;
		}
		for (int k = 0; k < 3; ++k)
		{
			mins[k] = lo[k] + org[k];
			maxs[k] = hi[k] + org[k];
		}
		return true;
	}

	// Texinfo + Texdata
	int TexInfoCount()
	{
		return Count(LUMP_TEXINFO, kSizeofTexInfo);
	}

	int TexInfoFlags(int idx)
	{
		const uint8_t *p = Record(LUMP_TEXINFO, kSizeofTexInfo, idx);
		return p ? ReadI32(p, kTexInfo_Flags) : 0;
	}

	int TexInfoTexData(int idx)
	{
		const uint8_t *p = Record(LUMP_TEXINFO, kSizeofTexInfo, idx);
		return p ? ReadI32(p, kTexInfo_TexData) : -1;
	}

	int TexDataCount()
	{
		return Count(LUMP_TEXDATA, kSizeofTexData);
	}

	int TexDataMaterialName(int texdataIdx, char *buf, int maxlen)
	{
		buf[0] = '\0';
		const uint8_t *p = Record(LUMP_TEXDATA, kSizeofTexData, texdataIdx);
		const uint8_t *entry = p ? Record(LUMP_TEXDATA_STRING_TABLE, 4, ReadI32(p, kTexData_NameStringTableID)) : nullptr;
		if (!entry)
		{
			return 0;
		}
		const std::vector<uint8_t> &strings = G().lump[LUMP_TEXDATA_STRING_DATA];
		int offset = ReadI32(entry, 0);
		if (offset < 0 || (size_t)offset >= strings.size())
		{
			return 0;
		}
		return BSPUtil::CopyString(buf, maxlen, (const char *)strings.data() + offset, strings.size() - offset);
	}

	bool TexDataReflectivity(int texdataIdx, float out[3])
	{
		return Float3At(Record(LUMP_TEXDATA, kSizeofTexData, texdataIdx), kTexData_Reflectivity, out);
	}

	// Leaf water data
	int LeafWaterCount()
	{
		return Count(LUMP_LEAFWATERDATA, kSizeofLeafWater);
	}

	bool LeafWaterData(int idx, float &surfaceZ, float &minZ, int &surfaceTexInfo)
	{
		const uint8_t *p = Record(LUMP_LEAFWATERDATA, kSizeofLeafWater, idx);
		surfaceZ = p ? ReadF32(p, kLeafWater_SurfaceZ) : 0.0f;
		minZ = p ? ReadF32(p, kLeafWater_MinZ) : 0.0f;
		surfaceTexInfo = p ? ReadI16(p, kLeafWater_TexInfo) : -1;
		return p != nullptr;
	}

	float WaterSurfaceZAt(const float pos[3])
	{
		// Z-band heuristic (the lump has no XY bounds):
		// of the water bodies whose [minZ, surfaceZ] contains pos.z, return the lowest surface.
		// BSPUtil::kNoHit if none.
		int n = LeafWaterCount();
		float best = BSPUtil::kNoHit;
		for (int i = 0; i < n; ++i)
		{
			float surfaceZ, minZ;
			int ti;
			if (!LeafWaterData(i, surfaceZ, minZ, ti))
			{
				continue;
			}
			if (pos[2] < minZ || pos[2] > surfaceZ)
			{
				continue;
			}
			if (best == BSPUtil::kNoHit || surfaceZ < best)
			{
				best = surfaceZ;
			}
		}
		return best;
	}

	// Cubemaps
	int CubemapCount()
	{
		return Count(LUMP_CUBEMAPS, kSizeofCubemap);
	}

	namespace
	{
		// origin stored as int[3]; cast to float for caller
		void ReadCubemapOrigin(const uint8_t *cubemap, float out[3])
		{
			for (int k = 0; k < 3; ++k)
			{
				out[k] = (float)ReadI32(cubemap, kCubemap_Origin + 4 * k);
			}
		}
	} // namespace

	bool CubemapOrigin(int idx, float out[3])
	{
		const uint8_t *p = Record(LUMP_CUBEMAPS, kSizeofCubemap, idx);
		if (p)
		{
			ReadCubemapOrigin(p, out);
		}
		return p != nullptr;
	}

	int CubemapSize(int idx)
	{
		const uint8_t *p = Record(LUMP_CUBEMAPS, kSizeofCubemap, idx);
		return p ? ReadU8(p, kCubemap_Size) : -1;
	}

	// Edges
	int EdgeCount()
	{
		return Count(LUMP_EDGES, kSizeofEdge);
	}

	bool EdgeVertices(int idx, int &v0, int &v1)
	{
		const uint8_t *p = Record(LUMP_EDGES, kSizeofEdge, idx);
		if (!p)
		{
			return false;
		}
		v0 = (int)ReadU16(p, 0);
		v1 = (int)ReadU16(p, 2);
		return true;
	}

	// Surfedges
	int SurfedgeCount()
	{
		return Count(LUMP_SURFEDGES, kSizeofSurfedge);
	}

	int Surfedge(int idx)
	{
		const uint8_t *p = Record(LUMP_SURFEDGES, kSizeofSurfedge, idx);
		return p ? ReadI32(p, 0) : 0;
	}

	int SurfedgeVertex(int idx)
	{
		const uint8_t *p = Record(LUMP_SURFEDGES, kSizeofSurfedge, idx);
		if (!p)
		{
			return -1;
		}
		int se = ReadI32(p, 0);
		const uint8_t *edge = Record(LUMP_EDGES, kSizeofEdge, se == INT_MIN ? -1 : std::abs(se));
		// Positive surfedge = forward (v[0] is the start vertex).
		// Negative surfedge = backward (v[1] is the start vertex).
		return edge ? (int)ReadU16(edge, se >= 0 ? 0 : 2) : -1;
	}

	// Vertexes
	int VertexCount()
	{
		return Count(LUMP_VERTEXES, kSizeofVertex);
	}

	bool VertexPos(int idx, float out[3])
	{
		return Float3At(Record(LUMP_VERTEXES, kSizeofVertex, idx), 0, out);
	}

	// Faces
	int FaceCount()
	{
		return Count(LUMP_FACES, kSizeofFace);
	}

	namespace
	{
		const uint8_t *FacePtr(int idx)
		{
			return Record(LUMP_FACES, kSizeofFace, idx);
		}
	} // namespace

	int FacePlaneIndex(int idx)
	{
		const uint8_t *p = FacePtr(idx);
		return p ? (int)ReadU16(p, kFace_PlaneNum) : -1;
	}

	int FaceFirstEdge(int idx)
	{
		const uint8_t *p = FacePtr(idx);
		return p ? ReadI32(p, kFace_FirstEdge) : -1;
	}

	int FaceEdgeCount(int idx)
	{
		const uint8_t *p = FacePtr(idx);
		return p ? (int)ReadI16(p, kFace_NumEdges) : -1;
	}

	int FaceTexInfo(int idx)
	{
		const uint8_t *p = FacePtr(idx);
		return p ? (int)ReadI16(p, kFace_TexInfo) : -1;
	}

	int FaceDispInfo(int idx)
	{
		const uint8_t *p = FacePtr(idx);
		return p ? (int)ReadI16(p, kFace_DispInfo) : -1;
	}

	float FaceArea(int idx)
	{
		const uint8_t *p = FacePtr(idx);
		return p ? ReadF32(p, kFace_Area) : 0.0f;
	}

	bool FaceLightStyles(int idx, uint8_t out[4])
	{
		const uint8_t *p = FacePtr(idx);
		if (!p)
		{
			return false;
		}
		out[0] = ReadU8(p, kFace_Styles + 0);
		out[1] = ReadU8(p, kFace_Styles + 1);
		out[2] = ReadU8(p, kFace_Styles + 2);
		out[3] = ReadU8(p, kFace_Styles + 3);
		return true;
	}

	int FaceOrigFace(int idx)
	{
		const uint8_t *p = FacePtr(idx);
		return p ? ReadI32(p, kFace_OrigFace) : -1;
	}

	int FaceLightOfs(int idx)
	{
		const uint8_t *p = FacePtr(idx);
		return p ? ReadI32(p, kFace_LightOfs) : -1;
	}

	bool FaceCentroid(int faceIdx, float out[3])
	{
		int first = FaceFirstEdge(faceIdx);
		int num = first >= 0 && first < SurfedgeCount() ? FaceEdgeCount(faceIdx) : 0;
		float sum[3] = {0, 0, 0};
		int count = 0;
		for (int i = 0; i < num; ++i)
		{
			float v[3];
			if (VertexPos(SurfedgeVertex(first + i), v))
			{
				sum[0] += v[0];
				sum[1] += v[1];
				sum[2] += v[2];
				++count;
			}
		}
		out[0] = out[1] = out[2] = 0.0f;
		if (count == 0)
		{
			return false;
		}
		for (int k = 0; k < 3; ++k)
		{
			out[k] = sum[k] / (float)count;
		}
		return true;
	}

	int NearestCubemap(const float pos[3], float maxDist)
	{
		int count = CubemapCount();
		const uint8_t *cubemaps = G().lump[LUMP_CUBEMAPS].data();
		return NearestOrigin(count, pos, maxDist, [cubemaps](int i, float out[3]) { ReadCubemapOrigin(cubemaps + (size_t)i * kSizeofCubemap, out); });
	}

	int FindEntityByKeyValue(const char *key, const char *value, int startIdx)
	{
		State &s = G();
		int count = (int)s.entities.size();
		for (int i = (startIdx < 0 ? 0 : startIdx); i < count; ++i)
		{
			for (const auto &p : s.entities[i].kv)
			{
				if (IEquals(p.first.c_str(), key) && p.second == value)
				{
					return i;
				}
			}
		}
		return -1;
	}

	namespace
	{
		// Same rules as the engine's Matcher_NamesMatch.
		bool NameMatches(const char *query, const char *name)
		{
			while (*name && *query && std::tolower((unsigned char)*name) == std::tolower((unsigned char)*query))
			{
				++name;
				++query;
			}
			return (*query == '\0' && *name == '\0') || *query == '*';
		}

		int FindEntityByName(const char *name)
		{
			State &s = G();
			int count = (int)s.entities.size();
			for (int i = 0; i < count; ++i)
			{
				const std::string *targetname = SpawnValue(s.entities[i], "targetname");
				if (targetname && NameMatches(name, targetname->c_str()))
				{
					return i;
				}
			}
			return -1;
		}
	} // namespace

	bool TriggerPushVelocity(int idx, float vel[3])
	{
		const Entity *e = EntityAt(idx);
		if (!e || !IEquals(e->classname.c_str(), "trigger_push"))
		{
			return false;
		}
		QAngle pushdir(0.0f, 0.0f, 0.0f);
		SpawnFloats(*e, "pushdir", pushdir.x, pushdir.y, pushdir.z);
		const std::string *speedValue = SpawnValue(*e, "speed");
		float speed = speedValue ? (float)std::atof(speedValue->c_str()) : 0.0f;
		if (speed == 0.0f)
		{
			speed = 100.0f;
		}
		Vector dir;
		AngleVectors(pushdir, &dir);
		for (int k = 0; k < 3; ++k)
		{
			vel[k] = dir[k] * speed;
		}
		return true;
	}

	bool EntityTargetOrigin(int idx, float origin[3])
	{
		const Entity *e = EntityAt(idx);
		const std::string *target = e ? SpawnValue(*e, "target") : nullptr;
		if (!target || target->empty())
		{
			return false;
		}
		int dest = FindEntityByName(target->c_str());
		return dest >= 0 && EntityOrigin(dest, origin);
	}

	// LeafFaces
	int LeafFaceTableCount()
	{
		return Count(LUMP_LEAFFACES, 2);
	}

	namespace
	{
		const uint8_t *LeafPtr(int leafIdx)
		{
			return Record(LUMP_LEAFS, G().header.LumpAt(LUMP_LEAFS).version == 0 ? kSizeofLeafV0 : kSizeofLeaf, leafIdx);
		}
	} // namespace

	int LeafFaces(int leafIdx, const uint16_t *&list)
	{
		const uint8_t *leaf = LeafPtr(leafIdx);
		if (!leaf)
		{
			return -1;
		}
		int first = ReadU16(leaf, kLeaf_FirstLeafFace);
		int n = (std::min)((int)ReadU16(leaf, kLeaf_NumLeafFaces), LeafFaceTableCount() - first);
		list = n > 0 ? reinterpret_cast<const uint16_t *>(G().lump[LUMP_LEAFFACES].data()) + first : nullptr;
		return (std::max)(n, 0);
	}

	// Worldlights
	int WorldlightCount()
	{
		return Count(G().worldlights, kSizeofWorldlight);
	}

	namespace
	{
		const uint8_t *WLPtr(int idx)
		{
			return Record(G().worldlights, kSizeofWorldlight, idx);
		}

		// A worldlight field at off: a vector (false when idx is invalid), a float (0 then), an index or enum (-1 then).
		bool WLVec(int idx, int off, float out[3])
		{
			return Float3At(WLPtr(idx), off, out);
		}

		float WLFloat(int idx, int off)
		{
			const uint8_t *p = WLPtr(idx);
			return p ? ReadF32(p, off) : 0.0f;
		}

		int WLInt(int idx, int off)
		{
			const uint8_t *p = WLPtr(idx);
			return p ? ReadI32(p, off) : -1;
		}
	} // namespace

	bool WorldlightOrigin(int idx, float out[3])
	{
		return WLVec(idx, kWL_Origin, out);
	}

	bool WorldlightIntensity(int idx, float out[3])
	{
		return WLVec(idx, kWL_Intensity, out);
	}

	bool WorldlightNormal(int idx, float out[3])
	{
		return WLVec(idx, kWL_Normal, out);
	}

	bool WorldlightShadowCastOffset(int idx, float out[3])
	{
		return WLVec(idx, kWL_ShadowOffset, out);
	}

	int WorldlightType(int idx)
	{
		return WLInt(idx, kWL_Type);
	}

	int WorldlightStyle(int idx)
	{
		return WLInt(idx, kWL_Style);
	}

	int WorldlightCluster(int idx)
	{
		return WLInt(idx, kWL_Cluster);
	}

	int WorldlightFlags(int idx)
	{
		const uint8_t *p = WLPtr(idx);
		return p ? ReadI32(p, kWL_Flags) : 0;
	}

	int WorldlightTexInfo(int idx)
	{
		return WLInt(idx, kWL_TexInfo);
	}

	int WorldlightOwner(int idx)
	{
		return WLInt(idx, kWL_Owner);
	}

	float WorldlightStopDot(int idx)
	{
		return WLFloat(idx, kWL_StopDot);
	}

	float WorldlightStopDot2(int idx)
	{
		return WLFloat(idx, kWL_StopDot2);
	}

	float WorldlightExponent(int idx)
	{
		return WLFloat(idx, kWL_Exponent);
	}

	float WorldlightRadius(int idx)
	{
		return WLFloat(idx, kWL_Radius);
	}

	float WorldlightConstantAttn(int idx)
	{
		return WLFloat(idx, kWL_ConstantAttn);
	}

	float WorldlightLinearAttn(int idx)
	{
		return WLFloat(idx, kWL_LinearAttn);
	}

	float WorldlightQuadraticAttn(int idx)
	{
		return WLFloat(idx, kWL_QuadraticAttn);
	}
} // namespace BSPLumps
