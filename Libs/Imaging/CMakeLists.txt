# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxImaging STATIC)
add_library(Photobox::Imaging ALIAS PhotoboxImaging)
photobox_library(PhotoboxImaging)

target_sources(
    PhotoboxImaging
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Imaging/FramePool.hpp
                Include/Pbox/Imaging/Image.hpp
                Include/Pbox/Imaging/Jpeg.hpp
                Include/Pbox/Imaging/TestPattern.hpp
    PRIVATE
        Source/FramePool.cpp
        Source/Image.cpp
        Source/Jpeg.cpp
        Source/TestPattern.cpp
)
target_link_libraries(PhotoboxImaging PRIVATE libjpeg-turbo::turbojpeg fmt::fmt)

photobox_add_tests(
    ImagingTests
    SOURCES Tests/FramePool.test.cpp Tests/Jpeg.test.cpp
    LIBS Photobox::Imaging
)
