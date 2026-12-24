/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "samp-plugin.hpp"
#include "samp-amx.hpp"
#include "samp-config.hpp"
#include "kook-component.hpp"
#include "kook-log.hpp"
#include "version.hpp"
#include <cstdlib>

logprintf_t logprintf = nullptr;

namespace
{
std::string firstValue(const char* environmentName, const char* configName, const char* fallbackConfigName = nullptr)
{
	const char* env = std::getenv(environmentName);
	if (env && *env) return env;
	std::string value = readSampConfigValue(configName);
	if (value.empty() && fallbackConfigName) value = readSampConfigValue(fallbackConfigName);
	return value;
}
}

PLUGIN_EXPORT unsigned int PLUGIN_CALL Supports()
{
	return SUPPORTS_VERSION | SUPPORTS_AMX_NATIVES | SUPPORTS_PROCESS_TICK;
}

PLUGIN_EXPORT bool PLUGIN_CALL Load(void** data)
{
	if (!data) return false;
	SampAmx::setFunctionTable(data[PLUGIN_DATA_AMX_EXPORTS]);
	logprintf = reinterpret_cast<logprintf_t>(data[PLUGIN_DATA_LOGPRINTF]);
	KOOKLogInitFile();
	KOOKLogSetMainThread();

	const std::string token = firstValue("KOOK_BOT_TOKEN", "kook_bot_token", "kook.bot_token");
	const std::string channelId = firstValue("KOOK_CHANNEL_ID", "kook_channel_id", "kook.channel_id");
	const std::string channelName = firstValue("KOOK_CHANNEL_NAME", "kook_channel_name", "kook.channel_name");
	KookBridgeComponent::getInstance()->start(token, channelId, channelName);

	if (logprintf)
	{
		logprintf("[KOOKBridge] kook-bridge v%s loaded as SA-MP plugin", KOOK_BRIDGE_VERSION);
		if (token.empty())
			logprintf("[KOOKBridge] No token in KOOK_BOT_TOKEN or server.cfg; call KBR_ConnectBot in the gamemode");
	}
	return true;
}

PLUGIN_EXPORT void PLUGIN_CALL Unload()
{
	KookBridgeComponent::getInstance()->free();
	SampAmx::setFunctionTable(nullptr);
	if (logprintf) logprintf("[KOOKBridge] SA-MP plugin unloaded");
	logprintf = nullptr;
}

PLUGIN_EXPORT int PLUGIN_CALL AmxLoad(AMX* amx)
{
	KookBridgeComponent::getInstance()->onAmxLoad(amx);
	return AMX_ERR_NONE;
}

PLUGIN_EXPORT int PLUGIN_CALL AmxUnload(AMX* amx)
{
	KookBridgeComponent::getInstance()->onAmxUnload(amx);
	return AMX_ERR_NONE;
}

PLUGIN_EXPORT void PLUGIN_CALL ProcessTick()
{
	KookBridgeComponent::getInstance()->onTick(Microseconds {}, TimePoint {});
}
