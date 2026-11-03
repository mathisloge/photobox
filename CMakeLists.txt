# SPDX-FileCopyrightText: 2025 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.30)
project(photobox VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN 1)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/runtime")

list(
    APPEND CMAKE_MODULE_PATH
    "${CMAKE_CURRENT_SOURCE_DIR}/CMake"
    "${CMAKE_CURRENT_SOURCE_DIR}/CMake/Sanitizers"
)
include(CTest)
include(GenerateExportHeader)
include(Options)
include(PhotoboxTargets)
find_package(Sanitizers)

declare_photobox_options()
option(
    PHOTOBOX_BUILD_LEGACY
    "Build the old Photobox tree until the rewrite reaches parity"
    ON
)
set(PHOTOBOX_VCAMERA_PREFIX
    ""
    CACHE PATH
    "libgphoto2 build with only the virtual camera, for integration tests"
)
option(
    PHOTOBOX_HARDWARE_TESTS
    "Build tests that need a real camera attached"
    OFF
)

find_package(Boost 1.86 CONFIG REQUIRED COMPONENTS url)
find_package(fmt CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(simdjson 5.1 CONFIG REQUIRED)
find_package(ICU REQUIRED COMPONENTS uc i18n)
find_package(cpptrace CONFIG REQUIRED)
find_package(stdexec CONFIG REQUIRED)
find_package(quill CONFIG REQUIRED)
find_package(lunasvg CONFIG REQUIRED)
find_package(Freetype REQUIRED)
find_package(libjpeg-turbo CONFIG REQUIRED)
find_package(OpenSSL 3 REQUIRED)

# Qt only looks for QML plugin packages next to QtQml, but Nix installs every
# Qt module into its own prefix. Without this hint the QtMultimedia QML plugin
# is missing when Qt resolves the QML imports of our executables. Found before
# anything pulls in QtQml, because QtQml reads the hint when it is loaded.
find_package(Qt6 6.12 REQUIRED COMPONENTS Multimedia)
set(QT_ADDITIONAL_QML_PLUGIN_GLOB_PREFIXES "${Qt6Multimedia_DIR}/../Qt6Qml")

if(BUILD_TESTING)
    find_package(Catch2 3 CONFIG REQUIRED)
    list(APPEND CMAKE_MODULE_PATH "${Catch2_DIR}")
    include(Catch)
    find_package(quite CONFIG QUIET)
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test QuickTest)
endif()

find_package(
    Qt6
    6.12
    REQUIRED
    COMPONENTS
        Core
        Gui
        Qml
        Quick
        QuickControls2
        QuickDialogs2
        LinguistTools
        Network
        Multimedia
        PrintSupport
)
# Opts into every Qt CMake policy up to 6.12, among them the /qt/qml resource
# prefix and target names in the QML module dependency keywords.
qt_standard_project_setup(REQUIRES 6.12)
# Every QML module gets a folder that matches its URI, which qmllint and qmlls expect.
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml")

find_package(PkgConfig REQUIRED)
pkg_check_modules(gphoto2 REQUIRED IMPORTED_TARGET libgphoto2)
message(STATUS "Found gphoto2 ${gphoto2_VERSION}")
pkg_check_modules(cups REQUIRED IMPORTED_TARGET cups>=2.4)
message(STATUS "Found cups ${cups_VERSION}")
pkg_check_modules(qrcodegen REQUIRED IMPORTED_TARGET qrcodegen)

add_subdirectory(Libs)
add_subdirectory(Apps)
if(PHOTOBOX_BUILD_LEGACY)
    add_subdirectory(Photobox)
endif()

find_package(Doxygen OPTIONAL_COMPONENTS dot)
if(DOXYGEN_FOUND)
    if(TARGET Doxygen::dot)
        set(PHOTOBOX_DOXYGEN_HAVE_DOT YES)
    else()
        set(PHOTOBOX_DOXYGEN_HAVE_DOT NO)
    endif()
    configure_file(
        Documentation/Doxyfile.in
        "${CMAKE_BINARY_DIR}/Doxyfile"
        @ONLY
    )
    add_custom_target(
        photobox_docs
        COMMAND Doxygen::doxygen "${CMAKE_BINARY_DIR}/Doxyfile"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Generating API documentation with Doxygen"
        VERBATIM
    )
endif()

if(BUILD_TESTING)
    #add_subdirectory(Tests)
endif()
