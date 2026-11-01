# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxNet STATIC)
add_library(Photobox::Net ALIAS PhotoboxNet)
photobox_library(PhotoboxNet)

target_sources(
    PhotoboxNet
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Net/Failure.hpp
                Include/Pbox/Net/Interfaces.hpp
                Include/Pbox/Net/Resolve.hpp
                Include/Pbox/Net/Url.hpp
    PRIVATE
        Source/Failure.cpp
        Source/Interfaces.cpp
        Source/Resolve.cpp
        Source/Url.cpp
)
target_link_libraries(
    PhotoboxNet
    PUBLIC Boost::headers STDEXEC::stdexec
    PRIVATE Boost::url
)

photobox_add_tests(
    NetTests
    SOURCES Tests/Failure.test.cpp Tests/Interfaces.test.cpp Tests/Url.test.cpp
    LIBS Photobox::Net
)
