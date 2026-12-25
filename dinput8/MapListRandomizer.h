#pragma once

#include <windows.h>

// Directory containing MapList.txt (RandomMapList.txt is written to the same dir)
extern char g_MapListServerDir[MAX_PATH];

// Whether randomized map list is enabled (set from INI setting)
extern bool g_MapListRandomizationEnabled;

// Initialize the map list randomization module.
// serverDir: directory containing MapList.txt (e.g. "C:\...\Server\Instance\Admin\")
// enableRandom: whether map list randomization is enabled
void MapListRandomizer_Initialize(const char* serverDir, bool enableRandom);

// Randomizes the map list from MapList.txt and writes RandomMapList.txt.
// Also writes the randomized list directly to MapList.txt so the server loads it.
// Returns true on success, false on failure.
bool MapListRandomizer_Randomize();

// Restores the original MapList.txt from MapList.txt.bak if the backup exists.
// Called on startup when randomization is disabled.
bool MapListRandomizer_Restore();

// Returns whether map list randomization is currently enabled.
bool MapListRandomizer_IsEnabled();
