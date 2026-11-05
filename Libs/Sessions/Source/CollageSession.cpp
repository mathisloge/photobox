// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Sessions/CollageSession.hpp"
#include <algorithm>
#include <expected>
#include <format>
#include <iterator>
#include <utility>
#include <Pbox/Collage/Render.hpp>
#include <Pbox/Core/Describe.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Logging/Logger.hpp>
#include "Pbox/Sessions/ShotRunner.hpp"

DEFINE_LOGGER(collage_session);

namespace Pbox
{
namespace
{
struct RenderedCollage
{
    EncodedImage jpeg;
    PixelBuffer preview;
};

class CollageSession final : public Session
{
  public:
    CollageSession(SessionContext &context, CollagePlan plan)
        : context_{context}
        , plan_{std::move(plan)}
        , presenter_{context, view_, plan_.print}
        , runner_{context,
                  view_,
                  {.taken =
                       [this](TakenShot shot) {
                           // Each shot is saved right away, so an aborted collage still keeps it.
                           context_.run(keepShot(std::move(shot.original), view_.shot));
                           taken(std::move(shot.preview), std::move(*shot.slot_photo));
                       },
                   .failed = [this](std::string reason) { failed(reason); },
                   .gave_up =
                       [this] {
                           LOG_WARNING(logger_collage_session(), "The camera did not come back, the collage ends");
                           context_.finish();
                       }}}
    {
        view_.shot = 1;
        view_.shots = static_cast<int>(plan_.slots.size());
        view_.collage_aspect = plan_.collage.aspect();
        std::ranges::transform(plan_.slots, std::back_inserter(view_.slot_boxes), &CollageSlot::box);
    }

    void start() override
    {
        runner_.start(currentSlot().size);
    }

    bool press() override
    {
        if (view_.screen != GuestScreen::WaitingForPress)
        {
            return presenter_.press();
        }
        nextShot();
        return true;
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
    const CollageSlot &currentSlot() const
    {
        return plan_.slots.at(static_cast<std::size_t>(view_.shot - 1));
    }

    void taken(PixelBuffer preview, EncodedImage slot_photo)
    {
        failures_ = 0;
        photos_.push_back({.slot_id = currentSlot().id, .jpeg = std::move(slot_photo)});
        const auto id = context_.deliverPreview(std::move(preview));
        view_.shot_preview_ids.push_back(id);
        view_.screen = GuestScreen::ShotPreview;
        view_.preview_id = id;
        context_.publish(view_);
        context_.after(plan_.shot_preview_duration, [this, phase = phase_] {
            if (phase == phase_)
            {
                afterShotPreview();
            }
        });
    }

    void afterShotPreview()
    {
        if (view_.shot >= view_.shots)
        {
            assemble();
            return;
        }
        if (plan_.capture == CaptureMode::Automatic)
        {
            nextShot();
            return;
        }
        view_.screen = GuestScreen::WaitingForPress;
        view_.preview_id.reset();
        context_.publish(view_);
        // Guests who walk away must not keep the box waiting forever.
        context_.after(plan_.next_shot_timeout, [this, phase = phase_] {
            if (phase == phase_)
            {
                LOG_INFO(logger_collage_session(), "Nobody asked for the next photo, the collage ends");
                context_.finish();
            }
        });
    }

    void nextShot()
    {
        ++phase_;
        ++view_.shot;
        runner_.start(currentSlot().size);
    }

    void failed(const std::string &reason)
    {
        if (++failures_ < 2)
        {
            LOG_WARNING(logger_collage_session(), "Photo {} failed, trying it once more: {}", view_.shot, reason);
            runner_.start(currentSlot().size);
            return;
        }
        LOG_WARNING(logger_collage_session(), "Photo {} failed again, the collage ends: {}", view_.shot, reason);
        context_.finish();
    }

    void assemble()
    {
        ++phase_;
        view_.screen = GuestScreen::Processing;
        view_.preview_id.reset();
        context_.publish(view_);
        context_.run(render());
    }

    // The collage prints, so the shot's original is only saved.
    exec::task<void> keepShot(EncodedImage original, int shot)
    {
        co_await context_.keep(std::move(original), std::format("shot-{}", shot));
    }

    exec::task<void> render()
    {
        auto rendered = co_await (
            stdexec::schedule(context_.runtime().workers) |
            stdexec::then(
                [&collage_template = plan_.collage,
                 photos = std::move(photos_),
                 size = context_.timings().preview_size]() noexcept -> std::expected<RenderedCollage, std::string> {
                    try
                    {
                        // The photos belong to the render now, so nothing else touches them on the worker.
                        auto collage = renderCollage(collage_template, photos);
                        auto preview = decodeJpegScaled(collage.bytes(), size);
                        return RenderedCollage{.jpeg = std::move(collage), .preview = std::move(preview)};
                    }
                    catch (...)
                    {
                        return std::unexpected(describe(std::current_exception()));
                    }
                }));
        if (context_.ended())
        {
            co_return;
        }
        if (not rendered.has_value())
        {
            LOG_ERROR(logger_collage_session(), "The collage could not be made: {}", rendered.error());
            context_.finish();
            co_return;
        }
        auto collage = co_await context_.keep(std::move(rendered->jpeg), "collage");
        if (context_.ended())
        {
            co_return;
        }
        presenter_.show(std::move(rendered->preview), std::move(collage));
    }

    SessionContext &context_;
    // The session's own copy, so new settings cannot change a collage halfway.
    CollagePlan plan_;
    SessionView view_;
    Presenter presenter_;
    ShotRunner runner_;
    // Only slot-sized photos are kept, never the camera originals.
    std::vector<SlotPhoto> photos_;
    int failures_{0};
    // Bumped when the collage moves on, so timers from an earlier step do nothing.
    std::uint64_t phase_{0};
};
} // namespace

SessionFactory collageSession(CollagePlan plan)
{
    return [plan = std::move(plan)](SessionContext &context) -> std::unique_ptr<Session> {
        return std::make_unique<CollageSession>(context, plan);
    };
}
} // namespace Pbox
