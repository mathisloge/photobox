# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Named PhotoboxNext until the old app is removed.
qt_add_executable(PhotoboxNext main.cpp)
target_compile_options(PhotoboxNext PRIVATE -Wall -Wextra -Wpedantic)
add_sanitizers(PhotoboxNext)
target_link_libraries(
    PhotoboxNext
    PRIVATE
        Qt6::Gui
        Qt6::Quick
        Photobox::Core2
        Photobox::FakeCamera
        Photobox::GPhoto2Camera
        Photobox::GuestUi
        Photobox::GuestUiPlugin
        Photobox::Logging2
        Photobox::QtBridge
        Photobox::QtBridgePlugin
)

if(BUILD_TESTING)
    add_test(
        NAME PhotoboxNext.smoke
        COMMAND PhotoboxNext --camera fake --quit-after-ms 3000
    )
    add_test(
        NAME PhotoboxNext.cleanFailure
        COMMAND
            ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:PhotoboxNext> -P
            ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ExpectCleanFailure.cmake
    )
    set_tests_properties(
        PhotoboxNext.smoke
        PhotoboxNext.cleanFailure
        PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()
