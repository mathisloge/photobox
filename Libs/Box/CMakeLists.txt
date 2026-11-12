# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxBox STATIC)
add_library(Photobox::Box ALIAS PhotoboxBox)
photobox_library(PhotoboxBox)

target_sources(
    PhotoboxBox
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Box/AdminRequests.hpp
                Include/Pbox/Box/BoxController.hpp
                Include/Pbox/Box/Devices.hpp
                Include/Pbox/Box/DeviceStatus.hpp
                Include/Pbox/Box/DeviceStatusBoard.hpp
                Include/Pbox/Box/EventFonts.hpp
                Include/Pbox/Box/FileImport.hpp
    PRIVATE
        Source/AdminRequests.cpp
        Source/BoxController.cpp
        Source/Devices.cpp
        Source/DeviceStatusBoard.cpp
        Source/EventFonts.cpp
        Source/FileImport.cpp
        Source/Peripherals.cpp
        Source/Peripherals.hpp
        Source/PhoneDownload.cpp
        Source/PhoneDownload.hpp
        Source/StorageTargets.cpp
        Source/StorageTargets.hpp
)
target_link_libraries(
    PhotoboxBox
    PUBLIC Photobox::Core Photobox::Settings
    PRIVATE
        Boost::headers
        Photobox::Storage
        Photobox::CupsPrinter
        Photobox::WebDavTarget
        Photobox::EspHome
        Photobox::Download
        Photobox::Logging
        Photobox::Net
        Photobox::Files
)

photobox_add_tests(
    BoxTests
    SOURCES
        Tests/AdminRequests.test.cpp
        Tests/BoxController.test.cpp
        Tests/DeviceStatusBoard.test.cpp
        Tests/EventFonts.test.cpp
        Tests/FakeDevices.hpp
        Tests/FileImport.test.cpp
        Tests/Peripherals.test.cpp
        Tests/StorageTargets.test.cpp
    LIBS
        Photobox::Box
        Photobox::Storage
        Photobox::WebDavTarget
        Photobox::TestSupport
        Photobox::Logging
)
if(TARGET BoxTests)
    # The storage targets' kind table is checked directly.
    target_include_directories(BoxTests PRIVATE Source)
    target_compile_definitions(
        BoxTests
        PRIVATE
            PBOX_BOX_TEST_FONT="${PROJECT_SOURCE_DIR}/Libs/GuestUi/Fonts/GreatVibes-Regular.ttf"
    )
endif()
