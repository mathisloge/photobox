// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Core/Buzzer.hpp>
#include <Pbox/Core/CameraLight.hpp>
#include <Pbox/Settings/Settings.hpp>

namespace Pbox
{
/// The buzzers and the light ring box.json asks for.
struct Peripherals
{
    /// Each with the id that sessions name it by.
    std::vector<std::pair<std::string, std::unique_ptr<Buzzer>>> buzzers;
    /// Null when box.json lists none, or when it could not be built.
    std::unique_ptr<CameraLight> camera_light;
};

/**
 * Builds every device box.json lists, each by its kind.
 *
 * A device that cannot be built, for example because of an address it cannot
 * use, is left out and logged, so it never stops the box. Only the first
 * camera light is used.
 */
Peripherals makePeripherals(const std::vector<EspHomeSettings> &settings);
} // namespace Pbox
