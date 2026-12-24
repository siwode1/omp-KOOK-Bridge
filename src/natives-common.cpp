/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "natives-common.hpp"
#include "kook-log.hpp"
#include "utils.hpp"

namespace kooknatives
{
KookBridgeComponent* bridge() { return KookBridgeComponent::getInstance(); }

std::string fromPawnText(const std::string& text)
{
	// Valid UTF-8 passes through, so UTF-8 scripts also work.
	return KOOKUtils::isValidUtf8(text) ? text : KOOKUtils::ansiToUtf8(text);
}

std::string toPawnText(const std::string& text)
{
	return KOOKUtils::utf8ToAnsi(text);
}

// Direct AMX memory access: works in open.mp and SA-MP mode alike because it
// only depends on the AMX memory layout, not on any exported function table.
static cell* amxAddr(AMX* amx, cell param)
{
	if (!amx || !amx->base) return nullptr;
	const auto* header = reinterpret_cast<const AMX_HEADER*>(amx->base);
	unsigned char* data = amx->data ? amx->data : reinterpret_cast<unsigned char*>(amx->base) + header->dat;
	return reinterpret_cast<cell*>(data + param);
}

std::string readStringRaw(AMX* amx, cell param, size_t maxLen)
{
	cell* addr = amxAddr(amx, param);
	if (!addr) return std::string();
	std::string out;
	while (out.size() < maxLen)
	{
		const cell c = *addr++;
		if ((c & 0xff) == 0) break;
		out += static_cast<char>(c & 0xff);
		// Packed strings hold 4 bytes per cell.
		if ((c & 0xff000000) != 0 || (c & 0xff00) != 0)
		{
			for (int shift = 8; shift < 32; shift += 8)
			{
				const char ch = static_cast<char>((c >> shift) & 0xff);
				if (ch == 0) return out;
				out += ch;
			}
		}
	}
	return out;
}

std::string readString(AMX* amx, cell param, size_t maxLen)
{
	return fromPawnText(readStringRaw(amx, param, maxLen));
}

void writeString(AMX* amx, cell param, const std::string& value, cell maxLen)
{
	cell* addr = amxAddr(amx, param);
	if (!addr || maxLen <= 0) return;
	const std::string converted = toPawnText(value);
	size_t i = 0;
	for (; i < converted.size() && static_cast<cell>(i) < maxLen - 1; ++i)
		addr[i] = static_cast<unsigned char>(converted[i]);
	addr[i] = 0;
}

bool validHandle(const std::string& kind, cell handle, std::string& id)
{
	id = bridge()->idFor(kind, handle);
	return !id.empty();
}

void submitSimple(const std::string& action, std::function<KookHttp::Response(KookHttp&)> task)
{
	KookBot* bot = bridge()->bot();
	if (!bot) return;
	bot->submit(action, std::move(task), [action](const KookHttp::Response& response)
	{
		if (!response.success())
			bridge()->dispatchActionFail(action, response.httpStatus, response.code, response.message);
	});
}

PendingCallback captureCallback(AMX* amx, cell* params, int cbParam, int fmtParam)
{
	PendingCallback cb;
	const int total = static_cast<int>(params[0] / sizeof(cell));
	if (total < cbParam) return cb;
	cb.name = readString(amx, params[cbParam]);
	if (cb.name.empty()) return cb;
	cb.amx = amx;
	const std::string fmt = total >= fmtParam ? readString(amx, params[fmtParam]) : std::string();
	for (size_t i = 0; i < fmt.size(); ++i)
	{
		const int index = fmtParam + 1 + static_cast<int>(i);
		if (index > total) break;
		if (fmt[i] == 's')
		{
			// Varargs are an opaque passthrough: the script expects the exact
			// bytes it gave us, so skip the inbound transcoding here.
			cb.args.str(readStringRaw(amx, params[index]));
		}
		else cb.args.num(params[index]);
	}
	return cb;
}

void fireEntityCallback(const PendingCallback& cb, cell handle)
{
	if (!cb.amx || cb.name.empty()) return;
	IPawnScript* script = bridge()->scriptForAmx(cb.amx);
	if (!script) return; // script unloaded while the request was in flight
	PawnArgs args;
	args.num(handle).append(cb.args);
	kookInvokeCallback(*script, cb.name.c_str(), args);
}

void fireStringCallback(const PendingCallback& cb, const std::string& value)
{
	if (!cb.amx || cb.name.empty()) return;
	IPawnScript* script = bridge()->scriptForAmx(cb.amx);
	if (!script) return;
	PawnArgs args;
	args.str(value).append(cb.args);
	kookInvokeCallback(*script, cb.name.c_str(), args);
}

void submitMessageCreate(const std::string& action, PendingCallback cb,
	std::function<KookHttp::Response(KookHttp&)> task,
	const std::string& channelId, const std::string& content, int type, bool direct)
{
	KookBot* bot = bridge()->bot();
	if (!bot) return;

	// Rate-limit batching applies only to plain channel text (types 1/9)
	// without a completion callback: merged sends report once, and cards or
	// direct messages must keep their exact shape.
	const int batchInterval = bridge()->batchIntervalMs();
	const bool batchable = batchInterval > 0 && !direct && (type == 1 || type == 9) && cb.name.empty();

	std::shared_ptr<KookBot::BatchMessage> batch;
	if (batchable)
	{
		batch = std::make_shared<KookBot::BatchMessage>(KookBot::BatchMessage { channelId, content, type, batchInterval });
	}

	// The completion reads the final text (possibly merged) so the cached
	// message matches what was actually sent.
	auto done = [action, cb, channelId, content, type, direct, batch](const KookHttp::Response& response)
	{
		cell handle = 0;
		if (response.success())
		{
			const std::string msgId = jsonIdString(response.data, "msg_id");
			if (!msgId.empty())
			{
				KookMessage message;
				message.id = msgId;
				message.channelId = channelId;
				message.content = batch ? batch->text : content;
				message.type = type;
				message.direct = direct;
				bridge()->cache().storeMessage(message);
				handle = bridge()->handleFor("message", msgId);
			}
		}
		else bridge()->dispatchActionFail(action, response.httpStatus, response.code, response.message);
		fireEntityCallback(cb, handle);
	};

	if (batchable) bot->submitMessage(batch, std::move(done));
	else bot->submit(action, std::move(task), std::move(done));
}
}
