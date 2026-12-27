# V32WindowsRuntime.cmake -- on Windows, `cmake --install` puts the DLLs a
# program needs beside it.
#
# Included on Windows only (MSYS2: UCRT64, CLANG64 or CLANGARM64). It sets
# V32_WINDOWS_RUNTIME_OPTIONS, for
#
#     install(TARGETS prog RUNTIME DESTINATION dir
#             RUNTIME_DEPENDENCIES ${V32_WINDOWS_RUNTIME_OPTIONS})
#
# The install then copies every DLL that the programs load from the
# toolchain's bin/ (libgcc, libwinpthread, SDL3, FFmpeg, ...) into the same
# directory, and leaves out the ones that come with Windows (the Windows
# directory, and the api-ms-* and ext-ms-* API sets). A program linked with
# -static loads none of the toolchain's DLLs, so nothing is copied for it.
#
# The same options and policy as the Windows builds of Vircon32's own
# ComputerSoftware use, for a C project: the toolchain's bin/ is that of
# CMAKE_C_COMPILER. Directories of CMAKE_PREFIX_PATH are searched too (an SDL3
# or FFmpeg built into a prefix of its own). Needs CMake 3.21 on Windows;
# other systems do not include this file.

include_guard(GLOBAL)

if(CMAKE_VERSION VERSION_LESS 3.21)
    message(FATAL_ERROR
        "${PROJECT_NAME}: on Windows this build needs CMake 3.21 or later "
        "(MSYS2: pacman -S mingw-w64-ucrt-x86_64-cmake)")
endif()

if(MINGW AND NOT DEFINED CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL)
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL objdump)
endif()

get_filename_component(V32_TOOLCHAIN_BIN "${CMAKE_C_COMPILER}" DIRECTORY)
set(_v32_dirs "${V32_TOOLCHAIN_BIN}")
foreach(_v32_p IN LISTS CMAKE_PREFIX_PATH)
    if(IS_DIRECTORY "${_v32_p}/bin")
        list(APPEND _v32_dirs "${_v32_p}/bin")
    endif()
endforeach()

set(_v32_windows_dir "$ENV{SystemRoot}")
if(NOT _v32_windows_dir)
    set(_v32_windows_dir "C:/Windows")
endif()
file(TO_CMAKE_PATH "${_v32_windows_dir}" _v32_windows_dir)
string(REPLACE "/" "[/\\\\]" _v32_windows_dir_regex "${_v32_windows_dir}")

# Windows system paths can contain either separator on older CMake versions,
# and either case of letters; both patterns allow for that.
set(V32_WINDOWS_RUNTIME_OPTIONS
    DIRECTORIES ${_v32_dirs}
    PRE_EXCLUDE_REGEXES "^(api|ext)-ms-"
    POST_EXCLUDE_REGEXES
        "^${_v32_windows_dir_regex}[/\\\\]"
        "^[A-Za-z]:[/\\\\][Ww][Ii][Nn][Dd][Oo][Ww][Ss][/\\\\]")

# CMake 4.3 and later: match the patterns above against paths with forward
# slashes only (policy CMP0207), and do not warn about it. ALL_COMPONENTS:
# also for an install of one component (cmake --install --component ...).
install(CODE [[
    if(POLICY CMP0207)
        cmake_policy(SET CMP0207 NEW)
    endif()
]] ALL_COMPONENTS)
