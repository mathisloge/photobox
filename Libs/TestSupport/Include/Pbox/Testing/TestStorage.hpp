// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <map>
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

    KeepSender keep(EncodedImage image, PhotoName name) override;
    ShutdownSender shutdown() override;
    std::map<std::string, std::size_t> backlog() const override;
    /// What backlog() reports from now on.
    void setBacklog(std::map<std::string, std::size_t> backlog);

    /// The next keep waits until release().
    void holdNext();
    void release();
    bool holding() const;
    /// From now on, every photo comes back without a file, as if the disk were full.
    void failWrites();
    /// From now on, photos of this part come back without a file. A later call names another part instead.
    void failPart(std::string part);

    std::vector<PhotoName> kept;
    std::vector<std::vector<std::byte>> bytes;

  private:
    friend struct Detail::HeldKeep;

    bool hold_next_{false};
    bool fail_writes_{false};
    std::map<std::string, std::size_t> backlog_;
    std::optional<std::string> fail_part_;
    Detail::HeldKeep *held_{nullptr};
};
} // namespace Pbox::Testing
