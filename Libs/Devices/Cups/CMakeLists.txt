# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxCupsPrinter STATIC)
add_library(Photobox::CupsPrinter ALIAS PhotoboxCupsPrinter)
photobox_library(PhotoboxCupsPrinter)

target_sources(
    PhotoboxCupsPrinter
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Devices/Cups/CupsPrinter.hpp
                Include/Pbox/Devices/Cups/PrinterState.hpp
    PRIVATE Source/CupsPrinter.cpp Source/Handles.hpp Source/PrinterState.cpp
)
target_link_libraries(
    PhotoboxCupsPrinter
    PUBLIC Photobox::Core2
    PRIVATE PkgConfig::cups Photobox::Logging2
)

if(BUILD_TESTING)
    # A real IPP printer for the tests, without a CUPS daemon or hardware.
    find_program(PHOTOBOX_IPPEVEPRINTER ippeveprinter REQUIRED)
endif()
photobox_add_tests(
    CupsTests
    SOURCES
        Tests/CupsPrinter.test.cpp
        Tests/IppEvePrinter.hpp
        Tests/PrinterState.test.cpp
    LIBS Photobox::CupsPrinter PkgConfig::cups Photobox::TestSupport
    ENVIRONMENT "IPPEVEPRINTER=${PHOTOBOX_IPPEVEPRINTER}"
)
