/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include <string>
#include <cstdint>

namespace KOOKUtils
{
	std::string escapeJson(const std::string& str);
	std::string unescapeJson(const std::string& str);
	std::string urlEncode(const std::string& str);
	std::string base64Encode(const std::string& data);

	// KOOK requires UTF-8; SA-MP and open.mp scripts usually hold Windows-1252.
	bool isValidUtf8(const std::string& text);
	std::string windows1252ToUtf8(const std::string& text);
	// Characters without a Windows-1252 byte (emojis, other scripts) become '?'.
	std::string utf8ToWindows1252(const std::string& text);

	// Converts between UTF-8 and the system ANSI code page - GBK on Chinese
	// Windows, Windows-1252 on Western Windows - which is what SA-MP/open.mp
	// scripts actually hold.  Characters the ANSI page cannot represent
	// (emojis, foreign scripts) become '?'.  On non-Windows builds this falls
	// back to the Windows-1252 mapping.
	std::string ansiToUtf8(const std::string& text);
	std::string utf8ToAnsi(const std::string& text);

	std::string extractJsonString(const std::string& json, const std::string& key);
	int64_t extractJsonInt(const std::string& json, const std::string& key);
	bool extractJsonBool(const std::string& json, const std::string& key);

	std::string buildJsonObject(const std::string& content);
	std::string buildJsonPair(const std::string& key, const std::string& value);
	std::string buildJsonPair(const std::string& key, int64_t value);
	std::string buildJsonPair(const std::string& key, bool value);

	std::string snowflakeToString(uint64_t snowflake);
	uint64_t stringToSnowflake(const std::string& str);

	uint64_t getCurrentTimestamp();
	uint64_t parseKOOKTimestamp(const std::string& timestamp);
}
