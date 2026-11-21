# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(PhotoboxGuestUi STATIC)
add_library(Photobox::GuestUi ALIAS PhotoboxGuestUi)
photobox_library(PhotoboxGuestUi QT)

qt_add_qml_module(
    PhotoboxGuestUi
    URI Photobox.Guest
    QML_FILES
        CollageAssembly.qml
        CountdownOverlay.qml
        GuestScreens.qml
        GuestWindow.qml
        IdleScreen.qml
        InstantPhoto.qml
        LiveStage.qml
        NextRoundNote.qml
        NumberedBlock.qml
        PaperBackground.qml
        PaperSheet.qml
        PhoneBlock.qml
        Presentation.qml
        PreviewScreen.qml
        PrintBlock.qml
        ShotPhoto.qml
        ShotStack.qml
        ShotStatus.qml
        ShotsOverResult.qml
        ShotsTable.qml
        SpaceWarning.qml
        StepNumber.qml
        Theme.qml
        WaitingOverlay.qml
    RESOURCES
        Fonts/GreatVibes-Regular.ttf
    IMPORTS TARGET PhotoboxQtBridge TARGET PhotoboxAdminUi
)
add_library(Photobox::GuestUiPlugin ALIAS PhotoboxGuestUiplugin)

# German is the source language, so only the forms that change with a number need an entry.
set(QT_I18N_SOURCE_LANGUAGE de)
qt_add_translations(
    TARGETS PhotoboxGuestUi
    SOURCE_TARGETS PhotoboxGuestUi PhotoboxCupsPrinter PhotoboxStorage
    # The warning texts are marked with a macro that lupdate reads like QT_TRANSLATE_NOOP.
    LUPDATE_OPTIONS -tr-function-alias QT_TRANSLATE_NOOP+=PBOX_WARNING_TEXT
    PLURALS_TS_FILE i18n/photobox_guest_de.ts
)

# Only QML lives here, so nothing reaches consumers through headers.
target_link_libraries(
    PhotoboxGuestUi
    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Multimedia
        Photobox::QtBridge
        Photobox::AdminUi
)

if(BUILD_TESTING)
    qt_add_executable(GuestUiQmlTests Tests/main.cpp)
    target_compile_definitions(
        GuestUiQmlTests
        PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Tests"
    )
    target_link_libraries(
        GuestUiQmlTests
        PRIVATE
            Qt6::QuickTest
            Photobox::QtBridge
            Photobox::GuestUi
            Photobox::GuestUiPlugin
            Photobox::QtBridgePlugin
            Photobox::AdminUiPlugin
    )
    # The tsan test preset leaves this out. ThreadSanitizer fails an internal
    # check when Qt starts its QML loader thread again for the next test file.
    # The C++ behind these pages is checked under tsan in QtBridgeTests.
    add_test(NAME GuestUiQmlTests COMMAND GuestUiQmlTests)
    set_tests_properties(
        GuestUiQmlTests
        PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()
