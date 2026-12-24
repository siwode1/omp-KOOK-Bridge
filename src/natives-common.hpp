/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include "kook-component.hpp"
#include <Server/Components/Pawn/pawn.hpp>
#include <string>
#include <functional>

// Shared plumbing for the native translation units (natives.cpp,
// kook-image.cpp, ...).  Everything here is game-thread-only unless noted;
// the AMX memory access depends only on the stable AMX layout, so it works
// in open.mp component mode and SA-MP legacy mode alike.

namespace kooknatives
{
KookBridgeComponent* bridge();

// Pawn scripts on Windows hold text in the system ANSI code page (GBK on
// Chinese machines, Windows-1252 on Western ones); KOOK always uses UTF-8.
// Valid UTF-8 passes through inbound, so UTF-8 scripts also work.
std::string fromPawnText(const std::string& text);
std::string toPawnText(const std::string& text);

// Text crossing the pawn boundary is transcoded: inbound to UTF-8 for KOOK,
// outbound back to the script's encoding.  Pure ASCII (ids, callback names)
// is unaffected either way.
std::string readStringRaw(AMX* amx, cell param, size_t maxLen = 2048);
std::string readString(AMX* amx, cell param, size_t maxLen = 2048);
void writeString(AMX* amx, cell param, const std::string& value, cell maxLen);

bool validHandle(const std::string& kind, cell handle, std::string& id);

// Fire-and-forget REST submission: failures land in KBR_OnActionFail.
void submitSimple(const std::string& action, std::function<KookHttp::Response(KookHttp&)> task);

// Async completion callback capture, mirroring the Discord bridge calling
// convention: native(..., const callback[] = "", const format[] = "", ...).
// Varargs are copied at call time (AMX memory is only valid inside the
// native) and replayed after the first result argument when the REST call
// finishes.
struct PendingCallback
{
	AMX* amx = nullptr;
	std::string name;
	PawnArgs args;
};

PendingCallback captureCallback(AMX* amx, cell* params, int cbParam, int fmtParam);
void fireEntityCallback(const PendingCallback& cb, cell handle);
void fireStringCallback(const PendingCallback& cb, const std::string& value);

// Message-create submission with callback support.  On success the new
// message is cached and the callback fires with its handle (0 on failure).
void submitMessageCreate(const std::string& action, PendingCallback cb,
	std::function<KookHttp::Response(KookHttp&)> task,
	const std::string& channelId, const std::string& content, int type, bool direct);
}
