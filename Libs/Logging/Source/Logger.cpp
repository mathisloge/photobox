// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Logging/Logger.hpp"
#include <cstdlib>
#include <mutex>
#include <string>
#include <utility>
#include <quill/Backend.h>
#include <quill/Frontend.h>
#include <quill/core/LogLevel.h>
#include <quill/sinks/ConsoleSink.h>
#include "Pbox/Logging/LogBuffer.hpp"
#include "RecentLogSink.hpp"
#include "StartLevel.hpp"

namespace Pbox
{
quill::LogLevel logLevelFrom(const char *wanted)
{
    if (wanted == nullptr)
    {
        return quill::LogLevel::Debug;
    }
    try
    {
        const auto level = quill::loglevel_from_string(wanted);
        // quill refuses Backtrace as a logger level, and None would hide even errors.
        if (level == quill::LogLevel::Backtrace or level == quill::LogLevel::None)
        {
            return quill::LogLevel::Debug;
        }
        return level;
    }
    catch (const std::exception &)
    {
        return quill::LogLevel::Debug;
    }
}

namespace
{
// Read once, so every logger starts at the same level.
quill::LogLevel startLevel()
{
    static const auto level = logLevelFrom(std::getenv("PHOTOBOX_LOG_LEVEL"));
    return level;
}
} // namespace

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
    logger->set_log_level(startLevel());
    return logger;
}
} // namespace Pbox
