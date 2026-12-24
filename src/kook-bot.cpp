/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "kook-bot.hpp"
#include "kook-log.hpp"
#include <unordered_map>

KookBot::KookBot() = default;

KookBot::~KookBot()
{
	disconnect();
}

bool KookBot::connect(const std::string& token)
{
	if (connected_ || token.empty()) return false;
	token_ = token;
	connected_ = true;
	ready_ = false;
	stopUpdate_ = false;
	workerStop_ = false;
	worker_ = std::thread([this] { workerMain(); });
	return true;
}

void KookBot::disconnect()
{
	connected_ = false;
	ready_ = false;
	stopUpdate_ = true;
	{
		std::lock_guard<std::mutex> lock(queueMutex_);
		workerStop_ = true;
		pending_.clear();
	}
	wake_.notify_all();
	if (worker_.joinable()) worker_.join();
	if (ws_) ws_->stop();
	ws_.reset();
	{
		std::lock_guard<std::mutex> lock(queueMutex_);
		completions_.clear();
	}
	botUser_ = KOOKJson();
	token_.clear();
}

void KookBot::submit(const std::string& action, RestTask task, RestDone done)
{
	submitDelayed(action, std::move(task), std::move(done), 0);
}

void KookBot::submitDelayed(const std::string& action, RestTask task, RestDone done, int delayMs)
{
	if (!connected_) return;
	{
		std::lock_guard<std::mutex> lock(queueMutex_);
		if (pending_.size() >= 8192) return; // drop with the queue full; failure surfaces as silence is worse, but unbounded growth is fatal
		RestItem item;
		item.action = action;
		item.task = std::move(task);
		item.done = std::move(done);
		if (delayMs > 0)
			item.eligibleAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(delayMs);
		// Opaque REST operations separate batches even after they finish.
		item.batchGroup = ++batchGroup_;
		pending_.push_back(std::move(item));
	}
	wake_.notify_one();
}

void KookBot::submitMessage(std::shared_ptr<BatchMessage> message, RestDone done)
{
	if (!connected_ || !message || message->channelId.empty() || message->text.empty() || message->text.size() > 2000) return;
	{
		std::lock_guard<std::mutex> lock(queueMutex_);
		if (pending_.size() >= 8192) return;
		RestItem item;
		item.action = "message:create";
		item.message = message;
		// The task reads the shared text at execution time, after any merges.
		item.task = [message](KookHttp& http)
		{ return http.messageCreate(message->channelId, message->text, message->type); };
		item.done = std::move(done);
		// Sends that cannot batch (interval 0) are barriers like other tasks.
		item.batchGroup = message->intervalMs > 0 ? batchGroup_ : ++batchGroup_;
		pending_.push_back(std::move(item));
	}
	wake_.notify_one();
}

void KookBot::mergeBatch(RestItem& first)
{
	// queueMutex_ is held by the caller.  Entries in the same batch group are
	// free of intervening barriers; other channels' messages are skipped
	// because channels are independent.  A same-channel message that cannot
	// join stops the scan - skipping it would reorder the channel.
	for (auto it = pending_.begin(); it != pending_.end();)
	{
		if (!it->message || it->batchGroup != first.batchGroup
			|| it->message->channelId != first.message->channelId
			|| it->message == first.message)
		{
			++it;
			continue;
		}
		if (it->message->type != first.message->type
			|| first.message->text.size() + 1 + it->message->text.size() > 2000) break;
		first.message->text += '\n';
		first.message->text += it->message->text;
		// Merged entries vanish with their completions: the combined send is a
		// single KOOK message, so caching/reporting once is the correct semantics.
		it = pending_.erase(it);
	}
}

void KookBot::workerMain()
{
	KookHttp http(token_);
	bootstrap();

	while (true)
	{
		RestItem item;
		{
			std::unique_lock<std::mutex> lock(queueMutex_);
			if (workerStop_) return;
			// Pick the first eligible item in queue order.  A deferred message
			// blocks later same-channel sends through channelWaits, so one
			// channel can never reorder or starve another.
			const auto now = std::chrono::steady_clock::now();
			std::unordered_map<std::string, std::chrono::steady_clock::time_point> channelWaits;
			size_t picked = pending_.size();
			std::chrono::steady_clock::time_point earliest = std::chrono::steady_clock::time_point::max();
			for (size_t i = 0; i < pending_.size(); ++i)
			{
				RestItem& entry = pending_[i];
				if (entry.message)
				{
					const auto wait = channelWaits.find(entry.message->channelId);
					if (wait != channelWaits.end())
					{
						// Inherit the wait and join the batch rather than
						// jumping ahead of the deferred message.
						entry.eligibleAt = std::max(entry.eligibleAt, wait->second);
						if (entry.message->intervalMs > 0) entry.batching = true;
					}
				}
				if (entry.eligibleAt <= now) { picked = i; break; }
				if (entry.message)
				{
					auto& slot = channelWaits[entry.message->channelId];
					slot = std::max(slot, entry.eligibleAt);
				}
				earliest = std::min(earliest, entry.eligibleAt);
			}
			if (picked == pending_.size())
			{
				if (pending_.empty()) wake_.wait(lock);
				else wake_.wait_until(lock, earliest);
				continue;
			}
			item = std::move(pending_[picked]);
			pending_.erase(pending_.begin() + picked);
			// The item is out of the queue: fold in any same-batch followers
			// before the text is frozen by execution.
			if (item.batching && item.message) mergeBatch(item);
		}

		try
		{
			KookHttp::Response response = item.task(http);
			if (response.rateLimited && item.retries < 3)
			{
				// 429 without a known bucket deadline: back off and retry.
				++item.retries;
				KOOKLogDebug(nullptr, item.action + " hit 429 rate limit, retrying (attempt " + std::to_string(item.retries) + ")");
				deferMessage(std::move(item), std::chrono::steady_clock::now() +
					std::chrono::milliseconds(static_cast<long long>((response.retryAfter > 0 ? response.retryAfter : 1.0) * 1000)));
				continue;
			}
			if (KOOKLogDebugEnabled())
			{
				KOOKLogDebug(nullptr, item.action + " -> http=" + std::to_string(response.httpStatus)
					+ " code=" + std::to_string(response.code) + (response.success() ? "" : " " + response.message));
			}
			std::lock_guard<std::mutex> lock(queueMutex_);
			completions_.emplace_back(item.action, std::make_pair(std::move(response), std::move(item.done)));
		}
		catch (const KookRestDeferred& deferred)
		{
			if (++item.retries < 100)
			{
				if (KOOKLogDebugEnabled())
				{
					const long long waitMs = std::chrono::duration_cast<std::chrono::milliseconds>(
						deferred.eligibleAt - std::chrono::steady_clock::now()).count();
					KOOKLogDebug(nullptr, item.action + " deferred " + std::to_string(waitMs) + "ms by rate-limit bucket");
				}
				deferMessage(std::move(item), deferred.eligibleAt);
			}
		}
		catch (...)
		{
			// A throwing task must never kill the worker.
		}
	}
}

// Requeues a deferred item at the front so submission order survives.
// The first deferral of a batchable send starts the batching window; later
// deferrals never restart it.
void KookBot::deferMessage(RestItem item, std::chrono::steady_clock::time_point eligibleAt)
{
	item.eligibleAt = eligibleAt;
	std::lock_guard<std::mutex> lock(queueMutex_);
	if (item.message && item.message->intervalMs > 0 && !item.batching)
	{
		item.batching = true;
		item.eligibleAt = std::max(item.eligibleAt, std::chrono::steady_clock::now()
			+ std::chrono::milliseconds(item.message->intervalMs));
	}
	pending_.push_front(std::move(item));
	if (pending_.front().batching) mergeBatch(pending_.front());
	wake_.notify_one();
}

void KookBot::submitBootstrap(const std::string& action, const std::string& label,
	RestTask task, int attempt, std::function<void(const KookHttp::Response&)> onSuccess, int delayMs)
{
	RestDone done = [this, action, label, task, attempt, onSuccess](const KookHttp::Response& response) mutable
	{
		if (response.success())
		{
			onSuccess(response);
			return;
		}
		// Transient failures heal themselves: DNS/timeout/reset are network
		// weather, 5xx is KOOK-side trouble, and a 429 reaching the completion
		// already exhausted the worker's own retries.  Everything else
		// (notably a rejected token) is terminal - retrying never succeeds.
		const bool transient = response.networkError || response.rateLimited || response.httpStatus >= 500;
		if (transient && connected_)
		{
			const int nextAttempt = attempt + 1;
			int backoff;
			if (nextAttempt == 1) backoff = 5000;
			else if (nextAttempt == 2) backoff = 15000;
			else if (nextAttempt == 3) backoff = 30000;
			else backoff = 60000; // cap: one small request per minute, recovers whenever the network does
			if (handlers_.onBootstrapRetry)
				handlers_.onBootstrapRetry(label, response.message, nextAttempt, backoff);
			submitBootstrap(action, label, std::move(task), nextAttempt, std::move(onSuccess), backoff);
			return;
		}
		fireRestFailure(action, response);
		if (handlers_.onTerminalFailure)
			handlers_.onTerminalFailure(label + " failed: " + response.message);
	};
	submitDelayed(action, std::move(task), std::move(done), delayMs);
}

void KookBot::bootstrap()
{
	// Runs on the worker thread as a queued chain so bootstrapping shares
	// the rate-limit machinery with everything else.
	submitBootstrap("bootstrap:user", "token check",
		[](KookHttp& http) { return http.getMe(); }, 0,
		[this](const KookHttp::Response& response)
	{
		botUser_ = response.data;
		submitBootstrap("bootstrap:gateway", "gateway lookup",
			[](KookHttp& http) { return http.getGateway(); }, 0,
			[this](const KookHttp::Response& gateway)
		{
			gatewayUrl_ = jsonString(gateway.data, "url");
			if (gatewayUrl_.empty())
			{
				if (handlers_.onTerminalFailure)
					handlers_.onTerminalFailure("gateway response had no url");
				return;
			}
			ws_ = std::make_unique<KookWebSocket>();
			if (!ws_->start(gatewayUrl_))
			{
				if (handlers_.onTerminalFailure)
					handlers_.onTerminalFailure("malformed gateway url");
				ws_.reset();
			}
		});
	});
}

void KookBot::fireRestFailure(const std::string& action, KookHttp::Response response)
{
	if (handlers_.onRestFailure) handlers_.onRestFailure(action, response);
}

void KookBot::update()
{
	if (stopUpdate_) return;

	// 1. REST completions.
	for (int budget = 64; budget-- > 0;)
	{
		std::pair<std::string, std::pair<KookHttp::Response, RestDone>> completion;
		{
			std::lock_guard<std::mutex> lock(queueMutex_);
			if (completions_.empty()) break;
			completion = std::move(completions_.front());
			completions_.pop_front();
		}
		try
		{
			if (completion.second.second) completion.second.second(completion.second.first);
		}
		catch (...)
		{
			// Completion handlers run game code; a failure must not escape into the tick.
		}
	}

	// 2. Websocket notifications.
	if (!ws_) return;
	for (int budget = 64; budget-- > 0;)
	{
		KookWebSocket::Notification note;
		if (!ws_->poll(note)) break;
		switch (note.type)
		{
		case KookWebSocket::Notification::Type::Connected:
		case KookWebSocket::Notification::Type::Resumed:
			if (!ready_)
			{
				ready_ = true;
				KOOKLogDebug(nullptr, note.type == KookWebSocket::Notification::Type::Connected
					? "gateway connected, session ready" : "gateway session resumed");
				if (handlers_.onReady) handlers_.onReady(botUser_);
			}
			break;
		case KookWebSocket::Notification::Type::Disconnected:
			KOOKLogDebug(nullptr, "gateway disconnected, will reconnect");
			if (ready_ && handlers_.onReconnecting) handlers_.onReconnecting();
			ready_ = false;
			break;
		case KookWebSocket::Notification::Type::TerminalFailure:
			KOOKLogDebug(nullptr, "gateway terminal failure: " + note.error);
			if (handlers_.onTerminalFailure) handlers_.onTerminalFailure(note.error);
			break;
		case KookWebSocket::Notification::Type::Event:
		{
			KookEvent event = parseKookEvent(note.payload);
			if (KOOKLogDebugEnabled())
			{
				const std::string raw = note.payload.dump();
				std::string preview = raw.substr(0, 200);
				if (raw.size() > 200) preview += "...";
				KOOKLogDebug(nullptr, "gateway event: " + preview);
			}
			if (event.kind != KookEventKind::Unknown && handlers_.onEvent)
				handlers_.onEvent(event, note.payload);
			break;
		}
		}
	}
}
