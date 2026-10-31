// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Sessions/SingleSession.hpp"
#include <Pbox/Logging/Logger.hpp>
#include "Pbox/Sessions/ShotRunner.hpp"

DEFINE_LOGGER(single_session);

namespace Pbox
{
namespace
{
class SingleSession final : public Session
{
  public:
    explicit SingleSession(SessionContext &context)
        : context_{context}
        , runner_{context,
                  view_,
                  {.taken = [this](PixelBuffer preview, std::optional<EncodedImage>) { show(std::move(preview)); },
                   .failed =
                       [this](std::string reason) {
                           LOG_WARNING(logger_single_session(), "The photo failed: {}", reason);
                           context_.finish();
                       },
                   .gave_up =
                       [this] {
                           LOG_WARNING(logger_single_session(), "The camera did not come back, the session ends");
                           context_.finish();
                       }}}
    {}

    void start() override
    {
        runner_.start(std::nullopt);
    }

    bool press() override
    {
        return false;
    }

    bool makeWay() override
    {
        return false;
    }

    void cameraLost() override
    {
        runner_.cameraLost();
    }

    void cameraBack() override
    {
        runner_.cameraBack();
    }

  private:
    void show(PixelBuffer preview)
    {
        view_.screen = GuestScreen::Presentation;
        view_.preview_id = context_.deliverPreview(std::move(preview));
        context_.publish(view_);
        context_.after(context_.timings().preview_duration, [this] { context_.finish(); });
    }

    SessionContext &context_;
    SessionView view_{.shot = 1, .shots = 1};
    ShotRunner runner_;
};
} // namespace

SessionFactory singleSession()
{
    return [](SessionContext &context) -> std::unique_ptr<Session> { return std::make_unique<SingleSession>(context); };
}
} // namespace Pbox
