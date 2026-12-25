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

// Shared constants (inline constexpr to avoid multiple definition errors when included in multiple projects)
inline constexpr const char* kFieldNames[kAimFieldCount] = {
    "fov_degrees",
    "response_seconds",
    "reaction_seconds",
    "yaw_rate",
    "pitch_rate",
    "lock_bias",
    "fire_tolerance",
    "fire_radius"
};

inline constexpr float kDefaultIniAimValues[kAimFieldCount] = {
    75.0f, // fov_degrees
    0.3f,   // response_seconds
    0.8f,   // reaction_seconds
    4.0f,   // yaw_rate
    3.0f,   // pitch_rate
    0.4f,  // lock_bias
    0.06f,  // fire_tolerance
    0.5f    // fire_radius
};

inline constexpr const char* kChatTopicNames[kChatTopicCount] = {
    "flag_captured",
    "flag_lost",
    "flag_contested",
    "ticket_pressure",
    "gap_closing",
    "close_finish",
    "death_run",
    "kill_run",
    "human_reply",
    "active_firefight"
};

inline constexpr const char* kChatTopicComments[kChatTopicCount] = {
    "Bots say these after capturing an objective",
    "Bots say these after losing an objective",
    "Bots say these while fighting over a contested flag",
    "Bots say these when team is under ticket pressure",
    "Bots say these when closing a ticket gap",
    "Bots say these when match is close to finishing",
    "Bots say these after death streaks / rough spawns",
    "Bots say these after kill streaks / good runs",
    "Bots say these when replying to human chat",
    "Bots say these during active firefights"
};

// Default bot names and tags (shared between dinput8 and editor)
inline constexpr const char* kDefaultBotNames[] = {
    "ViperActual", "IronSight_9", "ZeroDarkMike", "DeadDrop",
    "Rifleman_4", "RedlineOps", "DustoffSix", "ClaymoreKid",
    "KestrelActual", "ColdBore", "Overwatch_02", "TarmacGhost",
    "GridSquare", "BreacherOne", "StaticLine", "NightShift_7",
    "BravoLead", "KiloTwo", "Crosshair_7", "GhostRecon9",
    "SteelRain", "Foxtrot_4", "Blackout_88", "Sidewinder",
    "Longshot_11", "Maverick_06", "Hardpoint", "Pointman_3",
    "Watchtower", "Sandbag_6", "RidgeRunner", "VectorSix",
    "SgtSalty", "C4_Delivery", "RoofCampers", "ReviveMePlz",
    "AmmoBoxGuy", "NoScopeNate", "RPG_Taxi", "LagSwitchDan",
    "SpotterMark", "JetRammer", "TicketBleed", "DefibHero",
    "ScopeGlint", "MortarSpam", "FlankRoute", "SpawnBeacon",
    "TracerRound", "DropZone_8", "BreachCharge", "Flashbang_2",
    "ReconDrift", "ShellShocked", "LockOnAlarm", "Suppressor_5",
    "Killzone_09", "MuzzleFlash", "ChaffFlare", "BipodDeployed",
    "TacticalReload", "Hitmarker_X", "CantedSight", "FragOut_7"
};

inline constexpr int kDefaultBotNamesCount = sizeof(kDefaultBotNames) / sizeof(kDefaultBotNames[0]);

inline constexpr const char* kDefaultBotTags[] = {
    "PTFO",
    "SQD",
    "USMC",
    "RU",
    "CN",
    "RUSH",
    "HC",
    "LOCK"
};

inline constexpr int kDefaultBotTagsCount = sizeof(kDefaultBotTags) / sizeof(kDefaultBotTags[0]);

// Fallback chat defaults (shared between dinput8 and editor)
inline constexpr const wchar_t* kFallbackChatDefaults[kChatTopicCount][kChatSlotsPerTopic] = {
    { L"got the flag", L"nice, that's ours", L"finally got it", L"nice cap", L"that helped", L"ok, next one" },
    { L"lost a flag", L"ah, lost that one", L"we just lost a point", L"need that flag back", L"one down", L"that one's gone" },
    { L"still fighting over this flag", L"they're taking this one", L"could use a hand on the flag", L"this point's getting messy", L"need help holding this", L"not holding this one alone" },
    { L"tickets aren't looking great", L"we're behind on tickets", L"got a gap to close", L"need to turn this around", L"still time to turn this", L"this is slipping away" },
    { L"gap's closing", L"we're pulling it back", L"this is looking better", L"ok, still in this", L"not over yet", L"we can bring this back" },
    { L"this one's close", L"every ticket now", L"could go either way", L"just a few more", L"don't throw this", L"close finish" },
    { L"rough few spawns", L"can't catch a break", L"need a different approach", L"ok, that isn't working", L"rough stretch", L"time to try something else" },
    { L"that went better", L"finally a decent run", L"ok, getting somewhere", L"needed that", L"good run for once", L"I'll take that" },
    { L"hard to tell from chat", L"save a clip if it looked wrong", L"couldn't tell from here", L"worth checking a replay", L"a clip would help", L"didn't see it myself" },
    { L"they're putting up a fight", L"getting pretty busy over here", L"this fight isn't letting up", L"bit of a scrap over here", L"still trading shots here", L"they're keeping us busy" }
};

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
    bool enableRandomMapList = false;
    std::vector<std::wstring> chatLines[kChatTopicCount];

    BotIdentityMode namesMode = BotIdentityMode::CustomAndNative;
    BotIdentityMode tagsMode = BotIdentityMode::CustomAndNative;
    std::vector<std::string> botNames;
    std::vector<std::string> botTags;
};

enum class LogLevel
{
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warning = 3,
    Error = 4,
    Critical = 5
};

// Compatibility with new Logger system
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


