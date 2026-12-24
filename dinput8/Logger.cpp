/*
 * File: Logger.cpp
 * BF4 LAN Bot Mod - Robust Logging System (simple file-based, no spdlog)
 *
 * Made by Bardmask. You can do whatever you want with this -
 * use it, modify it, distribute it, anything. Just give credit.
 */

#define _CRT_SECURE_NO_WARNINGS

#include "Logger.h"

#include <windows.h>
#include <stdio.h>

namespace BotMod
{

bool Logger::s_Initialized = false;
LogLevel Logger::s_GlobalLevel = LogLevel::Info;
LogLevel Logger::s_CategoryLevels[10] = {
	LogLevel::Info, LogLevel::Info, LogLevel::Info, LogLevel::Info, LogLevel::Info,
	LogLevel::Info, LogLevel::Info, LogLevel::Info, LogLevel::Info, LogLevel::Info
};
CRITICAL_SECTION Logger::s_LogLock = {};
char Logger::s_LogPath[MAX_PATH * 2] = {};

std::string Logger::CategoryToString(LogCategory category)
{
	switch (category)
	{
		case LogCategory::General:        return "GEN";
		case LogCategory::AimProfile:     return "AIM";
		case LogCategory::BotNames:       return "NAM";
		case LogCategory::BotChat:        return "CHT";
		case LogCategory::MapList:        return "MAP";
		case LogCategory::ChatCommands:   return "CMD";
		case LogCategory::Hooks:          return "HK";
		case LogCategory::Config:         return "CFG";
		case LogCategory::Performance:    return "PERF";
		case LogCategory::Memory:         return "MEM";
		default:                          return "UNK";
	}
}

std::string Logger::LevelToString(LogLevel level)
{
	switch (level)
	{
		case LogLevel::Trace:     return "TRACE";
		case LogLevel::Debug:     return "DEBUG";
		case LogLevel::Info:      return "INFO";
		case LogLevel::Warning:   return "WARN";
		case LogLevel::Error:     return "ERROR";
		case LogLevel::Critical:  return "CRIT";
		default:                  return "INFO";
	}
}

void Logger::WriteToFile(LogCategory category, LogLevel level, const std::string& message)
{
	if (!s_Initialized || s_LogPath[0] == '\0')
		return;

	EnterCriticalSection(&s_LogLock);

	FILE* f = nullptr;
	errno_t err = fopen_s(&f, s_LogPath, "a");
	if (f)
	{
		SYSTEMTIME st;
		GetLocalTime(&st);

		fprintf(f, "[%04d-%02d-%02d %02d:%02d:%02d] [%s] [%s] %s\n",
			st.wYear, st.wMonth, st.wDay,
			st.wHour, st.wMinute, st.wSecond,
			LevelToString(level).c_str(),
			CategoryToString(category).c_str(),
			message.c_str());

		fclose(f);
	}

	LeaveCriticalSection(&s_LogLock);
}

bool Logger::Initialize(const char* logDirectory, const char* logPrefix)
{
	if (s_Initialized)
		return true;

	InitializeCriticalSection(&s_LogLock);

	try
	{
		// Create log directory if it doesn't exist
		CreateDirectoryA(logDirectory, NULL);

		// Generate log filename with timestamp
		SYSTEMTIME st;
		GetLocalTime(&st);

		char logPath[MAX_PATH * 2];
		snprintf(logPath, sizeof(logPath), "%s\\%s_%04d-%02d-%02d_%02d-%02d-%02d.log",
			logDirectory, logPrefix,
			st.wYear, st.wMonth, st.wDay,
			st.wHour, st.wMinute, st.wSecond);

		// Check if file exists and add PID if needed
		if (GetFileAttributesA(logPath) != INVALID_FILE_ATTRIBUTES)
		{
			snprintf(logPath, sizeof(logPath), "%s\\%s_%04d-%02d-%02d_%02d-%02d-%02d_%lu.log",
				logDirectory, logPrefix,
				st.wYear, st.wMonth, st.wDay,
				st.wHour, st.wMinute, st.wSecond,
				GetCurrentProcessId());
		}

		// Save log path
		strncpy_s(s_LogPath, logPath, MAX_PATH * 2 - 1);

		s_Initialized = true;

		// Log initialization
		Info(LogCategory::General, "==========================================");
		Info(LogCategory::General, "BotSettingsEnhanced Logger Initialized");
		Info(LogCategory::General, "Log file: {}", logPath);
		Info(LogCategory::General, "Global log level: {}", static_cast<int>(s_GlobalLevel));
		Info(LogCategory::General, "==========================================");

		return true;
	}
	catch (...)
	{
		DeleteCriticalSection(&s_LogLock);
		s_Initialized = false;
		return false;
	}
}

void Logger::Shutdown()
{
	if (!s_Initialized)
		return;

	try
	{
		Info(LogCategory::General, "Shutting down logger...");
		Flush();

		DeleteCriticalSection(&s_LogLock);
		s_Initialized = false;
	}
	catch (...)
	{
		// Ignore shutdown errors
	}
}

bool Logger::IsInitialized()
{
	return s_Initialized;
}

void Logger::SetLogLevel(LogLevel level)
{
	s_GlobalLevel = level;
}

void Logger::SetCategoryLevel(LogCategory category, LogLevel level)
{
	int idx = static_cast<int>(category);
	if (idx >= 0 && idx < 10)
	{
		s_CategoryLevels[idx] = level;
	}
}

void Logger::Flush()
{
	// File is opened/closed on each write, nothing to flush
}

void Logger::LogMemoryOp(const char* operation, void* address, size_t size, bool success, const char* details)
{
	Memory(success ? LogLevel::Debug : LogLevel::Warning,
		"Memory {}: addr={} size={} {} {}",
		operation, address, size,
		success ? "SUCCESS" : "FAILED",
		details ? details : "");
}

void Logger::LogHookInstall(const char* hookName, void* targetAddress, void* hookAddress, bool success, const char* details)
{
	Hooks(success ? LogLevel::Info : LogLevel::Error,
		"Hook '{}': target={} hook={} {} {}",
		hookName, targetAddress, hookAddress,
		success ? "INSTALLED" : "FAILED",
		details ? details : "");
}

void Logger::LogConfigChange(const char* setting, const char* oldValue, const char* newValue)
{
	Config(LogLevel::Info,
		"Config changed: '{}' = '{}' -> '{}'",
		setting, oldValue ? oldValue : "(null)", newValue ? newValue : "(null)");
}

void Logger::LogDecision(const char* context, const char* decision, const char* reasoning)
{
	Debug(LogCategory::General,
		"Decision [{}]: {} {}",
		context, decision, reasoning ? reasoning : "");
}

void Logger::LogBotIdentity(const char* botName, const char* clanTag, const char* mode, bool success)
{
	Names(success ? LogLevel::Info : LogLevel::Warning,
		"Bot identity: name='{}' tag='{}' mode='{}' {}",
		botName ? botName : "(none)",
		clanTag ? clanTag : "(none)",
		mode ? mode : "(unknown)",
		success ? "ASSIGNED" : "FAILED");
}

void Logger::LogMapListOp(const char* operation, size_t entryCount, const char* details)
{
	Map(LogLevel::Info,
		"MapList {}: entries={} {}",
		operation, entryCount, details ? details : "");
}

} // namespace BotMod