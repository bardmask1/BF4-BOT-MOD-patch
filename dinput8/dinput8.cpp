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

#pragma comment(lib, "psapi.lib")

#pragma comment(linker, "/export:DirectInput8Create=Proxy_DirectInput8Create")
#pragma comment(linker, "/export:DllCanUnloadNow=Proxy_DllCanUnloadNow")
#pragma comment(linker, "/export:DllGetClassObject=Proxy_DllGetClassObject")
#pragma comment(linker, "/export:DllRegisterServer=Proxy_DllRegisterServer")
#pragma comment(linker, "/export:DllUnregisterServer=Proxy_DllUnregisterServer")

// Global log path (accessible from OptimizationPatch.cpp)
char g_LogPath[MAX_PATH] = {};

namespace {

    constexpr DWORD kPollIntervalMs = 250;

    constexpr ULONGLONG kPreferredOrigBase = 0x180000000ULL;
    constexpr ULONGLONG kHardcodedTargetVA = 0x180BF6CB0ULL;
    constexpr ULONGLONG kTargetRva = kHardcodedTargetVA - kPreferredOrigBase; // 0xBF6CB0
    constexpr ULONGLONG kAimProfileFuncRva = 0x247960ULL; // FUN_180247960
    constexpr ULONGLONG kChatTableRva = 0x2CB410ULL;      // DAT_1802cb410
    constexpr ULONGLONG kChatHandlerRva = 0x1EF6F0ULL;    // FUN_1401EF6F0 - player.onChat handler in bf4_Server_Final.exe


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
    CRITICAL_SECTION g_LogLock = {};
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
    // Patch Optimizations (internal to proxy DLL)
    // ============================================================================

    // Aim Profile Cache
    static float g_CachedAimProfiles[8][8] = {}; // [category][field]
    static bool g_AimProfileDirty[8] = { true, true, true, true, true, true, true, true };
    static SRWLOCK g_AimProfileCacheLock = SRWLOCK_INIT;

    // Async Logging
    static std::queue<std::string> g_LogQueue;
    static std::mutex g_LogQueueMutex;
    static std::thread g_LogThread;
    static std::atomic<bool> g_LogThreadRunning{ false };
    static FILE* g_LogFile = nullptr;
    static std::atomic<int> g_LogQueueDropped{ 0 };

    // Aim Profile Cache functions
    void InvalidateAimProfileCache(int category) {
        AcquireSRWLockExclusive(&g_AimProfileCacheLock);
        if (category == -1) {
            for (int i = 0; i < 8; i++) g_AimProfileDirty[i] = true;
        } else if (category >= 0 && category < 8) {
            g_AimProfileDirty[category] = true;
        }
        ReleaseSRWLockExclusive(&g_AimProfileCacheLock);
    }

    float* GetCachedAimProfile(int category, float* outProfile) {
        AcquireSRWLockShared(&g_AimProfileCacheLock);
        if (!g_AimProfileDirty[category]) {
            memcpy(outProfile, g_CachedAimProfiles[category], sizeof(float) * 8);
            ReleaseSRWLockShared(&g_AimProfileCacheLock);
            return outProfile;
        }
        ReleaseSRWLockShared(&g_AimProfileCacheLock);
        return nullptr; // Cache miss
    }

    void UpdateAimProfileCache(int category, const float* profile) {
        AcquireSRWLockExclusive(&g_AimProfileCacheLock);
        memcpy(g_CachedAimProfiles[category], profile, sizeof(float) * 8);
        g_AimProfileDirty[category] = false;
        ReleaseSRWLockExclusive(&g_AimProfileCacheLock);
    }

    // Epsilon-Gated Write
    bool EpsilonWriteFloat(float* address, float newValue, float epsilon) {
        float current = *address;
        if (fabsf(current - newValue) <= epsilon) {
            return false; // Skip write - value hasn't meaningfully changed
        }
        *address = newValue;
        return true;
    }

    // Async Logging functions
    static void LogThreadFunc() {
        g_LogFile = fopen(g_LogPath, "a");
        if (!g_LogFile) {
            g_LogFile = stdout;
        }

        while (g_LogThreadRunning.load()) {
            std::string msg;
            {
                std::lock_guard<std::mutex> lock(g_LogQueueMutex);
                if (!g_LogQueue.empty()) {
                    msg = std::move(g_LogQueue.front());
                    g_LogQueue.pop();
                }
            }

            if (!msg.empty()) {
                fwrite(msg.c_str(), 1, msg.size(), g_LogFile);
                fflush(g_LogFile);
            } else {
                Sleep(10);
            }
        }

        if (g_LogFile && g_LogFile != stdout) {
            fclose(g_LogFile);
            g_LogFile = nullptr;
        }
    }

    void InitializeAsyncLogging() {
        if (g_LogThreadRunning.load()) return;
        g_LogThreadRunning.store(true);
        g_LogThread = std::thread(LogThreadFunc);
    }

    void ShutdownAsyncLogging() {
        if (!g_LogThreadRunning.load()) return;
        g_LogThreadRunning.store(false);
        if (g_LogThread.joinable()) {
            g_LogThread.join();
        }
    }

    void AsyncLog(LogLevel level, const char* msg) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        const char* tag = (level == LogLevel::Info) ? "INFO" : (level == LogLevel::Warning) ? "WARNING" : "ERROR";

        char buf[512];
        snprintf(buf, sizeof(buf), "[%02d:%02d:%02d] [%s] %s\n", t.wHour, t.wMinute, t.wSecond, tag, msg);

        std::lock_guard<std::mutex> lock(g_LogQueueMutex);
        if ((int)g_LogQueue.size() < 1000) {
            g_LogQueue.push(buf);
        } else {
            g_LogQueueDropped.fetch_add(1);
        }
    }

    typedef HRESULT(WINAPI* tDirectInput8Create)(
        HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN
        );
    typedef HRESULT(WINAPI* tDllCanUnloadNow)(void);
    typedef HRESULT(WINAPI* tDllGetClassObject)(REFCLSID, REFIID, LPVOID*);
    typedef HRESULT(WINAPI* tDllRegisterServer)(void);
    typedef HRESULT(WINAPI* tDllUnregisterServer)(void);

    const char* LogLevelTag(LogLevel level)
    {
        switch (level)
        {
        case LogLevel::Info:    return "INFO";
        case LogLevel::Warning: return "WARNING";
        case LogLevel::Error:   return "ERROR";
        default:                return "INFO";
        }
    }

    void LogExportFallback(const char* exportName, const char* reason, HRESULT fallbackHr)
    {
        char msg[256];
        snprintf(msg, sizeof(msg),
            "Export fallback: %s (%s) -> hr=0x%08X (err=%lu)",
            exportName, reason, (unsigned int)fallbackHr, GetLastError());
        WriteLog(LogLevel::Warning, msg);
    }

    void InitPaths(HMODULE hSelf)
    {
        char dir[MAX_PATH] = {};
        GetModuleFileNameA(hSelf, dir, MAX_PATH);

        char* lastSlash = strrchr(dir, '\\');
        if (lastSlash)
            *(lastSlash + 1) = '\0';

        char logsRoot[MAX_PATH] = {};
        char logsSubdir[MAX_PATH] = {};
        snprintf(logsRoot, MAX_PATH, "%slogs", dir);
        snprintf(logsSubdir, MAX_PATH, "%slogs\\BotsSettingsEnhanced", dir);
        CreateDirectoryA(logsRoot, NULL);
        CreateDirectoryA(logsSubdir, NULL);

        SYSTEMTIME t = {};
        GetLocalTime(&t);
        snprintf(g_LogPath, MAX_PATH,
            "%s\\BotSettingsEnhanced_%04d-%02d-%02d_%02d-%02d-%02d.log",
            logsSubdir, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        if (GetFileAttributesA(g_LogPath) != INVALID_FILE_ATTRIBUTES)
        {
            snprintf(g_LogPath, MAX_PATH,
                "%s\\BotSettingsEnhanced_%04d-%02d-%02d_%02d-%02d-%02d_%lu.log",
                logsSubdir, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
                (unsigned long)GetCurrentProcessId());
        }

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

            char msg[256];
            snprintf(msg, sizeof(msg), "Failed to load %s (err=%lu).", g_OrigDllPath, err);
            WriteLog(LogLevel::Error, msg);
            return FALSE;
        }

        hOrig = loaded;

        if (g_LocksInit)
            LeaveCriticalSection(&g_LoadLock);

        MODULEINFO mi = {};
        if (GetModuleInformation(GetCurrentProcess(), hOrig, &mi, sizeof(mi)))
        {
            char msg[320];
            snprintf(msg, sizeof(msg),
                "Loaded dinput8_orig.dll. Base=%p Size=0x%X Target(Base+RVA)=%p (RVA=0x%llX)",
                mi.lpBaseOfDll, mi.SizeOfImage,
                (BYTE*)mi.lpBaseOfDll + kTargetRva, (unsigned long long)kTargetRva);
            WriteLog(LogLevel::Info, msg);
        }
        else
        {
            WriteLog(LogLevel::Warning, "Loaded dinput8_orig.dll (GetModuleInformation failed).");
        }

        return TRUE;
    }

    BOOL InitChatTable(BYTE* moduleBase, DWORD sizeOfImage)
    {
        size_t tableBytes = (size_t)kChatTopicCount * kChatSlotsPerTopic * sizeof(const wchar_t*);
        if (kChatTableRva + tableBytes > sizeOfImage)
        {
            WriteLog(LogLevel::Warning, "Chat table RVA out of bounds; custom chat disabled.");
            return FALSE;
        }

        const wchar_t** table = (const wchar_t**)(moduleBase + kChatTableRva);
        const wchar_t* firstPtr = table[0];
        if ((const BYTE*)firstPtr < moduleBase || (const BYTE*)firstPtr >= moduleBase + sizeOfImage ||
            wcscmp(firstPtr, L"got the flag") != 0)
        {
            WriteLog(LogLevel::Warning, "Chat table signature mismatch at 0x2CB410; custom chat disabled.");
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
        char msg[160];
        snprintf(msg, sizeof(msg), "Verified BotChat pointer table at %p (%d topics x %d slots).",
            (void*)table, kChatTopicCount, kChatSlotsPerTopic);
        WriteLog(LogLevel::Info, msg);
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
            char msg[160];
            snprintf(msg, sizeof(msg), "VirtualProtect failed on chat table %p (err=%lu).",
                (void*)g_ChatTablePtr, GetLastError());
            WriteLog(LogLevel::Error, msg);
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
            char msg[192];
            snprintf(msg, sizeof(msg),
                "Applied BotChat pointer table (custom=%d, rotate_ms=%lu, total_lines=%zu).",
                cfg.enableCustomChat ? 1 : 0, (unsigned long)cfg.chatRotateIntervalMs, totalLines);
            WriteLog(LogLevel::Info, msg);
        }
    }

    void LogFloatBlock(LogLevel level, const char* prefix, const float vals[kAimFieldCount])
    {
        char buf[512];
        snprintf(buf, sizeof(buf),
            "%s [%.4f, %.4f, %.4f, %.4f, %.4f, %.4f, %.4f, %.4f]",
            prefix,
            vals[0], vals[1], vals[2], vals[3],
            vals[4], vals[5], vals[6], vals[7]);
        WriteLog(level, buf);
    }

    BOOL WriteAndVerifyBlock(BYTE* address, const float target[kAimFieldCount], const char* reason)
    {
        MEMORY_BASIC_INFORMATION mbi = {};
        if (VirtualQuery(address, &mbi, sizeof(mbi)) == 0)
        {
            char msg[256];
            snprintf(msg, sizeof(msg), "VirtualQuery failed at %p (err=%lu).", address, GetLastError());
            WriteLog(LogLevel::Error, msg);
            return FALSE;
        }

        DWORD oldProtect = 0;
        if (!VirtualProtect(address, sizeof(float) * kAimFieldCount, PAGE_READWRITE, &oldProtect))
        {
            char msg[256];
            snprintf(msg, sizeof(msg), "VirtualProtect(RW) failed at %p (err=%lu).", address, GetLastError());
            WriteLog(LogLevel::Error, msg);
            return FALSE;
        }

        memcpy(address, target, sizeof(float) * kAimFieldCount);

        float verify[kAimFieldCount] = {};
        memcpy(verify, address, sizeof(verify));

        DWORD ignored = 0;
        VirtualProtect(address, sizeof(float) * kAimFieldCount, oldProtect, &ignored);

        BOOL exactMatch = (memcmp(verify, target, sizeof(verify)) == 0);

        char msg[320];
        snprintf(msg, sizeof(msg),
            "WRITE (%s) at %p | RegionBase=%p Protect=0x%lX->0x%lX State=0x%lX Type=0x%lX | Verify=%s",
            reason, address, mbi.BaseAddress,
            oldProtect, mbi.Protect, mbi.State, mbi.Type,
            exactMatch ? "OK" : "MISMATCH");
        WriteLog(exactMatch ? LogLevel::Info : LogLevel::Error, msg);

        if (!exactMatch)
        {
            LogFloatBlock(LogLevel::Error, "  TARGET", target);
            LogFloatBlock(LogLevel::Error, "  VERIFY", verify);
        }

        return exactMatch;
    }

    uint32_t* __fastcall Hook_GetAimProfile(uint32_t* outProfile, int category)
    {
        // Try aim profile cache first (patch optimization - always enabled)
        if (category >= 0 && category < 8)
        {
            float cachedProfile[8];
            if (GetCachedAimProfile(category, cachedProfile))
            {
                memcpy(outProfile, cachedProfile, sizeof(float) * 8);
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
        }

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

        // Update cache for next time (patch optimization - always enabled)
        if (category >= 0 && category < 8)
        {
            UpdateAimProfileCache(category, localAim);
        }

        return outProfile;
    }

    BOOL InstallAimProfileHook(BYTE* moduleBase, DWORD sizeOfImage)
    {
        if (g_AimHookInstalled)
            return TRUE;

        if (kAimProfileFuncRva + 48 > sizeOfImage)
        {
            char msg[256];
            snprintf(msg, sizeof(msg),
                "AimProfileFunc RVA 0x%llX out of bounds for SizeOfImage 0x%X.",
                (unsigned long long)kAimProfileFuncRva, sizeOfImage);
            WriteLog(LogLevel::Error, msg);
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
            char msg[256];
            snprintf(msg, sizeof(msg),
                "Skipping FUN_180247960 hook at %p (0x435c0000 sig not found). Bytes: %s",
                fnAddr, hexBuf);
            WriteLog(LogLevel::Warning, msg);
            return FALSE;
        }

        // 12-byte x64 absolute jump: mov rax, Hook_GetAimProfile; jmp rax
        BYTE patch[12] = { 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0 };
        uintptr_t hookAddr = (uintptr_t)&Hook_GetAimProfile;
        memcpy(patch + 2, &hookAddr, sizeof(hookAddr));

        DWORD oldProtect = 0;
        if (!VirtualProtect(fnAddr, sizeof(patch), PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            char msg[256];
            snprintf(msg, sizeof(msg),
                "VirtualProtect(RWX) failed at %p for FUN_180247960 (err=%lu).", fnAddr, GetLastError());
            WriteLog(LogLevel::Error, msg);
            return FALSE;
        }

        memcpy(fnAddr, patch, sizeof(patch));
        FlushInstructionCache(GetCurrentProcess(), fnAddr, sizeof(patch));

        DWORD ignored = 0;
        VirtualProtect(fnAddr, sizeof(patch), oldProtect, &ignored);

        g_AimHookInstalled = TRUE;
        char msg[256];
        snprintf(msg, sizeof(msg),
            "Hooked FUN_180247960 at %p -> %p (prologue: %s)",
            fnAddr, (void*)hookAddr, hexBuf);
        WriteLog(LogLevel::Info, msg);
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
                char logMsg[256];
                snprintf(logMsg, sizeof(logMsg), "Chat command received: %s", chatText);
                WriteLog(LogLevel::Info, logMsg);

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

                    // Invalidate aim profile cache for all categories since aim values changed
                    InvalidateAimProfileCache(-1);

                    // Update global config and write to INI
                    if (g_ConfigLoaded)
                    {
                        g_CurrentConfig.aim[fieldIndex] = value;
                        UpdateAimValue(g_IniPath, g_CurrentConfig, fieldIndex, value, WriteLog);
                        snprintf(logMsg, sizeof(logMsg), "Chat command: !%s %.4f (saved to INI)", 
                            kFieldNames[fieldIndex], value);
                    }
                    else
                    {
                        snprintf(logMsg, sizeof(logMsg), "Chat command: !%s %.4f (config not loaded yet)", 
                            kFieldNames[fieldIndex], value);
                    }
                    WriteLog(LogLevel::Info, logMsg);
                    handled = true;
                }
                if (!handled)
                {
                    snprintf(logMsg, sizeof(logMsg), "Chat command not recognized: %s", chatText);
                    WriteLog(LogLevel::Info, logMsg);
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

        WriteLog(LogLevel::Info, "InstallChatHook: Attempting to install chat command hook...");

        char exePath[MAX_PATH] = {};
        GetModuleFileNameA(NULL, exePath, MAX_PATH);
        const char* exeName = strrchr(exePath, '\\');
        exeName = exeName ? (exeName + 1) : exePath;
        if (_stricmp(exeName, "bf4_Server_Final.exe") != 0)
        {
            char msg[256];
            snprintf(msg, sizeof(msg),
                "Host process is '%s' (not bf4_Server_Final.exe); skipping chat hook.", exeName);
            WriteLog(LogLevel::Info, msg);
            return FALSE;
        }

        HMODULE hExe = GetModuleHandleA(NULL);
        MODULEINFO mi = {};
        if (!hExe || !GetModuleInformation(GetCurrentProcess(), hExe, &mi, sizeof(mi)))
        {
            WriteLog(LogLevel::Warning, "Could not query host exe module info; skipping chat hook.");
            return FALSE;
        }

        char msg[256];
        snprintf(msg, sizeof(msg), "InstallChatHook: Host exe base=%p, size=0x%X, ChatHandler RVA=0x%llX",
            mi.lpBaseOfDll, mi.SizeOfImage, (unsigned long long)kChatHandlerRva);
        WriteLog(LogLevel::Info, msg);

        if (kChatHandlerRva + 32 > mi.SizeOfImage)
        {
            WriteLog(LogLevel::Warning, "ChatHandler RVA out of bounds; skipping chat hook.");
            return FALSE;
        }

        BYTE* fnAddr = (BYTE*)mi.lpBaseOfDll + kChatHandlerRva;
        BYTE probe[32] = {};
        memcpy(probe, fnAddr, sizeof(probe));

        char hexBuf[64] = {};
        int hexPos = 0;
        for (int i = 0; i < 16; i++)
            hexPos += snprintf(hexBuf + hexPos, sizeof(hexBuf) - hexPos, "%02X ", probe[i]);

        snprintf(msg, sizeof(msg), "InstallChatHook: ChatHandler at %p, prologue: %s", fnAddr, hexBuf);
        WriteLog(LogLevel::Info, msg);

        if (probe[0] == 0x00 || probe[0] == 0xCC)
        {
            snprintf(msg, sizeof(msg),
                "Skipping ChatHandler hook at %p (unexpected bytes: %s).", fnAddr, hexBuf);
            WriteLog(LogLevel::Warning, msg);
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
            snprintf(msg, sizeof(msg),
                "VirtualProtect(RWX) failed at %p for ChatHandler hook (err=%lu).",
                fnAddr, GetLastError());
            WriteLog(LogLevel::Error, msg);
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
            snprintf(msg, sizeof(msg),
                "VirtualAlloc failed for ChatHandler trampoline (err=%lu).", GetLastError());
            WriteLog(LogLevel::Error, msg);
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
        snprintf(msg, sizeof(msg),
            "Hooked ChatHandler at %p -> %p (prologue: %s, trampoline: %p)",
            fnAddr, (void*)hookAddr, hexBuf, trampoline);
        WriteLog(LogLevel::Info, msg);
        return TRUE;
    }


    DWORD WINAPI PatchThread(LPVOID)
        {
            char initMsg[MAX_PATH + 64];
            snprintf(initMsg, sizeof(initMsg), "Proxy DLL thread started. INI=%s", g_IniPath);
            WriteLog(LogLevel::Info, initMsg);

            if (!LoadOriginalDLL())
                return 1;

            MODULEINFO mi = {};
            if (!GetModuleInformation(GetCurrentProcess(), hOrig, &mi, sizeof(mi)))
            {
                WriteLog(LogLevel::Error, "Could not query dinput8_orig.dll module info; aborting patch loop.");
                return 1;
            }

            BYTE* targetAddr = (BYTE*)mi.lpBaseOfDll + kTargetRva;
            if (kTargetRva + sizeof(float) * kAimFieldCount > mi.SizeOfImage)
            {
                char msg[256];
                snprintf(msg, sizeof(msg),
                    "Target RVA 0x%llX out of bounds for SizeOfImage 0x%X.",
                    (unsigned long long)kTargetRva, mi.SizeOfImage);
                WriteLog(LogLevel::Error, msg);
                return 1;
            }

            InstallAimProfileHook((BYTE*)mi.lpBaseOfDll, mi.SizeOfImage);

            InitChatTable((BYTE*)mi.lpBaseOfDll, mi.SizeOfImage);
            InstallBotNameHook();
            InstallChatHook();

            IniConfig cfg;
            ULONGLONG lastIniWriteTime = 0;
            SyncAndLoadIni(g_IniPath, g_OriginalChatDefaults, cfg, lastIniWriteTime, WriteLog);
            g_CurrentConfig = cfg; // Store initial config globally
            g_ConfigLoaded = TRUE;
            ApplyChatTableFromConfig(cfg, true);
            SyncNameConfig(cfg);

            // Initialize patch optimizations (async logging)
            InitializeAsyncLogging();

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
                        WriteLog(LogLevel::Info, "Detected BotSettingsEnhanced.ini modification; reloading.");
                        SyncAndLoadIni(g_IniPath, g_OriginalChatDefaults, cfg, lastIniWriteTime, WriteLog);
                        g_CurrentConfig = cfg; // Update global config
                        ApplyChatTableFromConfig(cfg, true);
                        SyncNameConfig(cfg);

                        // Invalidate aim profile cache on config change
                        InvalidateAimProfileCache(-1); // Invalidate all categories

                        lastChatRotateTick = GetTickCount();
                    }
                }
                else
                {
                    WriteLog(LogLevel::Warning, "BotSettingsEnhanced.ini missing; recreating defaults.");
                    SyncAndLoadIni(g_IniPath, g_OriginalChatDefaults, cfg, lastIniWriteTime, WriteLog);
                    g_CurrentConfig = cfg; // Update global config
                    ApplyChatTableFromConfig(cfg, true);
                    SyncNameConfig(cfg);

                    InvalidateAimProfileCache(-1);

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
                int pos = snprintf(diffBuf, sizeof(diffBuf), "DIFF at %p: ", targetAddr);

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

                    LogFloatBlock(LogLevel::Info, "INIT_MEM", current);
                    LogFloatBlock(LogLevel::Info, "INIT_INI", values);

                    // Use epsilon-gated write for initial write too
                    BOOL anyWritten = FALSE;
                    for (int i = 0; i < kAimFieldCount; i++)
                    {
                        if ((mask & (1u << i)) != 0)
                        {
                            if (EpsilonWriteFloat((float*)&targetAddr[i], target[i], 0.001f))
                            {
                                anyWritten = TRUE;
                            }
                        }
                    }
                    if (anyWritten)
                    {
                        WriteLog(LogLevel::Info, "Initial aim values written (epsilon-gated)");
                    }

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
                        WriteLog(LogLevel::Info, mBuf);
                        LogFloatBlock(LogLevel::Info, "  NEW_INI", values);
                        InvalidateAimProfileCache(-1); // Invalidate cache on config change
                    }
                    if (memDiffers)
                    {
                        WriteLog(LogLevel::Warning, diffBuf);
                    }

                    // Use epsilon-gated writes
                    BOOL anyWritten2 = FALSE;
                    for (int i = 0; i < kAimFieldCount; i++)
                    {
                        if ((mask & (1u << i)) != 0)
                        {
                            if (EpsilonWriteFloat((float*)&targetAddr[i], target[i], 0.001f))
                            {
                                anyWritten2 = TRUE;
                            }
                        }
                    }
                    if (anyWritten2)
                    {
                        WriteLog(LogLevel::Info, memDiffers ? "Aim values updated (epsilon-gated, refire_diff)" : "Aim values updated (epsilon-gated, ini_sync)");
                    }

                    memcpy(prevValues, values, sizeof(prevValues));
                    prevMask = mask;
                }

                Sleep(kPollIntervalMs);
            }

            // Cleanup patch optimizations on thread exit (shouldn't happen normally)
            ShutdownAsyncLogging();
            return 0;
        }

} // namespace

void WriteLog(LogLevel level, const char* msg)
{
    // Always use async logging (patch optimization)
    AsyncLog(level, msg);
}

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
        InitializeCriticalSection(&g_LogLock);
        g_LocksInit = TRUE;
        DisableThreadLibraryCalls(hinstDLL);
        InitPaths(hinstDLL);
        CreateThread(NULL, 0, PatchThread, NULL, 0, NULL);
    }
    else if (fdwReason == DLL_PROCESS_DETACH && g_LocksInit)
    {
        // Cleanup patch optimizations
        ShutdownAsyncLogging();

        DeleteCriticalSection(&g_LogLock);
        DeleteCriticalSection(&g_LoadLock);
        g_LocksInit = FALSE;
    }
    return TRUE;
}