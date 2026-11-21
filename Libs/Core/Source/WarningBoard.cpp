// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Core/WarningBoard.hpp"
#include <exception>
#include <mutex>
#include <utility>
#include <Pbox/Core/Describe.hpp>
#include <Pbox/Logging/Logger.hpp>

DEFINE_LOGGER(warning_board);

namespace Pbox
{
namespace Detail
{
/// What the board and its channels share. A channel only holds it weakly, so the board decides when it ends.
struct WarningBoardState
{
    // Serializes the deliveries, and guards the delivery against a close.
    std::mutex mutex;
    std::uint64_t next_id{1};
    // Empty once the board was closed.
    WarningDelivery delivery;
};
} // namespace Detail

WarningChannel::WarningChannel(std::weak_ptr<Detail::WarningBoardState> board, std::uint64_t id)
    : board_{std::move(board)}
    , id_{id}
{}

WarningChannel::WarningChannel(WarningChannel &&other) noexcept
    : board_{std::move(other.board_)}
    , id_{std::exchange(other.id_, 0)}
{}

WarningChannel &WarningChannel::operator=(WarningChannel &&other) noexcept
{
    if (this != &other)
    {
        takeBack();
        board_ = std::move(other.board_);
        id_ = std::exchange(other.id_, 0);
    }
    return *this;
}

WarningChannel::~WarningChannel()
{
    takeBack();
}

void WarningChannel::publish(std::vector<GuestWarning> warnings)
{
    deliver(std::move(warnings));
}

bool WarningChannel::open() const noexcept
{
    return id_ != 0;
}

void WarningChannel::deliver(std::optional<std::vector<GuestWarning>> warnings)
{
    if (id_ == 0)
    {
        return;
    }
    const auto state = board_.lock();
    if (state == nullptr)
    {
        return;
    }
    const std::scoped_lock lock{state->mutex};
    if (state->delivery)
    {
        state->delivery(id_, std::move(warnings));
    }
}

void WarningChannel::takeBack() noexcept
{
    // The delivery may allocate, and a warning that stays up is better than a box that terminates.
    try
    {
        deliver(std::nullopt);
    }
    catch (...)
    {
        LOG_ERROR(logger_warning_board(),
                  "The warnings of channel {} could not be taken back: {}",
                  id_,
                  describe(std::current_exception()));
    }
    board_.reset();
    id_ = 0;
}

WarningBoard::WarningBoard(WarningDelivery delivery)
    : state_{std::make_shared<Detail::WarningBoardState>()}
{
    state_->delivery = std::move(delivery);
}

WarningBoard::~WarningBoard()
{
    close();
}

WarningChannel WarningBoard::open()
{
    const std::scoped_lock lock{state_->mutex};
    return WarningChannel{state_, state_->next_id++};
}

void WarningBoard::close()
{
    // Destroyed after the lock is released, because whatever the delivery holds may reach back into a channel.
    WarningDelivery closed;
    const std::scoped_lock lock{state_->mutex};
    closed = std::exchange(state_->delivery, nullptr);
}
} // namespace Pbox
