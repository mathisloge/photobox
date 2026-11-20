# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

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
                Include/Pbox/Devices/GPhoto2/GPhoto2Camera.hpp
                Include/Pbox/Devices/GPhoto2/SettingNames.hpp
    PRIVATE
        Source/CaptureFiles.cpp
        Source/CaptureFiles.hpp
        Source/GPhoto2Camera.cpp
        Source/Handles.hpp
        Source/LibGPhoto2Device.cpp
        Source/SettingNames.cpp
        Source/Widget.cpp
        Source/Widget.hpp
)
target_link_libraries(
    PhotoboxGPhoto2Camera
    PUBLIC Photobox::Core
    PRIVATE Boost::headers PkgConfig::gphoto2 Photobox::Logging
)

photobox_add_tests(
    GPhoto2Tests
    SOURCES
        Tests/CameraRig.hpp
        Tests/CaptureFiles.test.cpp
        Tests/FakeDevice.hpp
        Tests/GPhoto2Camera.test.cpp
        Tests/GPhoto2CameraSettings.test.cpp
        Tests/PhotoboxWithGPhoto2.test.cpp
        Tests/SettingNames.test.cpp
        Tests/Widget.test.cpp
    LIBS Photobox::GPhoto2Camera PkgConfig::gphoto2 Photobox::TestSupport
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
        # There is one camera, so its tests must never overlap.
        RESOURCE_LOCK camera
    )
endif()

# Runs against libgphoto2's virtual camera. The Nix build and dev shell pass
# PHOTOBOX_VCAMERA_PREFIX, a libgphoto2 build that only contains that camera.
if(BUILD_TESTING AND PHOTOBOX_VCAMERA_PREFIX)
    file(
        GLOB vcamera_iolib
        "${PHOTOBOX_VCAMERA_PREFIX}/lib/libgphoto2_port/*/vusb.so"
    )
    file(
        GLOB vcamera_camlib
        "${PHOTOBOX_VCAMERA_PREFIX}/lib/libgphoto2/*/ptp2.so"
    )
    if(NOT vcamera_iolib OR NOT vcamera_camlib)
        message(
            FATAL_ERROR
            "PHOTOBOX_VCAMERA_PREFIX does not contain the virtual camera drivers"
        )
    endif()
    # Only one libgphoto2 version is ever installed under the prefix.
    list(GET vcamera_iolib 0 vcamera_iolib)
    list(GET vcamera_camlib 0 vcamera_camlib)
    cmake_path(GET vcamera_iolib PARENT_PATH vcamera_iolibs)
    cmake_path(GET vcamera_camlib PARENT_PATH vcamera_camlibs)
    photobox_add_tests(
        GPhoto2VirtualCameraTests
        SOURCES Tests/VirtualCamera.test.cpp
        LIBS Photobox::GPhoto2Camera
        ENVIRONMENT "IOLIBS=${vcamera_iolibs}" "CAMLIBS=${vcamera_camlibs}"
    )
endif()
