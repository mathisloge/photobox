# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxStorage STATIC)
add_library(Photobox::Storage ALIAS PhotoboxStorage)
photobox_library(PhotoboxStorage)

target_sources(
    PhotoboxStorage
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Storage/EventStorage.hpp
                Include/Pbox/Storage/PhotoFileName.hpp
    PRIVATE
        Source/EventStorage.cpp
        Source/PhotoFileName.cpp
        Source/UploadQueue.cpp
        Source/UploadQueue.hpp
)
target_link_libraries(
    PhotoboxStorage
    PUBLIC Photobox::Core2
    PRIVATE Photobox::Files Photobox::Logging2
)

photobox_add_tests(
    StorageTests
    SOURCES
        Tests/EventStorage.test.cpp
        Tests/PhotoFileName.test.cpp
        Tests/UploadQueue.test.cpp
    LIBS Photobox::Storage Photobox::TestSupport
    # File names use local time, so the tests pin it.
    ENVIRONMENT "TZ=UTC"
)
if(TARGET StorageTests)
    # The queue file format is checked directly.
    target_include_directories(StorageTests PRIVATE Source)
endif()
