// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <cstdint>
#include <optional>
#include <Pbox/Core/PrintMode.hpp>
#include <Pbox/Core/Session.hpp>
#include <Pbox/Imaging/Image.hpp>

namespace Pbox
{
/// How a session offers prints of its result. They come from the session and the event settings.
struct PrintRules
{
    PrintMode mode{PrintMode::OnRequest};
    int max_copies{3};
    /// How long after the last added copy the copies print.
    std::chrono::seconds confirm_delay{4};
    bool operator==(const PrintRules &) const = default;
};

/**
 * Shows a session's result and runs its print offer.
 *
 * Every kind of session ends this way, so guests count copies the same way
 * after a single photo and after a collage. The copies go to the printer as
 * one job, and counted copies always print, even when the presentation ends
 * early. It writes into the session's view and finishes the session when the
 * presentation is over.
 */
class Presenter
{
  public:
    Presenter(SessionContext &context, SessionView &view, PrintRules rules);
    Presenter(const Presenter &) = delete;
    Presenter &operator=(const Presenter &) = delete;
    Presenter(Presenter &&) = delete;
    Presenter &operator=(Presenter &&) = delete;
    ~Presenter();

    /// Shows the result. Without a print offer, the printable image is dropped right away.
    void show(PixelBuffer preview, EncodedImage printable);

    /**
     * Adds a copy while the offer is open.
     *
     * Returns false only when there is no offer at all, so the session's own
     * buzzer then starts a new round. Once the copies were sent, presses are
     * taken and ignored.
     */
    bool press();

    /// Sends the counted copies and finishes the session. Returns false before show().
    bool makeWay();

  private:
    bool offerOpen() const;
    void send();
    void end();
    void restartConfirmTimer();
    void restartEndTimer();

    SessionContext &context_;
    SessionView &view_;
    PrintRules rules_;
    std::optional<EncodedImage> printable_;
    bool showing_{false};
    // Bumped whenever a timer is replaced, so the old one does nothing.
    std::uint64_t confirm_phase_{0};
    std::uint64_t end_phase_{0};
};
} // namespace Pbox
