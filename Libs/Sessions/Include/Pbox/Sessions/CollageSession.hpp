// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <vector>
#include <Pbox/Collage/CollageTemplate.hpp>
#include <Pbox/Core/CaptureMode.hpp>
#include <Pbox/Core/Session.hpp>
#include <Pbox/Sessions/Presenter.hpp>

namespace Pbox
{
/// Everything a collage session needs, prepared before it starts.
struct CollagePlan
{
    CollageTemplate collage;
    /// The slots in the order the photos are taken.
    std::vector<CollageSlot> slots;
    CaptureMode capture{CaptureMode::Automatic};
    /// How long each photo stays big before the next one.
    std::chrono::seconds shot_preview_duration{2};
    /// How long a manual collage waits for the next press before it ends.
    std::chrono::seconds next_shot_timeout{60};
    /// How the finished collage is offered for printing.
    PrintRules print{};
};

/**
 * A session that takes one photo per slot and renders them into the template.
 *
 * A photo that fails is taken once more, so guests do not lose the ones they
 * already took. Only slot-sized photos are kept, never the camera originals.
 */
SessionFactory collageSession(CollagePlan plan);
} // namespace Pbox
