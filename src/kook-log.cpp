/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "KOOK-log.hpp"
#include <core.hpp>
#include "samp-plugin.hpp"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <utility>

namespace
{
constexpr std::size_t MAX_QUEUED_MESSAGES = 512;

std::mutex g_queueMutex;
std::deque<std::pair<LogLevel, std::string>> g_queue;
std::size_t g_droppedMessages = 0;
std::thread::id g_mainThread;
bool g_mainThreadKnown = false;

void writeNow(ICore* core, LogLevel level, const std::string& message)
{
	if (core)
	{
		core->logLn(level, "%s", message.c_str());
		return;
	}
	if (logprintf)
	{
		logprintf("%s", message.c_str());
	}
}

// Minimal self-contained file logging: one mutex-guarded append stream.
// Volume is low (a few lines per second even in debug mode), so direct
// writes beat the complexity of an async pipeline, and flushing every line
// keeps the tail of the log intact through crashes - exactly when it matters.
std::mutex g_fileMutex;
std::ofstream g_file;

void writeFileLine(const char* levelTag, const std::string& message)
{
	std::lock_guard<std::mutex> lock(g_fileMutex);
	if (!g_file.is_open()) return;
	const auto now = std::chrono::system_clock::now();
	const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
	const std::time_t t = std::chrono::system_clock::to_time_t(now);
	std::tm tm;
#ifdef _WIN32
	localtime_s(&tm, &t);
#else
	localtime_r(&t, &tm);
#endif
	char stamp[32];
	std::snprintf(stamp, sizeof stamp, "%04d-%02d-%02d %02d:%02d:%02d.%03d",
		tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
		static_cast<int>(ms.count()));
	g_file << '[' << stamp << "] [" << levelTag << "] [t:" << std::this_thread::get_id() << "] " << message << '\n';
	g_file.flush();
}

ICore* g_cachedCore = nullptr;

void writeLog(ICore* core, LogLevel level, const std::string& message)
{
	// Remember the core pointer: network threads have no access to it, but
	// their queued console output still needs it.  Benign race - the pointer
	// is the same for the process lifetime in practice.
	if (core) g_cachedCore = core;
	else core = g_cachedCore;
	// File output is thread-safe on its own - write from any thread before
	// the console path decides on main-thread buffering.
	writeFileLine(level == LogLevel::Warning ? "warning" : "info", message);
	if (g_mainThreadKnown && std::this_thread::get_id() != g_mainThread)
	{
		std::lock_guard<std::mutex> lock(g_queueMutex);
		if (g_queue.size() < MAX_QUEUED_MESSAGES) g_queue.emplace_back(level, message);
		else ++g_droppedMessages;
		return;
	}
	writeNow(core, level, message);
}
}

void KOOKLogWarning(ICore* core, const std::string& message)
{
	writeLog(core, LogLevel::Warning, message);
}

void KOOKLogMessage(ICore* core, const std::string& message)
{
	writeLog(core, LogLevel::Message, message);
}

void KOOKLogSetMainThread()
{
	g_mainThread = std::this_thread::get_id();
	g_mainThreadKnown = true;
}

void KOOKLogFlush(ICore* core)
{
	std::deque<std::pair<LogLevel, std::string>> pending;
	std::size_t dropped = 0;
	{
		std::lock_guard<std::mutex> lock(g_queueMutex);
		if (g_queue.empty() && g_droppedMessages == 0) return;
		pending.swap(g_queue);
		dropped = g_droppedMessages;
		g_droppedMessages = 0;
	}
	for (const auto& entry : pending)
	{
		writeNow(core, entry.first, entry.second);
	}
	if (dropped > 0)
	{
		writeNow(core, LogLevel::Warning, "[KOOKBridge] " + std::to_string(dropped) + " log message(s) were dropped");
	}
}

void KOOKLogInitFile()
{
	std::lock_guard<std::mutex> lock(g_fileMutex);
	if (g_file.is_open()) return;
	try
	{
		std::filesystem::create_directories("logs");
		const std::string path = "logs/kook-bridge.log";
		// Single-generation rotation at startup: a runaway debug session
		// cannot fill the disk, and the previous boot's log survives as
		// kook-bridge.old.log.
		std::error_code ec;
		const auto size = std::filesystem::file_size(path, ec);
		if (!ec && size > 5 * 1024 * 1024)
		{
			std::filesystem::remove("logs/kook-bridge.old.log", ec);
			std::filesystem::rename(path, "logs/kook-bridge.old.log", ec);
			// A failed rename (file locked etc.) just falls through to appending.
		}
		g_file.open(path, std::ios::app);
	}
	catch (...)
	{
		// Console-only fallback: a missing/unwritable logs directory must not
		// prevent the plugin from loading.
	}
}

void KOOKLogShutdownFile()
{
	std::lock_guard<std::mutex> lock(g_fileMutex);
	if (g_file.is_open()) g_file.close();
}

namespace
{
std::atomic<bool> g_debugMode{ false };
}

void KOOKLogSetDebug(bool enabled)
{
	g_debugMode.store(enabled, std::memory_order_relaxed);
}

bool KOOKLogDebugEnabled()
{
	return g_debugMode.load(std::memory_order_relaxed);
}

void KOOKLogDebug(ICore* core, const std::string& message)
{
	if (!KOOKLogDebugEnabled()) return;
	writeLog(core, LogLevel::Message, "[KOOKBridge:debug] " + message);
}
