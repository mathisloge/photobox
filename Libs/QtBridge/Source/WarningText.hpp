// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QString>
#include <Pbox/Core/GuestWarning.hpp>

namespace Pbox::Ui
{
/**
 * The text of a warning, translated and with its values filled in.
 *
 * Each %1 to %9 becomes the matching value in one pass, so a value that contains "%2" stays as it is. Numbers read
 * German, with a decimal comma and one decimal, whatever the system locale.
 */
QString warningText(const GuestWarning &warning);

/// The same for a single text, such as a warning's staff hint.
QString warningText(const WarningText &text);
} // namespace Pbox::Ui
