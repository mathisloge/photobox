// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

class QCoreApplication;

namespace Pbox::Ui
{
/// Installs the translation of the guest screens, so a number reads right in the guests' language.
void installGuestTranslation(QCoreApplication &app);
} // namespace Pbox::Ui
