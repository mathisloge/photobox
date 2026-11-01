// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <quill/core/LogLevel.h>

namespace Pbox
{
/// The level a PHOTOBOX_LOG_LEVEL value asks for. Nothing or an unknown name gives debug, so a typo never stops the
/// box.
quill::LogLevel logLevelFrom(const char *wanted);
} // namespace Pbox
