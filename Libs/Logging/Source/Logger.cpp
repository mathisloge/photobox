// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Logging/Logger.hpp"
#include <mutex>
#include <string>
#include <quill/Backend.h>
#include <quill/Frontend.h>
#include <quill/sinks/ConsoleSink.h>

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
    auto console_sink = quill::Frontend::create_or_get_sink<quill::ConsoleSink>("console_sink");
    auto *logger = quill::Frontend::create_or_get_logger(std::string{name}, std::move(console_sink));
    logger->set_log_level(quill::LogLevel::Debug);
    return logger;
}
} // namespace Pbox
