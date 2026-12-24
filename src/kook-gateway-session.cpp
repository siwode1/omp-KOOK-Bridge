/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "kook-gateway-session.hpp"

void KookGatewaySession::reset()
{
	sessionId_.clear();
	maxSn_ = 0;
	resetConnection();
}

void KookGatewaySession::resetConnection()
{
	awaitingPong_ = false;
	reorderBuffer_.clear();
}

void KookGatewaySession::flushBuffered(KookGatewayOutput& out)
{
	// Deliver consecutive buffered events.  Gaps are tolerated once the
	// buffer hits its cap: a lost event must not stall the stream forever.
	while (!reorderBuffer_.empty())
	{
		const auto first = reorderBuffer_.begin();
		if (first->first <= maxSn_)
		{
			reorderBuffer_.erase(first); // duplicate that arrived late
			continue;
		}
		if (first->first != maxSn_ + 1 && reorderBuffer_.size() < REORDER_CAP) break;
		maxSn_ = first->first;
		out.events.push_back(first->second);
		reorderBuffer_.erase(first);
	}
}

KookGatewayOutput KookGatewaySession::onFrame(const std::string& payload)
{
	KookGatewayOutput out;
	KOOKJson frame;
	try { frame = KOOKJson::parse(payload); }
	catch (...) { return out; } // garbage frames are ignored, never fatal
	if (!frame.is_object()) return out;

	const int signal = jsonInt(frame, "s", -1);
	switch (signal)
	{
	case 0: // EVENT
	{
		const auto snIt = frame.find("sn");
		const auto dIt = frame.find("d");
		if (snIt == frame.end() || !snIt->is_number() || dIt == frame.end() || !dIt->is_object())
			return out;
		const int sn = snIt->get<int>();
		if (sn <= maxSn_) return out; // duplicate after resume
		if (sn == maxSn_ + 1 || reorderBuffer_.empty())
		{
			if (sn == maxSn_ + 1)
			{
				maxSn_ = sn;
				out.events.push_back(*dIt);
				flushBuffered(out);
			}
			else
			{
				reorderBuffer_[sn] = *dIt;
				flushBuffered(out);
			}
		}
		else
		{
			reorderBuffer_[sn] = *dIt;
		}
		return out;
	}
	case 1: // HELLO
	{
		const auto dIt = frame.find("d");
		const int code = dIt != frame.end() && dIt->is_object() ? jsonInt(*dIt, "code", -1) : -1;
		if (code == 0)
		{
			sessionId_ = dIt->is_object() ? jsonString(*dIt, "session_id") : std::string();
			out.helloOk = true;
		}
		else
		{
			out.terminal = true;
			out.error = "gateway HELLO failed with code " + std::to_string(code) +
				" (check the bot token)";
		}
		return out;
	}
	case 3: // PONG
		awaitingPong_ = false;
		return out;
	case 5: // RECONNECT: the session is invalid (docs: clear sn and buffers,
		// re-fetch the gateway).  Resume failure codes 40106/40107/40108 also
		// arrive as s=5, so this covers rejected resumes too.
		invalidate();
		out.reconnect = true;
		return out;
	case 6: // RESUME ACK: arrival itself means success; offline messages were
		// replayed before it.  There is no code field in this frame.
		{
			const auto dIt6 = frame.find("d");
			if (dIt6 != frame.end() && dIt6->is_object())
			{
				const std::string id = jsonString(*dIt6, "session_id");
				if (!id.empty()) sessionId_ = id;
			}
		}
		out.resumed = true;
		return out;
	default:
		return out;
	}
}

KookGatewayOutput KookGatewaySession::onHelloTimeout()
{
	KookGatewayOutput out;
	out.reconnect = true;
	out.error = "gateway HELLO did not arrive within 6 seconds";
	return out;
}

KookGatewayOutput KookGatewaySession::onPongTimeout()
{
	KookGatewayOutput out;
	out.reconnect = true;
	out.error = "gateway PONG did not arrive within 6 seconds";
	return out;
}
