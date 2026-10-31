// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Imaging/FramePool.hpp"
#include <mutex>
#include <utility>

namespace Pbox
{
namespace Detail
{
struct FramePoolStorage
{
    mutable std::mutex mutex;
    std::vector<std::vector<std::uint8_t>> free_buffers;
};
} // namespace Detail

namespace
{
std::size_t byteCount(Size size)
{
    return static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height) * 4;
}
} // namespace

PooledFrame::PooledFrame(std::shared_ptr<Detail::FramePoolStorage> storage, std::vector<std::uint8_t> buffer, Size size)
    : storage_{std::move(storage)}
    , buffer_{std::move(buffer)}
    , size_{size}
{}

PooledFrame::PooledFrame(PooledFrame &&other) noexcept
    : storage_{std::move(other.storage_)}
    , buffer_{std::move(other.buffer_)}
    , size_{std::exchange(other.size_, {})}
{}

PooledFrame &PooledFrame::operator=(PooledFrame &&other) noexcept
{
    if (this != &other)
    {
        giveBack();
        storage_ = std::move(other.storage_);
        buffer_ = std::move(other.buffer_);
        size_ = std::exchange(other.size_, {});
    }
    return *this;
}

PooledFrame::~PooledFrame()
{
    giveBack();
}

void PooledFrame::giveBack() noexcept
{
    if (storage_ == nullptr)
    {
        return;
    }
    // This may be the last reference, so it is released only after the lock
    // that lives inside the storage has been unlocked.
    const auto storage = std::move(storage_);
    const std::scoped_lock lock{storage->mutex};
    storage->free_buffers.push_back(std::move(buffer_));
}

Size PooledFrame::size() const noexcept
{
    return size_;
}

std::span<std::uint8_t> PooledFrame::rgba() noexcept
{
    return std::span{buffer_}.first(byteCount(size_));
}

ImageView PooledFrame::view() const noexcept
{
    return {.size = size_, .rgba = std::span{buffer_}.first(byteCount(size_))};
}

FramePool::FramePool(Size max_size, std::size_t capacity)
    : storage_{std::make_shared<Detail::FramePoolStorage>()}
    , max_size_{max_size}
{
    storage_->free_buffers.reserve(capacity);
    for (std::size_t i = 0; i < capacity; ++i)
    {
        storage_->free_buffers.emplace_back(byteCount(max_size));
    }
}

FramePool::~FramePool() = default;

std::optional<PooledFrame> FramePool::acquire(Size size)
{
    if (size.width <= 0 or size.height <= 0 or size.width > max_size_.width or size.height > max_size_.height)
    {
        return std::nullopt;
    }
    std::vector<std::uint8_t> buffer;
    {
        const std::scoped_lock lock{storage_->mutex};
        if (storage_->free_buffers.empty())
        {
            return std::nullopt;
        }
        buffer = std::move(storage_->free_buffers.back());
        storage_->free_buffers.pop_back();
    }
    return PooledFrame{storage_, std::move(buffer), size};
}

Size FramePool::maxSize() const noexcept
{
    return max_size_;
}

std::size_t FramePool::available() const
{
    const std::scoped_lock lock{storage_->mutex};
    return storage_->free_buffers.size();
}
} // namespace Pbox
