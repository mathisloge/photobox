# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Runs the app with --throw-after-start and checks that it fails the clean way:
# exit code 1, the error in the log, and no shutdown that was skipped.
execute_process(
    COMMAND "${APP}" --camera fake --data "${DATA}" --throw-after-start
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
)
if(NOT result EQUAL 1)
    message(FATAL_ERROR "Expected exit code 1 but got '${result}'.\n${output}")
endif()
if(NOT output MATCHES "--throw-after-start was given")
    message(FATAL_ERROR "The error was not logged.\n${output}")
endif()
if(output MATCHES "destroyed before shutdown")
    message(FATAL_ERROR "Shutdown was skipped while unwinding.\n${output}")
endif()
