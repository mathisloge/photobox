// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QTimer>
#include <QWindow>
#include <exception>
#include <functional>
#include <optional>
#include <stdexcept>
#include <utility>
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Devices/FakeCamera.hpp>
#include <Pbox/Devices/GPhoto2/GPhoto2Camera.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <Pbox/Ui/Backend.hpp>
#include <Pbox/Ui/GuestViewModel.hpp>
#include <Pbox/Ui/PreviewImageProvider.hpp>
#include <Pbox/Ui/QtLogging.hpp>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(Photobox_GuestPlugin)
Q_IMPORT_QML_PLUGIN(Photobox_BridgePlugin)

DEFINE_LOGGER(app);

namespace
{
// Runs on every way out of a scope, including exceptions. Without it an
// exception would skip shutdown() and the real error would be hidden behind
// the "destroyed before shutdown" termination.
class ShutdownGuard
{
  public:
    explicit ShutdownGuard(std::function<void()> &shutdown)
        : shutdown_{shutdown}
    {}
    ShutdownGuard(const ShutdownGuard &) = delete;
    ShutdownGuard &operator=(const ShutdownGuard &) = delete;
    ShutdownGuard(ShutdownGuard &&) = delete;
    ShutdownGuard &operator=(ShutdownGuard &&) = delete;
    ~ShutdownGuard()
    {
        shutdown_();
    }

  private:
    std::function<void()> &shutdown_;
};

// Until settings arrive, the skeleton offers two fixed sessions.
Pbox::PhotoboxConfig skeletonConfig()
{
    return {.sessions = {{.id = "single", .name = "Einzelfoto", .color_rgb = 0xC2185B},
                         {.id = "single-2", .name = "Noch eins", .color_rgb = 0x7B5E57}}};
}

int run(int argc, char *argv[])
{
    const QGuiApplication app{argc, argv};
    QCoreApplication::setApplicationName(QStringLiteral("Photobox"));

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption fullscreen_option{QStringList{QStringLiteral("f"), QStringLiteral("fullscreen")},
                                               QStringLiteral("Show the guest screen in fullscreen.")};
    const QCommandLineOption camera_option{QStringLiteral("camera"),
                                           QStringLiteral("The camera to use: gphoto2 or fake."),
                                           QStringLiteral("camera"),
                                           QStringLiteral("gphoto2")};
    const QCommandLineOption quit_option{QStringLiteral("quit-after-ms"),
                                         QStringLiteral("Quit after the given time. Used by the smoke test."),
                                         QStringLiteral("milliseconds")};
    QCommandLineOption throw_option{QStringLiteral("throw-after-start"),
                                    QStringLiteral("Fail right after starting. Used by the smoke test.")};
    throw_option.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(fullscreen_option);
    parser.addOption(camera_option);
    parser.addOption(quit_option);
    parser.addOption(throw_option);
    parser.process(app);

    // Checked before anything starts, so a typo cannot turn the smoke test
    // into an instant quit that passes.
    int quit_after_ms{0};
    if (parser.isSet(quit_option))
    {
        bool valid{false};
        quit_after_ms = parser.value(quit_option).toInt(&valid);
        if (not valid or quit_after_ms <= 0)
        {
            LOG_CRITICAL(logger_app(), "--quit-after-ms needs a positive number of milliseconds");
            return EXIT_FAILURE;
        }
    }
    const auto camera_kind = parser.value(camera_option);
    if (camera_kind != QStringLiteral("gphoto2") and camera_kind != QStringLiteral("fake"))
    {
        LOG_CRITICAL(logger_app(), "--camera must be gphoto2 or fake");
        return EXIT_FAILURE;
    }

    // The core gets one thread so its state never needs locks. Blocking work
    // like decoding runs on the workers. libgphoto2 gets its own thread,
    // because a camera call can block for seconds.
    Pbox::AsioExecutor core{"pbox-core"};
    Pbox::AsioExecutor workers{"pbox-work", 2};
    Pbox::AsioExecutor camera_thread{"pbox-camera"};
    const Pbox::Runtime runtime{.core = Pbox::ExecutorScheduler{core}, .workers = Pbox::ExecutorScheduler{workers}};

    // Created only after the guard below exists, so a failure while building
    // one of them still shuts down the parts that were already built.
    std::optional<Pbox::FakeCamera> fake_camera;
    std::optional<Pbox::GPhoto2Camera> gphoto2_camera;
    std::optional<Pbox::Photobox> photobox;

    // Everything that calls into the view model or the bridge stops before
    // they go away. The executors keep running until then, because the
    // camera finishes its last work on them.
    bool shut_down{false};
    std::function<void()> shutdown = [&] {
        if (std::exchange(shut_down, true))
        {
            return;
        }
        if (photobox.has_value())
        {
            stdexec::sync_wait(photobox->shutdown());
        }
        if (fake_camera.has_value())
        {
            stdexec::sync_wait(fake_camera->shutdown());
        }
        if (gphoto2_camera.has_value())
        {
            stdexec::sync_wait(gphoto2_camera->shutdown());
        }
        Pbox::Ui::Backend::setInstance(nullptr);
    };
    const ShutdownGuard shutdown_before_exit{shutdown};

    Pbox::Camera *camera{nullptr};
    if (camera_kind == QStringLiteral("fake"))
    {
        camera = &fake_camera.emplace(runtime);
    }
    else
    {
        camera = &gphoto2_camera.emplace(
            Pbox::ExecutorScheduler{camera_thread}, runtime, Pbox::GPhoto2::makeLibGPhoto2Factory());
    }
    photobox.emplace(runtime, *camera, skeletonConfig());

    int exit_code{EXIT_FAILURE};
    {
        // The engine takes ownership of the provider.
        auto *previews = new Pbox::Ui::PreviewImageProvider; // NOLINT(cppcoreguidelines-owning-memory)
        Pbox::Ui::GuestViewModel guest{*photobox, *previews};
        Pbox::Ui::Backend backend{guest};
        Pbox::Ui::Backend::setInstance(&backend);
        camera->setLiveViewSink(guest.liveView()->sink());

        QQmlApplicationEngine engine;
        // Declared after the engine, so the camera and the core stop while the
        // engine and the view model still exist.
        const ShutdownGuard shutdown_before_engine{shutdown};
        engine.addImageProvider(QString::fromLatin1(Pbox::Ui::PreviewImageProvider::kProviderId), previews);
        engine.setInitialProperties({{QStringLiteral("visibility"),
                                      parser.isSet(fullscreen_option) ? QWindow::FullScreen : QWindow::Windowed}});
        engine.loadFromModule("Photobox.Guest", "GuestWindow");

        if (engine.rootObjects().isEmpty())
        {
            LOG_CRITICAL(logger_app(), "The guest window could not be loaded");
        }
        else
        {
            if (parser.isSet(throw_option))
            {
                throw std::runtime_error{"--throw-after-start was given"};
            }
            if (quit_after_ms > 0)
            {
                QTimer::singleShot(quit_after_ms, &app, &QCoreApplication::quit);
            }
            exit_code = QCoreApplication::exec();
        }
    }

    core.stop();
    workers.stop();
    camera_thread.stop();
    return exit_code;
}
} // namespace

int main(int argc, char *argv[])
{
    Pbox::setupLogging();
    Pbox::Ui::installQtMessageHandler();

    // Without a handler GCC may terminate without unwinding, and the shutdown
    // guards below would never run.
    try
    {
        return run(argc, argv);
    }
    catch (const std::exception &error)
    {
        LOG_CRITICAL(logger_app(), "The photobox stopped because of an error: {}", error.what());
    }
    catch (...)
    {
        LOG_CRITICAL(logger_app(), "The photobox stopped because of an unknown error");
    }
    return EXIT_FAILURE;
}
