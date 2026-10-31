# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Starts the app on a settings folder and checks it copes:
# MODE=broken writes a broken box.json, which must be reported and kept.
# MODE=first starts on an empty folder, which must get a first event.
# MODE=developer sets developer mode, which must pick the fake camera.
file(REMOVE_RECURSE "${DATA}")
file(MAKE_DIRECTORY "${DATA}")
set(broken_box "{\"current_event\": \"x\",")
set(camera_option --camera fake)
if(MODE STREQUAL "broken")
    file(WRITE "${DATA}/box.json" "${broken_box}")
elseif(MODE STREQUAL "developer")
    file(WRITE "${DATA}/box.json" "{\"developer_mode\": true}")
    set(camera_option "")
endif()

execute_process(
    COMMAND "${APP}" ${camera_option} --data "${DATA}" --quit-after-ms 2000
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Expected exit code 0 but got '${result}'.\n${output}")
endif()

if(MODE STREQUAL "broken")
    if(NOT output MATCHES "box.json: line")
        message(FATAL_ERROR "The broken box.json was not reported.\n${output}")
    endif()
    file(READ "${DATA}/box.json" box_after)
    if(NOT box_after STREQUAL broken_box)
        message(
            FATAL_ERROR
            "The broken box.json was overwritten.\n${box_after}"
        )
    endif()
elseif(MODE STREQUAL "developer")
    if(NOT output MATCHES "Using the fake camera")
        message(
            FATAL_ERROR
            "Developer mode did not pick the fake camera.\n${output}"
        )
    endif()
elseif(MODE STREQUAL "first")
    if(NOT EXISTS "${DATA}/events/mein-event/event.json")
        message(FATAL_ERROR "The first start created no event.\n${output}")
    endif()
else()
    message(FATAL_ERROR "Unknown MODE '${MODE}'")
endif()
