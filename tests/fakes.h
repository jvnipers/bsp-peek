#ifndef _INCLUDE_BSPPEEK_TESTS_FAKES_H_
#define _INCLUDE_BSPPEEK_TESTS_FAKES_H_

#include "test.h"

#include "smsdk_ext.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

class IPhysicsSurfaceProps;

// A method of a fake no test calls.
#define UNUSED(ret, ...) \
	ret __VA_ARGS__ override \
	{ \
		std::abort(); \
	}

// The fake engine's.
extern IPhysicsSurfaceProps *g_surfaceProps;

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

// What SMHost::LogError got.
extern int g_logged;
extern std::string g_lastLog;

// The fake engine's rays starting this high meet nothing.
extern float g_nothingFrom;

// The map SMHost names.
void WriteMap(const std::map<int, MapLump> &lumps, size_t cut = SIZE_MAX);

// Just the gamedata file's Keys.
class GameConfig : public SourceMod::IGameConfig
{
public:
	std::map<std::string, std::string> keys;
	std::map<std::string, void *> addresses;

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

	bool GetAddress(const char *key, void **addr) override
	{
		auto it = addresses.find(key);
		*addr = it != addresses.end() ? it->second : nullptr;
		return *addr != nullptr;
	}
};

struct Box
{
	float mn[3], mx[3];
};

// Every other box a box brush, the rest with six sides, in one leaf.
struct FakeMap
{
	std::vector<uint8_t> bsp = std::vector<uint8_t>(1024);
	Bytes planes, sides, brushes, boxes, nodes, leafs, leafBrushes, models;

	// cut: a plane (normal, distance) cutting the first box.
	FakeMap(const GameConfig &gc, const std::vector<Box> &all, const float *cut = nullptr);
};

void Seams(const char *gamedata);

#endif
