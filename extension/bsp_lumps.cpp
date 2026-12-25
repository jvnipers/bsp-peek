#include "bsp_lumps.h"
#include "bsp_file.h"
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

		// Game lump directory: int count, then dgamelump_t[count] (16B each).
		//   int id; uint16 flags; uint16 version; int fileofs; int filelen
		// fileofs is an ABSOLUTE offset into the .bsp file.
		constexpr int kSizeofGameLumpEntry = 16;
		// GAMELUMP_STATIC_PROPS = 'sprp' multichar int (engine: id == this constant).
		constexpr int kGameLumpSprp = ('s' << 24) | ('p' << 16) | ('r' << 8) | ('p');
		constexpr int kGameLump_Id = 0;
		constexpr int kGameLump_Flags = 4; // uint16, bit 0 = GAMELUMPFLAG_COMPRESSED
		constexpr int kGameLump_Version = 6;
		constexpr int kGameLump_FileOfs = 8;
		constexpr int kGameLump_FileLen = 12;

		// Static prop dict entry = char m_Name[128].
		constexpr int kStaticPropNameLen = 128;
		// StaticPropLump_t field offsets. The prefix is identical for versions >= 4.
		// Later fields appeared incrementally (skin/fades v4, lighting origin v4-6, forced fade scale v5, flagsEx v10)
		// and are read only when the stride covers them.
		constexpr int kSP_Origin = 0;
		constexpr int kSP_Angles = 12;
		constexpr int kSP_PropType = 24;
		constexpr int kSP_FirstLeaf = 26;
		constexpr int kSP_LeafCount = 28;
		constexpr int kSP_Solid = 30;
		constexpr int kSP_Flags = 31;
		constexpr int kSP_PrefixBytes = 32;
		constexpr int kSP_Skin = 32;            // int
		constexpr int kSP_FadeMinDist = 36;     // float
		constexpr int kSP_FadeMaxDist = 40;     // float
		constexpr int kSP_LightingOrigin = 44;  // Vector (12B)
		constexpr int kSP_ForcedFadeScale = 56; // float (v5+)
		constexpr int kSP_FlagsEx = 72;         // int (v10+)
		constexpr int kSP_Scale = 76;           // float (v11+)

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

		// Parsed static prop (sprp game lump).
		// Fields past the stable prefix are 0 on older lump versions whose stride doesn't cover them.
		struct StaticProp
		{
			float origin[3];
			float angles[3];
			uint16_t propType;  // index into staticPropNames
			uint16_t firstLeaf; // index into staticPropLeafs
			uint16_t leafCount;
			uint8_t solid; // SOLID_* (6 = VPHYSICS, 2 = BBOX, 0 = none)
			uint8_t flags;
			int32_t skin;
			float fadeMinDist;
			float fadeMaxDist;
			float lightingOrigin[3];
			float forcedFadeScale;
			int32_t flagsEx;
			float scale; // 1 before v11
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

			// Static props (sprp game lump), parsed into structs at load.
			int staticPropVersion = 0;
			std::vector<std::string> staticPropNames; // dict (model paths)
			std::vector<uint16_t> staticPropLeafs;    // flat leaf-index pool
			std::vector<StaticProp> staticProps;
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
					// skip whitespace
					while (i < src.size() && (src[i] == ' ' || src[i] == '\t' || src[i] == '\n' || src[i] == '\r'))
					{
						++i;
					}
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
					while (i < src.size() && (src[i] == ' ' || src[i] == '\t'))
					{
						++i;
					}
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

		// nth value stored under key (0 = first). nullptr if the entity has fewer.
		const std::string *FindValue(const Entity &e, const char *key, int nth = 0)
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

		// BSPFile::Read, logging a failure.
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

		// Parse the sprp game lump (static props) from the open BSP file.
		// Blob layout: int dictCount, char[128] names[dictCount], int leafCount, uint16 leafs[leafCount], int propCount, StaticPropLump_t[propCount].
		// Prop struct size varies by version, so derive the stride from the blob size and read only the version-stable prefix.
		// Returns why it can't be parsed, else nullptr (ReadLump logs its own).
		const char *ParseStaticProps(FILE *f)
		{
			BSPFile::Lump gl = s_state.header.LumpAt(LUMP_GAME_LUMP);
			if (gl.filelen < 4)
			{
				return nullptr;
			}
			// The directory alone: filelen covers the game lumps' data too.
			std::vector<uint8_t> dir;
			if (!ReadLump(f, "game lump directory", gl.fileofs, 4, dir))
			{
				return nullptr;
			}
			int count = ReadI32(dir.data(), 0);
			if (count < 0 || count > (gl.filelen - 4) / kSizeofGameLumpEntry)
			{
				return "bad game lump count";
			}
			if (!ReadLump(f, "game lump directory", gl.fileofs + (int64_t)4, count * kSizeofGameLumpEntry, dir))
			{
				return nullptr;
			}

			int sprpOfs = -1, sprpLen = 0, sprpVer = 0;
			for (int i = 0; i < count; ++i)
			{
				int base = i * kSizeofGameLumpEntry;
				// GameLumpId_t is a multichar int.
				// Compare it the way the engine does (id == GAMELUMP_STATIC_PROPS), not the on-disk bytes in name order.
				int id = ReadI32(dir.data(), base + kGameLump_Id);
				if (id == kGameLumpSprp)
				{
					if (ReadU16(dir.data(), base + kGameLump_Flags) & 1)
					{
						return "LZMA-compressed";
					}
					sprpVer = ReadU16(dir.data(), base + kGameLump_Version);
					sprpOfs = ReadI32(dir.data(), base + kGameLump_FileOfs);
					sprpLen = ReadI32(dir.data(), base + kGameLump_FileLen);
					break;
				}
			}
			if (sprpOfs < 0)
			{
				return nullptr;
			}
			if (sprpLen < 12)
			{
				return "too short";
			}

			std::vector<uint8_t> b;
			if (!ReadLump(f, "static props", sprpOfs, sprpLen, b))
			{
				return nullptr;
			}

			size_t p = 0;
			int dictCount = ReadI32(b.data(), p);
			p += 4;
			if (dictCount < 0 || (size_t)dictCount > (b.size() - p - 8) / kStaticPropNameLen)
			{
				return "bad model count";
			}
			s_state.staticPropNames.reserve(dictCount);
			for (int i = 0; i < dictCount; ++i)
			{
				const char *name = (const char *)b.data() + p;
				size_t n = 0;
				while (n < (size_t)kStaticPropNameLen && name[n] != '\0')
				{
					++n;
				}
				s_state.staticPropNames.emplace_back(name, n);
				p += kStaticPropNameLen;
			}

			int leafCount = ReadI32(b.data(), p);
			p += 4;
			if (leafCount < 0 || (size_t)leafCount > (b.size() - p - 4) / 2)
			{
				return "bad leaf count";
			}
			s_state.staticPropLeafs.reserve(leafCount);
			for (int i = 0; i < leafCount; ++i)
			{
				s_state.staticPropLeafs.push_back(ReadU16(b.data(), p));
				p += 2;
			}

			int propCount = ReadI32(b.data(), p);
			p += 4;
			if (propCount == 0)
			{
				return nullptr;
			}
			// Guards a corrupt count: a real prop array can't exceed the remaining blob at the minimum struct size.
			if (propCount < 0 || (size_t)propCount > (b.size() - p) / kSP_PrefixBytes)
			{
				return "bad prop count";
			}

			// The per-prop stride, which must fill the remaining bytes exactly: as they are, or after a leading 4-byte field
			// (some CSGO versions prepend an unknown int before the prop array). The version's own stride first:
			// with 1, 2 or 4 props both layouts divide.
			size_t poolStart = p, poolBytes = b.size() - p;
			int known = sprpVer == 10 ? 76 : (sprpVer == 11 ? 80 : 0), stride = 0;
			for (size_t skip : {0, 4})
			{
				if (known && poolBytes >= skip && poolBytes - skip == (size_t)propCount * known)
				{
					poolStart = p + skip;
					stride = known;
					break;
				}
			}
			for (size_t skip : {0, 4})
			{
				if (!stride && poolBytes >= skip && (poolBytes - skip) % (size_t)propCount == 0
					&& (poolBytes - skip) / (size_t)propCount >= (size_t)kSP_PrefixBytes)
				{
					poolStart = p + skip;
					stride = (int)((poolBytes - skip) / (size_t)propCount);
				}
			}
			if (stride == 0)
			{
				return "unknown prop size";
			}

			s_state.staticPropVersion = sprpVer;
			s_state.staticProps.reserve(propCount);
			for (int i = 0; i < propCount; ++i)
			{
				size_t off = poolStart + (size_t)i * stride;
				if (off + kSP_PrefixBytes > b.size())
				{
					break;
				}
				const uint8_t *q = b.data() + off;
				StaticProp sp;
				ReadFloat3(q, kSP_Origin, sp.origin);
				ReadFloat3(q, kSP_Angles, sp.angles);
				sp.propType = ReadU16(q, kSP_PropType);
				sp.firstLeaf = ReadU16(q, kSP_FirstLeaf);
				sp.leafCount = ReadU16(q, kSP_LeafCount);
				sp.solid = ReadU8(q, kSP_Solid);
				sp.flags = ReadU8(q, kSP_Flags);
				// Fields past the prefix: read only when the per-prop stride covers them.
				sp.skin = (stride >= kSP_Skin + 4) ? ReadI32(q, kSP_Skin) : 0;
				sp.fadeMinDist = (stride >= kSP_FadeMinDist + 4) ? ReadF32(q, kSP_FadeMinDist) : 0.0f;
				sp.fadeMaxDist = (stride >= kSP_FadeMaxDist + 4) ? ReadF32(q, kSP_FadeMaxDist) : 0.0f;
				if (stride >= kSP_LightingOrigin + 12)
				{
					ReadFloat3(q, kSP_LightingOrigin, sp.lightingOrigin);
				}
				else
				{
					sp.lightingOrigin[0] = sp.lightingOrigin[1] = sp.lightingOrigin[2] = 0.0f;
				}
				sp.forcedFadeScale = (stride >= kSP_ForcedFadeScale + 4) ? ReadF32(q, kSP_ForcedFadeScale) : 0.0f;
				sp.flagsEx = (stride >= kSP_FlagsEx + 4) ? ReadI32(q, kSP_FlagsEx) : 0;
				sp.scale = (sprpVer >= 11 && stride >= kSP_Scale + 4) ? ReadF32(q, kSP_Scale) : 1.0f;
				s_state.staticProps.push_back(sp);
			}
			return nullptr;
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
		State &s = G();
		static const std::vector<uint8_t> none;
		return s.loaded && id >= 0 && id < kNumLumps ? s.lump[id] : none;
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

	const std::string &EntityRaw()
	{
		return G().entityRaw;
	}

	bool IsLoaded(const char *mapname)
	{
		State &s = G();
		return s.loaded && mapname && s.loadedMap == mapname;
	}

	const char *LoadedMap()
	{
		State &s = G();
		return s.loaded ? s.loadedMap.c_str() : nullptr;
	}

	static bool LoadFile(const char *mapname, const char *bspPath, char *err, size_t errLen)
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

		std::vector<uint8_t> raw;
		BSPFile::Lump ents = hdr.LumpAt(LUMP_ENTITIES);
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

		// Worldlights: prefer LDR (most maps), fall back to HDR if no LDR.
		BSPFile::Lump wl = hdr.LumpAt(LUMP_WORLDLIGHTS_LDR);
		if (wl.filelen <= 0)
		{
			wl = hdr.LumpAt(LUMP_WORLDLIGHTS_HDR);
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

		// Static props (sprp game lump).
		// Reads sub-blobs at their own absolute offsets.
		if (const char *why = ParseStaticProps(f))
		{
			SMHost::LogError("The current map's static props can't be parsed (%s), their natives have no data", why);
			s_state.staticPropNames.clear();
			s_state.staticPropLeafs.clear();
		}

		std::fclose(f);

		s_state.loadedMap = mapname ? mapname : "";
		s_state.loaded = true;
		return true;
	}

	namespace
	{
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
	} // namespace

	int FileVersion()
	{
		State &s = G();
		return s.loaded ? s.header.Version() : 0;
	}

	int MapRevision()
	{
		State &s = G();
		return s.loaded ? s.header.Revision() : 0;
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
		State &s = G();
		if (!s.loaded)
		{
			return false;
		}
		return s.header.LumpAt(LUMP_LIGHTING).filelen > 0 || s.header.LumpAt(LUMP_LIGHTING_HDR).filelen > 0;
	}

	// Entities
	int EntityRawCopy(char *buf, int maxlen)
	{
		State &s = G();
		if (!buf || maxlen <= 0)
		{
			return 0;
		}
		if (!s.loaded)
		{
			buf[0] = '\0';
			return 0;
		}
		return BSPUtil::CopyString(buf, maxlen, s.entityRaw.data(), s.entityRaw.size());
	}

	int EntityCount()
	{
		State &s = G();
		return s.loaded ? (int)s.entities.size() : 0;
	}

	int EntityClassname(int idx, char *buf, int maxlen)
	{
		State &s = G();
		if (!buf || maxlen <= 0)
		{
			return 0;
		}
		buf[0] = '\0';
		if (!s.loaded || idx < 0 || idx >= (int)s.entities.size())
		{
			return 0;
		}
		const std::string &c = s.entities[idx].classname;
		return BSPUtil::CopyString(buf, maxlen, c.data(), c.size());
	}

	bool EntityOrigin(int idx, float out[3])
	{
		State &s = G();
		if (!s.loaded || idx < 0 || idx >= (int)s.entities.size())
		{
			return false;
		}
		const Entity &e = s.entities[idx];
		if (!e.hasOrigin)
		{
			return false;
		}
		out[0] = e.origin[0];
		out[1] = e.origin[1];
		out[2] = e.origin[2];
		return true;
	}

	int EntityKeyValue(int idx, const char *key, char *buf, int maxlen, int nth)
	{
		State &s = G();
		if (!buf || maxlen <= 0)
		{
			return 0;
		}
		buf[0] = '\0';
		if (!s.loaded || idx < 0 || idx >= (int)s.entities.size() || !key || nth < 0)
		{
			return 0;
		}
		const std::string *pv = FindValue(s.entities[idx], key, nth);
		if (!pv)
		{
			return 0;
		}
		return BSPUtil::CopyString(buf, maxlen, pv->data(), pv->size());
	}

	int EntityModelIndex(int idx)
	{
		State &s = G();
		if (!s.loaded || idx < 0 || idx >= (int)s.entities.size())
		{
			return -1;
		}
		const std::string *pv = FindValue(s.entities[idx], "model");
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
		State &s = G();
		int model = EntityModelIndex(idx);
		if (model < 0 || (size_t)model >= s.lump[LUMP_MODELS].size() / kSizeofModel)
		{
			return false;
		}
		const uint8_t *m = s.lump[LUMP_MODELS].data() + (size_t)model * kSizeofModel;
		Vector lo(ReadF32(m, kModel_Mins), ReadF32(m, kModel_Mins + 4), ReadF32(m, kModel_Mins + 8));
		Vector hi(ReadF32(m, kModel_Maxs), ReadF32(m, kModel_Maxs + 4), ReadF32(m, kModel_Maxs + 8));
		float org[3] = {0.0f, 0.0f, 0.0f};
		EntityOrigin(idx, org);
		QAngle ang(0.0f, 0.0f, 0.0f);
		char buf[64];
		if (EntityKeyValue(idx, "angles", buf, sizeof(buf)) > 0)
		{
			std::sscanf(buf, "%f %f %f", &ang.x, &ang.y, &ang.z);
		}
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
		State &s = G();
		return s.loaded ? (int)(s.lump[LUMP_TEXINFO].size() / kSizeofTexInfo) : 0;
	}

	int TexInfoFlags(int idx)
	{
		if (idx < 0 || idx >= TexInfoCount())
		{
			return 0;
		}
		return ReadI32(G().lump[LUMP_TEXINFO].data() + (size_t)idx * kSizeofTexInfo, kTexInfo_Flags);
	}

	int TexInfoTexData(int idx)
	{
		if (idx < 0 || idx >= TexInfoCount())
		{
			return -1;
		}
		return ReadI32(G().lump[LUMP_TEXINFO].data() + (size_t)idx * kSizeofTexInfo, kTexInfo_TexData);
	}

	int TexDataCount()
	{
		State &s = G();
		return s.loaded ? (int)(s.lump[LUMP_TEXDATA].size() / kSizeofTexData) : 0;
	}

	int TexDataMaterialName(int texdataIdx, char *buf, int maxlen)
	{
		State &s = G();
		if (!buf || maxlen <= 0)
		{
			return 0;
		}
		buf[0] = '\0';
		if (texdataIdx < 0 || texdataIdx >= TexDataCount())
		{
			return 0;
		}
		int nameStringTableID = ReadI32(s.lump[LUMP_TEXDATA].data() + (size_t)texdataIdx * kSizeofTexData, kTexData_NameStringTableID);
		if (nameStringTableID < 0 || (size_t)nameStringTableID >= s.lump[LUMP_TEXDATA_STRING_TABLE].size() / 4)
		{
			return 0;
		}
		int32_t stringOffset = ReadI32(s.lump[LUMP_TEXDATA_STRING_TABLE].data(), nameStringTableID * 4);
		if (stringOffset < 0 || (size_t)stringOffset >= s.lump[LUMP_TEXDATA_STRING_DATA].size())
		{
			return 0;
		}
		return BSPUtil::CopyString(buf, maxlen, (const char *)s.lump[LUMP_TEXDATA_STRING_DATA].data() + stringOffset,
								   s.lump[LUMP_TEXDATA_STRING_DATA].size() - (size_t)stringOffset);
	}

	bool TexDataReflectivity(int texdataIdx, float out[3])
	{
		if (texdataIdx < 0 || texdataIdx >= TexDataCount())
		{
			return false;
		}
		ReadFloat3(G().lump[LUMP_TEXDATA].data() + (size_t)texdataIdx * kSizeofTexData, kTexData_Reflectivity, out);
		return true;
	}

	// Leaf water data
	int LeafWaterCount()
	{
		State &s = G();
		if (!s.loaded || s.lump[LUMP_LEAFWATERDATA].empty())
		{
			return 0;
		}
		return (int)(s.lump[LUMP_LEAFWATERDATA].size() / kSizeofLeafWater);
	}

	bool LeafWaterData(int idx, float &surfaceZ, float &minZ, int &surfaceTexInfo)
	{
		surfaceZ = minZ = 0.0f;
		surfaceTexInfo = -1;
		if (idx < 0 || idx >= LeafWaterCount())
		{
			return false;
		}
		const uint8_t *p = G().lump[LUMP_LEAFWATERDATA].data() + (size_t)idx * kSizeofLeafWater;
		surfaceZ = ReadF32(p, kLeafWater_SurfaceZ);
		minZ = ReadF32(p, kLeafWater_MinZ);
		surfaceTexInfo = ReadI16(p, kLeafWater_TexInfo);
		return true;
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
		State &s = G();
		return s.loaded ? (int)(s.lump[LUMP_CUBEMAPS].size() / kSizeofCubemap) : 0;
	}

	// origin stored as int[3]; cast to float for caller
	static void ReadCubemapOrigin(const uint8_t *cubemap, float out[3])
	{
		for (int k = 0; k < 3; ++k)
		{
			out[k] = (float)ReadI32(cubemap, kCubemap_Origin + 4 * k);
		}
	}

	bool CubemapOrigin(int idx, float out[3])
	{
		if (idx < 0 || idx >= CubemapCount())
		{
			return false;
		}
		ReadCubemapOrigin(G().lump[LUMP_CUBEMAPS].data() + (size_t)idx * kSizeofCubemap, out);
		return true;
	}

	int CubemapSize(int idx)
	{
		if (idx < 0 || idx >= CubemapCount())
		{
			return -1;
		}
		return ReadU8(G().lump[LUMP_CUBEMAPS].data() + (size_t)idx * kSizeofCubemap, kCubemap_Size);
	}

	// Edges
	int EdgeCount()
	{
		State &s = G();
		return s.loaded ? (int)(s.lump[LUMP_EDGES].size() / kSizeofEdge) : 0;
	}

	bool EdgeVertices(int idx, int &v0, int &v1)
	{
		if (idx < 0 || idx >= EdgeCount())
		{
			return false;
		}
		const uint8_t *p = G().lump[LUMP_EDGES].data() + (size_t)idx * kSizeofEdge;
		v0 = (int)ReadU16(p, 0);
		v1 = (int)ReadU16(p, 2);
		return true;
	}

	// Surfedges
	int SurfedgeCount()
	{
		State &s = G();
		return s.loaded ? (int)(s.lump[LUMP_SURFEDGES].size() / kSizeofSurfedge) : 0;
	}

	int Surfedge(int idx)
	{
		if (idx < 0 || idx >= SurfedgeCount())
		{
			return 0;
		}
		return ReadI32(G().lump[LUMP_SURFEDGES].data(), idx * kSizeofSurfedge);
	}

	int SurfedgeVertex(int idx)
	{
		State &s = G();
		if (idx < 0 || idx >= SurfedgeCount())
		{
			return -1;
		}
		int se = ReadI32(s.lump[LUMP_SURFEDGES].data(), idx * kSizeofSurfedge);
		int edgeIdx = se >= 0 ? se : (se == INT_MIN ? -1 : -se);
		if (edgeIdx < 0 || edgeIdx >= EdgeCount())
		{
			return -1;
		}
		const uint8_t *p = s.lump[LUMP_EDGES].data() + (size_t)edgeIdx * kSizeofEdge;
		// Positive surfedge = forward (v[0] is the start vertex).
		// Negative surfedge = backward (v[1] is the start vertex).
		return (int)ReadU16(p, se >= 0 ? 0 : 2);
	}

	// Vertexes
	int VertexCount()
	{
		State &s = G();
		return s.loaded ? (int)(s.lump[LUMP_VERTEXES].size() / kSizeofVertex) : 0;
	}

	bool VertexPos(int idx, float out[3])
	{
		if (idx < 0 || idx >= VertexCount())
		{
			return false;
		}
		ReadFloat3(G().lump[LUMP_VERTEXES].data() + (size_t)idx * kSizeofVertex, 0, out);
		return true;
	}

	// Faces
	int FaceCount()
	{
		State &s = G();
		return s.loaded ? (int)(s.lump[LUMP_FACES].size() / kSizeofFace) : 0;
	}

	static const uint8_t *FacePtr(int idx)
	{
		if (idx < 0 || idx >= FaceCount())
		{
			return nullptr;
		}
		return G().lump[LUMP_FACES].data() + (size_t)idx * kSizeofFace;
	}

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
		int num = FaceEdgeCount(faceIdx);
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

	// The i in [0, count) whose origin(i, out) is nearest pos within maxDist, -1 if none.
	// origin isn't an accessor: each call of one compares the map's name.
	template<typename Origin>
	static int NearestOrigin(int count, const float pos[3], float maxDist, Origin origin)
	{
		int best = -1;
		float bestDist2 = maxDist * maxDist;
		for (int i = 0; i < count; ++i)
		{
			float o[3];
			origin(i, o);
			float dx = o[0] - pos[0];
			float dy = o[1] - pos[1];
			float dz = o[2] - pos[2];
			float d2 = dx * dx + dy * dy + dz * dz;
			if (d2 < bestDist2)
			{
				best = i;
				bestDist2 = d2;
			}
		}
		return best;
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
		if (!s.loaded || !key || !value)
		{
			return -1;
		}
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

	// Same rules as the engine's Matcher_NamesMatch.
	static bool NameMatches(const char *query, const char *name)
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
		if (!s.loaded || !name)
		{
			return -1;
		}
		int count = (int)s.entities.size();
		for (int i = 0; i < count; ++i)
		{
			const std::string *targetname = FindValue(s.entities[i], "targetname");
			if (targetname && NameMatches(name, targetname->c_str()))
			{
				return i;
			}
		}
		return -1;
	}

	bool TriggerPushVelocity(int idx, float vel[3])
	{
		char cls[64];
		EntityClassname(idx, cls, sizeof(cls));
		if (std::strcmp(cls, "trigger_push") != 0)
		{
			return false;
		}
		char buf[64];
		QAngle pushdir(0.0f, 0.0f, 0.0f);
		if (EntityKeyValue(idx, "pushdir", buf, sizeof(buf)) > 0)
		{
			std::sscanf(buf, "%f %f %f", &pushdir.x, &pushdir.y, &pushdir.z);
		}
		float speed = 0.0f;
		if (EntityKeyValue(idx, "speed", buf, sizeof(buf)) > 0)
		{
			speed = (float)std::atof(buf);
		}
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
		char target[128];
		if (EntityKeyValue(idx, "target", target, sizeof(target)) <= 0)
		{
			return false;
		}
		int dest = FindEntityByName(target);
		return dest >= 0 && EntityOrigin(dest, origin);
	}

	// LeafFaces
	int LeafFaceTableCount()
	{
		return (int)(G().lump[LUMP_LEAFFACES].size() / 2);
	}

	static const uint8_t *LeafPtr(int leafIdx)
	{
		State &s = G();
		size_t stride = (s.header.LumpAt(LUMP_LEAFS).version == 0) ? kSizeofLeafV0 : kSizeofLeaf;
		if (!s.loaded || leafIdx < 0 || (size_t)leafIdx >= s.lump[LUMP_LEAFS].size() / stride)
		{
			return nullptr;
		}
		return s.lump[LUMP_LEAFS].data() + (size_t)leafIdx * stride;
	}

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
		State &s = G();
		return s.loaded ? (int)(s.worldlights.size() / kSizeofWorldlight) : 0;
	}

	static const uint8_t *WLPtr(int idx)
	{
		if (idx < 0 || idx >= WorldlightCount())
		{
			return nullptr;
		}
		return G().worldlights.data() + (size_t)idx * kSizeofWorldlight;
	}

	// A worldlight field at off: a vector (false when idx is invalid), a float (0 then), an index or enum (-1 then).
	static bool WLVec(int idx, int off, float out[3])
	{
		const uint8_t *p = WLPtr(idx);
		if (!p)
		{
			return false;
		}
		ReadFloat3(p, off, out);
		return true;
	}

	static float WLFloat(int idx, int off)
	{
		const uint8_t *p = WLPtr(idx);
		return p ? ReadF32(p, off) : 0.0f;
	}

	static int WLInt(int idx, int off)
	{
		const uint8_t *p = WLPtr(idx);
		return p ? ReadI32(p, off) : -1;
	}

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

	// Static props (sprp game lump)
	int StaticPropCount()
	{
		State &s = G();
		return s.loaded ? (int)s.staticProps.size() : 0;
	}

	int StaticPropVersion()
	{
		State &s = G();
		return s.loaded ? s.staticPropVersion : 0;
	}

	static const StaticProp *PropAt(int idx)
	{
		State &s = G();
		return s.loaded && idx >= 0 && idx < (int)s.staticProps.size() ? &s.staticProps[idx] : nullptr;
	}

	bool StaticPropOrigin(int idx, float out[3])
	{
		const StaticProp *sp = PropAt(idx);
		if (!sp)
		{
			return false;
		}
		std::copy(sp->origin, sp->origin + 3, out);
		return true;
	}

	bool StaticPropAngles(int idx, float out[3])
	{
		const StaticProp *sp = PropAt(idx);
		if (!sp)
		{
			return false;
		}
		std::copy(sp->angles, sp->angles + 3, out);
		return true;
	}

	int StaticPropSolid(int idx)
	{
		const StaticProp *sp = PropAt(idx);
		return sp ? sp->solid : -1;
	}

	int StaticPropFlags(int idx)
	{
		const StaticProp *sp = PropAt(idx);
		return sp ? sp->flags : 0;
	}

	int StaticPropSkin(int idx)
	{
		const StaticProp *sp = PropAt(idx);
		return sp ? sp->skin : -1;
	}

	bool StaticPropFadeDist(int idx, float &outMin, float &outMax)
	{
		const StaticProp *sp = PropAt(idx);
		if (!sp)
		{
			return false;
		}
		outMin = sp->fadeMinDist;
		outMax = sp->fadeMaxDist;
		return true;
	}

	float StaticPropForcedFadeScale(int idx)
	{
		const StaticProp *sp = PropAt(idx);
		return sp ? sp->forcedFadeScale : 0.0f;
	}

	bool StaticPropLightingOrigin(int idx, float out[3])
	{
		const StaticProp *sp = PropAt(idx);
		if (!sp)
		{
			return false;
		}
		std::copy(sp->lightingOrigin, sp->lightingOrigin + 3, out);
		return true;
	}

	int StaticPropFlagsEx(int idx)
	{
		const StaticProp *sp = PropAt(idx);
		return sp ? sp->flagsEx : 0;
	}

	float StaticPropScale(int idx)
	{
		const StaticProp *sp = PropAt(idx);
		return sp ? sp->scale : 1.0f;
	}

	int StaticPropModelName(int idx, char *buf, int maxlen)
	{
		if (!buf || maxlen <= 0)
		{
			return 0;
		}
		buf[0] = '\0';
		const StaticProp *sp = PropAt(idx);
		const std::vector<std::string> &names = G().staticPropNames;
		if (!sp || sp->propType >= names.size())
		{
			return 0;
		}
		const std::string &name = names[sp->propType];
		return BSPUtil::CopyString(buf, maxlen, name.data(), name.size());
	}

	int StaticPropLeaves(int idx, const uint16_t *&list)
	{
		const StaticProp *sp = PropAt(idx);
		if (!sp)
		{
			return -1;
		}
		const std::vector<uint16_t> &leafs = G().staticPropLeafs;
		int n = (std::min)((int)sp->leafCount, (int)leafs.size() - sp->firstLeaf);
		list = n > 0 ? leafs.data() + sp->firstLeaf : nullptr;
		return (std::max)(n, 0);
	}

	// Index of the static prop whose origin is nearest to pos within maxDist. -1 if none.
	int NearestStaticProp(const float pos[3], float maxDist)
	{
		int count = StaticPropCount();
		const std::vector<StaticProp> &props = G().staticProps;
		return NearestOrigin(count, pos, maxDist, [&props](int i, float out[3]) { std::copy(props[i].origin, props[i].origin + 3, out); });
	}

} // namespace BSPLumps
