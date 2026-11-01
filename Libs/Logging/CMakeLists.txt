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
    PRIVATE
        Source/LogBuffer.cpp
        Source/Logger.cpp
        Source/RecentLogSink.hpp
        Source/StartLevel.hpp
)
target_link_libraries(PhotoboxLogging2 PUBLIC quill::quill)

# quill drops log calls below this level when compiling. The trace lines that
# follow a problem step by step use TRACE_L1, so they stay in and are turned on
# at runtime with PHOTOBOX_LOG_LEVEL. A slim build can compile them out here.
set(PHOTOBOX_LOG_COMPILE_LEVEL
    "TRACE_L1"
    CACHE STRING
    "Lowest log level compiled in: TRACE_L3, TRACE_L2, TRACE_L1, DEBUG, INFO, WARNING, ERROR or CRITICAL"
)
set_property(
    CACHE PHOTOBOX_LOG_COMPILE_LEVEL
    PROPERTY
        STRINGS TRACE_L3 TRACE_L2 TRACE_L1 DEBUG INFO WARNING ERROR CRITICAL
)
target_compile_definitions(
    PhotoboxLogging2
    PUBLIC
        QUILL_COMPILE_ACTIVE_LOG_LEVEL=QUILL_COMPILE_ACTIVE_LOG_LEVEL_${PHOTOBOX_LOG_COMPILE_LEVEL}
)

photobox_add_tests(
    LoggingTests
    SOURCES
        Tests/LogBuffer.test.cpp
        Tests/Logger.test.cpp
        Tests/StartLevel.test.cpp
    LIBS Photobox::Logging2
)
if(TARGET LoggingTests)
    # The level parsing is checked directly, because the environment is read once per process.
    target_include_directories(LoggingTests PRIVATE Source)
endif()
