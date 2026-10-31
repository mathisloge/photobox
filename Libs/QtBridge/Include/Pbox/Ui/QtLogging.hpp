// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace Pbox::Ui
{
/// Sends Qt's own warnings and errors to the same log as the rest of the app.
void installQtMessageHandler();
} // namespace Pbox::Ui
