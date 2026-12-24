/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include "kook-http.hpp"
#include "kook-event-parser.hpp"
#include "kook-websocket.hpp"
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <atomic>

// Session orchestrator.  Owns the REST worker thread and the websocket
// transport, and exposes a single update() pump for the game thread.
// Network threads never touch game state: REST completions and gateway
// events are queued and drained by update() with a budget, so bursts can
// never stall the server tick.

class KookBot
{
public:
	using RestTask = std::function<KookHttp::Response(KookHttp&)>;
	using RestDone = std::function<void(const KookHttp::Response&)>;

	struct Handlers
	{
		// All handlers run on the game thread inside update().
		std::function<void(const KOOKJson& me)> onReady;          // websocket up, bot identity known
		std::function<void()> onReconnecting;
		std::function<void(const std::string& error)> onTerminalFailure;
		// Transient bootstrap failure (DNS, timeout, 5xx) being retried with
		// backoff: attempt is the 1-based retry number about to be scheduled.
		std::function<void(const std::string& action, const std::string& error, int attempt, int delayMs)> onBootstrapRetry;
		std::function<void(const KookEvent& event, const KOOKJson& raw)> onEvent;
		std::function<void(const std::string& action, const KookHttp::Response& response)> onRestFailure;
	};

	KookBot();
	~KookBot();

	bool connect(const std::string& token);
	void disconnect();
	bool connected() const { return connected_; }
	bool ready() const { return ready_; }
	const std::string& token() const { return token_; }

	void setHandlers(Handlers handlers) { handlers_ = std::move(handlers); }

	// Queue a REST operation.  action is a short label for error reporting.
	void submit(const std::string& action, RestTask task, RestDone done);

	// Shared mutable text of a batchable send: the worker rewrites it when
	// merging, and the task reads it only at execution time.  Public so the
	// submitter can read the final merged text in the completion.
	struct BatchMessage
	{
		std::string channelId;
		std::string text;
		int type = 9;
		int intervalMs = 0;
	};

	// Queue a plain text channel message.  When intervalMs is positive the
	// send opts into rate-limit batching: once deferred, pending same-channel
	// texts are joined with newlines (2000 UTF-8 byte cap) instead of firing
	// one request each.  Batched sends never carry user callbacks - merged
	// messages could not report individual results.
	void submitMessage(std::shared_ptr<BatchMessage> message, RestDone done);

	// Game thread pump.  Drains at most 64 completions and 64 notifications.
	void update();

	const KOOKJson& botUser() const { return botUser_; }

private:
	struct RestItem
	{
		std::string action;
		RestTask task;
		RestDone done;
		std::chrono::steady_clock::time_point eligibleAt {};
		int retries = 0;
		std::shared_ptr<BatchMessage> message;
		bool batching = false;
		size_t batchGroup = 0;
	};

	std::string token_;
	Handlers handlers_;

	std::mutex queueMutex_;
	std::deque<RestItem> pending_;
	std::deque<std::pair<std::string, std::pair<KookHttp::Response, RestDone>>> completions_;
	std::condition_variable wake_;
	std::thread worker_;
	bool workerStop_ = false;
	size_t batchGroup_ = 0;

	std::unique_ptr<KookWebSocket> ws_;
	std::atomic<bool> connected_ { false };
	bool ready_ = false;
	bool stopUpdate_ = false;
	KOOKJson botUser_;
	std::string gatewayUrl_;

	void workerMain();
	void submitDelayed(const std::string& action, RestTask task, RestDone done, int delayMs);
	void bootstrap(); // runs on worker: /user/me then /gateway/index
	// One bootstrap step with self-healing retry.  Transient failures
	// (network error, 5xx, exhausted 429s) reschedule with capped backoff -
	// a startup-time network hiccup must not kill the bot permanently.
	// Genuine rejections (bad token etc.) stay terminal.
	void submitBootstrap(const std::string& action, const std::string& label,
		RestTask task, int attempt, std::function<void(const KookHttp::Response&)> onSuccess, int delayMs = 0);
	void fireRestFailure(const std::string& action, KookHttp::Response response);
	// Fold later same-channel batchable sends into `first`.  Runs with
	// queueMutex_ held; non-message tasks and callback sends are barriers
	// because they advance the batch group at enqueue time.
	void mergeBatch(RestItem& first);
	// Requeue a deferred item, starting the batching window when eligible.
	void deferMessage(RestItem item, std::chrono::steady_clock::time_point eligibleAt);
};
