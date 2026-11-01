// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <quill/sinks/Sink.h>

namespace Pbox
{
/// The name quill knows the sink by.
inline constexpr auto kRecentSinkName = "recent_sink";

/// Keeps the newest log lines in memory for the admin's log page.
class RecentLogSink final : public quill::Sink
{
  public:
    explicit RecentLogSink(std::size_t lines);

    void write_log(quill::MacroMetadata const *log_metadata,
                   std::uint64_t log_timestamp,
                   std::string_view thread_id,
                   std::string_view thread_name,
                   std::string const &process_id,
                   std::string_view logger_name,
                   quill::LogLevel log_level,
                   std::string_view log_level_description,
                   std::string_view log_level_short_code,
                   std::vector<std::pair<std::string, std::string>> const *named_args,
                   std::string_view log_message,
                   std::string_view log_statement) override;
    void flush_sink() override;

    /// Newest first.
    std::vector<std::string> lines() const;

  private:
    std::size_t capacity_;
    mutable std::mutex mutex_;
    std::deque<std::string> lines_;
};
} // namespace Pbox
