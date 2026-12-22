/*
 * File: IniConfig.h
 * BF4 LAN Bot Mod - dinput8 Proxy DLL
 *
 * Made by Bardmask. You can do whatever you want with this -
 * use it, modify it, distribute it, anything. Just give credit.
 */

#pragma once

#include <windows.h>
#include <string>
#include <vector>

constexpr int kAimFieldCount = 8;
constexpr unsigned int kDefaultMask = (1u << kAimFieldCount) - 1u; // 255 (0xFF)
constexpr int kChatTopicCount = 10;
constexpr int kChatSlotsPerTopic = 6;

extern const char* const kFieldNames[kAimFieldCount];
extern const float kDefaultIniAimValues[kAimFieldCount];
extern const char* const kChatTopicNames[kChatTopicCount];
extern const char* const kChatTopicComments[kChatTopicCount];

enum class BotIdentityMode
{
    Native = 0,
    Custom = 1,
    CustomAndNative = 2,
    Off = 3
};

struct IniConfig
{
    float aim[kAimFieldCount] = {
        75.0f, 0.3f, 0.8f, 4.0f, 3.0f, 0.4f, 0.06f, 0.5f
    };
    unsigned int patchMask = kDefaultMask;
    bool enableCustomChat = true;
    DWORD chatRotateIntervalMs = 5000;
    std::vector<std::wstring> chatLines[kChatTopicCount];

    BotIdentityMode namesMode = BotIdentityMode::CustomAndNative;
    BotIdentityMode tagsMode = BotIdentityMode::CustomAndNative;
    std::vector<std::string> botNames;
    std::vector<std::string> botTags;
};

enum class LogLevel
{
    Info = 0,
    Warning = 1,
    Error = 2
};

using IniLogFn = void (*)(LogLevel level, const char* msg);

bool WriteCleanIni(
    const char* iniPath,
    const IniConfig& cfg,
    IniLogFn logFn = nullptr);

bool SyncAndLoadIni(
    const char* iniPath,
    const std::wstring defaultChat[kChatTopicCount][kChatSlotsPerTopic],
    IniConfig& outCfg,
    ULONGLONG& outLastWriteTime,
    IniLogFn logFn = nullptr);

// UTF-8 <-> wide string conversions (used by chat command handling).
std::wstring Utf8ToWide(const std::string& utf8);

// Parse a bot identity mode string ("native"/"custom"/"custom_and_native" or 0/1/2).
bool TryParseIdentityMode(const std::string& s, BotIdentityMode& outMode);

// Update a single aim field value and persist to INI.
bool UpdateAimValue(
    const char* iniPath,
    IniConfig& cfg,
    int fieldIndex,
    float value,
    IniLogFn logFn = nullptr);


