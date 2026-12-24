/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#include "kook-websocket.hpp"
#include "kook-gateway-session.hpp"
#include "kook-tls.hpp"
#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/asio/ssl/host_name_verification.hpp>
#include <openssl/ssl.h>
#include <functional>
#include <atomic>
#include <thread>
#include <vector>
#include <algorithm>

namespace
{
namespace net = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
namespace ssl = net::ssl;
using tcp = net::ip::tcp;

struct WsUrl
{
	std::string host;
	std::string port = "443";
	std::string target = "/";
	bool valid = false;
};

WsUrl parseWssUrl(const std::string& url)
{
	WsUrl out;
	if (url.rfind("wss://", 0) != 0) return out;
	std::string rest = url.substr(6);
	const auto slash = rest.find('/');
	std::string authority = slash == std::string::npos ? rest : rest.substr(0, slash);
	out.target = slash == std::string::npos ? "/" : rest.substr(slash);
	const auto colon = authority.rfind(':');
	if (colon != std::string::npos && authority.find(']') == std::string::npos)
	{
		out.host = authority.substr(0, colon);
		out.port = authority.substr(colon + 1);
	}
	else out.host = authority;
	out.valid = !out.host.empty();
	return out;
}
}

struct KookWebSocket::Impl
{
	net::io_context io;
	ssl::context context { ssl::context::tlsv12_client };
	std::unique_ptr<beast::websocket::stream<beast::ssl_stream<beast::tcp_stream>>> ws;
	std::unique_ptr<tcp::resolver> resolver;
	std::unique_ptr<net::steady_timer> helloTimer, pingTimer, pongTimer, reconnectTimer;
	beast::flat_buffer buffer;

	KookGatewaySession session;
	std::thread thread;
	WsUrl url;
	std::string connectTarget_;
	bool stopping = false;
	bool connected = false;
	int backoffSeconds = 1;

	std::mutex queueMutex;
	std::deque<Notification> notifications;

	Impl()
	{
		KOOKTLS::configureCertificateVerification(context);
		context.set_verify_mode(ssl::verify_peer);
	}

	void push(Notification::Type type, KOOKJson payload = {}, const std::string& error = std::string())
	{
		Notification n;
		n.type = type;
		n.payload = std::move(payload);
		n.error = error;
		std::lock_guard<std::mutex> lock(queueMutex);
		notifications.push_back(std::move(n));
	}

	void post(const std::function<void()>& fn) { net::post(io, fn); }

	void connect()
	{
		if (stopping) return;
		session.resetConnection();
		// Docs: resume by appending resume=1&sn&session_id to the gateway url
		// when reconnecting.  The {"s":4} frame is only for live connections.
		std::string target = url.target;
		if (session.canResume())
		{
			target += (target.find('?') == std::string::npos ? "?" : "&");
			target += "resume=1&sn=" + std::to_string(session.latestSn()) +
				"&session_id=" + session.sessionId();
		}
		connectTarget_ = target;
		resolver = std::make_unique<tcp::resolver>(io);
		ws = std::make_unique<beast::websocket::stream<beast::ssl_stream<beast::tcp_stream>>>(io, context);
		if (!SSL_set_tlsext_host_name(ws->next_layer().native_handle(), url.host.c_str()))
		{
			scheduleReconnect();
			return;
		}
		auto self = this;
		resolver->async_resolve(url.host, url.port, [self](beast::error_code ec, tcp::resolver::results_type results)
		{
			if (ec || self->stopping) { if (!self->stopping) self->scheduleReconnect(); return; }
			beast::get_lowest_layer(*self->ws).async_connect(results,
				[self](beast::error_code ec, const tcp::endpoint&)
			{
				if (ec || self->stopping) { if (!self->stopping) self->scheduleReconnect(); return; }
				self->ws->next_layer().set_verify_callback(ssl::host_name_verification(self->url.host));
				self->ws->next_layer().async_handshake(ssl::stream_base::client,
					[self](beast::error_code ec)
				{
					if (ec || self->stopping) { if (!self->stopping) self->scheduleReconnect(); return; }
					self->ws->set_option(beast::websocket::stream_base::timeout::suggested(beast::role_type::client));
					self->ws->async_handshake(self->url.host, self->connectTarget_, [self](beast::error_code ec)
					{
						if (ec || self->stopping) { if (!self->stopping) self->scheduleReconnect(); return; }
						self->onOpen();
					});
				});
			});
		});
	}

	void onOpen()
	{
		connected = true;
		backoffSeconds = 1;
		// HELLO must arrive within 6 seconds even when resuming.
		helloTimer = std::make_unique<net::steady_timer>(io);
		helloTimer->expires_after(std::chrono::seconds(6));
		auto self = this;
		helloTimer->async_wait([self](beast::error_code ec)
		{
			if (ec || self->stopping) return;
			self->apply(self->session.onHelloTimeout());
		});
		read();
	}

	void read()
	{
		auto self = this;
		ws->async_read(buffer, [self](beast::error_code ec, size_t)
		{
			if (self->stopping) return;
			if (ec)
			{
				self->connected = false;
				self->push(Notification::Type::Disconnected, {}, ec.message());
				self->scheduleReconnect();
				return;
			}
			const std::string payload = beast::buffers_to_string(self->buffer.data());
			self->buffer.consume(self->buffer.size());
			self->apply(self->session.onFrame(payload));
			if (!self->stopping && self->connected) self->read();
		});
	}

	bool writing = false;

	void sendText(const std::string& text)
	{
		// All sends happen inside io handlers, so the socket is never shared.
		writing = true;
		auto self = this;
		ws->async_write(net::buffer(text), [self](beast::error_code, size_t) { self->writing = false; });
	}

	// Beast allows only one write-side operation at a time, so the shutdown
	// close frame must wait for any in-flight ping write to finish.  Runs
	// entirely on the io thread; re-posts itself while a write is pending.
	void closeWhenIdle(std::shared_ptr<std::atomic<bool>> done)
	{
		if (!ws) { done->store(true); return; }
		if (writing)
		{
			auto self = this;
			post([self, done] { self->closeWhenIdle(done); });
			return;
		}
		ws->async_close(beast::websocket::close_code::normal,
			[done](beast::error_code) { done->store(true); });
	}

	void sendPing()
	{
		const int sn = session.latestSn();
		sendText(std::string("{\"s\":2,\"sn\":") + std::to_string(sn) + "}");
		session.markPingSent();
		pongTimer = std::make_unique<net::steady_timer>(io);
		pongTimer->expires_after(std::chrono::seconds(6));
		auto self = this;
		pongTimer->async_wait([self](beast::error_code ec)
		{
			if (ec || self->stopping) return;
			if (self->session.awaitingPong()) self->apply(self->session.onPongTimeout());
		});
	}

	void sendResume()
	{
		sendText(std::string("{\"s\":4,\"sn\":") + std::to_string(session.latestSn()) + "}");
	}

	void schedulePing()
	{
		pingTimer = std::make_unique<net::steady_timer>(io);
		pingTimer->expires_after(std::chrono::seconds(30));
		auto self = this;
		pingTimer->async_wait([self](beast::error_code ec)
		{
			if (ec || self->stopping || !self->connected) return;
			self->sendPing();
			self->schedulePing();
		});
	}

	void scheduleReconnect()
	{
		if (stopping) return;
		connected = false;
		if (ws)
		{
			beast::error_code ignored;
			beast::get_lowest_layer(*ws).socket().close(ignored);
		}
		reconnectTimer = std::make_unique<net::steady_timer>(io);
		reconnectTimer->expires_after(std::chrono::seconds(backoffSeconds));
		auto self = this;
		reconnectTimer->async_wait([self](beast::error_code ec)
		{
			if (ec || self->stopping) return;
			self->connect();
		});
		backoffSeconds = std::min(backoffSeconds * 2, 60); // docs cap at 60s
	}

	void apply(const KookGatewayOutput& out)
	{
		for (const auto& event : out.events)
			push(Notification::Type::Event, event);
		if (out.helloOk)
		{
			if (helloTimer) helloTimer->cancel();
			push(Notification::Type::Connected);
			schedulePing();
		}
		if (out.resumed)
		{
			if (helloTimer) helloTimer->cancel();
			push(Notification::Type::Resumed);
		}
		if (out.sendPing) sendPing();
		if (out.sendResume) sendResume();
		if (out.terminal)
		{
			stopping = true;
			push(Notification::Type::TerminalFailure, {}, out.error);
			closeSocket();
		}
		else if (out.reconnect)
		{
			scheduleReconnect();
		}
	}

	void closeSocket()
	{
		if (!ws) return;
		beast::error_code ignored;
		beast::get_lowest_layer(*ws).socket().close(ignored);
	}

	void run()
	{
		connect();
		io.run();
	}
};

KookWebSocket::KookWebSocket()
	: impl_(std::make_unique<Impl>())
{
}

KookWebSocket::~KookWebSocket()
{
	stop();
}

bool KookWebSocket::start(const std::string& url)
{
	impl_->url = parseWssUrl(url);
	if (!impl_->url.valid) return false;
	impl_->session.reset();
	impl_->stopping = false;
	impl_->thread = std::thread([impl = impl_.get()] { impl->run(); });
	return true;
}

void KookWebSocket::stop()
{
	if (!impl_) return;
	impl_->stopping = true;
	// Graceful close: without a close frame KOOK only notices the dead session
	// after the ping timeout (30-90s), leaving the bot visibly "online" after
	// the game server shut down.  Post the close handshake onto the io thread
	// and give it a bounded moment to flush before tearing everything down.
	if (impl_->ws && impl_->connected)
	{
		auto closeDone = std::make_shared<std::atomic<bool>>(false);
		net::post(impl_->io, [impl = impl_.get(), closeDone] { impl->closeWhenIdle(closeDone); });
		for (int i = 0; i < 200 && !closeDone->load(); ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	impl_->io.stop();
	impl_->closeSocket();
	if (impl_->thread.joinable()) impl_->thread.join();
}

bool KookWebSocket::running() const
{
	return impl_ && impl_->thread.joinable() && !impl_->stopping;
}

bool KookWebSocket::poll(Notification& out)
{
	std::lock_guard<std::mutex> lock(impl_->queueMutex);
	if (impl_->notifications.empty()) return false;
	out = std::move(impl_->notifications.front());
	impl_->notifications.pop_front();
	return true;
}
