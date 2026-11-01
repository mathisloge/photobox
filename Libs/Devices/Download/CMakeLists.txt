# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxDownload STATIC)
add_library(Photobox::Download ALIAS PhotoboxDownload)
photobox_library(PhotoboxDownload)

target_sources(
    PhotoboxDownload
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES Include/Pbox/Devices/Download/DownloadServer.hpp
    PRIVATE
        Source/DownloadServer.cpp
        Source/Pages.cpp
        Source/Pages.hpp
        Source/Routes.cpp
        Source/Routes.hpp
)
target_link_libraries(
    PhotoboxDownload
    PUBLIC Photobox::Core2
    PRIVATE Photobox::Net Boost::headers OpenSSL::Crypto Photobox::Logging2
)

photobox_add_tests(
    DownloadTests
    SOURCES
        Tests/DownloadServer.test.cpp
        Tests/HttpClient.hpp
        Tests/Pages.test.cpp
        Tests/Routes.test.cpp
    LIBS Photobox::Download Photobox::TestSupport Boost::headers
)
if(TARGET DownloadTests)
    # The page table and the routes are checked directly.
    target_include_directories(DownloadTests PRIVATE Source)
endif()
