# SPDX-FileCopyrightText: 2013 Matthew Arsenault
# SPDX-FileCopyrightText: 2015-2016 RWTH Aachen University, Federal Republic of Germany
# SPDX-FileCopyrightText: 2025, 2026 Mathis Logemann <mathis@quite.rocks>
#
# SPDX-License-Identifier: MIT

# Opt-in sanitizers for chosen targets.
#
# Turn them on with the SANITIZE_ADDRESS, SANITIZE_UNDEFINED, SANITIZE_THREAD
# or SANITIZE_MEMORY cache options, then call add_sanitizers(<targets...>).
# Targets that never call add_sanitizers stay untouched, so third-party code
# and the legacy tree build exactly as before.

include_guard(GLOBAL)
include(CheckCXXSourceCompiles)
include(CMakePushCheckState)

option(SANITIZE_ADDRESS "Enable AddressSanitizer for sanitized targets." OFF)
option(
    SANITIZE_UNDEFINED
    "Enable UndefinedBehaviorSanitizer for sanitized targets."
    OFF
)
option(SANITIZE_THREAD "Enable ThreadSanitizer for sanitized targets." OFF)
option(
    SANITIZE_MEMORY
    "Enable MemorySanitizer for sanitized targets (Clang only)."
    OFF
)
option(
    SANITIZE_LINK_STATIC
    "Link the sanitizer runtimes statically where GCC supports it."
    OFF
)

if(SANITIZE_ADDRESS AND (SANITIZE_THREAD OR SANITIZE_MEMORY))
    message(
        FATAL_ERROR
        "AddressSanitizer cannot be combined with ThreadSanitizer or MemorySanitizer."
    )
endif()
if(SANITIZE_THREAD AND SANITIZE_MEMORY)
    message(
        FATAL_ERROR
        "ThreadSanitizer cannot be combined with MemorySanitizer."
    )
endif()

# Checks that the compiler accepts the flags for both compiling and linking.
# A flag that only compiles would fail later with confusing linker errors.
function(_sanitizers_supported name flags out_var)
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_QUIET ${Sanitizers_FIND_QUIETLY})
    set(CMAKE_REQUIRED_FLAGS ${flags})
    list(JOIN CMAKE_REQUIRED_FLAGS " " CMAKE_REQUIRED_FLAGS)
    set(CMAKE_REQUIRED_LINK_OPTIONS ${flags})
    check_cxx_source_compiles(
        "int main() { return 0; }"
        Sanitizers_${name}_SUPPORTED
    )
    cmake_pop_check_state()
    set(${out_var} ${Sanitizers_${name}_SUPPORTED} PARENT_SCOPE)
endfunction()

set(_sanitizer_flags "")

# Adds the flags of one sanitizer when its option is on and the compiler
# supports it. STATIC names GCC's flag for linking that runtime statically.
function(_sanitizers_enable option_suffix name)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "STATIC" "FLAGS")
    if(NOT SANITIZE_${option_suffix})
        return()
    endif()
    set(flags ${arg_FLAGS})
    if(
        SANITIZE_LINK_STATIC
        AND arg_STATIC
        AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU"
    )
        list(APPEND flags ${arg_STATIC})
    endif()
    _sanitizers_supported(${name} "${flags}" supported)
    if(supported)
        set(_sanitizer_flags ${_sanitizer_flags} ${flags} PARENT_SCOPE)
    else()
        message(
            WARNING
            "The ${name} sanitizer is not supported by ${CMAKE_CXX_COMPILER_ID}. Targets build without it."
        )
    endif()
endfunction()

_sanitizers_enable(ADDRESS address FLAGS -fsanitize=address -fno-omit-frame-pointer STATIC -static-libasan)
_sanitizers_enable(UNDEFINED undefined FLAGS -fsanitize=undefined STATIC -static-libubsan)
# GCC warns that ThreadSanitizer cannot model atomic_thread_fence. The warning
# fires in library headers we do not control, so it is silenced here.
set(_tsan_flags -fsanitize=thread)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    list(APPEND _tsan_flags -Wno-tsan)
endif()
_sanitizers_enable(THREAD thread FLAGS ${_tsan_flags} STATIC -static-libtsan)
_sanitizers_enable(MEMORY memory FLAGS -fsanitize=memory -fno-omit-frame-pointer)
list(REMOVE_DUPLICATES _sanitizer_flags)

if(NOT TARGET Sanitizers::Sanitizers)
    add_library(_photobox_sanitizers INTERFACE)
    add_library(Sanitizers::Sanitizers ALIAS _photobox_sanitizers)
    target_compile_options(_photobox_sanitizers INTERFACE ${_sanitizer_flags})
    target_link_options(_photobox_sanitizers INTERFACE ${_sanitizer_flags})
endif()

# Preloading libasan is only needed when the program itself preloads another
# library. The wrapper does that and then runs the program.
find_program(
    ASan_WRAPPER
    asan-wrapper
    PATHS ${CMAKE_CURRENT_LIST_DIR}
    NO_DEFAULT_PATH
)
mark_as_advanced(ASan_WRAPPER)

set(Sanitizers_FOUND TRUE)

# Adds the enabled sanitizers to each target. The flags propagate to whatever
# links the target, so a sanitized static library also sanitizes its tests.
function(add_sanitizers)
    foreach(target IN LISTS ARGN)
        get_target_property(type ${target} TYPE)
        if(type STREQUAL "INTERFACE_LIBRARY")
            target_link_libraries(${target} INTERFACE Sanitizers::Sanitizers)
        else()
            target_link_libraries(${target} PUBLIC Sanitizers::Sanitizers)
        endif()
    endforeach()
endfunction()
