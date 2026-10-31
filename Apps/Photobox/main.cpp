// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QTimer>
#include <QWindow>
#include <functional>
#include <utility>
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Devices/FakeCamera.hpp>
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
} // namespace

int main(int argc, char *argv[])
{
    Pbox::setupLogging();
    Pbox::Ui::installQtMessageHandler();

    const QGuiApplication app{argc, argv};
    QCoreApplication::setApplicationName(QStringLiteral("Photobox"));

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption fullscreen_option{QStringList{QStringLiteral("f"), QStringLiteral("fullscreen")},
                                               QStringLiteral("Show the guest screen in fullscreen.")};
    const QCommandLineOption quit_option{QStringLiteral("quit-after-ms"),
                                         QStringLiteral("Quit after the given time. Used by the smoke test."),
                                         QStringLiteral("milliseconds")};
    parser.addOption(fullscreen_option);
    parser.addOption(quit_option);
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

    // The core gets one thread so its state never needs locks. Blocking work
    // like decoding runs on the workers.
    Pbox::AsioExecutor core{"pbox-core"};
    Pbox::AsioExecutor workers{"pbox-work", 2};
    const Pbox::Runtime runtime{.core = Pbox::ExecutorScheduler{core}, .workers = Pbox::ExecutorScheduler{workers}};

    Pbox::FakeCamera camera{runtime};
    Pbox::Photobox photobox{runtime, camera, skeletonConfig()};

    // Everything that calls into the view model or the bridge stops before
    // they go away. The executors keep running until then.
    bool shut_down{false};
    std::function<void()> shutdown = [&] {
        if (std::exchange(shut_down, true))
        {
            return;
        }
        stdexec::sync_wait(photobox.shutdown());
        stdexec::sync_wait(camera.shutdown());
        Pbox::Ui::Backend::setInstance(nullptr);
    };
    const ShutdownGuard shutdown_before_exit{shutdown};

    int exit_code{EXIT_FAILURE};
    {
        // The engine takes ownership of the provider.
        auto *previews = new Pbox::Ui::PreviewImageProvider; // NOLINT(cppcoreguidelines-owning-memory)
        Pbox::Ui::GuestViewModel guest{photobox, *previews};
        Pbox::Ui::Backend backend{guest};
        Pbox::Ui::Backend::setInstance(&backend);
        camera.setLiveViewSink(guest.liveView()->sink());
        // Declared after the view model, so it runs before the view model is destroyed.
        const ShutdownGuard shutdown_before_view_model{shutdown};

        QQmlApplicationEngine engine;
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
            if (quit_after_ms > 0)
            {
                QTimer::singleShot(quit_after_ms, &app, &QCoreApplication::quit);
            }
            exit_code = QCoreApplication::exec();
        }
    }

    core.stop();
    workers.stop();
    return exit_code;
}
