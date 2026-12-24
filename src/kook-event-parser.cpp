/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "kook-event-parser.hpp"

namespace
{
uint64_t jsonUint64(const KOOKJson& object, const char* key)
{
	if (!object.is_object()) return 0;
	const auto it = object.find(key);
	if (it == object.end()) return 0;
	if (it->is_number()) return it->get<uint64_t>();
	if (it->is_string())
	{
		try { return std::stoull(it->get<std::string>()); }
		catch (...) { return 0; }
	}
	return 0;
}

const KOOKJson* objectField(const KOOKJson& object, const char* key)
{
	if (!object.is_object()) return nullptr;
	const auto it = object.find(key);
	return it != object.end() && it->is_object() ? &*it : nullptr;
}

std::string bodyId(const KOOKJson* body, const char* key)
{
	return body ? jsonIdString(*body, key) : std::string();
}
}

KookEvent parseKookEvent(const KOOKJson& d)
{
	KookEvent event;
	if (!d.is_object()) return event;

	const int type = jsonInt(d, "type", 0);
	const std::string channelType = jsonString(d, "channel_type");
	event.direct = channelType == "PERSON";

	if (type != 255)
	{
		// Normal message: text/image/video/file/audio/kmarkdown/card.
		event.kind = KookEventKind::MessageCreate;
		event.message.id = jsonIdString(d, "msg_id");
		event.message.channelId = jsonIdString(d, "target_id");
		event.message.authorId = jsonIdString(d, "author_id");
		event.message.content = jsonString(d, "content");
		event.message.type = type;
		event.message.direct = event.direct;
		event.message.timestamp = jsonUint64(d, "msg_timestamp");
		event.messageId = event.message.id;
		event.channelId = event.message.channelId;
		event.userId = event.message.authorId;
		if (const KOOKJson* extra = objectField(d, "extra"))
		{
			event.message.guildId = jsonIdString(*extra, "guild_id");
			event.guildId = event.message.guildId;
			if (const KOOKJson* author = objectField(*extra, "author"))
				event.user = kookUserFromJson(*author);
			if (const KOOKJson* quote = objectField(*extra, "quote"))
				event.message.quoteId = jsonIdString(*quote, "id");
			// Docs (event/message.md): mention is an array of user id strings,
			// mention_roles an array of role id ints.
			const auto mention = extra->find("mention");
			if (mention != extra->end() && mention->is_array())
			{
				for (const auto& entry : *mention)
				{
					if (entry.is_string()) event.message.mentions.push_back(entry.get<std::string>());
					else if (entry.is_number_integer()) event.message.mentions.push_back(std::to_string(entry.get<long long>()));
				}
			}
			const auto mentionRoles = extra->find("mention_roles");
			if (mentionRoles != extra->end() && mentionRoles->is_array())
			{
				for (const auto& entry : *mentionRoles)
				{
					if (entry.is_number_integer()) event.message.mentionRoles.push_back(entry.get<int>());
				}
			}
			event.message.mentionAll = jsonBool(*extra, "mention_all");
			event.message.mentionHere = jsonBool(*extra, "mention_here");
		}
		return event;
	}

	// System event: discriminated by extra.type, details in extra.body.
	const KOOKJson* extra = objectField(d, "extra");
	if (!extra) return event;
	const std::string kind = jsonString(*extra, "type");
	const KOOKJson* body = objectField(*extra, "body");
	event.guildId = jsonIdString(d, "target_id");
	event.eventTime = jsonUint64(d, "msg_timestamp");

	if (kind == "updated_message" || kind == "updated_private_message")
	{
		event.kind = KookEventKind::MessageUpdate;
		event.messageId = bodyId(body, "msg_id");
		event.channelId = bodyId(body, "channel_id");
		event.message.id = event.messageId;
		event.message.channelId = event.channelId;
		event.message.content = body ? jsonString(*body, "content") : std::string();
		event.message.direct = kind == "updated_private_message";
	}
	else if (kind == "deleted_message" || kind == "deleted_private_message")
	{
		event.kind = KookEventKind::MessageDelete;
		event.messageId = bodyId(body, "msg_id");
		event.channelId = bodyId(body, "channel_id");
		event.message.id = event.messageId;
		event.message.channelId = event.channelId;
		event.message.direct = kind == "deleted_private_message";
	}
	else if (kind == "added_channel" || kind == "updated_channel" || kind == "deleted_channel")
	{
		event.kind = kind == "added_channel" ? KookEventKind::ChannelCreate
			: kind == "updated_channel" ? KookEventKind::ChannelUpdate : KookEventKind::ChannelDelete;
		if (body) event.channel = kookChannelFromJson(*body);
		event.channelId = event.channel.id;
		if (!event.channel.guildId.empty()) event.guildId = event.channel.guildId;
	}
	else if (kind == "updated_guild" || kind == "deleted_guild")
	{
		event.kind = kind == "updated_guild" ? KookEventKind::GuildUpdate : KookEventKind::GuildDelete;
		if (body) event.guild = kookGuildFromJson(*body);
		if (!event.guild.id.empty()) event.guildId = event.guild.id;
	}
	else if (kind == "joined_guild")
	{
		event.kind = KookEventKind::GuildMemberAdd;
		event.userId = bodyId(body, "user_id");
	}
	else if (kind == "exited_guild")
	{
		event.kind = KookEventKind::GuildMemberRemove;
		event.userId = bodyId(body, "user_id");
	}
	else if (kind == "self_joined_guild")
	{
		// The bot itself joined a guild; body carries guild_id, not user_id.
		event.kind = KookEventKind::GuildJoin;
		event.guildId = bodyId(body, "guild_id");
	}
	else if (kind == "self_exited_guild")
	{
		// The bot itself was removed from a guild.
		event.kind = KookEventKind::GuildLeave;
		event.guildId = bodyId(body, "guild_id");
	}
	else if (kind == "updated_guild_member")
	{
		event.kind = KookEventKind::GuildMemberUpdate;
		if (body) event.user = kookUserFromJson(*body);
		event.userId = !event.user.id.empty() ? event.user.id : bodyId(body, "user_id");
	}
	else if (kind == "guild_member_online" || kind == "guild_member_offline")
	{
		event.kind = kind == "guild_member_online" ? KookEventKind::GuildMemberOnline : KookEventKind::GuildMemberOffline;
		event.userId = bodyId(body, "user_id");
		// body.guilds lists every shared guild; the first is the best guess.
		if (body)
		{
			const auto guilds = body->find("guilds");
			if (guilds != body->end() && guilds->is_array() && !guilds->empty() && guilds->front().is_string())
				event.guildId = guilds->front().get<std::string>();
		}
	}
	else if (kind == "joined_channel" || kind == "exited_channel")
	{
		event.kind = kind == "joined_channel" ? KookEventKind::VoiceJoin : KookEventKind::VoiceLeave;
		event.userId = bodyId(body, "user_id");
		event.channelId = bodyId(body, "channel_id");
	}
	else if (kind == "added_role" || kind == "updated_role" || kind == "deleted_role")
	{
		event.kind = kind == "added_role" ? KookEventKind::RoleCreate
			: kind == "updated_role" ? KookEventKind::RoleUpdate : KookEventKind::RoleDelete;
		if (body)
		{
			event.role = kookRoleFromJson(*body);
			event.role.guildId = event.guildId;
		}
		event.roleId = event.role.roleId;
	}
	else if (kind == "user_updated")
	{
		// Docs: body only carries user_id, username, avatar - no full user object.
		event.kind = KookEventKind::UserUpdate;
		if (body)
		{
			event.user = kookUserFromJson(*body);
			if (event.user.id.empty()) event.user.id = bodyId(body, "user_id");
		}
		event.userId = event.user.id;
	}
	else if (kind == "added_reaction" || kind == "deleted_reaction" ||
		kind == "added_private_reaction" || kind == "deleted_private_reaction")
	{
		event.kind = (kind == "added_reaction" || kind == "added_private_reaction")
			? KookEventKind::ReactionAdd : KookEventKind::ReactionRemove;
		event.direct = kind.find("private") != std::string::npos;
		event.messageId = bodyId(body, "msg_id");
		event.userId = bodyId(body, "user_id");
		event.channelId = bodyId(body, "channel_id");
		if (body)
		{
			if (const KOOKJson* emoji = objectField(*body, "emoji"))
				event.emoji = jsonIdString(*emoji, "id");
		}
	}
	else if (kind == "pinned_message" || kind == "unpinned_message")
	{
		event.kind = kind == "pinned_message" ? KookEventKind::PinMessage : KookEventKind::UnpinMessage;
		event.messageId = bodyId(body, "msg_id");
		event.channelId = bodyId(body, "channel_id");
		event.userId = bodyId(body, "operator_id");
	}
	else if (kind == "message_btn_click")
	{
		event.kind = KookEventKind::ButtonClick;
		event.messageId = bodyId(body, "msg_id");
		event.userId = bodyId(body, "user_id");
		event.channelId = bodyId(body, "target_id");
		event.value = body ? jsonString(*body, "value") : std::string();
		if (body) event.user = kookUserFromJson(*body);
	}
	return event;
}
