/*
 * File: dinput8.cpp
 * BF4 LAN Bot Mod - dinput8 Proxy DLL
 *
 * Made by Bardmask. You can do whatever you want with this -
 * use it, modify it, distribute it, anything. Just give credit.
 */

#define _CRT_SECURE_NO_WARNINGS

#include "IniConfig.h"
#include "ServerPatch.h"
#include "Logger.h"

#include <windows.h>
#include <psapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <mutex>
#include <queue>
#include <thread>
#include <atomic>
#include <algorithm>
#include <random>
#include <fstream>
#include <sstream>

#pragma comment(lib, "psapi.lib")

#pragma comment(linker, "/export:DirectInput8Create=Proxy_DirectInput8Create")
#pragma comment(linker, "/export:DllCanUnloadNow=Proxy_DllCanUnloadNow")
#pragma comment(linker, "/export:DllGetClassObject=Proxy_DllGetClassObject")
#pragma comment(linker, "/export:DllRegisterServer=Proxy_DllRegisterServer")
#pragma comment(linker, "/export:DllUnregisterServer=Proxy_DllUnregisterServer")

namespace {

    constexpr DWORD kPollIntervalMs = 250;

    constexpr ULONGLONG kPreferredOrigBase = 0x180000000ULL;
    constexpr ULONGLONG kHardcodedTargetVA = 0x180BF6CB0ULL;
    constexpr ULONGLONG kTargetRva = kHardcodedTargetVA - kPreferredOrigBase; // 0xBF6CB0
    constexpr ULONGLONG kAimProfileFuncRva = 0x247960ULL; // FUN_180247960
    constexpr ULONGLONG kChatTableRva = 0x2CB410ULL;      // DAT_1802cb410
    constexpr ULONGLONG kChatHandlerRva = 0x1EF6F0ULL;    // FUN_1401EF6F0 - player.onChat handler in bf4_Server_Final.exe
    constexpr ULONGLONG kFileOpenFuncRva = 0x7BF9B0ULL;   // FUN_1407BF9B0 - VFS file open in bf4_Server_Final.exe


        constexpr float kDefaultAimValues[kAimFieldCount] = {
        220.0f, // fov_degrees
        0.02f,  // response_seconds
        0.02f,  // reaction_seconds
        18.0f,  // yaw_rate
        14.0f,  // pitch_rate
        0.75f,  // lock_bias
        0.014f, // fire_tolerance
        0.16f   // fire_radius
    };

    HMODULE hOrig = NULL;
    CRITICAL_SECTION g_LoadLock = {};
    BOOL g_LocksInit = FALSE;

    SRWLOCK g_AimLock = SRWLOCK_INIT;
    float g_ActiveAimValues[kAimFieldCount] = {
        220.0f, 0.02f, 0.02f, 18.0f, 14.0f, 0.75f, 0.014f, 0.16f
    };
    BOOL g_AimHookInstalled = FALSE;

    BOOL g_ChatTableValid = FALSE;
    const wchar_t** g_ChatTablePtr = nullptr;
    std::wstring g_OriginalChatDefaults[kChatTopicCount][kChatSlotsPerTopic];
    std::wstring g_ChatSlotBuffers[2][kChatTopicCount][kChatSlotsPerTopic];
    int g_ActiveChatBuffer = 0;
    DWORD g_ChatRngState = 0x13572468u;

    char g_IniPath[MAX_PATH] = {};
    char g_OrigDllPath[MAX_PATH] = {};

    // Global config for chat command persistence
    IniConfig g_CurrentConfig;
    BOOL g_ConfigLoaded = FALSE;

    // ============================================================================
    // MapList Randomization
    // ============================================================================

        // Randomizes the MapList.txt and writes to RandomMapList.txt
        // Returns true on success, false on failure
        bool RandomizeMapList(const char* serverDir)
        {
            // Construct paths
            char mapListPath[MAX_PATH] = {};
            char randomMapListPath[MAX_PATH] = {};

            snprintf(mapListPath, MAX_PATH, "%s\\Server\\Instance\\Admin\\MapList.txt", serverDir);
            snprintf(randomMapListPath, MAX_PATH, "%s\\Server\\Instance\\Admin\\RandomMapList.txt", serverDir);

            // Read MapList.txt
            std::ifstream inFile(mapListPath);
            if (!inFile.is_open())
            {
                BotMod::Logger::Warn(BotMod::LogCategory::MapList, "MapList.txt not found at {}", mapListPath);
                return false;
            }

            std::vector<std::string> entries;
            std::string line;
            while (std::getline(inFile, line))
            {
                // Trim whitespace
                size_t start = 0;
                while (start < line.size() && (line[start] == ' ' || line[start] == '\t' || line[start] == '\r' || line[start] == '\n'))
                    start++;
                size_t end = line.size();
                while (end > start && (line[end - 1] == ' ' || line[end - 1] == '\t' || line[end - 1] == '\r' || line[end - 1] == '\n'))
                    end--;

                std::string trimmed = line.substr(start, end - start);

                // Skip empty lines and comments
                if (!trimmed.empty() && trimmed[0] != ';' && trimmed[0] != '#')
                {
                    entries.push_back(trimmed);
                }
            }
            inFile.close();

            if (entries.empty())
            {
                BotMod::Logger::Warn(BotMod::LogCategory::MapList, "MapList.txt is empty or contains no valid entries");
                return false;
            }

            // Randomize entries using Fisher-Yates shuffle
            std::random_device rd;
            std::mt19937 gen(rd());
            std::shuffle(entries.begin(), entries.end(), gen);

            // Write to RandomMapList.txt
            std::ofstream outFile(randomMapListPath);
            if (!outFile.is_open())
            {
                BotMod::Logger::Error(BotMod::LogCategory::MapList, "Failed to create RandomMapList.txt at {}", randomMapListPath);
                return false;
            }

            for (const auto& entry : entries)
            {
                outFile << entry << "\n";
            }
            outFile.close();

            BotMod::Logger::LogMapListOp("randomized", entries.size(), randomMapListPath);

            return true;
        }

    typedef HRESULT(WINAPI* tDirectInput8Create)(
        HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN
        );
    typedef HRESULT(WINAPI* tDllCanUnloadNow)(void);
    typedef HRESULT(WINAPI* tDllGetClassObject)(REFCLSID, REFIID, LPVOID*);
    typedef HRESULT(WINAPI* tDllRegisterServer)(void);
    typedef HRESULT(WINAPI* tDllUnregisterServer)(void);

    void LogExportFallback(const char* exportName, const char* reason, HRESULT fallbackHr)
    {
        BotMod::Logger::Warn(BotMod::LogCategory::General,
            "Export fallback: {} ({}) -> hr=0x{:08X} (err={})",
            exportName, reason, (unsigned int)fallbackHr, GetLastError());
    }

    void InitPaths(HMODULE hSelf)
    {
        char dir[MAX_PATH] = {};
        GetModuleFileNameA(hSelf, dir, MAX_PATH);

        char* lastSlash = strrchr(dir, '\\');
        if (lastSlash)
            *(lastSlash + 1) = '\0';

        snprintf(g_IniPath, MAX_PATH, "%sBotSettingsEnhanced.ini", dir);
        snprintf(g_OrigDllPath, MAX_PATH, "%sdinput8_orig.dll", dir);
    }

    BOOL LoadOriginalDLL()
    {
        if (g_LocksInit)
            EnterCriticalSection(&g_LoadLock);

        if (hOrig)
        {
            if (g_LocksInit)
                LeaveCriticalSection(&g_LoadLock);
            return TRUE;
        }

        HMODULE loaded = LoadLibraryA(g_OrigDllPath);
        if (!loaded)
        {
            DWORD err = GetLastError();
            if (g_LocksInit)
                LeaveCriticalSection(&g_LoadLock);

            BotMod::Logger::Error(BotMod::LogCategory::General, "Failed to load {} (err={}).", g_OrigDllPath, err);
            return FALSE;
        }

        hOrig = loaded;

        if (g_LocksInit)
            LeaveCriticalSection(&g_LoadLock);

        MODULEINFO mi = {};
        if (GetModuleInformation(GetCurrentProcess(), hOrig, &mi, sizeof(mi)))
        {
            BotMod::Logger::Info(BotMod::LogCategory::General,
                "Loaded dinput8_orig.dll. Base={:p} Size=0x{:X} Target(Base+RVA)={:p} (RVA=0x{:llX})",
                static_cast<void*>(mi.lpBaseOfDll), mi.SizeOfImage,
                static_cast<void*>((BYTE*)mi.lpBaseOfDll + kTargetRva), (unsigned long long)kTargetRva);
        }
        else
        {
            BotMod::Logger::Warn(BotMod::LogCategory::General, "Loaded dinput8_orig.dll (GetModuleInformation failed).");
        }

        return TRUE;
    }

    BOOL InitChatTable(BYTE* moduleBase, DWORD sizeOfImage)
    {
        size_t tableBytes = (size_t)kChatTopicCount * kChatSlotsPerTopic * sizeof(const wchar_t*);
        if (kChatTableRva + tableBytes > sizeOfImage)
        {
            BotMod::Logger::Warn(BotMod::LogCategory::BotChat, "Chat table RVA out of bounds; custom chat disabled.");
            return FALSE;
        }

        const wchar_t** table = (const wchar_t**)(moduleBase + kChatTableRva);
        const wchar_t* firstPtr = table[0];
        if ((const BYTE*)firstPtr < moduleBase || (const BYTE*)firstPtr >= moduleBase + sizeOfImage ||
            wcscmp(firstPtr, L"got the flag") != 0)
        {
            BotMod::Logger::Warn(BotMod::LogCategory::BotChat, "Chat table signature mismatch at 0x2CB410; custom chat disabled.");
            return FALSE;
        }

        for (int t = 0; t < kChatTopicCount; t++)
        {
            for (int s = 0; s < kChatSlotsPerTopic; s++)
            {
                const wchar_t* ptr = table[t * kChatSlotsPerTopic + s];
                if ((const BYTE*)ptr >= moduleBase && (const BYTE*)ptr < moduleBase + sizeOfImage)
                    g_OriginalChatDefaults[t][s] = ptr;
            }
        }

        g_ChatTablePtr = table;
        g_ChatTableValid = TRUE;
        BotMod::Logger::Info(BotMod::LogCategory::BotChat,
            "Verified BotChat pointer table at {:p} ({} topics x {} slots).",
            (void*)table, kChatTopicCount, kChatSlotsPerTopic);
        return TRUE;
    }

    DWORD NextChatRand()
    {
        DWORD x = g_ChatRngState;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        g_ChatRngState = x;
        return x;
    }

    void ApplyChatTableFromConfig(const IniConfig& cfg, bool logApply)
    {
        if (!g_ChatTableValid || !g_ChatTablePtr)
            return;

        int nextBuf = 1 - g_ActiveChatBuffer;
        const wchar_t* newPtrs[kChatTopicCount * kChatSlotsPerTopic] = {};

        for (int t = 0; t < kChatTopicCount; t++)
        {
            const std::vector<std::wstring>& src = cfg.chatLines[t];
            if (!cfg.enableCustomChat || src.empty())
            {
                for (int s = 0; s < kChatSlotsPerTopic; s++)
                {
                    g_ChatSlotBuffers[nextBuf][t][s] = g_OriginalChatDefaults[t][s];
                    newPtrs[t * kChatSlotsPerTopic + s] = g_ChatSlotBuffers[nextBuf][t][s].c_str();
                }
                continue;
            }

            if (src.size() <= (size_t)kChatSlotsPerTopic)
            {
                for (int s = 0; s < kChatSlotsPerTopic; s++)
                {
                    g_ChatSlotBuffers[nextBuf][t][s] = src[(size_t)s % src.size()];
                    newPtrs[t * kChatSlotsPerTopic + s] = g_ChatSlotBuffers[nextBuf][t][s].c_str();
                }
            }
            else
            {
                // Reservoir / random sample of 6 distinct lines from src
                std::vector<size_t> indices(src.size());
                for (size_t i = 0; i < src.size(); i++)
                    indices[i] = i;
                for (int s = 0; s < kChatSlotsPerTopic; s++)
                {
                    size_t pick = (size_t)s + (NextChatRand() % (DWORD)(src.size() - (size_t)s));
                    size_t tmp = indices[s];
                    indices[s] = indices[pick];
                    indices[pick] = tmp;

                    g_ChatSlotBuffers[nextBuf][t][s] = src[indices[s]];
                    newPtrs[t * kChatSlotsPerTopic + s] = g_ChatSlotBuffers[nextBuf][t][s].c_str();
                }
            }
        }

        size_t tableBytes = sizeof(newPtrs);
        DWORD oldProtect = 0;
        if (!VirtualProtect((LPVOID)g_ChatTablePtr, tableBytes, PAGE_READWRITE, &oldProtect))
        {
            BotMod::Logger::Error(BotMod::LogCategory::BotChat,
                "VirtualProtect failed on chat table {:p} (err={}).",
                (void*)g_ChatTablePtr, GetLastError());
            return;
        }

        memcpy((void*)g_ChatTablePtr, newPtrs, tableBytes);

        DWORD ignored = 0;
        VirtualProtect((LPVOID)g_ChatTablePtr, tableBytes, oldProtect, &ignored);

        g_ActiveChatBuffer = nextBuf;

        if (logApply)
        {
            size_t totalLines = 0;
            for (int t = 0; t < kChatTopicCount; t++)
                totalLines += cfg.chatLines[t].size();
            BotMod::Logger::Info(BotMod::LogCategory::BotChat,
                "Applied BotChat pointer table (custom={}, rotate_ms={}, total_lines={}).",
                cfg.enableCustomChat ? 1 : 0, (unsigned long)cfg.chatRotateIntervalMs, totalLines);
        }
    }

    void LogFloatBlock(BotMod::LogLevel level, const char* prefix, const float vals[kAimFieldCount])
    {
        BotMod::Logger::Log(BotMod::LogCategory::AimProfile, level,
            "{} [{:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}]",
            prefix,
            vals[0], vals[1], vals[2], vals[3],
            vals[4], vals[5], vals[6], vals[7]);
    }

    BOOL WriteAndVerifyBlock(BYTE* address, const float target[kAimFieldCount], const char* reason)
    {
        MEMORY_BASIC_INFORMATION mbi = {};
        if (VirtualQuery(address, &mbi, sizeof(mbi)) == 0)
        {
            BotMod::Logger::Error(BotMod::LogCategory::Memory,
                "VirtualQuery failed at {:p} (err={}).", static_cast<void*>(address), GetLastError());
            return FALSE;
        }

        DWORD oldProtect = 0;
        if (!VirtualProtect(address, sizeof(float) * kAimFieldCount, PAGE_READWRITE, &oldProtect))
        {
            BotMod::Logger::Error(BotMod::LogCategory::Memory,
                "VirtualProtect(RW) failed at {:p} (err={}).", static_cast<void*>(address), GetLastError());
            return FALSE;
        }

        memcpy(address, target, sizeof(float) * kAimFieldCount);

        float verify[kAimFieldCount] = {};
        memcpy(verify, address, sizeof(verify));

        DWORD ignored = 0;
        VirtualProtect(address, sizeof(float) * kAimFieldCount, oldProtect, &ignored);

        BOOL exactMatch = (memcmp(verify, target, sizeof(verify)) == 0);

        BotMod::Logger::Log(BotMod::LogCategory::Memory,
                    exactMatch ? BotMod::LogLevel::Info : BotMod::LogLevel::Error,
                    "WRITE ({}) at {:p} | RegionBase={:p} Protect=0x{:lX}->0x{:lX} State=0x{:lX} Type=0x{:lX} | Verify={}",
                    reason, static_cast<void*>(address), static_cast<void*>(mbi.BaseAddress),
                    oldProtect, mbi.Protect, mbi.State, mbi.Type,
                    exactMatch ? "OK" : "MISMATCH");

                if (!exactMatch)
                {
                    LogFloatBlock(BotMod::LogLevel::Error, "  TARGET", target);
                    LogFloatBlock(BotMod::LogLevel::Error, "  VERIFY", verify);
                }

        return exactMatch;
    }

    uint32_t* __fastcall Hook_GetAimProfile(uint32_t* outProfile, int category)
    {
        float localAim[kAimFieldCount];
        AcquireSRWLockShared(&g_AimLock);
        memcpy(localAim, g_ActiveAimValues, sizeof(localAim));
        ReleaseSRWLockShared(&g_AimLock);

        memcpy(outProfile, localAim, sizeof(localAim));

        // Preserve original per-category sway/spread fields at indices 8..10
        outProfile[8] = 0x3c75c28f;  // 0.015f
        outProfile[9] = 0x3a51b717;  // 0.0008f
        outProfile[10] = 0x3d0f5c29; // 0.035f

        if (category == 2)
        {
            outProfile[9] = 0x3a9d4952;  // 0.0012f
        }
        else if (category == 3)
        {
            outProfile[10] = 0x3d3851ec; // 0.045f
        }
        else if (category == 4)
        {
            outProfile[10] = 0x3d75c28f; // 0.06f
            outProfile[9] = 0x3a83126f;  // 0.001f
        }
        else if (category == 0)
        {
            outProfile[9] = 0;           // 0.0f
            outProfile[10] = 0x3d75c28f; // 0.06f
        }

        return outProfile;
    }

    BOOL InstallAimProfileHook(BYTE* moduleBase, DWORD sizeOfImage)
    {
        if (g_AimHookInstalled)
            return TRUE;

        if (kAimProfileFuncRva + 48 > sizeOfImage)
        {
            BotMod::Logger::Error(BotMod::LogCategory::Hooks,
                "AimProfileFunc RVA 0x{:llX} out of bounds for SizeOfImage 0x{:X}.",
                (unsigned long long)kAimProfileFuncRva, sizeOfImage);
            return FALSE;
        }

        BYTE* fnAddr = moduleBase + kAimProfileFuncRva;
        BYTE probe[48] = {};
        memcpy(probe, fnAddr, sizeof(probe));

        // Sanity check: FUN_180247960 writes immediate 0x435c0000 (220.0f) near its prologue.
        const BYTE sigBytes[4] = { 0x00, 0x00, 0x5C, 0x43 };
        BOOL foundSig = FALSE;
        for (size_t i = 0; i + sizeof(sigBytes) <= sizeof(probe); i++)
        {
            if (memcmp(probe + i, sigBytes, sizeof(sigBytes)) == 0)
            {
                foundSig = TRUE;
                break;
            }
        }

        char hexBuf[64] = {};
        int hexPos = 0;
        for (int i = 0; i < 16; i++)
            hexPos += snprintf(hexBuf + hexPos, sizeof(hexBuf) - hexPos, "%02X ", probe[i]);

        if (!foundSig)
        {
            BotMod::Logger::Warn(BotMod::LogCategory::Hooks,
                "Skipping FUN_180247960 hook at {:p} (0x435c0000 sig not found). Bytes: {}",
                static_cast<void*>(fnAddr), hexBuf);
            return FALSE;
        }

        // 12-byte x64 absolute jump: mov rax, Hook_GetAimProfile; jmp rax
        BYTE patch[12] = { 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0 };
        uintptr_t hookAddr = (uintptr_t)&Hook_GetAimProfile;
        memcpy(patch + 2, &hookAddr, sizeof(hookAddr));

        DWORD oldProtect = 0;
        if (!VirtualProtect(fnAddr, sizeof(patch), PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            BotMod::Logger::Error(BotMod::LogCategory::Hooks,
                "VirtualProtect(RWX) failed at {:p} for FUN_180247960 (err={}).",
                static_cast<void*>(fnAddr), GetLastError());
            return FALSE;
        }

        memcpy(fnAddr, patch, sizeof(patch));
        FlushInstructionCache(GetCurrentProcess(), fnAddr, sizeof(patch));

        DWORD ignored = 0;
        VirtualProtect(fnAddr, sizeof(patch), oldProtect, &ignored);

        g_AimHookInstalled = TRUE;
        BotMod::Logger::Info(BotMod::LogCategory::Hooks,
            "Hooked FUN_180247960 at {:p} -> {:p} (prologue: {})",
            static_cast<void*>(fnAddr), (void*)hookAddr, hexBuf);
        return TRUE;
    }

    // Chat command hook for in-game aim settings modification
    typedef void(__fastcall* tChatHandler)(void* player, void* message, void* param3, void* param4);
    tChatHandler g_OriginalChatHandler = nullptr;
    BOOL g_ChatHookInstalled = FALSE;

    void __fastcall Hook_ChatHandler(void* player, void* message, void* param3, void* param4)
    {
        // Extract chat message text
        // message is a ServerPlayerChatMessage object
        // The message text is at offset 0x38 (wide string pointer, based on dump analysis)
        if (message)
        {
            const wchar_t* wideChatText = *(const wchar_t**)((uintptr_t)message + 0x38);
            if (wideChatText && wideChatText[0] == L'!')
            {
                // Convert wide string to narrow for parsing
                char chatText[256];
                size_t converted = 0;
                wcstombs_s(&converted, chatText, sizeof(chatText), wideChatText, _TRUNCATE);

                // Log all chat commands for debugging
                BotMod::Logger::Info(BotMod::LogCategory::ChatCommands, "Chat command received: {}", chatText);

                // Parse command
                float value = 0.0f;
                int fieldIndex = -1;
                bool handled = false;
                if (sscanf_s(chatText, "!fov %f", &value) == 1)
                {
                    fieldIndex = 0;
                }
                else if (sscanf_s(chatText, "!response %f", &value) == 1)
                {
                    fieldIndex = 1;
                }
                else if (sscanf_s(chatText, "!reaction %f", &value) == 1)
                {
                    fieldIndex = 2;
                }
                else if (sscanf_s(chatText, "!yaw %f", &value) == 1)
                {
                    fieldIndex = 3;
                }
                else if (sscanf_s(chatText, "!pitch %f", &value) == 1)
                {
                    fieldIndex = 4;
                }
                else if (sscanf_s(chatText, "!bias %f", &value) == 1)
                {
                    fieldIndex = 5;
                }
                else if (sscanf_s(chatText, "!tolerance %f", &value) == 1)
                {
                    fieldIndex = 6;
                }
                else if (sscanf_s(chatText, "!radius %f", &value) == 1)
                {
                    fieldIndex = 7;
                }

                if (fieldIndex >= 0)
                {
                    // Update active values (used by aim hook)
                    AcquireSRWLockExclusive(&g_AimLock);
                    g_ActiveAimValues[fieldIndex] = value;
                    ReleaseSRWLockExclusive(&g_AimLock);

                    // Update global config and write to INI
                    if (g_ConfigLoaded)
                    {
                        g_CurrentConfig.aim[fieldIndex] = value;
                        UpdateAimValue(g_IniPath, g_CurrentConfig, fieldIndex, value, [](::LogLevel level, const char* msg) {
                            BotMod::Logger::Log(BotMod::LogCategory::Config, static_cast<BotMod::LogLevel>(level), "{}", msg);
                        });
                        BotMod::Logger::Info(BotMod::LogCategory::ChatCommands,
                            "Chat command: !{} {:.4f} (saved to INI)",
                            kFieldNames[fieldIndex], value);
                    }
                    else
                    {
                        BotMod::Logger::Info(BotMod::LogCategory::ChatCommands,
                            "Chat command: !{} {:.4f} (config not loaded yet)",
                            kFieldNames[fieldIndex], value);
                    }
                    handled = true;
                }
                if (!handled)
                {
                    BotMod::Logger::Info(BotMod::LogCategory::ChatCommands,
                        "Chat command not recognized: {}", chatText);
                }
            }
        }

        // Call original handler
        if (g_OriginalChatHandler)
        {
            g_OriginalChatHandler(player, message, param3, param4);
        }
    }

    BOOL InstallChatHook()
    {
        if (g_ChatHookInstalled)
            return TRUE;

        BotMod::Logger::Info(BotMod::LogCategory::Hooks, "InstallChatHook: Attempting to install chat command hook...");

        char exePath[MAX_PATH] = {};
        GetModuleFileNameA(NULL, exePath, MAX_PATH);
        const char* exeName = strrchr(exePath, '\\');
        exeName = exeName ? (exeName + 1) : exePath;
        if (_stricmp(exeName, "bf4_Server_Final.exe") != 0)
        {
            BotMod::Logger::Info(BotMod::LogCategory::Hooks,
                "Host process is '{}' (not bf4_Server_Final.exe); skipping chat hook.", exeName);
            return FALSE;
        }

        HMODULE hExe = GetModuleHandleA(NULL);
        MODULEINFO mi = {};
        if (!hExe || !GetModuleInformation(GetCurrentProcess(), hExe, &mi, sizeof(mi)))
        {
            BotMod::Logger::Warn(BotMod::LogCategory::Hooks, "Could not query host exe module info; skipping chat hook.");
            return FALSE;
        }

        BotMod::Logger::Info(BotMod::LogCategory::Hooks,
        "InstallChatHook: Host exe base={:p}, size=0x{:X}, ChatHandler RVA=0x{:llX}",
        mi.lpBaseOfDll, mi.SizeOfImage, (unsigned long long)kChatHandlerRva);

        if (kChatHandlerRva + 32 > mi.SizeOfImage)
        {
            BotMod::Logger::Warn(BotMod::LogCategory::Hooks, "ChatHandler RVA out of bounds; skipping chat hook.");
            return FALSE;
        }

        BYTE* fnAddr = (BYTE*)mi.lpBaseOfDll + kChatHandlerRva;
        BYTE probe[32] = {};
        memcpy(probe, fnAddr, sizeof(probe));

        char hexBuf[64] = {};
        int hexPos = 0;
        for (int i = 0; i < 16; i++)
            hexPos += snprintf(hexBuf + hexPos, sizeof(hexBuf) - hexPos, "%02X ", probe[i]);

        BotMod::Logger::Info(BotMod::LogCategory::Hooks,
            "InstallChatHook: ChatHandler at {:p}, prologue: {}", static_cast<void*>(fnAddr), hexBuf);

        if (probe[0] == 0x00 || probe[0] == 0xCC)
        {
            BotMod::Logger::Warn(BotMod::LogCategory::Hooks,
                "Skipping ChatHandler hook at {:p} (unexpected bytes: {}).", static_cast<void*>(fnAddr), hexBuf);
            return FALSE;
        }

        // 12-byte x64 absolute jump: mov rax, Hook_ChatHandler; jmp rax
        BYTE patch[12] = { 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0 };
        uintptr_t hookAddr = (uintptr_t)&Hook_ChatHandler;
        memcpy(patch + 2, &hookAddr, sizeof(hookAddr));

        DWORD oldProtect = 0;
        DWORD ignored = 0;
        if (!VirtualProtect(fnAddr, sizeof(patch), PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            BotMod::Logger::Error(BotMod::LogCategory::Hooks,
                "VirtualProtect(RWX) failed at {:p} for ChatHandler hook (err={}).",
                static_cast<void*>(fnAddr), GetLastError());
            return FALSE;
        }

        // Save original bytes (first 12 bytes)
        BYTE originalBytes[12];
        memcpy(originalBytes, fnAddr, sizeof(originalBytes));

        // Create trampoline: allocate executable memory
        // Trampoline = original bytes + jump to original function + 12
        BYTE* trampoline = (BYTE*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!trampoline)
        {
            BotMod::Logger::Error(BotMod::LogCategory::Hooks,
                "VirtualAlloc failed for ChatHandler trampoline (err={}).", GetLastError());
            VirtualProtect(fnAddr, sizeof(patch), oldProtect, &ignored);
            return FALSE;
        }

        // Copy original bytes to trampoline
        memcpy(trampoline, originalBytes, 12);

        // Add jump to original function + 12 (skip overwritten bytes)
        BYTE jmpBack[12] = { 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0 };
        uintptr_t jmpBackAddr = (uintptr_t)(fnAddr + 12);
        memcpy(jmpBack + 2, &jmpBackAddr, sizeof(jmpBackAddr));
        memcpy(trampoline + 12, jmpBack, sizeof(jmpBack));

        g_OriginalChatHandler = (tChatHandler)trampoline;

        // Apply hook
        memcpy(fnAddr, patch, sizeof(patch));
        FlushInstructionCache(GetCurrentProcess(), fnAddr, sizeof(patch));

        VirtualProtect(fnAddr, sizeof(patch), oldProtect, &ignored);

        g_ChatHookInstalled = TRUE;
        BotMod::Logger::LogHookInstall("ChatHandler", fnAddr, (void*)hookAddr, true, hexBuf);
        return TRUE;
    }

    // ============================================================================
    // MapList Randomization Hook - Redirects MapList.txt to RandomMapList.txt
    // ============================================================================

    // Original function pointer for FUN_1407BF9B0 (VFS file open)
    typedef void(__fastcall* tFileOpenFunc)(int64_t param_1, int64_t* param_2);
    tFileOpenFunc g_OriginalFileOpenFunc = nullptr;
    BOOL g_FileOpenHookInstalled = FALSE;

    void __fastcall Hook_FileOpenFunc(int64_t param_1, int64_t* param_2)
    {
        // param_2 (in RDX) is the file path string
        // Check if the path contains "MapList.txt" (case-insensitive)
        if (param_2)
        {
            const char* path = (const char*)param_2;
            // Case-insensitive search for MapList.txt
            const char* target = "MapList.txt";
            bool found = false;
            const char* matchPos = nullptr;

            // Simple case-insensitive search
            for (const char* p = path; *p; p++)
            {
                if (_strnicmp(p, target, strlen(target)) == 0)
                {
                    found = true;
                    matchPos = p;
                    break;
                }
            }

            if (found)
            {
                // Replace MapList.txt with RandomMapList.txt in the path
                BotMod::Logger::Info(BotMod::LogCategory::MapList, "Intercepted MapList.txt open, redirecting to RandomMapList.txt: {}", path);

                // The path is likely in format: \server\instance\Admin\MapList.txt
                // We'll create a modified path on the stack and pass it instead
                static char redirectedPath[MAX_PATH] = {};
                strncpy_s(redirectedPath, path, MAX_PATH - 1);
                char* mapListPos = redirectedPath + (matchPos - path);
                if (mapListPos)
                {
                    // Replace "MapList.txt" with "RandomMapList.txt"
                    strcpy_s(mapListPos, MAX_PATH - (mapListPos - redirectedPath), "RandomMapList.txt");
                    // Call original with redirected path
                    if (g_OriginalFileOpenFunc)
                    {
                        g_OriginalFileOpenFunc(param_1, (int64_t*)redirectedPath);
                        return;
                    }
                }
            }
        }

        // Call original for all other files
        if (g_OriginalFileOpenFunc)
        {
            g_OriginalFileOpenFunc(param_1, param_2);
        }
    }

    BOOL InstallFileOpenHook()
    {
        if (g_FileOpenHookInstalled)
            return TRUE;

        BotMod::Logger::Info(BotMod::LogCategory::Hooks, "InstallFileOpenHook: Attempting to install file open hook...");

        char exePath[MAX_PATH] = {};
        GetModuleFileNameA(NULL, exePath, MAX_PATH);
        const char* exeName = strrchr(exePath, '\\');
        exeName = exeName ? (exeName + 1) : exePath;
        if (_stricmp(exeName, "bf4_Server_Final.exe") != 0)
        {
            BotMod::Logger::Info(BotMod::LogCategory::Hooks,
                "Host process is '{}' (not bf4_Server_Final.exe); skipping file open hook.", exeName);
            return FALSE;
        }

        HMODULE hExe = GetModuleHandleA(NULL);
        MODULEINFO mi = {};
        if (!hExe || !GetModuleInformation(GetCurrentProcess(), hExe, &mi, sizeof(mi)))
        {
            BotMod::Logger::Warn(BotMod::LogCategory::Hooks, "Could not query host exe module info; skipping file open hook.");
            return FALSE;
        }

        BotMod::Logger::Info(BotMod::LogCategory::Hooks,
        "InstallFileOpenHook: Host exe base={:p}, size=0x{:X}, FileOpenFunc RVA=0x{:llX}",
        mi.lpBaseOfDll, mi.SizeOfImage, (unsigned long long)kFileOpenFuncRva);

        if (kFileOpenFuncRva + 32 > mi.SizeOfImage)
        {
            BotMod::Logger::Warn(BotMod::LogCategory::Hooks, "FileOpenFunc RVA out of bounds; skipping file open hook.");
            return FALSE;
        }

        BYTE* fnAddr = (BYTE*)mi.lpBaseOfDll + kFileOpenFuncRva;
        BYTE probe[32] = {};
        memcpy(probe, fnAddr, sizeof(probe));

        char hexBuf[64] = {};
        int hexPos = 0;
        for (int i = 0; i < 16; i++)
            hexPos += snprintf(hexBuf + hexPos, sizeof(hexBuf) - hexPos, "%02X ", probe[i]);

        BotMod::Logger::Info(BotMod::LogCategory::Hooks,
            "InstallFileOpenHook: FileOpenFunc at {:p}, prologue: {}", static_cast<void*>(fnAddr), hexBuf);

        if (probe[0] == 0x00 || probe[0] == 0xCC)
        {
            BotMod::Logger::Warn(BotMod::LogCategory::Hooks,
                "Skipping FileOpenFunc hook at {:p} (unexpected bytes: {}).", static_cast<void*>(fnAddr), hexBuf);
            return FALSE;
        }

        // 12-byte x64 absolute jump: mov rax, Hook_FileOpenFunc; jmp rax
        BYTE patch[12] = { 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0 };
        uintptr_t hookAddr = (uintptr_t)&Hook_FileOpenFunc;
        memcpy(patch + 2, &hookAddr, sizeof(hookAddr));

        DWORD oldProtect = 0;
        DWORD ignored = 0;
        if (!VirtualProtect(fnAddr, sizeof(patch), PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            BotMod::Logger::Error(BotMod::LogCategory::Hooks,
                "VirtualProtect(RWX) failed at {:p} for FileOpenFunc hook (err={}).",
                static_cast<void*>(fnAddr), GetLastError());
            return FALSE;
        }

        // Save original bytes (first 12 bytes)
        BYTE originalBytes[12];
        memcpy(originalBytes, fnAddr, sizeof(originalBytes));

        // Create trampoline: allocate executable memory
        // Trampoline = original bytes + jump to original function + 12
        BYTE* trampoline = (BYTE*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!trampoline)
        {
            BotMod::Logger::Error(BotMod::LogCategory::Hooks,
                "VirtualAlloc failed for FileOpenFunc trampoline (err={}).", GetLastError());
            VirtualProtect(fnAddr, sizeof(patch), oldProtect, &ignored);
            return FALSE;
        }

        // Copy original bytes to trampoline
        memcpy(trampoline, originalBytes, 12);

        // Add jump to original function + 12 (skip overwritten bytes)
        BYTE jmpBack[12] = { 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0 };
        uintptr_t jmpBackAddr = (uintptr_t)(fnAddr + 12);
        memcpy(jmpBack + 2, &jmpBackAddr, sizeof(jmpBackAddr));
        memcpy(trampoline + 12, jmpBack, sizeof(jmpBack));

        g_OriginalFileOpenFunc = (tFileOpenFunc)trampoline;

        // Apply hook
        memcpy(fnAddr, patch, sizeof(patch));
        FlushInstructionCache(GetCurrentProcess(), fnAddr, sizeof(patch));

        VirtualProtect(fnAddr, sizeof(patch), oldProtect, &ignored);

        g_FileOpenHookInstalled = TRUE;
        BotMod::Logger::LogHookInstall("FileOpenFunc", fnAddr, (void*)hookAddr, true, hexBuf);
        return TRUE;
    }


    DWORD WINAPI PatchThread(LPVOID)
        {
            // Initialize logging (synchronous file-based, no spdlog to avoid crashes)
            char logDir[MAX_PATH] = {};
            GetModuleFileNameA(NULL, logDir, MAX_PATH);
            char* logDirSlash = strrchr(logDir, '\\');
            if (logDirSlash)
                *(logDirSlash + 1) = '\0';
            char logsSubdir[MAX_PATH] = {};
            snprintf(logsSubdir, MAX_PATH, "%slogs\\BotSettingsEnhanced", logDir);
            CreateDirectoryA(logsSubdir, NULL);
            BotMod::Logger::Initialize(logsSubdir);

            BotMod::Logger::Info(BotMod::LogCategory::General, "Proxy DLL thread started. INI={}", g_IniPath);

            if (!LoadOriginalDLL())
                return 1;

            MODULEINFO mi = {};
            if (!GetModuleInformation(GetCurrentProcess(), hOrig, &mi, sizeof(mi)))
            {
                BotMod::Logger::Error(BotMod::LogCategory::General, "Could not query dinput8_orig.dll module info; aborting patch loop.");
                return 1;
            }

            BYTE* targetAddr = (BYTE*)mi.lpBaseOfDll + kTargetRva;
            if (kTargetRva + sizeof(float) * kAimFieldCount > mi.SizeOfImage)
            {
                BotMod::Logger::Error(BotMod::LogCategory::General,
                    "Target RVA 0x{:llX} out of bounds for SizeOfImage 0x{:X}.",
                    (unsigned long long)kTargetRva, mi.SizeOfImage);
                return 1;
            }

            InstallAimProfileHook((BYTE*)mi.lpBaseOfDll, mi.SizeOfImage);

            InitChatTable((BYTE*)mi.lpBaseOfDll, mi.SizeOfImage);
            InstallBotNameHook();
            InstallChatHook();
            // InstallFileOpenHook(); // Disabled - causes crash on server launch (not in v0.2)

            IniConfig cfg;
            ULONGLONG lastIniWriteTime = 0;
            SyncAndLoadIni(g_IniPath, g_OriginalChatDefaults, cfg, lastIniWriteTime, [](::LogLevel level, const char* msg) {
                BotMod::Logger::Log(BotMod::LogCategory::Config, static_cast<BotMod::LogLevel>(level), "{}", msg);
            });
            g_CurrentConfig = cfg; // Store initial config globally
            g_ConfigLoaded = TRUE;
            ApplyChatTableFromConfig(cfg, true);
            SyncNameConfig(cfg);

            // Randomize MapList on server start - Disabled (not in v0.2, causes crash)
            // char serverDir[MAX_PATH] = {};
            // strncpy_s(serverDir, g_IniPath, MAX_PATH);
            // char* lastSlash = strrchr(serverDir, '\\');
            // if (lastSlash)
            // {
            //     *lastSlash = '\0'; // Remove the INI filename
            //     lastSlash = strrchr(serverDir, '\\');
            //     if (lastSlash)
            //     {
            //         *lastSlash = '\0'; // Go up one more level to get server root
            //     }
            // }
            // RandomizeMapList(serverDir);

            DWORD lastChatRotateTick = GetTickCount();

            float prevValues[kAimFieldCount] = {};
            unsigned int prevMask = 0;
            BOOL initialized = FALSE;

            while (TRUE)
            {
                WIN32_FILE_ATTRIBUTE_DATA fad = {};
                if (GetFileAttributesExA(g_IniPath, GetFileExInfoStandard, &fad))
                {
                    ULONGLONG curWriteTime = ((ULONGLONG)fad.ftLastWriteTime.dwHighDateTime << 32) | fad.ftLastWriteTime.dwLowDateTime;
                    if (curWriteTime != lastIniWriteTime)
                    {
                        BotMod::Logger::Info(BotMod::LogCategory::Config, "Detected BotSettingsEnhanced.ini modification; reloading.");
                        SyncAndLoadIni(g_IniPath, g_OriginalChatDefaults, cfg, lastIniWriteTime, [](::LogLevel level, const char* msg) {
                            BotMod::Logger::Log(BotMod::LogCategory::Config, static_cast<BotMod::LogLevel>(level), "{}", msg);
                        });
                        g_CurrentConfig = cfg; // Update global config
                        ApplyChatTableFromConfig(cfg, true);
                        SyncNameConfig(cfg);

                        lastChatRotateTick = GetTickCount();
                    }
                }
                else
                {
                    BotMod::Logger::Warn(BotMod::LogCategory::Config, "BotSettingsEnhanced.ini missing; recreating defaults.");
                    SyncAndLoadIni(g_IniPath, g_OriginalChatDefaults, cfg, lastIniWriteTime, [](::LogLevel level, const char* msg) {
                        BotMod::Logger::Log(BotMod::LogCategory::Config, static_cast<BotMod::LogLevel>(level), "{}", msg);
                    });
                    g_CurrentConfig = cfg; // Update global config
                    ApplyChatTableFromConfig(cfg, true);
                    SyncNameConfig(cfg);

                    lastChatRotateTick = GetTickCount();
                }

                if (cfg.enableCustomChat && (GetTickCount() - lastChatRotateTick >= cfg.chatRotateIntervalMs))
                {
                    ApplyChatTableFromConfig(cfg, false);
                    lastChatRotateTick = GetTickCount();
                }

                // Sync from global config (updated by chat commands)
                cfg = g_CurrentConfig;

                const float* values = cfg.aim;
                unsigned int mask = cfg.patchMask & kDefaultMask;

                float current[kAimFieldCount] = {};
                memcpy(current, targetAddr, sizeof(current));

                float target[kAimFieldCount] = {};
                memcpy(target, current, sizeof(target));

                BOOL iniChanged = !initialized || (mask != prevMask) ||
                    (memcmp(values, prevValues, sizeof(values)) != 0);

                BOOL memDiffers = FALSE;
                char diffBuf[512] = {};
                int pos = snprintf(diffBuf, sizeof(diffBuf), "DIFF at {:p}: ", static_cast<void*>(targetAddr));

                for (int i = 0; i < kAimFieldCount; i++)
                {
                    if ((mask & (1u << i)) == 0)
                        continue;

                    target[i] = values[i];
                    if (memcmp(&current[i], &target[i], sizeof(float)) != 0)
                    {
                        memDiffers = TRUE;
                        if (pos < (int)sizeof(diffBuf) - 48)
                        {
                            pos += snprintf(diffBuf + pos, sizeof(diffBuf) - pos,
                                "[%d:%s %.4f->%.4f] ", i, kFieldNames[i], current[i], target[i]);
                        }
                    }
                }

                if (!initialized)
                {
                    AcquireSRWLockExclusive(&g_AimLock);
                    for (int i = 0; i < kAimFieldCount; i++)
                        g_ActiveAimValues[i] = ((mask & (1u << i)) != 0) ? values[i] : kDefaultAimValues[i];
                    ReleaseSRWLockExclusive(&g_AimLock);

                    BotMod::Logger::Log(BotMod::LogCategory::AimProfile, BotMod::LogLevel::Info, "INIT_MEM [{:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}]",
                        current[0], current[1], current[2], current[3], current[4], current[5], current[6], current[7]);
                    BotMod::Logger::Log(BotMod::LogCategory::AimProfile, BotMod::LogLevel::Info, "INIT_INI [{:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}]",
                        values[0], values[1], values[2], values[3], values[4], values[5], values[6], values[7]);

                    // Use WriteAndVerifyBlock for initial write
                    WriteAndVerifyBlock(targetAddr, target, "initial");

                    memcpy(prevValues, values, sizeof(prevValues));
                    prevMask = mask;
                    initialized = TRUE;
                }
                else if (iniChanged || memDiffers)
                {
                    if (iniChanged)
                    {
                        AcquireSRWLockExclusive(&g_AimLock);
                        for (int i = 0; i < kAimFieldCount; i++)
                            g_ActiveAimValues[i] = ((mask & (1u << i)) != 0) ? values[i] : kDefaultAimValues[i];
                        ReleaseSRWLockExclusive(&g_AimLock);

                        char mBuf[160];
                        snprintf(mBuf, sizeof(mBuf), "INI_CHANGE mask=0x%X (was 0x%X)", mask, prevMask);
                        BotMod::Logger::Info(BotMod::LogCategory::Config, "{}", mBuf);
                        BotMod::Logger::Log(BotMod::LogCategory::AimProfile, BotMod::LogLevel::Info, "  NEW_INI [{:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.4f}]",
                            values[0], values[1], values[2], values[3], values[4], values[5], values[6], values[7]);
                    }
                    if (memDiffers)
                    {
                        BotMod::Logger::Warn(BotMod::LogCategory::AimProfile, "{}", diffBuf);
                    }

                    // Use WriteAndVerifyBlock for updates
                    WriteAndVerifyBlock(targetAddr, target, memDiffers ? "refire_diff" : "ini_sync");

                    memcpy(prevValues, values, sizeof(prevValues));
                    prevMask = mask;
                }

                Sleep(kPollIntervalMs);
            }

            // Cleanup logging on thread exit
            BotMod::Logger::Shutdown();
            return 0;
        }

} // namespace

extern "C" HRESULT WINAPI Proxy_DirectInput8Create(
    HINSTANCE hinst,
    DWORD dwVersion,
    REFIID riidltf,
    LPVOID* ppvOut,
    LPUNKNOWN punkOuter)
{
    if (!LoadOriginalDLL())
    {
        LogExportFallback("DirectInput8Create", "LoadOriginalDLL failed", E_FAIL);
        return E_FAIL;
    }

    tDirectInput8Create fn = (tDirectInput8Create)GetProcAddress(hOrig, "DirectInput8Create");
    if (!fn)
    {
        LogExportFallback("DirectInput8Create", "GetProcAddress missing", E_FAIL);
        return E_FAIL;
    }

    return fn(hinst, dwVersion, riidltf, ppvOut, punkOuter);
}

extern "C" HRESULT WINAPI Proxy_DllCanUnloadNow(void)
{
    if (!LoadOriginalDLL())
    {
        LogExportFallback("DllCanUnloadNow", "LoadOriginalDLL failed", S_FALSE);
        return S_FALSE;
    }

    tDllCanUnloadNow fn = (tDllCanUnloadNow)GetProcAddress(hOrig, "DllCanUnloadNow");
    if (!fn)
    {
        LogExportFallback("DllCanUnloadNow", "GetProcAddress missing", S_FALSE);
        return S_FALSE;
    }

    return fn();
}

extern "C" HRESULT WINAPI Proxy_DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv)
{
    if (!LoadOriginalDLL())
    {
        LogExportFallback("DllGetClassObject", "LoadOriginalDLL failed", E_FAIL);
        return E_FAIL;
    }

    tDllGetClassObject fn = (tDllGetClassObject)GetProcAddress(hOrig, "DllGetClassObject");
    if (!fn)
    {
        LogExportFallback("DllGetClassObject", "GetProcAddress missing", CLASS_E_CLASSNOTAVAILABLE);
        return CLASS_E_CLASSNOTAVAILABLE;
    }

    return fn(rclsid, riid, ppv);
}

extern "C" HRESULT WINAPI Proxy_DllRegisterServer(void)
{
    if (!LoadOriginalDLL())
    {
        LogExportFallback("DllRegisterServer", "LoadOriginalDLL failed", E_FAIL);
        return E_FAIL;
    }

    tDllRegisterServer fn = (tDllRegisterServer)GetProcAddress(hOrig, "DllRegisterServer");
    if (!fn)
    {
        LogExportFallback("DllRegisterServer", "GetProcAddress missing", E_FAIL);
        return E_FAIL;
    }

    return fn();
}

extern "C" HRESULT WINAPI Proxy_DllUnregisterServer(void)
{
    if (!LoadOriginalDLL())
    {
        LogExportFallback("DllUnregisterServer", "LoadOriginalDLL failed", E_FAIL);
        return E_FAIL;
    }

    tDllUnregisterServer fn = (tDllUnregisterServer)GetProcAddress(hOrig, "DllUnregisterServer");
    if (!fn)
    {
        LogExportFallback("DllUnregisterServer", "GetProcAddress missing", E_FAIL);
        return E_FAIL;
    }

    return fn();
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID)
{
    if (fdwReason == DLL_PROCESS_ATTACH)
    {
        InitializeCriticalSection(&g_LoadLock);
        g_LocksInit = TRUE;
        DisableThreadLibraryCalls(hinstDLL);
        InitPaths(hinstDLL);
        CreateThread(NULL, 0, PatchThread, NULL, 0, NULL);
    }
    else if (fdwReason == DLL_PROCESS_DETACH && g_LocksInit)
    {
        BotMod::Logger::Shutdown();
        DeleteCriticalSection(&g_LoadLock);
        g_LocksInit = FALSE;
    }
    return TRUE;
}