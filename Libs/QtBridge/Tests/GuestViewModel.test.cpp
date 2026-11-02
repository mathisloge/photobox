// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCoreApplication>
#include <QSignalSpy>
#include <chrono>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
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
    Pbox::Photobox photobox{manual.runtime(),
                            {.camera = camera, .services = {.printer = &printer}},
                            Pbox::Testing::withSingleSessions(
                                {.sessions = {{.id = "single", .name = "Einzelfoto", .color_rgb = 0xC2185B}}})};
    Pbox::Ui::PreviewImageProvider provider;
    GuestViewModel view_model{photobox, provider};

    Fixture()
    {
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

TEST_CASE("the provider keeps only the two newest previews", "[viewmodel]")
{
    Pbox::Ui::PreviewImageProvider provider;
    provider.store(1, Pbox::makeTestPattern({4, 4}, 1));
    provider.store(2, Pbox::makeTestPattern({4, 4}, 2));
    provider.store(3, Pbox::makeTestPattern({4, 4}, 3));
    QSize size;
    REQUIRE(provider.requestImage(QStringLiteral("1"), &size, {}).isNull());
    REQUIRE_FALSE(provider.requestImage(QStringLiteral("2"), &size, {}).isNull());
    REQUIRE_FALSE(provider.requestImage(QStringLiteral("3"), &size, {}).isNull());
    REQUIRE(provider.requestImage(QStringLiteral("garbage"), &size, {}).isNull());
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
