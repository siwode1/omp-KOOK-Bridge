/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "kook-image.hpp"
#include "natives-common.hpp"
#include <fstream>
#include <algorithm>

// Image upload.  Pawn can't pass binary data, so scripts reference files in
// the server-rooted kook-images/ directory by name; the plugin reads and
// uploads them on the REST worker thread, keeping disk I/O off the game
// thread.  The send natives chain upload + type-2 message creation, so
// their completion callback delivers a message handle like any other send.
// Every successful upload - including the send chains' internal ones - fires
// the global KBR_OnImageUploaded event; failures go to KBR_OnActionFail.

using namespace kooknatives;

namespace
{
constexpr size_t MAX_IMAGE_BYTES = 20 * 1024 * 1024; // defensive cap; KOOK documents no limit

// Names are confined to kook-images/: no escapes, no absolute paths,
// no drive letters.  Forward-slash subdirectories inside it are fine.
bool imageNameSafe(const std::string& name)
{
	if (name.empty() || name.size() > 200) return false;
	if (name.find("..") != std::string::npos) return false;
	if (name.front() == '/' || name.front() == '\\') return false;
	if (name.size() > 1 && name[1] == ':') return false;
	return true;
}

std::string imageBaseName(const std::string& name)
{
	const size_t slash = name.find_last_of("/\\");
	return slash == std::string::npos ? name : name.substr(slash + 1);
}

std::string imageMime(const std::string& name)
{
	const size_t dot = name.find_last_of('.');
	std::string ext = dot == std::string::npos ? std::string() : name.substr(dot + 1);
	std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
	if (ext == "png") return "image/png";
	if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
	if (ext == "gif") return "image/gif";
	if (ext == "webp") return "image/webp";
	if (ext == "bmp") return "image/bmp";
	if (ext == "mp4") return "video/mp4";
	if (ext == "mov") return "video/quicktime";
	return "application/octet-stream";
}

// Runs on the REST worker thread: file read + upload in one task.  File
// failures are reported as network errors so they flow into OnActionFail
// with a meaningful message instead of silently dropping.
KookHttp::Response uploadImageFile(KookHttp& http, const std::string& name)
{
	auto failure = [](const char* message)
	{
		KookHttp::Response response;
		response.networkError = true;
		response.message = message;
		return response;
	};
	const std::string path = std::string("kook-images/") + name;
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) return failure("image file not found in kook-images/");
	const auto size = file.tellg();
	if (size <= 0) return failure("image file is empty");
	if (static_cast<size_t>(size) > MAX_IMAGE_BYTES) return failure("image file exceeds 20MB cap");
	std::string data(static_cast<size_t>(size), '\0');
	file.seekg(0);
	if (!file.read(&data[0], static_cast<std::streamsize>(size))) return failure("image file read failed");
	return http.assetCreate(imageBaseName(name), data, imageMime(name));
}

bool submitImageUpload(AMX* amx, cell* params, int nameParam, int cbParam, int fmtParam,
	std::function<void(const std::string&, PendingCallback)> onUrl)
{
	const std::string name = readString(amx, params[nameParam], 256);
	if (!imageNameSafe(name)) return false;
	PendingCallback cb = captureCallback(amx, params, cbParam, fmtParam);
	KookBot* bot = bridge()->bot();
	if (!bot) return false;
	bot->submit("asset:create", [name](KookHttp& http) { return uploadImageFile(http, name); },
		[name, cb, onUrl](const KookHttp::Response& response) mutable
	{
		if (!response.success())
		{
			bridge()->dispatchActionFail("asset:create", response.httpStatus, response.code, response.message);
			onUrl(std::string(), std::move(cb));
			return;
		}
		const std::string url = jsonString(response.data, "url");
		// The global event fires for every successful upload - standalone
		// KBR_UploadAsset calls and the send chains' internal ones alike - so
		// scripts can track asset urls without wiring a per-call callback.
		// Failures surface only through KBR_OnActionFail (action "asset:create").
		bridge()->dispatchImageUploaded(name, url);
		onUrl(url, std::move(cb));
	});
	return true;
}

bool sendImageMessage(AMX* amx, cell* params, bool direct)
{
	std::string targetId;
	if (!validHandle(direct ? "user" : "channel", params[1], targetId)) return false;
	return submitImageUpload(amx, params, 2, 3, 4,
		[targetId, direct](const std::string& url, PendingCallback cb) mutable
	{
		if (url.empty())
		{
			fireEntityCallback(cb, 0);
			return;
		}
		submitMessageCreate(direct ? "direct-message:create-image" : "message:create-image", std::move(cb),
			[=](KookHttp& http) {
				return direct ? http.directMessageCreate(targetId, url, 2) : http.messageCreate(targetId, url, 2);
			},
			targetId, url, 2, direct);
	});
}
}

cell AMX_NATIVE_CALL n_UploadAsset(AMX* amx, cell* params)
{
	// 1=filename 2=callback 3=format; the callback's first argument is the url.
	return submitImageUpload(amx, params, 1, 2, 3,
		[](const std::string& url, PendingCallback cb) { fireStringCallback(cb, url); }) ? 1 : 0;
}

cell AMX_NATIVE_CALL n_SendChannelImage(AMX* amx, cell* params) { return sendImageMessage(amx, params, false) ? 1 : 0; }
cell AMX_NATIVE_CALL n_SendDirectImage(AMX* amx, cell* params) { return sendImageMessage(amx, params, true) ? 1 : 0; }
