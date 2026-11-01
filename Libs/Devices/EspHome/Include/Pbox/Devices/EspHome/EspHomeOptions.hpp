// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <string>

namespace Pbox
{
/// How the box talks to one ESPHome device over its web server.
struct EspHomeOptions
{
    /// Such as "http://photobox-trigger-1.local". ESPHome's web server only speaks http.
    std::string url;
    /// ESPHome sends a ping every few seconds, so a stream that stays silent this long is dead.
    std::chrono::milliseconds stall_timeout{15'000};
    /// How long to wait before the first reconnect. Every further failure doubles it.
    std::chrono::milliseconds first_retry{500};
    /// The longest wait between two reconnects.
    std::chrono::milliseconds max_retry{5'000};
    /// How long a name lookup, a connect, a request or an answer's header may take before it is given up.
    std::chrono::milliseconds request_timeout{5'000};
};
} // namespace Pbox
