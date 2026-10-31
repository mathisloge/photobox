# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxSessions STATIC)
add_library(Photobox::Sessions ALIAS PhotoboxSessions)
photobox_library(PhotoboxSessions)

target_sources(
    PhotoboxSessions
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Sessions/CollageSession.hpp
                Include/Pbox/Sessions/Presenter.hpp
                Include/Pbox/Sessions/ShotRunner.hpp
                Include/Pbox/Sessions/SingleSession.hpp
    PRIVATE
        Source/CollageSession.cpp
        Source/Describe.hpp
        Source/Presenter.cpp
        Source/ShotRunner.cpp
        Source/SingleSession.cpp
)
target_link_libraries(
    PhotoboxSessions
    PUBLIC Photobox::Core2 Photobox::Collage
    PRIVATE Photobox::Logging2
)

photobox_add_tests(
    SessionsTests
    SOURCES Tests/CollageSession.test.cpp Tests/Presenter.test.cpp
    LIBS Photobox::Sessions Photobox::TestSupport
)
