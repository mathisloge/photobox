# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxCore STATIC)
add_library(Photobox::Core ALIAS PhotoboxCore)
photobox_library(PhotoboxCore)

target_sources(
    PhotoboxCore
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Core/AsioExecutor.hpp
                Include/Pbox/Core/Buzzer.hpp
                Include/Pbox/Core/Camera.hpp
                Include/Pbox/Core/CameraLight.hpp
                Include/Pbox/Core/CameraPhoto.hpp
                Include/Pbox/Core/CameraSettings.hpp
                Include/Pbox/Core/CaptureMode.hpp
                Include/Pbox/Core/DeviceHealth.hpp
                Include/Pbox/Core/Describe.hpp
                Include/Pbox/Core/DeviceSenders.hpp
                Include/Pbox/Core/Executor.hpp
                Include/Pbox/Core/GuestState.hpp
                Include/Pbox/Core/GuestWarning.hpp
                Include/Pbox/Core/Lights.hpp
                Include/Pbox/Core/Offload.hpp
                Include/Pbox/Core/Photobox.hpp
                Include/Pbox/Core/PhotoShare.hpp
                Include/Pbox/Core/PhotoStorage.hpp
                Include/Pbox/Core/Printer.hpp
                Include/Pbox/Core/PrintMode.hpp
                Include/Pbox/Core/QrCode.hpp
                Include/Pbox/Core/Runtime.hpp
                Include/Pbox/Core/Scheduler.hpp
                Include/Pbox/Core/Session.hpp
                Include/Pbox/Core/Stops.hpp
                Include/Pbox/Core/StorageTarget.hpp
                Include/Pbox/Core/WarningBoard.hpp
                Include/Pbox/Core/WarningSource.hpp
    PRIVATE
        Source/AsioExecutor.cpp
        Source/Lights.cpp
        Source/Photobox.cpp
        Source/QrCode.cpp
        Source/WarningBoard.cpp
)
target_link_libraries(
    PhotoboxCore
    PUBLIC STDEXEC::stdexec Photobox::Imaging
    PRIVATE Boost::headers Photobox::Logging PkgConfig::qrcodegen
)

photobox_add_tests(
    CoreTests
    SOURCES
        Tests/AsioExecutor.test.cpp
        Tests/DeviceSenders.test.cpp
        Tests/Describe.test.cpp
        Tests/Lights.test.cpp
        Tests/Offload.test.cpp
        Tests/Photobox.test.cpp
        Tests/QrCode.test.cpp
        Tests/Scheduler.test.cpp
        Tests/Stops.test.cpp
        Tests/WarningBoard.test.cpp
    LIBS Photobox::Core Photobox::TestSupport
)
