// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string_view>
#include "Pbox/Devices/GPhoto2/Device.hpp"
#include <gphoto2/gphoto2-widget.h>

namespace Pbox::GPhoto2::Detail
{
/// Throws Error for widget types that hold no setting, like sections.
Widget toWidget(CameraWidget *widget);

/// Checks the value against the widget's kind first. Throws std::invalid_argument.
void assignValue(CameraWidget *widget, std::string_view value);
} // namespace Pbox::GPhoto2::Detail
