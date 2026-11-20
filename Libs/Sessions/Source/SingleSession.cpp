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
    SingleSession(SessionContext &context, PrintRules print)
        : context_{context}
        , presenter_{context, view_, print}
        , runner_{context,
                  view_,
                  {.taken = [this](TakenShot shot) { context_.run(present(std::move(shot))); },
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
        return presenter_.press();
    }

    bool makeWay() override
    {
        return presenter_.makeWay();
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
    // The photo is saved before guests see it, so it is never lost after it was shown.
    stdexec::task<void> present(TakenShot shot)
    {
        auto photo = co_await context_.keep(std::move(shot.original.jpeg), std::move(shot.original.raw), "photo");
        if (context_.ended())
        {
            co_return;
        }
        // A single photo prints from the camera's own JPEG, at its full quality.
        presenter_.show(std::move(shot.preview), std::move(photo));
    }

    SessionContext &context_;
    SessionView view_{.shot = 1, .shots = 1};
    Presenter presenter_;
    ShotRunner runner_;
};
} // namespace

SessionFactory singleSession(PrintRules print)
{
    return [print](SessionContext &context) -> std::unique_ptr<Session> {
        return std::make_unique<SingleSession>(context, print);
    };
}
} // namespace Pbox
