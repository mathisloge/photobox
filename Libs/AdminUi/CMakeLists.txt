# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(PhotoboxAdminUi STATIC)
add_library(Photobox::AdminUi ALIAS PhotoboxAdminUi)
photobox_library(PhotoboxAdminUi QT)

# The menu has the box's own look, which StyleKit applies to every file that imports its controls.
qt_add_qml_module(
    PhotoboxAdminUi
    URI Photobox.Admin
    QML_FILES
        AdminOverlay.qml
        AdminPage.qml
        AdminRail.qml
        BoxPage.qml
        BrokenFileBanner.qml
        BuzzerPicks.qml
        CameraPage.qml
        CameraSettingRow.qml
        CollageEditor.qml
        Divider.qml
        EspHomePage.qml
        EventListPopup.qml
        EventPage.qml
        FieldLabel.qml
        FieldProblem.qml
        FilePickButton.qml
        LeaveDialog.qml
        LockScreen.qml
        LogView.qml
        LookPage.qml
        NewPinPopup.qml
        PhotoboxStyle.qml
        PinPad.qml
        PrinterPage.qml
        ProblemList.qml
        RemoveBuzzerDialog.qml
        RemoveSessionDialog.qml
        RemoveTargetDialog.qml
        SaveBar.qml
        SessionCard.qml
        SessionPage.qml
        SessionsPage.qml
        StatusPage.qml
        StoragePage.qml
        StorageTargetRow.qml
        ThemeColorRow.qml
        ThemeFields.qml
        TimingPage.qml
        TopBar.qml
        TouchWatcher.qml
        WifiPage.qml
)
add_library(Photobox::AdminUiPlugin ALIAS PhotoboxAdminUiplugin)

# Only QML lives here, so nothing reaches consumers through headers.
# QuickDialogs2 brings the file dialog the device pages open, Multimedia the camera page's live view.
target_link_libraries(
    PhotoboxAdminUi
    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::QuickDialogs2
        Qt6::Multimedia
        Qt6::LabsStyleKit
)

if(BUILD_TESTING)
    qt_add_executable(AdminUiQmlTests Tests/main.cpp)
    target_compile_definitions(
        AdminUiQmlTests
        PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Tests"
    )
    target_link_libraries(
        AdminUiQmlTests
        PRIVATE Qt6::QuickTest Photobox::AdminUi Photobox::AdminUiPlugin
    )
    # The tsan test preset leaves this out. ThreadSanitizer fails an internal
    # check when Qt starts its QML loader thread again for the next test file.
    # The C++ behind these pages is checked under tsan in QtBridgeTests.
    add_test(NAME AdminUiQmlTests COMMAND AdminUiQmlTests)
    set_tests_properties(
        AdminUiQmlTests
        PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()
