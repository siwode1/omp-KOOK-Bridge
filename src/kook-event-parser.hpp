/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include "kook-cache.hpp"
#include <string>

// Translates one gateway event "d" object into a typed KookEvent.
// KOOK has no named gateway events: normal messages carry numeric "type"
// (1 text, 2 image, 9 kmarkdown, 10 card) and everything else is a system
// message (type 255) discriminated by the string extra.type.

enum class KookEventKind
{
	MessageCreate,
	MessageUpdate,
	MessageDelete,
	ChannelCreate,
	ChannelUpdate,
	ChannelDelete,
	GuildUpdate,
	GuildDelete,
	GuildJoin,   // the bot itself joined a guild (self_joined_guild)
	GuildLeave,  // the bot itself left/was removed (self_exited_guild)
	GuildMemberAdd,
	GuildMemberRemove,
	GuildMemberUpdate,
	GuildMemberOnline,
	GuildMemberOffline,
	VoiceJoin,
	VoiceLeave,
	RoleCreate,
	RoleUpdate,
	RoleDelete,
	UserUpdate,
	ReactionAdd,
	ReactionRemove,
	PinMessage,
	UnpinMessage,
	ButtonClick,
	Unknown
};

struct KookEvent
{
	KookEventKind kind = KookEventKind::Unknown;

	// Context ids, filled whenever the payload carries them.
	std::string guildId;
	std::string channelId;
	std::string userId;
	std::string messageId;

	// Payload objects, populated for the kinds that carry them.
	KookMessage message;
	KookUser user;
	KookChannel channel;
	KookGuild guild;
	KookRole role;

	std::string value;   // button click value
	std::string emoji;   // reaction emoji id
	bool direct = false;
	int roleId = 0;
	uint64_t eventTime = 0;
};

KookEvent parseKookEvent(const KOOKJson& d);
