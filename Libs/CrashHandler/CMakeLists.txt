# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxCrashHandler STATIC)
add_library(Photobox::CrashHandler ALIAS PhotoboxCrashHandler)
photobox_library(PhotoboxCrashHandler)

target_sources(
    PhotoboxCrashHandler
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES Include/Pbox/CrashHandler/CrashHandler.hpp
    PRIVATE Source/CrashHandler.cpp
)
target_link_libraries(PhotoboxCrashHandler PRIVATE cpptrace::cpptrace)

# Turning addresses into names is not safe inside a signal handler, so a program of its own does that.
# see https://github.com/jeremy-rifkin/cpptrace/blob/main/docs/signal-safe-tracing.md
add_executable(PhotoboxSignalTracer Source/SignalTracer.cpp)
set_target_properties(
    PhotoboxSignalTracer
    PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
)
target_compile_options(PhotoboxSignalTracer PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(PhotoboxSignalTracer PRIVATE cpptrace::cpptrace)
install(
    TARGETS PhotoboxSignalTracer
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# The sanitizers keep their own reports, so there is no handler to test under them.
if(BUILD_TESTING AND NOT SANITIZE_ADDRESS AND NOT SANITIZE_THREAD)
    add_executable(CrashProbe Tests/CrashProbe.cpp)
    set_target_properties(
        CrashProbe
        PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
    )
    target_link_libraries(CrashProbe PRIVATE Photobox::CrashHandler)
    add_executable(CrashStuckTracer Tests/StuckTracer.cpp)
    set_target_properties(
        CrashStuckTracer
        PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
    )
    foreach(
        mode
        IN
        ITEMS segv abort throw thread heap together missing stuck
    )
        add_test(
            NAME CrashHandler.${mode}
            COMMAND
                ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:CrashProbe>
                -DTRACER=$<TARGET_FILE:PhotoboxSignalTracer>
                -DSTUCK_TRACER=$<TARGET_FILE:CrashStuckTracer> -DMODE=${mode} -P
                ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ExpectCrashTrace.cmake
        )
    endforeach()
endif()
