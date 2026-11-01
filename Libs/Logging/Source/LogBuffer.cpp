// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Logging/LogBuffer.hpp"
#include <memory>
#include <quill/Frontend.h>
#include "RecentLogSink.hpp"

namespace Pbox
{
RecentLogSink::RecentLogSink(std::size_t lines)
    : capacity_{lines}
{}

void RecentLogSink::write_log(quill::MacroMetadata const * /*log_metadata*/,
                              std::uint64_t /*log_timestamp*/,
                              std::string_view /*thread_id*/,
                              std::string_view /*thread_name*/,
                              std::string const & /*process_id*/,
                              std::string_view /*logger_name*/,
                              quill::LogLevel /*log_level*/,
                              std::string_view /*log_level_description*/,
                              std::string_view /*log_level_short_code*/,
                              std::vector<std::pair<std::string, std::string>> const * /*named_args*/,
                              std::string_view /*log_message*/,
                              std::string_view log_statement)
{
    // The console's line ends in a line break, which a page shows on its own.
    while (log_statement.ends_with('\n'))
    {
        log_statement.remove_suffix(1);
    }
    const std::scoped_lock lock{mutex_};
    lines_.emplace_back(log_statement);
    if (lines_.size() > capacity_)
    {
        lines_.pop_front();
    }
}

void RecentLogSink::flush_sink()
{}

std::vector<std::string> RecentLogSink::lines() const
{
    const std::scoped_lock lock{mutex_};
    return {lines_.rbegin(), lines_.rend()};
}

std::vector<std::string> recentLogLines()
{
    // Why shared: quill owns its sinks this way, and the admin only borrows this one.
    // It is looked up the way the loggers look up theirs, because quill throws for a sink nobody made yet.
    const auto sink = std::dynamic_pointer_cast<RecentLogSink>(
        quill::Frontend::create_or_get_sink<RecentLogSink>(kRecentSinkName, kRecentLogLines));
    if (sink == nullptr)
    {
        return {};
    }
    return sink->lines();
}
} // namespace Pbox
