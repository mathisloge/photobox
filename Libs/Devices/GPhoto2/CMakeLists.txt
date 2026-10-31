# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# The legacy tree already owns Photobox::GPhoto2.
add_library(PhotoboxGPhoto2Camera STATIC)
add_library(Photobox::GPhoto2Camera ALIAS PhotoboxGPhoto2Camera)
photobox_library(PhotoboxGPhoto2Camera)

target_sources(
    PhotoboxGPhoto2Camera
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Devices/GPhoto2/Device.hpp
                Include/Pbox/Devices/GPhoto2/SettingNames.hpp
    PRIVATE
        Source/Handles.hpp
        Source/LibGPhoto2Device.cpp
        Source/SettingNames.cpp
        Source/Widget.cpp
        Source/Widget.hpp
)
target_link_libraries(
    PhotoboxGPhoto2Camera
    PUBLIC Photobox::Core2
    PRIVATE PkgConfig::gphoto2 Photobox::Logging2
)

photobox_add_tests(
    GPhoto2Tests
    SOURCES Tests/SettingNames.test.cpp Tests/Widget.test.cpp
    LIBS Photobox::GPhoto2Camera PkgConfig::gphoto2
)
if(TARGET GPhoto2Tests)
    # The widget tests check the internal conversion directly.
    target_include_directories(GPhoto2Tests PRIVATE Source)
endif()

if(BUILD_TESTING AND PHOTOBOX_HARDWARE_TESTS)
    photobox_add_tests(
        GPhoto2HardwareTests
        SOURCES Tests/Hardware.test.cpp
        LIBS Photobox::GPhoto2Camera
    )
endif()
