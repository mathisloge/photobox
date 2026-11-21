// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <Pbox/Core/PhotoStorage.hpp>

namespace Pbox::Testing
{
namespace Detail
{
struct HeldKeep;
}

/**
 * A storage that only records what it is asked to keep.
 *
 * It hands every photo straight back, unless the test holds the next one to
 * see what happens while a photo is being written. A photo is reported as
 * "photos/<session>_<part>.jpg", though nothing is written. Like the other test
 * devices it must only be used from the test's thread.
 */
class TestStorage final : public PhotoStorage
{
  public:
    TestStorage() = default;
    /// Terminates while a keep is still held, because it would be left dangling.
    ~TestStorage() override;

    KeepSender keep(EncodedImage image, std::optional<RawPhoto> raw, PhotoName name) override;
    void resend(std::string target_id) override;
    ShutdownSender shutdown() override;
    /// True after failWrites(), as if the newest photo could not be saved.
    bool savesFailing() const override;
    std::optional<std::uint64_t> freeBytes() const override;
    void setSpaceObserver(SpaceObserver observer) override;
    void setWarningObserver(WarningObserver observer) override;

    /// The next keep waits until release().
    void holdNext();
    void release();
    bool holding() const;
    /// From now on, every photo comes back without a file, as if the disk were full.
    void failWrites();
    /// From now on, photos of this part come back without a file. A later call names another part instead.
    void failPart(std::string part);
    /// What freeBytes() gives from now on. The space observer hears of it at once, as after a measurement.
    void setFreeBytes(std::optional<std::uint64_t> free_bytes);
    /// Whether someone still listens to the free space, so a test can see that the box let go of it.
    bool hasSpaceObserver() const;
    /// What the storage warns about from now on. The warning observer hears of it at once.
    void setWarnings(std::vector<GuestWarning> warnings);
    /// Whether someone still listens to the warnings, so a test can see that the box let go of them.
    bool hasWarningObserver() const;

    std::vector<PhotoName> kept;
    std::vector<std::vector<std::byte>> bytes;
    /// The RAW's extension of each keep, or nothing when it had none. In the order of kept.
    std::vector<std::optional<std::string>> raw_extensions;
    /// The RAW's bytes of each keep, empty when it had none. In the order of kept.
    std::vector<std::vector<std::byte>> raw_bytes;
    /// The targets it was asked to send everything to again.
    std::vector<std::string> resent;

  private:
    friend struct Detail::HeldKeep;

    bool hold_next_{false};
    bool fail_writes_{false};
    std::optional<std::string> fail_part_;
    Detail::HeldKeep *held_{nullptr};
    std::optional<std::uint64_t> free_bytes_;
    SpaceObserver space_observer_;
    WarningObserver warning_observer_;
    std::vector<GuestWarning> warnings_;
};
} // namespace Pbox::Testing
