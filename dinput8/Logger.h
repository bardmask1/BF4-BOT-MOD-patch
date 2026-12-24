/*
 * File: Logger.h
 * BF4 LAN Bot Mod - Robust Logging System (simple file-based, no spdlog)
 *
 * Made by Bardmask. You can do whatever you want with this -
 * use it, modify it, distribute it, anything. Just give credit.
 */

#pragma once

#include <string>
#include <vector>
#include <sstream>
#include <windows.h>

namespace BotMod
{

enum class LogLevel
{
	Trace = 0,
	Debug = 1,
	Info = 2,
	Warning = 3,
	Error = 4,
	Critical = 5
};

enum class LogCategory
{
	General,
	AimProfile,
	BotNames,
	BotChat,
	MapList,
	ChatCommands,
	Hooks,
	Config,
	Performance,
	Memory
};

class Logger
{
public:
	// Initialize the logging system
	static bool Initialize(const char* logDirectory, const char* logPrefix = "BotSettingsEnhanced");

	// Shutdown the logging system
	static void Shutdown();

	// Check if logger is initialized
	static bool IsInitialized();

	// Set global log level
	static void SetLogLevel(LogLevel level);

	// Set log level for specific category
	static void SetCategoryLevel(LogCategory category, LogLevel level);

	// Log functions with category (format string with {} placeholders)
	template<typename... Args>
	static void Log(LogCategory category, LogLevel level, const char* fmt, Args&&... args)
	{
		if (!s_Initialized)
			return;

		if (static_cast<int>(level) < static_cast<int>(s_GlobalLevel))
			return;

		int idx = static_cast<int>(category);
		if (idx >= 0 && idx < 10)
		{
			if (static_cast<int>(level) < static_cast<int>(s_CategoryLevels[idx]))
				return;
		}

		std::string message = FormatString(fmt, std::forward<Args>(args)...);
		WriteToFile(category, level, message);
	}

	template<typename... Args>
	static void Trace(LogCategory category, const char* fmt, Args&&... args)
	{
		Log(category, LogLevel::Trace, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Debug(LogCategory category, const char* fmt, Args&&... args)
	{
		Log(category, LogLevel::Debug, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Info(LogCategory category, const char* fmt, Args&&... args)
	{
		Log(category, LogLevel::Info, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Warn(LogCategory category, const char* fmt, Args&&... args)
	{
		Log(category, LogLevel::Warning, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Error(LogCategory category, const char* fmt, Args&&... args)
	{
		Log(category, LogLevel::Error, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Critical(LogCategory category, const char* fmt, Args&&... args)
	{
		Log(category, LogLevel::Critical, fmt, std::forward<Args>(args)...);
	}

	// Convenience functions for common categories
	template<typename... Args>
	static void Aim(LogLevel level, const char* fmt, Args&&... args)
	{
		Log(LogCategory::AimProfile, level, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Names(LogLevel level, const char* fmt, Args&&... args)
	{
		Log(LogCategory::BotNames, level, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Chat(LogLevel level, const char* fmt, Args&&... args)
	{
		Log(LogCategory::BotChat, level, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Map(LogLevel level, const char* fmt, Args&&... args)
	{
		Log(LogCategory::MapList, level, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Commands(LogLevel level, const char* fmt, Args&&... args)
	{
		Log(LogCategory::ChatCommands, level, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Hooks(LogLevel level, const char* fmt, Args&&... args)
	{
		Log(LogCategory::Hooks, level, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Config(LogLevel level, const char* fmt, Args&&... args)
	{
		Log(LogCategory::Config, level, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Perf(LogLevel level, const char* fmt, Args&&... args)
	{
		Log(LogCategory::Performance, level, fmt, std::forward<Args>(args)...);
	}

	template<typename... Args>
	static void Memory(LogLevel level, const char* fmt, Args&&... args)
	{
		Log(LogCategory::Memory, level, fmt, std::forward<Args>(args)...);
	}

	// Flush all loggers
	static void Flush();

	// Log a memory operation (read/write)
	static void LogMemoryOp(const char* operation, void* address, size_t size, bool success, const char* details = nullptr);

	// Log a hook installation
	static void LogHookInstall(const char* hookName, void* targetAddress, void* hookAddress, bool success, const char* details = nullptr);

	// Log a config change
	static void LogConfigChange(const char* setting, const char* oldValue, const char* newValue);

	// Log a calculation/decision
	static void LogDecision(const char* context, const char* decision, const char* reasoning = nullptr);

	// Log bot name/tag assignment
	static void LogBotIdentity(const char* botName, const char* clanTag, const char* mode, bool success);

	// Log map list operations
	static void LogMapListOp(const char* operation, size_t entryCount, const char* details = nullptr);

private:
	static bool s_Initialized;
	static LogLevel s_GlobalLevel;
	static LogLevel s_CategoryLevels[10];
	static CRITICAL_SECTION s_LogLock;
	static char s_LogPath[MAX_PATH * 2];

	static std::string CategoryToString(LogCategory category);
	static std::string LevelToString(LogLevel level);

	// Format string with {} or {:spec} placeholders replaced by arguments
	template<typename... Args>
	static std::string FormatString(const char* fmt, Args&&... args)
	{
		std::string result = fmt;
		std::vector<std::string> argStrings;

		auto addArg = [&](auto&& arg) {
			std::ostringstream oss;
			oss << arg;
			argStrings.push_back(oss.str());
		};
		(addArg(std::forward<Args>(args)), ...);

		size_t argIndex = 0;
		size_t pos = 0;
		while ((pos = result.find('{', pos)) != std::string::npos)
		{
			size_t endPos = result.find('}', pos);
			if (endPos == std::string::npos)
				break;

			if (argIndex < argStrings.size())
			{
				result.replace(pos, endPos - pos + 1, argStrings[argIndex]);
				pos += argStrings[argIndex].length();
			}
			else
			{
				pos = endPos + 1;
			}
			argIndex++;
		}

		return result;
	}

	static void WriteToFile(LogCategory category, LogLevel level, const std::string& message);
};

} // namespace BotMod

// Compatibility macros for existing code
#define LOG_INFO(category, ...) BotMod::Logger::Info(category, __VA_ARGS__)
#define LOG_DEBUG(category, ...) BotMod::Logger::Debug(category, __VA_ARGS__)
#define LOG_WARN(category, ...) BotMod::Logger::Warn(category, __VA_ARGS__)
#define LOG_ERROR(category, ...) BotMod::Logger::Error(category, __VA_ARGS__)
#define LOG_TRACE(category, ...) BotMod::Logger::Trace(category, __VA_ARGS__)