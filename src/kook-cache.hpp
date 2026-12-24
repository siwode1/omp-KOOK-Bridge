/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include "kook-json.hpp"
#include <string>
#include <unordered_map>
#include <vector>
#include <deque>
#include <cstdint>

// KOOK entity model.  Ids are heterogeneous: guild/channel/user ids are
// numeric strings, message ids are UUID-like, role ids are integers.
// Everything is stored exactly as KOOK sends it; validation is limited to
// non-empty bounded strings so future id formats keep working.

struct KookUser
{
	std::string id;
	std::string username;
	std::string nickname;
	std::string identifyNum;
	std::string avatar;
	bool online = false;
	bool bot = false;
	int status = 0;
	std::vector<int> roles;
};

struct KookGuild
{
	std::string id;
	std::string name;
	std::string topic;
	std::string ownerId;
	std::string icon;
	std::string defaultChannelId;
};

struct KookChannel
{
	std::string id;
	std::string name;
	std::string guildId;
	std::string topic;
	std::string parentId;
	bool isCategory = false;
	int type = 1; // 1 text, 2 voice
	int slowMode = 0;
	int level = 0;
};

struct KookRole
{
	int roleId = 0;
	std::string guildId;
	std::string name;
	int color = 0;
	int position = 0;
	int permissions = 0;
	bool hoist = false;
	bool mentionable = false;
};

struct KookMessage
{
	std::string id;
	std::string channelId; // channel id or user-chat target
	std::string guildId;
	std::string authorId;
	std::string content;
	int type = 0; // 1 text, 2 image, 9 kmarkdown, 10 card, 255 system
	bool direct = false; // channel_type == PERSON
	uint64_t timestamp = 0;
	std::string quoteId;
	std::vector<std::string> mentions;  // user ids mentioned in the message
	std::vector<int> mentionRoles;      // role ids mentioned
	bool mentionAll = false;            // @全体成员
	bool mentionHere = false;           // @在线成员
};

struct KookBlacklistEntry
{
	std::string userId;
	std::string remark;
	uint64_t createdTime = 0; // milliseconds
};

inline bool kookIdValid(const std::string& id)
{
	return !id.empty() && id.size() <= 64;
}

// Tolerant field extraction: KOOK docs and payloads disagree in places
// (ints sent as strings or the other way around), so ids accept both.
inline std::string jsonIdString(const KOOKJson& object, const char* key)
{
	if (!object.is_object()) return std::string();
	const auto it = object.find(key);
	if (it == object.end() || it->is_null()) return std::string();
	if (it->is_string()) return it->get<std::string>();
	if (it->is_number_integer()) return std::to_string(it->get<long long>());
	if (it->is_number_unsigned()) return std::to_string(it->get<unsigned long long>());
	return std::string();
}

inline KookUser kookUserFromJson(const KOOKJson& j)
{
	KookUser user;
	user.id = jsonIdString(j, "id");
	user.username = jsonString(j, "username");
	user.nickname = jsonString(j, "nickname");
	user.identifyNum = jsonIdString(j, "identify_num");
	user.avatar = jsonString(j, "avatar");
	user.online = jsonBool(j, "online");
	user.bot = jsonBool(j, "bot");
	user.status = jsonInt(j, "status");
	const auto roles = j.find("roles");
	if (roles != j.end() && roles->is_array())
	{
		for (const auto& role : *roles)
		{
			if (role.is_number_integer()) user.roles.push_back(role.get<int>());
		}
	}
	return user;
}

// message/view responses nest the author object; tolerate both spellings.
inline KookMessage kookMessageFromJson(const KOOKJson& j)
{
	KookMessage msg;
	msg.id = jsonIdString(j, "id");
	msg.type = jsonInt(j, "type");
	msg.content = jsonString(j, "content");
	msg.channelId = jsonIdString(j, "channel_id");
	const auto author = j.find("author");
	if (author != j.end() && author->is_object()) msg.authorId = jsonIdString(*author, "id");
	if (msg.authorId.empty()) msg.authorId = jsonIdString(j, "author_id");
	msg.timestamp = static_cast<uint64_t>(jsonInt(j, "create_at"));
	return msg;
}

inline KookGuild kookGuildFromJson(const KOOKJson& j)
{
	KookGuild guild;
	guild.id = jsonIdString(j, "id");
	guild.name = jsonString(j, "name");
	guild.topic = jsonString(j, "topic");
	guild.ownerId = jsonIdString(j, "user_id");
	guild.icon = jsonString(j, "icon");
	guild.defaultChannelId = jsonIdString(j, "default_channel_id");
	return guild;
}

inline KookChannel kookChannelFromJson(const KOOKJson& j)
{
	KookChannel channel;
	channel.id = jsonIdString(j, "id");
	channel.name = jsonString(j, "name");
	channel.guildId = jsonIdString(j, "guild_id");
	channel.topic = jsonString(j, "topic");
	channel.parentId = jsonIdString(j, "parent_id");
	channel.isCategory = jsonBool(j, "is_category");
	channel.type = jsonInt(j, "type", 1);
	channel.slowMode = jsonInt(j, "slow_mode");
	channel.level = jsonInt(j, "level");
	return channel;
}

inline KookRole kookRoleFromJson(const KOOKJson& j)
{
	KookRole role;
	role.roleId = jsonInt(j, "role_id");
	role.name = jsonString(j, "name");
	role.color = jsonInt(j, "color");
	role.position = jsonInt(j, "position");
	role.permissions = jsonInt(j, "permissions");
	role.hoist = jsonBool(j, "hoist");
	role.mentionable = jsonBool(j, "mentionable");
	return role;
}

// Entity store.  All access happens on the server thread: network threads
// never touch the cache, they only enqueue raw events for the tick pump.
class KookCache
{
public:
	std::unordered_map<std::string, KookUser> users;
	std::unordered_map<std::string, KookGuild> guilds;
	std::unordered_map<std::string, KookChannel> channels;
	std::unordered_map<std::string, KookMessage> messages;
	// Keyed by guildId + ":" + roleId because role ids are only unique per guild.
	std::unordered_map<std::string, KookRole> roles;
	// Voice state: userId -> voice channel id, maintained from joined/exited_channel events.
	std::unordered_map<std::string, std::string> voiceChannels;
	// Guild membership index: guildId -> user ids, filled by user-list
	// hydration and maintained by joined/exited guild events.  Needed because
	// the users map is global while membership is per-guild.
	std::unordered_map<std::string, std::vector<std::string>> guildMembers;

	// On-demand query snapshots, NOT event-maintained: filled by
	// KBR_FetchBlacklist/KBR_FetchMuteList and read back through the sync
	// iteration natives.  Unlike the entity stores above they go stale
	// silently - scripts should refetch when fresh data matters.
	std::unordered_map<std::string, std::vector<KookBlacklistEntry>> blacklistSnapshots; // guildId -> entries
	struct MuteSnapshot { std::vector<std::string> micUsers, headsetUsers; };
	std::unordered_map<std::string, MuteSnapshot> muteSnapshots; // guildId -> snapshot

	// Message insertion order for FIFO eviction.  Unlike guilds/channels,
	// messages arrive continuously for the whole server lifetime, so the
	// store must be bounded.  Ids of deleted messages linger in the deque
	// until eviction pops them (lazy deletion) — erase of a missing key is
	// a no-op, so this costs nothing.
	static constexpr size_t MAX_MESSAGES = 1000;
	std::deque<std::string> messageOrder;

	static std::string roleKey(const std::string& guildId, int roleId)
	{
		return guildId + ":" + std::to_string(roleId);
	}

	// Sole insertion path for the message store: every write must go
	// through here so the FIFO order stays accurate.
	void storeMessage(const KookMessage& message)
	{
		if (message.id.empty()) return;
		if (messages.find(message.id) == messages.end())
		{
			messageOrder.push_back(message.id);
			while (messageOrder.size() > MAX_MESSAGES)
			{
				messages.erase(messageOrder.front());
				messageOrder.pop_front();
			}
		}
		messages[message.id] = message;
	}

	KookUser* findUser(const std::string& id) { return find(users, id); }
	KookGuild* findGuild(const std::string& id) { return find(guilds, id); }
	KookChannel* findChannel(const std::string& id) { return find(channels, id); }
	KookMessage* findMessage(const std::string& id) { return find(messages, id); }
	KookRole* findRole(const std::string& guildId, int roleId) { return find(roles, roleKey(guildId, roleId)); }

	void clear() { users.clear(); guilds.clear(); channels.clear(); messages.clear(); roles.clear(); voiceChannels.clear(); guildMembers.clear(); messageOrder.clear(); blacklistSnapshots.clear(); muteSnapshots.clear(); }

private:
	template <typename T>
	static T* find(std::unordered_map<std::string, T>& map, const std::string& id)
	{
		const auto it = map.find(id);
		return it == map.end() ? nullptr : &it->second;
	}
};
