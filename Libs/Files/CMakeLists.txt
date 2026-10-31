# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxFiles STATIC)
add_library(Photobox::Files ALIAS PhotoboxFiles)
photobox_library(PhotoboxFiles)

target_sources(
    PhotoboxFiles
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES Include/Pbox/Files/AtomicFile.hpp
    PRIVATE Source/AtomicFile.cpp
)

photobox_add_tests(
    FilesTests
    SOURCES Tests/AtomicFile.test.cpp
    LIBS Photobox::Files Photobox::TestSupport
)
