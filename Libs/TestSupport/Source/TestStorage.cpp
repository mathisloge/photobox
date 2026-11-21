// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Testing/TestStorage.hpp"
#include <cstdio>
#include <exception>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace Pbox::Testing
{
namespace Detail
{
/// The part of a held keep the storage needs to finish it.
struct HeldKeep
{
    HeldKeep() = default;
    HeldKeep(const HeldKeep &) = delete;
    HeldKeep &operator=(const HeldKeep &) = delete;
    HeldKeep(HeldKeep &&) = delete;
    HeldKeep &operator=(HeldKeep &&) = delete;
    virtual void finish() noexcept = 0;

  protected:
    ~HeldKeep() = default;

    /// Friendship is not inherited, so the operations reach the storage through here.
    void holdIn(TestStorage &storage) noexcept
    {
        storage.held_ = this;
    }
};
} // namespace Detail

namespace
{
template <class Receiver>
struct KeepOperation final : Detail::HeldKeep
{
    using operation_state_concept = stdexec::operation_state_t;

    KeepOperation(
        TestStorage &storage, bool hold, EncodedImage image, std::optional<std::string> file, Receiver receiver)
        : storage{&storage}
        , hold{hold}
        , image{std::move(image)}
        , file{std::move(file)}
        , receiver{std::move(receiver)}
    {}

    void start() & noexcept
    {
        if (hold)
        {
            holdIn(*storage);
            return;
        }
        finish();
    }

    void finish() noexcept override
    {
        stdexec::set_value(std::move(receiver), KeptPhoto{.image = std::move(image), .file = std::move(file)});
    }

    TestStorage *storage;
    bool hold;
    EncodedImage image;
    std::optional<std::string> file;
    Receiver receiver;
};

struct KeepSenderImpl
{
    using sender_concept = stdexec::sender_t;
    using completion_signatures = stdexec::completion_signatures<stdexec::set_value_t(KeptPhoto)>;

    TestStorage *storage;
    bool hold;
    EncodedImage image;
    std::optional<std::string> file;

    template <stdexec::receiver Receiver>
    KeepOperation<Receiver> connect(Receiver receiver) &&
    {
        return KeepOperation<Receiver>{*storage, hold, std::move(image), std::move(file), std::move(receiver)};
    }
};
} // namespace

TestStorage::~TestStorage()
{
    if (held_ != nullptr)
    {
        std::fputs("TestStorage destroyed while a keep is held. Release it first.\n", stderr);
        std::terminate();
    }
}

KeepSender TestStorage::keep(EncodedImage image, std::optional<RawPhoto> raw, PhotoName name)
{
    const auto data = image.bytes();
    bytes.emplace_back(data.begin(), data.end());
    if (raw.has_value())
    {
        const auto raw_data = raw->bytes.bytes();
        raw_extensions.emplace_back(raw->extension);
        raw_bytes.emplace_back(raw_data.begin(), raw_data.end());
    }
    else
    {
        raw_extensions.emplace_back(std::nullopt);
        raw_bytes.emplace_back();
    }
    std::optional<std::string> file;
    if (not fail_writes_ and fail_part_ != name.part)
    {
        file = std::format("photos/{}_{}.jpg", name.session_id, name.part);
    }
    kept.push_back(std::move(name));
    return KeepSenderImpl{this, std::exchange(hold_next_, false), std::move(image), std::move(file)};
}

void TestStorage::failWrites()
{
    fail_writes_ = true;
}

bool TestStorage::savesFailing() const
{
    return fail_writes_;
}

std::optional<std::uint64_t> TestStorage::freeBytes() const
{
    return free_bytes_;
}

void TestStorage::setSpaceObserver(SpaceObserver observer)
{
    space_observer_ = std::move(observer);
    if (space_observer_)
    {
        space_observer_();
    }
}

void TestStorage::setFreeBytes(std::optional<std::uint64_t> free_bytes)
{
    free_bytes_ = free_bytes;
    if (space_observer_)
    {
        space_observer_();
    }
}

bool TestStorage::hasSpaceObserver() const
{
    return static_cast<bool>(space_observer_);
}

void TestStorage::setWarningObserver(WarningObserver observer)
{
    warning_observer_ = std::move(observer);
    if (warning_observer_)
    {
        warning_observer_(warnings_);
    }
}

void TestStorage::setWarnings(std::vector<GuestWarning> warnings)
{
    warnings_ = std::move(warnings);
    if (warning_observer_)
    {
        warning_observer_(warnings_);
    }
}

bool TestStorage::hasWarningObserver() const
{
    return static_cast<bool>(warning_observer_);
}

void TestStorage::failPart(std::string part)
{
    fail_part_ = std::move(part);
}

void TestStorage::resend(std::string target_id)
{
    resent.push_back(std::move(target_id));
}

ShutdownSender TestStorage::shutdown()
{
    return stdexec::just();
}

void TestStorage::holdNext()
{
    hold_next_ = true;
}

void TestStorage::release()
{
    if (held_ == nullptr)
    {
        throw std::logic_error{"TestStorage: nothing is held"};
    }
    std::exchange(held_, nullptr)->finish();
}

bool TestStorage::holding() const
{
    return held_ != nullptr;
}
} // namespace Pbox::Testing
