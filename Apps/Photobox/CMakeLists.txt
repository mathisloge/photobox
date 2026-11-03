# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_executable(Photobox main.cpp)
target_compile_options(Photobox PRIVATE -Wall -Wextra -Wpedantic)
target_compile_definitions(
    Photobox
    PRIVATE PHOTOBOX_VERSION="${PROJECT_VERSION}"
)
add_sanitizers(Photobox)
target_link_libraries(
    Photobox
    PRIVATE
        Qt6::Gui
        Qt6::Quick
        Photobox::Box
        Photobox::Core
        Photobox::CrashHandler
        Photobox::FakeCamera
        Photobox::GPhoto2Camera
        Photobox::GuestUi
        Photobox::GuestUiPlugin
        Photobox::AdminUi
        Photobox::AdminUiPlugin
        Photobox::Logging
        Photobox::QtBridge
        Photobox::QtBridgePlugin
        Photobox::Settings
)

# The crash handler starts it when the box crashes, so the box is not complete without it.
add_dependencies(Photobox PhotoboxSignalTracer)

install(TARGETS Photobox RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(BUILD_TESTING)
    # Every test brings its own settings folder in the build tree, so the app
    # never touches the home folder. The Nix sandbox has no writable home.
    set(test_data "${CMAKE_CURRENT_BINARY_DIR}/test-data")
    # Every run starts from empty folders, so an old run cannot hide a first-start bug.
    add_test(
        NAME Photobox.cleanTestData
        COMMAND ${CMAKE_COMMAND} -E rm -rf ${test_data}
    )
    set_tests_properties(
        Photobox.cleanTestData
        PROPERTIES FIXTURES_SETUP photobox_test_data
    )
    add_test(
        NAME Photobox.smoke
        COMMAND
            Photobox --camera fake --data ${test_data}/smoke --quit-after-ms
            3000
    )
    add_test(
        NAME Photobox.cleanFailure
        COMMAND
            ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:Photobox>
            -DDATA=${test_data}/clean-failure -P
            ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ExpectCleanFailure.cmake
    )
    add_test(NAME Photobox.version COMMAND Photobox --version)
    set_tests_properties(
        Photobox.version
        PROPERTIES PASS_REGULAR_EXPRESSION "${PROJECT_VERSION}"
    )
    add_test(
        NAME Photobox.defaultDataFolder
        COMMAND
            ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:Photobox>
            -DXDG=${test_data}/xdg -P
            ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ExpectDefaultDataFolder.cmake
    )
    foreach(
        mode
        IN
        ITEMS broken first developer collage printer storage buzzers phone
    )
        add_test(
            NAME Photobox.${mode}Settings
            COMMAND
                ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:Photobox>
                -DDATA=${test_data}/${mode} -DMODE=${mode}
                -DTEMPLATE=${PROJECT_SOURCE_DIR}/Libs/Collage/Tests/Templates/two-slots.svg
                -P
                ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ExpectStartWithBrokenSettings.cmake
        )
    endforeach()
    set_tests_properties(
        Photobox.smoke
        Photobox.cleanFailure
        Photobox.version
        Photobox.defaultDataFolder
        Photobox.brokenSettings
        Photobox.firstSettings
        Photobox.developerSettings
        Photobox.collageSettings
        Photobox.printerSettings
        Photobox.storageSettings
        Photobox.buzzersSettings
        Photobox.phoneSettings
        PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
            FIXTURES_REQUIRED photobox_test_data
    )
endif()
