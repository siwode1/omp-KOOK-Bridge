/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "kook-http.hpp"
#include "kook-tls.hpp"
#include "utils.hpp"
#include "version.hpp"
#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/asio/ssl/host_name_verification.hpp>
#include <openssl/ssl.h>
#include <algorithm>
#include <cctype>

namespace
{
namespace net = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
namespace ssl = net::ssl;
using tcp = net::ip::tcp;

constexpr const char* API_HOST = "www.kookapp.cn";
constexpr const char* API_PORT = "443";
constexpr const char* API_BASE = "/api/v3";

// Bucket key: ids are blanked so all instances of one route share a bucket.
std::string bucketKey(const std::string& method, const std::string& path)
{
	std::string key = method + " ";
	std::string segment;
	bool query = false;
	for (size_t i = 0; i <= path.size(); ++i)
	{
		const char c = i < path.size() ? path[i] : '/';
		if (c == '?') query = true;
		if (query) break;
		if (c == '/')
		{
			if (!segment.empty())
			{
				const bool numeric = std::all_of(segment.begin(), segment.end(),
					[](unsigned char ch) { return std::isdigit(ch) != 0; });
				key += '/';
				key += numeric ? std::string("{}") : segment;
				segment.clear();
			}
		}
		else segment += c;
	}
	return key;
}

// One keep-alive TLS connection, recreated on failure.  Modelled on the
// Discord bridge transport: a hard deadline cancels DNS and the socket.
struct Transport
{
	net::io_context io;
	ssl::context context { ssl::context::tlsv12_client };
	tcp::resolver resolver { io };
	net::steady_timer timer { io };
	std::unique_ptr<beast::ssl_stream<beast::tcp_stream>> stream;
	beast::flat_buffer buffer;
	KookHttp::Clock::time_point lastUsed {};

	Transport()
	{
		KOOKTLS::configureCertificateVerification(context);
		context.set_verify_mode(ssl::verify_peer);
		context.set_verify_callback(ssl::host_name_verification(API_HOST));
	}

	void close()
	{
		if (stream)
		{
			beast::error_code ignored;
			beast::get_lowest_layer(*stream).socket().close(ignored);
			stream.reset();
		}
		buffer.consume(buffer.size());
	}

	// One round trip on the current connection (reused or freshly dialed).
	// Returns the transport error code, success when empty.  timedOut is set
	// when the hard deadline fired rather than a socket error.
	beast::error_code attempt(http::request<http::string_body>& request,
		http::response<http::string_body>& response, bool& timedOut)
	{
		// Captured before creation: an existing stream means the connection
		// is already dialed and the write can start immediately.
		const bool connected = static_cast<bool>(stream);
		if (!stream)
		{
			stream = std::make_unique<beast::ssl_stream<beast::tcp_stream>>(io, context);
			if (!SSL_set_tlsext_host_name(stream->native_handle(), API_HOST))
				throw std::runtime_error("Unable to set TLS hostname");
		}
		io.restart();
		beast::error_code failure;
		timedOut = false;
		auto finish = [&](beast::error_code error)
		{
			failure = error;
			timer.cancel();
		};
		auto write = [&]()
		{
			http::async_write(*stream, request, [&](beast::error_code error, size_t)
			{
				if (error) { finish(error); return; }
				http::async_read(*stream, buffer, response, [&](beast::error_code error, size_t) { finish(error); });
			});
		};
		timer.expires_after(std::chrono::seconds(20));
		timer.async_wait([&](beast::error_code error)
		{
			if (error) return;
			timedOut = true;
			resolver.cancel();
			beast::error_code ignored;
			beast::get_lowest_layer(*stream).socket().close(ignored);
		});
		if (connected) write();
		else resolver.async_resolve(API_HOST, API_PORT, [&](beast::error_code error, tcp::resolver::results_type results)
		{
			if (error || timedOut) { finish(error); return; }
			beast::get_lowest_layer(*stream).async_connect(results, [&](beast::error_code error, const tcp::endpoint&)
			{
				if (error) { finish(error); return; }
				stream->async_handshake(ssl::stream_base::client, [&](beast::error_code error)
				{
					if (error) { finish(error); return; }
					write();
				});
			});
		});
		io.run();
		return failure;
	}

	http::response<http::string_body> exchange(http::request<http::string_body>& request)
	{
		// Align with typical server-side keep-alive timeouts (~60s): real traffic
		// is sparse and bursty, so a shorter idle close forces a full TCP+TLS
		// handshake onto almost every isolated request.
		if (stream && KookHttp::Clock::now() - lastUsed > std::chrono::seconds(60)) close();
		// Remember whether this attempt rides a reused connection: silent
		// middlebox drops leave no trace locally, so a failure there most
		// likely means the connection was already dead and the request never
		// reached KOOK - safe to retry once on a fresh connection, the same
		// trade-off curl and browsers make.  A failure on a fresh connection
		// or a hard timeout is propagated as-is.
		const bool reused = static_cast<bool>(stream);

		http::response<http::string_body> response;
		bool timedOut = false;
		beast::error_code failure = attempt(request, response, timedOut);
		if ((failure || timedOut) && reused && !timedOut)
		{
			close();
			response = http::response<http::string_body>();
			timedOut = false;
			failure = attempt(request, response, timedOut);
		}
		if (timedOut || failure)
		{
			close();
			if (timedOut) throw std::runtime_error("KOOK HTTP request timed out after 20 seconds");
			throw beast::system_error(failure);
		}
		lastUsed = KookHttp::Clock::now();
		if (!response.keep_alive()) close();
		return response;
	}
};

}

struct KookHttp::Impl
{
	std::string token;
	std::unique_ptr<Transport> transport;
	std::mutex mutex;
	std::unordered_map<std::string, Clock::time_point> bucketBlockedUntil;
	Clock::time_point globalBlockedUntil {};

	explicit Impl(const std::string& tok) : token(tok) { }

	static double headerSeconds(const http::response<http::string_body>& res, const char* name)
	{
		const auto it = res.base().find(name);
		if (it == res.base().end()) return -1.0;
		try { return std::stod(std::string(it->value())); }
		catch (...) { return -1.0; }
	}
};

KookHttp::KookHttp(const std::string& token)
	: impl_(std::make_unique<Impl>(token))
{
}

KookHttp::~KookHttp() = default;

KookHttp::Response KookHttp::request(const std::string& method, const std::string& path, const std::string& jsonBody)
{
	return requestRaw(method, path, jsonBody.empty() ? std::string() : "application/json", jsonBody);
}

KookHttp::Response KookHttp::requestRaw(const std::string& method, const std::string& path, const std::string& contentType, const std::string& body)
{
	std::lock_guard<std::mutex> lock(impl_->mutex);
	const std::string bucket = bucketKey(method, path);
	const auto now = Clock::now();
	const auto blocked = std::max(
		impl_->bucketBlockedUntil.count(bucket) ? impl_->bucketBlockedUntil[bucket] : Clock::time_point {},
		impl_->globalBlockedUntil);
	if (blocked > now)
		throw KookRestDeferred(blocked);

	Response response;
	try
	{
		if (!impl_->transport) impl_->transport = std::make_unique<Transport>();
		http::request<http::string_body> req {
			method == "GET" ? http::verb::get : http::verb::post,
			std::string(API_BASE) + path, 11
		};
		req.set(http::field::host, API_HOST);
		req.set(http::field::user_agent, std::string("kook-bridge/") + KOOK_BRIDGE_VERSION + " (open.mp)");
		req.set(http::field::authorization, "Bot " + impl_->token);
		req.keep_alive(true);
		if (!body.empty())
		{
			req.set(http::field::content_type, contentType);
			req.body() = body;
		}
		req.prepare_payload();
		const auto res = impl_->transport->exchange(req);
		response.httpStatus = static_cast<int>(res.result_int());
		response.body = res.body();

		// KOOK rate-limit headers: X-Rate-Limit-Reset is seconds until reset.
		const double reset = Impl::headerSeconds(res, "x-rate-limit-reset");
		const double remaining = Impl::headerSeconds(res, "x-rate-limit-remaining");
		if (remaining == 0.0 && reset > 0.0)
			impl_->bucketBlockedUntil[bucket] = now + std::chrono::milliseconds(static_cast<long long>(reset * 1000));
		if (res.base().find("x-rate-limit-global") != res.base().end() && reset > 0.0)
			impl_->globalBlockedUntil = now + std::chrono::milliseconds(static_cast<long long>(reset * 1000));
		if (response.httpStatus == 429)
		{
			response.rateLimited = true;
			response.retryAfter = reset > 0.0 ? reset : 1.0;
			const auto until = now + std::chrono::milliseconds(static_cast<long long>(response.retryAfter * 1000));
			impl_->bucketBlockedUntil[bucket] = std::max(impl_->bucketBlockedUntil[bucket], until);
		}
	}
	catch (const std::exception& error)
	{
		impl_->transport.reset();
		response.networkError = true;
		response.message = error.what();
		return response;
	}

	// Envelope: {code, message, data}.  Bodies without an envelope keep code -1.
	try
	{
		const auto envelope = KOOKJson::parse(response.body);
		if (envelope.is_object())
		{
			response.code = jsonInt(envelope, "code", -1);
			response.message = jsonString(envelope, "message");
			const auto data = envelope.find("data");
			if (data != envelope.end()) response.data = *data;
		}
	}
	catch (...) { }

	// Redact the token if KOOK ever echoes it back.
	if (!impl_->token.empty())
	{
		size_t position = 0;
		while ((position = response.message.find(impl_->token, position)) != std::string::npos)
		{
			response.message.replace(position, impl_->token.size(), "<redacted>");
			position += 10;
		}
	}
	return response;
}

KookHttp::Response KookHttp::userView(const std::string& userId, const std::string& guildId)
{
	std::string path = "/user/view?user_id=" + userId;
	if (!guildId.empty()) path += "&guild_id=" + guildId;
	return request("GET", path);
}

KookHttp::Response KookHttp::assetCreate(const std::string& fileName, const std::string& data, const std::string& mime)
{
	// Docs (asset.md): a single multipart part named "file".  The boundary
	// is constant - the payload is binary-safe inside string_body and the
	// boundary is long enough that accidental matches are not realistic.
	const std::string boundary = "----kook-bridge-form-boundary-7f3a9c";
	std::string body;
	body.reserve(data.size() + 256);
	body += "--" + boundary + "\r\n";
	body += "Content-Disposition: form-data; name=\"file\"; filename=\"" + fileName + "\"\r\n";
	body += "Content-Type: " + mime + "\r\n\r\n";
	body += data;
	body += "\r\n--" + boundary + "--\r\n";
	return requestRaw("POST", "/asset/create", "multipart/form-data; boundary=" + boundary, body);
}

KookHttp::Response KookHttp::messageCreate(const std::string& targetId, const std::string& content, int type,
	const std::string& quote, const std::string& tempTargetId)
{
	KOOKJson body = { { "target_id", targetId }, { "content", content }, { "type", type } };
	if (!quote.empty()) body["quote"] = quote;
	if (!tempTargetId.empty()) body["temp_target_id"] = tempTargetId;
	return post("/message/create", body);
}

KookHttp::Response KookHttp::messageUpdate(const std::string& messageId, const std::string& content)
{
	return post("/message/update", KOOKJson{ { "msg_id", messageId }, { "content", content } });
}

// Docs (channel.md): create takes guild_id/name (+optional type/parent_id);
// update takes channel_id plus the fields to change; delete takes channel_id.
KookHttp::Response KookHttp::channelCreate(const std::string& guildId, const std::string& name, int type)
{
	return post("/channel/create", KOOKJson{ { "guild_id", guildId }, { "name", name }, { "type", type } });
}

KookHttp::Response KookHttp::channelUpdate(const std::string& channelId, const std::string& name, const std::string& topic)
{
	KOOKJson body = { { "channel_id", channelId } };
	if (!name.empty()) body["name"] = name;
	if (!topic.empty()) body["topic"] = topic;
	return post("/channel/update", body);
}

KookHttp::Response KookHttp::channelDelete(const std::string& channelId)
{
	return post("/channel/delete", KOOKJson{ { "channel_id", channelId } });
}

// Docs (guild-role.md): create takes guild_id+name; update takes
// guild_id+role_id plus optional name/color/hoist/mentionable/permissions;
// delete takes guild_id+role_id.
KookHttp::Response KookHttp::guildRoleCreate(const std::string& guildId, const std::string& name)
{
	return post("/guild-role/create", KOOKJson{ { "guild_id", guildId }, { "name", name } });
}

KookHttp::Response KookHttp::guildRoleUpdate(const std::string& guildId, int roleId,
	const std::string& name, int color, int hoist, int mentionable, int permissions)
{
	KOOKJson body = { { "guild_id", guildId }, { "role_id", roleId } };
	if (!name.empty()) body["name"] = name;
	if (color >= 0) body["color"] = color;
	if (hoist >= 0) body["hoist"] = hoist;
	if (mentionable >= 0) body["mentionable"] = mentionable;
	if (permissions >= 0) body["permissions"] = permissions;
	return post("/guild-role/update", body);
}

KookHttp::Response KookHttp::guildRoleDelete(const std::string& guildId, int roleId)
{
	return post("/guild-role/delete", KOOKJson{ { "guild_id", guildId }, { "role_id", roleId } });
}

KookHttp::Response KookHttp::messageDelete(const std::string& messageId)
{
	return post("/message/delete", KOOKJson{ { "msg_id", messageId } });
}

// Docs (message.md): pin/unpin are channel-only and take both the message id
// and the channel id as target_id; they require the manage-messages permission.
KookHttp::Response KookHttp::messagePin(const std::string& messageId, const std::string& channelId)
{
	return post("/message/pin", KOOKJson{ { "msg_id", messageId }, { "target_id", channelId } });
}

KookHttp::Response KookHttp::messageUnpin(const std::string& messageId, const std::string& channelId)
{
	return post("/message/unpin", KOOKJson{ { "msg_id", messageId }, { "target_id", channelId } });
}

KookHttp::Response KookHttp::messageAddReaction(const std::string& messageId, const std::string& emoji)
{
	return post("/message/add-reaction", KOOKJson{ { "msg_id", messageId }, { "emoji", emoji } });
}

KookHttp::Response KookHttp::messageDeleteReaction(const std::string& messageId, const std::string& emoji, const std::string& userId)
{
	KOOKJson body = { { "msg_id", messageId }, { "emoji", emoji } };
	if (!userId.empty()) body["user_id"] = userId;
	return post("/message/delete-reaction", body);
}

KookHttp::Response KookHttp::directMessageCreate(const std::string& targetId, const std::string& content, int type,
	const std::string& quote)
{
	KOOKJson body = { { "target_id", targetId }, { "content", content }, { "type", type } };
	if (!quote.empty()) body["quote"] = quote;
	return post("/direct-message/create", body);
}

KookHttp::Response KookHttp::directMessageDelete(const std::string& messageId)
{
	return post("/direct-message/delete", KOOKJson{ { "msg_id", messageId } });
}

KookHttp::Response KookHttp::directMessageUpdate(const std::string& messageId, const std::string& content)
{
	return post("/direct-message/update", KOOKJson{ { "msg_id", messageId }, { "content", content } });
}

KookHttp::Response KookHttp::directMessageAddReaction(const std::string& messageId, const std::string& emoji)
{
	return post("/direct-message/add-reaction", KOOKJson{ { "msg_id", messageId }, { "emoji", emoji } });
}

KookHttp::Response KookHttp::directMessageDeleteReaction(const std::string& messageId, const std::string& emoji, const std::string& userId)
{
	KOOKJson body = { { "msg_id", messageId }, { "emoji", emoji } };
	if (!userId.empty()) body["user_id"] = userId;
	return post("/direct-message/delete-reaction", body);
}

// Docs (direct-message.md): list accepts target_id alone (session is created
// server-side); msg_id+flag enable before/around/after navigation.
KookHttp::Response KookHttp::directMessageList(const std::string& targetId, const std::string& msgId, const std::string& flag)
{
	std::string path = "/direct-message/list?target_id=" + targetId;
	if (!msgId.empty()) path += "&msg_id=" + msgId;
	if (!flag.empty()) path += "&flag=" + flag;
	return request("GET", path);
}

KookHttp::Response KookHttp::guildKickout(const std::string& guildId, const std::string& userId)
{
	return post("/guild/kickout", KOOKJson{ { "guild_id", guildId }, { "target_id", userId } });
}

KookHttp::Response KookHttp::guildNickname(const std::string& guildId, const std::string& userId, const std::string& nickname)
{
	return post("/guild/nickname", KOOKJson{ { "guild_id", guildId }, { "user_id", userId }, { "nickname", nickname } });
}

KookHttp::Response KookHttp::guildRoleGrant(const std::string& guildId, const std::string& userId, int roleId)
{
	return post("/guild-role/grant", KOOKJson{ { "guild_id", guildId }, { "user_id", userId }, { "role_id", roleId } });
}

KookHttp::Response KookHttp::guildRoleRevoke(const std::string& guildId, const std::string& userId, int roleId)
{
	return post("/guild-role/revoke", KOOKJson{ { "guild_id", guildId }, { "user_id", userId }, { "role_id", roleId } });
}

KookHttp::Response KookHttp::blacklistCreate(const std::string& guildId, const std::string& targetId, const std::string& remark, int delMsgDays)
{
	KOOKJson body = { { "guild_id", guildId }, { "target_id", targetId }, { "del_msg_days", delMsgDays } };
	if (!remark.empty()) body["remark"] = remark;
	return post("/blacklist/create", body);
}

KookHttp::Response KookHttp::blacklistDelete(const std::string& guildId, const std::string& targetId)
{
	return post("/blacklist/delete", KOOKJson{ { "guild_id", guildId }, { "target_id", targetId } });
}

KookHttp::Response KookHttp::guildMuteCreate(const std::string& guildId, const std::string& userId, int type)
{
	return post("/guild-mute/create", KOOKJson{ { "guild_id", guildId }, { "user_id", userId }, { "type", type } });
}

KookHttp::Response KookHttp::guildMuteDelete(const std::string& guildId, const std::string& userId, int type)
{
	return post("/guild-mute/delete", KOOKJson{ { "guild_id", guildId }, { "user_id", userId }, { "type", type } });
}

KookHttp::Response KookHttp::channelMoveUser(const std::string& targetChannelId, const std::string& userId)
{
	return post("/channel/move-user", KOOKJson{ { "target_id", targetChannelId }, { "user_ids", KOOKJson::array({ userId }) } });
}

KookHttp::Response KookHttp::channelKickout(const std::string& channelId, const std::string& userId)
{
	return post("/channel/kickout", KOOKJson{ { "channel_id", channelId }, { "user_id", userId } });
}

KookHttp::Response KookHttp::gameCreate(const std::string& name)
{
	return post("/game/create", KOOKJson{ { "name", name } });
}

// data_type 1 = game, 2 = music.  Music needs no id - the doc example posts
// software/singer/music_name only.
KookHttp::Response KookHttp::gameActivity(int gameId)
{
	return post("/game/activity", KOOKJson{ { "id", gameId }, { "data_type", 1 } });
}

KookHttp::Response KookHttp::gameMusicActivity(const std::string& software, const std::string& singer, const std::string& musicName)
{
	return post("/game/activity", KOOKJson{ { "software", software }, { "singer", singer }, { "music_name", musicName }, { "data_type", 2 } });
}

KookHttp::Response KookHttp::gameDeleteActivity(int dataType)
{
	return post("/game/delete-activity", KOOKJson{ { "data_type", dataType } });
}
