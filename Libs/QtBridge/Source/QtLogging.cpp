// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/QtLogging.hpp"
#include <QString>
#include <QtLogging>
#include <Pbox/Logging/Logger.hpp>

DEFINE_LOGGER(qt);

namespace Pbox::Ui
{
namespace
{
quill::LogLevel toLevel(QtMsgType type)
{
    switch (type)
    {
    case QtDebugMsg:
        return quill::LogLevel::Debug;
    case QtInfoMsg:
        return quill::LogLevel::Info;
    case QtWarningMsg:
        return quill::LogLevel::Warning;
    case QtCriticalMsg:
        return quill::LogLevel::Error;
    case QtFatalMsg:
        return quill::LogLevel::Critical;
    }
    return quill::LogLevel::Info;
}

void forward(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    LOG_RUNTIME_METADATA(
        logger_qt(), toLevel(type), context.file, context.line, context.function, "{}", message.toStdString());
    if (type == QtFatalMsg)
    {
        // Qt aborts right after this returns, so the message must be written now.
        logger_qt()->flush_log();
    }
}
} // namespace

void installQtMessageHandler()
{
    qInstallMessageHandler(forward);
}
} // namespace Pbox::Ui
