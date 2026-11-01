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
            FILES
                Include/Pbox/Testing/Drive.hpp
                Include/Pbox/Testing/TestBuzzer.hpp
                Include/Pbox/Testing/ManualExecutor.hpp
                Include/Pbox/Testing/Sessions.hpp
                Include/Pbox/Testing/TempDir.hpp
                Include/Pbox/Testing/TestCamera.hpp
                Include/Pbox/Testing/TestPrinter.hpp
                Include/Pbox/Testing/TestShare.hpp
                Include/Pbox/Testing/TestStorage.hpp
                Include/Pbox/Testing/TestTarget.hpp
    PRIVATE
        Source/ManualExecutor.cpp
        Source/TestBuzzer.cpp
        Source/PendingOperation.hpp
        Source/TempDir.cpp
        Source/TestCamera.cpp
        Source/TestPrinter.cpp
        Source/TestShare.cpp
        Source/TestStorage.cpp
        Source/TestTarget.cpp
)
target_link_libraries(
    PhotoboxTestSupport
    PUBLIC Photobox::Core2 Photobox::Sessions
)

photobox_add_tests(
    TestSupportTests
    SOURCES Tests/ManualExecutor.test.cpp Tests/TestCamera.test.cpp Tests/TestPrinter.test.cpp
    LIBS Photobox::TestSupport
)
