// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <Pbox/Core/Printer.hpp>
#include <cups/cups.h>

namespace Pbox::Cups
{
/// The admin's view of one CUPS size, labelled in whole millimetres. The options are filled in by the caller.
PaperSize paperSizeFrom(const cups_size_t &size, bool borderless);
} // namespace Pbox::Cups
