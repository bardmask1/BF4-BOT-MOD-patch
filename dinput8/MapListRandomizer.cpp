/*
 * File: MapListRandomizer.cpp
 * BF4 LAN Bot Mod - Randomized Map List
 *
 * Reads MapList.txt from the server Admin directory, shuffles the entries,
 * writes RandomMapList.txt, and overwrites MapList.txt with the randomized
 * rotation so the server loads it without needing a file open hook.
 *
 * A backup of the original MapList.txt is saved as MapList.txt.bak.
 *
 * Made by Bardmask. You can do whatever you want with this -
 * use it, modify it, distribute it, anything. Just give credit.
 */

#define _CRT_SECURE_NO_WARNINGS

#include "MapListRandomizer.h"
#include "IniConfig.h"
#include "Logger.h"

#include <windows.h>
#include <ctime>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>
#include <random>
#include <fstream>

namespace {

} // namespace

char g_MapListServerDir[MAX_PATH] = {};
bool g_MapListRandomizationEnabled = false;

// Default server Admin directory (user-specified)
constexpr char kDefaultMapListServerDir[] =
	"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Battlefield 4\\Server\\Instance\\Admin";

void MapListRandomizer_Initialize(const char* serverDir, bool enableRandom)
{
	if (serverDir && serverDir[0] != '\0')
	{
		strncpy_s(g_MapListServerDir, serverDir, MAX_PATH - 1);
	}
	else
	{
		// Use the user-specified default directory
		strncpy_s(g_MapListServerDir, kDefaultMapListServerDir, MAX_PATH - 1);
	}
	g_MapListServerDir[MAX_PATH - 1] = '\0';
	g_MapListRandomizationEnabled = enableRandom;

	BotMod::Logger::Info(BotMod::LogCategory::MapList,
		"MapListRandomizer initialized: dir={}, enabled={}",
		g_MapListServerDir, g_MapListRandomizationEnabled ? 1 : 0);
}

bool MapListRandomizer_Randomize()
{
	if (!g_MapListRandomizationEnabled)
	{
		BotMod::Logger::Info(BotMod::LogCategory::MapList, "Map list randomization is disabled; skipping.");
		return false;
	}

	if (g_MapListServerDir[0] == '\0')
	{
		BotMod::Logger::Warn(BotMod::LogCategory::MapList, "No server directory set; cannot randomize map list.");
		return false;
	}

	// Construct paths
	char mapListPath[MAX_PATH] = {};
	char randomMapListPath[MAX_PATH] = {};
	char backupPath[MAX_PATH] = {};

	snprintf(mapListPath, MAX_PATH, "%s\\MapList.txt", g_MapListServerDir);
	snprintf(randomMapListPath, MAX_PATH, "%s\\RandomMapList.txt", g_MapListServerDir);
	snprintf(backupPath, MAX_PATH, "%s\\MapList.txt.bak", g_MapListServerDir);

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

	// Back up the original MapList.txt if a backup doesn't already exist.
	// If a backup already exists, restore MapList.txt from it so we always
	// start from the original (unrandomized) list before shuffling.
	if (GetFileAttributesA(backupPath) == INVALID_FILE_ATTRIBUTES)
	{
		if (!CopyFileA(mapListPath, backupPath, FALSE))
		{
			BotMod::Logger::Warn(BotMod::LogCategory::MapList,
				"Failed to create backup of MapList.txt at {} (err={}).", backupPath, GetLastError());
		}
		else
		{
			BotMod::Logger::Info(BotMod::LogCategory::MapList,
				"Backed up original MapList.txt to {}", backupPath);
		}
	}
	else
	{
		// Restore original from backup so each launch re-randomizes from scratch
		if (!CopyFileA(backupPath, mapListPath, TRUE))
		{
			BotMod::Logger::Warn(BotMod::LogCategory::MapList,
				"Failed to restore MapList.txt from backup at {} (err={}).", backupPath, GetLastError());
		}
		else
		{
			BotMod::Logger::Info(BotMod::LogCategory::MapList,
				"Restored original MapList.txt from {} before re-randomizing.", backupPath);
		}
	}

	// Re-read MapList.txt (now restored to original if backup existed)
	inFile.open(mapListPath);
	if (!inFile.is_open())
	{
		BotMod::Logger::Warn(BotMod::LogCategory::MapList, "MapList.txt not found at {}", mapListPath);
		return false;
	}

	entries.clear();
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

	// Randomize entries using Fisher-Yates shuffle with a robust seed
	// combining multiple entropy sources so each server launch produces
	// a different order (std::random_device alone is deterministic on
	// some toolchains like MinGW).
	unsigned int seed = static_cast<unsigned int>(
		time(nullptr) * 1000003u ^
		GetTickCount64() ^
		GetCurrentProcessId() ^
		GetCurrentThreadId()
	);
	std::mt19937 gen(seed);
	std::shuffle(entries.begin(), entries.end(), gen);

	// Write to RandomMapList.txt
	std::ofstream outFile(randomMapListPath);
	if (!outFile.is_open())
	{
		BotMod::Logger::Error(BotMod::LogCategory::MapList,
			"Failed to create RandomMapList.txt at {}", randomMapListPath);
		return false;
	}

	for (const auto& entry : entries)
	{
		outFile << entry << "\n";
	}
	outFile.close();

	// Overwrite MapList.txt with the randomized list so the server loads it
	// without needing a file open hook (which is known to crash on server launch).
	std::ofstream mapOutFile(mapListPath);
	if (!mapOutFile.is_open())
	{
		BotMod::Logger::Error(BotMod::LogCategory::MapList,
			"Failed to write randomized map list to MapList.txt at {}", mapListPath);
		return false;
	}

	for (const auto& entry : entries)
	{
		mapOutFile << entry << "\n";
	}
	mapOutFile.close();

	BotMod::Logger::LogMapListOp("randomized", entries.size(), mapListPath);

	return true;
}

bool MapListRandomizer_Restore()
{
	if (g_MapListServerDir[0] == '\0')
	{
		BotMod::Logger::Warn(BotMod::LogCategory::MapList, "No server directory set; cannot restore map list.");
		return false;
	}

	char mapListPath[MAX_PATH] = {};
	char backupPath[MAX_PATH] = {};

	snprintf(mapListPath, MAX_PATH, "%s\\MapList.txt", g_MapListServerDir);
	snprintf(backupPath, MAX_PATH, "%s\\MapList.txt.bak", g_MapListServerDir);

	if (GetFileAttributesA(backupPath) == INVALID_FILE_ATTRIBUTES)
	{
		BotMod::Logger::Info(BotMod::LogCategory::MapList,
			"No MapList.txt.bak found at {}; nothing to restore.", backupPath);
		return false;
	}

	if (!CopyFileA(backupPath, mapListPath, TRUE))
	{
		BotMod::Logger::Error(BotMod::LogCategory::MapList,
			"Failed to restore MapList.txt from {} (err={}).", backupPath, GetLastError());
		return false;
	}

	BotMod::Logger::Info(BotMod::LogCategory::MapList,
		"Restored original MapList.txt from {}", backupPath);

	return true;
}

bool MapListRandomizer_IsEnabled()
{
	return g_MapListRandomizationEnabled;
}
