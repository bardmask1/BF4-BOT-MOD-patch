/*
 * File: IniConfig.cpp
 * BF4 LAN Bot Mod - dinput8 Proxy DLL
 *
 * Made by Bardmask. You can do whatever you want with this -
 * use it, modify it, distribute it, anything. Just give credit.
 */

#define _CRT_SECURE_NO_WARNINGS

#include "IniConfig.h"

#include <cctype>
#include <errno.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char* const kFieldNames[kAimFieldCount] = {
    "fov_degrees",
    "response_seconds",
    "reaction_seconds",
    "yaw_rate",
    "pitch_rate",
    "lock_bias",
    "fire_tolerance",
    "fire_radius"
};

const float kDefaultIniAimValues[kAimFieldCount] = {
    75.0f, // fov_degrees
    0.3f,   // response_seconds
    0.8f,   // reaction_seconds
    4.0f,   // yaw_rate
    3.0f,   // pitch_rate
    0.4f,  // lock_bias
    0.06f,  // fire_tolerance
    0.5f    // fire_radius
};

const char* const kChatTopicNames[kChatTopicCount] = {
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

const char* const kChatTopicComments[kChatTopicCount] = {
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

static const wchar_t* const kFallbackChatDefaults[kChatTopicCount][kChatSlotsPerTopic] = {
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

namespace {

    std::string TrimAscii(const std::string& s)
    {
        size_t start = 0;
        while (start < s.size() && std::isspace((unsigned char)s[start]))
            start++;
        size_t end = s.size();
        while (end > start && std::isspace((unsigned char)s[end - 1]))
            end--;
        return s.substr(start, end - start);
    }

    std::string StripIniCommentAndUnquote(const std::string& raw)
    {
        std::string s = TrimAscii(raw);
        if (s.empty())
            return s;

        if (s.front() == '"')
        {
            size_t closeQuote = s.find('"', 1);
            if (closeQuote != std::string::npos)
                return s.substr(1, closeQuote - 1);
        }

        for (size_t i = 0; i < s.size(); i++)
        {
            if (s[i] == ';' || s[i] == '#')
            {
                s = s.substr(0, i);
                break;
            }
        }
        return TrimAscii(s);
    }


    std::string WideToUtf8(const std::wstring& wide)
    {
        if (wide.empty())
            return "";
        int len = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), NULL, 0, NULL, NULL);
        if (len <= 0)
            return "";
        std::string out(len, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), &out[0], len, NULL, NULL);
        return out;
    }

    std::string EscapeIniValueIfNeeded(const std::string& val)
    {
        if (val.find(';') != std::string::npos || val.find('#') != std::string::npos ||
            (!val.empty() && (std::isspace((unsigned char)val.front()) || std::isspace((unsigned char)val.back()))))
        {
            return "\"" + val + "\"";
        }
        return val;
    }

    bool TryParseFloat(const std::string& s, float& outVal)
    {
        if (s.empty())
            return false;
        char* endPtr = nullptr;
        float v = strtof(s.c_str(), &endPtr);
        if (endPtr == s.c_str() || *endPtr != '\0')
            return false;
        outVal = v;
        return true;
    }

    bool TryParseUInt(const std::string& s, unsigned int& outVal)
    {
        if (s.empty())
            return false;
        char* endPtr = nullptr;
        unsigned long v = strtoul(s.c_str(), &endPtr, 0);
        if (endPtr == s.c_str() || *endPtr != '\0')
            return false;
        outVal = (unsigned int)v;
        return true;
    }

    int FindChatTopicIndex(const std::string& sectionName)
    {
        const char* prefix = "BotChat.";
        size_t prefixLen = strlen(prefix);
        if (_strnicmp(sectionName.c_str(), prefix, prefixLen) != 0)
            return -1;
        std::string topic = sectionName.substr(prefixLen);
        for (int i = 0; i < kChatTopicCount; i++)
        {
            if (_stricmp(topic.c_str(), kChatTopicNames[i]) == 0)
                return i;
        }
        return -1;
    }

    static const char* const kDefaultBotNames[] = {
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

    static const char* const kDefaultBotTags[] = {
        "PTFO",
        "SQD",
        "USMC",
        "RU",
        "CN",
        "RUSH",
        "HC",
        "LOCK"
    };

    unsigned int IdentityModeToInt(BotIdentityMode mode)
    {
        switch (mode)
        {
        case BotIdentityMode::Native:          return 0u;
        case BotIdentityMode::Custom:          return 1u;
        case BotIdentityMode::CustomAndNative: return 2u;
        case BotIdentityMode::Off:             return 3u;
        default:                               return 2u;
        }
    }


    ULONGLONG QueryLastWriteTime(const char* iniPath)
    {
        WIN32_FILE_ATTRIBUTE_DATA fad = {};
        if (!GetFileAttributesExA(iniPath, GetFileExInfoStandard, &fad))
            return 0;
        return ((ULONGLONG)fad.ftLastWriteTime.dwHighDateTime << 32) | fad.ftLastWriteTime.dwLowDateTime;
    }

} // namespace
std::wstring Utf8ToWide(const std::string& utf8)
{
    if (utf8.empty())
        return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), NULL, 0);
    if (len <= 0)
        return L"";
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), &out[0], len);
    return out;
}

bool TryParseIdentityMode(const std::string& s, BotIdentityMode& outMode)
{
    if (_stricmp(s.c_str(), "native") == 0 || _stricmp(s.c_str(), "0") == 0)
    {
        outMode = BotIdentityMode::Native;
        return true;
    }
    if (_stricmp(s.c_str(), "custom") == 0 || _stricmp(s.c_str(), "1") == 0)
    {
        outMode = BotIdentityMode::Custom;
        return true;
    }
    if (_stricmp(s.c_str(), "custom_and_native") == 0 ||
        _stricmp(s.c_str(), "custom+native") == 0 ||
        _stricmp(s.c_str(), "both") == 0 ||
        _stricmp(s.c_str(), "2") == 0)
    {
        outMode = BotIdentityMode::CustomAndNative;
        return true;
    }
    if (_stricmp(s.c_str(), "off") == 0 || _stricmp(s.c_str(), "3") == 0)
    {
        outMode = BotIdentityMode::Off;
        return true;
    }
    return false;
}

// Update a single aim field value and persist to INI.
bool UpdateAimValue(
    const char* iniPath,
    IniConfig& cfg,
    int fieldIndex,
    float value,
    IniLogFn logFn)
{
    if (fieldIndex < 0 || fieldIndex >= kAimFieldCount)
        return false;

    cfg.aim[fieldIndex] = value;
    return WriteCleanIni(iniPath, cfg, logFn);
}


// ---------------------------------------------------------------------------
bool WriteCleanIni(const char* iniPath, const IniConfig& cfg, IniLogFn logFn)
{
    FILE* f = fopen(iniPath, "wb");
    if (!f)
    {
        if (logFn)
            logFn(LogLevel::Error, "Failed to write BotSettingsEnhanced.ini.");
        return false;
    }

    fprintf(f, "; ============================================================================\n");
    fprintf(f, "; BotSettingsEnhanced Configuration\n");
    fprintf(f, "; Comments start with ';' or '#'. Wrap chat lines in \"quotes\" if they\n");
    fprintf(f, "; contain ';' or '#'. Missing settings are auto-filled; unknown keys are removed.\n");
    fprintf(f, "; ============================================================================\n\n");

    fprintf(f, "[BotAim]\n");
    fprintf(f, "; Target acquisition field of view in degrees\n");
    fprintf(f, "fov_degrees=%.4g\n", cfg.aim[0]);
    fprintf(f, "; Aim smoothing / response time in seconds (lower = snappier)\n");
    fprintf(f, "response_seconds=%.4g\n", cfg.aim[1]);
    fprintf(f, "; Reaction delay before engaging in seconds\n");
    fprintf(f, "reaction_seconds=%.4g\n", cfg.aim[2]);
    fprintf(f, "; Horizontal aim speed (rad/s)\n");
    fprintf(f, "yaw_rate=%.4g\n", cfg.aim[3]);
    fprintf(f, "; Vertical aim speed (rad/s)\n");
    fprintf(f, "pitch_rate=%.4g\n", cfg.aim[4]);
    fprintf(f, "; Target lock stickiness / scoring bias\n");
    fprintf(f, "lock_bias=%.4g\n", cfg.aim[5]);
    fprintf(f, "; Angular error tolerance before firing\n");
    fprintf(f, "fire_tolerance=%.4g\n", cfg.aim[6]);
    fprintf(f, "; Aim radius around target to allow firing\n");
    fprintf(f, "fire_radius=%.4g\n", cfg.aim[7]);
    fprintf(f, "; Bitmask of which fields above to override (255 = all 8 fields)\n");
    fprintf(f, "patch_mask=%u\n\n", cfg.patchMask);

    fprintf(f, "[BotNames]\n");
    fprintf(f, "; Mode options: 0-native, 1-custom, 2-custom_and_native, 3 - off/no tags\n");
    fprintf(f, "names_mode=%u\n", IdentityModeToInt(cfg.namesMode));
    fprintf(f, "tags_mode=%u\n", IdentityModeToInt(cfg.tagsMode));
    fprintf(f, "; Custom bot names (name1, name2, ...)\n");
    for (size_t i = 0; i < cfg.botNames.size(); i++)
    {
        std::string escaped = EscapeIniValueIfNeeded(cfg.botNames[i]);
        fprintf(f, "name%zu=%s\n", i + 1, escaped.c_str());
    }
    fprintf(f, "; Custom clan tags up to 4 chars (tag1, tag2, ...)\n");
    for (size_t i = 0; i < cfg.botTags.size(); i++)
    {
        std::string escaped = EscapeIniValueIfNeeded(cfg.botTags[i]);
        fprintf(f, "tag%zu=%s\n", i + 1, escaped.c_str());
    }
    fprintf(f, "\n");

    fprintf(f, "[BotChat]\n");
    fprintf(f, "; 1 = use the [BotChat.<topic>] lines below, 0 = keep original mod chat\n");
    fprintf(f, "enable_custom_chat=%u\n", cfg.enableCustomChat ? 1u : 0u);
    fprintf(f, "; How often (ms) to rotate lines when a topic has more than 6 entries.\n");
    fprintf(f, "; Due to how these are chosen in game, it can only read from a list with 6 entries,\n");
    fprintf(f, "; so we swap the list with new entries instead so that there can be more variation in chat.\n");
    fprintf(f, "rotate_interval_ms=%lu\n\n", (unsigned long)cfg.chatRotateIntervalMs);

    for (int t = 0; t < kChatTopicCount; t++)
    {
        fprintf(f, "[BotChat.%s]\n", kChatTopicNames[t]);
        fprintf(f, "; %s (add/remove line1, line2, ... dynamically)\n", kChatTopicComments[t]);
        for (size_t i = 0; i < cfg.chatLines[t].size(); i++)
        {
            std::string utf8 = WideToUtf8(cfg.chatLines[t][i]);
            std::string escaped = EscapeIniValueIfNeeded(utf8);
            fprintf(f, "line%zu=%s\n", i + 1, escaped.c_str());
        }
        fprintf(f, "\n");
    }

    fflush(f);
    _commit(fileno(f));
    fclose(f);
    return true;
}

bool SyncAndLoadIni(
    const char* iniPath,
    const std::wstring defaultChat[kChatTopicCount][kChatSlotsPerTopic],
    IniConfig& outCfg,
    ULONGLONG& outLastWriteTime,
    IniLogFn logFn)
{
    outCfg = IniConfig{};
    for (int t = 0; t < kChatTopicCount; t++)
    {
        for (int s = 0; s < kChatSlotsPerTopic; s++)
        {
            if (!defaultChat[t][s].empty())
                outCfg.chatLines[t].push_back(defaultChat[t][s]);
            else if (kFallbackChatDefaults[t][s] && kFallbackChatDefaults[t][s][0] != L'\0')
                outCfg.chatLines[t].push_back(kFallbackChatDefaults[t][s]);
        }
    }
    for (const char* n : kDefaultBotNames)
        outCfg.botNames.emplace_back(n);
    for (const char* tag : kDefaultBotTags)
        outCfg.botTags.emplace_back(tag);

    if (GetFileAttributesA(iniPath) == INVALID_FILE_ATTRIBUTES)
    {
        WriteCleanIni(iniPath, outCfg, logFn);
        if (logFn)
            logFn(LogLevel::Info, "Created default BotSettingsEnhanced.ini.");
        outLastWriteTime = QueryLastWriteTime(iniPath);
        return true;
    }

    FILE* f = fopen(iniPath, "rb");
    if (!f)
    {
        if (logFn)
            logFn(LogLevel::Error, "Failed to open BotSettingsEnhanced.ini for reading.");
        return false;
    }

    fseek(f, 0, SEEK_END);
    long fileSize = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::string content;
    if (fileSize > 0 && fileSize < 4 * 1024 * 1024)
    {
        content.resize((size_t)fileSize);
        size_t readBytes = fread(&content[0], 1, (size_t)fileSize, f);
        content.resize(readBytes);
    }
    fclose(f);

    // Strip UTF-8 BOM if present
    if (content.size() >= 3 &&
        (unsigned char)content[0] == 0xEF &&
        (unsigned char)content[1] == 0xBB &&
        (unsigned char)content[2] == 0xBF)
    {
        content.erase(0, 3);
    }

    bool seenAim[kAimFieldCount] = {};
    bool seenMask = false;
    bool seenChatEnable = false;
    bool seenChatRotate = false;
    bool seenNamesMode = false;
    bool seenTagsMode = false;
    std::vector<std::wstring> parsedChat[kChatTopicCount];
    std::vector<std::string> parsedNames;
    std::vector<std::string> parsedTags;
    bool needsRewrite = false;

    std::string currentSection;
    size_t pos = 0;
    while (pos < content.size())
    {
        size_t nextNl = content.find('\n', pos);
        std::string line = (nextNl == std::string::npos)
            ? content.substr(pos)
            : content.substr(pos, nextNl - pos);
        pos = (nextNl == std::string::npos) ? content.size() : nextNl + 1;

        if (!line.empty() && line.back() == '\r')
            line.pop_back();

        std::string trimmed = TrimAscii(line);
        if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#')
            continue;

        if (trimmed.front() == '[')
        {
            size_t closeBracket = trimmed.find(']');
            if (closeBracket == std::string::npos)
            {
                needsRewrite = true;
                currentSection.clear();
                continue;
            }
            currentSection = TrimAscii(trimmed.substr(1, closeBracket - 1));
            if (_stricmp(currentSection.c_str(), "BotAim") != 0 &&
                _stricmp(currentSection.c_str(), "BotChat") != 0 &&
                _stricmp(currentSection.c_str(), "BotNames") != 0 &&
                FindChatTopicIndex(currentSection) < 0)
            {
                needsRewrite = true;
                currentSection.clear();
            }
            continue;
        }

        size_t eqPos = trimmed.find('=');
        if (eqPos == std::string::npos || currentSection.empty())
        {
            needsRewrite = true;
            continue;
        }

        std::string key = TrimAscii(trimmed.substr(0, eqPos));
        std::string val = StripIniCommentAndUnquote(trimmed.substr(eqPos + 1));

        if (_stricmp(currentSection.c_str(), "BotAim") == 0)
        {
            bool matched = false;
            for (int i = 0; i < kAimFieldCount; i++)
            {
                if (_stricmp(key.c_str(), kFieldNames[i]) == 0)
                {
                    matched = true;
                    float fv = 0.0f;
                    if (TryParseFloat(val, fv) && !seenAim[i])
                    {
                        outCfg.aim[i] = fv;
                        seenAim[i] = true;
                    }
                    else
                    {
                        needsRewrite = true;
                    }
                    break;
                }
            }
            if (!matched)
            {
                if (_stricmp(key.c_str(), "patch_mask") == 0)
                {
                    unsigned int mv = 0;
                    if (TryParseUInt(val, mv) && !seenMask)
                    {
                        outCfg.patchMask = mv;
                        seenMask = true;
                    }
                    else
                    {
                        needsRewrite = true;
                    }
                }
                else
                {
                    needsRewrite = true;
                }
            }
        }
        else if (_stricmp(currentSection.c_str(), "BotChat") == 0)
        {
            if (_stricmp(key.c_str(), "enable_custom_chat") == 0)
            {
                unsigned int ev = 0;
                if (TryParseUInt(val, ev) && !seenChatEnable)
                {
                    outCfg.enableCustomChat = (ev != 0);
                    seenChatEnable = true;
                }
                else
                {
                    needsRewrite = true;
                }
            }
            else if (_stricmp(key.c_str(), "rotate_interval_ms") == 0)
            {
                unsigned int rv = 0;
                if (TryParseUInt(val, rv) && rv >= 250 && !seenChatRotate)
                {
                    outCfg.chatRotateIntervalMs = rv;
                    seenChatRotate = true;
                }
                else
                {
                    needsRewrite = true;
                }
            }
            else
            {
                needsRewrite = true;
            }
        }
        else if (_stricmp(currentSection.c_str(), "BotNames") == 0)
        {
            if (_stricmp(key.c_str(), "names_mode") == 0)
            {
                BotIdentityMode m = BotIdentityMode::CustomAndNative;
                if (TryParseIdentityMode(val, m) && !seenNamesMode)
                {
                    outCfg.namesMode = m;
                    seenNamesMode = true;
                }
                else
                {
                    needsRewrite = true;
                }
            }
            else if (_stricmp(key.c_str(), "tags_mode") == 0)
            {
                BotIdentityMode m = BotIdentityMode::CustomAndNative;
                if (TryParseIdentityMode(val, m) && !seenTagsMode)
                {
                    outCfg.tagsMode = m;
                    seenTagsMode = true;
                }
                else
                {
                    needsRewrite = true;
                }
            }
            else if (_strnicmp(key.c_str(), "name", 4) == 0 && !val.empty())
            {
                parsedNames.push_back(val);
            }
            else if (_strnicmp(key.c_str(), "tag", 3) == 0 && !val.empty())
            {
                parsedTags.push_back(val);
            }
            else
            {
                needsRewrite = true;
            }
        }
        else
        {
            int topicIdx = FindChatTopicIndex(currentSection);
            if (topicIdx >= 0 && _strnicmp(key.c_str(), "line", 4) == 0 && !val.empty())
            {
                std::wstring wline = Utf8ToWide(val);
                if (!wline.empty())
                    parsedChat[topicIdx].push_back(wline);
                else
                    needsRewrite = true;
            }
            else
            {
                needsRewrite = true;
            }
        }
    }

    for (int i = 0; i < kAimFieldCount; i++)
    {
        if (!seenAim[i])
            needsRewrite = true;
    }
    if (!seenMask || !seenChatEnable || !seenChatRotate || !seenNamesMode || !seenTagsMode)
        needsRewrite = true;

    if (!parsedNames.empty())
        outCfg.botNames = parsedNames;
    else
        needsRewrite = true;

    if (!parsedTags.empty())
        outCfg.botTags = parsedTags;
    else
        needsRewrite = true;

    for (int t = 0; t < kChatTopicCount; t++)
    {
        if (!parsedChat[t].empty())
            outCfg.chatLines[t] = parsedChat[t];
        else
            needsRewrite = true;
    }

    if (needsRewrite)
    {
        WriteCleanIni(iniPath, outCfg, logFn);
        if (logFn)
            logFn(LogLevel::Warning, "Synchronized BotSettingsEnhanced.ini (injected missing defaults and/or removed invalid entries).");
    }
    else if (logFn)
    {
        logFn(LogLevel::Info, "Loaded BotSettingsEnhanced.ini (all sections valid).");
    }

    outLastWriteTime = QueryLastWriteTime(iniPath);
    return true;
}



