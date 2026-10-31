// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include "Image.hpp"

namespace Pbox
{
namespace Detail
{
struct FramePoolStorage;
}

/// A live view frame borrowed from a FramePool. It goes back to the pool when destroyed, from any thread.
class PooledFrame
{
  public:
    PooledFrame(PooledFrame &&) noexcept;
    PooledFrame &operator=(PooledFrame &&) noexcept;
    PooledFrame(const PooledFrame &) = delete;
    PooledFrame &operator=(const PooledFrame &) = delete;
    ~PooledFrame();

    Size size() const noexcept;
    std::span<std::uint8_t> rgba() noexcept;
    ImageView view() const noexcept;

  private:
    friend class FramePool;
    PooledFrame(std::shared_ptr<Detail::FramePoolStorage> storage, std::vector<std::uint8_t> buffer, Size size);
    void giveBack() noexcept;

    std::shared_ptr<Detail::FramePoolStorage> storage_;
    std::vector<std::uint8_t> buffer_;
    Size size_;
};

/**
 * A fixed set of reusable buffers for live view.
 *
 * Streaming at 30 frames per second would otherwise allocate a few megabytes
 * per frame. With a pool, memory stays bounded and a slow consumer makes the
 * producer skip frames instead of piling them up.
 */
class FramePool
{
  public:
    FramePool(Size max_size, std::size_t capacity);
    FramePool(const FramePool &) = delete;
    FramePool &operator=(const FramePool &) = delete;
    FramePool(FramePool &&) = delete;
    FramePool &operator=(FramePool &&) = delete;
    ~FramePool();

    /// Returns nothing when every frame is in use or the size exceeds the pool's maximum.
    /// A reused frame still holds old pixels, so the caller must overwrite all of them.
    std::optional<PooledFrame> acquire(Size size);

    std::size_t available() const;
    Size maxSize() const noexcept;

  private:
    // Frames travel to the GUI thread and may outlive the camera that owns this
    // pool. Sharing the storage with the frames is the only way to let them
    // return their buffers safely whichever side goes first.
    std::shared_ptr<Detail::FramePoolStorage> storage_;
    Size max_size_;
};
} // namespace Pbox
