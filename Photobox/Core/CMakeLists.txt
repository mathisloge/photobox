# SPDX-FileCopyrightText: 2025 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_qml_module(
    PhotoboxCore
    URI "Photobox.Core"
    STATIC
    SOURCES
        Theme.hpp
        ICamera.hpp
        ICamera.cpp
        MockCamera.hpp
        MockCamera.cpp
        ImageStorage.hpp
        ImageStorage.cpp
        ImageProvider.hpp
        ImageProvider.cpp
        ApplicationState.hpp
        CollageSettings.hpp
        CaptureSessionFactory.hpp
        CaptureSessionFactory.cpp
        CaptureSessionManager.hpp
        CaptureSessionManager.cpp
        RemoteTrigger.cpp
        RemoteTrigger.hpp
        RemoteTriggerId.hpp
        IRemoteTriggerFactory.hpp
        CameraLed.cpp
        CameraLed.hpp
        CrashCollection.cpp
        CrashCollection.hpp
        Scheduler.cpp
        Scheduler.hpp
        ICaptureSession.cpp
        ICaptureSession.hpp
        IdleCaptureSession.hpp
        IdleCaptureSession.cpp
        CaptureManager.hpp
        CaptureManager.cpp
        CapturePipeline.hpp
        CapturePipeline.cpp
        CaptureSessionCoordinator.hpp
        CaptureSessionCoordinator.cpp
        TriggerController.hpp
        TriggerController.cpp
        SessionEffectController.hpp
        SessionEffectController.cpp
        SystemStatusCode.hpp
        SystemStatusManager.hpp
        SystemStatusManager.cpp
        SystemStatusModel.cpp
        SystemStatusModel.hpp
        SystemStatusClient.hpp
        SystemStatusClient.cpp
        TriggerManager.hpp
        TriggerManager.cpp
        Countdown.hpp
        Countdown.cpp
        SvgFontCache.hpp
        SvgFontCache.cpp
)

add_library(Photobox::Core ALIAS PhotoboxCore)
add_library(Photobox::CorePlugin ALIAS PhotoboxCoreplugin)

target_include_directories(PhotoboxCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(
    PhotoboxCore
    PUBLIC
        Qt6::Quick
        Qt6::PrintSupport
        Qt6::Multimedia
        Boost::headers
        STDEXEC::stdexec
        STDEXEC::asioexec
        cpptrace::cpptrace
        lunasvg::lunasvg
        nlohmann_json::nlohmann_json
        fmt::fmt
        Photobox::Utils
        Photobox::Logging
)
