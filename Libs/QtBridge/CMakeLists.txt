# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(PhotoboxQtBridge STATIC)
add_library(Photobox::QtBridge ALIAS PhotoboxQtBridge)
photobox_library(PhotoboxQtBridge QT)

qt_add_qml_module(
    PhotoboxQtBridge
    URI Photobox.Bridge
    SOURCES
        Include/Pbox/Ui/AdminBoxModel.hpp
        Include/Pbox/Ui/AdminEventModel.hpp
        Include/Pbox/Ui/AdminSection.hpp
        Include/Pbox/Ui/AdminSessionModel.hpp
        Include/Pbox/Ui/AdminViewModel.hpp
        Include/Pbox/Ui/Backend.hpp
        Include/Pbox/Ui/BoxPartSection.hpp
        Include/Pbox/Ui/CameraPageModel.hpp
        Include/Pbox/Ui/CameraSection.hpp
        Include/Pbox/Ui/CollageEditorModel.hpp
        Include/Pbox/Ui/CollagePreviewProvider.hpp
        Include/Pbox/Ui/DeviceStatusModel.hpp
        Include/Pbox/Ui/EspHomeModel.hpp
        Include/Pbox/Ui/EventPartSection.hpp
        Include/Pbox/Ui/GuestTranslation.hpp
        Include/Pbox/Ui/GuestViewModel.hpp
        Include/Pbox/Ui/GuiDispatcher.hpp
        Include/Pbox/Ui/GuiTasks.hpp
        Include/Pbox/Ui/LiveViewBridge.hpp
        Include/Pbox/Ui/PreviewImageProvider.hpp
        Include/Pbox/Ui/QrImageProvider.hpp
        Include/Pbox/Ui/QtLogging.hpp
        Include/Pbox/Ui/SessionListModel.hpp
        Include/Pbox/Ui/SessionSections.hpp
        Include/Pbox/Ui/StorageTargetModel.hpp
        Source/AdminBoxModel.cpp
        Source/AdminEventModel.cpp
        Source/AdminSection.cpp
        Source/AdminSessionModel.cpp
        Source/AdminViewModel.cpp
        Source/Backend.cpp
        Source/BoxPartSection.cpp
        Source/CameraPageModel.cpp
        Source/CameraSection.cpp
        Source/CollageEditorModel.cpp
        Source/CollagePreviewProvider.cpp
        Source/DeviceStatusModel.cpp
        Source/EspHomeModel.cpp
        Source/EventPartSection.cpp
        Source/GuestTranslation.cpp
        Source/GuestViewModel.cpp
        Source/GuiDispatcher.cpp
        Source/GuiTasks.cpp
        Source/LiveViewBridge.cpp
        Source/PreviewImageProvider.cpp
        Source/ProblemMaps.hpp
        Source/QrImageProvider.cpp
        Source/QtLogging.cpp
        Source/SessionListModel.cpp
        Source/SessionSections.cpp
        Source/StorageTargetModel.cpp
        Source/WarningText.cpp
        Source/WarningText.hpp
)
add_library(Photobox::QtBridgePlugin ALIAS PhotoboxQtBridgeplugin)

target_include_directories(
    PhotoboxQtBridge
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Include"
    # The generated type registration includes headers by file name.
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Include/Pbox/Ui"
)
target_link_libraries(
    PhotoboxQtBridge
    PUBLIC Qt6::Quick Qt6::Multimedia Photobox::Core Photobox::Box
    PRIVATE Boost::headers Photobox::Logging Photobox::Net
)

photobox_add_tests(
    QtBridgeTests
    QT
    CUSTOM_MAIN
    SOURCES
        Tests/AdminBoxModel.test.cpp
        Tests/AdminRig.hpp
        Tests/AdminSection.test.cpp
        Tests/AdminViewModel.test.cpp
        Tests/CameraPageModel.test.cpp
        Tests/EspHomeModel.test.cpp
        Tests/GuestViewModel.test.cpp
        Tests/GuiTasks.test.cpp
        Tests/LiveViewBridge.test.cpp
        Tests/ProblemMaps.test.cpp
        Tests/QrImageProvider.test.cpp
        Tests/QtTestMain.cpp
        Tests/StorageTargetModel.test.cpp
        Tests/WarningText.test.cpp
    LIBS Photobox::QtBridge Photobox::TestSupport Photobox::Logging Boost::headers Qt6::Test
)
if(TARGET QtBridgeTests)
    # The warning texts are checked directly.
    target_include_directories(QtBridgeTests PRIVATE Source)
    # The admin's tests run a real controller on the fake devices of the Box tests.
    target_include_directories(
        QtBridgeTests
        PRIVATE ${PROJECT_SOURCE_DIR}/Libs/Box/Tests
    )
    target_compile_definitions(
        QtBridgeTests
        PRIVATE
            PBOX_QTBRIDGE_TEST_FONT="${PROJECT_SOURCE_DIR}/Libs/GuestUi/Fonts/GreatVibes-Regular.ttf"
    )
endif()
