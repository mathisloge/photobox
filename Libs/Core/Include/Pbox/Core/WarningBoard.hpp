// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>
#include "GuestWarning.hpp"

namespace Pbox
{
namespace Detail
{
struct WarningBoardState;
} // namespace Detail

/**
 * Hears that a channel published a set, or nothing once the channel is gone. Called on the publisher's thread.
 *
 * It runs under the board's lock, so it must only hand the news on. It must not publish, drop or open a channel,
 * because that would take the lock again.
 */
using WarningDelivery = std::move_only_function<void(std::uint64_t channel, std::optional<std::vector<GuestWarning>>)>;

/**
 * Shows one source's warnings to guests until it is dropped.
 *
 * It is a move-only handle with a weak reference to its board. A moved
 * channel keeps its identity, so whoever holds it next replaces the same set.
 * A channel whose board was closed or destroyed does nothing.
 */
class WarningChannel
{
  public:
    /// A closed channel. Publishing into it does nothing.
    WarningChannel() = default;
    WarningChannel(const WarningChannel &) = delete;
    WarningChannel &operator=(const WarningChannel &) = delete;
    /// The source is closed afterwards and takes nothing back.
    WarningChannel(WarningChannel &&other) noexcept;
    /// Takes this channel's old set back first. A self-move-assignment does nothing.
    WarningChannel &operator=(WarningChannel &&other) noexcept;
    /// Takes its set back, so guests no longer see it.
    ~WarningChannel();

    /// Replaces this channel's whole set. Safe from any thread.
    void publish(std::vector<GuestWarning> warnings);
    /// Whether this handle stands for a channel. It stays true after the board closed.
    bool open() const noexcept;

  private:
    friend class WarningBoard;

    WarningChannel(std::weak_ptr<Detail::WarningBoardState> board, std::uint64_t id);
    /// Hands the set to the board's delivery, unless the board is gone or closed.
    void deliver(std::optional<std::vector<GuestWarning>> warnings);
    /// Never throws, because destructors and move assignments call it. A failing delivery is logged.
    void takeBack() noexcept;

    std::weak_ptr<Detail::WarningBoardState> board_;
    std::uint64_t id_{0};
};

/**
 * Hands out warning channels and passes what they publish to one delivery.
 *
 * Nothing here knows where a channel goes. Whoever builds the devices decides
 * who holds one. Deliveries run on the publisher's thread, one at a time,
 * under the board's lock. The receiver sees each channel's sets in order
 * because of two rules. A device publishes while it holds the lock that guards
 * its channel, so a take-back never overtakes a publish. And the receiver runs
 * the deliveries in the order they came, as the core's single FIFO thread does.
 */
class WarningBoard
{
  public:
    /// The delivery hears every channel's sets for as long as the board is open.
    explicit WarningBoard(WarningDelivery delivery);
    WarningBoard(const WarningBoard &) = delete;
    WarningBoard &operator=(const WarningBoard &) = delete;
    WarningBoard(WarningBoard &&) = delete;
    WarningBoard &operator=(WarningBoard &&) = delete;
    /// Closes the board, so the channels that outlive it do nothing.
    ~WarningBoard();

    /// A new channel with an id no other channel had. Safe from any thread.
    WarningChannel open();
    /// From now on, channels deliver nothing. Once this returns, the delivery is not called again.
    void close();

  private:
    std::shared_ptr<Detail::WarningBoardState> state_;
};
} // namespace Pbox
