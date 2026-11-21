// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCoreApplication>
#include <QSignalSpy>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <Pbox/Sessions/CollageSession.hpp>
#include <Pbox/Testing/Drive.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <Pbox/Testing/Sessions.hpp>
#include <Pbox/Testing/TestCamera.hpp>
#include <Pbox/Testing/TestPrinter.hpp>
#include <Pbox/Testing/TestShare.hpp>
#include <Pbox/Testing/TestStorage.hpp>
#include <Pbox/Ui/GuestViewModel.hpp>
#include <Pbox/Ui/PreviewImageProvider.hpp>
#include <Pbox/Ui/QrImageProvider.hpp>
#include <Pbox/Ui/SessionListModel.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace std::chrono_literals;
using Pbox::Ui::GuestViewModel;

namespace
{
struct Fixture
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestPrinter printer;
    Pbox::Testing::TestStorage storage;
    Pbox::Photobox photobox{manual.runtime(),
                            {.camera = camera, .services = {.printer = &printer, .storage = &storage}},
                            Pbox::Testing::withSingleSessions(
                                {.sessions = {{.id = "single", .name = "Einzelfoto", .color_rgb = 0xC2185B}}})};
    Pbox::Ui::PreviewImageProvider provider;
    GuestViewModel view_model{photobox, provider};

    Fixture()
    {
        // In the app the box layer decides who holds a channel. Here the storage holds one for the whole test.
        storage.useWarningChannel(photobox.openWarningChannel());
        settle();
    }

    Fixture(const Fixture &) = delete;
    Fixture &operator=(const Fixture &) = delete;
    Fixture(Fixture &&) = delete;
    Fixture &operator=(Fixture &&) = delete;

    ~Fixture()
    {
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
        QCoreApplication::processEvents();
    }

    // Lets the core run and then delivers its updates on the GUI thread.
    void settle()
    {
        manual.executor.runReady();
        QCoreApplication::processEvents();
    }

    void advance(std::chrono::milliseconds duration)
    {
        manual.executor.advanceBy(duration);
        QCoreApplication::processEvents();
    }
};
} // namespace

TEST_CASE("the view model mirrors the countdown", "[viewmodel]")
{
    Fixture f;
    f.view_model.startSession(QStringLiteral("single"));
    f.settle();
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Countdown);
    REQUIRE(f.view_model.countdown() == 3);

    QSignalSpy spy{&f.view_model, &GuestViewModel::countdownChanged};
    f.advance(1s);
    f.advance(1s);
    REQUIRE(f.view_model.countdown() == 1);
    REQUIRE(spy.count() == 2);
}

TEST_CASE("sessions are exposed as a list model", "[viewmodel]")
{
    Fixture f;
    auto *sessions = f.view_model.sessions();
    REQUIRE(sessions->rowCount() == 1);
    const auto index = sessions->index(0);
    REQUIRE(sessions->data(index, Pbox::Ui::SessionListModel::SessionIdRole).toString() == QStringLiteral("single"));
    REQUIRE(sessions->data(index, Pbox::Ui::SessionListModel::NameRole).toString() == QStringLiteral("Einzelfoto"));
    REQUIRE(sessions->data(index, Pbox::Ui::SessionListModel::ColorRole).value<QColor>() == QColor{0xC2185B});
}

TEST_CASE("a preview becomes an image source", "[viewmodel]")
{
    Fixture f;
    f.view_model.startSession(QStringLiteral("single"));
    f.settle();
    f.advance(3s);
    f.camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({3000, 2000}, 1).view()));
    f.settle();

    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Presentation);
    const auto source = f.view_model.previewSource();
    REQUIRE(source.startsWith(QStringLiteral("image://pbox-preview/")));
    const auto id = source.mid(QStringLiteral("image://pbox-preview/").size());
    QSize size;
    const auto image = f.provider.requestImage(id, &size, {});
    REQUIRE_FALSE(image.isNull());
    REQUIRE(image.size() == QSize{2250, 1500});
    REQUIRE(size == QSize{2250, 1500});

    f.advance(6s);
    REQUIRE(f.view_model.previewSource().isEmpty());
}

TEST_CASE("startSession from QML reaches the core", "[viewmodel]")
{
    Fixture f;
    // QML calls invokables through the meta-object system, so the test does too.
    REQUIRE(QMetaObject::invokeMethod(&f.view_model, "startSession", Q_ARG(QString, QStringLiteral("single"))));
    f.settle();
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Countdown);
}

TEST_CASE("a small photo gets a picture of its own size", "[viewmodel]")
{
    Pbox::Ui::PreviewImageProvider provider;
    provider.store(1, Pbox::makeTestPattern({400, 300}, 1));
    QSize size;

    // Large enough to cover the place, so a photo that crops loses no sharpness.
    const auto small = provider.requestImage(QStringLiteral("1"), &size, QSize{100, 100});
    REQUIRE(small.size() == QSize{133, 100});
    REQUIRE(size == QSize{400, 300});

    REQUIRE(provider.requestImage(QStringLiteral("1"), &size, {}).size() == QSize{400, 300});
    // Nothing is blown up, because that only costs memory.
    REQUIRE(provider.requestImage(QStringLiteral("1"), &size, QSize{800, 600}).size() == QSize{400, 300});
    REQUIRE(provider.requestImage(QStringLiteral("1"), &size, QSize{0, 100}).size() == QSize{400, 300});
}

TEST_CASE("twelve previews stay available", "[viewmodel]")
{
    Pbox::Ui::PreviewImageProvider provider;
    for (std::uint64_t id = 1; id <= 12; ++id)
    {
        provider.store(id, Pbox::makeTestPattern({4, 4}, 1));
    }
    QSize size;
    REQUIRE_FALSE(provider.requestImage(QStringLiteral("1"), &size, {}).isNull());

    // The thirteenth pushes out the oldest.
    provider.store(13, Pbox::makeTestPattern({4, 4}, 1));
    REQUIRE(provider.requestImage(QStringLiteral("1"), &size, {}).isNull());
    REQUIRE_FALSE(provider.requestImage(QStringLiteral("2"), &size, {}).isNull());
    REQUIRE_FALSE(provider.requestImage(QStringLiteral("13"), &size, {}).isNull());
    REQUIRE(provider.requestImage(QStringLiteral("garbage"), &size, {}).isNull());
}

TEST_CASE("the shots on the table outlast the previews that came after them", "[viewmodel]")
{
    Pbox::Ui::PreviewImageProvider provider;
    provider.store(1, Pbox::makeTestPattern({4, 4}, 1));
    provider.store(2, Pbox::makeTestPattern({4, 4}, 1));
    provider.keepForTable({1});
    for (std::uint64_t id = 3; id <= 30; ++id)
    {
        provider.store(id, Pbox::makeTestPattern({4, 4}, 1));
    }
    QSize size;
    REQUIRE_FALSE(provider.requestImage(QStringLiteral("1"), &size, {}).isNull());
    REQUIRE(provider.requestImage(QStringLiteral("2"), &size, {}).isNull());
    REQUIRE_FALSE(provider.requestImage(QStringLiteral("30"), &size, {}).isNull());

    // Off the table it is the oldest again, so the next preview pushes it out.
    provider.keepForTable({});
    provider.store(31, Pbox::makeTestPattern({4, 4}, 1));
    REQUIRE(provider.requestImage(QStringLiteral("1"), &size, {}).isNull());
}

TEST_CASE("the last shots become image sources on the table", "[viewmodel]")
{
    Fixture f;
    QSignalSpy spy{&f.view_model, &GuestViewModel::recentShotsChanged};
    REQUIRE(f.view_model.recentShots().isEmpty());

    f.view_model.startSession(QStringLiteral("single"));
    f.settle();
    f.advance(3s);
    f.camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({600, 400}, 1).view()));
    f.settle();
    const auto presented = f.view_model.previewSource();
    REQUIRE(f.view_model.recentShots() == QStringList{presented});
    REQUIRE(spy.count() == 1);

    f.advance(6s);
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Idle);
    REQUIRE(f.view_model.recentShots() == QStringList{presented});
    REQUIRE(spy.count() == 1);

    // Later previews do not take a shot off the table while it lies there.
    const auto id = presented.mid(QStringLiteral("image://pbox-preview/").size());
    for (std::uint64_t later = 1'000; later < 1'020; ++later)
    {
        f.provider.store(later, Pbox::makeTestPattern({4, 4}, 1));
    }
    QSize size;
    REQUIRE_FALSE(f.provider.requestImage(id, &size, {}).isNull());
}

TEST_CASE("the time to the next round follows the session", "[viewmodel]")
{
    Fixture f;
    QSignalSpy time_spy{&f.view_model, &GuestViewModel::nextRoundMsChanged};
    QSignalSpy revision_spy{&f.view_model, &GuestViewModel::nextRoundRevisionChanged};
    REQUIRE(f.view_model.nextRoundMs() == 0);

    f.view_model.startSession(QStringLiteral("single"));
    f.settle();
    f.advance(3s);
    f.camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({600, 400}, 1).view()));
    f.settle();
    REQUIRE(f.view_model.nextRoundMs() == 6000);
    REQUIRE(f.view_model.nextRoundRevision() == 1);
    REQUIRE(time_spy.count() == 1);
    REQUIRE(revision_spy.count() == 1);

    // The time stays the same, so only the revision says that it started over.
    f.view_model.press();
    f.settle();
    REQUIRE(f.view_model.nextRoundMs() == 6000);
    REQUIRE(f.view_model.nextRoundRevision() == 2);
    REQUIRE(time_spy.count() == 1);
    REQUIRE(revision_spy.count() == 2);

    f.advance(6s);
    REQUIRE(f.view_model.nextRoundMs() == 0);
    REQUIRE(f.view_model.nextRoundRevision() == 0);
}

namespace
{
// A collage of two photos whose slots lie in the other order than in the file.
Pbox::PhotoboxConfig duoConfig()
{
    constexpr std::string_view two_slots = R"(<svg xmlns="http://www.w3.org/2000/svg" width="150mm" height="100mm"
         viewBox="0 0 150 100">
      <image id="photo1" x="10" y="10" width="60" height="80"/>
      <image id="photo2" x="80" y="10" width="60" height="80"/>
    </svg>)";
    auto collage = Pbox::CollageTemplate::fromSvg(std::string{two_slots});
    REQUIRE(collage.has_value());
    auto slots = collage->slots(std::vector<std::string>{"photo2", "photo1"});
    REQUIRE(slots.has_value());
    Pbox::PhotoboxConfig config{.sessions = {{.id = "duo", .name = "Collage"}}, .preview_size = {320, 240}};
    config.session_types.emplace("duo",
                                 Pbox::collageSession({.collage = std::move(*collage), .slots = std::move(*slots)}));
    return config;
}
} // namespace

TEST_CASE("a collage that fails after a shot leaves nothing on the screens", "[viewmodel]")
{
    Fixture f;
    f.photobox.configure(duoConfig());
    f.settle();
    f.view_model.startSession(QStringLiteral("duo"));
    f.settle();
    f.advance(3s);
    f.camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({600, 400}, 1).view()));
    f.settle();
    REQUIRE(f.view_model.stackedShots().size() == 1);
    REQUIRE_FALSE(f.view_model.slotBoxes().isEmpty());

    // A collage tries a failed photo once more, and only the second failure ends it.
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        for (int second = 0; second < 30 and f.view_model.screen() != GuestViewModel::Screen::Capturing; ++second)
        {
            f.advance(1s);
        }
        REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Capturing);
        f.camera.failCapture(std::make_exception_ptr(std::runtime_error{"lens cap"}));
        f.settle();
    }
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Idle);
    REQUIRE(f.view_model.stackedShots().isEmpty());
    REQUIRE(f.view_model.slotBoxes().isEmpty());
    REQUIRE(f.view_model.collageAspect() == 0.0);
    REQUIRE(f.view_model.nextRoundMs() == 0);
}

TEST_CASE("the print step names the buzzer only of the session on the screen", "[viewmodel]")
{
    Pbox::PhotoboxConfig config;
    config.sessions = {{.id = "single", .name = "Einzelfoto", .has_buzzer = true},
                       {.id = "other", .name = "Ohne Buzzer"}};
    Fixture f;
    f.photobox.configure(Pbox::Testing::withSingleSessions(std::move(config)));
    f.settle();
    REQUIRE(f.view_model.anyBuzzer());
    REQUIRE_FALSE(f.view_model.sessionBuzzer());
    QSignalSpy spy{&f.view_model, &GuestViewModel::sessionBuzzerChanged};

    SECTION("a session without its own buzzer")
    {
        f.view_model.startSession(QStringLiteral("other"));
        f.settle();
        REQUIRE(f.view_model.anyBuzzer());
        REQUIRE_FALSE(f.view_model.sessionBuzzer());
        REQUIRE(spy.count() == 0);
    }

    SECTION("a session with its own buzzer")
    {
        f.view_model.startSession(QStringLiteral("single"));
        f.settle();
        REQUIRE(f.view_model.sessionBuzzer());
        REQUIRE(spy.count() == 1);
    }
}

TEST_CASE("a collage's slots and shots reach the screen", "[viewmodel]")
{
    Fixture f;
    f.photobox.configure(duoConfig());
    f.settle();
    QSignalSpy boxes_spy{&f.view_model, &GuestViewModel::slotBoxesChanged};
    QSignalSpy aspect_spy{&f.view_model, &GuestViewModel::collageAspectChanged};
    QSignalSpy stack_spy{&f.view_model, &GuestViewModel::stackedShotsChanged};

    f.view_model.startSession(QStringLiteral("duo"));
    f.settle();
    REQUIRE(boxes_spy.count() == 1);
    REQUIRE(aspect_spy.count() == 1);
    REQUIRE(std::abs(f.view_model.collageAspect() - 1.5) <= 0.01);
    const auto boxes = f.view_model.slotBoxes();
    REQUIRE(boxes.size() == 2);
    const auto first = boxes.front().toMap();
    REQUIRE(std::abs(first.value(QStringLiteral("x")).toDouble() - 80.0 / 150.0) <= 0.01);
    REQUIRE(std::abs(first.value(QStringLiteral("y")).toDouble() - 0.1) <= 0.01);
    REQUIRE(std::abs(first.value(QStringLiteral("width")).toDouble() - 0.4) <= 0.01);
    REQUIRE(std::abs(first.value(QStringLiteral("height")).toDouble() - 0.8) <= 0.01);
    REQUIRE(f.view_model.stackedShots().isEmpty());

    f.advance(3s);
    f.camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({600, 400}, 1).view()));
    f.settle();
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::ShotPreview);
    REQUIRE(f.view_model.stackedShots() == QStringList{f.view_model.previewSource()});
    REQUIRE(stack_spy.count() == 1);
    // A later state of the same session repeats its slots, which is no change.
    REQUIRE(boxes_spy.count() == 1);
    REQUIRE(aspect_spy.count() == 1);
}

TEST_CASE("camera readiness follows the camera health", "[viewmodel]")
{
    Fixture f;
    REQUIRE(f.view_model.cameraReady());
    QSignalSpy spy{&f.view_model, &GuestViewModel::cameraReadyChanged};
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.settle();
    REQUIRE_FALSE(f.view_model.cameraReady());
    REQUIRE(spy.count() == 1);
    f.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.settle();
    REQUIRE(f.view_model.cameraReady());
    REQUIRE(spy.count() == 2);
}

TEST_CASE("waiting for the camera is a screen", "[viewmodel]")
{
    Fixture f;
    f.view_model.startSession(QStringLiteral("single"));
    f.settle();
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Countdown);
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.settle();
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::WaitingForCamera);
}

namespace
{
// Shows the second of three photos waiting for a press, like a manual collage.
class WaitingSession final : public Pbox::Session
{
  public:
    WaitingSession(Pbox::SessionContext &context, int &presses)
        : context_{context}
        , presses_{presses}
    {}
    void start() override
    {
        context_.publish({.screen = Pbox::GuestScreen::WaitingForPress, .shot = 2, .shots = 3});
    }
    bool press() override
    {
        ++presses_;
        context_.publish({.screen = Pbox::GuestScreen::Processing, .shot = 3, .shots = 3});
        return true;
    }
    bool makeWay() override
    {
        return false;
    }
    void cameraLost() override
    {}
    void cameraBack() override
    {}

  private:
    Pbox::SessionContext &context_;
    int &presses_;
};

struct WaitingFixture
{
    WaitingFixture()
    {
        settle();
    }
    WaitingFixture(const WaitingFixture &) = delete;
    WaitingFixture &operator=(const WaitingFixture &) = delete;
    WaitingFixture(WaitingFixture &&) = delete;
    WaitingFixture &operator=(WaitingFixture &&) = delete;
    ~WaitingFixture()
    {
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
        QCoreApplication::processEvents();
    }

    void settle()
    {
        manual.executor.runReady();
        QCoreApplication::processEvents();
    }

    Pbox::PhotoboxConfig config()
    {
        Pbox::PhotoboxConfig result{.sessions = {{.id = "duo", .name = "Collage"}}};
        result.session_types.emplace("duo", [this](Pbox::SessionContext &context) -> std::unique_ptr<Pbox::Session> {
            return std::make_unique<WaitingSession>(context, presses);
        });
        return result;
    }

    int presses{0};
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Photobox photobox{manual.runtime(), {.camera = camera}, config()};
    Pbox::Ui::PreviewImageProvider provider;
    GuestViewModel view_model{photobox, provider};
};
} // namespace

TEST_CASE("shots are mirrored", "[viewmodel]")
{
    WaitingFixture f;
    REQUIRE(f.view_model.shot() == 0);
    REQUIRE(f.view_model.shots() == 0);
    QSignalSpy shot_spy{&f.view_model, &GuestViewModel::shotChanged};
    QSignalSpy shots_spy{&f.view_model, &GuestViewModel::shotsChanged};
    f.view_model.startSession(QStringLiteral("duo"));
    f.settle();
    REQUIRE(f.view_model.shot() == 2);
    REQUIRE(f.view_model.shots() == 3);
    REQUIRE(shot_spy.count() == 1);
    REQUIRE(shots_spy.count() == 1);
}

TEST_CASE("collage screens are mapped", "[viewmodel]")
{
    WaitingFixture f;
    f.view_model.startSession(QStringLiteral("duo"));
    f.settle();
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::WaitingForPress);
    f.view_model.press();
    f.settle();
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Processing);
}

TEST_CASE("a press reaches the running session", "[viewmodel]")
{
    WaitingFixture f;
    f.view_model.startSession(QStringLiteral("duo"));
    f.settle();
    f.view_model.press();
    f.settle();
    REQUIRE(f.presses == 1);
}

TEST_CASE("the print offer reaches QML", "[viewmodel][print]")
{
    Fixture f;
    REQUIRE_FALSE(f.view_model.printOffered());
    f.view_model.startSession(QStringLiteral("single"));
    f.settle();
    f.advance(3s);
    f.camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({600, 400}, 1).view()));
    f.settle();
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Presentation);
    REQUIRE(f.view_model.printOffered());
    REQUIRE(f.view_model.copies() == 0);
    REQUIRE(f.view_model.maxCopies() == 3);
    REQUIRE(f.view_model.printConfirmMs() == 4000);

    QSignalSpy copies{&f.view_model, &GuestViewModel::copiesChanged};
    f.view_model.press();
    f.view_model.press();
    f.settle();
    REQUIRE(f.view_model.copies() == 2);
    REQUIRE(copies.count() == 2);
    REQUIRE_FALSE(f.view_model.printSent());
    f.advance(4s);
    REQUIRE(f.view_model.printSent());

    f.advance(6s);
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Idle);
    REQUIRE_FALSE(f.view_model.printOffered());
    REQUIRE(f.view_model.copies() == 0);
}

namespace
{
// A box that keeps its photos and shares them, as one with phone download set up.
struct PhoneFixture
{
    explicit PhoneFixture(std::string wifi_join)
        : photobox{manual.runtime(),
                   {.camera = camera, .services = {.storage = &storage, .share = &share}},
                   withWifi(Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}}),
                            std::move(wifi_join))}
    {
        settle();
    }
    PhoneFixture(const PhoneFixture &) = delete;
    PhoneFixture &operator=(const PhoneFixture &) = delete;
    PhoneFixture(PhoneFixture &&) = delete;
    PhoneFixture &operator=(PhoneFixture &&) = delete;
    ~PhoneFixture()
    {
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
        QCoreApplication::processEvents();
    }

    static Pbox::PhotoboxConfig withWifi(Pbox::PhotoboxConfig config, std::string wifi_join)
    {
        config.wifi_join = std::move(wifi_join);
        return config;
    }

    void settle()
    {
        manual.executor.runReady();
        QCoreApplication::processEvents();
    }

    void present()
    {
        view_model.startSession(QStringLiteral("single"));
        settle();
        manual.executor.advanceBy(3s);
        QCoreApplication::processEvents();
        camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({600, 400}, 1).view()));
        settle();
    }

    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestStorage storage;
    Pbox::Testing::TestShare share;
    Pbox::Photobox photobox;
    Pbox::Ui::PreviewImageProvider provider;
    GuestViewModel view_model{photobox, provider};
};
} // namespace

TEST_CASE("the phone offer reaches QML", "[viewmodel][phone]")
{
    PhoneFixture f{"WIFI:T:nopass;S:Photobox;;"};
    QSignalSpy offered{&f.view_model, &GuestViewModel::phoneOfferedChanged};
    QSignalSpy wifi{&f.view_model, &GuestViewModel::wifiQrSourceChanged};
    QSignalSpy download{&f.view_model, &GuestViewModel::downloadQrSourceChanged};
    QSignalSpy url{&f.view_model, &GuestViewModel::downloadUrlChanged};
    f.present();
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Presentation);
    REQUIRE(f.view_model.phoneOffered());
    REQUIRE(f.view_model.downloadUrl() == QStringLiteral("http://box/d/page-1/"));
    REQUIRE(f.view_model.downloadQrSource() ==
            Pbox::Ui::QrImageProvider::source(QStringLiteral("http://box/d/page-1/")));
    REQUIRE(f.view_model.wifiQrSource() ==
            Pbox::Ui::QrImageProvider::source(QStringLiteral("WIFI:T:nopass;S:Photobox;;")));
    REQUIRE(offered.count() == 1);
    REQUIRE(wifi.count() == 1);
    REQUIRE(download.count() == 1);
    REQUIRE(url.count() == 1);

    // A download keeps the result up for the download duration.
    f.manual.executor.advanceBy(45s);
    QCoreApplication::processEvents();
    REQUIRE(f.view_model.screen() == GuestViewModel::Screen::Idle);
    REQUIRE_FALSE(f.view_model.phoneOffered());
    REQUIRE(f.view_model.wifiQrSource().isEmpty());
    REQUIRE(f.view_model.downloadQrSource().isEmpty());
    REQUIRE(f.view_model.downloadUrl().isEmpty());
    REQUIRE(offered.count() == 2);
    REQUIRE(wifi.count() == 2);
    REQUIRE(download.count() == 2);
    REQUIRE(url.count() == 2);
}

TEST_CASE("without Wi-Fi only the download code is offered", "[viewmodel][phone]")
{
    PhoneFixture f{""};
    f.present();
    REQUIRE(f.view_model.phoneOffered());
    REQUIRE(f.view_model.wifiQrSource().isEmpty());
    REQUIRE_FALSE(f.view_model.downloadQrSource().isEmpty());
}

TEST_CASE("the look and the buzzers reach the screens", "[viewmodel]")
{
    Fixture f;
    REQUIRE(f.view_model.titleFont().isEmpty());
    REQUIRE_FALSE(f.view_model.anyBuzzer());
    QSignalSpy look{&f.view_model, &GuestViewModel::lookChanged};
    QSignalSpy buzzers{&f.view_model, &GuestViewModel::anyBuzzerChanged};
    Pbox::PhotoboxConfig config;
    config.sessions = {{.id = "single", .name = "Einzelfoto", .color_rgb = 0xC2185B, .has_buzzer = true}};
    config.look = {.event_name = "Anna & Ben", .paper_rgb = 0x112233, .title_font = "/data/fonts/schoen.ttf"};
    f.photobox.configure(Pbox::Testing::withSingleSessions(std::move(config)));
    f.settle();
    REQUIRE(look.count() == 1);
    REQUIRE(buzzers.count() == 1);
    REQUIRE(f.view_model.anyBuzzer());
    REQUIRE(f.view_model.eventName() == QStringLiteral("Anna & Ben"));
    REQUIRE(f.view_model.paperColor() == QColor{0x11, 0x22, 0x33});
    REQUIRE(f.view_model.titleFont() == QUrl::fromLocalFile(QStringLiteral("/data/fonts/schoen.ttf")));
}

TEST_CASE("a low disk reaches the screens as one change", "[viewmodel][space]")
{
    Fixture f;
    REQUIRE_FALSE(f.view_model.spaceWarning());
    REQUIRE(f.view_model.freeGigabytes() == Catch::Approx(-1.0));
    QSignalSpy changed{&f.view_model, &GuestViewModel::spaceWarningChanged};

    f.storage.setFreeBytes(1'400'000'000);
    f.settle();
    REQUIRE(f.view_model.spaceWarning());
    REQUIRE(f.view_model.freeGigabytes() == Catch::Approx(1.4));
    REQUIRE_FALSE(f.view_model.savesFailing());
    REQUIRE(changed.count() == 1);

    f.storage.setFreeBytes(1'400'000'000);
    f.settle();
    REQUIRE(changed.count() == 1);

    f.storage.setFreeBytes(3'000'000'000);
    f.settle();
    REQUIRE_FALSE(f.view_model.spaceWarning());
    REQUIRE(f.view_model.freeGigabytes() == Catch::Approx(-1.0));
    REQUIRE(changed.count() == 2);
}

TEST_CASE("failing saves with unknown space still warn", "[viewmodel][space]")
{
    Fixture f;
    f.storage.setFreeBytes(std::nullopt);
    f.storage.failWrites();
    f.view_model.startSession(QStringLiteral("single"));
    f.settle();
    f.advance(3s);
    f.camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({600, 400}, 1).view()));
    f.settle();
    REQUIRE(f.view_model.spaceWarning());
    REQUIRE(f.view_model.savesFailing());
    REQUIRE(f.view_model.freeGigabytes() == Catch::Approx(-1.0));
}

TEST_CASE("device warnings reach the screens as one change", "[viewmodel][warnings]")
{
    Fixture f;
    REQUIRE(f.view_model.warnings().isEmpty());
    QSignalSpy changed{&f.view_model, &GuestViewModel::warningsChanged};

    auto text =
        PBOX_WARNING_TEXT("EventStorage", "Speicher fast voll: noch %1 GB frei. Bitte sagt dem Personal Bescheid.");
    text.values = {1.4};
    const Pbox::GuestWarning warning{
        .id = "storage.low-space", .importance = Pbox::WarningImportance::Notice, .text = text};
    f.storage.setWarnings({warning});
    f.settle();
    const auto warnings = f.view_model.warnings();
    REQUIRE(warnings.size() == 1);
    const auto entry = warnings.front().toMap();
    REQUIRE(entry.value(QStringLiteral("id")).toString() == QStringLiteral("storage.low-space"));
    REQUIRE(entry.value(QStringLiteral("text")).toString() ==
            QStringLiteral("Speicher fast voll: noch 1,4 GB frei. Bitte sagt dem Personal Bescheid."));
    REQUIRE(changed.count() == 1);

    f.storage.setWarnings({warning});
    f.settle();
    REQUIRE(changed.count() == 1);
}

// The screens' tests run on a stub, which would not notice if a name on the real model changed.
TEST_CASE("the real model has the names the guest screens use", "[guest]")
{
    const auto &meta = Pbox::Ui::GuestViewModel::staticMetaObject;
    for (const auto *name : {"screen",       "cameraReady",    "paused",        "sessions",      "recentShots",
                             "stackedShots", "slotBoxes",      "collageAspect", "nextRoundMs",   "nextRoundRevision",
                             "eventName",    "anyBuzzer",      "sessionBuzzer", "previewSource", "countdown",
                             "shot",         "shots",          "printOffered",  "copies",        "maxCopies",
                             "printSent",    "printConfirmMs", "phoneOffered",  "wifiQrSource",  "downloadQrSource",
                             "downloadUrl",  "spaceWarning",   "freeGigabytes", "savesFailing",  "warnings"})
    {
        CAPTURE(name);
        REQUIRE(meta.indexOfProperty(name) >= 0);
    }
    REQUIRE(meta.indexOfMethod("press()") >= 0);
    REQUIRE(meta.indexOfMethod("startSession(QString)") >= 0);
}
