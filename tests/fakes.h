#ifndef _INCLUDE_BSPPEEK_TESTS_FAKES_H_
#define _INCLUDE_BSPPEEK_TESTS_FAKES_H_

#include "test.h"

#include "smsdk_ext.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

struct Bytes
{
	std::string data;

	template<typename T>
	Bytes &Put(std::initializer_list<T> values)
	{
		for (T v : values)
		{
			data.append(reinterpret_cast<const char *>(&v), sizeof(v));
		}
		return *this;
	}

	Bytes &Pad(size_t size)
	{
		data.resize(size);
		return *this;
	}
};

struct MapLump
{
	std::string data;
	int version = 0, uncompressed = 0;
};

// The map SMHost names.
void WriteMap(const std::map<int, MapLump> &lumps, size_t cut = SIZE_MAX);

// Just the gamedata file's Keys.
class GameConfig : public SourceMod::IGameConfig
{
public:
	std::map<std::string, std::string> keys;
	void *bsp = nullptr;

	explicit GameConfig(const char *file)
	{
		FILE *f = std::fopen(file, "rb");
		char line[512], key[128], value[64];
		while (f && std::fgets(line, sizeof(line), f))
		{
			if (std::sscanf(line, " \"%127[^\"]\" \"%63[^\"]\"", key, value) == 2)
			{
				keys[key] = value;
			}
		}
		if (f)
		{
			std::fclose(f);
		}
	}

	int Off(const char *key) const
	{
		return std::atoi(keys.at(key).c_str());
	}

	bool GetOffset(const char *, int *) override
	{
		return false;
	}

#if SMINTERFACE_GAMECONFIG_VERSION >= 7 // SourceMod 1.13
	const char *GetFile() override
	{
		return "";
	}
#endif

	SendProp *GetSendProp(const char *) override
	{
		return nullptr;
	}

	const char *GetKeyValue(const char *key) override
	{
		auto it = keys.find(key);
		return it != keys.end() ? it->second.c_str() : nullptr;
	}

	bool GetMemSig(const char *, void **) override
	{
		return false;
	}

	bool GetAddress(const char *, void **addr) override
	{
		*addr = bsp;
		return bsp != nullptr;
	}
};

// self: a file for the build key.
void Seams(const char *gamedata, const char *self);

#endif
