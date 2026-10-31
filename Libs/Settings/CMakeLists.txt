# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# The legacy tree still owns Photobox::Settings until plan 10.
add_library(PhotoboxSettings2 STATIC)
add_library(Photobox::Settings2 ALIAS PhotoboxSettings2)
photobox_library(PhotoboxSettings2)

target_sources(
    PhotoboxSettings2
    PUBLIC
        FILE_SET headers
            TYPE HEADERS
            BASE_DIRS Include
            FILES
                Include/Pbox/Settings/Json.hpp
                Include/Pbox/Settings/PhotoboxConfig.hpp
                Include/Pbox/Settings/Settings.hpp
                Include/Pbox/Settings/SettingsProblem.hpp
                Include/Pbox/Settings/SettingsStore.hpp
                Include/Pbox/Settings/Validation.hpp
    PRIVATE
        Source/AtomicFile.cpp
        Source/AtomicFile.hpp
        Source/EventId.cpp
        Source/EventId.hpp
        Source/Json.cpp
        Source/PhotoboxConfig.cpp
        Source/SettingsProblem.cpp
        Source/SettingsStore.cpp
        Source/Validation.cpp
)
# Reflection stays in this one file, because clangd and clang-tidy cannot parse it.
# simdjson's own reflection stays off, so this file sees the same simdjson as
# the prebuilt library.
set_source_files_properties(
    Source/Json.cpp
    PROPERTIES
        COMPILE_OPTIONS -freflection
        COMPILE_DEFINITIONS SIMDJSON_STATIC_REFLECTION=0
)
target_link_libraries(
    PhotoboxSettings2
    PUBLIC Photobox::Core2 Photobox::Sessions Photobox::Collage
    PRIVATE simdjson::simdjson ICU::uc ICU::i18n
)

photobox_add_tests(
    Settings2Tests
    SOURCES
        Tests/AtomicFile.test.cpp
        Tests/EventId.test.cpp
        Tests/Json.test.cpp
        Tests/PhotoboxConfig.test.cpp
        Tests/SettingsStore.test.cpp
        Tests/Validation.test.cpp
    LIBS Photobox::Settings2 Photobox::TestSupport
)
if(TARGET Settings2Tests)
    # The tests also check the helpers that are not part of the public headers.
    target_include_directories(Settings2Tests PRIVATE Source)
endif()
