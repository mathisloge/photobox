// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <chrono>
#include <expected>
#include <memory>
#include <stop_token>
#include <string>
#include <string_view>
#include <cups/cups.h>
#include "Handles.hpp"

/**
 * @file
 * Reaching a printer, shared by printing, by the health check and by listing its paper sizes.
 */

namespace Pbox::Cups
{
/// Anything with "://" is an IPP address, everything else a CUPS queue name.
inline bool isAddress(std::string_view destination)
{
    return destination.contains("://");
}

/// libcups gives no text at all when a call was cancelled, for example by a shutdown.
std::string lastCupsError();

/// "The printer 'x' <step>: <what libcups said>", for the log and the admin.
std::string reasonFor(std::string_view destination, std::string_view step);

/// Throws reasonFor() as a std::runtime_error.
[[noreturn]] void fail(std::string_view destination, std::string_view step);

/// libcups takes a plain int to cancel a wait. A std::stop_callback with this sets that int.
struct CancelOnStop
{
    int *flag;

    void operator()() const noexcept
    {
        // Only this write can be atomic, because libcups reads the plain int as it is. An aligned int written in one
        // store is seen whole by its next read.
        std::atomic_ref<int>{*flag}.store(1);
    }
};
static_assert(std::atomic_ref<int>::is_always_lock_free);

/**
 * An open connection to a printer, a CUPS queue or an IPP address.
 *
 * libcups keeps waiting on a printer that does not answer. The connection
 * owns everything libcups asks while it waits, so nothing it calls back into
 * can be gone. A wait ends after the timeout, or within a second once the
 * stop token asks for it, so a shutdown or a stopped job never waits for a
 * slow printer.
 */
class Connection
{
  public:
    /// The connection, or the printer's reason why it cannot be reached. Blocks for up to the timeout.
    static std::expected<Connection, std::string> open(const std::string &destination,
                                                       std::chrono::milliseconds timeout,
                                                       std::stop_token stop = {});

    Connection(const Connection &) = delete;
    Connection &operator=(const Connection &) = delete;
    Connection(Connection &&) noexcept;
    // An assignment would drop the old wait before the old connection that still asks it.
    Connection &operator=(Connection &&) = delete;
    ~Connection();

    http_t *http() const noexcept;
    cups_dest_t *dest() const noexcept;
    /// The path requests to this printer go to.
    const std::string &resource() const noexcept;
    /// True once the stop token asked for it, so a stop can be told from a failure. False after a move.
    bool stopped() const noexcept;

  private:
    struct Wait;

    Connection(std::unique_ptr<Wait> wait, Dest dest, Http http, std::string resource);

    // First, so it goes last. On the heap, so libcups keeps its address when the connection moves.
    std::unique_ptr<Wait> wait_;
    Dest dest_;
    Http http_;
    std::string resource_;
};
} // namespace Pbox::Cups
