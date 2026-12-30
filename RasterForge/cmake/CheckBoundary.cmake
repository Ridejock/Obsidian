# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

# Fail if RasterForge sources or headers include a non-RasterForge project
# header or name SDL. Usage:
#   cmake -D RASTERFORGE_SOURCE_DIR=<RasterForge root> -P cmake/CheckBoundary.cmake

if(NOT RASTERFORGE_SOURCE_DIR)
    message(FATAL_ERROR "RASTERFORGE_SOURCE_DIR is required")
endif()

set(failed FALSE)

file(GLOB_RECURSE rasterforge_files
    "${RASTERFORGE_SOURCE_DIR}/*.c"
    "${RASTERFORGE_SOURCE_DIR}/*.cpp"
    "${RASTERFORGE_SOURCE_DIR}/*.h"
    "${RASTERFORGE_SOURCE_DIR}/*.hpp"
    "${RASTERFORGE_SOURCE_DIR}/*.hh"
    "${RASTERFORGE_SOURCE_DIR}/*.h.in"
)

foreach(path IN LISTS rasterforge_files)
    file(READ "${path}" contents)

    if(contents MATCHES "SDL")
        message(SEND_ERROR "SDL name found in ${path}")
        set(failed TRUE)
    endif()

    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Obsidian")
        message(SEND_ERROR "Obsidian include found in ${path}")
        set(failed TRUE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Resources")
        message(SEND_ERROR "Resources include found in ${path}")
        set(failed TRUE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Graphics")
        message(SEND_ERROR "Graphics include found in ${path}")
        set(failed TRUE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Map")
        message(SEND_ERROR "Map include found in ${path}")
        set(failed TRUE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]View")
        message(SEND_ERROR "View include found in ${path}")
        set(failed TRUE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Render")
        message(SEND_ERROR "Render include found in ${path}")
        set(failed TRUE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Platform")
        message(SEND_ERROR "Platform include found in ${path}")
        set(failed TRUE)
    endif()
endforeach()

file(GLOB_RECURSE rasterforge_cmake
    "${RASTERFORGE_SOURCE_DIR}/CMakeLists.txt"
    "${RASTERFORGE_SOURCE_DIR}/*/CMakeLists.txt"
)
foreach(path IN LISTS rasterforge_cmake)
    file(READ "${path}" contents)
    if(contents MATCHES "SDL")
        message(SEND_ERROR "SDL name found in ${path}")
        set(failed TRUE)
    endif()
    if(contents MATCHES "Obsidian::")
        message(SEND_ERROR "Obsidian target found in ${path}")
        set(failed TRUE)
    endif()
endforeach()

if(failed)
    message(FATAL_ERROR "RasterForge depends on a non-RasterForge project header or names SDL")
endif()

message(STATUS "RasterForge sources stay inside RasterForge and do not name SDL")
