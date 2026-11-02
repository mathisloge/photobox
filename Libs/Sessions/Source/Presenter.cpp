// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Sessions/Presenter.hpp"
#include <algorithm>
#include <utility>
#include <Pbox/Logging/Logger.hpp>

DEFINE_LOGGER(presenter);

namespace Pbox
{
Presenter::Presenter(SessionContext &context, SessionView &view, PrintRules rules)
    : context_{context}
    , view_{view}
    , rules_{rules}
{}

Presenter::~Presenter()
{
    // Only a shutdown ends a session without end(), so these copies are lost.
    if (offerOpen() and view_.print->copies > 0)
    {
        LOG_WARNING(
            logger_presenter(), "Counted copies were not printed, because the box shut down: {}", view_.print->copies);
    }
}

void Presenter::show(PixelBuffer preview, EncodedImage printable)
{
    showing_ = true;
    view_.screen = GuestScreen::Presentation;
    view_.preview_id = context_.deliverPreview(std::move(preview));
    if (context_.canPrint() and rules_.mode != PrintMode::Off)
    {
        printable_ = std::move(printable);
        view_.print = PrintOffer{.copies = rules_.mode == PrintMode::Always ? 1 : 0,
                                 .max_copies = rules_.max_copies,
                                 .sent = false,
                                 .confirm_delay = rules_.confirm_delay};
        if (view_.print->copies >= rules_.max_copies)
        {
            send();
        }
        else if (view_.print->copies > 0)
        {
            restartConfirmTimer();
        }
    }
    restartEndTimer();
    context_.publish(view_);
}

bool Presenter::press()
{
    if (not showing_ or not view_.print.has_value())
    {
        return false;
    }
    // Guests often press a few more times after the copies went out. That
    // must not start a new session, so the press is taken and ignored.
    if (view_.print->sent)
    {
        return true;
    }
    ++view_.print->copies;
    // There is nothing left to wait for once guests asked for all they can get.
    if (view_.print->copies >= view_.print->max_copies)
    {
        send();
    }
    else
    {
        restartConfirmTimer();
    }
    restartEndTimer();
    context_.publish(view_);
    return true;
}

bool Presenter::makeWay()
{
    if (not showing_)
    {
        return false;
    }
    end();
    return true;
}

bool Presenter::offerOpen() const
{
    return showing_ and view_.print.has_value() and not view_.print->sent;
}

void Presenter::send()
{
    if (not offerOpen() or view_.print->copies == 0)
    {
        return;
    }
    ++confirm_phase_;
    view_.print->sent = true;
    context_.print({.image = std::move(*printable_), .copies = view_.print->copies});
    printable_.reset();
}

void Presenter::end()
{
    send();
    context_.finish();
}

void Presenter::restartConfirmTimer()
{
    context_.after(rules_.confirm_delay, [this, phase = ++confirm_phase_] {
        if (phase == confirm_phase_)
        {
            send();
            context_.publish(view_);
        }
    });
}

void Presenter::restartEndTimer()
{
    // Guests who are still adding copies keep the result on screen. So do guests who still scan the codes.
    auto duration = context_.timings().preview_duration;
    if (context_.sharing())
    {
        duration = std::max(duration, context_.timings().download_duration);
    }
    view_.next_round_in = duration;
    ++view_.next_round_revision;
    context_.after(duration, [this, phase = ++end_phase_] {
        if (phase == end_phase_)
        {
            end();
        }
    });
}
} // namespace Pbox
