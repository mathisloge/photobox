// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <vector>
#include <Pbox/Settings/Settings.hpp>
#include <Pbox/Storage/EventStorage.hpp>
#include "Pbox/Box/DeviceStatus.hpp"

namespace Pbox
{
/**
 * The storage targets box.json asks for, each built by its kind.
 *
 * A target that cannot be built, for example because of an address it cannot
 * use, is left out, logged and listed, so it never costs the event folder or
 * the other targets.
 */
std::vector<NamedTarget> makeStorageTargets(const std::vector<StorageTargetSettings> &settings,
                                            std::vector<DeviceStatus> &left_out);
} // namespace Pbox
