// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string_view>
#include <quill/LogMacros.h>
#include <quill/Logger.h>

namespace Pbox
{
/// Name of the logger used when a message belongs to no particular component.
inline constexpr std::string_view kRootLogger{"general"};

/**
 * Starts the logging backend.
 *
 * Call it once early in main. Calling it again is harmless, which keeps tests
 * free to set up logging on their own.
 */
void setupLogging();

/**
 * Returns the logger for a component, creating it on first use.
 *
 * Every component shares the same console output, so the name is what tells
 * log lines apart. Loggers start at debug. PHOTOBOX_LOG_LEVEL sets another
 * level, such as "trace_l1" to see the trace lines that follow a problem
 * step by step. An unknown name keeps debug.
 */
quill::Logger *createLogger(std::string_view name);
} // namespace Pbox

/// Defines a file-local `logger_<name>()` accessor that creates its logger lazily.
#define DEFINE_LOGGER(name)                                                                                            \
    namespace                                                                                                          \
    {                                                                                                                  \
    quill::Logger *logger_##name()                                                                                     \
    {                                                                                                                  \
        static auto *name##_logger = ::Pbox::createLogger(#name);                                                      \
        return name##_logger;                                                                                          \
    }                                                                                                                  \
    }
