# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# A box already holds its events in this folder, so its name must never change with the program's.
file(REMOVE_RECURSE "${XDG}")
execute_process(
    COMMAND
        ${CMAKE_COMMAND} -E env "XDG_DATA_HOME=${XDG}" "${APP}" --camera fake
        --quit-after-ms 1000
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The app failed with '${result}'.\n${output}")
endif()
if(NOT EXISTS "${XDG}/Photobox/events/mein-event/event.json")
    message(FATAL_ERROR "The settings are not in ${XDG}/Photobox.\n${output}")
endif()
