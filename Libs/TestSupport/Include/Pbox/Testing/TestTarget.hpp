// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <deque>
#include <exception>
#include <string>
#include <vector>
#include <Pbox/Core/StorageTarget.hpp>

namespace Pbox::Testing
{
namespace Detail
{
template <class Receiver>
struct TestUploadOperation;
template <class Device, class Pending, class Receiver>
struct PendingOperation;
} // namespace Detail

/**
 * A storage target the test drives by hand.
 *
 * Uploads wait until the test completes or fails them. Like the other test
 * devices it must only be used from the test's thread.
 */
class TestTarget final : public StorageTarget
{
  public:
    TestTarget() = default;
    /// Terminates if an upload is still pending, because it would be left dangling.
    ~TestTarget() override;

    UploadSender upload(Upload upload) override;
    /// Nothing runs in the background, so there is nothing to wait for.
    ShutdownSender shutdown() override;

    std::size_t pendingUploads() const;
    const Upload &oldestUpload() const;
    void completeUpload();
    void failUpload(std::exception_ptr error);

    /// The remote paths of every upload completed so far, in order.
    const std::vector<std::string> &completed() const;

  private:
    template <class Receiver>
    friend struct Detail::TestUploadOperation;
    template <class Device, class Pending, class Receiver>
    friend struct Detail::PendingOperation;

    struct PendingUpload
    {
        PendingUpload() = default;
        PendingUpload(const PendingUpload &) = delete;
        PendingUpload &operator=(const PendingUpload &) = delete;
        PendingUpload(PendingUpload &&) = delete;
        PendingUpload &operator=(PendingUpload &&) = delete;
        virtual ~PendingUpload() = default;
        virtual const Upload &upload() const noexcept = 0;
        virtual void complete() noexcept = 0;
        virtual void fail(std::exception_ptr error) noexcept = 0;
    };

    void enqueue(PendingUpload &upload);
    bool remove(PendingUpload &upload);
    PendingUpload &takeOldest();

    std::deque<PendingUpload *> pending_;
    std::vector<std::string> completed_;
};
} // namespace Pbox::Testing
