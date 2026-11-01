# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxCore2 STATIC)
add_library(Photobox::Core2 ALIAS PhotoboxCore2)
photobox_library(PhotoboxCore2)

target_sources(
    PhotoboxCore2
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Core/AsioExecutor.hpp
                Include/Pbox/Core/Buzzer.hpp
                Include/Pbox/Core/Camera.hpp
                Include/Pbox/Core/CameraLight.hpp
                Include/Pbox/Core/CameraSettings.hpp
                Include/Pbox/Core/CaptureMode.hpp
                Include/Pbox/Core/DeviceHealth.hpp
                Include/Pbox/Core/DeviceSenders.hpp
                Include/Pbox/Core/Executor.hpp
                Include/Pbox/Core/GuestState.hpp
                Include/Pbox/Core/Lights.hpp
                Include/Pbox/Core/Photobox.hpp
                Include/Pbox/Core/PhotoShare.hpp
                Include/Pbox/Core/PhotoStorage.hpp
                Include/Pbox/Core/Printer.hpp
                Include/Pbox/Core/PrintMode.hpp
                Include/Pbox/Core/QrCode.hpp
                Include/Pbox/Core/Runtime.hpp
                Include/Pbox/Core/Scheduler.hpp
                Include/Pbox/Core/Session.hpp
                Include/Pbox/Core/StorageTarget.hpp
    PRIVATE
        Source/AsioExecutor.cpp
        Source/Lights.cpp
        Source/Photobox.cpp
        Source/QrCode.cpp
)
target_link_libraries(
    PhotoboxCore2
    PUBLIC STDEXEC::stdexec Photobox::Imaging
    PRIVATE Boost::headers Photobox::Logging2 PkgConfig::qrcodegen
)

photobox_add_tests(
    CoreTests
    SOURCES
        Tests/AsioExecutor.test.cpp
        Tests/Lights.test.cpp
        Tests/Photobox.test.cpp
        Tests/QrCode.test.cpp
        Tests/Scheduler.test.cpp
    LIBS Photobox::Core2 Photobox::TestSupport
)
