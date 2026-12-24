/*
 * File: ServerPatch.cpp
 * BF4 LAN Bot Mod - Server-side bot name/tag patching
 *
 * Hooks FUN_140243f70 in bf4_Server_Final.exe to override bot names and clan tags
 * based on BotSettingsEnhanced.ini [BotNames] settings.
 */

#define _CRT_SECURE_NO_WARNINGS

#include "ServerPatch.h"
#include "Logger.h"

#include <psapi.h>
#include <stdio.h>
#include <string.h>

#pragma comment(lib, "psapi.lib")

namespace {

	constexpr ULONGLONG kPickBotNameFuncRva = 0x243F70ULL; // bf4_Server_Final.exe FUN_140243f70

	SRWLOCK g_NameLock = SRWLOCK_INIT;
	BotIdentityMode g_NamesMode = BotIdentityMode::CustomAndNative;
	BotIdentityMode g_TagsMode = BotIdentityMode::CustomAndNative;
	std::vector<std::string> g_BotNames;
	std::vector<std::string> g_BotTags;
	DWORD g_NameRngState = 0x24681357u;
	BOOL g_NameHookInstalled = FALSE;

	DWORD NextNameRand()
	{
		DWORD x = g_NameRngState ^ GetTickCount();
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		g_NameRngState = x;
		return x;
	}

	bool IsNameInPlayerList(uintptr_t listObj, const char* candidate)
	{
		if (!listObj || !candidate)
			return false;
		uintptr_t* begin = *(uintptr_t**)listObj;
		uintptr_t* end = *(uintptr_t**)(listObj + 8);
		if (!begin || !end || end < begin)
			return false;

		for (uintptr_t* it = begin; it != end; it++)
		{
			uintptr_t player = *it;
			if (!player)
				continue;
			const char* existing = *(const char**)(player + 0x18);
			if (existing && strcmp(existing, candidate) == 0)
				return true;
		}
		return false;
	}

	bool IsBotNameInUse(void* serverPlayerManager, const char* candidate)
	{
		if (!serverPlayerManager || !candidate)
			return false;

		__try
		{
			using tGetList = uintptr_t(__fastcall*)(void*);
			uintptr_t* vtable = *(uintptr_t**)serverPlayerManager;
			if (!vtable)
				return false;

			tGetList getPlayers = (tGetList)vtable[1];
			tGetList getSpectators = (tGetList)vtable[2];

			if (getPlayers && IsNameInPlayerList(getPlayers(serverPlayerManager), candidate))
				return true;
			if (getSpectators && IsNameInPlayerList(getSpectators(serverPlayerManager), candidate))
				return true;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			return false;
		}
		return false;
	}

	void ParseTagAndName(const std::string& entry, std::string& outTag, std::string& outName)
	{
		outTag.clear();
		if (!entry.empty() && entry[0] == '[')
		{
			size_t closeBracket = entry.find(']', 1);
			if (closeBracket != std::string::npos && closeBracket + 1 < entry.size())
			{
				outTag = entry.substr(1, closeBracket - 1);
				outName = entry.substr(closeBracket + 1);
				return;
			}
		}
		outName = entry;
	}

	uint8_t __fastcall Hook_PickBotName(
		void*,
		void*,
		void* serverPlayerManager,
		char* outName,
		uint32_t maxNameLen,
		char* outTag,
		int maxTagLen)
	{
		if (!outName || maxNameLen < 2 || !outTag || maxTagLen < 2)
			return 0;

		BotIdentityMode namesMode;
		BotIdentityMode tagsMode;
		std::vector<std::string> localNames;
		std::vector<std::string> localTags;

		AcquireSRWLockShared(&g_NameLock);
		namesMode = g_NamesMode;
		tagsMode = g_TagsMode;
		localNames = g_BotNames;
		localTags = g_BotTags;
		ReleaseSRWLockShared(&g_NameLock);

		outTag[0] = '\0';

		// Pure native mode: let server fall back to native Player-<id> + native tag
		if (namesMode == BotIdentityMode::Native && tagsMode == BotIdentityMode::Native)
		{
			BotMod::Logger::Trace(BotMod::LogCategory::BotNames, "Native mode: using game default names/tags");
			return 0;
		}

		std::string chosenName;
		std::string explicitTag;

		if (namesMode == BotIdentityMode::Native)
		{
			// Native name + custom/mixed tag: generate unique Player-<n> so caller keeps our outTag
			for (int n = 1; n <= 512; n++)
			{
				char buf[32];
				snprintf(buf, sizeof(buf), "Player-%d", n);
				if (!IsBotNameInUse(serverPlayerManager, buf))
				{
					chosenName = buf;
					break;
				}
			}
			if (chosenName.empty())
			{
				BotMod::Logger::Warn(BotMod::LogCategory::BotNames, "Failed to generate unique Player-<n> name");
				return 0;
			}
			BotMod::Logger::Debug(BotMod::LogCategory::BotNames, "Generated native name: {}", chosenName);
		}
		else
		{
			if (localNames.empty())
			{
				BotMod::Logger::Warn(BotMod::LogCategory::BotNames, "No custom bot names configured");
				return 0;
			}

			size_t startIdx = (size_t)(NextNameRand() % (DWORD)localNames.size());
			bool foundUnused = false;
			for (size_t i = 0; i < localNames.size(); i++)
			{
				std::string candidateTag;
				std::string candidateName;
				ParseTagAndName(localNames[(startIdx + i) % localNames.size()], candidateTag, candidateName);
				if (candidateName.empty())
					continue;
				if (candidateName.size() >= maxNameLen)
					candidateName.resize(maxNameLen - 1);

				if (!IsBotNameInUse(serverPlayerManager, candidateName.c_str()))
				{
					chosenName = candidateName;
					explicitTag = candidateTag;
					foundUnused = true;
					break;
				}
			}

			if (!foundUnused)
			{
				if (namesMode == BotIdentityMode::CustomAndNative)
				{
					if (tagsMode == BotIdentityMode::Native ||
						(tagsMode == BotIdentityMode::CustomAndNative && (NextNameRand() & 1u) == 0))
					{
						return 0;
					}
					for (int n = 1; n <= 512; n++)
					{
						char buf[32];
						snprintf(buf, sizeof(buf), "Player-%d", n);
						if (!IsBotNameInUse(serverPlayerManager, buf))
						{
							chosenName = buf;
							break;
						}
					}
					if (chosenName.empty())
						return 0;
				}
				else
				{
					// Custom mode with all names taken: append _2, _3, ...
					std::string baseTag;
					std::string baseName;
					ParseTagAndName(localNames[startIdx], baseTag, baseName);
					for (int suffix = 2; suffix <= 256; suffix++)
					{
						char sufBuf[16];
						snprintf(sufBuf, sizeof(sufBuf), "_%d", suffix);
						size_t sufLen = strlen(sufBuf);
						std::string candidate = baseName;
						if (candidate.size() + sufLen >= maxNameLen)
							candidate.resize(maxNameLen - 1 - sufLen);
						candidate += sufBuf;
						if (!IsBotNameInUse(serverPlayerManager, candidate.c_str()))
						{
							chosenName = candidate;
							explicitTag = baseTag;
							break;
						}
					}
					if (chosenName.empty())
						return 0;
				}
			}
		}

		// Apply tag according to tagsMode
			std::string chosenTag;
			if (tagsMode == BotIdentityMode::Custom)
			{
				if (!explicitTag.empty())
					chosenTag = explicitTag;
				else if (!localTags.empty())
					chosenTag = localTags[NextNameRand() % (DWORD)localTags.size()];
			}
			else if (tagsMode == BotIdentityMode::CustomAndNative)
			{
				if ((NextNameRand() & 1u) != 0)
				{
					if (!explicitTag.empty())
						chosenTag = explicitTag;
					else if (!localTags.empty())
						chosenTag = localTags[NextNameRand() % (DWORD)localTags.size()];
				}
			}

			// Log the bot identity assignment
			const char* modeStr = "Unknown";
			switch (namesMode)
			{
				case BotIdentityMode::Native: modeStr = "Native"; break;
				case BotIdentityMode::Custom: modeStr = "Custom"; break;
				case BotIdentityMode::CustomAndNative: modeStr = "CustomAndNative"; break;
				case BotIdentityMode::Off: modeStr = "Off"; break;
			}
			BotMod::Logger::LogBotIdentity(chosenName.c_str(), chosenTag.empty() ? nullptr : chosenTag.c_str(), modeStr, true);

		if (!chosenTag.empty())
		{
			size_t copyLen = chosenTag.size();
			if (copyLen >= (size_t)maxTagLen)
				copyLen = (size_t)maxTagLen - 1;
			memcpy(outTag, chosenTag.c_str(), copyLen);
			outTag[copyLen] = '\0';
		}

		size_t nameCopyLen = chosenName.size();
		if (nameCopyLen >= (size_t)maxNameLen)
			nameCopyLen = (size_t)maxNameLen - 1;
		memcpy(outName, chosenName.c_str(), nameCopyLen);
		outName[nameCopyLen] = '\0';

		return 1;
	}

	BOOL InstallBotNameHookImpl()
	{
		if (g_NameHookInstalled)
			return TRUE;

		char exePath[MAX_PATH] = {};
		GetModuleFileNameA(NULL, exePath, MAX_PATH);
		const char* exeName = strrchr(exePath, '\\');
		exeName = exeName ? (exeName + 1) : exePath;
		if (_stricmp(exeName, "bf4_Server_Final.exe") != 0)
		{
			BotMod::Logger::Info(BotMod::LogCategory::Hooks,
				"Host process is '{}' (not bf4_Server_Final.exe); skipping bot name hook.", exeName);
			return FALSE;
		}

		HMODULE hExe = GetModuleHandleA(NULL);
		MODULEINFO mi = {};
		if (!hExe || !GetModuleInformation(GetCurrentProcess(), hExe, &mi, sizeof(mi)))
		{
			BotMod::Logger::Warn(BotMod::LogCategory::Hooks, "Could not query host exe module info; skipping bot name hook.");
			return FALSE;
		}

		if (kPickBotNameFuncRva + 16 > mi.SizeOfImage)
		{
			BotMod::Logger::Warn(BotMod::LogCategory::Hooks, "FUN_140243f70 RVA out of bounds; skipping bot name hook.");
			return FALSE;
		}

		BYTE* fnAddr = (BYTE*)mi.lpBaseOfDll + kPickBotNameFuncRva;
		BYTE probe[16] = {};
		memcpy(probe, fnAddr, sizeof(probe));

		char hexBuf[64] = {};
		int hexPos = 0;
		for (int i = 0; i < 16; i++)
			hexPos += snprintf(hexBuf + hexPos, sizeof(hexBuf) - hexPos, "%02X ", probe[i]);

		if (probe[0] == 0x00 || probe[0] == 0xCC)
		{
			BotMod::Logger::Warn(BotMod::LogCategory::Hooks,
				"Skipping FUN_140243f70 hook at {:p} (unexpected bytes: {}).", static_cast<void*>(fnAddr), hexBuf);
			return FALSE;
		}

		BYTE patch[12] = { 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0 };
		uintptr_t hookAddr = (uintptr_t)&Hook_PickBotName;
		memcpy(patch + 2, &hookAddr, sizeof(hookAddr));

		DWORD oldProtect = 0;
		if (!VirtualProtect(fnAddr, sizeof(patch), PAGE_EXECUTE_READWRITE, &oldProtect))
		{
			BotMod::Logger::Error(BotMod::LogCategory::Hooks,
				"VirtualProtect(RWX) failed at {:p} for bot name hook (err={}).",
				static_cast<void*>(fnAddr), GetLastError());
			return FALSE;
		}

		memcpy(fnAddr, patch, sizeof(patch));
		FlushInstructionCache(GetCurrentProcess(), fnAddr, sizeof(patch));

		DWORD ignored = 0;
		VirtualProtect(fnAddr, sizeof(patch), oldProtect, &ignored);

		g_NameHookInstalled = TRUE;
		BotMod::Logger::Info(BotMod::LogCategory::Hooks,
			"Hooked FUN_140243f70 at {:p} -> {:p} (prologue: {})",
			static_cast<void*>(fnAddr), (void*)hookAddr, hexBuf);
		return TRUE;
	}

} // namespace

BOOL InstallBotNameHook()
{
	return InstallBotNameHookImpl();
}

void SyncNameConfig(const IniConfig& cfg)
{
	AcquireSRWLockExclusive(&g_NameLock);
	g_NamesMode = cfg.namesMode;
	g_TagsMode = cfg.tagsMode;
	g_BotNames = cfg.botNames;
	g_BotTags = cfg.botTags;
	ReleaseSRWLockExclusive(&g_NameLock);

	BotMod::Logger::Info(BotMod::LogCategory::BotNames,
		"Synced BotNames config (names_mode={}, tags_mode={}, names={}, tags={}).",
		(int)cfg.namesMode, (int)cfg.tagsMode, cfg.botNames.size(), cfg.botTags.size());
}
