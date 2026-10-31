// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Scheduler.hpp"

namespace Pbox
{
/**
 * Where core components run their work.
 *
 * Core state is only touched on `core`, which is a single thread, so the core
 * needs no locks. Anything that blocks or takes long, like decoding or talking
 * to hardware, goes to `workers` and reports back to `core`.
 */
struct Runtime
{
    ExecutorScheduler core;
    ExecutorScheduler workers;
};
} // namespace Pbox
