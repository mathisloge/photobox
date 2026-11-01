# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxLogging2 STATIC)
add_library(Photobox::Logging2 ALIAS PhotoboxLogging2)
photobox_library(PhotoboxLogging2)

target_sources(
    PhotoboxLogging2
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Logging/LogBuffer.hpp
                Include/Pbox/Logging/Logger.hpp
    PRIVATE Source/LogBuffer.cpp Source/Logger.cpp Source/RecentLogSink.hpp
)
target_link_libraries(PhotoboxLogging2 PUBLIC quill::quill)

photobox_add_tests(
    LoggingTests
    SOURCES Tests/LogBuffer.test.cpp Tests/Logger.test.cpp
    LIBS Photobox::Logging2
)
