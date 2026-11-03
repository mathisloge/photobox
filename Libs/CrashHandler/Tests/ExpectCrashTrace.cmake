# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Lets the probe crash and checks what is left. The timeout matters most: a
# handler that hangs would keep a broken box alive instead of letting it die.
set(probe_mode "${MODE}")
set(tracer "${TRACER}")
if(MODE STREQUAL "missing")
    set(probe_mode "segv")
    set(tracer "${TRACER}-does-not-exist")
elseif(MODE STREQUAL "stuck")
    set(probe_mode "segv")
    set(tracer "${STUCK_TRACER}")
endif()
execute_process(
    COMMAND "${PROBE}" "${probe_mode}" "${tracer}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
    TIMEOUT 40
)
# CMake reports a process that died of a signal with words, and an exit code with a number.
if(result MATCHES "^[0-9]+$" OR result MATCHES "timeout")
    message(
        FATAL_ERROR
        "The probe must die of a signal, but got '${result}'.\n${output}"
    )
endif()
if(MODE STREQUAL "missing")
    if(NOT output MATCHES "does-not-exist")
        message(FATAL_ERROR "The missing tracer was not named.\n${output}")
    endif()
    return()
endif()
# When two threads crash or the tracer hangs, dying at once is all that can be asked.
if(MODE STREQUAL "together" OR MODE STREQUAL "stuck")
    return()
endif()
if(NOT output MATCHES "Stack trace" OR NOT output MATCHES "#1 ")
    message(FATAL_ERROR "There is no stack trace.\n${output}")
endif()
if(MODE STREQUAL "throw" AND NOT output MATCHES "the probe threw this")
    message(FATAL_ERROR "The exception's message is missing.\n${output}")
endif()
