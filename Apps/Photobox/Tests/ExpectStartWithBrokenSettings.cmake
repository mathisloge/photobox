# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Starts the app on a settings folder and checks it copes:
# MODE=broken writes a broken box.json, which must be reported and kept.
# MODE=first starts on an empty folder, which must get a first event.
# MODE=developer sets developer mode, which must pick the fake camera.
# MODE=collage adds a collage with its template and one whose template is
# missing, which must be reported while the box still starts.
# MODE=printer names a printer nobody answers at, which must not stop the box.
# MODE=storage names a WebDAV target nobody answers at and leaves a stale
# upload queue entry, which must be dropped while the box still starts.
# MODE=buzzers names a buzzer nobody answers at, which must not stop the box.
# MODE=phone sets up the Wi-Fi and phone download, whose server must start and
# whose Wi-Fi password must never reach the log.
file(REMOVE_RECURSE "${DATA}")
file(MAKE_DIRECTORY "${DATA}")
set(broken_box "{\"current_event\": \"x\",")
set(camera_option --camera fake)
if(MODE STREQUAL "broken")
    file(WRITE "${DATA}/box.json" "${broken_box}")
elseif(MODE STREQUAL "developer")
    file(WRITE "${DATA}/box.json" "{\"developer_mode\": true}")
    set(camera_option "")
elseif(MODE STREQUAL "printer")
    # Port 9 is the discard port, where no printer ever listens.
    set(printer_uri "ipp://127.0.0.1:9/ipp/print")
    file(
        WRITE "${DATA}/box.json"
        "{\"printer\": {\"destination\": \"${printer_uri}\", \"options\": {}}}"
    )
elseif(MODE STREQUAL "storage")
    set(event "${DATA}/events/mein-event")
    file(MAKE_DIRECTORY "${event}")
    file(
        WRITE "${DATA}/box.json"
        "{\"current_event\": \"mein-event\", \"storage\": [{\"id\": \"cloud\", \"webdav\": {\"url\": \"http://127.0.0.1:9/dav\", \"user\": \"box\", \"password\": \"x\"}}]}"
    )
    file(WRITE "${event}/event.json" "{\"name\": \"Mein Event\"}")
    file(WRITE "${event}/uploads.txt" "cloud\tphotos/gone.jpg\n")
elseif(MODE STREQUAL "buzzers")
    set(event "${DATA}/events/mein-event")
    file(MAKE_DIRECTORY "${event}")
    file(
        WRITE "${DATA}/box.json"
        "{\"current_event\": \"mein-event\", \"esphome\": [{\"id\": \"button-1\", \"kind\": \"buzzer\", \"url\": \"http://127.0.0.1:9\"}]}"
    )
    file(
        WRITE "${event}/event.json"
        "{\"sessions\": [{\"id\": \"single\", \"name\": \"Einzelfoto\", \"triggers\": [\"button-1\"]}]}"
    )
elseif(MODE STREQUAL "phone")
    # Each build tree gets its own port, so test runs of several trees at once rarely collide.
    string(MD5 data_hash "${DATA}")
    string(SUBSTRING "${data_hash}" 0 3 port_offset)
    math(EXPR phone_port "20000 + 0x${port_offset}")
    set(event "${DATA}/events/mein-event")
    file(MAKE_DIRECTORY "${event}")
    file(
        WRITE "${DATA}/box.json"
        "{\"current_event\": \"mein-event\", \"wifi\": {\"ssid\": \"Photobox\", \"password\": \"geheim123\"}, \"phone_download\": {\"address\": \"http://127.0.0.1:${phone_port}\", \"port\": ${phone_port}}}"
    )
    file(WRITE "${event}/event.json" "{\"name\": \"Mein Event\"}")
elseif(MODE STREQUAL "collage")
    set(event "${DATA}/events/mein-event")
    file(MAKE_DIRECTORY "${event}/templates")
    file(COPY_FILE "${TEMPLATE}" "${event}/templates/two-slots.svg")
    file(WRITE "${DATA}/box.json" "{\"current_event\": \"mein-event\"}")
    file(
        WRITE "${event}/event.json"
        [=[{
  "sessions": [
    {"id": "single", "name": "Einzelfoto"},
    {"id": "duo", "name": "Collage",
     "collage": {"template_file": "templates/two-slots.svg", "slots": ["photo1", "photo2"], "capture": "manual"}},
    {"id": "lost", "name": "Kaputt",
     "collage": {"template_file": "templates/missing.svg", "slots": ["photo1"]}}
  ]
}
]=]
    )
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
elseif(MODE STREQUAL "collage")
    if(
        NOT output
            MATCHES
            "sessions\\[2\\]\\.collage\\.template_file: the template file cannot be read"
    )
        message(FATAL_ERROR "The missing template was not reported.\n${output}")
    endif()
    if(output MATCHES "sessions\\[1\\]")
        message(
            FATAL_ERROR
            "The working collage was reported as a problem.\n${output}"
        )
    endif()
elseif(MODE STREQUAL "developer")
    if(NOT output MATCHES "Using the fake camera")
        message(
            FATAL_ERROR
            "Developer mode did not pick the fake camera.\n${output}"
        )
    endif()
elseif(MODE STREQUAL "printer")
    if(NOT output MATCHES "Printing to ipp://127.0.0.1:9/ipp/print")
        message(
            FATAL_ERROR
            "The printer from box.json was not used.\n${output}"
        )
    endif()
    if(NOT output MATCHES "has a problem")
        message(
            FATAL_ERROR
            "The unreachable printer was not reported.\n${output}"
        )
    endif()
elseif(MODE STREQUAL "storage")
    if(NOT output MATCHES "Uploading to cloud")
        message(
            FATAL_ERROR
            "The storage target from box.json was not used.\n${output}"
        )
    endif()
    if(NOT output MATCHES "photos/gone.jpg' to 'cloud' was dropped")
        message(FATAL_ERROR "The stale queue entry was not dropped.\n${output}")
    endif()
elseif(MODE STREQUAL "buzzers")
    if(NOT output MATCHES "Buzzer button-1 at http://127.0.0.1:9")
        message(FATAL_ERROR "The buzzer from box.json was not used.\n${output}")
    endif()
    if(NOT output MATCHES "http://127.0.0.1:9 cannot be reached")
        message(
            FATAL_ERROR
            "The unreachable buzzer was not reported.\n${output}"
        )
    endif()
    # A settings line means the trigger or the device did not reach the box as written.
    if(output MATCHES "Settings:")
        message(FATAL_ERROR "The buzzer settings were not taken.\n${output}")
    endif()
elseif(MODE STREQUAL "phone")
    if(NOT output MATCHES "Phone download at http://127.0.0.1:${phone_port}")
        message(FATAL_ERROR "The phone download did not start.\n${output}")
    endif()
    if(output MATCHES "geheim123")
        message(FATAL_ERROR "The Wi-Fi password reached the log.\n${output}")
    endif()
    if(output MATCHES "Settings:")
        message(FATAL_ERROR "The phone settings were not taken.\n${output}")
    endif()
elseif(MODE STREQUAL "first")
    if(NOT EXISTS "${DATA}/events/mein-event/event.json")
        message(FATAL_ERROR "The first start created no event.\n${output}")
    endif()
else()
    message(FATAL_ERROR "Unknown MODE '${MODE}'")
endif()
