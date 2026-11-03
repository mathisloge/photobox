// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QStandardPaths>
#include <QTimer>
#include <QWindow>
#include <algorithm>
#include <array>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>
#include <Pbox/Box/BoxController.hpp>
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/CrashHandler/CrashHandler.hpp>
#include <Pbox/Devices/FakeCamera.hpp>
#include <Pbox/Devices/GPhoto2/GPhoto2Camera.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <Pbox/Settings/SettingsStore.hpp>
#include <Pbox/Ui/AdminViewModel.hpp>
#include <Pbox/Ui/Backend.hpp>
#include <Pbox/Ui/CollagePreviewProvider.hpp>
#include <Pbox/Ui/GuestTranslation.hpp>
#include <Pbox/Ui/GuestViewModel.hpp>
#include <Pbox/Ui/PreviewImageProvider.hpp>
#include <Pbox/Ui/QrImageProvider.hpp>
#include <Pbox/Ui/QtLogging.hpp>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(Photobox_GuestPlugin)
Q_IMPORT_QML_PLUGIN(Photobox_BridgePlugin)
Q_IMPORT_QML_PLUGIN(Photobox_AdminPlugin)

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

// A running camera and its settings, which are the same object behind two interfaces.
struct CameraParts
{
    std::unique_ptr<Pbox::Camera> camera;
    Pbox::CameraSettings &settings;
};

template <class ConcreteCamera>
CameraParts partsOf(std::unique_ptr<ConcreteCamera> camera)
{
    auto &settings = static_cast<Pbox::CameraSettings &>(*camera);
    return {.camera = std::move(camera), .settings = settings};
}

// One camera the app can run. The camera thread is only used by cameras that
// block on their device.
struct CameraBackend
{
    std::string_view name;
    CameraParts (*make)(Pbox::ExecutorScheduler camera_thread, Pbox::Runtime runtime);
};

// Supporting another camera means adding it here.
constexpr std::array kCameraBackends{
    CameraBackend{.name = "gphoto2",
                  .make =
                      [](Pbox::ExecutorScheduler camera_thread, Pbox::Runtime runtime) {
                          return partsOf(std::make_unique<Pbox::GPhoto2Camera>(
                              camera_thread, runtime, Pbox::GPhoto2::makeLibGPhoto2Factory()));
                      }},
    CameraBackend{.name = "fake",
                  .make = [](Pbox::ExecutorScheduler /*camera_thread*/,
                             Pbox::Runtime runtime) { return partsOf(std::make_unique<Pbox::FakeCamera>(runtime)); }},
};

const CameraBackend *findCameraBackend(std::string_view name)
{
    const auto it = std::ranges::find(kCameraBackends, name, &CameraBackend::name);
    return it == kCameraBackends.end() ? nullptr : &*it;
}

QString cameraBackendNames()
{
    QStringList names;
    for (const auto &backend : kCameraBackends)
    {
        names.append(QString::fromUtf8(backend.name));
    }
    return names.join(QStringLiteral(", "));
}

// The guest screen's size, which previews are decoded to.
constexpr Pbox::Size kPreviewSize{1920, 1080};

int run(int argc, char *argv[])
{
    QGuiApplication app{argc, argv};
    // The settings folder is named after this, so it must not follow the program's name.
    QCoreApplication::setApplicationName(QStringLiteral("Photobox"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PHOTOBOX_VERSION));
    Pbox::Ui::installGuestTranslation(app);

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption fullscreen_option{QStringList{QStringLiteral("f"), QStringLiteral("fullscreen")},
                                               QStringLiteral("Show the guest screen in fullscreen.")};
    const QCommandLineOption camera_option{
        QStringLiteral("camera"),
        QStringLiteral("The camera to use: %1. Without it, developer mode in the box settings picks fake, "
                       "otherwise gphoto2.")
            .arg(cameraBackendNames()),
        QStringLiteral("camera")};
    const QCommandLineOption data_option{QStringLiteral("data"),
                                         QStringLiteral("The folder with the box settings and the events."),
                                         QStringLiteral("folder"),
                                         QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)};
    const QCommandLineOption quit_option{QStringLiteral("quit-after-ms"),
                                         QStringLiteral("Quit after the given time. Used by the smoke test."),
                                         QStringLiteral("milliseconds")};
    QCommandLineOption throw_option{QStringLiteral("throw-after-start"),
                                    QStringLiteral("Fail right after starting. Used by the smoke test.")};
    throw_option.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(fullscreen_option);
    parser.addOption(camera_option);
    parser.addOption(data_option);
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
    // An empty folder name would put the settings into whatever folder the box was started from.
    const auto data_folder = parser.value(data_option).toStdString();
    if (data_folder.empty())
    {
        LOG_CRITICAL(logger_app(), "There is no settings folder. Pass one with --data");
        return EXIT_FAILURE;
    }
    // Only the camera choice is needed before the box exists. The controller reads the files again and reports their
    // mistakes.
    const bool developer_mode = Pbox::SettingsStore{data_folder}.box().developer_mode;

    // Developer mode runs the fake camera, so the box can be tried without one.
    std::string camera_name{"gphoto2"};
    if (parser.isSet(camera_option))
    {
        camera_name = parser.value(camera_option).toStdString();
    }
    else if (developer_mode)
    {
        camera_name = "fake";
    }
    const auto *camera_backend = findCameraBackend(camera_name);
    if (camera_backend == nullptr)
    {
        LOG_CRITICAL(logger_app(), "--camera must be one of {}", cameraBackendNames().toStdString());
        return EXIT_FAILURE;
    }
    LOG_INFO(logger_app(), "Using the {} camera", camera_name);

    // The core gets one thread so its state never needs locks. Blocking work
    // like decoding runs on the workers. libgphoto2 gets its own thread,
    // because a camera call can block for seconds.
    // The settings get a thread of their own, because reading them and building devices can block.
    // Declared first, so it goes last: every other thread may hand work back to it until it stops.
    Pbox::AsioExecutor settings_thread{"pbox-settings"};
    Pbox::AsioExecutor core{"pbox-core"};
    Pbox::AsioExecutor workers{"pbox-work", 2};
    Pbox::AsioExecutor camera_thread{"pbox-camera"};
    // CUPS calls block as well, and must not hold up the camera.
    Pbox::AsioExecutor printer_thread{"pbox-printer"};
    // Photos are written here, so a slow USB stick never holds up the core.
    Pbox::AsioExecutor storage_thread{"pbox-storage"};
    const Pbox::Runtime runtime{.core = Pbox::ExecutorScheduler{core}, .workers = Pbox::ExecutorScheduler{workers}};

    // Created only after the guard below exists, so a failure while building
    // one of them still shuts down the parts that were already built.
    std::unique_ptr<Pbox::Camera> camera;
    std::optional<Pbox::BoxController> box;

    // Everything that calls into the view model or the bridge stops before
    // they go away. The executors keep running until then, because the
    // camera finishes its last work on them.
    bool shut_down{false};
    std::function<void()> shutdown = [&] {
        if (std::exchange(shut_down, true))
        {
            return;
        }
        // The box and its devices first, because the box uses the camera.
        if (box.has_value())
        {
            stdexec::sync_wait(box->shutdown());
        }
        if (camera != nullptr)
        {
            stdexec::sync_wait(camera->shutdown());
        }
        Pbox::Ui::Backend::setInstance(nullptr);
    };
    const ShutdownGuard shutdown_before_exit{shutdown};

    auto parts = camera_backend->make(Pbox::ExecutorScheduler{camera_thread}, runtime);
    camera = std::move(parts.camera);
    box.emplace(Pbox::BoxControllerOptions{.data_folder = data_folder,
                                           .runtime = runtime,
                                           .settings_thread = Pbox::ExecutorScheduler{settings_thread},
                                           .printer_thread = Pbox::ExecutorScheduler{printer_thread},
                                           .storage_thread = Pbox::ExecutorScheduler{storage_thread},
                                           .camera = *camera,
                                           .camera_settings = &parts.settings,
                                           .preview_size = kPreviewSize});

    int exit_code{EXIT_FAILURE};
    {
        // The engine takes ownership of the provider.
        auto *previews = new Pbox::Ui::PreviewImageProvider; // NOLINT(cppcoreguidelines-owning-memory)
        Pbox::Ui::GuestViewModel guest{box->photobox(), *previews};
        Pbox::Ui::AdminViewModel admin{*box};
        Pbox::Ui::Backend backend{guest, admin};
        Pbox::Ui::Backend::setInstance(&backend);
        camera->setLiveViewSink(guest.liveView()->sink());

        QQmlApplicationEngine engine;
        // Declared after the engine, so the camera and the core stop while the
        // engine and the view model still exist.
        const ShutdownGuard shutdown_before_engine{shutdown};
        engine.addImageProvider(QString::fromLatin1(Pbox::Ui::PreviewImageProvider::kProviderId), previews);
        // The engine takes ownership of the provider.
        auto *codes = new Pbox::Ui::QrImageProvider; // NOLINT(cppcoreguidelines-owning-memory)
        engine.addImageProvider(QString::fromLatin1(Pbox::Ui::QrImageProvider::kProviderId), codes);
        // The engine takes ownership of the provider, and the controller is shut down before the engine goes.
        auto *collages = new Pbox::Ui::CollagePreviewProvider; // NOLINT(cppcoreguidelines-owning-memory)
        engine.addImageProvider(QString::fromLatin1(Pbox::Ui::CollagePreviewProvider::kProviderId), collages);
        admin.collage()->setPreviews(collages);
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

    // Every thread that may still hand work to the settings thread stops before it.
    // A post wakes its target only after the work was handed over, so a thread
    // may still be inside it while the settings thread already finished.
    core.stop();
    workers.stop();
    camera_thread.stop();
    printer_thread.stop();
    storage_thread.stop();
    settings_thread.stop();
    return exit_code;
}
} // namespace

int main(int argc, char *argv[])
{
    // Before anything else, so a crash during the start leaves a trace too.
    const auto crash_handler = Pbox::installCrashHandler(Pbox::besideThisProgram("PhotoboxSignalTracer"));
    Pbox::setupLogging();
    Pbox::Ui::installQtMessageHandler();
    // The box runs on without it, because a guest's evening matters more than a trace.
    if (not crash_handler)
    {
        LOG_WARNING(logger_app(), "A crash would leave no stack trace: {}", crash_handler.error().message());
    }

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
