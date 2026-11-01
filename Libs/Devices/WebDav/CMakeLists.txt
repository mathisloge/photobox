# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxWebDavTarget STATIC)
add_library(Photobox::WebDavTarget ALIAS PhotoboxWebDavTarget)
photobox_library(PhotoboxWebDavTarget)

target_sources(
    PhotoboxWebDavTarget
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Devices/WebDav/DavPath.hpp
                Include/Pbox/Devices/WebDav/WebDavTarget.hpp
    PRIVATE Source/DavPath.cpp Source/WebDavTarget.cpp
)
target_link_libraries(
    PhotoboxWebDavTarget
    PUBLIC Photobox::Core2 Photobox::Net
    PRIVATE Boost::headers OpenSSL::SSL OpenSSL::Crypto Photobox::Logging2
)

photobox_add_tests(
    WebDavTests
    SOURCES
        Tests/DavPath.test.cpp
        Tests/FakeDav.hpp
        Tests/WebDavTarget.test.cpp
    LIBS
        Photobox::WebDavTarget
        Photobox::TestSupport
        Boost::headers
        OpenSSL::SSL
        OpenSSL::Crypto
)
if(TARGET WebDavTests)
    target_compile_definitions(
        WebDavTests
        PRIVATE
            PHOTOBOX_TEST_CERTIFICATES="${CMAKE_CURRENT_SOURCE_DIR}/Tests/Certificates"
    )
endif()
