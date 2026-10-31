# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxFakeCamera STATIC)
add_library(Photobox::FakeCamera ALIAS PhotoboxFakeCamera)
photobox_library(PhotoboxFakeCamera)

target_sources(
    PhotoboxFakeCamera
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES Include/Pbox/Devices/FakeCamera.hpp
    PRIVATE Source/FakeCamera.cpp
)
target_link_libraries(PhotoboxFakeCamera PUBLIC Photobox::Core2)

photobox_add_tests(
    FakeCameraTests
    SOURCES Tests/FakeCamera.test.cpp
    LIBS Photobox::FakeCamera Photobox::TestSupport
)
