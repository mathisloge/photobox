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
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Core/Lights.hpp>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Devices/Cups/CupsPrinter.hpp>
#include <Pbox/Devices/FakeCamera.hpp>
#include <Pbox/Devices/GPhoto2/GPhoto2Camera.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <Pbox/Settings/PhotoboxConfig.hpp>
#include <Pbox/Settings/SettingsStore.hpp>
#include <Pbox/Storage/EventStorage.hpp>
#include <Pbox/Ui/Backend.hpp>
#include <Pbox/Ui/GuestViewModel.hpp>
#include <Pbox/Ui/PreviewImageProvider.hpp>
#include <Pbox/Ui/QrImageProvider.hpp>
#include <Pbox/Ui/QtLogging.hpp>
#include <QtQml/qqmlextensionplugin.h>
#include "Peripherals.hpp"
#include "PhoneDownload.hpp"
#include "StorageTargets.hpp"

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
    const QGuiApplication app{argc, argv};
    QCoreApplication::setApplicationName(QStringLiteral("Photobox"));

    QCommandLineParser parser;
    parser.addHelpOption();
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
    // Mistakes in the files never stop the box. They are only reported here
    // until the admin menu can show them.
    const Pbox::SettingsStore settings{data_folder};
    for (const auto &problem : settings.problems())
    {
        LOG_WARNING(logger_app(), "Settings: {}", Pbox::describe(problem));
    }
    LOG_INFO(logger_app(), "Running the event '{}'", settings.currentEventId());

    // Developer mode runs the fake camera, so the box can be tried without one.
    std::string camera_name{"gphoto2"};
    if (parser.isSet(camera_option))
    {
        camera_name = parser.value(camera_option).toStdString();
    }
    else if (settings.box().developer_mode)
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
    std::unique_ptr<Pbox::Printer> printer;
    std::unique_ptr<Pbox::EventStorage> storage;
    std::unique_ptr<Pbox::PhotoShare> share;
    Pbox::Peripherals peripherals;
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
        // A press must not reach a box that is shutting down, so the buzzers are cut off first.
        for (auto &[id, buzzer] : peripherals.buzzers)
        {
            buzzer->setPressObserver({});
        }
        if (photobox.has_value())
        {
            stdexec::sync_wait(photobox->shutdown());
        }
        // The box prints, keeps photos and lights the buzzers through these, so they go after it.
        // Each one is asked to stop before any is waited for, so the slowest sets the wait and not their sum.
        std::vector<Pbox::ShutdownSender> stopping;
        if (printer != nullptr)
        {
            stopping.push_back(printer->shutdown());
        }
        if (storage != nullptr)
        {
            stopping.push_back(storage->shutdown());
        }
        if (share != nullptr)
        {
            stopping.push_back(share->shutdown());
        }
        for (auto &[id, buzzer] : peripherals.buzzers)
        {
            stopping.push_back(buzzer->shutdown());
        }
        if (peripherals.camera_light != nullptr)
        {
            stopping.push_back(peripherals.camera_light->shutdown());
        }
        for (auto &device : stopping)
        {
            stdexec::sync_wait(std::move(device));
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
    // A camera applies these on every connect and right away when it is connected already.
    parts.settings.setDesiredSettings(settings.event().camera);
    auto prepared = Pbox::toPhotoboxConfig(settings.event(), settings.eventFolder(), kPreviewSize);
    for (const auto &problem : prepared.problems)
    {
        LOG_WARNING(logger_app(), "Settings: {}", Pbox::describe(problem));
    }
    if (const auto &printer_settings = settings.box().printer)
    {
        LOG_INFO(logger_app(), "Printing to {}", printer_settings->destination);
        printer =
            std::make_unique<Pbox::CupsPrinter>(Pbox::ExecutorScheduler{printer_thread},
                                                Pbox::CupsPrinterOptions{.destination = printer_settings->destination,
                                                                         .options = printer_settings->options});
    }
    storage = std::make_unique<Pbox::EventStorage>(
        Pbox::ExecutorScheduler{storage_thread},
        Pbox::EventStorageOptions{.event_folder = settings.eventFolder(), .event_id = settings.currentEventId()},
        Pbox::makeStorageTargets(settings.box().storage));
    auto phone = Pbox::makePhoneDownload(settings.box(), settings.eventFolder());
    share = std::move(phone.share);
    prepared.config.wifi_join = std::move(phone.wifi_join);
    peripherals = Pbox::makePeripherals(settings.box().esphome);
    std::vector<Pbox::BuzzerLink> buzzer_links;
    for (auto &[id, buzzer] : peripherals.buzzers)
    {
        const auto session = prepared.config.buzzers.find(id);
        buzzer_links.push_back(
            {.buzzer = *buzzer,
             .session_id = session == prepared.config.buzzers.end() ? std::string{} : session->second});
    }
    for (const auto &[buzzer_id, session_id] : prepared.config.buzzers)
    {
        if (std::ranges::none_of(peripherals.buzzers, [&](const auto &entry) { return entry.first == buzzer_id; }))
        {
            LOG_WARNING(logger_app(),
                        "Settings: the session {} lists the buzzer {}, which is not a working buzzer",
                        session_id,
                        buzzer_id);
        }
    }
    photobox.emplace(runtime,
                     Pbox::PhotoboxDevices{.camera = *camera,
                                           .services = {.printer = printer.get(),
                                                        .storage = storage.get(),
                                                        .share = share.get(),
                                                        .buzzers = std::move(buzzer_links),
                                                        .camera_light = peripherals.camera_light.get()}},
                     std::move(prepared.config));
    // Presses only reach the box once it exists.
    for (auto &[id, buzzer] : peripherals.buzzers)
    {
        buzzer->setPressObserver([&box = *photobox, id] { box.pressBuzzer(id); });
    }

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
        // The engine takes ownership of the provider.
        auto *codes = new Pbox::Ui::QrImageProvider; // NOLINT(cppcoreguidelines-owning-memory)
        engine.addImageProvider(QString::fromLatin1(Pbox::Ui::QrImageProvider::kProviderId), codes);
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
