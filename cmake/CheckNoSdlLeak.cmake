# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

# Fail if SDL headers or types appear outside the platform implementation.
# Also fail if Resources depends on SDL or RasterForge.
# Usage:
#   cmake -D OBSIDIAN_SOURCE_DIR=<root> -P cmake/CheckNoSdlLeak.cmake

if(NOT OBSIDIAN_SOURCE_DIR)
    message(FATAL_ERROR "OBSIDIAN_SOURCE_DIR is required")
endif()

set(public_roots
    "${OBSIDIAN_SOURCE_DIR}/RasterForge"
    "${OBSIDIAN_SOURCE_DIR}/Resources"
    "${OBSIDIAN_SOURCE_DIR}/include"
)

set(failed FALSE)

function(obsidian_scan_file path forbid_sdl_headers)
    file(READ "${path}" contents)
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]SDL")
        message(SEND_ERROR "SDL include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(forbid_sdl_headers AND contents MATCHES "SDL_")
        message(SEND_ERROR "SDL_ identifier found in public header ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
endfunction()

function(obsidian_scan_resources_file path)
    file(READ "${path}" contents)
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]SDL")
        message(SEND_ERROR "SDL include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]RasterForge")
        message(SEND_ERROR "RasterForge include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
endfunction()

foreach(root IN LISTS public_roots)
    if(EXISTS "${root}")
        file(GLOB_RECURSE headers
            "${root}/*.h"
            "${root}/*.hpp"
            "${root}/*.hh"
        )
        foreach(header IN LISTS headers)
            obsidian_scan_file("${header}" TRUE)
        endforeach()
    endif()
endforeach()

file(GLOB_RECURSE rasterforge_sources
    "${OBSIDIAN_SOURCE_DIR}/RasterForge/*.c"
    "${OBSIDIAN_SOURCE_DIR}/RasterForge/*.cpp"
    "${OBSIDIAN_SOURCE_DIR}/RasterForge/*.h"
    "${OBSIDIAN_SOURCE_DIR}/RasterForge/*.hpp"
)
foreach(src IN LISTS rasterforge_sources)
    obsidian_scan_file("${src}" FALSE)
endforeach()

file(GLOB_RECURSE resources_sources
    "${OBSIDIAN_SOURCE_DIR}/Resources/*.c"
    "${OBSIDIAN_SOURCE_DIR}/Resources/*.cpp"
    "${OBSIDIAN_SOURCE_DIR}/Resources/*.h"
    "${OBSIDIAN_SOURCE_DIR}/Resources/*.hpp"
)
foreach(src IN LISTS resources_sources)
    obsidian_scan_resources_file("${src}")
endforeach()

file(GLOB platform_headers "${OBSIDIAN_SOURCE_DIR}/include/Obsidian/*.h")
foreach(header IN LISTS platform_headers)
    obsidian_scan_file("${header}" TRUE)
endforeach()

if(failed)
    message(FATAL_ERROR "SDL leaked outside the platform implementation")
endif()

message(STATUS "No SDL headers or types in public headers, RasterForge, or Resources")
