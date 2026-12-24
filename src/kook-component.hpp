/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include "kook-bot.hpp"
#include "kook-cache.hpp"
#include "samp-pawn.hpp"
#include <Server/Components/Pawn/pawn.hpp>
#include <Impl/pool_impl.hpp>
#include <sdk.hpp>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// Small argument builder for KBR_On* dispatch.  Strings are pushed into the
// AMX heap by callPublic and released after Exec.
struct PawnArgs
{
	struct Item { bool isString; cell number; std::string text; };
	std::vector<Item> items;
	PawnArgs& num(cell value) { items.push_back({ false, value, {} }); return *this; }
	PawnArgs& str(const std::string& value) { items.push_back({ true, 0, value }); return *this; }
	PawnArgs& append(const PawnArgs& other) { items.insert(items.end(), other.items.begin(), other.items.end()); return *this; }
};

class KookBridgeComponent final
	: public IComponent
	, public CoreEventHandler
	, public PawnEventHandler
{
public:
	PROVIDE_UID(0xCBE20CBC0FDDACB0);

	static KookBridgeComponent* getInstance();

	// IComponent
	StringView componentName() const override { return "kook-bridge"; }
	SemanticVersion componentVersion() const override;
	void onLoad(ICore* c) override;
	void onInit(IComponentList* components) override;
	void onReady() override;
	void onFree(IComponent* component) override { }
	void provideConfiguration(ILogger& logger, IEarlyConfig& config, bool defaults) override;
	void free() override;
	void reset() override;

	// CoreEventHandler
	void onTick(Microseconds elapsed, TimePoint now) override;

	// PawnEventHandler
	void onAmxLoad(IPawnScript& script) override;
	void onAmxUnload(IPawnScript& script) override;

	// SA-MP mode entry points.
	void start(const std::string& token, const std::string& channelId, const std::string& channelName);
	void onAmxLoad(AMX* amx);
	void onAmxUnload(AMX* amx);

	// Configuration + connection.
	bool connectBot(const std::string& token);
	bool requestDisconnect();
	bool isDisconnectPending() const { return disconnectRequested_; }

	ICore* getCore() const { return core_; }
	KookBot* bot() { return bot_.get(); }
	KookCache& cache() { return cache_; }
	IPawnComponent* pawnComponent() { return pawn_; }
	bool sampMode() const { return sampMode_; }

	std::string configuredToken() const { return configuredToken_; }
	std::string configuredChannelId() const { return configuredChannelId_; }
	// 0 disables batching; a positive value is the window in milliseconds.
	int batchIntervalMs() const { return batchRateLimited_ ? batchIntervalMs_ : 0; }

	// Event application: update cache, then dispatch KBR_On* to scripts.
	void applyEvent(const KookEvent& event);

	// Pawn callback dispatch helpers (natives.cpp uses them too).
	void dispatchArgs(const char* callback, const PawnArgs& args);
	void dispatchSimple(const char* callback);
	// Fetches the user profile first when it is missing from the cache, so
	// getters inside the callback resolve names (voice/member events carry ids only).
	void dispatchWithUser(const char* callback, const std::string& userId, const std::string& guildId, const PawnArgs& args);
	void dispatchMessageEvent(const char* callback, const std::string& messageId);
	void dispatchButtonClick(const std::string& messageId, const std::string& userId, const std::string& value);
	void dispatchActionFail(const std::string& action, int httpStatus, int kookCode, const std::string& message);
	// Global KBR_OnImageUploaded event: fires for every successful asset upload
	// (standalone and image-send chains alike); failures only hit OnActionFail.
	void dispatchImageUploaded(const std::string& filename, const std::string& url);

	// Handle registry: integer cell handles mapping to KOOK id strings.
	cell handleFor(const std::string& kind, const std::string& id);
	std::string idFor(const std::string& kind, cell handle);

	IPawnScript* findScriptWithCallback(const char* name, int* index);
	IPawnScript* scriptForAmx(AMX* amx);
	std::vector<IPawnScript*> scripts();

	~KookBridgeComponent();

private:
	static KookBridgeComponent* instance_;

	ICore* core_ = nullptr;
	IPawnComponent* pawn_ = nullptr;
	SampPawnComponent sampPawn_;
	bool sampMode_ = false;

	std::unique_ptr<KookBot> bot_;
	KookCache cache_;

	std::string configuredToken_;
	std::string configuredChannelId_;
	std::string configuredChannelName_;
	bool configurationLoaded_ = false;
	bool batchRateLimited_ = false;
	int batchIntervalMs_ = 5000;

	bool insideBotUpdate_ = false;
	bool disconnectRequested_ = false;
	std::vector<int> scriptsAwaitingReady_;

	std::unordered_map<std::string, cell> handleById_;
	std::unordered_map<cell, std::string> idByHandle_;
	cell nextHandle_ = 1;

	void loadConfiguration();
	void hydrate();           // REST cache fill after the websocket connects
	void hydrateGuild(const std::string& guildId); // channels + roles + members of one guild
	// Paginated hydration skeleton: fetch one page, store its entities, then
	// chain the next page from the completion until meta.page_total is reached.
	void hydratePaged(const char* action,
		std::function<KookHttp::Response(KookHttp&, const std::string&, int)> fetch,
		const std::string& guildId, int page,
		std::function<void(const KOOKJson&)> store);
	void wireBotHandlers();
	void deliverReadyToLateScripts();
	void performPendingDisconnect();
};

// Pushes args (in order), executes the named public, releases strings.
// Used by REST completion callbacks; runs on the game thread.
void kookInvokeCallback(IPawnScript& script, const char* name, const PawnArgs& args);
