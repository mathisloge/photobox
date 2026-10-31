// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Sessions/SingleSession.hpp>

namespace Pbox::Testing
{
/// Makes every listed session without a type a single-photo session, which is what most tests want.
inline PhotoboxConfig withSingleSessions(PhotoboxConfig config)
{
    for (const auto &session : config.sessions)
    {
        config.session_types.try_emplace(session.id, singleSession());
    }
    return config;
}
} // namespace Pbox::Testing
