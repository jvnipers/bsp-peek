#include "bsp_lump_props.h"
#include "bsp_lump_util.h"
#include "bsp_lumps.h"
#include "bsp_util.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using BSPUtil::ReadF32;
using BSPUtil::ReadFloat3;
using BSPUtil::ReadI32;
using BSPUtil::ReadU16;
using BSPUtil::ReadU8;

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

		const StaticProp *PropAt(int idx)
		{
			const std::vector<StaticProp> &props = CurrentStaticProps().props;
			return idx >= 0 && idx < (int)props.size() ? &props[idx] : nullptr;
		}

		bool PropVec(int idx, float (StaticProp::*field)[3], float out[3])
		{
			const StaticProp *sp = PropAt(idx);
			if (sp)
			{
				std::copy(sp->*field, sp->*field + 3, out);
			}
			return sp != nullptr;
		}
	} // namespace

	// Blob layout: int dictCount, char[128] names[dictCount], int leafCount, uint16 leafs[leafCount], int propCount, StaticPropLump_t[propCount].
	// Prop struct size varies by version, so derive the stride from the blob size and read only the version-stable prefix.
	const char *ParseStaticProps(FILE *f, const BSPFile::Header &header, StaticProps &out)
	{
		BSPFile::Lump gl = header.LumpAt(BSPFile::LUMP_GAME_LUMP);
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
		out.names.reserve(dictCount);
		for (int i = 0; i < dictCount; ++i)
		{
			const char *name = (const char *)b.data() + p;
			size_t n = 0;
			while (n < (size_t)kStaticPropNameLen && name[n] != '\0')
			{
				++n;
			}
			out.names.emplace_back(name, n);
			p += kStaticPropNameLen;
		}

		int leafCount = ReadI32(b.data(), p);
		p += 4;
		if (leafCount < 0 || (size_t)leafCount > (b.size() - p - 4) / 2)
		{
			return "bad leaf count";
		}
		out.leafs.reserve(leafCount);
		for (int i = 0; i < leafCount; ++i)
		{
			out.leafs.push_back(ReadU16(b.data(), p));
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

		// The per-prop stride, which must fill the remaining bytes exactly:
		// as they are, or after a leading 4-byte field (some CSGO versions prepend an unknown int before the prop array).
		// The version's own stride first: with 1, 2 or 4 props both layouts divide.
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

		out.version = sprpVer;
		out.props.reserve(propCount);
		for (int i = 0; i < propCount; ++i)
		{
			const uint8_t *q = b.data() + poolStart + (size_t)i * stride;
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
			out.props.push_back(sp);
		}
		return nullptr;
	}

	int StaticPropCount()
	{
		return (int)CurrentStaticProps().props.size();
	}

	int StaticPropVersion()
	{
		return CurrentStaticProps().version;
	}

	bool StaticPropOrigin(int idx, float out[3])
	{
		return PropVec(idx, &StaticProp::origin, out);
	}

	bool StaticPropAngles(int idx, float out[3])
	{
		return PropVec(idx, &StaticProp::angles, out);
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
		return PropVec(idx, &StaticProp::lightingOrigin, out);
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
		buf[0] = '\0';
		const StaticProp *sp = PropAt(idx);
		const std::vector<std::string> &names = CurrentStaticProps().names;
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
		const std::vector<uint16_t> &leafs = CurrentStaticProps().leafs;
		int n = (std::min)((int)sp->leafCount, (int)leafs.size() - sp->firstLeaf);
		list = n > 0 ? leafs.data() + sp->firstLeaf : nullptr;
		return (std::max)(n, 0);
	}

	int NearestStaticProp(const float pos[3], float maxDist)
	{
		const std::vector<StaticProp> &props = CurrentStaticProps().props;
		return NearestOrigin((int)props.size(), pos, maxDist,
							 [&props](int i, float out[3]) { std::copy(props[i].origin, props[i].origin + 3, out); });
	}
} // namespace BSPLumps
