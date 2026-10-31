# SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Shared setup for every library in Libs/. Pass QT for the few libraries that
# are allowed to use Qt. All others are checked at the end of configuration, so
# Qt cannot sneak into the core through a transitive link.
function(photobox_library target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "QT" "" "")
    target_compile_features(${target} PUBLIC cxx_std_26)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    add_sanitizers(${target})
    if(arg_QT)
        # Qt's slots, signals and emit macros would break plain C++ names such
        # as the collage settings' "slots". Everything that links a Qt library
        # of ours gets this too.
        target_compile_definitions(${target} PUBLIC QT_NO_KEYWORDS)
    endif()
    if(NOT arg_QT)
        set_target_properties(
            ${target}
            PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
        )
        # Deferred arguments are expanded when the call runs, so the target
        # name is baked in now.
        cmake_language(
            EVAL CODE
                "cmake_language(DEFER DIRECTORY [[${CMAKE_SOURCE_DIR}]] CALL _photobox_require_qt_free [[${target}]])"
        )
    endif()
endfunction()

function(_photobox_collect_links target out_var)
    set(visited ${${out_var}})
    if(target IN_LIST visited)
        return()
    endif()
    list(APPEND visited ${target})
    get_target_property(aliased ${target} ALIASED_TARGET)
    if(aliased)
        _photobox_collect_links(${aliased} visited)
    endif()
    foreach(property LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
        get_target_property(links ${target} ${property})
        if(NOT links)
            continue()
        endif()
        foreach(link IN LISTS links)
            string(REGEX REPLACE "^\\$<LINK_ONLY:(.+)>$" "\\1" link "${link}")
            if(TARGET ${link})
                _photobox_collect_links(${link} visited)
            else()
                list(APPEND visited ${link})
            endif()
        endforeach()
    endforeach()
    set(${out_var} ${visited} PARENT_SCOPE)
endfunction()

function(_photobox_require_qt_free target)
    # Nix puts Qt's include folder on every compile, so a Qt header would
    # compile here even without a Qt link. The sources are checked as well.
    # Qt headers are either module paths like QtCore/QString or class names
    # like QString, so project headers such as Queue.hpp do not match.
    get_target_property(source_dir ${target} SOURCE_DIR)
    get_target_property(sources ${target} SOURCES)
    get_target_property(headers ${target} HEADER_SET_headers)
    foreach(file IN LISTS sources headers)
        if(NOT file OR file MATCHES "-NOTFOUND$")
            continue()
        endif()
        cmake_path(ABSOLUTE_PATH file BASE_DIRECTORY "${source_dir}")
        if(NOT EXISTS "${file}")
            continue()
        endif()
        file(
            STRINGS "${file}"
            qt_includes
            REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"](Qt[A-Za-z]*/|Q[A-Z])"
        )
        if(qt_includes)
            message(
                FATAL_ERROR
                "${target} must stay Qt-free but ${file} includes a Qt header. "
                "Only the Qt bridge and the QML modules may use Qt."
            )
        endif()
    endforeach()

    set(links "")
    _photobox_collect_links(${target} links)
    foreach(link IN LISTS links)
        # Private links of static libraries show up wrapped as $<LINK_ONLY:...>.
        if(link MATCHES "(^|[:<])Qt6?::")
            message(
                FATAL_ERROR
                "${target} must stay Qt-free but links ${link}. "
                "Only the Qt bridge and the QML modules may use Qt."
            )
        endif()
    endforeach()
endfunction()

# Builds a Catch2 test executable and registers each test case with CTest.
# Tests are prefixed with the executable name so `ctest -R <name>` selects
# exactly one library's tests. Pass QT when the tests need Qt's code generators
# and CUSTOM_MAIN when the tests bring their own main(), for example to create a
# QGuiApplication first. ENVIRONMENT sets variables for every discovered test.
# RESOURCE_LOCK names something only one test may use at a time, such as the
# real camera, because CTest otherwise runs tests in parallel.
function(photobox_add_tests name)
    if(NOT BUILD_TESTING)
        return()
    endif()
    cmake_parse_arguments(
        PARSE_ARGV 1
        arg
        "QT;CUSTOM_MAIN"
        "RESOURCE_LOCK"
        "SOURCES;LIBS;ENVIRONMENT"
    )
    add_executable(${name} ${arg_SOURCES})
    if(arg_CUSTOM_MAIN)
        target_link_libraries(${name} PRIVATE Catch2::Catch2 ${arg_LIBS})
    else()
        target_link_libraries(
            ${name}
            PRIVATE Catch2::Catch2WithMain ${arg_LIBS}
        )
    endif()
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
    add_sanitizers(${name})
    if(NOT arg_QT)
        set_target_properties(
            ${name}
            PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
        )
    endif()
    set(properties "")
    if(arg_ENVIRONMENT)
        list(APPEND properties ENVIRONMENT "${arg_ENVIRONMENT}")
    endif()
    if(arg_RESOURCE_LOCK)
        list(APPEND properties RESOURCE_LOCK "${arg_RESOURCE_LOCK}")
    endif()
    if(properties)
        list(PREPEND properties PROPERTIES)
    endif()
    catch_discover_tests(
        ${name}
        TEST_PREFIX "${name}."
        ADD_TAGS_AS_LABELS
        DISCOVERY_MODE PRE_TEST
        ${properties}
    )
endfunction()
