/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include "kook-json.hpp"
#include <map>
#include <string>
#include <vector>

// Pure KOOK gateway protocol state machine.  It never touches the network:
// the websocket transport feeds it frames and timer events, and executes the
// returned actions.  Everything is deterministic and unit-testable.
//
// KOOK gateway signalling ("s" field):
//   0 EVENT   - server pushes an event, ordered by the top-level "sn"
//   1 HELLO   - server handshake, must arrive within 6s of connect
//   2 PING    - client heartbeat, carries the latest sn
//   3 PONG    - server heartbeat reply, must arrive within 6s of ping
//   4 RESUME  - client session resume after reconnect, carries the latest sn
//   5 RECONNECT - server asks the client to reconnect (and resume)
//   6 RESUME ACK - server answer to RESUME

struct KookGatewayOutput
{
	std::vector<KOOKJson> events;   // event "d" payloads, in sn order
	bool sendPing = false;
	int pingSn = 0;
	bool sendResume = false;
	int resumeSn = 0;
	bool reconnect = false;  // close socket, reconnect (resume if possible)
	bool terminal = false;   // unrecoverable (bad token) - do not reconnect
	bool helloOk = false;    // fresh session established
	bool resumed = false;    // resume accepted
	std::string error;
};

class KookGatewaySession
{
public:
	void reset();          // full reset: forget session id and sn (fresh login)
	void resetConnection();// per-socket reset, keeps resumable session state

	bool canResume() const { return !sessionId_.empty(); }
	int latestSn() const { return maxSn_; }
	const std::string& sessionId() const { return sessionId_; }
	// Server RECONNECT (s=5): the session is invalid.  Drop sn, buffer and
	// session id - the next connect must be a fresh login (docs: 清空本地的
	// sn 计数, 清空本地消息队列, 重新获取 gateway).
	void invalidate() { reset(); }
	bool awaitingPong() const { return awaitingPong_; }
	void markPingSent() { awaitingPong_ = true; }

	KookGatewayOutput onFrame(const std::string& payload);
	KookGatewayOutput onHelloTimeout();
	KookGatewayOutput onPongTimeout();

private:
	std::string sessionId_;
	int maxSn_ = 0;
	bool awaitingPong_ = false;
	std::map<int, KOOKJson> reorderBuffer_;

	static constexpr size_t REORDER_CAP = 32;
	void flushBuffered(KookGatewayOutput& out);
};
