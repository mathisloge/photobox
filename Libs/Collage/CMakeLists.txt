# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxCollage STATIC)
add_library(Photobox::Collage ALIAS PhotoboxCollage)
photobox_library(PhotoboxCollage)

target_sources(
    PhotoboxCollage
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Collage/CollageFonts.hpp
                Include/Pbox/Collage/CollageTemplate.hpp
                Include/Pbox/Collage/Render.hpp
    PRIVATE
        Source/Base64.cpp
        Source/Base64.hpp
        Source/CollageFonts.cpp
        Source/CollageTemplate.cpp
        Source/Render.cpp
)
target_link_libraries(
    PhotoboxCollage
    PUBLIC Photobox::Imaging
    PRIVATE lunasvg::lunasvg Freetype::Freetype
)

photobox_add_tests(
    CollageTests
    SOURCES
        Tests/Base64.test.cpp
        Tests/CollageFonts.test.cpp
        Tests/CollageTemplate.test.cpp
        Tests/Render.test.cpp
    LIBS Photobox::Collage
)
if(TARGET CollageTests)
    target_include_directories(CollageTests PRIVATE Source)
    # The golden image and the templates are read from, and written to, the source tree.
    target_compile_definitions(
        CollageTests
        PRIVATE
            PBOX_COLLAGE_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Tests"
            PBOX_COLLAGE_TEST_FONT="${PROJECT_SOURCE_DIR}/Libs/GuestUi/Fonts/GreatVibes-Regular.ttf"
    )
endif()
