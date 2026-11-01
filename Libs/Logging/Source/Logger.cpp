// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Logging/Logger.hpp"
#include <mutex>
#include <string>
#include <utility>
#include <quill/Backend.h>
#include <quill/Frontend.h>
#include <quill/sinks/ConsoleSink.h>
#include "Pbox/Logging/LogBuffer.hpp"
#include "RecentLogSink.hpp"

namespace Pbox
{
void setupLogging()
{
    static std::once_flag started;
    std::call_once(started, [] {
        quill::Backend::start();
        createLogger(kRootLogger);
    });
}

quill::Logger *createLogger(std::string_view name)
{
    const std::string logger_name{name};
    if (auto *existing = quill::Frontend::get_logger(logger_name); existing != nullptr)
    {
        // Returning early keeps a level that was changed at runtime.
        return existing;
    }
    auto console_sink = quill::Frontend::create_or_get_sink<quill::ConsoleSink>("console_sink");
    // The admin's log page reads the newest lines from here.
    auto recent_sink = quill::Frontend::create_or_get_sink<RecentLogSink>(kRecentSinkName, kRecentLogLines);
    auto *logger =
        quill::Frontend::create_or_get_logger(logger_name, {std::move(console_sink), std::move(recent_sink)});
    logger->set_log_level(quill::LogLevel::Debug);
    return logger;
}
} // namespace Pbox
