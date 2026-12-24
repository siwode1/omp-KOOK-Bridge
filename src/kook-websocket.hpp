/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include "kook-json.hpp"
#include <deque>
#include <memory>
#include <mutex>
#include <string>

// Boost.Asio/Beast adapter around KookGatewaySession.  All protocol decisions
// live in the session; this class only moves bytes, runs timers and applies
// the session's outputs.  Everything it produces for the game thread goes
// through poll(): no game code ever runs on the network thread.

class KookWebSocket
{
public:
	struct Notification
	{
		enum class Type { Event, Connected, Resumed, Disconnected, TerminalFailure };
		Type type = Type::Disconnected;
		KOOKJson payload;     // event "d" object for Type::Event
		std::string error;
	};

	KookWebSocket();
	~KookWebSocket();

	// url is the wss:// address returned by /gateway/index?compress=0.
	// Returns false immediately only when the url is malformed.
	bool start(const std::string& url);
	void stop();
	bool running() const;

	// Game thread: dequeue notifications.  Returns false when empty.
	bool poll(Notification& out);

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};
