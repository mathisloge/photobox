// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "WarningBoard.hpp"

namespace Pbox
{
/// A device that may ask guests to tell the staff about something.
class WarningSource
{
  public:
    /**
     * Takes the channel to show warnings through, and hands back the one it had.
     *
     * The device publishes its current set into a new channel at once, then
     * every change. A closed channel shows nothing. Safe from any thread.
     *
     * A device publishes while it holds the lock that guards its channel, so a
     * channel it handed back never hears a later set. The default has nothing
     * to tell, so it keeps nothing.
     */
    virtual WarningChannel useWarningChannel(WarningChannel channel)
    {
        // Dropped here, so whatever it showed goes.
        channel = WarningChannel{};
        return {};
    }

  protected:
    ~WarningSource() = default;
};
} // namespace Pbox
