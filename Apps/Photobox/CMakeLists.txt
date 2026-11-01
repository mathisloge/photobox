# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Named PhotoboxNext until the old app is removed.
qt_add_executable(
    PhotoboxNext
    main.cpp
    Peripherals.cpp
    Peripherals.hpp
    PhoneDownload.cpp
    PhoneDownload.hpp
    StorageTargets.cpp
    StorageTargets.hpp
)
target_compile_options(PhotoboxNext PRIVATE -Wall -Wextra -Wpedantic)
add_sanitizers(PhotoboxNext)
target_link_libraries(
    PhotoboxNext
    PRIVATE
        Qt6::Gui
        Qt6::Quick
        Photobox::Core2
        Photobox::CupsPrinter
        Photobox::EspHome
        Photobox::Download
        Photobox::FakeCamera
        Photobox::GPhoto2Camera
        Photobox::GuestUi
        Photobox::GuestUiPlugin
        Photobox::Logging2
        Photobox::QtBridge
        Photobox::QtBridgePlugin
        Photobox::Settings2
        Photobox::Storage
        Photobox::WebDavTarget
)

if(BUILD_TESTING)
    # Every test brings its own settings folder in the build tree, so the app
    # never touches the home folder. The Nix sandbox has no writable home.
    set(test_data "${CMAKE_CURRENT_BINARY_DIR}/test-data")
    # Every run starts from empty folders, so an old run cannot hide a first-start bug.
    add_test(
        NAME PhotoboxNext.cleanTestData
        COMMAND ${CMAKE_COMMAND} -E rm -rf ${test_data}
    )
    set_tests_properties(
        PhotoboxNext.cleanTestData
        PROPERTIES FIXTURES_SETUP photobox_test_data
    )
    add_test(
        NAME PhotoboxNext.smoke
        COMMAND
            PhotoboxNext --camera fake --data ${test_data}/smoke --quit-after-ms
            3000
    )
    add_test(
        NAME PhotoboxNext.cleanFailure
        COMMAND
            ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:PhotoboxNext>
            -DDATA=${test_data}/clean-failure -P
            ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ExpectCleanFailure.cmake
    )
    foreach(
        mode
        IN
        ITEMS broken first developer collage printer storage buzzers phone
    )
        add_test(
            NAME PhotoboxNext.${mode}Settings
            COMMAND
                ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:PhotoboxNext>
                -DDATA=${test_data}/${mode} -DMODE=${mode}
                -DTEMPLATE=${PROJECT_SOURCE_DIR}/Libs/Collage/Tests/Templates/two-slots.svg
                -P
                ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ExpectStartWithBrokenSettings.cmake
        )
    endforeach()
    set_tests_properties(
        PhotoboxNext.smoke
        PhotoboxNext.cleanFailure
        PhotoboxNext.brokenSettings
        PhotoboxNext.firstSettings
        PhotoboxNext.developerSettings
        PhotoboxNext.collageSettings
        PhotoboxNext.printerSettings
        PhotoboxNext.storageSettings
        PhotoboxNext.buzzersSettings
        PhotoboxNext.phoneSettings
        PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
            FIXTURES_REQUIRED photobox_test_data
    )
endif()
