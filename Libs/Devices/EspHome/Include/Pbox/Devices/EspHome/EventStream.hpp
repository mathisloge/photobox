// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Pbox
{
/// One entity's new state, as an ESPHome device reports it.
struct StateEvent
{
    /// "domain/entity name", or the older "domain-object_id" before ESPHome 2026.1.3.
    std::string id;
    /// Only set for entities with an on/off value, such as a button.
    std::optional<bool> value;
    bool operator==(const StateEvent &) const = default;
};

/**
 * Reads the server-sent event stream of an ESPHome web server.
 *
 * The stream arrives in pieces of any size, so lines are put together here.
 * Only "state" events are kept. Malformed data is counted and skipped, so one
 * bad event never ends the stream. A line or an event longer than any device
 * sends counts as malformed too, so a broken device never fills the memory.
 */
class EventStreamParser
{
  public:
    void feed(std::string_view chunk);
    /// The state events completed since the last call.
    std::vector<StateEvent> take();
    std::size_t malformed() const noexcept;

  private:
    void line(std::string_view text);
    void dispatch();

    std::string partial_;
    std::string event_;
    std::string data_;
    std::vector<StateEvent> ready_;
    std::size_t malformed_{0};
    bool oversized_{false};
    bool skipping_line_{false};
};
} // namespace Pbox
