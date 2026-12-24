/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "kook-component.hpp"
#include "natives.hpp"
#include "kook-log.hpp"
#include "version.hpp"
#include <algorithm>
#include <charconv>
#include <cstdlib>

KookBridgeComponent* KookBridgeComponent::instance_ = nullptr;

namespace
{
// Small argument builder for KBR_On* dispatch.  Strings are pushed into the
// AMX heap and released after Exec.
int callPublic(IPawnScript& script, int index, const PawnArgs& args)
{
	std::vector<cell> allocations;
	for (auto it = args.items.rbegin(); it != args.items.rend(); ++it)
	{
		if (it->isString)
		{
			cell amxAddr = 0;
			cell* phys = nullptr;
			if (script.PushString(&amxAddr, &phys, StringView(it->text), false, false) == 0)
				allocations.push_back(amxAddr);
		}
		else script.Push(it->number);
	}
	cell result = 0;
	const int error = script.Exec(&result, index);
	for (cell addr : allocations) script.Release(addr);
	return error;
}
}

KookBridgeComponent* KookBridgeComponent::getInstance()
{
	if (!instance_) instance_ = new KookBridgeComponent();
	return instance_;
}

KookBridgeComponent::~KookBridgeComponent() = default;

SemanticVersion KookBridgeComponent::componentVersion() const
{
	return SemanticVersion(KOOK_BRIDGE_VERSION_MAJOR, KOOK_BRIDGE_VERSION_MINOR, KOOK_BRIDGE_VERSION_PATCH);
}

void KookBridgeComponent::onLoad(ICore* c)
{
	core_ = c;
	KOOKLogInitFile();
	KOOKLogSetMainThread();
	core_->getEventDispatcher().addEventHandler(this);
	KOOKLogMessage(core_, std::string("[KOOKBridge] kook-bridge v") + KOOK_BRIDGE_VERSION + " loaded as open.mp component");
}

void KookBridgeComponent::onInit(IComponentList* components)
{
	pawn_ = components->queryComponent<IPawnComponent>();
	if (pawn_) pawn_->getEventDispatcher().addEventHandler(this);
}

void KookBridgeComponent::onReady()
{
	// config.json is final by now; onLoad may run before it is available.
	loadConfiguration();
	if (!configuredToken_.empty()) connectBot(configuredToken_);
	else KOOKLogMessage(core_, "[KOOKBridge] No token in KOOK_BOT_TOKEN or config; call KBR_ConnectBot in the gamemode");
}

void KookBridgeComponent::free()
{
	if (core_) core_->getEventDispatcher().removeEventHandler(this);
	if (pawn_) pawn_->getEventDispatcher().removeEventHandler(this);
	if (bot_) bot_->disconnect();
	bot_.reset();
	cache_.clear();
	core_ = nullptr;
	pawn_ = nullptr;
	// The bot threads are joined by now; draining the async log queue is safe.
	KOOKLogShutdownFile();
}

void KookBridgeComponent::reset()
{
	if (bot_) bot_->disconnect();
	bot_.reset();
	cache_.clear();
}

void KookBridgeComponent::start(const std::string& token, const std::string& channelId, const std::string& channelName)
{
	sampMode_ = true;
	configuredToken_ = token;
	configuredChannelId_ = channelId;
	configuredChannelName_ = channelName;
	if (!token.empty()) connectBot(token);
}

void KookBridgeComponent::provideConfiguration(ILogger&, IEarlyConfig& config, bool defaults)
{
	if (defaults || config.getType("kook_bot_token") == ConfigOptionType_None)
	{
		config.setString("kook_bot_token", "");
	}
	if (defaults || config.getType("kook.channel_id") == ConfigOptionType_None)
	{
		config.setString("kook.channel_id", "");
	}
	if (defaults || config.getType("kook.channel_name") == ConfigOptionType_None)
	{
		config.setString("kook.channel_name", "");
	}
	if (defaults || config.getType("kook_batch_rate_limited") == ConfigOptionType_None)
	{
		config.setString("kook_batch_rate_limited", "false");
	}
	if (defaults || config.getType("kook_batch_interval_ms") == ConfigOptionType_None)
	{
		config.setString("kook_batch_interval_ms", "5000");
	}
	// Accept the dotted spelling produced by nested config.json sections as
	// an alias of each flat key, and vice versa.
	config.addAlias("kook.bot_token", "kook_bot_token", true);
	config.addAlias("kook_channel_id", "kook.channel_id", true);
	config.addAlias("kook_channel_name", "kook.channel_name", true);
	config.addAlias("kook.batch_rate_limited", "kook_batch_rate_limited", true);
	config.addAlias("kook.batch_interval_ms", "kook_batch_interval_ms", true);
}

void KookBridgeComponent::loadConfiguration()
{
	if (configurationLoaded_) return;
	configurationLoaded_ = true;
	const char* env = std::getenv("KOOK_BOT_TOKEN");
	if (env && *env)
	{
		configuredToken_ = env;
	}
	else if (core_)
	{
		const StringView flat = core_->getConfig().getString("kook_bot_token");
		if (!flat.empty()) configuredToken_.assign(flat.data(), flat.length());
		else
		{
			const StringView dotted = core_->getConfig().getString("kook.bot_token");
			if (!dotted.empty()) configuredToken_.assign(dotted.data(), dotted.length());
		}
	}
	const char* channel = std::getenv("KOOK_CHANNEL_ID");
	if (channel && *channel)
	{
		configuredChannelId_ = channel;
	}
	else if (core_)
	{
		StringView cfg = core_->getConfig().getString("kook_channel_id");
		if (cfg.empty()) cfg = core_->getConfig().getString("kook.channel_id");
		if (!cfg.empty()) configuredChannelId_.assign(cfg.data(), cfg.length());
		StringView name = core_->getConfig().getString("kook_channel_name");
		if (name.empty()) name = core_->getConfig().getString("kook.channel_name");
		if (!name.empty()) configuredChannelName_.assign(name.data(), name.length());
	}

	// Batch rate-limited chat: opt-in, mirroring omp-Discord-Bridge semantics.
	// Env vars win over config; the interval alone never enables batching.
	std::string toggle;
	if (const char* env = std::getenv("KOOK_BATCH_RATE_LIMITED"); env && *env) toggle = env;
	else if (core_)
	{
		const StringView flat = core_->getConfig().getString("kook_batch_rate_limited");
		if (!flat.empty()) toggle.assign(flat.data(), flat.length());
		else
		{
			const StringView dotted = core_->getConfig().getString("kook.batch_rate_limited");
			if (!dotted.empty()) toggle.assign(dotted.data(), dotted.length());
		}
	}
	batchRateLimited_ = toggle == "1" || toggle == "true";

	std::string interval;
	if (const char* env = std::getenv("KOOK_BATCH_INTERVAL_MS"); env && *env) interval = env;
	else if (core_)
	{
		const StringView flat = core_->getConfig().getString("kook_batch_interval_ms");
		if (!flat.empty()) interval.assign(flat.data(), flat.length());
		else
		{
			const StringView dotted = core_->getConfig().getString("kook.batch_interval_ms");
			if (!dotted.empty()) interval.assign(dotted.data(), dotted.length());
		}
	}
	if (!interval.empty())
	{
		int parsed = 0;
		const auto result = std::from_chars(interval.data(), interval.data() + interval.size(), parsed);
		if (result.ec == std::errc() && result.ptr == interval.data() + interval.size() && parsed > 0)
			batchIntervalMs_ = parsed;
	}
}

bool KookBridgeComponent::connectBot(const std::string& token)
{
	loadConfiguration(); // lazy: scripts may call before onReady
	if (token.empty()) return false;
	if (bot_ && bot_->connected()) return false;
	bot_ = std::make_unique<KookBot>();
	wireBotHandlers();
	return bot_->connect(token);
}

bool KookBridgeComponent::requestDisconnect()
{
	if (!bot_) return false;
	if (insideBotUpdate_)
	{
		// Disconnecting here would free the object update() is running on.
		disconnectRequested_ = true;
		return true;
	}
	bot_->disconnect();
	bot_.reset();
	cache_.clear();
	return true;
}

void KookBridgeComponent::performPendingDisconnect()
{
	if (!disconnectRequested_) return;
	disconnectRequested_ = false;
	if (bot_)
	{
		bot_->disconnect();
		bot_.reset();
		cache_.clear();
	}
}

void KookBridgeComponent::wireBotHandlers()
{
	KookBot::Handlers handlers;
	handlers.onReady = [this](const KOOKJson&)
	{
		KOOKLogMessage(core_, "[KOOKBridge] Bot connected to KOOK");
		hydrate();
		dispatchSimple("KBR_OnReady");
	};
	handlers.onReconnecting = [this]
	{
		KOOKLogWarning(core_, "[KOOKBridge] Gateway connection lost, reconnecting");
	};
	handlers.onTerminalFailure = [this](const std::string& error)
	{
		KOOKLogWarning(core_, std::string("[KOOKBridge] Fatal connection error: ") + error);
	};
	handlers.onBootstrapRetry = [this](const std::string& label, const std::string& error, int attempt, int delayMs)
	{
		KOOKLogWarning(core_, "[KOOKBridge] Startup " + label + " hit a transient network failure (" + error
			+ "), retrying in " + std::to_string(delayMs / 1000) + "s (attempt " + std::to_string(attempt) + ")");
	};
	handlers.onEvent = [this](const KookEvent& event, const KOOKJson&)
	{
		applyEvent(event);
	};
	handlers.onRestFailure = [this](const std::string& action, const KookHttp::Response& response)
	{
		dispatchActionFail(action, response.httpStatus, response.code, response.message);
	};
	bot_->setHandlers(std::move(handlers));
}

void KookBridgeComponent::hydrate()
{
	// KOOK has no initial guild snapshot over the gateway: guilds, channels
	// and roles are fetched over REST once the websocket is up.  Members are
	// lazy-loaded on demand instead of pulling full user lists.
	bot_->submit("hydrate:guilds", [](KookHttp& http) { return http.guildList(); },
		[this](const KookHttp::Response& response)
	{
		if (!response.success()) return;
		const auto items = response.data.find("items");
		if (items == response.data.end() || !items->is_array()) return;
		for (const auto& item : *items)
		{
			KookGuild guild = kookGuildFromJson(item);
			if (guild.id.empty()) continue;
			cache_.guilds[guild.id] = guild;
			hydrateGuild(guild.id);
		}
	});
}

void KookBridgeComponent::hydratePaged(const char* action,
	std::function<KookHttp::Response(KookHttp&, const std::string&, int)> fetch,
	const std::string& guildId, int page,
	std::function<void(const KOOKJson&)> store)
{
	if (!bot_) return;
	bot_->submit(action, [fetch, guildId, page](KookHttp& http) { return fetch(http, guildId, page); },
		[this, action, fetch, store, guildId, page](const KookHttp::Response& response)
	{
		if (!response.success()) return;
		const auto list = response.data.find("items");
		if (list != response.data.end() && list->is_array())
			for (const auto& entry : *list) store(entry);
		const auto meta = response.data.find("meta");
		if (meta != response.data.end() && meta->is_object())
		{
			const int total = jsonInt(*meta, "page_total", page);
			if (page < total) hydratePaged(action, fetch, guildId, page + 1, store);
		}
	});
}

void KookBridgeComponent::hydrateGuild(const std::string& guildId)
{
	if (!bot_ || guildId.empty()) return;
	// Docs: guild/view has no channels/roles arrays.  Channels, roles and
	// members come from their own paginated list endpoints; the chains run in
	// the background so startup is never blocked.
	hydratePaged("hydrate:channels",
		[](KookHttp& http, const std::string& g, int p) { return http.channelList(g, p); }, guildId, 1,
		[this, guildId](const KOOKJson& entry)
	{
		KookChannel channel = kookChannelFromJson(entry);
		if (channel.guildId.empty()) channel.guildId = guildId;
		if (!channel.id.empty()) cache_.channels[channel.id] = channel;
	});
	hydratePaged("hydrate:roles",
		[](KookHttp& http, const std::string& g, int p) { return http.guildRoleList(g, p); }, guildId, 1,
		[this, guildId](const KOOKJson& entry)
	{
		KookRole role = kookRoleFromJson(entry);
		role.guildId = guildId;
		if (role.roleId) cache_.roles[KookCache::roleKey(guildId, role.roleId)] = role;
	});
	// Docs (guild.md): user-list items are full user objects including
	// nickname and guild-specific roles.
	hydratePaged("hydrate:members",
		[](KookHttp& http, const std::string& g, int p) { return http.guildUserList(g, p); }, guildId, 1,
		[this, guildId](const KOOKJson& entry)
	{
		KookUser user = kookUserFromJson(entry);
		if (user.id.empty()) return;
		cache_.users[user.id] = user;
		auto& members = cache_.guildMembers[guildId];
		if (std::find(members.begin(), members.end(), user.id) == members.end())
			members.push_back(user.id);
	});
}

void KookBridgeComponent::onTick(Microseconds, TimePoint)
{
	KOOKLogFlush(core_);
	if (bot_)
	{
		insideBotUpdate_ = true;
		try { bot_->update(); }
		catch (...) { insideBotUpdate_ = false; performPendingDisconnect(); return; }
		insideBotUpdate_ = false;
	}
	deliverReadyToLateScripts();
	performPendingDisconnect();
}

void KookBridgeComponent::deliverReadyToLateScripts()
{
	if (scriptsAwaitingReady_.empty() || !bot_ || !bot_->ready()) return;
	for (int scriptId : scriptsAwaitingReady_)
	{
		for (IPawnScript* script : scripts())
		{
			if (script->GetID() != scriptId) continue;
			int index = 0;
			if (script->FindPublic("KBR_OnReady", &index) == 0 && index >= 0)
				callPublic(*script, index, PawnArgs());
		}
	}
	scriptsAwaitingReady_.clear();
}

void KookBridgeComponent::onAmxLoad(IPawnScript& script)
{
	RegisterKOOKNatives(script);
	if (bot_ && bot_->ready()) scriptsAwaitingReady_.push_back(script.GetID());
}

void KookBridgeComponent::onAmxUnload(IPawnScript& script)
{
	ForgetKOOKNativeScript(script);
}

void KookBridgeComponent::onAmxLoad(AMX* amx)
{
	// SampPawnComponent::load registers the natives itself.
	sampPawn_.load(amx);
	if (bot_ && bot_->ready())
	{
		if (IPawnScript* script = sampPawn_.getScript(amx))
			scriptsAwaitingReady_.push_back(script->GetID());
	}
}

void KookBridgeComponent::onAmxUnload(AMX* amx)
{
	sampPawn_.unload(amx);
}

std::vector<IPawnScript*> KookBridgeComponent::scripts()
{
	std::vector<IPawnScript*> out;
	IPawnComponent* component = sampMode_ ? static_cast<IPawnComponent*>(&sampPawn_) : pawn_;
	if (!component) return out;
	if (IPawnScript* main = component->mainScript()) out.push_back(main);
	for (IPawnScript* side : component->sideScripts()) out.push_back(side);
	return out;
}

IPawnScript* KookBridgeComponent::findScriptWithCallback(const char* name, int* index)
{
	for (IPawnScript* script : scripts())
	{
		if (script->FindPublic(name, index) == 0 && *index >= 0) return script;
	}
	return nullptr;
}

IPawnScript* KookBridgeComponent::scriptForAmx(AMX* amx)
{
	for (IPawnScript* script : scripts())
	{
		if (script->GetAMX() == amx) return script;
	}
	return nullptr;
}

void kookInvokeCallback(IPawnScript& script, const char* name, const PawnArgs& args)
{
	int index = 0;
	if (script.FindPublic(name, &index) != 0 || index < 0) return;
	callPublic(script, index, args);
}

void KookBridgeComponent::dispatchArgs(const char* callback, const PawnArgs& args)
{
	int index = 0;
	if (IPawnScript* script = findScriptWithCallback(callback, &index))
		callPublic(*script, index, args);
}

void KookBridgeComponent::dispatchSimple(const char* callback)
{
	dispatchArgs(callback, PawnArgs());
}

void KookBridgeComponent::dispatchWithUser(const char* callback, const std::string& userId, const std::string& guildId, const PawnArgs& args)
{
	// Voice/member events carry only the user id - no name.  If the profile
	// is not cached yet, fetch it first so getters inside the callback work.
	if (userId.empty() || cache_.users.count(userId) || !bot_)
	{
		dispatchArgs(callback, args);
		return;
	}
	const std::string cb(callback);
	bot_->submit("user/view", [userId, guildId](KookHttp& http) { return http.userView(userId, guildId); },
		[this, cb, args](const KookHttp::Response& response)
	{
		if (response.success())
		{
			KookUser user = kookUserFromJson(response.data);
			if (!user.id.empty()) cache_.users[user.id] = user;
		}
		dispatchArgs(cb.c_str(), args);
	});
}

void KookBridgeComponent::dispatchMessageEvent(const char* callback, const std::string& messageId)
{
	int index = 0;
	IPawnScript* script = findScriptWithCallback(callback, &index);
	if (!script) return;
	callPublic(*script, index, PawnArgs().num(handleFor("message", messageId)));
}

void KookBridgeComponent::dispatchButtonClick(const std::string& messageId, const std::string& userId, const std::string& value)
{
	int index = 0;
	IPawnScript* script = findScriptWithCallback("KBR_OnButtonClick", &index);
	if (!script) return;
	callPublic(*script, index, PawnArgs()
		.num(handleFor("message", messageId))
		.num(handleFor("user", userId))
		.str(value));
}

void KookBridgeComponent::dispatchActionFail(const std::string& action, int httpStatus, int kookCode, const std::string& message)
{
	int index = 0;
	IPawnScript* script = findScriptWithCallback("KBR_OnActionFail", &index);
	if (!script) return;
	callPublic(*script, index, PawnArgs()
		.str(action)
		.num(httpStatus)
		.num(kookCode)
		.str(message));
}

void KookBridgeComponent::dispatchImageUploaded(const std::string& filename, const std::string& url)
{
	dispatchArgs("KBR_OnImageUploaded", PawnArgs().str(filename).str(url));
}

cell KookBridgeComponent::handleFor(const std::string& kind, const std::string& id)
{
	if (id.empty()) return 0;
	const std::string key = kind + ":" + id;
	const auto it = handleById_.find(key);
	if (it != handleById_.end()) return it->second;
	const cell handle = nextHandle_++;
	handleById_[key] = handle;
	idByHandle_[handle] = key;
	return handle;
}

std::string KookBridgeComponent::idFor(const std::string& kind, cell handle)
{
	const auto it = idByHandle_.find(handle);
	if (it == idByHandle_.end()) return std::string();
	const std::string prefix = kind + ":";
	if (it->second.rfind(prefix, 0) != 0) return std::string();
	return it->second.substr(prefix.size());
}

void KookBridgeComponent::applyEvent(const KookEvent& event)
{
	switch (event.kind)
	{
	case KookEventKind::MessageCreate:
	{
		cache_.storeMessage(event.message);
		if (!event.user.id.empty()) cache_.users[event.user.id] = event.user;
		dispatchMessageEvent("KBR_OnMessageCreate", event.message.id);
		break;
	}
	case KookEventKind::MessageUpdate:
	{
		auto it = cache_.messages.find(event.messageId);
		if (it != cache_.messages.end() && !event.message.content.empty())
			it->second.content = event.message.content;
		dispatchMessageEvent("KBR_OnMessageUpdate", event.messageId);
		break;
	}
	case KookEventKind::MessageDelete:
		cache_.messages.erase(event.messageId);
		dispatchMessageEvent("KBR_OnMessageDelete", event.messageId);
		break;
	case KookEventKind::ChannelCreate:
		cache_.channels[event.channel.id] = event.channel;
		dispatchArgs("KBR_OnChannelCreate", PawnArgs().num(handleFor("channel", event.channel.id)));
		break;
	case KookEventKind::ChannelUpdate:
		cache_.channels[event.channel.id] = event.channel;
		dispatchArgs("KBR_OnChannelUpdate", PawnArgs().num(handleFor("channel", event.channel.id)));
		break;
	case KookEventKind::ChannelDelete:
		cache_.channels.erase(event.channel.id);
		dispatchArgs("KBR_OnChannelDelete", PawnArgs().num(handleFor("channel", event.channel.id)));
		break;
	case KookEventKind::GuildUpdate:
		cache_.guilds[event.guild.id] = event.guild;
		dispatchArgs("KBR_OnGuildUpdate", PawnArgs().num(handleFor("guild", event.guild.id)));
		break;
	case KookEventKind::GuildDelete:
		cache_.guilds.erase(event.guildId);
		dispatchArgs("KBR_OnGuildDelete", PawnArgs().num(handleFor("guild", event.guildId)));
		break;
	case KookEventKind::GuildJoin:
		// Bot was added to a new guild while running: fill its cache.
		hydrateGuild(event.guildId);
		dispatchArgs("KBR_OnGuildJoin", PawnArgs().num(handleFor("guild", event.guildId)));
		break;
	case KookEventKind::GuildLeave:
		cache_.guilds.erase(event.guildId);
		for (auto it = cache_.channels.begin(); it != cache_.channels.end();)
		{
			if (it->second.guildId == event.guildId) it = cache_.channels.erase(it);
			else ++it;
		}
		for (auto it = cache_.roles.begin(); it != cache_.roles.end();)
		{
			if (it->second.guildId == event.guildId) it = cache_.roles.erase(it);
			else ++it;
		}
		cache_.guildMembers.erase(event.guildId);
		dispatchArgs("KBR_OnGuildDelete", PawnArgs().num(handleFor("guild", event.guildId)));
		break;
	case KookEventKind::GuildMemberAdd:
	{
		auto& members = cache_.guildMembers[event.guildId];
		if (std::find(members.begin(), members.end(), event.userId) == members.end())
			members.push_back(event.userId);
		dispatchWithUser("KBR_OnGuildMemberAdd", event.userId, event.guildId, PawnArgs()
			.num(handleFor("user", event.userId))
			.num(handleFor("guild", event.guildId)));
		break;
	}
	case KookEventKind::GuildMemberRemove:
	{
		dispatchArgs("KBR_OnGuildMemberRemove", PawnArgs()
			.num(handleFor("user", event.userId))
			.num(handleFor("guild", event.guildId)));
		cache_.users.erase(event.userId);
		cache_.voiceChannels.erase(event.userId);
		auto membersIt = cache_.guildMembers.find(event.guildId);
		if (membersIt != cache_.guildMembers.end())
		{
			auto& members = membersIt->second;
			members.erase(std::remove(members.begin(), members.end(), event.userId), members.end());
		}
		break;
	}
	case KookEventKind::GuildMemberUpdate:
		if (!event.user.id.empty()) cache_.users[event.user.id] = event.user;
		dispatchArgs("KBR_OnGuildMemberUpdate", PawnArgs()
			.num(handleFor("user", event.userId))
			.num(handleFor("guild", event.guildId)));
		break;
	case KookEventKind::GuildMemberOnline:
	case KookEventKind::GuildMemberOffline:
	{
		auto it = cache_.users.find(event.userId);
		if (it != cache_.users.end()) it->second.online = event.kind == KookEventKind::GuildMemberOnline;
		dispatchArgs(event.kind == KookEventKind::GuildMemberOnline ? "KBR_OnGuildMemberOnline" : "KBR_OnGuildMemberOffline",
			PawnArgs().num(handleFor("user", event.userId)));
		break;
	}
	case KookEventKind::VoiceJoin:
	case KookEventKind::VoiceLeave:
		if (event.kind == KookEventKind::VoiceJoin) cache_.voiceChannels[event.userId] = event.channelId;
		else cache_.voiceChannels.erase(event.userId);
		dispatchWithUser(event.kind == KookEventKind::VoiceJoin ? "KBR_OnVoiceJoin" : "KBR_OnVoiceLeave",
			event.userId, event.guildId,
			PawnArgs()
				.num(handleFor("user", event.userId))
				.num(handleFor("channel", event.channelId)));
		break;
	case KookEventKind::RoleCreate:
	case KookEventKind::RoleUpdate:
		cache_.roles[KookCache::roleKey(event.guildId, event.role.roleId)] = event.role;
		dispatchArgs(event.kind == KookEventKind::RoleCreate ? "KBR_OnGuildRoleCreate" : "KBR_OnGuildRoleUpdate",
			PawnArgs().num(handleFor("guild", event.guildId)).num(event.role.roleId));
		break;
	case KookEventKind::RoleDelete:
		cache_.roles.erase(KookCache::roleKey(event.guildId, event.roleId));
		dispatchArgs("KBR_OnGuildRoleDelete", PawnArgs().num(handleFor("guild", event.guildId)).num(event.roleId));
		break;
	case KookEventKind::UserUpdate:
		if (!event.user.id.empty()) cache_.users[event.user.id] = event.user;
		dispatchArgs("KBR_OnUserUpdate", PawnArgs().num(handleFor("user", event.userId)));
		break;
	case KookEventKind::ReactionAdd:
	case KookEventKind::ReactionRemove:
		dispatchArgs(event.kind == KookEventKind::ReactionAdd ? "KBR_OnReactionAdd" : "KBR_OnReactionRemove",
			PawnArgs()
				.num(handleFor("message", event.messageId))
				.num(handleFor("user", event.userId))
				.str(event.emoji));
		break;
	case KookEventKind::PinMessage:
	case KookEventKind::UnpinMessage:
		dispatchArgs(event.kind == KookEventKind::PinMessage ? "KBR_OnMessagePin" : "KBR_OnMessageUnpin",
			PawnArgs()
				.num(handleFor("message", event.messageId))
				.num(handleFor("user", event.userId)));
		break;
	case KookEventKind::ButtonClick:
		dispatchButtonClick(event.messageId, event.userId, event.value);
		break;
	default:
		break;
	}
}
