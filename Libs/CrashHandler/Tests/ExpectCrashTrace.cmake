# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Lets the probe crash and checks what is left. The timeout matters: a handler
# that waits for a tracer that never finishes would keep a broken box alive.
set(probe_mode "${MODE}")
set(tracer "${TRACER}")
if(MODE STREQUAL "missing")
    set(probe_mode "segv")
    set(tracer "${TRACER}-does-not-exist")
endif()
execute_process(
    COMMAND "${PROBE}" "${probe_mode}" "${tracer}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
    TIMEOUT 20
)
if(result EQUAL 0 OR result MATCHES "timeout")
    message(
        FATAL_ERROR
        "The probe must die of its crash, but got '${result}'.\n${output}"
    )
endif()
if(MODE STREQUAL "missing")
    if(NOT output MATCHES "does-not-exist")
        message(FATAL_ERROR "The missing tracer was not named.\n${output}")
    endif()
    return()
endif()
if(NOT output MATCHES "Stack trace" OR NOT output MATCHES "#1 ")
    message(FATAL_ERROR "There is no stack trace.\n${output}")
endif()
if(MODE STREQUAL "throw" AND NOT output MATCHES "the probe threw this")
    message(FATAL_ERROR "The exception's message is missing.\n${output}")
endif()
