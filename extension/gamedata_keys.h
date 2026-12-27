#ifndef _INCLUDE_BSPPEEK_GAMEDATA_KEYS_H_
#define _INCLUDE_BSPPEEK_GAMEDATA_KEYS_H_

#include <IGameConfigs.h>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>

namespace GameDataKeys
{
	struct Key
	{
		const char *name;
		int *out;
	};

	// Each key's integer (decimal, or hex after 0x) into its out, -1 when absent or not a number.
	// False, err listing those, if any is.
	inline bool Read(SourceMod::IGameConfig *gc, std::initializer_list<Key> keys, char *err, size_t errLen)
	{
		std::string missing;
		for (const Key &k : keys)
		{
			const char *s = gc->GetKeyValue(k.name);
			char *end = nullptr;
			// 64-bit: a long, 32-bit here, clamps a larger number to a valid one.
			long long v = s && *s ? std::strtoll(s, &end, s[0] == '0' && (s[1] == 'x' || s[1] == 'X') ? 16 : 10) : -1;
			*k.out = end && *end == '\0' && v >= 0 && v <= 0x7FFFFFFF ? (int)v : -1;
			if (*k.out < 0)
			{
				missing += missing.empty() ? k.name : std::string(", ") + k.name;
			}
		}
		if (!missing.empty())
		{
			std::snprintf(err, errLen, "gamedata Keys missing or not a number: %s", missing.c_str());
		}
		return missing.empty();
	}
} // namespace GameDataKeys

#endif
