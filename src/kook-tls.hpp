/*
 *  KOOK Bridge for open.mp
 *  Copyright (c) 2026 Neufox
 */

#pragma once

#include <boost/asio/ssl/context.hpp>

namespace KOOKTLS
{
void configureCertificateVerification(boost::asio::ssl::context& context);
}
