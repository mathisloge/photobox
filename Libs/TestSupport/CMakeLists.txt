# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Helpers that only tests use, so the library exists only when testing.
if(NOT BUILD_TESTING)
    return()
endif()

add_library(PhotoboxTestSupport STATIC)
add_library(Photobox::TestSupport ALIAS PhotoboxTestSupport)
photobox_library(PhotoboxTestSupport)

target_sources(
    PhotoboxTestSupport
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES Include/Pbox/Testing/ManualExecutor.hpp
    PRIVATE Source/ManualExecutor.cpp
)
target_link_libraries(PhotoboxTestSupport PUBLIC Photobox::Core2)

photobox_add_tests(
    TestSupportTests
    SOURCES Tests/ManualExecutor.test.cpp
    LIBS Photobox::TestSupport
)
