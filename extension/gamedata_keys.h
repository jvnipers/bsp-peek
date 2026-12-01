#ifndef _INCLUDE_BSPPEEK_GAMEDATA_KEYS_H_
#define _INCLUDE_BSPPEEK_GAMEDATA_KEYS_H_

#include "smsdk_ext.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace GameDataKeys
{
	struct Key
	{
		const char *name;
		int *out;
	};

	// Each key's integer (decimal, or hex after 0x) into its out, -1 when absent or not a number.
	// With required, false (err names the first absent key) if any is.
	inline bool Read(IGameConfig *gc, std::initializer_list<Key> keys, bool required, char *err, size_t errLen)
	{
		const char *missing = nullptr;
		for (const Key &k : keys)
		{
			const char *s = gc->GetKeyValue(k.name);
			char *end = nullptr;
			long v = s && *s ? std::strtol(s, &end, s[0] == '0' && (s[1] == 'x' || s[1] == 'X') ? 16 : 10) : -1;
			*k.out = end && *end == '\0' && v >= 0 && v <= 0x7FFFFFFF ? (int)v : -1;
			if (*k.out < 0 && !missing)
			{
				missing = k.name;
			}
		}
		if (required && missing)
		{
			std::snprintf(err, errLen, "gamedata Key '%s' missing or not a number", missing);
			return false;
		}
		return true;
	}
} // namespace GameDataKeys

#endif
