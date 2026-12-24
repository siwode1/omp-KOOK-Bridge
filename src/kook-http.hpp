/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include "kook-json.hpp"
#include <chrono>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <memory>

// KOOK REST client.  All methods run on the REST worker thread; the worker
// serializes requests through one instance.  KOOK answers every call with an
// envelope {code, message, data}: HTTP 200 is not enough, code must be 0.

struct KookRestDeferred : std::runtime_error
{
	std::chrono::steady_clock::time_point eligibleAt;
	explicit KookRestDeferred(std::chrono::steady_clock::time_point at)
		: std::runtime_error("rate limit pending"), eligibleAt(at) { }
};

class KookHttp
{
public:
	using Clock = std::chrono::steady_clock;

	struct Response
	{
		int httpStatus = 0;
		int code = -1;          // envelope code; -1 when the body had no envelope
		std::string message;    // envelope message or network error detail
		KOOKJson data;          // envelope data payload
		std::string body;
		bool networkError = false;
		bool rateLimited = false;
		double retryAfter = 0.0;

		bool success() const { return !networkError && httpStatus >= 200 && httpStatus < 300 && code == 0; }
	};

	explicit KookHttp(const std::string& token);
	~KookHttp();

	// method is "GET" or "POST"; path starts with '/' and may include a query.
	// Throws KookRestDeferred when a known bucket is still cooling down.
	Response request(const std::string& method, const std::string& path, const std::string& jsonBody = std::string());

	// Raw-body variant for non-JSON payloads (multipart uploads).  Rate
	// limiting and envelope parsing are identical - only the body differs.
	Response requestRaw(const std::string& method, const std::string& path, const std::string& contentType, const std::string& body);

	// Most KOOK endpoints are POST + JSON body; this overload keeps them one-liners.
	Response post(const std::string& path, const KOOKJson& body) { return request("POST", path, body.dump()); }

	// Docs (asset.md): multipart/form-data upload of one file field;
	// the returned data.url is then used as message content (types 2/3/4)
	// or as an image url inside cards and kmarkdown.
	Response assetCreate(const std::string& fileName, const std::string& data, const std::string& mime);

	// Endpoint helpers.  They only build paths/bodies; envelope handling is central.
	Response getMe() { return request("GET", "/user/me"); }
	Response getGateway() { return request("GET", "/gateway/index?compress=0"); }
	Response guildList(int page = 1) { return request("GET", "/guild/list?page=" + std::to_string(page)); }
	Response guildView(const std::string& guildId) { return request("GET", "/guild/view?guild_id=" + guildId); }
	Response guildUserList(const std::string& guildId, int page = 1) { return request("GET", "/guild/user-list?guild_id=" + guildId + "&page=" + std::to_string(page)); }
	// Both endpoints paginate: response meta carries page/page_total/page_size.
	Response channelList(const std::string& guildId, int page = 1) { return request("GET", "/channel/list?guild_id=" + guildId + "&page=" + std::to_string(page) + "&page_size=50"); }
	Response guildRoleList(const std::string& guildId, int page = 1) { return request("GET", "/guild-role/list?guild_id=" + guildId + "&page=" + std::to_string(page) + "&page_size=50"); }
	Response channelView(const std::string& channelId) { return request("GET", "/channel/view?target_id=" + channelId); }
	Response channelCreate(const std::string& guildId, const std::string& name, int type);
	Response channelUpdate(const std::string& channelId, const std::string& name, const std::string& topic);
	Response channelDelete(const std::string& channelId);
	Response guildRoleCreate(const std::string& guildId, const std::string& name);
	// Negative numeric fields are omitted from the update body.
	Response guildRoleUpdate(const std::string& guildId, int roleId,
		const std::string& name = std::string(), int color = -1, int hoist = -1, int mentionable = -1, int permissions = -1);
	Response guildRoleDelete(const std::string& guildId, int roleId);
	Response userView(const std::string& userId, const std::string& guildId = std::string());
	Response messageView(const std::string& messageId) { return request("GET", "/message/view?msg_id=" + messageId); }

	// type: 1 plain text, 9 KMarkdown, 10 card.  quote/tempTargetId optional.
	Response messageCreate(const std::string& targetId, const std::string& content, int type,
		const std::string& quote = std::string(), const std::string& tempTargetId = std::string());
	Response messageUpdate(const std::string& messageId, const std::string& content);
	Response messageDelete(const std::string& messageId);
	Response messagePin(const std::string& messageId, const std::string& channelId);
	Response messageUnpin(const std::string& messageId, const std::string& channelId);
	Response messageAddReaction(const std::string& messageId, const std::string& emoji);
	Response messageDeleteReaction(const std::string& messageId, const std::string& emoji, const std::string& userId = std::string());

	Response directMessageCreate(const std::string& targetId, const std::string& content, int type,
		const std::string& quote = std::string());
	Response directMessageDelete(const std::string& messageId);
	Response directMessageUpdate(const std::string& messageId, const std::string& content);
	Response directMessageAddReaction(const std::string& messageId, const std::string& emoji);
	Response directMessageDeleteReaction(const std::string& messageId, const std::string& emoji, const std::string& userId = std::string());
	Response directMessageList(const std::string& targetId, const std::string& msgId = std::string(), const std::string& flag = std::string());

	Response guildKickout(const std::string& guildId, const std::string& userId);
	Response guildNickname(const std::string& guildId, const std::string& userId, const std::string& nickname);
	Response guildRoleGrant(const std::string& guildId, const std::string& userId, int roleId);
	Response guildRoleRevoke(const std::string& guildId, const std::string& userId, int roleId);
	Response blacklistCreate(const std::string& guildId, const std::string& targetId, const std::string& remark, int delMsgDays);
	Response blacklistDelete(const std::string& guildId, const std::string& targetId);
	Response blacklistList(const std::string& guildId, int page = 1)
	{
		return request("GET", "/blacklist/list?guild_id=" + guildId + "&page=" + std::to_string(page) + "&page_size=50");
	}

	// Docs (guild.md): return_type=detail selects the structured
	// {mic,headset} response; without it the shape is legacy.
	Response guildMuteList(const std::string& guildId)
	{
		return request("GET", "/guild-mute/list?guild_id=" + guildId + "&return_type=detail");
	}

	// Docs (guild.md): mute is voice-only, type 1 = mic mute, 2 = headphone mute.
	Response guildMuteCreate(const std::string& guildId, const std::string& userId, int type);
	Response guildMuteDelete(const std::string& guildId, const std::string& userId, int type);

	// Docs (channel.md): voice moderation.  move-user requires the user to be
	// connected to some voice channel already; kickout disconnects them.
	Response channelMoveUser(const std::string& targetChannelId, const std::string& userId);
	Response channelKickout(const std::string& channelId, const std::string& userId);

	// Docs (game.md): a game must exist before it can be set as activity;
	// creation is limited to 5 per day.  The list paginates (meta carries
	// page/page_total); type 0 covers user- and system-created entries.
	Response gameList(int page = 1) { return request("GET", "/game?type=0&page=" + std::to_string(page) + "&page_size=50"); }
	Response gameCreate(const std::string& name);
	Response gameActivity(int gameId);
	// Music activity needs no game record: data_type 2 with singer/music_name
	// directly, software is one of cloudmusic/qqmusic/kugou.
	Response gameMusicActivity(const std::string& software, const std::string& singer, const std::string& musicName);
	Response gameDeleteActivity(int dataType = 1);

	// Docs (message.md): non-standard pagination - msg_id is the reference
	// message and flag=before fetches the page preceding it.  Empty
	// beforeMsgId fetches the latest page.
	Response messageList(const std::string& channelId, const std::string& beforeMsgId, int pageSize)
	{
		std::string path = "/message/list?target_id=" + channelId + "&page_size=" + std::to_string(pageSize);
		if (!beforeMsgId.empty()) path += "&msg_id=" + beforeMsgId + "&flag=before";
		return request("GET", path);
	}

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};
