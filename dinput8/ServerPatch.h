#pragma once

#include "IniConfig.h"

#include <windows.h>
#include <string>
#include <vector>

// Installs the bot name/tag hook into bf4_Server_Final.exe (FUN_140243f70).
// Only active when the host process is bf4_Server_Final.exe.
BOOL InstallBotNameHook();

// Syncs bot name/tag config from IniConfig into the server patch module.
// Call this after SyncAndLoadIni on initial load and on INI changes.
void SyncNameConfig(const IniConfig& cfg);

// Log function shared from dinput8.cpp
void WriteLog(LogLevel level, const char* msg);
