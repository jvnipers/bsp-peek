#ifndef _INCLUDE_BSPPEEK_TESTS_PLUGIN_H_
#define _INCLUDE_BSPPEEK_TESTS_PLUGIN_H_

#include "fakes.h"

#include "extension.h"
#include <sp_vm_api.h>

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// SourceMod 1.13 made the plugin's context and its runtime one class.
#ifdef SOURCEPAWN_API_VERSION
#define SPLIT_RUNTIME
#endif

// clang-format off
#ifdef SPLIT_RUNTIME
class PluginRuntime : public SourcePawn::IPluginRuntime
{
public:
	bool wideAddress = false;

	int FindPubvarByName(const char *name, uint32_t *) override
	{
		return wideAddress && !std::strcmp(name, "__Int64_Address__") ? SP_ERROR_NONE : SP_ERROR_NOT_FOUND;
	}

	UNUSED(IPluginDebugInfo *, GetDebugInfo())
	UNUSED(int, FindNativeByName(const char *name, uint32_t *index))
	UNUSED(int, GetNativeByIndex(uint32_t index, sp_native_t **native))
	UNUSED(uint32_t, GetNativesNum())
	UNUSED(int, FindPublicByName(const char *name, uint32_t *index))
	UNUSED(int, GetPublicByIndex(uint32_t index, sp_public_t **publicptr))
	UNUSED(uint32_t, GetPublicsNum())
	UNUSED(int, GetPubvarByIndex(uint32_t index, sp_pubvar_t **pubvar))
	UNUSED(int, GetPubvarAddrs(uint32_t index, cell_t *local_addr, cell_t **phys_addr))
	UNUSED(uint32_t, GetPubVarsNum())
	UNUSED(IPluginFunction *, GetFunctionByName(const char *public_name))
	UNUSED(IPluginFunction *, GetFunctionById(funcid_t func_id))
	UNUSED(IPluginContext *, GetDefaultContext())
	UNUSED(bool, IsDebugging())
	UNUSED(int, ApplyCompilationOptions(ICompilation *co))
	UNUSED(void, SetPauseState(bool paused))
	UNUSED(bool, IsPaused())
	UNUSED(size_t, GetMemUsage())
	UNUSED(unsigned char *, GetCodeHash())
	UNUSED(unsigned char *, GetDataHash())
	UNUSED(int, UpdateNativeBinding(uint32_t index, SPVM_NATIVE_FUNC pfn, uint32_t flags, void *data))
	UNUSED(const sp_native_t *, GetNative(uint32_t index))
	UNUSED(const char *, GetFilename())
	UNUSED(int, UpdateNativeBindingObject(uint32_t index, INativeCallback *native, uint32_t flags, void *data))
	UNUSED(bool, PerformFullValidation())
	UNUSED(bool, UsesDirectArrays())
};
#endif

// WideAddress: a plugin built with SourceMod 1.13.
class PluginBase : public SourcePawn::IPluginContext
{
public:
	UNUSED(bool, IsDebugging())
	UNUSED(int, GetPubvarByIndex(uint32_t index, sp_pubvar_t **pubvar))
	UNUSED(int, GetPubvarAddrs(uint32_t index, cell_t *local_addr, cell_t **phys_addr))
	UNUSED(uint32_t, GetPubVarsNum())
	UNUSED(int, StringToLocal(cell_t local_addr, size_t bytes, const char *source))
	UNUSED(cell_t, ThrowNativeErrorEx(int error, const char *msg, ...))
	UNUSED(IPluginFunction *, GetFunctionByName(const char *public_name))
	UNUSED(IPluginFunction *, GetFunctionById(funcid_t func_id))
	UNUSED(int, LocalToStringNULL(cell_t local_addr, char **addr))
	UNUSED(bool, IsInExec())
	UNUSED(int, GetLastNativeError())
	UNUSED(bool, GetKey(int k, void **value))
	UNUSED(void, ReportError(const char *fmt, ...))
	UNUSED(void, ReportErrorVA(const char *fmt, va_list ap))
	UNUSED(void, ReportFatalError(const char *fmt, ...))
	UNUSED(void, ReportFatalErrorVA(const char *fmt, va_list ap))
	UNUSED(void, ReportErrorNumber(int error))
	UNUSED(cell_t, BlamePluginError(IPluginFunction *pf, const char *msg, ...))
	UNUSED(IFrameIterator *, CreateFrameIterator())
	UNUSED(void, DestroyFrameIterator(IFrameIterator *it))
	UNUSED(bool, HeapAlloc2dArray(unsigned int length, unsigned int stride, cell_t *local_addr, const cell_t *init))
	UNUSED(void, EnterHeapScope())
	UNUSED(void, LeaveHeapScope())
	UNUSED(cell_t, GetNullFunctionValue())
	UNUSED(bool, IsNullFunctionId(funcid_t func))
	UNUSED(bool, GetFunctionByIdOrNull(funcid_t func, IPluginFunction **out))
	UNUSED(IPluginFunction *, GetFunctionByIdOrError(funcid_t func))

#ifdef SPLIT_RUNTIME
	void WideAddress()
	{
		m_runtime.wideAddress = true;
	}

	SourcePawn::IPluginRuntime *GetRuntime() override
	{
		return &m_runtime;
	}

	UNUSED(IVirtualMachine *, GetVirtualMachine())
	UNUSED(sp_context_t *, GetContext())
	UNUSED(int, SetDebugBreak(void *newpfn, void *oldpfn))
	UNUSED(IPluginDebugInfo *, GetDebugInfo())
	UNUSED(int, HeapAlloc(unsigned int cells, cell_t *local_addr, cell_t **phys_addr))
	UNUSED(int, HeapPop(cell_t local_addr))
	UNUSED(int, HeapRelease(cell_t local_addr))
	UNUSED(int, FindNativeByName(const char *name, uint32_t *index))
	UNUSED(int, GetNativeByIndex(uint32_t index, sp_native_t **native))
	UNUSED(uint32_t, GetNativesNum())
	UNUSED(int, FindPublicByName(const char *name, uint32_t *index))
	UNUSED(int, GetPublicByIndex(uint32_t index, sp_public_t **publicptr))
	UNUSED(uint32_t, GetPublicsNum())
	UNUSED(int, FindPubvarByName(const char *name, uint32_t *index))
	UNUSED(int, PushCell(cell_t value))
	UNUSED(int, PushCellArray(cell_t *local_addr, cell_t **phys_addr, cell_t array[], unsigned int numcells))
	UNUSED(int, PushString(cell_t *local_addr, char **phys_addr, const char *string))
	UNUSED(int, PushCellsFromArray(cell_t array[], unsigned int numcells))
	UNUSED(int, BindNatives(const sp_nativeinfo_t *natives, unsigned int num, int overwrite))
	UNUSED(int, BindNative(const sp_nativeinfo_t *native))
	UNUSED(int, BindNativeToAny(SPVM_NATIVE_FUNC native))
	UNUSED(int, Execute(uint32_t code_addr, cell_t *result))
	UNUSED(SourceMod::IdentityToken_t *, GetIdentity())
	UNUSED(int, BindNativeToIndex(uint32_t index, SPVM_NATIVE_FUNC native))
	UNUSED(int, Execute2(IPluginFunction *function, const cell_t *params, unsigned int num_params, cell_t *result))
	UNUSED(cell_t *, GetLocalParams())
	UNUSED(void, SetKey(int k, void *value))
	UNUSED(void, ClearLastNativeError())
	UNUSED(ISourcePawnEngine2 *, APIv2())

private:
	PluginRuntime m_runtime;
#else
	void WideAddress()
	{
		wideAddress = true;
	}

	SourcePawn::IPluginRuntime *GetRuntime() override
	{
		return this;
	}

	int FindPubvarByName(const char *name, uint32_t *) override
	{
		return wideAddress && !std::strcmp(name, "__Int64_Address__") ? SP_ERROR_NONE : SP_ERROR_NOT_FOUND;
	}

	UNUSED(bool, IsPaused())
	UNUSED(size_t, GetMemUsage())
	UNUSED(const char *, GetFilename())
	UNUSED(bool, UsesDirectArrays())
	UNUSED(sp::BaseRuntime *, GetBaseRuntime())
	UNUSED(ISourcePawnEnvironment *, GetEnvironment())

private:
	bool wideAddress = false;
#endif
};

// clang-format on

// A plugin's memory and what the natives use of its context. Addresses are byte offsets into the memory, as a plugin's are.
class Plugin : public PluginBase
{
public:
	static constexpr cell_t kUnset = 0x5A5A5A5A;
	std::string error;

	Plugin() : m_memory(1 << 16, kUnset)
	{
		std::fill(m_memory.begin(), m_memory.begin() + 4, 0);
	}

	// NULL_VECTOR's address.
	static constexpr cell_t kNullVector = 0;

	// n cells no native has written, and one after them none may.
	cell_t Out(int n = 1)
	{
		cell_t at = (cell_t)(m_next * sizeof(cell_t));
		m_next += n;
		m_guards.push_back(m_next++);
		return at;
	}

	cell_t Cells(const std::vector<cell_t> &values)
	{
		cell_t at = Out((int)values.size());
		std::copy(values.begin(), values.end(), &m_memory[at / sizeof(cell_t)]);
		return at;
	}

	cell_t Floats(const std::vector<float> &values)
	{
		std::vector<cell_t> cells;
		for (float v : values)
		{
			cells.push_back(sp_ftoc(v));
		}
		return Cells(cells);
	}

	cell_t String(const char *text)
	{
		cell_t at = Out((int)std::strlen(text) / sizeof(cell_t) + 1);
		std::strcpy(Text(at), text);
		return at;
	}

	cell_t &Int(cell_t at, int i = 0)
	{
		return m_memory[at / sizeof(cell_t) + i];
	}

	float Float(cell_t at, int i = 0)
	{
		return sp_ctof(Int(at, i));
	}

	char *Text(cell_t at)
	{
		return reinterpret_cast<char *>(&Int(at));
	}

	// The native registered as name. Its error, if it raised one, is in error.
	cell_t Call(const char *name, std::vector<cell_t> args)
	{
		args.insert(args.begin(), (cell_t)args.size());
		error.clear();
		for (const sp_nativeinfo_t *table : {g_CoreNatives, g_DataNatives, g_DispNatives, g_LumpNatives, g_PropNatives, g_SeamNatives})
		{
			for (; table->name; ++table)
			{
				if (!std::strcmp(table->name, name))
				{
					cell_t result = table->func(this, args.data());
					CHECK(std::all_of(m_guards.begin(), m_guards.end(), [this](size_t i) { return m_memory[i] == kUnset; }));
					CHECK(std::all_of(m_memory.begin(), m_memory.begin() + 4, [](cell_t c) { return c == 0; }));
					return result;
				}
			}
		}
		std::printf("no native %s\n", name);
		++g_failed;
		return 0;
	}

	int LocalToPhysAddr(cell_t at, cell_t **phys) override
	{
		*phys = &Int(at);
		return SP_ERROR_NONE;
	}

	int LocalToString(cell_t at, char **text) override
	{
		*text = Text(at);
		return SP_ERROR_NONE;
	}

	// As SourcePawn's: only a source too long for the buffer is cut back to a whole character.
	int StringToLocalUTF8(cell_t at, size_t max, const char *source, size_t *) override
	{
		size_t len = std::strlen(source);
		if (len >= max)
		{
			len = max - 1;
			while (len > 0 && ((unsigned char)source[len] & 0xC0) == 0x80)
			{
				--len;
			}
		}
		std::memcpy(Text(at), source, len);
		Text(at)[len] = '\0';
		return SP_ERROR_NONE;
	}

	cell_t ThrowNativeError(const char *fmt, ...) override
	{
		char text[1024];
		va_list ap;
		va_start(ap, fmt);
		std::vsnprintf(text, sizeof(text), fmt, ap);
		va_end(ap);
		error = text;
		return 0;
	}

	cell_t *GetNullRef(SP_NULL_TYPE) override
	{
		return &Int(kNullVector);
	}

private:
	std::vector<cell_t> m_memory;
	size_t m_next = 4;
	std::vector<size_t> m_guards;
};

#endif
