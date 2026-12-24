/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "kook-component.hpp"
#include "natives.hpp"
#include "natives-common.hpp"
#include "kook-image.hpp"
#include "kook-card-builder.hpp"
#include "kook-log.hpp"
#include "samp-plugin.hpp"
#include "utils.hpp"
#include <cstring>
#include <fstream>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <algorithm>

// Thin adapter layer: every native only translates AMX values into module
// calls.  Exceptions must never cross the AMX C ABI, so each body is wrapped.

namespace
{
// Shared native infrastructure (string encoding, AMX memory access, callback
// capture, message submission) lives in natives-common.
using namespace kooknatives;

using NativeFn = cell (*)(AMX*, cell*);

template <NativeFn Fn>
cell guarded(AMX* amx, cell* params) noexcept
{
	try { return Fn(amx, params); }
	catch (...) { return 0; }
}

cell AMX_NATIVE_CALL n_ConnectBot(AMX* amx, cell* params)
{
	std::string token = readString(amx, params[1]);
	if (token.empty()) token = bridge()->configuredToken();
	return bridge()->connectBot(token) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_DisconnectBot(AMX*, cell*) { return bridge()->requestDisconnect() ? 1 : 0; }
cell AMX_NATIVE_CALL n_IsConnected(AMX*, cell*) { return bridge()->bot() && bridge()->bot()->connected() ? 1 : 0; }
cell AMX_NATIVE_CALL n_IsReady(AMX*, cell*) { return bridge()->bot() && bridge()->bot()->ready() ? 1 : 0; }

// ID reverse lookup: the handle map already holds the id string.
cell idToString(const char* kind, AMX* amx, cell* params)
{
	std::string id;
	if (!validHandle(kind, params[1], id)) return 0;
	writeString(amx, params[2], id, params[3]);
	return 1;
}
cell AMX_NATIVE_CALL n_GetUserID(AMX* a, cell* p) { return idToString("user", a, p); }
cell AMX_NATIVE_CALL n_GetChannelID(AMX* a, cell* p) { return idToString("channel", a, p); }
cell AMX_NATIVE_CALL n_GetGuildID(AMX* a, cell* p) { return idToString("guild", a, p); }
cell AMX_NATIVE_CALL n_GetMessageID(AMX* a, cell* p) { return idToString("message", a, p); }

cell AMX_NATIVE_CALL n_GetBotUser(AMX*, cell*)
{
	KookBot* bot = bridge()->bot();
	if (!bot) return 0;
	const std::string id = jsonIdString(bot->botUser(), "id");
	if (id.empty()) return 0;
	return bridge()->handleFor("user", id);
}

// Templated tiny cache getters.  Entity absent = 0/empty.
template <typename T>
const T* cacheFind(const std::unordered_map<std::string, T>& map, const char* kind, cell handle, std::string& id)
{
	if (!validHandle(kind, handle, id)) return nullptr;
	const auto it = map.find(id);
	return it == map.end() ? nullptr : &it->second;
}

// Shared getter skeletons: resolve the handle to a cached entity, then write
// one string field into the script buffer or return one value field directly.
template <typename T>
cell stringField(AMX* amx, cell* params, const std::unordered_map<std::string, T>& map,
	const char* kind, const std::string T::* field)
{
	std::string id;
	const T* entity = cacheFind(map, kind, params[1], id);
	if (!entity) return 0;
	writeString(amx, params[2], entity->*field, params[3]);
	return 1;
}

template <typename T, typename V>
cell valueField(cell* params, const std::unordered_map<std::string, T>& map,
	const char* kind, const V T::* field)
{
	std::string id;
	const T* entity = cacheFind(map, kind, params[1], id);
	return entity ? static_cast<cell>(entity->*field) : 0;
}

cell AMX_NATIVE_CALL n_GetUserAvatar(AMX* amx, cell* params) { return stringField(amx, params, bridge()->cache().users, "user", &KookUser::avatar); }
cell AMX_NATIVE_CALL n_GetUserNickname(AMX* amx, cell* params) { return stringField(amx, params, bridge()->cache().users, "user", &KookUser::nickname); }
cell AMX_NATIVE_CALL n_GetUserIdentifyNum(AMX* amx, cell* params) { return stringField(amx, params, bridge()->cache().users, "user", &KookUser::identifyNum); }
cell AMX_NATIVE_CALL n_IsUserBot(AMX*, cell* params) { return valueField(params, bridge()->cache().users, "user", &KookUser::bot); }
cell AMX_NATIVE_CALL n_IsUserOnline(AMX*, cell* params) { return valueField(params, bridge()->cache().users, "user", &KookUser::online); }
cell AMX_NATIVE_CALL n_GetChannelTopic(AMX* amx, cell* params) { return stringField(amx, params, bridge()->cache().channels, "channel", &KookChannel::topic); }
cell AMX_NATIVE_CALL n_GetChannelGuild(AMX*, cell* params)
{
	std::string id; const auto* c = cacheFind(bridge()->cache().channels, "channel", params[1], id);
	if (!c || c->guildId.empty()) return 0;
	return bridge()->handleFor("guild", c->guildId);
}
cell AMX_NATIVE_CALL n_GetChannelParent(AMX*, cell* params)
{
	std::string id; const auto* c = cacheFind(bridge()->cache().channels, "channel", params[1], id);
	if (!c || c->parentId.empty()) return 0;
	return bridge()->handleFor("channel", c->parentId);
}
cell AMX_NATIVE_CALL n_GetUserVoiceChannel(AMX*, cell* params)
{
	std::string id;
	if (!validHandle("user", params[1], id)) return 0;
	const auto it = bridge()->cache().voiceChannels.find(id);
	if (it == bridge()->cache().voiceChannels.end()) return 0;
	return bridge()->handleFor("channel", it->second);
}
cell AMX_NATIVE_CALL n_IsMessageDirect(AMX*, cell* params) { return valueField(params, bridge()->cache().messages, "message", &KookMessage::direct); }
cell AMX_NATIVE_CALL n_GetMessageQuotedID(AMX* amx, cell* params)
{
	std::string id;
	const auto* m = cacheFind(bridge()->cache().messages, "message", params[1], id);
	if (!m || m->quoteId.empty()) return 0;
	writeString(amx, params[2], m->quoteId, params[3]);
	return 1;
}
cell AMX_NATIVE_CALL n_GetGuildIcon(AMX* amx, cell* params) { return stringField(amx, params, bridge()->cache().guilds, "guild", &KookGuild::icon); }
cell AMX_NATIVE_CALL n_GetGuildTopic(AMX* amx, cell* params) { return stringField(amx, params, bridge()->cache().guilds, "guild", &KookGuild::topic); }
cell AMX_NATIVE_CALL n_GetGuildOwner(AMX*, cell* params)
{
	std::string id; const auto* g = cacheFind(bridge()->cache().guilds, "guild", params[1], id);
	if (!g || g->ownerId.empty()) return 0;
	return bridge()->handleFor("user", g->ownerId);
}

const KookRole* findRole(AMX*, cell* params, std::string& guildId)
{
	if (!validHandle("guild", params[1], guildId)) return nullptr;
	const auto it = bridge()->cache().roles.find(KookCache::roleKey(guildId, static_cast<int>(params[2])));
	return it == bridge()->cache().roles.end() ? nullptr : &it->second;
}
cell AMX_NATIVE_CALL n_GetRoleName(AMX* amx, cell* params)
{
	std::string gid; const KookRole* r = findRole(amx, params, gid);
	if (!r) return 0;
	writeString(amx, params[3], r->name, params[4]);
	return 1;
}
cell AMX_NATIVE_CALL n_GetRoleColor(AMX* amx, cell* params) { std::string gid; const KookRole* r = findRole(amx, params, gid); return r ? r->color : 0; }
cell AMX_NATIVE_CALL n_GetRolePosition(AMX* amx, cell* params) { std::string gid; const KookRole* r = findRole(amx, params, gid); return r ? r->position : 0; }
cell AMX_NATIVE_CALL n_GetRolePermissions(AMX* amx, cell* params) { std::string gid; const KookRole* r = findRole(amx, params, gid); return r ? r->permissions : 0; }
cell AMX_NATIVE_CALL n_IsRoleHoist(AMX* amx, cell* params) { std::string gid; const KookRole* r = findRole(amx, params, gid); return r && r->hoist ? 1 : 0; }
cell AMX_NATIVE_CALL n_IsRoleMentionable(AMX* amx, cell* params) { std::string gid; const KookRole* r = findRole(amx, params, gid); return r && r->mentionable ? 1 : 0; }

cell AMX_NATIVE_CALL n_FindRoleByName(AMX* amx, cell* params)
{
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	const std::string name = readString(amx, params[2]);
	for (const auto& pair : bridge()->cache().roles)
	{
		if (pair.second.guildId == guildId && pair.second.name == name) return pair.second.roleId;
	}
	return 0;
}

cell AMX_NATIVE_CALL n_GetUserRoleCount(AMX*, cell* params)
{
	std::string id; const auto* u = cacheFind(bridge()->cache().users, "user", params[1], id);
	return u ? static_cast<cell>(u->roles.size()) : 0;
}
cell AMX_NATIVE_CALL n_GetUserRole(AMX*, cell* params)
{
	std::string id; const auto* u = cacheFind(bridge()->cache().users, "user", params[1], id);
	const int idx = static_cast<int>(params[2]);
	if (!u || idx < 0 || idx >= static_cast<int>(u->roles.size())) return 0;
	return u->roles[idx];
}
cell AMX_NATIVE_CALL n_HasUserRole(AMX*, cell* params)
{
	std::string id; const auto* u = cacheFind(bridge()->cache().users, "user", params[1], id);
	if (!u) return 0;
	const int roleId = static_cast<int>(params[2]);
	for (int r : u->roles) if (r == roleId) return 1;
	return 0;
}

// Temp message: only the target user sees it (KOOK temp_target_id).
// Params: 1=channel 2=user 3=text 4=callback 5=format
cell AMX_NATIVE_CALL n_SendChannelTempMessage(AMX* amx, cell* params)
{
	std::string channelId, userId;
	if (!validHandle("channel", params[1], channelId)) return 0;
	if (!validHandle("user", params[2], userId)) return 0;
	const std::string content = readString(amx, params[3]);
	if (content.empty()) return 0;
	PendingCallback cb = captureCallback(amx, params, 4, 5);
	submitMessageCreate("message:create-temp", std::move(cb),
		[=](KookHttp& http) { return http.messageCreate(channelId, content, 9, std::string(), userId); },
		channelId, content, 9, false);
	return 1;
}

// Fetches an entity over REST, caches it, then fires the completion callback
// with the entity handle as first parameter (0 on failure), varargs after.
template <typename T>
void submitFetch(AMX* amx, cell* params, int cbParam, int fmtParam,
	const char* action, std::function<KookHttp::Response(KookHttp&)> task,
	std::function<void(const T&)> cacheStore, std::function<cell(const T&)> handleOf,
	std::function<bool(const KookHttp::Response&, T&)> parse)
{
	KookBot* bot = bridge()->bot();
	if (!bot) return;
	PendingCallback cb = captureCallback(amx, params, cbParam, fmtParam);
	bot->submit(action, std::move(task),
		[cb, cacheStore, handleOf, parse](const KookHttp::Response& response) mutable
	{
		cell handle = 0;
		T entity;
		if (response.success() && parse(response, entity))
		{
			cacheStore(entity);
			handle = handleOf(entity);
		}
		fireEntityCallback(cb, handle);
	});
}

cell AMX_NATIVE_CALL n_FetchMessage(AMX* amx, cell* params)
{
	// 1=msg_id string 2=callback 3=format
	const std::string msgId = readString(amx, params[1]);
	if (msgId.empty()) return 0;
	submitFetch<KookMessage>(amx, params, 2, 3, "message/view",
		[msgId](KookHttp& http) { return http.messageView(msgId); },
		[](const KookMessage& m) { bridge()->cache().storeMessage(m); },
		[](const KookMessage& m) { return bridge()->handleFor("message", m.id); },
		[](const KookHttp::Response& r, KookMessage& m) {
			m = kookMessageFromJson(r.data);
			return !m.id.empty();
		});
	return 1;
}

cell AMX_NATIVE_CALL n_FetchUser(AMX* amx, cell* params)
{
	// 1=user_id string 2=callback 3=format
	const std::string userId = readString(amx, params[1]);
	if (userId.empty()) return 0;
	submitFetch<KookUser>(amx, params, 2, 3, "user/view",
		[userId](KookHttp& http) { return http.userView(userId); },
		[](const KookUser& u) { bridge()->cache().users[u.id] = u; },
		[](const KookUser& u) { return bridge()->handleFor("user", u.id); },
		[](const KookHttp::Response& r, KookUser& u) {
			u = kookUserFromJson(r.data);
			return !u.id.empty();
		});
	return 1;
}

cell AMX_NATIVE_CALL n_CreateGuildChannel(AMX* amx, cell* params)
{
	// 1=guild 2=name 3=type 4=callback 5=format
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	const std::string name = readString(amx, params[2]);
	if (name.empty()) return 0;
	const int type = params[3] ? static_cast<int>(params[3]) : 1;
	KookBot* bot = bridge()->bot();
	if (!bot) return 0;
	PendingCallback cb = captureCallback(amx, params, 4, 5);
	bot->submit("channel:create", [=](KookHttp& http) { return http.channelCreate(guildId, name, type); },
		[cb, guildId](const KookHttp::Response& response) mutable
	{
		cell handle = 0;
		if (response.success())
		{
			KookChannel channel = kookChannelFromJson(response.data);
			if (!channel.id.empty())
			{
				if (channel.guildId.empty()) channel.guildId = guildId;
				bridge()->cache().channels[channel.id] = channel;
				handle = bridge()->handleFor("channel", channel.id);
			}
		}
		fireEntityCallback(cb, handle);
	});
	return 1;
}

cell AMX_NATIVE_CALL n_SetChannelName(AMX* amx, cell* params)
{
	std::string channelId;
	if (!validHandle("channel", params[1], channelId)) return 0;
	const std::string name = readString(amx, params[2]);
	if (name.empty()) return 0;
	submitSimple("channel:update", [=](KookHttp& http) { return http.channelUpdate(channelId, name, std::string()); });
	const auto it = bridge()->cache().channels.find(channelId);
	if (it != bridge()->cache().channels.end()) it->second.name = name;
	return 1;
}

cell AMX_NATIVE_CALL n_SetChannelTopic(AMX* amx, cell* params)
{
	std::string channelId;
	if (!validHandle("channel", params[1], channelId)) return 0;
	const std::string topic = readString(amx, params[2]);
	submitSimple("channel:update", [=](KookHttp& http) { return http.channelUpdate(channelId, std::string(), topic); });
	const auto it = bridge()->cache().channels.find(channelId);
	if (it != bridge()->cache().channels.end()) it->second.topic = topic;
	return 1;
}

cell AMX_NATIVE_CALL n_DeleteChannel(AMX* amx, cell* params)
{
	std::string channelId;
	if (!validHandle("channel", params[1], channelId)) return 0;
	submitSimple("channel:delete", [=](KookHttp& http) { return http.channelDelete(channelId); });
	return 1;
}

// Role management.  create fires the completion callback with the new
// roleId as first parameter (0 on failure); setters update the cache
// optimistically and the gateway event confirms.
cell AMX_NATIVE_CALL n_CreateGuildRole(AMX* amx, cell* params)
{
	// 1=guild 2=name 3=callback 4=format
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	const std::string name = readString(amx, params[2]);
	if (name.empty()) return 0;
	KookBot* bot = bridge()->bot();
	if (!bot) return 0;
	PendingCallback cb = captureCallback(amx, params, 3, 4);
	bot->submit("guild-role:create", [=](KookHttp& http) { return http.guildRoleCreate(guildId, name); },
		[cb, guildId](const KookHttp::Response& response) mutable
	{
		cell roleId = 0;
		if (response.success())
		{
			KookRole role = kookRoleFromJson(response.data);
			role.guildId = guildId;
			if (role.roleId)
			{
				bridge()->cache().roles[KookCache::roleKey(guildId, role.roleId)] = role;
				roleId = role.roleId;
			}
		}
		fireEntityCallback(cb, roleId);
	});
	return 1;
}

cell roleUpdateSimple(AMX* amx, cell* params, const char* field)
{
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	const int roleId = static_cast<int>(params[2]);
	if (!roleId) return 0;
	std::string name; int color = -1, hoist = -1, mentionable = -1, permissions = -1;
	const std::string f(field);
	if (f == "name") name = readString(amx, params[3]);
	else if (f == "color") color = static_cast<int>(params[3]);
	else if (f == "hoist") hoist = params[3] ? 1 : 0;
	else if (f == "mentionable") mentionable = params[3] ? 1 : 0;
	else if (f == "permissions") permissions = static_cast<int>(params[3]);
	submitSimple("guild-role:update", [=](KookHttp& http) { return http.guildRoleUpdate(guildId, roleId, name, color, hoist, mentionable, permissions); });
	// Optimistic cache update; the updated_role event confirms.
	const auto it = bridge()->cache().roles.find(KookCache::roleKey(guildId, roleId));
	if (it != bridge()->cache().roles.end())
	{
		if (!name.empty()) it->second.name = name;
		if (color >= 0) it->second.color = color;
		if (hoist >= 0) it->second.hoist = hoist != 0;
		if (mentionable >= 0) it->second.mentionable = mentionable != 0;
		if (permissions >= 0) it->second.permissions = permissions;
	}
	return 1;
}
cell AMX_NATIVE_CALL n_SetGuildRoleName(AMX* amx, cell* params) { return roleUpdateSimple(amx, params, "name"); }
cell AMX_NATIVE_CALL n_SetGuildRoleColor(AMX* amx, cell* params) { return roleUpdateSimple(amx, params, "color"); }
cell AMX_NATIVE_CALL n_SetGuildRoleHoist(AMX* amx, cell* params) { return roleUpdateSimple(amx, params, "hoist"); }
cell AMX_NATIVE_CALL n_SetGuildRoleMentionable(AMX* amx, cell* params) { return roleUpdateSimple(amx, params, "mentionable"); }
cell AMX_NATIVE_CALL n_SetGuildRolePermissions(AMX* amx, cell* params) { return roleUpdateSimple(amx, params, "permissions"); }

cell AMX_NATIVE_CALL n_DeleteGuildRole(AMX* amx, cell* params)
{
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	const int roleId = static_cast<int>(params[2]);
	if (!roleId) return 0;
	submitSimple("guild-role:delete", [=](KookHttp& http) { return http.guildRoleDelete(guildId, roleId); });
	return 1;
}

// Mention getters: data comes from the message event's extra fields.
const KookMessage* messageOf(cell handle)
{
	std::string id;
	if (!validHandle("message", handle, id)) return nullptr;
	const auto it = bridge()->cache().messages.find(id);
	return it == bridge()->cache().messages.end() ? nullptr : &it->second;
}
cell AMX_NATIVE_CALL n_IsMessageMentioningEveryone(AMX*, cell* params) { const KookMessage* m = messageOf(params[1]); return m && m->mentionAll ? 1 : 0; }
cell AMX_NATIVE_CALL n_IsMessageMentioningHere(AMX*, cell* params) { const KookMessage* m = messageOf(params[1]); return m && m->mentionHere ? 1 : 0; }
cell AMX_NATIVE_CALL n_GetMessageUserMentionCount(AMX*, cell* params) { const KookMessage* m = messageOf(params[1]); return m ? static_cast<cell>(m->mentions.size()) : 0; }
cell AMX_NATIVE_CALL n_GetMessageRoleMentionCount(AMX*, cell* params) { const KookMessage* m = messageOf(params[1]); return m ? static_cast<cell>(m->mentionRoles.size()) : 0; }
cell AMX_NATIVE_CALL n_GetMessageUserMention(AMX*, cell* params)
{
	const KookMessage* m = messageOf(params[1]);
	const int idx = static_cast<int>(params[2]);
	if (!m || idx < 0 || idx >= static_cast<int>(m->mentions.size())) return 0;
	return bridge()->handleFor("user", m->mentions[idx]);
}
cell AMX_NATIVE_CALL n_GetMessageRoleMention(AMX*, cell* params)
{
	const KookMessage* m = messageOf(params[1]);
	const int idx = static_cast<int>(params[2]);
	if (!m || idx < 0 || idx >= static_cast<int>(m->mentionRoles.size())) return 0;
	return m->mentionRoles[idx];
}

// Cache iteration: keys are sorted so indexes are stable within a session.
template <typename T>
std::vector<std::string> sortedKeys(const std::unordered_map<std::string, T>& map)
{
	std::vector<std::string> keys;
	keys.reserve(map.size());
	for (const auto& pair : map) keys.push_back(pair.first);
	std::sort(keys.begin(), keys.end());
	return keys;
}

// Channels filtered by guild, sorted by id.
std::vector<std::string> sortedChannelKeys(const std::string& guildId)
{
	std::vector<std::string> keys;
	for (const auto& pair : bridge()->cache().channels)
		if (pair.second.guildId == guildId) keys.push_back(pair.first);
	std::sort(keys.begin(), keys.end());
	return keys;
}

cell AMX_NATIVE_CALL n_GetGuildCount(AMX*, cell*) { return static_cast<cell>(bridge()->cache().guilds.size()); }
cell AMX_NATIVE_CALL n_GetGuild(AMX*, cell* params)
{
	const auto keys = sortedKeys(bridge()->cache().guilds);
	const int idx = static_cast<int>(params[1]);
	if (idx < 0 || idx >= static_cast<int>(keys.size())) return 0;
	return bridge()->handleFor("guild", keys[idx]);
}
cell AMX_NATIVE_CALL n_GetGuildChannelCount(AMX* amx, cell* params)
{
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	int count = 0;
	for (const auto& pair : bridge()->cache().channels)
		if (pair.second.guildId == guildId) ++count;
	return count;
}
cell AMX_NATIVE_CALL n_GetGuildChannel(AMX* amx, cell* params)
{
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	const auto keys = sortedChannelKeys(guildId);
	const int idx = static_cast<int>(params[2]);
	if (idx < 0 || idx >= static_cast<int>(keys.size())) return 0;
	return bridge()->handleFor("channel", keys[idx]);
}
cell AMX_NATIVE_CALL n_GetGuildRoleCount(AMX* amx, cell* params)
{
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	int count = 0;
	for (const auto& pair : bridge()->cache().roles)
		if (pair.second.guildId == guildId) ++count;
	return count;
}
cell AMX_NATIVE_CALL n_GetGuildRole(AMX* amx, cell* params)
{
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	// Roles sorted by roleId for stable iteration.
	std::vector<int> ids;
	for (const auto& pair : bridge()->cache().roles)
		if (pair.second.guildId == guildId) ids.push_back(pair.second.roleId);
	std::sort(ids.begin(), ids.end());
	const int idx = static_cast<int>(params[2]);
	if (idx < 0 || idx >= static_cast<int>(ids.size())) return 0;
	return ids[idx];
}

// Channel/guild/user ids are numeric strings.  Validating at the pawn
// boundary catches malformed input immediately instead of letting it
// surface as a REST failure much later.  Existence is still not checked:
// a well-formed id pointing nowhere still mints a handle.
bool isNumericId(const std::string& id)
{
	if (id.empty() || id.size() > 32) return false;
	for (const char c : id)
		if (c < '0' || c > '9') return false;
	return true;
}

cell findById(const std::string& kind, AMX* amx, cell* params)
{
	const std::string id = readString(amx, params[1]);
	return isNumericId(id) ? bridge()->handleFor(kind, id) : 0;
}

cell AMX_NATIVE_CALL n_FindChannelByID(AMX* amx, cell* params) { return findById("channel", amx, params); }
cell AMX_NATIVE_CALL n_FindGuildByID(AMX* amx, cell* params) { return findById("guild", amx, params); }
cell AMX_NATIVE_CALL n_FindUserByID(AMX* amx, cell* params) { return findById("user", amx, params); }

cell AMX_NATIVE_CALL n_FindChannelByName(AMX* amx, cell* params)
{
	const std::string name = readString(amx, params[1]);
	for (const auto& pair : bridge()->cache().channels)
		if (pair.second.name == name) return bridge()->handleFor("channel", pair.first);
	return 0;
}

cell AMX_NATIVE_CALL n_FindGuildByName(AMX* amx, cell* params)
{
	const std::string name = readString(amx, params[1]);
	for (const auto& pair : bridge()->cache().guilds)
		if (pair.second.name == name) return bridge()->handleFor("guild", pair.first);
	return 0;
}

// Messages.  type 9 (KMarkdown) is the default: it is the only editable text
// format.  Plain type 1 is available through KBR_SendChannelPlainText.
// Signature: (channel, text, const callback[] = "", const format[] = "", ...)
void sendChannelMessage(AMX* amx, cell* params, int type)
{
	std::string channelId;
	if (!validHandle("channel", params[1], channelId)) return;
	const std::string content = readString(amx, params[2]);
	if (content.empty()) return;
	PendingCallback cb = captureCallback(amx, params, 3, 4);
	submitMessageCreate("message:create", std::move(cb),
		[=](KookHttp& http) { return http.messageCreate(channelId, content, type); },
		channelId, content, type, false);
}

cell AMX_NATIVE_CALL n_SendChannelMessage(AMX* amx, cell* params) { sendChannelMessage(amx, params, 9); return 1; }
cell AMX_NATIVE_CALL n_SendChannelPlainText(AMX* amx, cell* params) { sendChannelMessage(amx, params, 1); return 1; }

cell AMX_NATIVE_CALL n_SendChannelCard(AMX* amx, cell* params)
{
	std::string channelId;
	if (!validHandle("channel", params[1], channelId)) return 0;
	const std::string card = readString(amx, params[2], 16384);
	if (card.empty()) return 0;
	PendingCallback cb = captureCallback(amx, params, 3, 4);
	submitMessageCreate("message:create-card", std::move(cb),
		[=](KookHttp& http) { return http.messageCreate(channelId, card, 10); },
		channelId, card, 10, false);
	return 1;
}

cell AMX_NATIVE_CALL n_SendDirectMessage(AMX* amx, cell* params)
{
	std::string userId;
	if (!validHandle("user", params[1], userId)) return 0;
	const std::string content = readString(amx, params[2]);
	if (content.empty()) return 0;
	PendingCallback cb = captureCallback(amx, params, 3, 4);
	submitMessageCreate("direct-message:create", std::move(cb),
		[=](KookHttp& http) { return http.directMessageCreate(userId, content, 9); },
		userId, content, 9, true);
	return 1;
}

// KOOK splits messages into two families with separate endpoints:
// channel messages (/message/*) and direct messages (/direct-message/*).
// The cache knows which family a message belongs to; uncached messages
// fall back to channel endpoints, which is the common case.
bool isDirectMessage(const std::string& messageId)
{
	const auto it = bridge()->cache().messages.find(messageId);
	return it != bridge()->cache().messages.end() && it->second.direct;
}

// Resolves the DM recipient when replying to a direct message: normally the
// author, but when the bot replies to its own message the target is the
// conversation counterpart - which submitMessageCreate stored in channelId
// for messages sent through this plugin.
std::string directReplyTarget(const KookMessage& message)
{
	std::string botId;
	if (KookBot* bot = bridge()->bot()) botId = jsonIdString(bot->botUser(), "id");
	if (!message.authorId.empty() && message.authorId != botId) return message.authorId;
	return message.channelId;
}

cell AMX_NATIVE_CALL n_ReplyMessage(AMX* amx, cell* params)
{
	std::string messageId;
	if (!validHandle("message", params[1], messageId)) return 0;
	const std::string content = readString(amx, params[2]);
	if (content.empty()) return 0;
	const auto it = bridge()->cache().messages.find(messageId);
	if (it == bridge()->cache().messages.end()) return 0;
	const std::string channelId = it->second.channelId;
	const bool direct = it->second.direct;
	const std::string targetUser = direct ? directReplyTarget(it->second) : std::string();
	if (direct && targetUser.empty()) return 0;
	PendingCallback cb = captureCallback(amx, params, 3, 4);
	submitMessageCreate(direct ? "direct-message:reply" : "message:reply", std::move(cb),
		[=](KookHttp& http) {
			return direct
				? http.directMessageCreate(targetUser, content, 9, messageId)
				: http.messageCreate(channelId, content, 9, messageId);
		},
		channelId, content, 9, direct);
	return 1;
}

cell AMX_NATIVE_CALL n_EditMessage(AMX* amx, cell* params)
{
	std::string messageId;
	if (!validHandle("message", params[1], messageId)) return 0;
	const std::string content = readString(amx, params[2]);
	if (content.empty()) return 0;
	const bool direct = isDirectMessage(messageId);
	submitSimple(direct ? "direct-message:update" : "message:update", [=](KookHttp& http) {
		return direct ? http.directMessageUpdate(messageId, content) : http.messageUpdate(messageId, content);
	});
	return 1;
}

cell AMX_NATIVE_CALL n_DeleteMessage(AMX* amx, cell* params)
{
	std::string messageId;
	if (!validHandle("message", params[1], messageId)) return 0;
	const bool direct = isDirectMessage(messageId);
	submitSimple(direct ? "direct-message:delete" : "message:delete", [=](KookHttp& http) {
		return direct ? http.directMessageDelete(messageId) : http.messageDelete(messageId);
	});
	return 1;
}

cell reaction(AMX* amx, cell* params, bool add)
{
	std::string messageId;
	if (!validHandle("message", params[1], messageId)) return 0;
	const std::string emoji = readString(amx, params[2]);
	if (emoji.empty()) return 0;
	const bool direct = isDirectMessage(messageId);
	submitSimple(add ? "reaction:add" : "reaction:delete", [=](KookHttp& http)
	{
		if (direct)
			return add ? http.directMessageAddReaction(messageId, emoji) : http.directMessageDeleteReaction(messageId, emoji);
		return add ? http.messageAddReaction(messageId, emoji) : http.messageDeleteReaction(messageId, emoji);
	});
	return 1;
}

cell AMX_NATIVE_CALL n_AddReaction(AMX* amx, cell* params) { return reaction(amx, params, true); }
cell AMX_NATIVE_CALL n_DeleteReaction(AMX* amx, cell* params) { return reaction(amx, params, false); }

// Pin is channel-only and needs the channel id as target_id, which only the
// cached message carries - hence the hard cache dependency here.
cell pinMessage(AMX*, cell* params, bool pin)
{
	std::string messageId;
	if (!validHandle("message", params[1], messageId)) return 0;
	const auto it = bridge()->cache().messages.find(messageId);
	if (it == bridge()->cache().messages.end() || it->second.direct || it->second.channelId.empty()) return 0;
	const std::string channelId = it->second.channelId;
	submitSimple(pin ? "message:pin" : "message:unpin", [=](KookHttp& http) {
		return pin ? http.messagePin(messageId, channelId) : http.messageUnpin(messageId, channelId);
	});
	return 1;
}

cell AMX_NATIVE_CALL n_PinMessage(AMX* amx, cell* params) { return pinMessage(amx, params, true); }
cell AMX_NATIVE_CALL n_UnpinMessage(AMX* amx, cell* params) { return pinMessage(amx, params, false); }

// Image upload natives (KBR_UploadAsset / KBR_SendChannelImage /
// KBR_SendDirectImage) live in kook-image.cpp; the registration table below
// references them through kook-image.hpp.

// ---------------------------------------------------------------------------
// On-demand list queries.  REST lists can't be read synchronously, so the
// fetch natives pull the whole result into a cache snapshot and fire the
// completion callback with the entry count; the script then reads entries
// through the sync iteration natives.  Snapshots replace atomically: a
// failed fetch leaves the previous one untouched.
// ---------------------------------------------------------------------------

void fetchBlacklistPage(const std::string& guildId, int page,
	std::shared_ptr<std::vector<KookBlacklistEntry>> entries, PendingCallback cb)
{
	KookBot* bot = bridge()->bot();
	if (!bot) return;
	bot->submit("blacklist:list", [guildId, page](KookHttp& http) { return http.blacklistList(guildId, page); },
		[guildId, page, entries, cb](const KookHttp::Response& response)
	{
		if (!response.success())
		{
			bridge()->dispatchActionFail("blacklist:list", response.httpStatus, response.code, response.message);
			fireEntityCallback(cb, 0);
			return;
		}
		if (const auto items = response.data.find("items"); items != response.data.end() && items->is_array())
		{
			for (const auto& item : *items)
			{
				KookBlacklistEntry entry;
				entry.userId = jsonIdString(item, "user_id");
				entry.remark = jsonString(item, "remark");
				entry.createdTime = static_cast<uint64_t>(jsonInt(item, "created_time"));
				if (entry.userId.empty()) continue;
				entries->push_back(entry);
				// Items carry full user objects - free enrichment for the
				// entity cache, same as the member hydration path.
				if (const auto user = item.find("user"); user != item.end() && user->is_object())
				{
					KookUser u = kookUserFromJson(*user);
					if (!u.id.empty()) bridge()->cache().users[u.id] = u;
				}
			}
		}
		int pageTotal = page;
		if (const auto meta = response.data.find("meta"); meta != response.data.end() && meta->is_object())
			pageTotal = jsonInt(*meta, "page_total", page);
		if (page < pageTotal)
		{
			fetchBlacklistPage(guildId, page + 1, entries, cb);
			return;
		}
		bridge()->cache().blacklistSnapshots[guildId] = *entries;
		fireEntityCallback(cb, static_cast<cell>(entries->size()));
	});
}

cell AMX_NATIVE_CALL n_FetchBlacklist(AMX* amx, cell* params)
{
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	PendingCallback cb = captureCallback(amx, params, 2, 3);
	if (!bridge()->bot()) return 0;
	fetchBlacklistPage(guildId, 1, std::make_shared<std::vector<KookBlacklistEntry>>(), std::move(cb));
	return 1;
}

const std::vector<KookBlacklistEntry>* blacklistOf(cell guildHandle)
{
	std::string guildId;
	if (!validHandle("guild", guildHandle, guildId)) return nullptr;
	const auto it = bridge()->cache().blacklistSnapshots.find(guildId);
	return it == bridge()->cache().blacklistSnapshots.end() ? nullptr : &it->second;
}

cell AMX_NATIVE_CALL n_GetBlacklistCount(AMX*, cell* params)
{
	const auto* entries = blacklistOf(params[1]);
	return entries ? static_cast<cell>(entries->size()) : 0;
}

cell AMX_NATIVE_CALL n_GetBlacklistUser(AMX*, cell* params)
{
	const auto* entries = blacklistOf(params[1]);
	const cell index = params[2];
	if (!entries || index < 0 || index >= static_cast<cell>(entries->size())) return 0;
	return bridge()->handleFor("user", (*entries)[index].userId);
}

cell AMX_NATIVE_CALL n_GetBlacklistRemark(AMX* amx, cell* params)
{
	const auto* entries = blacklistOf(params[1]);
	const cell index = params[2];
	if (!entries || index < 0 || index >= static_cast<cell>(entries->size())) return 0;
	writeString(amx, params[3], (*entries)[index].remark, params[4]);
	return 1;
}

cell AMX_NATIVE_CALL n_GetBlacklistTime(AMX*, cell* params)
{
	const auto* entries = blacklistOf(params[1]);
	const cell index = params[2];
	if (!entries || index < 0 || index >= static_cast<cell>(entries->size())) return 0;
	// Millisecond timestamps overflow pawn's 32-bit cells; seconds stay
	// valid until 2106 and match the precision scripts actually need.
	return static_cast<cell>((*entries)[index].createdTime / 1000);
}

cell AMX_NATIVE_CALL n_FetchMuteList(AMX* amx, cell* params)
{
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	PendingCallback cb = captureCallback(amx, params, 2, 3);
	KookBot* bot = bridge()->bot();
	if (!bot) return 0;
	bot->submit("guild-mute:list", [guildId](KookHttp& http) { return http.guildMuteList(guildId); },
		[cb, guildId](const KookHttp::Response& response)
	{
		if (!response.success())
		{
			bridge()->dispatchActionFail("guild-mute:list", response.httpStatus, response.code, response.message);
			fireEntityCallback(cb, 0);
			return;
		}
		KookCache::MuteSnapshot snapshot;
		auto collect = [&response](const char* key, std::vector<std::string>& out)
		{
			const auto group = response.data.find(key);
			if (group == response.data.end() || !group->is_object()) return;
			const auto ids = group->find("user_ids");
			if (ids == group->end() || !ids->is_array()) return;
			for (const auto& id : *ids)
			{
				if (id.is_string()) out.push_back(id.get<std::string>());
				else if (id.is_number()) out.push_back(std::to_string(id.get<long long>()));
			}
		};
		collect("mic", snapshot.micUsers);
		collect("headset", snapshot.headsetUsers);
		const cell total = static_cast<cell>(snapshot.micUsers.size() + snapshot.headsetUsers.size());
		bridge()->cache().muteSnapshots[guildId] = std::move(snapshot);
		fireEntityCallback(cb, total);
	});
	return 1;
}

const std::vector<std::string>* muteListOf(cell guildHandle, cell type)
{
	std::string guildId;
	if (!validHandle("guild", guildHandle, guildId)) return nullptr;
	const auto it = bridge()->cache().muteSnapshots.find(guildId);
	if (it == bridge()->cache().muteSnapshots.end()) return nullptr;
	if (type == 1) return &it->second.micUsers;
	if (type == 2) return &it->second.headsetUsers;
	return nullptr;
}

cell AMX_NATIVE_CALL n_GetMutedUserCount(AMX*, cell* params)
{
	const auto* list = muteListOf(params[1], params[2]);
	return list ? static_cast<cell>(list->size()) : 0;
}

cell AMX_NATIVE_CALL n_GetMutedUser(AMX*, cell* params)
{
	const auto* list = muteListOf(params[1], params[2]);
	const cell index = params[3];
	if (!list || index < 0 || index >= static_cast<cell>(list->size())) return 0;
	return bridge()->handleFor("user", (*list)[index]);
}

cell AMX_NATIVE_CALL n_GetMessageContent(AMX* amx, cell* params) { return stringField(amx, params, bridge()->cache().messages, "message", &KookMessage::content); }
cell AMX_NATIVE_CALL n_GetMessageType(AMX*, cell* params) { return valueField(params, bridge()->cache().messages, "message", &KookMessage::type); }
cell AMX_NATIVE_CALL n_GetChannelName(AMX* amx, cell* params) { return stringField(amx, params, bridge()->cache().channels, "channel", &KookChannel::name); }
cell AMX_NATIVE_CALL n_GetChannelType(AMX*, cell* params) { return valueField(params, bridge()->cache().channels, "channel", &KookChannel::type); }
cell AMX_NATIVE_CALL n_GetGuildName(AMX* amx, cell* params) { return stringField(amx, params, bridge()->cache().guilds, "guild", &KookGuild::name); }

cell AMX_NATIVE_CALL n_GetMessageAuthorID(AMX*, cell* params)
{
	std::string id;
	const auto* m = cacheFind(bridge()->cache().messages, "message", params[1], id);
	if (!m || m->authorId.empty()) return 0;
	return bridge()->handleFor("user", m->authorId);
}

cell AMX_NATIVE_CALL n_GetMessageChannelID(AMX*, cell* params)
{
	std::string id;
	const auto* m = cacheFind(bridge()->cache().messages, "message", params[1], id);
	if (!m || m->direct || m->channelId.empty()) return 0;
	return bridge()->handleFor("channel", m->channelId);
}

cell AMX_NATIVE_CALL n_GetUserName(AMX* amx, cell* params)
{
	std::string id;
	const auto* u = cacheFind(bridge()->cache().users, "user", params[1], id);
	if (!u) return 0;
	writeString(amx, params[2], u->username.empty() ? u->nickname : u->username, params[3]);
	return 1;
}

// Moderation.
cell AMX_NATIVE_CALL n_KickGuildMember(AMX* amx, cell* params)
{
	std::string guildId, userId;
	if (!validHandle("guild", params[1], guildId) || !validHandle("user", params[2], userId)) return 0;
	submitSimple("guild:kickout", [=](KookHttp& http) { return http.guildKickout(guildId, userId); });
	return 1;
}

cell AMX_NATIVE_CALL n_BanGuildMember(AMX* amx, cell* params)
{
	std::string guildId, userId;
	if (!validHandle("guild", params[1], guildId) || !validHandle("user", params[2], userId)) return 0;
	const std::string reason = readString(amx, params[3]);
	const int days = static_cast<int>(params[4]);
	submitSimple("blacklist:create", [=](KookHttp& http) { return http.blacklistCreate(guildId, userId, reason, days); });
	return 1;
}

cell AMX_NATIVE_CALL n_UnbanGuildMember(AMX* amx, cell* params)
{
	std::string guildId, userId;
	if (!validHandle("guild", params[1], guildId) || !validHandle("user", params[2], userId)) return 0;
	submitSimple("blacklist:delete", [=](KookHttp& http) { return http.blacklistDelete(guildId, userId); });
	return 1;
}

cell AMX_NATIVE_CALL n_SetGuildMemberNickname(AMX* amx, cell* params)
{
	std::string guildId, userId;
	if (!validHandle("guild", params[1], guildId) || !validHandle("user", params[2], userId)) return 0;
	const std::string nickname = readString(amx, params[3]);
	submitSimple("guild:nickname", [=](KookHttp& http) { return http.guildNickname(guildId, userId, nickname); });
	return 1;
}

cell memberRole(AMX* amx, cell* params, bool grant)
{
	std::string guildId, userId;
	if (!validHandle("guild", params[1], guildId) || !validHandle("user", params[2], userId)) return 0;
	const int roleId = static_cast<int>(params[3]);
	submitSimple(grant ? "role:grant" : "role:revoke", [=](KookHttp& http)
	{ return grant ? http.guildRoleGrant(guildId, userId, roleId) : http.guildRoleRevoke(guildId, userId, roleId); });
	return 1;
}

cell AMX_NATIVE_CALL n_GrantGuildMemberRole(AMX* amx, cell* params) { return memberRole(amx, params, true); }
cell AMX_NATIVE_CALL n_RevokeGuildMemberRole(AMX* amx, cell* params) { return memberRole(amx, params, false); }

// Guild member iteration.  The index is filled by user-list hydration and
// maintained by member join/leave events.
cell AMX_NATIVE_CALL n_GetGuildMemberCount(AMX*, cell* params)
{
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	const auto it = bridge()->cache().guildMembers.find(guildId);
	return it == bridge()->cache().guildMembers.end() ? 0 : static_cast<cell>(it->second.size());
}

cell AMX_NATIVE_CALL n_GetGuildMember(AMX*, cell* params)
{
	std::string guildId;
	if (!validHandle("guild", params[1], guildId)) return 0;
	const auto it = bridge()->cache().guildMembers.find(guildId);
	if (it == bridge()->cache().guildMembers.end()) return 0;
	const int idx = static_cast<int>(params[2]);
	if (idx < 0 || idx >= static_cast<int>(it->second.size())) return 0;
	return bridge()->handleFor("user", it->second[idx]);
}

// Docs (guild.md): mute is voice-only, type 1 = mic mute, 2 = headphone mute.
cell muteMember(AMX* amx, cell* params, bool mute)
{
	std::string guildId, userId;
	if (!validHandle("guild", params[1], guildId) || !validHandle("user", params[2], userId)) return 0;
	const int type = static_cast<int>(params[3]);
	if (type != 1 && type != 2) return 0;
	submitSimple(mute ? "mute:create" : "mute:delete", [=](KookHttp& http)
	{ return mute ? http.guildMuteCreate(guildId, userId, type) : http.guildMuteDelete(guildId, userId, type); });
	return 1;
}

cell AMX_NATIVE_CALL n_MuteGuildMember(AMX* amx, cell* params) { return muteMember(amx, params, true); }
cell AMX_NATIVE_CALL n_UnmuteGuildMember(AMX* amx, cell* params) { return muteMember(amx, params, false); }

// Docs (channel.md): voice moderation.  move-user requires the user to be
// connected to some voice channel already; the endpoint accepts a user id
// array but the Pawn API moves one user per call.
cell AMX_NATIVE_CALL n_MoveUserToVoiceChannel(AMX*, cell* params)
{
	std::string channelId, userId;
	if (!validHandle("channel", params[1], channelId) || !validHandle("user", params[2], userId)) return 0;
	submitSimple("channel:move-user", [=](KookHttp& http) { return http.channelMoveUser(channelId, userId); });
	return 1;
}

cell AMX_NATIVE_CALL n_KickUserFromVoiceChannel(AMX*, cell* params)
{
	std::string channelId, userId;
	if (!validHandle("channel", params[1], channelId) || !validHandle("user", params[2], userId)) return 0;
	submitSimple("channel:kickout", [=](KookHttp& http) { return http.channelKickout(channelId, userId); });
	return 1;
}

// Docs (game.md): activity needs a game id.  Creation returns the id, so
// there is no reason to ever lose it: the list endpoint proved unreliable
// for lookup (name-colliding entries can be invisible in every list
// variant), therefore ids persist to kook-games.json in the server root.
// The file is the primary source of truth; list scans only cover games
// created outside this plugin (developer console, other tooling).
KOOKJson& gameStore()
{
	static KOOKJson doc = []
	{
		KOOKJson loaded = KOOKJson::object();
		std::ifstream file("kook-games.json");
		if (file)
		{
			try { file >> loaded; }
			catch (...) { loaded = KOOKJson::object(); } // corrupt file: start fresh, rewritten on next create
		}
		if (!loaded.is_object()) loaded = KOOKJson::object();
		return loaded;
	}();
	return doc;
}

int gameIdFor(const std::string& name)
{
	const auto it = gameStore().find(name);
	return it != gameStore().end() && it->is_number() ? it->get<int>() : 0;
}

void gameStorePut(const std::string& name, int gameId)
{
	gameStore()[name] = gameId;
	std::ofstream file("kook-games.json", std::ios::trunc);
	if (file) file << gameStore().dump(2);
}

// KOOK's duplicate check appears case-insensitive while the database keeps
// original casing, so a visible entry can hide behind case differences.
// ASCII-only folding: UTF-8 multibyte compares unchanged, which is exact
// for the Chinese characters typical in these names.
bool gameNameEqual(const std::string& a, const std::string& b)
{
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i)
	{
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
			return false;
	}
	return true;
}

// Names whose creation was rejected for good (already taken in KOOK's shared
// namespace by an entry invisible to the list, daily quota spent, ...).
// Retrying inside the session only re-runs the same failing lookup+create
// loop and spams OnActionFail, so the name is skipped until restart.
// Transient network failures never land here - they stay retryable.
std::unordered_set<std::string>& gameFailCache()
{
	static std::unordered_set<std::string> set;
	return set;
}

void submitGameActivity(int gameId)
{
	submitSimple("game:activity", [gameId](KookHttp& http) { return http.gameActivity(gameId); });
}

// Post-collision recovery scan: create failed because the name exists
// somewhere in KOOK's shared namespace, so the id is out there - if the
// entry is visible in the list at all, find it and simply use it instead
// of reporting failure.  The scan walks every page case-insensitively;
// only when it comes up empty is the original create error surfaced and
// the name negative-cached for the session.
void submitGameScan(const std::string& name, int page, const KookHttp::Response& createError)
{
	KookBot* bot = bridge()->bot();
	if (!bot) return;
	bot->submit("game:list", [page](KookHttp& http) { return http.gameList(page); },
		[name, page, createError](const KookHttp::Response& response)
	{
		if (!response.success())
		{
			// Inconclusive recovery: report the original create failure but
			// stay retryable - a network hiccup proves nothing about the name.
			bridge()->dispatchActionFail("game:create", createError.httpStatus, createError.code, createError.message);
			return;
		}
		const auto items = response.data.find("items");
		if (items != response.data.end() && items->is_array())
		{
			for (const auto& game : *items)
			{
				if (!gameNameEqual(jsonString(game, "name"), name)) continue;
				const int gameId = jsonInt(game, "id");
				if (gameId > 0)
				{
					gameStorePut(name, gameId);
					submitGameActivity(gameId);
					return;
				}
			}
		}
		// 10 pages x 50 entries bounds the scan; the visible database
		// proved to fit well within that.
		int pageTotal = 0;
		const auto meta = response.data.find("meta");
		if (meta != response.data.end()) pageTotal = jsonInt(*meta, "page_total");
		if (page < pageTotal && page < 10)
		{
			submitGameScan(name, page + 1, createError);
			return;
		}
		// Exhausted: the colliding entry is invisible to this bot, the name
		// is simply unusable.  Report once, skip until restart.
		gameFailCache().insert(name);
		bridge()->dispatchActionFail("game:create", createError.httpStatus, createError.code, createError.message);
	});
}

void submitGameCreate(const std::string& name)
{
	KookBot* bot = bridge()->bot();
	if (!bot) return;
	bot->submit("game:create", [name](KookHttp& http) { return http.gameCreate(name); },
		[name](const KookHttp::Response& response)
	{
		if (!response.success())
		{
			if (response.networkError || response.httpStatus >= 500)
			{
				// Transient: no recovery scan, no negative cache - the next
				// call simply tries again.
				bridge()->dispatchActionFail("game:create", response.httpStatus, response.code, response.message);
				return;
			}
			// Business rejection (almost always "name taken"): the id exists
			// out there, so try to adopt the existing entry before giving up.
			submitGameScan(name, 1, response);
			return;
		}
		const int gameId = jsonInt(response.data, "id");
		if (gameId <= 0) return;
		gameStorePut(name, gameId);
		submitGameActivity(gameId);
	});
}

cell AMX_NATIVE_CALL n_SetBotGameStatus(AMX* amx, cell* params)
{
	const std::string name = readString(amx, params[1]);
	if (name.empty()) return 0;
	KookBot* bot = bridge()->bot();
	if (!bot) return 0;
	const int cachedId = gameIdFor(name);
	if (cachedId > 0)
	{
		submitGameActivity(cachedId);
		return 1;
	}
	// Already rejected this session - the first failure was reported through
	// OnActionFail, repeating the loop would only spam.
	if (gameFailCache().count(name)) return 1;
	// Create-first: fresh names succeed in one request, and a collision is
	// not a failure but a lookup - the recovery scan adopts the existing id.
	submitGameCreate(name);
	return 1;
}

cell AMX_NATIVE_CALL n_ClearBotGameStatus(AMX*, cell*)
{
	submitSimple("game:delete-activity", [](KookHttp& http) { return http.gameDeleteActivity(1); });
	return 1;
}

cell AMX_NATIVE_CALL n_SetBotMusicStatus(AMX* amx, cell* params)
{
	const std::string singer = readString(amx, params[1]);
	const std::string musicName = readString(amx, params[2]);
	if (singer.empty() || musicName.empty()) return 0;
	std::string software = readString(amx, params[3]);
	if (software.empty()) software = "cloudmusic";
	if (software != "cloudmusic" && software != "qqmusic" && software != "kugou") return 0;
	submitSimple("game:activity-music", [software, singer, musicName](KookHttp& http) {
		return http.gameMusicActivity(software, singer, musicName);
	});
	return 1;
}

cell AMX_NATIVE_CALL n_ClearBotMusicStatus(AMX*, cell*)
{
	submitSimple("game:delete-activity-music", [](KookHttp& http) { return http.gameDeleteActivity(2); });
	return 1;
}

cell AMX_NATIVE_CALL n_SetDebugMode(AMX*, cell* params)
{
	KOOKLogSetDebug(params[1] != 0);
	KOOKLogMessage(nullptr, std::string("[KOOKBridge] debug mode ") + (params[1] != 0 ? "enabled" : "disabled"));
	return 1;
}

cell AMX_NATIVE_CALL n_IsDebugMode(AMX*, cell*)
{
	return KOOKLogDebugEnabled() ? 1 : 0;
}

// Card builders live as objects behind integer handles.
std::unordered_map<cell, std::unique_ptr<KookCardBuilder>>& cardBuilders()
{
	static std::unordered_map<cell, std::unique_ptr<KookCardBuilder>> map;
	return map;
}
cell nextBuilderHandle()
{
	static cell next = 1;
	return next++;
}

KookCardBuilder* builderAt(cell handle)
{
	const auto it = cardBuilders().find(handle);
	return it == cardBuilders().end() ? nullptr : it->second.get();
}

cell AMX_NATIVE_CALL n_CreateCardBuilder(AMX*, cell*)
{
	const cell handle = nextBuilderHandle();
	cardBuilders()[handle] = std::make_unique<KookCardBuilder>();
	return handle;
}

cell AMX_NATIVE_CALL n_DestroyCardBuilder(AMX*, cell* params)
{
	cardBuilders().erase(params[1]);
	return 1;
}

cell AMX_NATIVE_CALL n_CardSetTheme(AMX* amx, cell* params)
{
	if (KookCardBuilder* b = builderAt(params[1])) b->setTheme(readString(amx, params[2]));
	return 1;
}

cell AMX_NATIVE_CALL n_CardSetSize(AMX* amx, cell* params)
{
	if (KookCardBuilder* b = builderAt(params[1])) b->setSize(readString(amx, params[2]));
	return 1;
}

cell AMX_NATIVE_CALL n_CardSetColor(AMX* amx, cell* params)
{
	if (KookCardBuilder* b = builderAt(params[1])) b->setColor(readString(amx, params[2]));
	return 1;
}

cell AMX_NATIVE_CALL n_CardAddHeader(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	return b && b->addHeader(readString(amx, params[2])) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddText(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	return b && b->addText(readString(amx, params[2], 5000), params[3] != 0) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddImage(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	return b && b->addImage(readString(amx, params[2])) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddButton(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	if (!b) return 0;
	return b->addButton(readString(amx, params[2]), readString(amx, params[3]), readString(amx, params[4]), params[5] != 0) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddTextButton(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	if (!b) return 0;
	return b->addTextButton(readString(amx, params[2], 5000), params[3] != 0,
		readString(amx, params[4]), readString(amx, params[5]), readString(amx, params[6]), params[7] != 0) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddTextImage(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	if (!b) return 0;
	return b->addTextImage(readString(amx, params[2], 5000), params[3] != 0,
		readString(amx, params[4]), params[5] != 0, params[6] != 0) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddDivider(AMX*, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	return b && b->addDivider() ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddContextText(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	return b && b->addContextText(readString(amx, params[2], 5000), params[3] != 0) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddContextImage(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	return b && b->addContextImage(readString(amx, params[2]), params[3] != 0) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddImageGroupImage(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	return b && b->addImageGroupImage(readString(amx, params[2])) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddCountdown(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	if (!b) return 0;
	// Pawn passes unix timestamps in seconds; KOOK wants milliseconds.
	const long long endMs = static_cast<long long>(params[2]) * 1000;
	const long long startMs = static_cast<long long>(params[4]) * 1000;
	return b->addCountdown(endMs, readString(amx, params[3]), startMs) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddInvite(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	return b && b->addInvite(readString(amx, params[2])) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardBeginFields(AMX*, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	return b && b->beginFields(static_cast<int>(params[2])) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardAddField(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	return b && b->addField(readString(amx, params[2], 5000), params[3] != 0) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardFieldsAttachButton(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	if (!b) return 0;
	return b->attachFieldsButton(readString(amx, params[2]), readString(amx, params[3]), readString(amx, params[4]), params[5] != 0) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardFieldsAttachImage(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	if (!b) return 0;
	return b->attachFieldsImage(readString(amx, params[2]), params[3] != 0, params[4] != 0) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_CardBuild(AMX* amx, cell* params)
{
	KookCardBuilder* b = builderAt(params[1]);
	if (!b) return 0;
	writeString(amx, params[2], b->build(), params[3]);
	return 1;
}

cell AMX_NATIVE_CALL n_SendChannelCardBuilder(AMX* amx, cell* params)
{
	std::string channelId;
	if (!validHandle("channel", params[1], channelId)) return 0;
	KookCardBuilder* b = builderAt(params[2]);
	if (!b) return 0;
	const std::string card = b->build();
	if (card.empty()) return 0;
	PendingCallback cb = captureCallback(amx, params, 3, 4);
	submitMessageCreate("message:create-card", std::move(cb),
		[=](KookHttp& http) { return http.messageCreate(channelId, card, 10); },
		channelId, card, 10, false);
	// Consume-on-success: the builder is single-use once sent, matching how
	// scripts actually use it.  Broadcast reuse stays possible through
	// KBR_CardBuild + KBR_SendChannelCard with the serialized JSON.
	cardBuilders().erase(params[2]);
	return 1;
}

const AMX_NATIVE_INFO NATIVES[] = {
	{ "KBR_ConnectBot", guarded<n_ConnectBot> },
	{ "KBR_DisconnectBot", guarded<n_DisconnectBot> },
	{ "KBR_IsConnected", guarded<n_IsConnected> },
	{ "KBR_IsReady", guarded<n_IsReady> },
	{ "KBR_FindChannelByID", guarded<n_FindChannelByID> },
	{ "KBR_FindChannelByName", guarded<n_FindChannelByName> },
	{ "KBR_FindGuildByID", guarded<n_FindGuildByID> },
	{ "KBR_FindGuildByName", guarded<n_FindGuildByName> },
	{ "KBR_FindUserByID", guarded<n_FindUserByID> },
	{ "KBR_SendChannelMessage", guarded<n_SendChannelMessage> },
	{ "KBR_SendChannelPlainText", guarded<n_SendChannelPlainText> },
	{ "KBR_SendChannelCard", guarded<n_SendChannelCard> },
	{ "KBR_SendDirectMessage", guarded<n_SendDirectMessage> },
	{ "KBR_ReplyMessage", guarded<n_ReplyMessage> },
	{ "KBR_EditMessage", guarded<n_EditMessage> },
	{ "KBR_DeleteMessage", guarded<n_DeleteMessage> },
	{ "KBR_AddReaction", guarded<n_AddReaction> },
	{ "KBR_DeleteReaction", guarded<n_DeleteReaction> },
	{ "KBR_PinMessage", guarded<n_PinMessage> },
	{ "KBR_UnpinMessage", guarded<n_UnpinMessage> },
	{ "KBR_UploadAsset", guarded<n_UploadAsset> },
	{ "KBR_SendChannelImage", guarded<n_SendChannelImage> },
	{ "KBR_SendDirectImage", guarded<n_SendDirectImage> },
	{ "KBR_FetchBlacklist", guarded<n_FetchBlacklist> },
	{ "KBR_GetBlacklistCount", guarded<n_GetBlacklistCount> },
	{ "KBR_GetBlacklistUser", guarded<n_GetBlacklistUser> },
	{ "KBR_GetBlacklistRemark", guarded<n_GetBlacklistRemark> },
	{ "KBR_GetBlacklistTime", guarded<n_GetBlacklistTime> },
	{ "KBR_FetchMuteList", guarded<n_FetchMuteList> },
	{ "KBR_GetMutedUserCount", guarded<n_GetMutedUserCount> },
	{ "KBR_GetMutedUser", guarded<n_GetMutedUser> },
	{ "KBR_GetMessageContent", guarded<n_GetMessageContent> },
	{ "KBR_GetMessageAuthorID", guarded<n_GetMessageAuthorID> },
	{ "KBR_GetMessageChannelID", guarded<n_GetMessageChannelID> },
	{ "KBR_GetChannelName", guarded<n_GetChannelName> },
	{ "KBR_GetChannelType", guarded<n_GetChannelType> },
	{ "KBR_GetMessageType", guarded<n_GetMessageType> },
	{ "KBR_GetUserID", guarded<n_GetUserID> },
	{ "KBR_GetChannelID", guarded<n_GetChannelID> },
	{ "KBR_GetGuildID", guarded<n_GetGuildID> },
	{ "KBR_GetMessageID", guarded<n_GetMessageID> },
	{ "KBR_GetBotUser", guarded<n_GetBotUser> },
	{ "KBR_GetUserAvatar", guarded<n_GetUserAvatar> },
	{ "KBR_GetUserNickname", guarded<n_GetUserNickname> },
	{ "KBR_GetUserIdentifyNum", guarded<n_GetUserIdentifyNum> },
	{ "KBR_IsUserBot", guarded<n_IsUserBot> },
	{ "KBR_IsUserOnline", guarded<n_IsUserOnline> },
	{ "KBR_GetChannelTopic", guarded<n_GetChannelTopic> },
	{ "KBR_GetChannelParent", guarded<n_GetChannelParent> },
	{ "KBR_GetUserVoiceChannel", guarded<n_GetUserVoiceChannel> },
	{ "KBR_IsMessageDirect", guarded<n_IsMessageDirect> },
	{ "KBR_GetMessageQuotedID", guarded<n_GetMessageQuotedID> },
	{ "KBR_GetGuildMemberCount", guarded<n_GetGuildMemberCount> },
	{ "KBR_GetGuildMember", guarded<n_GetGuildMember> },
	{ "KBR_MuteGuildMember", guarded<n_MuteGuildMember> },
	{ "KBR_UnmuteGuildMember", guarded<n_UnmuteGuildMember> },
	{ "KBR_MoveUserToVoiceChannel", guarded<n_MoveUserToVoiceChannel> },
	{ "KBR_KickUserFromVoiceChannel", guarded<n_KickUserFromVoiceChannel> },
	{ "KBR_SetBotGameStatus", guarded<n_SetBotGameStatus> },
	{ "KBR_ClearBotGameStatus", guarded<n_ClearBotGameStatus> },
	{ "KBR_SetBotMusicStatus", guarded<n_SetBotMusicStatus> },
	{ "KBR_ClearBotMusicStatus", guarded<n_ClearBotMusicStatus> },
	{ "KBR_SetDebugMode", guarded<n_SetDebugMode> },
	{ "KBR_IsDebugMode", guarded<n_IsDebugMode> },
	{ "KBR_GetChannelGuild", guarded<n_GetChannelGuild> },
	{ "KBR_GetGuildIcon", guarded<n_GetGuildIcon> },
	{ "KBR_GetGuildTopic", guarded<n_GetGuildTopic> },
	{ "KBR_GetGuildOwner", guarded<n_GetGuildOwner> },
	{ "KBR_GetRoleName", guarded<n_GetRoleName> },
	{ "KBR_GetRoleColor", guarded<n_GetRoleColor> },
	{ "KBR_GetRolePosition", guarded<n_GetRolePosition> },
	{ "KBR_GetRolePermissions", guarded<n_GetRolePermissions> },
	{ "KBR_IsRoleHoist", guarded<n_IsRoleHoist> },
	{ "KBR_IsRoleMentionable", guarded<n_IsRoleMentionable> },
	{ "KBR_FindRoleByName", guarded<n_FindRoleByName> },
	{ "KBR_GetUserRoleCount", guarded<n_GetUserRoleCount> },
	{ "KBR_GetUserRole", guarded<n_GetUserRole> },
	{ "KBR_HasUserRole", guarded<n_HasUserRole> },
	{ "KBR_SendChannelTempMessage", guarded<n_SendChannelTempMessage> },
	{ "KBR_FetchMessage", guarded<n_FetchMessage> },
	{ "KBR_FetchUser", guarded<n_FetchUser> },
	{ "KBR_CreateGuildChannel", guarded<n_CreateGuildChannel> },
	{ "KBR_SetChannelName", guarded<n_SetChannelName> },
	{ "KBR_SetChannelTopic", guarded<n_SetChannelTopic> },
	{ "KBR_DeleteChannel", guarded<n_DeleteChannel> },
	{ "KBR_IsMessageMentioningEveryone", guarded<n_IsMessageMentioningEveryone> },
	{ "KBR_IsMessageMentioningHere", guarded<n_IsMessageMentioningHere> },
	{ "KBR_GetMessageUserMentionCount", guarded<n_GetMessageUserMentionCount> },
	{ "KBR_GetMessageRoleMentionCount", guarded<n_GetMessageRoleMentionCount> },
	{ "KBR_GetMessageUserMention", guarded<n_GetMessageUserMention> },
	{ "KBR_GetMessageRoleMention", guarded<n_GetMessageRoleMention> },
	{ "KBR_GetGuildCount", guarded<n_GetGuildCount> },
	{ "KBR_GetGuild", guarded<n_GetGuild> },
	{ "KBR_GetGuildChannelCount", guarded<n_GetGuildChannelCount> },
	{ "KBR_GetGuildChannel", guarded<n_GetGuildChannel> },
	{ "KBR_GetGuildRoleCount", guarded<n_GetGuildRoleCount> },
	{ "KBR_GetGuildRole", guarded<n_GetGuildRole> },
	{ "KBR_CreateGuildRole", guarded<n_CreateGuildRole> },
	{ "KBR_SetGuildRoleName", guarded<n_SetGuildRoleName> },
	{ "KBR_SetGuildRoleColor", guarded<n_SetGuildRoleColor> },
	{ "KBR_SetGuildRoleHoist", guarded<n_SetGuildRoleHoist> },
	{ "KBR_SetGuildRoleMentionable", guarded<n_SetGuildRoleMentionable> },
	{ "KBR_SetGuildRolePermissions", guarded<n_SetGuildRolePermissions> },
	{ "KBR_DeleteGuildRole", guarded<n_DeleteGuildRole> },
	{ "KBR_GetGuildName", guarded<n_GetGuildName> },
	{ "KBR_GetUserName", guarded<n_GetUserName> },
	{ "KBR_KickGuildMember", guarded<n_KickGuildMember> },
	{ "KBR_BanGuildMember", guarded<n_BanGuildMember> },
	{ "KBR_UnbanGuildMember", guarded<n_UnbanGuildMember> },
	{ "KBR_SetGuildMemberNickname", guarded<n_SetGuildMemberNickname> },
	{ "KBR_GrantGuildMemberRole", guarded<n_GrantGuildMemberRole> },
	{ "KBR_RevokeGuildMemberRole", guarded<n_RevokeGuildMemberRole> },
	{ "KBR_CreateCardBuilder", guarded<n_CreateCardBuilder> },
	{ "KBR_DestroyCardBuilder", guarded<n_DestroyCardBuilder> },
	{ "KBR_CardSetTheme", guarded<n_CardSetTheme> },
	{ "KBR_CardSetSize", guarded<n_CardSetSize> },
	{ "KBR_CardSetColor", guarded<n_CardSetColor> },
	{ "KBR_CardAddHeader", guarded<n_CardAddHeader> },
	{ "KBR_CardAddText", guarded<n_CardAddText> },
	{ "KBR_CardAddImage", guarded<n_CardAddImage> },
	{ "KBR_CardAddButton", guarded<n_CardAddButton> },
	{ "KBR_CardAddTextButton", guarded<n_CardAddTextButton> },
	{ "KBR_CardAddTextImage", guarded<n_CardAddTextImage> },
	{ "KBR_CardAddDivider", guarded<n_CardAddDivider> },
	{ "KBR_CardAddContextText", guarded<n_CardAddContextText> },
	{ "KBR_CardAddContextImage", guarded<n_CardAddContextImage> },
	{ "KBR_CardAddImageGroupImage", guarded<n_CardAddImageGroupImage> },
	{ "KBR_CardAddCountdown", guarded<n_CardAddCountdown> },
	{ "KBR_CardAddInvite", guarded<n_CardAddInvite> },
	{ "KBR_CardBeginFields", guarded<n_CardBeginFields> },
	{ "KBR_CardAddField", guarded<n_CardAddField> },
	{ "KBR_CardFieldsAttachButton", guarded<n_CardFieldsAttachButton> },
	{ "KBR_CardFieldsAttachImage", guarded<n_CardFieldsAttachImage> },
	{ "KBR_CardBuild", guarded<n_CardBuild> },
	{ "KBR_SendChannelCardBuilder", guarded<n_SendChannelCardBuilder> },
	{ nullptr, nullptr }
};
}

int RegisterKOOKNatives(IPawnScript& script)
{
	constexpr int count = sizeof(NATIVES) / sizeof(NATIVES[0]) - 1;
	return script.Register(NATIVES, count);
}

void ForgetKOOKNativeScript(IPawnScript&)
{
	// v0.1: builders are global handles.  Script-owned resources will be
	// forgotten here when ownership tracking is added.
}
