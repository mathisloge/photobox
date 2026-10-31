// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <Pbox/Core/Session.hpp>
#include <Pbox/Sessions/Presenter.hpp>

namespace Pbox
{
/// A session that takes one photo and offers prints of the camera's original.
SessionFactory singleSession(PrintRules print = {});
} // namespace Pbox
