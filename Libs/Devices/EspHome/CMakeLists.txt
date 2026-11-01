# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(PhotoboxEspHome STATIC)
add_library(Photobox::EspHome ALIAS PhotoboxEspHome)
photobox_library(PhotoboxEspHome)

target_sources(
    PhotoboxEspHome
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Devices/EspHome/EspHomeBuzzer.hpp
                Include/Pbox/Devices/EspHome/EspHomeCameraLight.hpp
                Include/Pbox/Devices/EspHome/EspHomeOptions.hpp
                Include/Pbox/Devices/EspHome/EventStream.hpp
    PRIVATE
        Source/EspHomeBuzzer.cpp
        Source/EspHomeCameraLight.cpp
        Source/EspHomeClient.cpp
        Source/EspHomeClient.hpp
        Source/EventStream.cpp
        Source/LightCommand.hpp
)
target_link_libraries(
    PhotoboxEspHome
    PUBLIC Photobox::Core2
    PRIVATE Photobox::Net Boost::headers simdjson::simdjson Photobox::Logging2
)

photobox_add_tests(
    EspHomeTests
    SOURCES
        Tests/EspHomeBuzzer.test.cpp
        Tests/EspHomeCameraLight.test.cpp
        Tests/EventStream.test.cpp
        Tests/FakeEspHome.hpp
        Tests/Waiting.hpp
    LIBS Photobox::EspHome Boost::headers
)
